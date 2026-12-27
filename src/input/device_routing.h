// fable_2 - Co-op device assignment (which player uses which input device)
//
// The launcher writes the `device_assignment` cvar (seeded from
// fable2_config.toml [input], see fable2_config.h) as "P1:keyboard,P2:gamepad1"
// -- one entry per player, selecting either the synthetic keyboard pad
// (src/input/keyboard_gamepad.h) or a physical pad by its connection order
// ("gamepad1" = the first pad to connect, "gamepad2" the second, ...).
//
// The ReXGlue SDK ships one assignment policy, SlotAssignment
// (rex/input/device_assignment.h): every synthetic device feeds guest user 0,
// and physical pad ordinal N feeds guest user N. That is the right default
// for single-player (keyboard and the first pad both drive the one player),
// but it can neither split the keyboard across two players nor let a player
// pick a pad other than the one matching their user index. CoopDeviceAssignment
// is a second policy, swapped in only when co-op is enabled (see
// Fable2App::OnPreSetup in fable_2_app.h), that routes strictly by the
// `device_assignment` cvar instead: each guest user gets exactly the one
// device its player picked, so there is nothing to merge between players.
//
// "P1:keyboard,P2:keyboard" is a valid, supported setup, not a conflict: the
// two players get different synthetic devices (kKeyboardDeviceIdP1/P2) driven
// by different maps (keyboard_gamepad_map / keyboard_gamepad_map_p2), so two
// people can share one keyboard. Two players on the *same* gamepad ordinal is
// the only real conflict, and the launcher stops that at the source.
//
// Player 2 is additionally gated on gameplay actually running (coop_gate.h),
// so a press on player 2's pad can never reach Fable 2's front end and
// trigger the black main menu.
#pragma once

#include <cstdint>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

#include <rex/cvar.h>
#include <rex/input/device_assignment.h>

#include "coop_gate.h"
#include "fable2_config.h"  // enable_coop, coop_join_in_game_only

REXCVAR_DECLARE(std::string, device_assignment);

namespace fable2 {

// Fable 2's co-op is two players, so only guest users 0 and 1 are ever routed.
inline constexpr int kCoopPlayers = 2;

// Synthetic device ids for the two keyboard pads. P1's reuses the id the
// single-player driver has always used, so enabling co-op doesn't change
// which device a plain keyboard-only setup resolves to; P2 gets its own id
// so both can be enumerated (and routed to different guest users) at once.
inline constexpr rex::input::DeviceId kKeyboardDeviceIdP1{1ull << 60};
inline constexpr rex::input::DeviceId kKeyboardDeviceIdP2{1ull << 58};

// One player's device choice, parsed from the `device_assignment` cvar.
struct PlayerDevice {
  bool keyboard = true;
  int gamepad_ordinal = 0;  // 0-based; valid only when !keyboard ("gamepad1" -> 0)

  bool operator==(const PlayerDevice& other) const {
    return keyboard == other.keyboard &&
           (keyboard || gamepad_ordinal == other.gamepad_ordinal);
  }
};

// Both players' choices. Index 0 = P1, 1 = P2.
struct Assignment {
  PlayerDevice player[kCoopPlayers];
};

namespace input_routing_detail {

inline std::string_view Trim(std::string_view s) {
  while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
  while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) s.remove_suffix(1);
  return s;
}

inline std::string Lower(std::string_view s) {
  std::string out;
  out.reserve(s.size());
  for (char c : s) {
    out.push_back(c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c);
  }
  return out;
}

// "keyboard" / "gamepad1".."gamepad4". Anything else leaves `out` untouched
// and returns false, so the caller keeps its default.
inline bool ParseDeviceToken(std::string_view token, PlayerDevice& out) {
  const std::string lower = Lower(Trim(token));
  if (lower == "keyboard") {
    out.keyboard = true;
    out.gamepad_ordinal = 0;
    return true;
  }
  for (int n = 1; n <= 4; n++) {
    if (lower == "gamepad" + std::to_string(n)) {
      out.keyboard = false;
      out.gamepad_ordinal = n - 1;
      return true;
    }
  }
  return false;
}

}  // namespace input_routing_detail

