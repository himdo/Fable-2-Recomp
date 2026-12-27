// fable2 - Host keyboard / mouse / window state for the input bridge.
//
// The keyboard-gamepad driver (src/input/keyboard_gamepad.h) and the host-side
// keys (the F5 Lua runner, the F9 pause toggle, the photo-mode hotkeys) read
// the host keyboard, the mouse and the window focus once per poll. On Windows
// that is plain Win32: GetAsyncKeyState, GetForegroundWindow, GetCursorPos /
// SetCursorPos. On Linux the same reads go through SDL3, which is what the
// SDK's window runs on:
//
//   - keys: SDL_GetKeyboardState, translated to the Win32-style VirtualKey
//     with rex::ui::TranslateSDLScancode (the SDK's own scancode table, the
//     same one the input-listener path uses), cached once per poll by
//     Refresh().
//   - mouse buttons: SDL_GetMouseState's button mask (VK_LBUTTON/...).
//   - focus: rex::ui::Window::HasFocus (Windows: the foreground check).
//   - cursor: SDL_GetMouseState's window-relative position plus the window's
//     actual size; recentering via Window::WarpMouseToCenter.
//
// KeyHeld is a live read on Windows and a pure read of Refresh()'s cache on
// Linux; the driver refreshes at the top of every poll (PollHostHotkeys and
// GetDeviceState), so both platforms behave the same. The map cvars name keys
// through rex::ui::ParseVirtualKey, which is platform-independent, so a
// keyboard_gamepad_map written for Windows works here unchanged.

#pragma once

#include <cstdint>

#include <rex/runtime.h>
#include <rex/ui/window.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <SDL3/SDL.h>
#include <rex/ui/sdl_virtual_key.h>
#endif

#ifndef _WIN32
// The Win32 VK codes the input bridge uses, where windows.h is not included.
// rex::ui::VirtualKey is the same enumeration (a cast of the Win32 values),
// and TranslateSDLScancode produces exactly these, so a host key name parsed
// by rex::ui::ParseVirtualKey and an SDL scancode land on the same number.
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

#ifdef _WIN32

// Live Win32 read.
inline bool KeyHeld(uint16_t vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; }

// No cache on Windows; GetAsyncKeyState is live.
inline void Refresh() {}

// The game window (from the runtime's display window).
inline rex::ui::Window* GameWindow() {
  auto* rt = rex::Runtime::instance();
  return rt ? rt->display_window() : nullptr;
}

inline HWND NativeHandle(rex::ui::Window* win) {
  return win ? reinterpret_cast<HWND>(win->GetNativeWindowHandle()) : nullptr;
}

// The game window is the foreground (top-level) window.
inline bool WindowFocused(rex::ui::Window* win) {
  HWND hwnd = NativeHandle(win);
  return hwnd != nullptr && GetForegroundWindow() == GetAncestor(hwnd, GA_ROOT);
}

// The foreground window belongs to this process (the F9 pause gate).
inline bool AppFocused() {
  DWORD pid = 0;
  GetWindowThreadProcessId(GetForegroundWindow(), &pid);
  return pid != 0 && pid == GetCurrentProcessId();
}

#else  // Linux / SDL3

namespace detail {
// Cached by Refresh(): pressed keys indexed by VirtualKey (the largest VK the
// SDK translates is kPacket = 0xE7; 512 is headroom), and the mouse-button
// mask.
inline bool pressed_vk[512] = {};
inline uint32_t mouse_buttons = 0;
}  // namespace detail

// Rescan the host keyboard and the mouse buttons into the cache. Call once
// per poll before the reads (the driver does this at the top of every poll).
inline void Refresh() {
  int num_scancodes = 0;
  const bool* state = SDL_GetKeyboardState(&num_scancodes);
  for (int i = 0; i < 512; ++i) detail::pressed_vk[i] = false;
  for (int s = 0; s < num_scancodes && s < SDL_SCANCODE_COUNT; ++s) {
    if (!state[s]) continue;
    const uint16_t vk = static_cast<uint16_t>(
        rex::ui::TranslateSDLScancode(static_cast<SDL_Scancode>(s)));
    if (vk != 0 && vk < 512) detail::pressed_vk[vk] = true;
  }
  float mx = 0.0f;
  float my = 0.0f;
  detail::mouse_buttons = SDL_GetMouseState(&mx, &my);
}

