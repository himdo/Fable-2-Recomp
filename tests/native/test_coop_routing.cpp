// Synthetic standalone test for co-op input routing: the device_assignment
// parser and the CoopDeviceAssignment policy (src/input/device_routing.h), the
// "a game is running" gate that keeps player 2 off the front end without
// disconnecting them whenever a menu opens (src/input/coop_gate.h), and the
// player 2 sign-in helpers that keep the co-op join screen from freezing
// (src/core/coop_signin.h). No game, GPU, SDL or audio device needed.
//
// src/input/device_routing.h needs two symbols it does not own: the
// device_assignment cvar's storage (defined in src/main.cpp) and
// fable2::config::Get() (src/core/fable2_config.cpp, which would drag in toml++
// and the SDK runtime). Both are stubbed below, which also gives the test a way
// to flip enable_coop / coop_join_in_game_only, something the real read-only
// config cannot do.

#include <rex/cvar.h>  // FlagEntry (needed for the stub below)

#include <optional>
#include <string>
#include <vector>

#include "src/core/fable2_config.h"

// The single SDK symbol rex/cvar.h users reference. The test registers no
// cvars, so an empty stub satisfies the linker.
namespace rex::cvar {
std::optional<size_t> RegisterFlag(FlagEntry) { return {}; }
}  // namespace rex::cvar

// Stand-in for the read-only config the game loads from fable2_config.toml.
namespace fable2::config {
Values& TestValues() {
  static Values values;
  return values;
}
const Values& Get() { return TestValues(); }
}  // namespace fable2::config

// Stand-in for the cvar src/main.cpp defines. REXCVAR_DECLARE in
// device_routing.h declares exactly this signature at global scope.
std::string& FLAGS_device_assignment_storage_() {
  static std::string value = "P1:keyboard,P2:gamepad1";
  return value;
}

#include "src/input/device_routing.h"
#include "src/core/coop_signin.h"

#include "catch_amalgamated.hpp"

using fable2::ApplyDeviceOverrides;
using fable2::Assignment;
using fable2::CoopDeviceAssignment;
using fable2::DescribeDevice;
using fable2::kKeyboardDeviceIdP1;
using fable2::kKeyboardDeviceIdP2;
using fable2::ParseAssignment;
using fable2::ParsePlayerDevice;
using fable2::WriteAssignment;
using rex::input::DeviceId;
using rex::input::DeviceInfo;

namespace {

DeviceInfo Synthetic(DeviceId id) {
  DeviceInfo info;
  info.id = id;
  info.synthetic = true;
  info.ordinal = 0;
  return info;
}

DeviceInfo Pad(uint64_t id, uint32_t ordinal) {
  DeviceInfo info;
  info.id = static_cast<DeviceId>(id);
  info.synthetic = false;
  info.ordinal = ordinal;
  return info;
}

// Put the config and the gate in a known state: co-op on, player 2 gated, and
// no gameplay seen yet.
void ResetState(const std::string& assignment) {
  fable2::config::TestValues().enable_coop = true;
  fable2::config::TestValues().coop_join_in_game_only = true;
  fable2::config::TestValues().coop_player2_profile = true;
  FLAGS_device_assignment_storage_() = assignment;
  fable2::coop::Reset();
  fable2::coop::ResetSystemUiPulse();
}

std::vector<DeviceId> For(const CoopDeviceAssignment& policy, uint32_t user) {
  std::vector<DeviceId> out;
  policy.DevicesForUser(user, out);
  return out;
}

}  // namespace