// Parse the whole cvar: "P1:keyboard,P2:gamepad1". Split entry by entry (not
// by searching for "P1:" anywhere in the text, which would also match inside
// a stray token), case-insensitive on both halves. A missing, malformed or
// unrecognized entry keeps that player's default -- P1 keyboard, P2 the first
// gamepad -- which is also what an empty config gives.
inline Assignment ParseAssignment(std::string_view config) {
  namespace d = input_routing_detail;
  Assignment result;
  result.player[1].keyboard = false;
  result.player[1].gamepad_ordinal = 0;  // P2 defaults to "gamepad1"

  size_t pos = 0;
  while (pos <= config.size()) {
    size_t comma = config.find(',', pos);
    if (comma == std::string_view::npos) comma = config.size();
    const std::string_view entry = config.substr(pos, comma - pos);
    pos = comma + 1;

    const size_t colon = entry.find(':');
    if (colon == std::string_view::npos) continue;
    const std::string player = d::Lower(d::Trim(entry.substr(0, colon)));
    for (int i = 0; i < kCoopPlayers; i++) {
      if (player == "p" + std::to_string(i + 1)) {
        d::ParseDeviceToken(entry.substr(colon + 1), result.player[i]);
        break;
      }
    }
  }
  return result;
}

// player_idx: 0 = P1, 1 = P2. Kept as the single-player-facing spelling of
// ParseAssignment for callers that only care about one player.
inline PlayerDevice ParsePlayerDevice(std::string_view config, int player_idx) {
  if (player_idx < 0 || player_idx >= kCoopPlayers) return PlayerDevice{};
  return ParseAssignment(config).player[player_idx];
}

// Human-readable spelling of an assignment, for the startup log.
inline std::string DescribeDevice(const PlayerDevice& pd) {
  return pd.keyboard ? "keyboard" : "gamepad" + std::to_string(pd.gamepad_ordinal + 1);
}

// Spell an assignment back out as the cvar's own text.
inline std::string WriteAssignment(const Assignment& assignment) {
  return std::string{"P1:"} + DescribeDevice(assignment.player[0]) +
         ",P2:" + DescribeDevice(assignment.player[1]);
}

// One player's device on its own line (Values::player1_device), applied to a
// half of an assignment. An empty or unknown token leaves that player as the
// assignment says, which is ParseDeviceToken's own rule.
inline void ApplyDeviceToken(std::string_view token, PlayerDevice& out) {
  const std::string trimmed{input_routing_detail::Trim(token)};
  if (!trimmed.empty()) input_routing_detail::ParseDeviceToken(trimmed, out);
}

// A settings file may name each player's device on its own line: RecompLauncher
// shows one row per player, and a settings row writes whole values only, so it
// cannot build "P1:x,P2:y" out of two rows. Each token replaces that player's
// half of `assignment`; both empty leaves it exactly as written.
inline std::string ApplyDeviceOverrides(std::string_view assignment,
                                        std::string_view player1_device,
                                        std::string_view player2_device) {
  if (input_routing_detail::Trim(player1_device).empty() &&
      input_routing_detail::Trim(player2_device).empty()) {
    return std::string{assignment};
  }
  Assignment result = ParseAssignment(assignment);
  ApplyDeviceToken(player1_device, result.player[0]);
  ApplyDeviceToken(player2_device, result.player[1]);
  return WriteAssignment(result);
}

// The current assignment, re-parsed only when the cvar's text changes. This is
// read on the guest input path (once per poll per player), so it must not
// allocate per call; the cvar's text is *copied* into the cache rather than
// kept as a view into the cvar's live storage, which the console can rewrite
// under us.
inline Assignment CurrentAssignment() {
  static std::mutex mutex;
  static std::string cached_text;
  static Assignment cached;
  static bool primed = false;

  std::lock_guard<std::mutex> lock(mutex);
  const std::string& live = REXCVAR_GET(device_assignment);
  if (!primed || live != cached_text) {
    cached_text = live;
    cached = ParseAssignment(cached_text);
    primed = true;
  }
  return cached;
}

// Whether player 1's keyboard pad (kKeyboardDeviceIdP1) is routed to a guest
// user at all. With co-op off it always is (SlotAssignment sends every
// synthetic device to user 0); with co-op on only the players who picked
// "keyboard" get a keyboard device, and P2's is a different id. The keyboard
// driver uses this to decide whether its pad state is wanted -- its host-side
// hotkeys (F4/F5, photo mode, keycap prompts) run either way.
inline bool KeyboardP1IsRouted() {
  if (!fable2::config::Get().enable_coop) return true;
  return CurrentAssignment().player[0].keyboard;
}

