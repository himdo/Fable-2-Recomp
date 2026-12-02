# Dog rename dialog can't be confirmed: technical notes

**Status:** no commit yet (research only) · **Commits:** none · **Last checked against:** 57dfcbf (SDK 22ef700)

Claims are labelled **Verified** (checked in this repo, in the SDK at the pinned commit, or in the named upstream source), **Reported** (a source says so, not checked here) or **Inference** (reasoned, not tested). Source: issue #256 and its comments, read through the public GitHub API on 2 Dec 2026.

The code was read on a Mac without game files, so nothing was built or run. SDK paths are relative to `thirdparty/rexglue-sdk/`. Dear ImGui is the SDK's pinned submodule, 1.92.5 (`6d910d5`), read from upstream at that commit.

## Symptom

- **Reported (#256, oiacrasec, 28 Nov 2026):** renaming the dog opens a text-entry dialog with a text field and OK and Cancel buttons. No mouse cursor is shown, so the player can't click OK.
- **Reported (#256, himdo):** confirmed the bug and gave the workaround: F4 shows the cursor, F4 again hides it. The reporter thanked him and closed the issue; himdo reopened it the next day because a workaround isn't a fix.
- **Reported (#256, oiacrasec, after the reopen):** "I compiled the version for Linux; it works better than with Proton", on BazziteOS.

## Summary

- **The dialog is the SDK's ImGui stand-in for the Xbox on-screen keyboard.** The game calls `XamShowKeyboardUI`; the SDK opens a modal `KeyboardInputDialog`.
- **The repo's mouse look keeps the cursor hidden and pinned while that dialog is open.** `KeyboardGamepadDriver` frees the cursor only for its own F4 toggle, photo mode and loss of focus. Nothing tells it an XAM dialog is open.
- **The SDK already counts open XAM dialogs** (`xeXamIsUIActive()`), but the runtime DLL doesn't export it on Windows, and the SDK's own "input active" rule ignores it.
- **Two more problems on the same path:** while the dialog is open, typed letters (and the mouse click on OK) are still sent to the game as pad buttons, and a controller can't operate the dialog at all.
- **The report was most likely seen with the Windows build under Proton, not the native Linux build.** On native Linux the repo never hides the cursor.

## Root cause

### How the dialog is opened (SDK)

- **Verified:** `XamShowKeyboardUI_entry` (`src/kernel/xam/xam_ui.cpp:421`) builds a `KeyboardInputDialog` and runs it through `xeXamDispatchDialogEx` (`:483`). The dialog draws with `ImGui::BeginPopupModal` (`:375`), gives the text field keyboard focus on its first draw (`:380`), and creates the field with `ImGuiInputTextFlags_EnterReturnsTrue` (`:382-383`): Enter submits exactly like OK.
- **Verified:** the OK and Cancel labels are English literals in the SDK (`:389`, `:396`), which is why they show in English whatever the game's language.
- **Verified:** `xeXamDispatchDialog` and `xeXamDispatchDialogEx` broadcast `XN_SYS_UI = true` (notification `0x9`) before the dialog, increment `xam_dialogs_shown_` while it's on screen, decrement it when it closes, then wait 100 ms and broadcast `XN_SYS_UI = false` (`:77-113`, `:117-158`).
- **Verified:** `xeXamIsUIActive()` returns `xam_dialogs_shown_ > 0` (`src/kernel/xam/xam_module.cpp:26-29`) and is declared in the public header `include/rex/kernel/xam/module.h:24`. It's an atomic counter, so it's safe to read from any thread.
- **Verified:** it is **not** in the runtime DLL's curated export list (`src/system/rexruntime.def`; Windows builds link with `/DEF:` from `src/system/CMakeLists.txt:60-84`). Neither is `__imp__XamIsUIActive`. On Linux, ELF builds export with default visibility, so the symbol is reachable there.
- **Verified:** the same dispatch, and so the same problem, applies to every SDK XAM dialog: `XamShowMessageBoxUI` (`MessageBoxDialog`, also a popup modal, `:235`) and `XamShowDirtyDiscErrorUI` (`:519`). `XamShowDeviceSelectorUI` and the headless paths don't open a window and don't touch the counter.

### How the repo hides and pins the cursor (Windows only)

- **Verified:** the whole body of `KeyboardGamepadDriver::GetDeviceState` that reads keys, hides the cursor and recentres it is inside `#ifdef _WIN32` (`src/input/keyboard_gamepad.h:291-602`).
- **Verified:** `looking = focused && mouse_look && !console_open_` (`:372`), or the right-button drag in photo mode (`:373-386`). While `looking`, the driver sets the SDK window's cursor to hidden on the rising edge (`:392-398`) and calls `SetCursorPos` to the window centre on every poll (`:438`).
- **Verified:** `console_open_` is the driver's own guess at whether the SDK's F4 settings overlay is open: it flips on each press of `mouse_unlock_key` (default `F4`, `src/main.cpp:176-182`) while the window has focus (`:315-322`). It doesn't read the overlay's real state. The SDK binds the same key separately (`bind_settings`, `src/ui/rex_app.cpp:439`), so the two can drift apart if either key is rebound.
- **Verified:** nothing in the driver checks for an XAM dialog, for the SDK's F3, Backtick or F7 overlays, or for `is_active()`.
- **Inference:** so while the rename dialog is open, the cursor stays hidden and is snapped back to the centre every poll. Even if something made it visible, the recentring would still trap it.

### The SDK's own "input active" rule ignores XAM dialogs

- **Verified:** `ReXApp` gives every input driver an active callback (`src/ui/rex_app.cpp:250-257`). It returns false when the window lacks focus; otherwise, if none of the four SDK overlays (F3 debug, Backtick console, F4 settings, F7 achievements) is open, it returns true. Only with an overlay open does it return `!WantCaptureMouse`.
- **Verified:** the SDL pad driver (`src/input/sdl/sdl_input_driver.cpp:197`) and the SDK's own keyboard-and-mouse driver (`src/input/mnk/mnk_input_driver.cpp:264-267`) use `is_active()`; the repo's `KeyboardGamepadDriver` doesn't.
- **Inference:** so with no overlay open, `is_active()` stays true while the rename dialog is up, and a real controller keeps feeding the game.

### Input still reaches the game while the dialog is open

- **Verified:** the key-to-pad mapping runs whenever `focused && !console_open_ && !photo` (`keyboard_gamepad.h:342`). The default map (`config/fable2_config.toml:40`) includes `LMB:X`, `Shift:A`, `E:A`, `R:RT`, `B:B`, `Z:LB`, `Q:LT`, `Tab:RB`, `M:Select`, `Escape:Pause` and WASD.
- **Inference:** typing a name (capitals via Shift, letters such as E, R, B, Z) presses pad buttons in the game, and clicking OK with the left button presses X. Whether the game acts on them while its keyboard UI is up isn't known: it may ignore pad input after `XN_SYS_UI = true`. It needs a test.

### A controller can't operate the dialog

- **Verified:** `src/ui/imgui_drawer.cpp` sets no `ImGuiConfigFlags` and feeds ImGui no gamepad input (no `NavEnableGamepad`, no `ImGuiKey_Gamepad*`).
- **Inference:** so a controller-only player can't reach OK or Cancel, and their A press goes to the game instead (see the previous section). Steam Input layouts that map a button to Enter would work.

### Native Linux and Proton

- **Verified:** on Linux the repo's driver doesn't read keys, hide the cursor or recentre it (all of it is `_WIN32`-only), and `Linux.md` says keyboard and mouse controls are Windows-only. The SDK's keyboard-and-mouse driver, which can capture the mouse on Linux, is off by default (`mnk_mode = false`, `src/input/mnk/mnk_input_driver.cpp:26`), and this repo never turns it on. The SDK window starts with a visible cursor (`include/rex/ui/window.h:742`).
- **Inference:** on the native Linux build, the cursor should stay visible and the dialog clickable. The missing-cursor report most likely came from the Windows build under Proton, where Wine runs the Windows path (the reporter mentioned the native build only after the workaround). Native Linux players still hit the controller problem, and Linux.md says they need a controller.

### PR #272

- **Verified:** PR #272 (co-op) rewrites a large part of `src/input/keyboard_gamepad.h`, but keeps the same gates: the key mapping at `if (focused && !console_open_ && !photo)` and `looking = focused && mouse_look && !console_open_`. A fix for this issue touches the same lines, so whichever merges second needs a small rebase.

## Corrections to the first version of this doc

- It said the reporter used "a native Linux build the reporter compiled". The issue's timeline shows the native build was mentioned after the workaround, as an improvement over Proton. On native Linux the repo doesn't hide the cursor at all.
- It suggested `ImGuiDrawer` could say whether a dialog is open. `ImGuiDrawer::HasDialogs()` is useless here: the repo's photo mode dialog is registered for the whole session (`src/core/fable_2_app.h:835-837`), so it's always true. The usable signal is `xeXamIsUIActive()`.
- It said the cursor is freed for "the F4 console". It's the SDK's F4 **settings** overlay, and the driver only tracks it by counting key presses.
- Its fix "have `XamDialog` show the cursor itself" wouldn't work alone: the repo's driver keeps recentring the cursor every poll.

## Proposed fixes (ranked by value for effort)

1. **Treat an open XAM dialog like the F4 overlay (recommended).**
   - **SDK fork, one line:** export `xeXamIsUIActive` from the runtime DLL by adding its decorated name to `src/system/rexruntime.def` (**Inference:** `?xeXamIsUIActive@xam@kernel@rex@@YA_NXZ`; check it against the built DLL's export table). Linux needs nothing.
   - **Repo:** in `KeyboardGamepadDriver::GetDeviceState`, read `rex::kernel::xam::xeXamIsUIActive()` once per poll into `xam_ui`, then add `&& !xam_ui` to the key-mapping gate (`:342`), to `looking` (`:372`, and the photo-mode `looking` at `:382`) and to the injected-movement gates (`injecting` and `inject_live`). The existing logic then shows the cursor, stops recentring, stops the mouse-to-camera path, and re-primes the centre when the dialog closes (`mouse_centered_ = false`), so there's no camera jump.
   - **Linux-safe:** the call sits inside the existing `_WIN32` block, so the Linux build doesn't change. The function itself is cross-platform if Linux gets keyboard and mouse later.
   - **Config key:** none needed. It's a host input fix with no reason to switch it off, and it doesn't change guest behaviour. The maintainer may still want one.
   - **Effort:** small. **Risk:** low; the counter only covers SDK XAM dialogs.
2. **Also make the SDK's active callback return false while `xeXamIsUIActive()`** (`src/ui/rex_app.cpp:250-257`). That stops the SDL pad and the SDK's keyboard-and-mouse driver from feeding the game while a dialog is open, as a console's system UI would. Small SDK change; low risk, but it touches every title on the SDK, so it's a separate PR to the fork.
3. **Let a controller operate XAM dialogs.** Either turn on ImGui gamepad navigation in `ImGuiDrawer` (set `ImGuiConfigFlags_NavEnableGamepad` and `ImGuiBackendFlags_HasGamepad`, and feed it pad state from the input system: medium effort), or give `KeyboardInputDialog` and `MessageBoxDialog` a small pad hook: A = OK with the current text, B = Cancel (smaller). Either way the controller needs fix 2, or its A press also reaches the game.
4. **Repo-only fallback if the SDK can't change soon:** a small always-registered `ImGuiDialog` in the repo whose `OnDraw(ImGuiIO& io)` runs on the UI thread and stores `io.WantCaptureMouse` in an atomic, the way the photo mode dialog stores `ui_wants_mouse()`. **Verified** in ImGui 1.92.5 (`imgui.cpp:5317`, `:5353`): `WantCaptureMouse` is true whenever any popup is open, and both XAM dialogs are popup modals. The catch is that it's also true while the pinned cursor hovers any ImGui window, which could make the lock flicker. Usable, but noisier than fix 1.
5. **Not recommended:** shadowing `__imp__XamShowKeyboardUI` in the exe to track open and close. `CLAUDE.md` treats accidental shadowing of kernel imports as a bug class; doing it on purpose would need the original through `GetProcAddress` or `dlsym`.

## Names needed

None for fixes 1–4: they're host-side. Listing which guest functions call `XamShowKeyboardUI` (the dog rename, and any other naming screen) needs the generated code (`git grep __imp__XamShowKeyboardUI generated/`). If any is mentioned in a later PR, name it then with `/name-functions`.

## Tests that could cover it

- **Native (Catch2, `tests/native/`):** move the gating decision into a pure helper in `input_detail` (inputs: focused, mouse_look, console open, photo mode, XAM UI open; outputs: feed keys, look and lock). Test it next to `test_keyboard_gamepad_map.cpp`, which already includes the driver header without the SDK runtime. Cases: dialog opens → no keys and no lock; dialog closes → lock again; dialog while F4 is open → still free.
- **Python source check (`tests/core/`):** a lighter option that asserts the driver consults `xeXamIsUIActive` in its key and look gates, in the style of `test_world_thread_runscript.py`. More brittle than the native test.

## What changed

Nothing yet.

## Verification (Windows, game files)

1. With mouse look on, rename the dog. The cursor should appear and stay free. Click OK: the name is applied, the cursor hides and locks again, and the camera doesn't jump.
2. Repeat with Enter, then with Cancel.
3. While the dialog is open, type letters that are in the keyboard map (E, R, B, Shift+letter) and click OK. Before the fix, note whether the hero reacts; after it, nothing should reach the game.
4. Repeat with a controller only (after fix 3).
5. Press F4 while the dialog is open and again after it closes, to check the F4 toggle and the new gate don't fight.
6. Run the native Linux build and check the cursor is visible in the dialog.

## Not tested

- Nothing was reproduced or run. The Enter behaviour, the input leak and the controller problem were read in the code, not tried in game.
- Whether the game ignores pad input while `XN_SYS_UI` is set isn't known.
- The decorated export name in fix 1 was written by hand.
- Whether the native Linux build shows the cursor in the dialog wasn't checked.

## Sources

1. [Issue #256: Bug - Dogs name](https://github.com/himdo/Fable-2-Recomp/issues/256)
2. [Dear ImGui 1.92.5 at 6d910d5, imgui.cpp](https://github.com/ocornut/imgui/blob/6d910d5487d11ca567b61c7824b0c78c569d62f0/imgui.cpp)