TEST_CASE("one player's device on its own line") {
  // fable2::ApplyDeviceOverrides, which is how a settings file that names each
  // player separately (RecompLauncher's two rows) reaches the one string the
  // game reads. fable2_config.cpp calls it while loading the file.
  SECTION("leaves the assignment alone when both lines are empty") {
    CHECK(ApplyDeviceOverrides("P1:gamepad2,P2:keyboard", "", "") == "P1:gamepad2,P2:keyboard");
    CHECK(ApplyDeviceOverrides("P1:gamepad2,P2:keyboard", "  ", " ") == "P1:gamepad2,P2:keyboard");
  }

  SECTION("replaces one player's half and keeps the other's") {
    CHECK(ApplyDeviceOverrides("P1:keyboard,P2:gamepad1", "gamepad2", "") ==
          "P1:gamepad2,P2:gamepad1");
    CHECK(ApplyDeviceOverrides("P1:keyboard,P2:gamepad1", "", "keyboard") ==
          "P1:keyboard,P2:keyboard");
    CHECK(ApplyDeviceOverrides("P1:keyboard,P2:gamepad1", "gamepad1", "keyboard") ==
          "P1:gamepad1,P2:keyboard");
  }

  SECTION("reads a device the game would not understand as no change") {
    CHECK(ApplyDeviceOverrides("P1:keyboard,P2:gamepad1", "pad1", "gamepad9") ==
          "P1:keyboard,P2:gamepad1");
  }

  SECTION("is case and whitespace tolerant, like the parser") {
    CHECK(ApplyDeviceOverrides("P1:keyboard,P2:gamepad1", "  GAMEPAD3 ", "Keyboard") ==
          "P1:gamepad3,P2:keyboard");
  }

  SECTION("spells an assignment back out the way the file writes it") {
    CHECK(WriteAssignment(ParseAssignment("P1:keyboard,P2:gamepad4")) ==
          "P1:keyboard,P2:gamepad4");
    CHECK(WriteAssignment(ParseAssignment("")) == "P1:keyboard,P2:gamepad1");
  }
}

TEST_CASE("the device_assignment parser") {
  SECTION("defaults to player 1 on the keyboard and player 2 on the first pad") {
    const Assignment a = ParseAssignment("");
    CHECK(a.player[0].keyboard);
    CHECK_FALSE(a.player[1].keyboard);
    CHECK(a.player[1].gamepad_ordinal == 0);
  }

  SECTION("reads both players in either order") {
    const Assignment a = ParseAssignment("P2:keyboard,P1:gamepad2");
    CHECK_FALSE(a.player[0].keyboard);
    CHECK(a.player[0].gamepad_ordinal == 1);
    CHECK(a.player[1].keyboard);
  }

  SECTION("ignores whitespace and case") {
    const Assignment a = ParseAssignment("  p1 : GAMEPAD3 ,\tP2:\tKeyboard  ");
    CHECK_FALSE(a.player[0].keyboard);
    CHECK(a.player[0].gamepad_ordinal == 2);
    CHECK(a.player[1].keyboard);
  }

  SECTION("accepts both players on the keyboard: they get separate maps") {
    const Assignment a = ParseAssignment("P1:keyboard,P2:keyboard");
    CHECK(a.player[0].keyboard);
    CHECK(a.player[1].keyboard);
  }

  SECTION("gamepad1..gamepad4 map to ordinals 0..3") {
    for (int n = 1; n <= 4; n++) {
      const Assignment a = ParseAssignment("P1:gamepad" + std::to_string(n));
      CHECK_FALSE(a.player[0].keyboard);
      CHECK(a.player[0].gamepad_ordinal == n - 1);
    }
  }

  SECTION("keeps the default for a device the game would not understand") {
    // gamepad5 is out of range, "pad1" is not a spelling, "" is nothing: all
    // three must leave player 1 on the keyboard rather than become some other
    // device silently.
    for (const char* text : {"P1:gamepad5", "P1:pad1", "P1:", "P1:gamepad0"}) {
      CHECK(ParseAssignment(text).player[0].keyboard);
    }
  }

  SECTION("only matches a whole player token, not a substring of one") {
    // The first implementation searched for "P1:" anywhere in the text, so a
    // stray token ending in P1 would be read as player 1's entry.
    const Assignment a = ParseAssignment("XP1:gamepad2,P2:gamepad3");
    CHECK(a.player[0].keyboard);  // untouched
    CHECK(a.player[1].gamepad_ordinal == 2);
  }

  SECTION("survives malformed entries without losing the good ones") {
    const Assignment a = ParseAssignment(",,P1:gamepad1,no-colon,P2:keyboard,");
    CHECK_FALSE(a.player[0].keyboard);
    CHECK(a.player[0].gamepad_ordinal == 0);
    CHECK(a.player[1].keyboard);
  }

  SECTION("the last entry for a player wins") {
    CHECK(ParseAssignment("P1:gamepad2,P1:keyboard").player[0].keyboard);
  }

  SECTION("ParsePlayerDevice is the one-player spelling, and rejects other indices") {
    CHECK_FALSE(ParsePlayerDevice("P1:gamepad4", 0).keyboard);
    CHECK(ParsePlayerDevice("P1:gamepad4", 0).gamepad_ordinal == 3);
    // Fable 2 co-op is two players; anything else is the default-constructed
    // PlayerDevice rather than an out-of-bounds read.
    CHECK(ParsePlayerDevice("P1:gamepad4", 2).keyboard);
    CHECK(ParsePlayerDevice("P1:gamepad4", -1).keyboard);
  }

  SECTION("DescribeDevice spells a device the way the config does") {
    CHECK(DescribeDevice(ParseAssignment("P1:keyboard").player[0]) == "keyboard");
    CHECK(DescribeDevice(ParseAssignment("P1:gamepad3").player[0]) == "gamepad3");
  }
}

