// fable_2 - Keyboard -> guest gamepad input bridge
//
// ReXGlue's guest input path is:
//   game (PPC) -> __imp__XamInputGetState -> rex::input::InputSystem::GetState
//   -> each InputDriver::GetDeviceState -> MergeInto (buttons OR, triggers max)
//
// The SDK ships an SDL driver (real gamepads) plus a NOP stand-in. This file
// adds one more driver: a *synthetic* "keyboard gamepad". Synthetic devices
// are routed to guest user 0 by the default assignment and are OR-merged with
// the physical pad, so holding a mapped key injects the corresponding guest
// button on top of whatever the real pad reports (see state_merge.h /
// device_assignment.h). The physical pad keeps working; the keyboard just
// adds buttons.
//
// The keyboard mapping is data-driven via the `keyboard_gamepad_map` cvar
// (defined in main.cpp): "Key:Button,Key:Button,..." where Key is a host key
// name understood by rex::ui::ParseVirtualKey ("E", "Space", "LeftShift", ...)
// or a mouse-button name ("LMB"/"RMB"/"MMB", plus "XMB1"/"XMB2" for the side
// buttons; mouse names are also accepted case-insensitively, see
// input_detail::ParseKey). Mouse-button state is polled with the same
// host-key read as keyboard keys (src/input/host_keys.h: GetAsyncKeyState on
// Windows, SDL3 elsewhere). Button is a guest gamepad
// button name (A/B/X/Y/LB/RB/LT/RT/Up/Down/Left/Right/Start/Back/L3/R3/
// StickUp/StickDown/StickLeft/StickRight, plus RStickUp/RStickDown/
// RStickLeft/RStickRight for the camera stick -- the only camera player 2 can
// have in co-op, where the mouse stays with player 1).
// The cvar's default is seeded from fable2_config.toml [input] at startup
// (src/core/fable2_config.{h,cpp} + Fable2App::OnPostInitLogging), so remapping
// can be done in the config file without a rebuild or CLI arg.
//
// The mouse is mapped to the right stick (camera look) via the `mouse_look`
// and `mouse_look_scale` cvars (defaults seeded from fable2_config.toml
// [input] at startup, same as the keyboard map above). The cursor is recentered to the window center
// every poll and that frame's movement is consumed, so the camera rotates
// continuously and the cursor never wanders or hits the screen edge.

#pragma once

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>

#include <rex/cvar.h>
#include <rex/input/input.h>
#include <rex/input/input_driver.h>
#include <rex/input/input_system.h>
#include <rex/logging/macros.h>  // REXSYS_WARN (empty player 2 map)
#include <rex/runtime.h>
#include <rex/ui/virtual_key.h>
#include <rex/ui/keybinds.h>

#include "fable2_config.h"  // direct_mouse_look toggle
#include "../core/fable2_keycap_swap.h"  // real-time keycap prompt swap
#include "device_routing.h"  // kKeyboardDeviceIdP1/P2, co-op device_assignment parsing
#include "host_pad.h"       // XInput read of real controllers (controller priority)
#include "mouse_aim.h"      // aim stick swap (mouse -> left stick while aiming)
#include "mouse_diag.h"     // fable2_mouse.log + `f2 mouse inject` movement
#include "mouse_direct.h"   // direct mouse camera (mouse_look_mode = "direct")
#include "mouse_look.h"     // fable2::mouselook (accumulates the mouse delta)
#include "mouse_stick.h"    // velocity window + deadzone compensation
#include "../core/fable2_bench_route.h"  // marking a benchmark route
#include "../core/fable2_bench_state.h"  // a running benchmark blocks every key
#include "photo_mode_state.h"  // fable2::photomode (hotkeys, RMB-drag look)
#include "pubgame_cursor.h"    // the pub games' mouse cursor
#include "../core/hotfunc/difficulty/difficulty.h"  // F8: the difficulty cards

#include "host_keys.h"  // Win32 / SDL3 host key, mouse and window-focus reads

// Declared here, defined in main.cpp (REXCVAR_DEFINE_* must live in a .cpp).
REXCVAR_DECLARE(std::string, keyboard_gamepad_map);
REXCVAR_DECLARE(std::string, keyboard_gamepad_map_p2);
REXCVAR_DECLARE(bool, mouse_look);
REXCVAR_DECLARE(bool, pubgame_mouse_cursor);
REXCVAR_DECLARE(std::string, pubgame_key_map);
REXCVAR_DECLARE(bool, mouse_controller_priority);
REXCVAR_DECLARE(int32_t, mouse_look_scale);
REXCVAR_DECLARE(bool, mouse_look_smoothing);
REXCVAR_DECLARE(int32_t, mouse_look_window_ms);
REXCVAR_DECLARE(std::string, mouse_look_mode);
REXCVAR_DECLARE(std::string, mouse_unlock_key);
REXCVAR_DECLARE(std::string, mouse_aim_mode);
REXCVAR_DECLARE(int32_t, mouse_aim_scale);
REXCVAR_DECLARE(std::string, mouse_aim_input);
REXCVAR_DECLARE(double, mouse_aim_sens);
REXCVAR_DECLARE(double, mouse_aim_y_ratio);
REXCVAR_DECLARE(bool, mouse_aim_invert_y);

