// fable2 - Host keyboard / mouse / window state for the input bridge.
//
// The keyboard-gamepad driver (src/input/keyboard_gamepad.h) and the host-side
// keys (the F5 Lua runner, the F9 pause toggle, the photo-mode hotkeys) read
// the host keyboard, the mouse and the window focus once per poll. The window
// belongs to the SDK's UI system on every platform, so the reads go through it:
//
//   - keys: the window's key events, which carry the Win32-style VirtualKey,
//     cached by the Listener below. The events name a key by its place on a US
//     keyboard and the launcher by the player's layout, so on Windows the key
//     itself is read with GetAsyncKeyState.
//   - mouse buttons: the window's button events, in the same cache
//     (VK_LBUTTON/...).
//   - focus: rex::ui::IUISystem::IsFocused.
//   - cursor: rex::hid::IInputSystem::GetPointer's window-relative position plus
//     the window's actual size. Mouse look takes TakeMotion instead, because the
//     cursor does not move while the window has it locked.
//
// IInputSystem::IsKeyDown is not enough for the keys: the UI system keeps a key
// that is also an overlay hotkey (F4) from it, while a listener sees that key
// first. Neither sees a key or button press that ImGui wants (typing in a
// field, the mouse over a panel).
//
// KeyHeld is a read without side effects, from any thread. The map settings name
// keys through rex::ParseVirtualKey, which is platform-independent, so a
// keyboard_gamepad_map written for Windows works here unchanged.

#pragma once

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <iterator>

#include <rex/hid/input_system.h>
#include <rex/input_keys.h>
#include <rex/ui/ui_event.h>
#include <rex/ui/ui_system.h>
#include <rex/utility.h>

#include "../core/fable2_bench_state.h"  // a running benchmark keeps the overlays shut

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

#ifndef _WIN32
// The Win32 VK codes the input bridge uses, where windows.h is not included.
// rex::VirtualKey is the same enumeration (a cast of the Win32 values),
// and the window's key events carry exactly these, so a host key name parsed
// by rex::ParseVirtualKey and a key event land on the same number.
namespace fable2 {
constexpr uint16_t VK_LBUTTON = 0x01;
constexpr uint16_t VK_RBUTTON = 0x02;
constexpr uint16_t VK_MBUTTON = 0x04;
constexpr uint16_t VK_XBUTTON1 = 0x05;
constexpr uint16_t VK_XBUTTON2 = 0x06;
constexpr uint16_t VK_BACK = 0x08;
constexpr uint16_t VK_TAB = 0x09;
constexpr uint16_t VK_RETURN = 0x0D;
constexpr uint16_t VK_SHIFT = 0x10;
constexpr uint16_t VK_CONTROL = 0x11;
constexpr uint16_t VK_MENU = 0x12;
constexpr uint16_t VK_ESCAPE = 0x1B;
constexpr uint16_t VK_SPACE = 0x20;
constexpr uint16_t VK_PRIOR = 0x21;
constexpr uint16_t VK_NEXT = 0x22;
constexpr uint16_t VK_END = 0x23;
constexpr uint16_t VK_HOME = 0x24;
constexpr uint16_t VK_LEFT = 0x25;
constexpr uint16_t VK_UP = 0x26;
constexpr uint16_t VK_RIGHT = 0x27;
constexpr uint16_t VK_DOWN = 0x28;
constexpr uint16_t VK_OEM_1 = 0xBA;   // ';'
constexpr uint16_t VK_OEM_4 = 0xDB;   // '['
constexpr uint16_t VK_OEM_5 = 0xDC;   // '\'
constexpr uint16_t VK_OEM_6 = 0xDD;   // ']'
constexpr uint16_t VK_OEM_7 = 0xDE;   // '''
constexpr uint16_t VK_F1 = 0x70;
constexpr uint16_t VK_F5 = 0x74;
constexpr uint16_t VK_F8 = 0x77;
constexpr uint16_t VK_F9 = 0x78;
}  // namespace fable2
#endif

