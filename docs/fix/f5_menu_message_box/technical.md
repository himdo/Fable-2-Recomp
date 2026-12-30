# F5 menu dead after a message box: technical notes

**Status:** merged · **Commits:** 136838f (#343) · **Last checked against:** 9233b84

## Symptom

Press F5, choose "Get Player Position" and close the message box. F5 does nothing from then on.

## Root cause

- **Verified:** `FINISHED_TRANSITIONING_TO_GAME` fires after a load, and again when a message box closes. A menu box doesn't fire it. `console::service_world_thread` runs `console_pump.lua` 250 ms after the event.
- **Verified:** `retire_old_scripts` in `console_pump.lua` ends every running script that carries an `_G` field and has no `_Name` or `QuestName`. The F5 menu's script is one, and it is still running at that moment: the console prints `retired 1 old console/F5 script(s)`.
- **Verified:** `__f5_menu_state.registered` then stays `true`, so `F5.lua` never adds its script again.

## What changed

- `src/lua/F5.lua` keeps its script in `__f5_menu_state.script`.
- `src/lua/console_pump.lua` skips that script.
- `tests/lua/test_recomp_scripts.py` checks both.

No game function was hooked or named.

## Verification

| Check, Windows 11 | `master` (9233b84) | This branch |
| --- | --- | --- |
| `python -m pytest` | 811 passed, 3 skipped, 15 xfailed | 812 passed, 3 skipped, 15 xfailed |
| Launcher tests, `tests\run_native_tests.cmd`, `build.cmd package` | — | pass |

The new test fails without the change.

In the game (Windows 11, GOTY Italy), on a copy of the saves:

- Release 1.7.0 on Direct3D 12, whose F5 and console code is the same as on `master`: after "Get Player Position" the clean-up retires one script and F5 opens nothing.
- This branch, on Direct3D 12 and Vulkan: F5 opens the menu again after "Get Player Position", and after a message box opened with `f2 ui msg`.
- A script added by hand to look like one from an old save is still retired.

## Not tested

- A real old save that holds one of these scripts.
- A real pad and keyboard: the console's `pad` and `f5` commands pressed the buttons.