namespace fable2 {

// Bring the SDK input types into scope so the driver overrides below read
// cleanly. (X_STATUS / X_RESULT live in rex::; the rest in rex::input::.)
using rex::X_RESULT;
using rex::X_STATUS;
using rex::input::DeviceId;
using rex::input::DeviceInfo;
using rex::input::X_INPUT_CAPABILITIES;
using rex::input::X_INPUT_KEYSTROKE;
using rex::input::X_INPUT_STATE;
using rex::input::X_INPUT_VIBRATION;
using rex::input::XINPUT_DEVTYPE_GAMEPAD;
using rex::input::X_INPUT_CAPS_FFB_SUPPORTED;

namespace input_detail {

// Full thumbstick deflection (XInput range is -32768..32767).
constexpr int32_t kStickMax = 32767;

inline int32_t ClampStick(int32_t v) {
  if (v > kStickMax) return kStickMax;
  if (v < -kStickMax) return -kStickMax;
  return v;
}

// Mouse displacement since the last poll (screen pixels, y down) -> right
// stick. Fable 2 inverts Y, so mouse-up (dy < 0) maps to +ry (look up).
// Returns true when an axis hit full deflection, i.e. some of the movement
// was lost to the stick's range.
inline bool MouseToStick(int32_t dx, int32_t dy, int32_t scale, int32_t& rx, int32_t& ry) {
  const int64_t x = static_cast<int64_t>(dx) * scale;
  const int64_t y = -static_cast<int64_t>(dy) * scale;
  rx = static_cast<int32_t>(std::clamp<int64_t>(x, -kStickMax, kStickMax));
  ry = static_cast<int32_t>(std::clamp<int64_t>(y, -kStickMax, kStickMax));
  return rx != x || ry != y;
}

// One host-key -> guest-input binding. Exactly one of button/trigger/axis
// is set.
struct Mapping {
  uint16_t vk = 0;       // host virtual-key code (0 == invalid)
  uint16_t button = 0;   // guest X_INPUT_GAMEPAD_* button mask
  char trigger = 0;      // 0 = not a trigger, 'L' = left, 'R' = right
  // 0 = not an axis, 1 = left-stick X, 2 = left-stick Y,
  // 3 = right-stick X, 4 = right-stick Y
  int8_t axis = 0;
  int8_t axis_sign = 0;  // +1 / -1 deflection direction for the axis
  bool valid() const { return button != 0 || trigger != 0 || axis != 0; }
};

// Case-insensitive guest-input name -> mapping fragment. Recognizes buttons,
// triggers, and left-stick axis names. Unknown names reset the fragment to
// invalid.
inline void FillGuestTarget(Mapping& m, std::string_view name) {
  auto upper = [](char c) { return static_cast<char>(std::toupper(static_cast<unsigned char>(c))); };
  std::string_view n = name;
  while (!n.empty() && (n.front() == ' ' || n.front() == '\t')) n.remove_prefix(1);
  while (!n.empty() && (n.back() == ' ' || n.back() == '\t')) n.remove_suffix(1);
  std::string u;
  u.reserve(n.size());
  for (char c : n) u.push_back(upper(c));

  using B = rex::input::X_INPUT_GAMEPAD_BUTTON;
  if (u == "A") {
    m.button = B::X_INPUT_GAMEPAD_A;
  } else if (u == "B") {
    m.button = B::X_INPUT_GAMEPAD_B;
  } else if (u == "X") {
    m.button = B::X_INPUT_GAMEPAD_X;
  } else if (u == "Y") {
    m.button = B::X_INPUT_GAMEPAD_Y;
  } else if (u == "LB" || u == "LSHOULDER") {
    m.button = B::X_INPUT_GAMEPAD_LEFT_SHOULDER;
  } else if (u == "RB" || u == "RSHOULDER") {
    m.button = B::X_INPUT_GAMEPAD_RIGHT_SHOULDER;
  } else if (u == "UP" || u == "DUP") {
    m.button = B::X_INPUT_GAMEPAD_DPAD_UP;
  } else if (u == "DOWN" || u == "DDOWN") {
    m.button = B::X_INPUT_GAMEPAD_DPAD_DOWN;
  } else if (u == "LEFT" || u == "DLEFT") {
    m.button = B::X_INPUT_GAMEPAD_DPAD_LEFT;
  } else if (u == "RIGHT" || u == "DRIGHT") {
    m.button = B::X_INPUT_GAMEPAD_DPAD_RIGHT;
  } else if (u == "START" || u == "PAUSE") {
    m.button = B::X_INPUT_GAMEPAD_START;
  } else if (u == "BACK" || u == "VIEW" || u == "SELECT") {
    m.button = B::X_INPUT_GAMEPAD_BACK;
  } else if (u == "L3" || u == "LTHUMB") {
    m.button = B::X_INPUT_GAMEPAD_LEFT_THUMB;
  } else if (u == "R3" || u == "RTHUMB") {
    m.button = B::X_INPUT_GAMEPAD_RIGHT_THUMB;
  } else if (u == "LT" || u == "LTRIGGER") {
    m.trigger = 'L';
  } else if (u == "RT" || u == "RTRIGGER") {
    m.trigger = 'R';
  // Left stick axes. lx negative = left (standard). Fable 2 reads ly positive
  // as forward/up (opposite of the standard XInput "ly negative = up"), so the
  // Y signs are flipped to match the game's expectation.
  } else if (u == "STICKUP" || u == "LU") {
    m.axis = 2; m.axis_sign = 1;
  } else if (u == "STICKDOWN" || u == "LD") {
    m.axis = 2; m.axis_sign = -1;
  } else if (u == "STICKLEFT" || u == "LL") {
    m.axis = 1; m.axis_sign = -1;
  } else if (u == "STICKRIGHT" || u == "LR") {
    m.axis = 1; m.axis_sign = 1;
  // Right stick (camera). Player 1 normally gets this from the mouse, but
  // player 2 in co-op has no mouse (src/input/device_routing.h), so the camera
  // has to be bindable to keys. Same Y convention as the left stick above.
  } else if (u == "RSTICKUP" || u == "RU") {
    m.axis = 4; m.axis_sign = 1;
  } else if (u == "RSTICKDOWN" || u == "RD") {
    m.axis = 4; m.axis_sign = -1;
  } else if (u == "RSTICKLEFT" || u == "RL") {
    m.axis = 3; m.axis_sign = -1;
  } else if (u == "RSTICKRIGHT" || u == "RR") {
    m.axis = 3; m.axis_sign = 1;
  } else {
    m = Mapping{};  // unknown -> invalid
  }
}

// Case-insensitive upper helper (shared by the name parsers below).
inline std::string ToUpper(std::string_view s) {
  std::string u;
  u.reserve(s.size());
  for (char c : s) u.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(c))));
  return u;
}

// Host key-name -> VirtualKey. The SDK table (rex::ui::ParseVirtualKey) is
// authoritative and already recognizes LMB/RMB/MMB; this fallback additionally
// accepts mouse-button names case-insensitively ("lmb") and covers the side
// buttons the SDK table does not spell out (VK_XBUTTON1/2). Returns kNone when
// the name is not a known key.
inline rex::ui::VirtualKey ParseKey(std::string_view name) {
  // Tolerate stray spaces/tabs around the name ("LMB", " LMB ").
  while (!name.empty() && (name.front() == ' ' || name.front() == '\t')) name.remove_prefix(1);
  while (!name.empty() && (name.back() == ' ' || name.back() == '\t')) name.remove_suffix(1);
  auto vk = rex::ui::ParseVirtualKey(name);
  if (vk != rex::ui::VirtualKey::kNone) return vk;
  using V = rex::ui::VirtualKey;
  std::string u = ToUpper(name);
  if (u == "LMB" || u == "LEFTMOUSE") return V::kLButton;   // VK_LBUTTON
  if (u == "RMB" || u == "RIGHTMOUSE") return V::kRButton;  // VK_RBUTTON
  if (u == "MMB" || u == "MIDDLEMOUSE") return V::kMButton;  // VK_MBUTTON
  if (u == "XMB1" || u == "XBUTTON1" || u == "SIDEBUTTON1")
    return V::kXButton1;  // mouse side button 1
  if (u == "XMB2" || u == "XBUTTON2" || u == "SIDEBUTTON2")
    return V::kXButton2;  // mouse side button 2
  return V::kNone;
}

// Parse "Key:Button,Key:Button,...". Entries whose key or target name does not
// parse are skipped. Returns an empty vector on empty input.
inline std::vector<Mapping> ParseMap(std::string_view text) {
  std::vector<Mapping> out;
  size_t start = 0;
  while (start <= text.size()) {
    size_t comma = text.find(',', start);
    std::string_view entry =
        text.substr(start, comma == std::string_view::npos ? std::string_view::npos : comma - start);
    if (!entry.empty()) {
      size_t colon = entry.find(':');
      if (colon != std::string_view::npos) {
        auto vk = ParseKey(entry.substr(0, colon));
        if (vk != rex::ui::VirtualKey::kNone) {
          Mapping m;
          m.vk = static_cast<uint16_t>(vk);
          FillGuestTarget(m, entry.substr(colon + 1));
          if (m.valid()) out.push_back(m);
        }
      }
    }
    if (comma == std::string_view::npos) break;
    start = comma + 1;
  }
  return out;
}

}  // namespace input_detail