namespace fable2::hostkeys {

namespace detail {
// Cached by the Listener: pressed keys and mouse buttons indexed by VirtualKey
// (the largest VK the SDK translates is kPacket = 0xE7; 512 is headroom).
inline std::atomic<bool> pressed_vk[512] = {};

inline void SetPressed(rex::VirtualKey key, bool down) {
  const uint16_t vk = static_cast<uint16_t>(key);
  if (vk != 0 && vk < 512) pressed_vk[vk].store(down, std::memory_order_relaxed);
}

inline rex::VirtualKey ButtonKey(rex::MouseButton button) {
  switch (button) {
    case rex::MouseButton::kLeft: return rex::VirtualKey::kLButton;
    case rex::MouseButton::kRight: return rex::VirtualKey::kRButton;
    case rex::MouseButton::kMiddle: return rex::VirtualKey::kMButton;
    case rex::MouseButton::kX1: return rex::VirtualKey::kXButton1;
    case rex::MouseButton::kX2: return rex::VirtualKey::kXButton2;
    default: return rex::VirtualKey::kNone;
  }
}
}  // namespace detail

// A held key or mouse button that the window got.
inline bool KeyHeld(uint16_t vk) {
#ifdef _WIN32
  if (vk > VK_XBUTTON2) {
    return (GetAsyncKeyState(vk) & 0x8000) != 0 &&
           std::any_of(std::begin(detail::pressed_vk) + VK_XBUTTON2 + 1, std::end(detail::pressed_vk),
                       [](const auto& pressed) { return pressed.load(std::memory_order_relaxed); });
  }
#endif
  return vk < 512 && detail::pressed_vk[vk].load(std::memory_order_relaxed);
}

// The game window (the SDK's UI system owns it).
inline rex::ui::IUISystem* GameWindow() { return REX_UI(); }

// The window reports its focus through the SDK's UI system.
inline bool WindowFocused(rex::ui::IUISystem* win) {
  return win != nullptr && win->IsFocused();
}

inline bool AppFocused() { return WindowFocused(GameWindow()); }

class Listener final : public rex::ui::IUIEventListener {
 public:
  // The key-up of a key released in another window never arrives.
  void OnUIEvent(const rex::ui::UIEvent& e) override {
    if (e.GetType() != rex::ui::UIEvent::Type::kFocus || AppFocused()) return;
    for (auto& pressed : detail::pressed_vk) pressed.store(false, std::memory_order_relaxed);
  }

  void OnInputEvent(rex::InputEvent& e) override {
    using Type = rex::InputEvent::Type;
    switch (e.type) {
      case Type::kKeyDown:
      case Type::kKeyUp:
        detail::SetPressed(e.key, e.type == Type::kKeyDown);
        // The SDK's shortcuts (its overlays) stay shut while a benchmark runs.
        if (e.type == Type::kKeyDown && fable2::bench::Running()) e.handled = true;
        break;
      case Type::kButtonDown:
      case Type::kButtonUp:
        detail::SetPressed(detail::ButtonKey(e.button), e.type == Type::kButtonDown);
        break;
      default: break;
    }
  }
};

// The listener stays installed as long as the returned guard lives.
[[nodiscard]] inline rex::ScopeGuard InstallListener(rex::ui::IUISystem& ui) {
  static Listener listener;
  return ui.AddEventListener(listener);
}

// One read of the cursor position and the client area:
//   - x/y: the cursor in client (window) coordinates -- the pub-game cursor.
//   - width/height: the client size (physical pixels, like x/y).
//   - ok: the cursor has a position; false until it first moves unlocked.
struct CursorSample {
  float x = 0, y = 0;
  int32_t width = 0, height = 0;
  bool ok = false;
};

inline CursorSample SampleCursor(rex::hid::IInputSystem* input) {
  CursorSample s;
  if (!input) return s;
  const rex::PointerState p = input->GetPointer();
  s.x = p.x;
  s.y = p.y;
  s.width = static_cast<int32_t>(p.window_width);
  s.height = static_cast<int32_t>(p.window_height);
  s.ok = p.has_position;
  return s;
}

}  // namespace fable2::hostkeys