TEST_CASE("the co-op gameplay gate") {
  SECTION("starts closed: nothing has been sampled yet") {
    fable2::coop::Reset();
    CHECK_FALSE(fable2::coop::GameplayActive(1000));
  }

  SECTION("a sample that did not see the world on top does not open it") {
    // The front end: the world update is being pumped, but the front-end state
    // is over it.
    fable2::coop::Reset();
    fable2::coop::NoteWorldSample(false, 1000);
    CHECK_FALSE(fable2::coop::GameplayActive(1000));
  }

  SECTION("opens on the first sample that saw the world on top") {
    fable2::coop::Reset();
    fable2::coop::NoteWorldSample(true, 1000);
    CHECK(fable2::coop::GameplayActive(1000));
  }

  SECTION("stays open while something covers the world") {
    // The co-op join screen, the pause menu, dialogue, a cutscene: the world
    // is no longer on top, but player 2 has not left, and dropping their
    // controller is what made the join screen impossible to operate.
    fable2::coop::Reset();
    fable2::coop::NoteWorldSample(true, 1000);
    for (int64_t t = 1250; t <= 1000 + 5 * 60 * 1000; t += 250) {
      fable2::coop::NoteWorldSample(false, t);
    }
    CHECK(fable2::coop::GameplayActive(1000 + 5 * 60 * 1000));
  }

  SECTION("closes when the game goes back to the front end") {
    // Game_QuitToFrontEnd_8233CAC8's override calls this.
    fable2::coop::Reset();
    fable2::coop::NoteWorldSample(true, 1000);
    fable2::coop::NoteLeftGameplay();
    CHECK_FALSE(fable2::coop::GameplayActive(1000));

    // And a front-end sample afterwards must not reopen it.
    fable2::coop::NoteWorldSample(false, 1250);
    CHECK_FALSE(fable2::coop::GameplayActive(1250));
  }

  SECTION("reopens when the next game starts") {
    fable2::coop::Reset();
    fable2::coop::NoteWorldSample(true, 1000);
    fable2::coop::NoteLeftGameplay();
    fable2::coop::NoteWorldSample(true, 2000);
    CHECK(fable2::coop::GameplayActive(2000));
  }

  SECTION("closes when the world update stops being pumped altogether") {
    // The backstop for any route back to the front end that does not go
    // through Game_QuitToFrontEnd_8233CAC8.
    fable2::coop::Reset();
    fable2::coop::NoteWorldSample(true, 1000);
    CHECK(fable2::coop::GameplayActive(1000 + fable2::coop::kPumpStaleMs - 1));
    CHECK_FALSE(fable2::coop::GameplayActive(1000 + fable2::coop::kPumpStaleMs));
  }

  SECTION("that backstop is far longer than a load, a cutscene or a menu") {
    // fable2_photo_mode.h samples every 250 ms. A window short enough to be
    // reached by a region load or a long cutscene would disconnect player 2
    // mid-session, which the game cannot tell apart from unplugging the pad.
    CHECK(fable2::coop::kPumpStaleMs >= 30000);
  }
}

