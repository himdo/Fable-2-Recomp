// Synthetic standalone test for co-op input routing: the device_assignment
// parser and the CoopDeviceAssignment policy (src/input/device_routing.h), plus
// the "gameplay is running" gate that keeps player 2 off the front end
// (src/input/coop_gate.h). No game, GPU, SDL or audio device needed.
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

#include "catch_amalgamated.hpp"

using fable2::Assignment;
using fable2::CoopDeviceAssignment;
using fable2::DescribeDevice;
using fable2::kKeyboardDeviceIdP1;
using fable2::kKeyboardDeviceIdP2;
using fable2::ParseAssignment;
using fable2::ParsePlayerDevice;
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
  FLAGS_device_assignment_storage_() = assignment;
  fable2::coop::Reset();
}

std::vector<DeviceId> For(const CoopDeviceAssignment& policy, uint32_t user) {
  std::vector<DeviceId> out;
  policy.DevicesForUser(user, out);
  return out;
}

}  // namespace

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

  SECTION("a sample that did not see gameplay does not open it") {
    fable2::coop::Reset();
    fable2::coop::NoteWorldTop(false, 1000);
    CHECK_FALSE(fable2::coop::GameplayActive(1000));
  }

  SECTION("opens on a sample that saw gameplay") {
    fable2::coop::Reset();
    fable2::coop::NoteWorldTop(true, 1000);
    CHECK(fable2::coop::GameplayActive(1000));
  }

  SECTION("decays, so going back to the menu closes it again") {
    fable2::coop::Reset();
    fable2::coop::NoteWorldTop(true, 1000);
    // Still open just inside the window: a frame hitch must not drop player 2.
    CHECK(fable2::coop::GameplayActive(1000 + fable2::coop::kSampleStaleMs - 1));
    CHECK_FALSE(fable2::coop::GameplayActive(1000 + fable2::coop::kSampleStaleMs));
  }

  SECTION("the stale window leaves room for several missed samples") {
    // fable2_photo_mode.h samples every 250 ms; the window has to be a
    // comfortable multiple of that or an ordinary hitch would disconnect
    // player 2 mid-fight.
    CHECK(fable2::coop::kSampleStaleMs >= 4 * 250);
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
    fable2::coop::NoteWorldTop(true, fable2::coop::NowMs());
    policy.OnDevicesChanged(devices);

    CHECK(For(policy, 0) == std::vector<DeviceId>{kKeyboardDeviceIdP1});
    CHECK(For(policy, 1) == std::vector<DeviceId>{static_cast<DeviceId>(0x22)});
  }

  SECTION("two players on one keyboard get the two different synthetic pads") {
    ResetState("P1:keyboard,P2:keyboard");
    fable2::coop::NoteWorldTop(true, fable2::coop::NowMs());
    policy.OnDevicesChanged(devices);

    CHECK(For(policy, 0) == std::vector<DeviceId>{kKeyboardDeviceIdP1});
    CHECK(For(policy, 1) == std::vector<DeviceId>{kKeyboardDeviceIdP2});
  }

  SECTION("exactly one device per player, so nothing has to be merged") {
    ResetState("P1:gamepad1,P2:gamepad2");
    fable2::coop::NoteWorldTop(true, fable2::coop::NowMs());
    policy.OnDevicesChanged(devices);

    CHECK(For(policy, 0).size() == 1);
    CHECK(For(policy, 1).size() == 1);
  }

  SECTION("users 2 and 3 are never connected: Fable 2 co-op is two players") {
    ResetState("P1:keyboard,P2:gamepad1");
    fable2::coop::NoteWorldTop(true, fable2::coop::NowMs());
    policy.OnDevicesChanged(devices);

    CHECK(For(policy, 2).empty());
    CHECK(For(policy, 3).empty());
  }

  SECTION("a device that is not connected resolves to nothing, not to another one") {
    ResetState("P1:gamepad4,P2:gamepad1");
    fable2::coop::NoteWorldTop(true, fable2::coop::NowMs());
    policy.OnDevicesChanged(devices);

    CHECK(For(policy, 0).empty());  // no pad at ordinal 3
  }

  SECTION("player 2's keyboard pad resolves to nothing while it is not enumerated") {
    // keyboard_gamepad_map_p2 empty means the driver never enumerates the second
    // synthetic pad (src/input/keyboard_gamepad.h), and the guest then sees
    // player 2 as an unplugged controller rather than as player 1's keyboard.
    ResetState("P1:keyboard,P2:keyboard");
    fable2::coop::NoteWorldTop(true, fable2::coop::NowMs());
    policy.OnDevicesChanged({Synthetic(kKeyboardDeviceIdP1), Pad(0x11, 0)});

    CHECK(For(policy, 0) == std::vector<DeviceId>{kKeyboardDeviceIdP1});
    CHECK(For(policy, 1).empty());
  }

  SECTION("a synthetic device never answers a gamepad ordinal") {
    // Synthetic devices all share ordinal 0 (InputSystem::kSyntheticOrdinal), so
    // matching on the ordinal alone would hand player 2 the keyboard when they
    // asked for gamepad1.
    ResetState("P1:keyboard,P2:gamepad1");
    fable2::coop::NoteWorldTop(true, fable2::coop::NowMs());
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

    fable2::coop::NoteWorldTop(true, fable2::coop::NowMs());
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