/// Synthetic device that exposes held host keys as guest gamepad buttons.
class KeyboardGamepadDriver final : public rex::input::InputDriver {
 public:
  // InputDriver's constructor is protected, so expose a public one.
  KeyboardGamepadDriver(rex::ui::Window* window, size_t window_z_order)
      : rex::input::InputDriver(window, window_z_order) {}

  ~KeyboardGamepadDriver() override {
    if (cursor_hidden_) {
      if (rex::ui::Window* w = GameWindow())
        w->SetCursorVisibility(rex::ui::Window::CursorVisibility::kVisible);
      cursor_hidden_ = false;
    }
  }

  X_STATUS Setup() override { return X_STATUS_SUCCESS; }

  void EnumerateDevices(std::vector<DeviceInfo>& out) override {
    RefreshBindings();
    // The SDK calls this on every poll (InputSystem::GetState -> RefreshDevices),
    // whatever the assignment says, which is the one place the host-side keys are
    // guaranteed to be pumped even when nobody is routed to the keyboard pad --
    // the co-op "two gamepads" case, where GetDeviceState(kKeyboardDeviceIdP1) is
    // never called. See PollHostHotkeys.
    PollHostHotkeys();
    WarnOnceIfPlayer2KeyboardIsEmpty();
    // KeyboardP1IsRouted: in co-op this pad only exists for the player who
    // picked "keyboard". With player 1 on a gamepad it would otherwise be
    // enumerated (mouse_look alone is enough) and then routed to nobody -- a
    // device in the list that no guest user can ever read.
    if (fable2::KeyboardP1IsRouted() && (!bindings_.empty() || REXCVAR_GET(mouse_look))) {
      DeviceInfo info;
      info.id = kKeyboardDeviceIdP1;
      info.name = "Keyboard/Mouse (gamepad)";
      info.guid = "fable2-keyboard-gamepad";
      // Routed to guest user 0 by the default assignment (single-player), or
      // to whichever player `device_assignment` picked (co-op, see
      // device_routing.h).
      info.synthetic = true;
      out.push_back(info);
    }
    // P2's keyboard pad only exists in co-op, for a player 2 who picked the
    // keyboard. Which map has to carry a binding depends on whether the
    // keyboard is shared: with both players on it, player 2 drives their own
    // keyboard_gamepad_map_p2 (an empty one deliberately disables keyboard
    // control for player 2); as the only keyboard player they drive the
    // ordinary map, mouse included, so that is the one that has to exist.
    const bool shared_keyboard = fable2::KeyboardIsShared();
    if (fable2::KeyboardP2IsRouted() &&
        (shared_keyboard ? !bindings_p2_.empty()
                         : (!bindings_.empty() || REXCVAR_GET(mouse_look)))) {
      DeviceInfo info2;
      info2.id = kKeyboardDeviceIdP2;
      info2.name = shared_keyboard ? "Keyboard (P2 gamepad)" : "Keyboard/Mouse (gamepad)";
      info2.guid = "fable2-keyboard-gamepad-p2";
      info2.synthetic = true;
      out.push_back(info2);
    }
  }