// A held key or mouse button, from Refresh()'s cache.
inline bool KeyHeld(uint16_t vk) {
  if (vk < 512 && detail::pressed_vk[vk]) return true;
  switch (vk) {
    case VK_LBUTTON: return (detail::mouse_buttons & SDL_BUTTON_LMASK) != 0;
    case VK_RBUTTON: return (detail::mouse_buttons & SDL_BUTTON_RMASK) != 0;
    case VK_MBUTTON: return (detail::mouse_buttons & SDL_BUTTON_MMASK) != 0;
    case VK_XBUTTON1: return (detail::mouse_buttons & SDL_BUTTON_X1MASK) != 0;
    case VK_XBUTTON2: return (detail::mouse_buttons & SDL_BUTTON_X2MASK) != 0;
    default: return false;
  }
}

// The game window (from the runtime's display window).
inline rex::ui::Window* GameWindow() {
  auto* rt = rex::Runtime::instance();
  return rt ? rt->display_window() : nullptr;
}

// The SDL window reports its focus through the SDK's Window.
inline bool WindowFocused(rex::ui::Window* win) {
  return win != nullptr && win->HasFocus();
}

inline bool AppFocused() { return WindowFocused(GameWindow()); }

#endif  // _WIN32

// One read of the cursor position and the client area, in the coordinate
// spaces the driver needs:
//   - x/y: the cursor in client (window) coordinates -- the pub-game cursor.
//   - screen_x/screen_y: the cursor in screen coordinates -- the mouse-look
//     delta against the centre (on Linux these equal x/y; the window-relative
//     coordinates are all there is, and window moves do not shift them).
//   - centre_x/centre_y: the client centre in the same space as screen_x/y.
//     Windows: it moves when the window moves or resizes, which is how the
//     driver tells a window move from real cursor movement. Linux: window
//     coordinates, so it only changes on resize (a move never shifts the
//     window-relative cursor, so no reset is needed there).
//   - width/height: the client size (physical pixels on Windows, logical
//     pixels on Linux -- the only space SDL's mouse coordinates share).
struct CursorSample {
  int32_t x = 0, y = 0;
  int32_t screen_x = 0, screen_y = 0;
  int32_t centre_x = 0, centre_y = 0;
  int32_t width = 0, height = 0;
  bool ok = false;
};

#ifdef _WIN32
inline CursorSample SampleCursor(rex::ui::Window* win) {
  CursorSample s;
  HWND hwnd = NativeHandle(win);
  if (!hwnd) return s;
  RECT rc;
  POINT p;
  if (!GetClientRect(hwnd, &rc) || !GetCursorPos(&p)) return s;
  POINT c = p;
  ScreenToClient(hwnd, &c);
  s.x = c.x;
  s.y = c.y;
  s.screen_x = p.x;
  s.screen_y = p.y;
  s.centre_x = rc.left + rc.right / 2;
  s.centre_y = rc.top + rc.bottom / 2;
  s.width = rc.right - rc.left;
  s.height = rc.bottom - rc.top;
  s.ok = true;
  return s;
}

// Move the cursor to the client centre (consumes this frame's movement).
inline void WarpCursorToCenter(rex::ui::Window* win, const CursorSample& s) {
  (void)win;
  if (NativeHandle(win)) SetCursorPos(s.centre_x, s.centre_y);
}
#else
inline CursorSample SampleCursor(rex::ui::Window* win) {
  CursorSample s;
  if (!win) return s;
  const uint32_t w = win->GetActualLogicalWidth();
  const uint32_t h = win->GetActualLogicalHeight();
  if (w == 0 || h == 0) return s;
  float fx = 0.0f;
  float fy = 0.0f;
  SDL_GetMouseState(&fx, &fy);  // window-relative, the same space as the size
  s.x = static_cast<int32_t>(fx);
  s.y = static_cast<int32_t>(fy);
  s.screen_x = s.x;
  s.screen_y = s.y;
  s.centre_x = static_cast<int32_t>(w) / 2;
  s.centre_y = static_cast<int32_t>(h) / 2;
  s.width = static_cast<int32_t>(w);
  s.height = static_cast<int32_t>(h);
  s.ok = true;
  return s;
}

// Move the cursor to the client centre through the SDK window (it validates
// the warp, since compositors may drop it; a dropped warp just means the next
// poll reads a larger delta, which the velocity window absorbs).
inline void WarpCursorToCenter(rex::ui::Window* win, const CursorSample& s) {
  (void)s;
  if (!win) return;
  int32_t x = 0;
  int32_t y = 0;
  win->WarpMouseToCenter(x, y);
}
#endif

}  // namespace fable2::hostkeys