TEST_CASE("player 2's profile and the sign-in overlay") {
  SECTION("player 2 is only reported as signed in when co-op is on") {
    fable2::coop::Reset();
    fable2::coop::NoteWorldSample(true, fable2::coop::NowMs());
    fable2::config::TestValues().enable_coop = false;
    fable2::config::TestValues().coop_player2_profile = true;
    CHECK_FALSE(fable2::coop::Player2SignedIn());

    fable2::config::TestValues().enable_coop = true;
    CHECK(fable2::coop::Player2SignedIn());
  }

  SECTION("and never in the front end, where the main menu is single-player") {
    fable2::config::TestValues().enable_coop = true;
    fable2::config::TestValues().coop_player2_profile = true;
    fable2::coop::Reset();
    CHECK_FALSE(fable2::coop::Player2SignedIn());

    fable2::coop::NoteWorldSample(true, fable2::coop::NowMs());
    CHECK(fable2::coop::Player2SignedIn());

    fable2::coop::NoteLeftGameplay();  // quit to the front end
    CHECK_FALSE(fable2::coop::Player2SignedIn());
  }

  SECTION("coop_player2_profile = false gives the guest no profile for player 2") {
    fable2::config::TestValues().enable_coop = true;
    fable2::config::TestValues().coop_player2_profile = false;
    fable2::coop::Reset();
    fable2::coop::NoteWorldSample(true, fable2::coop::NowMs());
    CHECK_FALSE(fable2::coop::Player2SignedIn());
    fable2::config::TestValues().coop_player2_profile = true;
  }

  SECTION("no pulse is reported when none was armed") {
    fable2::coop::ResetSystemUiPulse();
    CHECK_FALSE(fable2::coop::ConsumeSystemUiPulse(1000));
  }

  SECTION("an armed pulse answers exactly once") {
    // Xam_EnsureUserSignedIn_828867C0 asks System_UiIsUp_82378CA0 whether the
    // overlay is up, waits for it, then waits for it to go down again. One
    // "up" lets the first wait finish; the second answer has to be "down" or
    // the second wait never ends.
    fable2::coop::ResetSystemUiPulse();
    fable2::coop::ArmSystemUiPulse(1000);
    CHECK(fable2::coop::ConsumeSystemUiPulse(1000));
    CHECK_FALSE(fable2::coop::ConsumeSystemUiPulse(1000));
  }

  SECTION("a pulse nobody collected goes stale instead of pausing the game for ever") {
    fable2::coop::ResetSystemUiPulse();
    fable2::coop::ArmSystemUiPulse(1000);
    CHECK_FALSE(fable2::coop::ConsumeSystemUiPulse(1000 + fable2::coop::kPulseMaxAgeMs + 1));
    // And it is spent either way.
    CHECK_FALSE(fable2::coop::ConsumeSystemUiPulse(1000));
  }
}