  X_RESULT GetDeviceState(DeviceId id, X_INPUT_STATE* out_state) override {
    // Player 2's own map (and no mouse) is for the shared keyboard only. When
    // player 2 is the ONLY keyboard player they are the keyboard player: same
    // map, same mouse look, same cursor hiding, same aim swap -- which is why
    // this falls through into the path below instead of GetP2DeviceState.
    if (id == kKeyboardDeviceIdP2 && fable2::KeyboardIsShared())
      return GetP2DeviceState(out_state);
    if (id != kKeyboardDeviceIdP1 && id != kKeyboardDeviceIdP2)
      return X_ERROR_DEVICE_NOT_CONNECTED;
    RefreshBindings();

    uint16_t buttons = 0;
    uint8_t left_trigger = 0;
    uint8_t right_trigger = 0;
    int32_t lx = 0;
    int32_t ly = 0;
    int32_t rx = 0;
    int32_t ry = 0;
    // Right-stick keys (RStickUp/... in the map), kept apart from rx/ry because
    // the mouse path below *assigns* those rather than adding to them. Merged
    // back in once the mouse is done, so a player who binds camera keys and
    // also sweeps the mouse gets both.
    int32_t key_rx = 0;
    int32_t key_ry = 0;
    rex::ui::Window* win = GameWindow();
    // The host-side keys (F4/F5, the keycap swap, the photo-mode and difficulty
    // hotkeys) and the window-focus read live in PollHostHotkeys, which
    // EnumerateDevices has already run this poll -- so they also work when
    // player 1 is on a pad and this function is never called. Calling it again
    // here is a no-op within the same poll and keeps single-player behaviour
    // identical.
    PollHostHotkeys();
    const bool focused = host_focused_;
    const uint16_t unlock_vk = unlock_vk_;
    const bool has_unlock_key = unlock_vk != 0;
    const bool photo = fable2::photomode::active();
    // A pub game table is open (src/input/pubgame_cursor.h): the mouse is a
    // cursor for the game's movie instead of the camera.
    const bool pub_cursor = REXCVAR_GET(pubgame_mouse_cursor) && !photo &&
                            fable2::pubgame::Active(fable2::pubgame::NowUs());

    // Controller priority (see ControllerRecentlyUsed): while a real
    // controller is in use, mouse buttons and movement are taken to come from
    // a tool such as Steam's Desktop layout (A = left click, B = right click,
    // sticks = cursor) and are ignored.
    const bool controller_priority =
        REXCVAR_GET(mouse_controller_priority) && ControllerRecentlyUsed();

    // While the debug menu is open, clicks and typing belong to the menu.
    // aim_key_held: a key bound to pad Y (the ranged aim button, RMB by
    // default) is held; the "rmb" signal of the aim stick swap.
    // Pub games: where the cursor is (for the movie's hover and pointer). Mouse
    // buttons only count while it's over the window.
    bool pub_inside = false;
    if (pub_cursor && focused && !console_open_) {
      const hostkeys::CursorSample s = hostkeys::SampleCursor(win);
      float nx = 0.5f, ny = 0.5f, aspect = 16.0f / 9.0f;
      if (s.ok && s.width > 0 && s.height > 0) {
        nx = static_cast<float>(s.x) / static_cast<float>(s.width);
        ny = static_cast<float>(s.y) / static_cast<float>(s.height);
        aspect = static_cast<float>(s.width) / static_cast<float>(s.height);
        pub_inside = s.x >= 0 && s.y >= 0 && s.x < s.width && s.y < s.height;
      }
      fable2::pubgame::Publish(nx, ny, aspect, pub_inside);
    }
    fable2::pubgame::State().pointer_allowed.store(!controller_priority,
                                                   std::memory_order_relaxed);

    bool aim_key_held = false;
    bool pub_mouse_a = false;  // a mouse button sending A is held at a table
    bool pub_mouse_held = false, pub_key_held = false;  // what was used at a table
    if (focused && !console_open_ && !photo) {
      // At a table the keys follow the table key map (pubgame_key_map over the
      // normal map: LMB = A, RMB = B, ... by default).
      for (const auto& m : pub_cursor ? table_bindings_ : bindings_) {
        if (has_unlock_key && m.vk == unlock_vk) continue;  // not gamepad input
        if (controller_priority && IsMouseButton(m.vk)) continue;
        if (pub_cursor && !pub_inside && IsMouseButton(m.vk)) continue;
        if (!hostkeys::KeyHeld(m.vk)) continue;  // not held
        if (pub_cursor) (IsMouseButton(m.vk) ? pub_mouse_held : pub_key_held) = true;
        if (m.button != 0) {
          buttons |= m.button;
          if (pub_cursor && IsMouseButton(m.vk) &&
              (m.button & rex::input::X_INPUT_GAMEPAD_BUTTON::X_INPUT_GAMEPAD_A) != 0)
            pub_mouse_a = true;
          if (m.button == rex::input::X_INPUT_GAMEPAD_BUTTON::X_INPUT_GAMEPAD_Y) aim_key_held = true;
        } else if (m.trigger == 'L') {
          left_trigger = 0xFF;
        } else if (m.trigger == 'R') {
          right_trigger = 0xFF;
        } else if (m.axis == 1) {
          lx += m.axis_sign * input_detail::kStickMax;
        } else if (m.axis == 2) {
          ly += m.axis_sign * input_detail::kStickMax;
        } else if (m.axis == 3) {
          key_rx += m.axis_sign * input_detail::kStickMax;
        } else if (m.axis == 4) {
          key_ry += m.axis_sign * input_detail::kStickMax;
        }
      }
    }
    fable2::pubgame::State().mouse_a.store(pub_mouse_a, std::memory_order_relaxed);
    if (pub_key_held || pub_mouse_held) {
      const int64_t now = fable2::pubgame::NowUs();
      if (pub_key_held) fable2::pubgame::State().last_key_us.store(now, std::memory_order_relaxed);
      if (pub_mouse_held) fable2::pubgame::State().last_move_us.store(now, std::memory_order_relaxed);
    }
    // Clamp (opposing keys cancel; two same-direction keys can't exceed it).
    lx = input_detail::ClampStick(lx);
    ly = input_detail::ClampStick(ly);
    key_rx = input_detail::ClampStick(key_rx);
    key_ry = input_detail::ClampStick(key_ry);

    // Mouse -> right stick (camera look) with cursor recentering + hiding:
    // the cursor is pinned to the window center each poll (that frame's
    // movement is consumed, so the camera rotates continuously and never hits
    // the screen edge). We gate on the game window being focused (so alt-tabbing
    // away releases the lock) and on the debug menu being closed (F4) so the
    // cursor is free while the menu is open. Fable 2 inverts Y, so mouse-up
    // (dy<0) maps to +ry (look up).
    bool looking = focused && REXCVAR_GET(mouse_look) && !console_open_ && !pub_cursor;
    if (photo) {
      // Start a look drag only when the right button goes down over the game
      // (not over the panel); keep it until the button is released.
      const bool rmb = focused && hostkeys::KeyHeld(VK_RBUTTON);
      if (rmb && !photo_rmb_prev_ &&
          !fable2::photomode::ui_wants_mouse().load(std::memory_order_relaxed))
        photo_dragging_ = true;
      if (!rmb) photo_dragging_ = false;
      photo_rmb_prev_ = rmb;
      looking = photo_dragging_ && !console_open_;
    } else {
      photo_dragging_ = false;
      photo_rmb_prev_ = false;
    }

    // Hide/restore the cursor via the SDK Window. This is a thread-safe
    // "desired state" that the UI thread applies, so it actually takes effect
    // (raw ShowCursor from this guest thread was overwritten by the SDK's own
    // cursor management).
    // At a table with a patched movie the movie draws its own pointer, so the
    // Windows one is hidden while it's over the window (and not moved: it's free).
    const bool hide_cursor =
        looking || (pub_cursor && pub_inside && !controller_priority &&
                    fable2::pubgame::State().patched.load(std::memory_order_relaxed));
    if (hide_cursor && !cursor_hidden_) {
      win->SetCursorVisibility(rex::ui::Window::CursorVisibility::kHidden);
      cursor_hidden_ = true;
    } else if (!hide_cursor && cursor_hidden_ && win) {
      win->SetCursorVisibility(rex::ui::Window::CursorVisibility::kVisible);
      cursor_hidden_ = false;
    }

    // This poll's cursor displacement in screen pixels (dx>0 = right,
    // dy>0 = down). The direct-mouse-look path that fed
    // fable2_hook_direct_mouse_look stays disabled: the mouse always drives
    // the synthetic pad's right stick, so the game's own stick code moves the
    // camera.
    int32_t cur_dx = 0;
    int32_t cur_dy = 0;
    bool cursor_read = false;
    if (looking) {
      const hostkeys::CursorSample s = hostkeys::SampleCursor(win);
      if (s.ok && s.width > 0 && s.height > 0) {
        // The window moving or resizing (it does at startup) shifts the
        // centre under a still cursor; that isn't mouse movement. On Windows
        // the centre is in screen coordinates, so a window move trips this;
        // on Linux the cursor and the centre are both window-relative, where
        // only a resize moves the centre.
        if (s.centre_x != centre_x_ || s.centre_y != centre_y_) mouse_centered_ = false;
        centre_x_ = s.centre_x;
        centre_y_ = s.centre_y;
        if (mouse_centered_) {
          // This poll's cursor displacement in screen pixels. dx>0 = right,
          // dy>0 = down.
          const int32_t dx = s.screen_x - s.centre_x;
          const int32_t dy = s.screen_y - s.centre_y;
          if (photo) {
            // Photo mode: the free camera takes the raw displacement; the
            // direct and stick paths below see no movement, so the pad
            // stick stays neutral.
            fable2::photomode::look_dx().fetch_add(dx, std::memory_order_relaxed);
            fable2::photomode::look_dy().fetch_add(dy, std::memory_order_relaxed);
          } else {
            cur_dx = dx;
            cur_dy = dy;
            cursor_read = true;
          }
        }
        hostkeys::WarpCursorToCenter(win, s);  // recenter: consume this frame's movement
        mouse_centered_ = true;
      }
    } else {
      mouse_centered_ = false;  // re-prime on (re)focus to avoid a jump
    }

    // Controller priority (see above): drop cursor movement while a controller
    // is in use, so walking with the left stick doesn't turn the mouse camera.
    if (cursor_read && controller_priority) {
      cur_dx = cur_dy = 0;
      cursor_read = false;
    }

    // `f2 mouse inject` movement is added on top. It ignores focus so tests
    // can be driven from console\in.txt, but still respects mouse_look.
    int32_t inj_dx = 0;
    int32_t inj_dy = 0;
    fable2::mousediag::TakeInjected(inj_dx, inj_dy);
    const bool injecting = (inj_dx != 0 || inj_dy != 0) && REXCVAR_GET(mouse_look) && !console_open_;
    if (!injecting) inj_dx = inj_dy = 0;
    // A running inject counts as active even between its deliveries.
    const bool inject_live = REXCVAR_GET(mouse_look) && !console_open_ &&
                             (injecting || fable2::mousediag::Injector::Get().Active());

    // Aim stick swap (src/input/mouse_aim.h): while the player aims a ranged
    // weapon, the mouse drives the left stick (the aim reticle) and WASD stops
    // moving it. mouse_aim_mode picks the signal: the aim button, the game's
    // aim cursor update (AimCursorUpdate_827B80B0.cpp), both, or off.
    namespace ma = fable2::mouseaim;
    const int64_t now_us = fable2::mousediag::NowUs();
    const int64_t tick_us =
        fable2::mousestick::DefaultWindowUs(fable2::config::Get().high_tick_rate);
    const bool aim_detected = ma::State().Detected(now_us, ma::AimTimeoutUs(tick_us));
    const bool aiming = ma::SwapActive(photo, looking, inject_live,
                                       ma::ModeOrDefault(REXCVAR_GET(mouse_aim_mode)),
                                       aim_key_held, aim_detected);

    // Direct mouse camera (src/input/mouse_direct.h): while the gameplay camera
    // takes the mouse directly, keep the movement for it and leave the stick
    // centred. Otherwise (stick mode, lock-on, cutscenes, menus, other
    // cameras) the mouse drives the stick below, and nothing is kept. While
    // aiming nothing is kept either, but the camera's last report stands, so
    // the direct route comes back as soon as aiming ends.
    const bool direct_mode = DirectMode();
    const bool routed_direct = fable2::mousedirect::State().Feed(
        direct_mode && !aiming && (looking || inject_live), now_us,
        fable2::mousedirect::RouteTimeoutUs(tick_us), cur_dx + inj_dx, cur_dy + inj_dy);
    // Moving the mouse in direct mode without the camera taking it: if the Lua
    // side isn't running, that's when the host (re)starts it. Not just after
    // aiming (in any aim mode): the camera was silent while the aim camera ran
    // and reports in again by itself (mouseaim::kAimBootGraceUs).
    if (direct_mode && !aiming && !ma::State().RecentlyAimed(now_us) && !routed_direct &&
        (looking || inject_live) && (cur_dx | cur_dy | inj_dx | inj_dy) != 0)
      fable2::mousedirect::BootState().Wanted(now_us);
    const Route route = aiming ? Route::kAim : routed_direct ? Route::kDirect : Route::kStick;
    if (route != route_prev_) {
      route_prev_ = route;
      fable2::mousediag::Diag::Get().Note(route == Route::kAim      ? "route aim"
                                          : route == Route::kDirect ? "route direct"
                                                                    : "route stick");
    }

    bool clamped = false;
    int32_t win_x = 0;
    int32_t win_y = 0;
    const bool smoothing = REXCVAR_GET(mouse_look_smoothing);
    // Direct aim: the movement waits for the next cursor update (the hook in
    // AimCursorUpdate_827B80B0.cpp takes it). Only while the game is aiming
    // (detected), so movement from before aim starts ("rmb" mode) can't jump
    // the reticle on its first update.
    const bool aim_direct =
        aiming && ma::AimInputOrDefault(REXCVAR_GET(mouse_aim_input)) == ma::AimInput::kDirect;
    if (aim_direct && aim_detected) {
      ma::AimSens sens;
      sens.x = REXCVAR_GET(mouse_aim_sens);
      sens.y_ratio = REXCVAR_GET(mouse_aim_y_ratio);
      sens.invert_y = REXCVAR_GET(mouse_aim_invert_y);
      ma::DirectSettings().Publish(sens);
      if (cursor_read || injecting) ma::Direct().Feed(cur_dx + inj_dx, cur_dy + inj_dy);
    } else {
      ma::Direct().Clear();
    }
    if (!aiming || aim_direct) aim_stick_.Reset();  // the next stick aim starts from a still mouse
    if (aiming) {
      // The keyboard's left stick (WASD) is dropped; a real pad still merges
      // in. The right stick stays centred. Stick input: the left stick reports
      // the mouse's velocity over one LF tick, with the aim chain's cubic
      // response undone (mouseaim::AimStick). Direct input: the left stick
      // stays centred too.
      window_.Clear();
      last_poll_us_ = 0;
      lx = ly = 0;
      if (!aim_direct)
        clamped = aim_stick_.Update(now_us, tick_us, cursor_read || injecting, cur_dx + inj_dx,
                                    cur_dy + inj_dy, REXCVAR_GET(mouse_aim_scale), lx, ly, win_x, win_y);
    } else if (routed_direct) {
      // The camera gets this movement directly; start the stick path fresh
      // when the mouse comes back to it.
      window_.Clear();
      last_poll_us_ = 0;
    } else if (smoothing) {
      // Report the velocity over the last camera update, with the game's
      // deadzone and diagonal boost undone (src/input/mouse_stick.h).
      namespace ms = fable2::mousestick;
      const int64_t now = fable2::mousediag::NowUs();
      const int64_t since = last_poll_us_ ? last_poll_us_ : now;
      last_poll_us_ = now;
      if (cursor_read || injecting) window_.Add(since, now, cur_dx + inj_dx, cur_dy + inj_dy);
      // Discard movement while mouse look is inactive, so resuming doesn't snap.
      if (!looking && !inject_live) window_.Clear();
      const int64_t window_us = WindowUs();
      double sum_x = 0.0;
      double sum_y = 0.0;
      window_.Sum(now, window_us, sum_x, sum_y);
      win_x = static_cast<int32_t>(std::lround(sum_x));
      win_y = static_cast<int32_t>(std::lround(sum_y));
      double cx = 0.0;
      double cy = 0.0;
      ms::WindowToControl(sum_x, sum_y, window_us / 1e6, REXCVAR_GET(mouse_look_scale), cx, cy);
      clamped = ms::StickForControl(cx, cy, rx, ry);
    } else if (cursor_read || injecting) {
      // Previous behaviour: this poll's movement straight onto the stick.
      window_.Clear();
      last_poll_us_ = 0;
      clamped = input_detail::MouseToStick(cur_dx + inj_dx, cur_dy + inj_dy,
                                           REXCVAR_GET(mouse_look_scale), rx, ry);
    }

    // Camera keys on top of whatever the mouse produced (see key_rx above).
    if (key_rx != 0) rx = input_detail::ClampStick(rx + key_rx);
    if (key_ry != 0) ry = input_detail::ClampStick(ry + key_ry);

    // Pub games: each wheel notch is one short push of the right stick (the bet).
    // After the camera keys, so a notch is always a clean push.
    if (pub_cursor) {
      const int32_t pulse = fable2::pubgame::WheelPulse(wheel_phase_, wheel_direction_,
                                                        fable2::pubgame::State().wheel);
      if (pulse != 0) ry = pulse;
    } else {
      wheel_phase_ = 0;
      fable2::pubgame::State().wheel.store(0, std::memory_order_relaxed);
    }

    fable2::mousediag::PollRecord rec;
    rec.win_x = win_x;
    rec.win_y = win_y;
    rec.smoothing = smoothing;
    rec.dx = cur_dx;
    rec.dy = cur_dy;
    rec.inj_dx = inj_dx;
    rec.inj_dy = inj_dy;
    rec.rx = rx;
    rec.ry = ry;
    rec.clamped = clamped;
    rec.looking = looking;
    rec.direct = routed_direct;
    rec.aim = aiming;
    rec.lx = lx;
    rec.ly = ly;
    ma::State().Cursor(rec.cur_x, rec.cur_y, rec.aim_ticks);
    {
      const ma::Targeting tg = ma::State().LastTargeting();
      rec.hl = tg.noted ? (tg.handle_set ? 1 : 0) : -1;
      rec.flick = tg.flick;
      rec.held = tg.held;
      rec.b234 = tg.b234;
      rec.hage = tg.age;
      const ma::TargetPos tp = ma::State().Target();
      rec.tgt_x = tp.x;
      rec.tgt_y = tp.y;
      rec.tf = tp.front;
      rec.releases = ma::State().Releases();
      rec.suppressed = ma::State().SuppressedPicks();
      rec.hops = ma::State().Hops();
      rec.magnet = ma::State().MagnetTicks();
    }
    fable2::mousediag::Diag::Get().OnPoll(rec);

    out_state->packet_number.set(packet_number_++);
    out_state->gamepad.buttons.set(buttons);
    out_state->gamepad.left_trigger = left_trigger;
    out_state->gamepad.right_trigger = right_trigger;
    out_state->gamepad.thumb_lx.set(static_cast<int16_t>(lx));
    out_state->gamepad.thumb_ly.set(static_cast<int16_t>(ly));
    out_state->gamepad.thumb_rx.set(static_cast<int16_t>(rx));
    out_state->gamepad.thumb_ry.set(static_cast<int16_t>(ry));
    return X_ERROR_SUCCESS;
  }