// Whether player 2's keyboard pad (kKeyboardDeviceIdP2) is routed at all:
// co-op is on and player 2 picked "keyboard".
inline bool KeyboardP2IsRouted() {
  if (!fable2::config::Get().enable_coop) return false;
  return CurrentAssignment().player[1].keyboard;
}

// The guest user whose most recently used device decides what the host's own
// prompts say -- the keycap swap outside co-op (src/core/fable2_keycap_swap.h)
// and the in-game dialogs (src/core/difficulty_dialog.h). That is the keyboard
// player, because a keycap only ever names a key: with co-op off, or with both
// players sharing the keyboard, that is player 1; when player 2 is the only
// one on the keyboard it is player 2, and asking player 1's pad instead would
// leave the one person reading keys looking at buttons.
inline uint32_t PromptPlayerIndex() {
  if (!fable2::config::Get().enable_coop) return 0;
  const Assignment assignment = CurrentAssignment();
  return (!assignment.player[0].keyboard && assignment.player[1].keyboard) ? 1u : 0u;
}

// Both players picked the keyboard, so the one keyboard has to carry two
// players. This is the ONLY setup in which player 2 has a map of their own
// (keyboard_gamepad_map_p2, the numpad layout) and no mouse.
//
// With a single keyboard player -- whichever of the two it is -- there is
// nothing to share: that player is "the" keyboard player and gets the
// ordinary keyboard_gamepad_map, the mouse look, the cursor hiding and the
// aim swap, exactly as in single-player. Splitting the keyboard only to leave
// player 2 on a numpad with no mouse, while nobody used the main map, is what
// the review called out.
inline bool KeyboardIsShared() {
  if (!fable2::config::Get().enable_coop) return false;
  const Assignment assignment = CurrentAssignment();
  return assignment.player[0].keyboard && assignment.player[1].keyboard;
}

// Device-assignment policy for co-op: user 0 (P1) and user 1 (P2) each get
// exactly the device `device_assignment` picked for them; users 2/3 (Fable 2
// co-op is two players) always report not connected.
class CoopDeviceAssignment final : public rex::input::DeviceAssignment {
 public:
  void OnDevicesChanged(const std::vector<rex::input::DeviceInfo>& devices) override {
    devices_ = devices;
  }

  void DevicesForUser(uint32_t user_index, std::vector<rex::input::DeviceId>& out) const override {
    out.clear();
    if (user_index >= static_cast<uint32_t>(kCoopPlayers)) return;

    // Player 2 stays disconnected outside gameplay (coop_gate.h): a press
    // from guest user 1 in the front end is what makes the main menu go
    // black. coop_join_in_game_only = false opts out of the gate.
    if (user_index == 1 && fable2::config::Get().coop_join_in_game_only &&
        !fable2::coop::GameplayActive()) {
      return;
    }

    // Injection pads go to player 1 whatever they picked. These are the
    // synthetic devices that are nobody's chosen device: the developer
    // console's own pad (`pad`, `boot`, tools/run_scenario.py) and, in debug
    // builds, the remote-control pad. Routing strictly by device_assignment
    // handed them to nobody, so with co-op on the console silently stopped
    // driving the game -- `boot slot 1` reported "the main menu did not take
    // Down". Matching on "synthetic and not a keyboard pad" rather than on an
    // id keeps that true if another one is ever added. They report nothing
    // unless a command is injecting, so they cannot fight the player's device.
    if (user_index == 0) {
      for (const auto& d : devices_) {
        if (d.synthetic && d.id != kKeyboardDeviceIdP1 && d.id != kKeyboardDeviceIdP2)
          out.push_back(d.id);
      }
    }

    const PlayerDevice pd = CurrentAssignment().player[user_index];
    if (pd.keyboard) {
      const rex::input::DeviceId want =
          user_index == 0 ? kKeyboardDeviceIdP1 : kKeyboardDeviceIdP2;
      for (const auto& d : devices_) {
        if (d.id == want) {
          out.push_back(d.id);
          return;
        }
      }
      return;
    }

    for (const auto& d : devices_) {
      if (!d.synthetic && static_cast<int>(d.ordinal) == pd.gamepad_ordinal) {
        out.push_back(d.id);
        return;
      }
    }
  }

 private:
  std::vector<rex::input::DeviceInfo> devices_;
};

}  // namespace fable2