TEST_CASE("CoopDeviceAssignment routes one device per player") {
  CoopDeviceAssignment policy;
  const std::vector<DeviceInfo> devices = {
      Synthetic(kKeyboardDeviceIdP1),
      Synthetic(kKeyboardDeviceIdP2),
      Pad(0x11, 0),
      Pad(0x22, 1),
  };

  SECTION("player 1 gets the keyboard pad, player 2 the pad they picked") {
    ResetState("P1:keyboard,P2:gamepad2");
    fable2::coop::NoteWorldSample(true, fable2::coop::NowMs());
    policy.OnDevicesChanged(devices);

    CHECK(For(policy, 0) == std::vector<DeviceId>{kKeyboardDeviceIdP1});
    CHECK(For(policy, 1) == std::vector<DeviceId>{static_cast<DeviceId>(0x22)});
  }

  SECTION("two players on one keyboard get the two different synthetic pads") {
    ResetState("P1:keyboard,P2:keyboard");
    fable2::coop::NoteWorldSample(true, fable2::coop::NowMs());
    policy.OnDevicesChanged(devices);

    CHECK(For(policy, 0) == std::vector<DeviceId>{kKeyboardDeviceIdP1});
    CHECK(For(policy, 1) == std::vector<DeviceId>{kKeyboardDeviceIdP2});
  }

  SECTION("exactly one device per player, so nothing has to be merged") {
    ResetState("P1:gamepad1,P2:gamepad2");
    fable2::coop::NoteWorldSample(true, fable2::coop::NowMs());
    policy.OnDevicesChanged(devices);

    CHECK(For(policy, 0).size() == 1);
    CHECK(For(policy, 1).size() == 1);
  }

  SECTION("users 2 and 3 are never connected: Fable 2 co-op is two players") {
    ResetState("P1:keyboard,P2:gamepad1");
    fable2::coop::NoteWorldSample(true, fable2::coop::NowMs());
    policy.OnDevicesChanged(devices);

    CHECK(For(policy, 2).empty());
    CHECK(For(policy, 3).empty());
  }

  SECTION("a device that is not connected resolves to nothing, not to another one") {
    ResetState("P1:gamepad4,P2:gamepad1");
    fable2::coop::NoteWorldSample(true, fable2::coop::NowMs());
    policy.OnDevicesChanged(devices);

    CHECK(For(policy, 0).empty());  // no pad at ordinal 3
  }

  SECTION("player 2's keyboard pad resolves to nothing while it is not enumerated") {
    // keyboard_gamepad_map_p2 empty means the driver never enumerates the second
    // synthetic pad (src/input/keyboard_gamepad.h), and the guest then sees
    // player 2 as an unplugged controller rather than as player 1's keyboard.
    ResetState("P1:keyboard,P2:keyboard");
    fable2::coop::NoteWorldSample(true, fable2::coop::NowMs());
    policy.OnDevicesChanged({Synthetic(kKeyboardDeviceIdP1), Pad(0x11, 0)});

    CHECK(For(policy, 0) == std::vector<DeviceId>{kKeyboardDeviceIdP1});
    CHECK(For(policy, 1).empty());
  }

  SECTION("the console's own pad always reaches player 1") {
    // `pad`, `boot` and tools/run_scenario.py inject through this synthetic
    // device. Routing strictly by device_assignment handed it to nobody, which
    // is why `boot slot 1` reported "the main menu did not take Down" with
    // co-op on.
    ResetState("P1:gamepad1,P2:keyboard");
    fable2::coop::NoteWorldSample(true, fable2::coop::NowMs());  // player 2 connected
    // The console's pad: src/core/fable_2_app.h gives it 1 << 62.
    const DeviceId console_pad = static_cast<DeviceId>(1ull << 62);
    policy.OnDevicesChanged({Synthetic(console_pad),
                             Synthetic(kKeyboardDeviceIdP2), Pad(0x11, 0)});

    const std::vector<DeviceId> p1 = For(policy, 0);
    REQUIRE(p1.size() == 2);
    CHECK(p1[0] == console_pad);  // first, so it is merged in
    CHECK(p1[1] == static_cast<DeviceId>(0x11));
    // Never player 2's: one console, one player driving it.
    CHECK(For(policy, 1) == std::vector<DeviceId>{kKeyboardDeviceIdP2});
  }

  SECTION("no console pad in the list changes nothing") {
    ResetState("P1:keyboard,P2:gamepad1");
    policy.OnDevicesChanged({Synthetic(kKeyboardDeviceIdP1), Pad(0x11, 0)});

    CHECK(For(policy, 0) == std::vector<DeviceId>{kKeyboardDeviceIdP1});
  }

  SECTION("a synthetic device never answers a gamepad ordinal") {
    // Synthetic devices all share ordinal 0 (InputSystem::kSyntheticOrdinal), so
    // matching on the ordinal alone would hand player 2 the keyboard when they
    // asked for gamepad1.
    ResetState("P1:keyboard,P2:gamepad1");
    fable2::coop::NoteWorldSample(true, fable2::coop::NowMs());
    policy.OnDevicesChanged({Synthetic(kKeyboardDeviceIdP1), Synthetic(kKeyboardDeviceIdP2)});

    CHECK(For(policy, 1).empty());
  }
}

TEST_CASE("CoopDeviceAssignment keeps player 2 off the front end") {
  CoopDeviceAssignment policy;
  const std::vector<DeviceInfo> devices = {Synthetic(kKeyboardDeviceIdP1), Pad(0x11, 0)};

  SECTION("player 2 is not connected until gameplay is running") {
    ResetState("P1:keyboard,P2:gamepad1");
    policy.OnDevicesChanged(devices);

    // The front end: a press from guest user 1 here is what turns the main menu
    // black, so player 2 must not exist yet.
    CHECK(For(policy, 1).empty());
    // Player 1 is never gated -- they drive the menu.
    CHECK(For(policy, 0) == std::vector<DeviceId>{kKeyboardDeviceIdP1});

    fable2::coop::NoteWorldSample(true, fable2::coop::NowMs());
    CHECK(For(policy, 1) == std::vector<DeviceId>{static_cast<DeviceId>(0x11)});
  }

  SECTION("coop_join_in_game_only = false opts out of the gate") {
    ResetState("P1:keyboard,P2:gamepad1");
    fable2::config::TestValues().coop_join_in_game_only = false;
    policy.OnDevicesChanged(devices);

    CHECK(For(policy, 1) == std::vector<DeviceId>{static_cast<DeviceId>(0x11)});
  }
}