  X_RESULT GetDeviceCapabilities(DeviceId id, uint32_t flags,
                                 X_INPUT_CAPABILITIES* out_caps) override {
    (void)flags;
    if (id != kKeyboardDeviceIdP1 && id != kKeyboardDeviceIdP2) return X_ERROR_DEVICE_NOT_CONNECTED;
    *out_caps = X_INPUT_CAPABILITIES{};
    out_caps->type = XINPUT_DEVTYPE_GAMEPAD;
    out_caps->sub_type = 0x05;  // XINPUT_SUBTYPE_GAMEPAD
    out_caps->flags.set(X_INPUT_CAPS_FFB_SUPPORTED);
    return X_ERROR_SUCCESS;
  }

  X_RESULT SetDeviceVibration(DeviceId id, X_INPUT_VIBRATION* vibration) override {
    (void)vibration;
    return (id == kKeyboardDeviceIdP1 || id == kKeyboardDeviceIdP2) ? X_ERROR_SUCCESS
                                                                     : X_ERROR_DEVICE_NOT_CONNECTED;
  }

  X_RESULT GetDeviceKeystroke(DeviceId id, uint32_t flags,
                              X_INPUT_KEYSTROKE* out_keystroke) override {
    (void)flags;
    (void)out_keystroke;
    return X_ERROR_EMPTY;  // never has queued keystrokes
  }

