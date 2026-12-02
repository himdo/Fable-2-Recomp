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
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include <rex/cvar.h>
#include <rex/input/device_assignment.h>

REXCVAR_DECLARE(std::string, device_assignment);

namespace fable2 {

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
};

// player_idx: 0 = P1, 1 = P2. A missing or unrecognized entry defaults to
// keyboard, same as an empty config.
inline PlayerDevice ParsePlayerDevice(std::string_view config, int player_idx) {
  PlayerDevice result;

  std::string player_key = std::string("P") + std::to_string(player_idx + 1) + ":";
  size_t pos = config.find(player_key);
  if (pos == std::string_view::npos) return result;

  pos += player_key.size();
  size_t end = config.find(',', pos);
  if (end == std::string_view::npos) end = config.size();

  std::string_view device_str = config.substr(pos, end - pos);
  while (!device_str.empty() && (device_str.front() == ' ' || device_str.front() == '\t'))
    device_str.remove_prefix(1);
  while (!device_str.empty() && (device_str.back() == ' ' || device_str.back() == '\t'))
    device_str.remove_suffix(1);

  if (device_str == "keyboard") return result;
  for (int n = 1; n <= 4; n++) {
    if (device_str == std::string("gamepad") + std::to_string(n)) {
      result.keyboard = false;
      result.gamepad_ordinal = n - 1;
      return result;
    }
  }
  return result;  // unrecognized -> keyboard default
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
    if (user_index > 1) return;

    const PlayerDevice pd =
        ParsePlayerDevice(REXCVAR_GET(device_assignment), static_cast<int>(user_index));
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