TEST_CASE("the assignment cache follows the cvar") {
  SECTION("a changed cvar is re-parsed, so the console can retarget a player") {
    ResetState("P1:keyboard,P2:gamepad1");
    CHECK(fable2::CurrentAssignment().player[0].keyboard);

    FLAGS_device_assignment_storage_() = "P1:gamepad2,P2:keyboard";
    CHECK_FALSE(fable2::CurrentAssignment().player[0].keyboard);
    CHECK(fable2::CurrentAssignment().player[0].gamepad_ordinal == 1);
    CHECK(fable2::CurrentAssignment().player[1].keyboard);
  }

  SECTION("the keyboard is only shared when both players picked it") {
    // The rule the whole "who gets the main map and the mouse" question hangs
    // on: a single keyboard player, whichever one, is THE keyboard player.
    ResetState("P1:keyboard,P2:keyboard");
    CHECK(fable2::KeyboardIsShared());
    CHECK(fable2::KeyboardP2IsRouted());

    FLAGS_device_assignment_storage_() = "P1:gamepad1,P2:keyboard";
    CHECK_FALSE(fable2::KeyboardIsShared());
    CHECK(fable2::KeyboardP2IsRouted());
    CHECK_FALSE(fable2::KeyboardP1IsRouted());

    FLAGS_device_assignment_storage_() = "P1:keyboard,P2:gamepad1";
    CHECK_FALSE(fable2::KeyboardIsShared());
    CHECK_FALSE(fable2::KeyboardP2IsRouted());
    CHECK(fable2::KeyboardP1IsRouted());

    FLAGS_device_assignment_storage_() = "P1:gamepad1,P2:gamepad2";
    CHECK_FALSE(fable2::KeyboardIsShared());
    CHECK_FALSE(fable2::KeyboardP2IsRouted());
  }

  SECTION("nothing is shared or routed to player 2 outside co-op") {
    ResetState("P1:keyboard,P2:keyboard");
    fable2::config::TestValues().enable_coop = false;
    CHECK_FALSE(fable2::KeyboardIsShared());
    CHECK_FALSE(fable2::KeyboardP2IsRouted());
  }

  SECTION("KeyboardP1IsRouted is always true outside co-op") {
    // Single-player keeps the SDK's SlotAssignment, which sends every synthetic
    // device to user 0, so the keyboard pad is always in use there.
    ResetState("P1:gamepad1,P2:gamepad2");
    fable2::config::TestValues().enable_coop = false;
    CHECK(fable2::KeyboardP1IsRouted());

    fable2::config::TestValues().enable_coop = true;
    CHECK_FALSE(fable2::KeyboardP1IsRouted());

    FLAGS_device_assignment_storage_() = "P1:keyboard,P2:gamepad1";
    CHECK(fable2::KeyboardP1IsRouted());
  }
}

TEST_CASE("the guest user the prompts follow") {
  // A keycap names a key, so it is the keyboard player's device that decides
  // whether the prompts show keys at all (and which device the in-game cards
  // read). Player 1 on a pad with player 2 on the keyboard is the case that
  // used to ask player 1 and show a pad prompt to the person holding keys.
  SECTION("is player 1 outside co-op, whatever the assignment says") {
    ResetState("P1:gamepad1,P2:keyboard");
    fable2::config::TestValues().enable_coop = false;
    CHECK(fable2::PromptPlayerIndex() == 0u);
  }

  SECTION("is player 2 when player 2 is the only one on the keyboard") {
    ResetState("P1:gamepad1,P2:keyboard");
    CHECK(fable2::PromptPlayerIndex() == 1u);
  }

  SECTION("is player 1 whenever player 1 has the keyboard, shared or not") {
    ResetState("P1:keyboard,P2:gamepad1");
    CHECK(fable2::PromptPlayerIndex() == 0u);
    FLAGS_device_assignment_storage_() = "P1:keyboard,P2:keyboard";
    CHECK(fable2::PromptPlayerIndex() == 0u);
  }

  SECTION("is player 1 when neither player is on the keyboard") {
    ResetState("P1:gamepad1,P2:gamepad2");
    CHECK(fable2::PromptPlayerIndex() == 0u);
  }
}