 private:
  // Host-side keyboard work that must happen whether or not a guest user is
  // routed to this driver's player-1 pad: window focus, F5, the keycap prompt
  // swap, the debug-console toggle (F4), the photo-mode hotkeys and the
  // in-game difficulty cards (F8). None of it is gamepad input -- it is the
  // host's own keys -- so it must not depend on the device assignment.
  //
  // Called from EnumerateDevices, which the SDK runs on every poll for every
  // guest user, and again from GetDeviceState so single-player ordering is
  // unchanged. Everything here is edge-detected against a stored previous
  // state, so a repeat call with the same key state does nothing; the 1 ms
  // latch exists only so the photo-mode menu's time-based auto-repeat cannot
  // count one frame twice when the SDK polls both guest users back to back.
  // The guest never polls faster than its frame rate, so no real poll is lost.
  void PollHostHotkeys() {
    // Refresh the cached SDL key/mouse state once per poll, before the 1 ms
    // latch below can skip this call (Windows reads are live, no refresh).
    hostkeys::Refresh();
    const int64_t now = fable2::photomode::now_ms();
    if (host_hotkeys_ms_ != 0 && now - host_hotkeys_ms_ < 1) return;
    host_hotkeys_ms_ = now;

    rex::ui::Window* win = GameWindow();
    // Focus: the game window is the foreground (top-level) window. Gates all
    // host input so nothing fires while alt-tabbed away.
    const bool focused = hostkeys::WindowFocused(win);
    fable2::photomode::window_focused().store(focused, std::memory_order_relaxed);

    // A benchmark runs: no key or mouse button reaches the game or this app.
    // Only Escape does something, it stops the run.
    const bool bench_run = fable2::bench::Running();
    host_focused_ = focused && !bench_run;
    const bool escape = focused && hostkeys::KeyHeld(VK_ESCAPE);
    if (bench_run && escape && !bench_escape_prev_) fable2::bench::run_state().stop = true;
    bench_escape_prev_ = escape;
    if (bench_run) return;

    // F5 (host) -> run the external Lua file (fable2_f5_lua.h). Poll per frame;
    // the actual run happens on the guest main thread via the RunScript binding
    // probe, so this just latches a flag. Runs even while the console (F4) is
    // open (F5 is a host-level developer command, not gamepad input).
    fable2::f5lua::poll_f5(focused);

    // Real-time keycap prompt swap: outside co-op the prompt variant follows
    // the keyboard player's most recent input device (keyboard/mouse ->
    // keycaps, pad -> controller icons); in co-op it follows the device
    // assignment, and carries both when the two players are on different
    // kinds of device. No-op unless the launcher wrote a keyboard-prompt
    // sidecar (see src/core/fable2_keycap_swap.h).
    fable2::keycap::Instance().UpdatePromptMode();

    // Debug-console toggle key (default F4). Pressing it opens/closes the menu;
    // while the menu is open we release the mouse lock (free cursor for the
    // menu) and re-engage it when the menu closes. It's excluded from the
    // gamepad map so it doesn't also act as a button (F4 was the d-pad Right).
    unlock_vk_ = static_cast<uint16_t>(
        rex::ui::ParseVirtualKey(REXCVAR_GET(mouse_unlock_key)));
    if (focused) {
      const bool unlock_down = unlock_vk_ != 0 && hostkeys::KeyHeld(unlock_vk_);
      if (unlock_down && !unlock_down_prev_) console_open_ = !console_open_;
      unlock_down_prev_ = unlock_down;
    }

    // Photo mode (src/core/fable2_photo_mode.h): hotkeys here; while it is on,
    // the keyboard map is not fed to the game and the mouse only looks while
    // the right button is held (the cursor is free for the settings panel).
    PollPhotoModeKeys(focused);

    // The difficulty cards in game (src/core/difficulty_dialog.h). They are driven
    // through the pad state, so the keyboard map keeps feeding it while they are open.
    {
      const bool down = focused && hostkeys::KeyHeld(VK_F8);
      if (down && !difficulty_key_prev_ && !console_open_) fable2::difficulty::RequestInGameDialog();
      difficulty_key_prev_ = down;
    }
  }

