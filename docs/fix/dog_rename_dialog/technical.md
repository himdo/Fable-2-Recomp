# Dog rename dialog can't be confirmed: technical notes

**Status:** no commit yet (research only) · **Commits:** none · **Last checked against:** 57dfcbf

Claims are labelled **Verified** (checked in this repo), **Reported** (a source says so, not checked here) or **Inference** (reasoned, not tested). Source: issue #256, as summarised on 2 Dec 2026. The issue wasn't re-read from this machine (`gh` wasn't signed in).

## Symptom

- **Reported (#256, oiacrasec):** renaming the dog opens a text-entry dialog with a text field and OK and Cancel buttons (Brazilian Portuguese locale). No mouse cursor is shown, so the player can't click OK.
- **Reported workaround:** F4 shows the cursor, F4 again hides it.
- **Reported environment:** BazziteOS, a native Linux build the reporter compiled.
- The reporter closed the issue after the workaround; himdo reopened it because a workaround isn't a fix.

## Root cause

- **Verified (SDK at 22ef700):** the dialog is the SDK's stand-in for the Xbox on-screen keyboard. The game calls `XamShowKeyboardUI`, and `XamShowKeyboardUI_entry` in `src/kernel/xam/xam_ui.cpp` opens a `KeyboardInputDialog`, an ImGui window with the game's title and description, a text field, and OK and Cancel buttons.
- **Verified:** that dialog gives the text field keyboard focus on its first draw, and the field is created with `ImGuiInputTextFlags_EnterReturnsTrue`: pressing Enter in it submits the text exactly like OK. There's no Escape or gamepad handling in the class itself.
- **Verified:** with mouse look on, `KeyboardGamepadDriver` in `src/input/keyboard_gamepad.h` hides the cursor and pins it to the window centre each poll. It frees the cursor only while the F4 console (`mouse_unlock_key`) or photo mode is open. Nothing frees it for an XAM dialog.
- **Inference:** so the cursor stays hidden and pinned while the keyboard dialog is up, which is the bug. The same applies to every other caller of `XamShowKeyboardUI`.

## Proposed fixes

1. Free the cursor while any XAM dialog is open, and restore the previous state when it closes. Two places to do it:
   - in the game: have `KeyboardGamepadDriver` treat "a XAM dialog is open" like the F4 console. Needs a way to ask the SDK whether a dialog is open (`ImGuiDrawer` or the XAM UI state).
   - in the SDK: have `XamDialog` show the cursor itself while it's open.
2. Check a gamepad-only player can confirm. If ImGui gamepad navigation isn't on, a controller player can't reach OK; that would be a separate blocker.
3. List every place the game calls `XamShowKeyboardUI` (other naming screens, if any) and test each. Name the guest callers with `/name-functions`.
4. Reproduce on Windows too. Most of `KeyboardGamepadDriver::GetDeviceState` sits inside `#ifdef _WIN32`, so the Linux build the reporter used may hide the cursor through a different path. That wasn't checked.

## What changed

Nothing yet.

## Verification

How to test a fix: rename the dog with mouse look on, click OK with the mouse, and check the name is applied and the cursor is hidden and locked again afterwards. Repeat with Enter, Cancel, and a controller only. Test on Windows and Linux.

## Not tested

- Not reproduced. The Enter behaviour was read in the code, not tried in game.
- Whether ImGui gamepad navigation is on wasn't checked.
