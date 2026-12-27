# Linux keyboard and mouse controls: technical

**Status:** branch fix/linux-keyboard-controls, not merged yet · **Last checked against:** d67618c

## Symptom

On Windows the game maps the keyboard to a virtual gamepad through the
`keyboard_gamepad_map` cvar (seeded from `fable2_config.toml [input]`), and
the mouse drives the camera. On Linux every one of those features was dead:
keys did nothing, the mouse did not move the camera, and the host hotkeys
(F4 console, F5 Lua runner, F8 difficulty, the photo-mode keys) never fired.
`Linux.md` recorded this as a known limitation ("Keyboard and mouse controls
... are Windows-only for now").

## Root cause

`src/input/keyboard_gamepad.h` — the synthetic "keyboard gamepad" driver —
wrapped its entire input body in `#ifdef _WIN32` and read the host through
Win32 only:

- `GetAsyncKeyState` for every held key and mouse button (the binding loop,
  the photo-mode hotkeys, F4/F5/F8),
- `GetForegroundWindow`/`GetAncestor` for the window-focus gate,
- `GetClientRect`/`GetCursorPos`/`ScreenToClient`/`SetCursorPos` for the pub
  game cursor and the mouse-look recentering.

On Linux the driver still parsed the map and enumerated the synthetic device,
so the game saw a connected gamepad that reported nothing — exactly "the
keyboard is ignored".

## Design

The SDK's Linux window path is SDL3, and the SDK already ships the missing
translation: `rex::ui::TranslateSDLScancode` (SDL scancode → the Win32-style
`rex::ui::VirtualKey` the map cvars are parsed into by
`rex::ui::ParseVirtualKey`). So the port is a platform layer plus ungating,
not a second input path:

- **New `src/input/host_keys.h`** (`fable2::hostkeys`) — one place for the
  host key/mouse/focus/cursor reads:
  - `KeyHeld(vk)`: Windows keeps `GetAsyncKeyState`; Linux caches
    `SDL_GetKeyboardState` translated through `TranslateSDLScancode` (plus
    `SDL_GetMouseState`'s button mask for VK_LBUTTON...VK_XBUTTON2) once per
    poll in `Refresh()`. The driver refreshes at the top of every poll
    (`PollHostHotkeys`, before its 1 ms latch), so both platforms behave the
    same.
  - `WindowFocused(win)` / `AppFocused()`: Windows keeps the
    foreground-window check; Linux uses `rex::ui::Window::HasFocus`.
  - `SampleCursor(win)` / `WarpCursorToCenter(win, s)`: one cursor read in
    the coordinate spaces the driver needs (client coords for the pub game
    cursor, centre-relative for mouse look). Windows: `GetCursorPos` +
    `ScreenToClient` + `SetCursorPos`, centre in screen coordinates (so a
    window move still trips the "not mouse movement" reset). Linux:
    `SDL_GetMouseState` (window-relative) + the window's actual size, and
    `Window::WarpMouseToCenter` for the recenter. Window moves do not shift
    window-relative coordinates, so on Linux only a resize resets the
    recentering prime — strictly fewer spurious resets than Windows.
  - The VK constants the bridge uses (VK_RBUTTON, VK_SHIFT, VK_OEM_4/6, ...)
    are defined in `fable2` on the Linux side; `rex::ui::VirtualKey` is the
    same enumeration, so a key name in a map cvar and an SDL scancode land on
    the same number and an existing `keyboard_gamepad_map` works unchanged.
- **`src/input/keyboard_gamepad.h`**: the `#ifdef _WIN32` gates around
  `GetDeviceState`, `GetP2DeviceState`, `PollHostHotkeys` and
  `PollPhotoModeKeys` (and the photo-mode member variables) are removed; the
  Win32 calls inside are replaced by `hostkeys::` reads. `IsMouseButton` now
  compares against the VK constants on both platforms.
- **`src/core/fable2_f5_lua.h`**: `poll_f5` uses `hostkeys::KeyHeld` (F5 was
  Windows-only).
- **`src/core/fable2_photo_mode.h`**: `key_down` uses `hostkeys::KeyHeld`.
- **`src/core/fable2_console.h`**: `poll_pause_key` (F9) uses
  `hostkeys::KeyHeld` + `hostkeys::AppFocused`.

## What stays Windows-only

- `src/input/host_pad.h` reads real controllers through XInput directly (for
  the Guide button and `mouse_controller_priority`). On Linux it reports
  "not connected", so `ControllerRecentlyUsed()` is always false and the
  controller-priority suppression of mouse input never triggers; the SDK's
  own SDL gamepad driver still feeds the game. XInput has no Linux equivalent
  that covers the undocumented Guide button, so this stays as is.
- Cursor coordinates on Linux are SDL logical pixels, not physical pixels
  (`mouse_look_scale` is "screen pixels"); identical at scale 1.0, a uniform
  scale factor on HiDPI desktops.

## Verified

- Linux Release build (clang 20 + lld + Ninja) compiles and links with the
  change; Windows behaviour is unchanged by construction — every
  `hostkeys::` read is the same Win32 call it replaced.
- Smoke-run on Linux (Nobara, Wayland, RTX 3070): the game boots to the guest
  start with the change. It then stops at a guest access violation
  (read of guest 0x0) that reproduces identically on the master baseline
  without the change, and the startup content gate reports "incomplete or
  mixed GOTY content" for this machine's `data/` — both pre-existing content
  issues, not input-related.
- Not yet tested in the running game on Linux past that point (keyboard
  walking, mouse camera, F4/F5/F8, photo mode, pub games): the machine's
  game content needs re-extracting or `--skipHash` past the gate first.

## Files

- `src/input/host_keys.h` (new)
- `src/input/keyboard_gamepad.h`
- `src/core/fable2_f5_lua.h`
- `src/core/fable2_photo_mode.h`
- `src/core/fable2_console.h`
- `Linux.md` (known-limitations update)