  // Both players on the one keyboard with an empty keyboard_gamepad_map_p2
  // leaves player 2 with no device at all (their synthetic pad is only
  // enumerated once the map has a binding), which from the game's side looks
  // exactly like an unplugged controller. The launcher ships a default map and
  // warns, but a hand-edited config can still reach this, so say it out loud
  // once instead of leaving someone to guess. A player 2 who is the only one
  // on the keyboard never needs that map, so this stays quiet for them.
  void WarnOnceIfPlayer2KeyboardIsEmpty() {
    if (player2_empty_map_warned_) return;
    if (!fable2::config::Get().enable_coop) return;
    if (!bindings_p2_.empty()) return;
    if (!fable2::KeyboardIsShared()) return;  // a lone player 2 drives the main map
    player2_empty_map_warned_ = true;
    REXSYS_WARN(
        "[co-op] player 2 is set to the keyboard but keyboard_gamepad_map_p2 is empty, "
        "so player 2 has no device. Set it in the launcher's \"Player 2 Keyboard\" panel "
        "or in fable2_config.toml [input].");
  }

  // Photo mode hotkeys (edge-triggered). The toggle and screenshot keys come
  // from fable2_config.toml [photo_mode]; the rest only act while it is on.
  void PollPhotoModeKeys(bool focused) {
    namespace pm = fable2::photomode;
    const auto& cfg = fable2::config::Get();
    if (!cfg.photo_mode_enabled) return;
    if (cfg.photo_mode_toggle_key != photo_toggle_name_) {
      photo_toggle_name_ = cfg.photo_mode_toggle_key;
      photo_toggle_vk_ = static_cast<uint16_t>(rex::ui::ParseVirtualKey(photo_toggle_name_));
    }
    if (cfg.photo_mode_screenshot_key != photo_shot_name_) {
      photo_shot_name_ = cfg.photo_mode_screenshot_key;
      photo_shot_vk_ = static_cast<uint16_t>(rex::ui::ParseVirtualKey(photo_shot_name_));
    }
    const bool on = pm::active();
    const bool typing = pm::ui_wants_keyboard().load(std::memory_order_relaxed);
    auto edge = [&](uint16_t vk) {
      if (vk == 0 || vk >= 256) return false;
      const bool down = focused && hostkeys::KeyHeld(vk);
      const bool hit = down && !photo_keys_prev_[vk];
      photo_keys_prev_[vk] = down;
      return hit;
    };
    if (edge(photo_toggle_vk_) && !console_open_) pm::request_toggle();
    const bool shot = edge(photo_shot_vk_);
    const bool esc = edge(VK_ESCAPE);
    const bool h = edge('H');
    const bool r = edge('R');
    const bool x = edge('X');
    const bool m = edge('M');
    const bool p = edge('P');
    const bool back = edge(VK_BACK);
    const bool tab = edge(VK_TAB);
    const bool enter = edge(VK_RETURN);
    int digit = 0;
    for (int d = 1; d <= 9; ++d)
      if (edge(static_cast<uint16_t>('0' + d))) digit = d;
    // Arrow keys move through the menu (with auto-repeat).
    const int64_t now = pm::now_ms();
    auto held = [&](int vk) { return focused && hostkeys::KeyHeld(static_cast<uint16_t>(vk)); };
    const int dy = photo_rep_[1].Fire(held(VK_DOWN), now) - photo_rep_[0].Fire(held(VK_UP), now);
    const int dx = photo_rep_[3].Fire(held(VK_RIGHT), now) - photo_rep_[2].Fire(held(VK_LEFT), now);
    // [ and ] scrub the pose hold while the pose cards are open.
    const int scrub = photo_rep_[5].Fire(held(VK_OEM_6), now) - photo_rep_[4].Fire(held(VK_OEM_4), now);
    if (!on || console_open_) return;
    if (esc) {
      // Esc goes back from the pose cards first.
      if (pm::pose_grid_open().load() && pm::panel_visible().load()) pm::nav_back().fetch_add(1);
      else pm::request_exit();
    }
    if (shot) pm::screenshot_request().store(true);
    if (typing) return;
    const bool any = h || r || x || tab || enter || digit || dx || dy || scrub;
    if (any) pm::prompts_pad().store(false, std::memory_order_relaxed);
    if (h) pm::panel_visible().store(!pm::panel_visible().load());
    if (r) pm::reset_camera_request().store(true);
    if (x) {
      std::lock_guard<std::mutex> lock(pm::settings_mutex());
      pm::settings_unlocked().roll_deg = 0.0f;
    }
    // Only while a benchmark route is open (`f2 bench route`).
    if (auto& route = fable2::bench::route_tool(); route.is_open()) {
      if (m) route.RequestMark();
      if (back) route.RequestUnmark();
      if (p && route.previewing()) route.RequestStop();
      else if (p) route.RequestPreview();
    }
    if (tab) pm::nav_tab().fetch_add(hostkeys::KeyHeld(VK_SHIFT) ? -1 : 1);
    if (digit) pm::nav_tab_direct().store(digit);
    if (enter) pm::nav_activate().fetch_add(1);
    if (dy) pm::nav_y().fetch_add(dy);
    if (dx) pm::nav_x().fetch_add(dx);
    if (scrub && pm::pose_grid_open().load()) pm::nav_scrub().fetch_add(scrub);
  }
  bool difficulty_key_prev_ = false;  // F8, the in-game difficulty cards (F7 is the SDK achievements overlay)
  fable2::photomode::Repeater photo_rep_[6];  // up, down, left, right, [, ]
  std::string photo_toggle_name_;
  std::string photo_shot_name_;
  uint16_t photo_toggle_vk_ = 0;
  uint16_t photo_shot_vk_ = 0;
  bool photo_keys_prev_[256] = {};
  bool photo_dragging_ = false;  // RMB look drag in progress (photo mode)
  // Pub games: the wheel's right-stick pulse in progress (pubgame::WheelPulse).
  int wheel_phase_ = 0;
  int wheel_direction_ = 0;
  bool photo_rmb_prev_ = false;

  // Re-parse the cvars only when their text changed (cheap for a short
  // string), so the mappings are hot-reloadable from the console without a
  // rebuild.
  void RefreshBindings() {
    std::string text = REXCVAR_GET(keyboard_gamepad_map);
    std::string table = REXCVAR_GET(pubgame_key_map);
    if (text != cached_text_ || table != cached_table_text_) {
      cached_text_ = std::move(text);
      cached_table_text_ = std::move(table);
      bindings_ = input_detail::ParseMap(cached_text_);
      table_bindings_ =
          input_detail::ParseMap(fable2::pubgame::TableKeyMap(cached_text_, cached_table_text_));
    }
    std::string text2 = REXCVAR_GET(keyboard_gamepad_map_p2);
    if (text2 != cached_text_p2_) {
      cached_text_p2_ = std::move(text2);
      bindings_p2_ = input_detail::ParseMap(cached_text_p2_);
    }
  }

  // Player 2's keyboard pad (co-op only): a plain, mouse-less read of
  // keyboard_gamepad_map_p2 -- buttons, triggers and both sticks, same binding
  // format as player 1's (src/input/device_routing.h). No mouse look, aim swap
  // or photo-mode hotkeys here; those stay player-1-only, same as the one mouse
  // on the desk, which is why the right-stick (RStickUp/Down/Left/Right)
  // bindings exist at all: they are the only camera player 2 can have.
  X_RESULT GetP2DeviceState(X_INPUT_STATE* out_state) {
    RefreshBindings();
    uint16_t buttons = 0;
    uint8_t left_trigger = 0;
    uint8_t right_trigger = 0;
    int32_t lx = 0;
    int32_t ly = 0;
    int32_t rx = 0;
    int32_t ry = 0;
    // Focus and the console (F4) state come from PollHostHotkeys, the same
    // source player 1's path uses -- recomputing them here would also have
    // meant player 2's keys ignoring F4 whenever player 1 was on a pad and
    // nothing updated console_open_.
    PollHostHotkeys();
    if (host_focused_ && !console_open_) {
      for (const auto& m : bindings_p2_) {
        if (!hostkeys::KeyHeld(m.vk)) continue;  // not held
        if (m.button != 0) {
          buttons |= m.button;
        } else if (m.trigger == 'L') {
          left_trigger = 0xFF;
        } else if (m.trigger == 'R') {
          right_trigger = 0xFF;
        } else if (m.axis == 1) {
          lx += m.axis_sign * input_detail::kStickMax;
        } else if (m.axis == 2) {
          ly += m.axis_sign * input_detail::kStickMax;
        } else if (m.axis == 3) {
          rx += m.axis_sign * input_detail::kStickMax;
        } else if (m.axis == 4) {
          ry += m.axis_sign * input_detail::kStickMax;
        }
      }
    }
    lx = input_detail::ClampStick(lx);
    ly = input_detail::ClampStick(ly);
    rx = input_detail::ClampStick(rx);
    ry = input_detail::ClampStick(ry);
    out_state->packet_number.set(packet_number_p2_++);
    out_state->gamepad.buttons.set(buttons);
    out_state->gamepad.left_trigger = left_trigger;
    out_state->gamepad.right_trigger = right_trigger;
    out_state->gamepad.thumb_lx.set(static_cast<int16_t>(lx));
    out_state->gamepad.thumb_ly.set(static_cast<int16_t>(ly));
    out_state->gamepad.thumb_rx.set(static_cast<int16_t>(rx));
    out_state->gamepad.thumb_ry.set(static_cast<int16_t>(ry));
    return X_ERROR_SUCCESS;
  }

  // Velocity window length: mouse_look_window_ms, or one camera update when
  // it's 0 (the camera script runs on the LF tick: 15 Hz, 30 with
  // high_tick_rate).
  // mouse_look_mode = "direct" (the default): the gameplay camera takes the
  // mouse directly when it can; "stick": always the right stick.
  static bool DirectMode() {
    const std::string mode = REXCVAR_GET(mouse_look_mode);
    return mode != "stick";
  }

  static int64_t WindowUs() {
    const int32_t ms = REXCVAR_GET(mouse_look_window_ms);
    if (ms > 0) return static_cast<int64_t>(ms) * 1000;
    return fable2::mousestick::DefaultWindowUs(fable2::config::Get().high_tick_rate);
  }

  fable2::mousestick::VelocityWindow window_;
  int64_t last_poll_us_ = 0;  // previous poll (smoothing path), for movement intervals
  // Where the mouse went: the aim reticle (left stick), the direct camera, or
  // the right stick.
  enum class Route { kStick, kDirect, kAim };
  Route route_prev_ = Route::kStick;  // route of the previous poll, for log notes
  fable2::mouseaim::AimStick aim_stick_;  // aim stick swap (mouse_aim.h)
  // Controller priority: whether a real controller, read straight from XInput
  // (which tools that turn it into mouse input can't fake), has been in use in
  // the last kPadTailUs: sticks past the XInput deadzones, a button or a
  // trigger.
  static constexpr int64_t kPadTailUs = 150000;
  int64_t pad_used_us_ = 0;
  bool ControllerRecentlyUsed() {
    const int64_t now_us = fable2::mousediag::NowUs();
    const fable2::hostpad::State hs = fable2::hostpad::Poll();
    const auto& hp = hs.pad;
    const bool in_use =
        hs.connected && (hp.buttons != 0 || hp.lt > 30 || hp.rt > 30 ||
                         std::abs(int(hp.lx)) > 7849 || std::abs(int(hp.ly)) > 7849 ||
                         std::abs(int(hp.rx)) > 8689 || std::abs(int(hp.ry)) > 8689);
    if (in_use) pad_used_us_ = now_us;
    return pad_used_us_ != 0 && now_us - pad_used_us_ < kPadTailUs;
  }
  static bool IsMouseButton(int vk) {
    return vk == VK_LBUTTON || vk == VK_RBUTTON || vk == VK_MBUTTON || vk == VK_XBUTTON1 ||
           vk == VK_XBUTTON2;
  }
  std::vector<input_detail::Mapping> bindings_;
  std::string cached_text_;
  // At a pub game table: the normal map with pubgame_key_map laid over it.
  std::vector<input_detail::Mapping> table_bindings_;
  std::string cached_table_text_;
  uint32_t packet_number_ = 0;
  std::vector<input_detail::Mapping> bindings_p2_;
  std::string cached_text_p2_;
  uint32_t packet_number_p2_ = 0;
  bool mouse_centered_ = false;  // set once the cursor is first pinned
  int32_t centre_x_ = 0, centre_y_ = 0;  // window centre the cursor was last pinned to
  bool cursor_hidden_ = false;   // set while the SDK window cursor is hidden
  bool console_open_ = false;    // debug menu open -> mouse lock released
  bool unlock_down_prev_ = false;  // prev-poll state of the unlock key
  // Published by PollHostHotkeys for the pad-assembly path to reuse, so the
  // window-focus read and the unlock-key lookup happen once per poll.
  bool host_focused_ = false;
  bool bench_escape_prev_ = false;
  uint16_t unlock_vk_ = 0;
  int64_t host_hotkeys_ms_ = 0;  // last PollHostHotkeys run (0 = never)
  bool player2_empty_map_warned_ = false;
  // The game window (from the runtime's display window), used for recentering
  // and cursor visibility.
  rex::ui::Window* GameWindow() {
    auto* rt = rex::Runtime::instance();
    if (!rt) return nullptr;
    return rt->display_window();
  }
};

}  // namespace fable2
