# Slow menus: technical notes

**Status:** open PR · **Commits:** none · **Last checked against:** 1940984

## Symptom

[#299](https://github.com/himdo/Fable-2-Recomp/issues/299): the main menu and the in-game menus are slow on an i7-6700HQ with a GTX 970M. The FPS counter shows about 50, and resolution, MSAA, tick rate and Vulkan make no difference.

## Root cause

**Verified:** the menus' own update falls behind, not the picture. `kScript` in `src/core/fable2_fit_window_ui.h` hooks `GUI.onUpdate` in every Gameface menu. On every update `fixMenus` searched the element tree again, also at 16:9, where every target is the authored value. In the main menu that made the update miss every other 30 Hz tick (`[patches] gui_every_hf_tick`).

`[perf] menu_layout_cache` (#310, [menu_layout_cache](../../feature/menu_layout_cache/technical.md)) already avoided this, but it was off by default.

**Inference:** the reporter's slower processor misses more ticks than the test PC. Nobody has measured it there.

## What changed

- `[perf] menu_layout_cache` is on by default: `config/fable2_config.toml`, the template in `src/core/fable2_config.cpp`, `src/core/fable2_config.h` and `launcher/Fable2.Launcher/Fable2ConfigFile.cs`. No release has the key yet (1.7.0 is older), so players' config files get the new default. A config written by a build of master since #310 can still say `false`.
- The launcher's row moved from the Experimental section to the normal patches (`MainWindow.axaml.cs`), with a new description (`locales.txt`).
- `ws` in the developer console shows whether the cache is on, and the open menu's updates per second, on average since it opened. `kScript` already sent `[fitwin-menu]` every 10 updates; `NoteMenuReport` and `MenuUpdatesPerSecond` in `fable2_fit_window_ui.h` time those.

The Lua script itself is unchanged. No game function was hooked or named.

**Side effect:** with the cache on, the `[ui-layout]` lines are no longer in the game log unless `ws log on` asks for them. `boot` and `waitui` don't need them: they use Gameface's own `fireEvent:` messages, which are read before the log check.

## Verification

Windows 11, i5-8600K, GTX 1080 Ti, Direct3D 12, one Release build, window 2560x1440 at scale 2.

**Updates per second**, from the time between a screen's 1st and 90th update in the game log ("log"), or from `ws`:

| Screen | Cache off | Cache on |
| --- | --- | --- |
| Main menu, 16:9, three starts each (log) | 15.8, 15.6, 15.8 | 28.6, 28.6, 28.7 |
| Main menu, 21:9 (`ws`) | 16.3 to 16.6 | 29.8 to 29.9 |
| Pause menu, 16:9, one start each (log) | 28.8 | 28.8 |
| Pause menu, 21:9 (`ws`) | 29.0 to 29.3 | 30.0 |
| The screen opened from the pause menu, Items first, 21:9 (log) | 13.0 and 18.2 | not in the log; `ws` stays above 28.7 |

In 78 earlier main menu starts on the same PC, all without the cache, the log gives a median of about 15.8.

**Looks:** screenshots with the cache off and on match for the main menu, the character cards on New Game and backing out of them, the pause menu with its map markers, Items and an item page, Weapons, Abilities and an ability page with its preview video, all at 21:9 (`ws aspect 21:9`), and for the pause menu after switching to 16:9 and back while it was open. On an item page the paper shows a vertical seam left of the page at 21:9, with the cache off as well as on.

**Tests:** `python -m pytest`, the launcher ConfigTests and the native tests pass before and after. Python went from 982 to 986 passed: two new tests, and two that were skipped before the SDK submodule and `default.xex` were in place. `tools/scenarios/smoke.txt` passes with the cache off and on. No scenario was added: the update rate depends on the PC.

## Not tested

- The reporter's PC, or any other slow processor. Their picture also runs at 50 instead of 60 FPS, which this doesn't address.
- Shops, and resizing the window by hand (the tests used `ws aspect`, which changes the same value).
- Vulkan and Linux.
- The launcher's moved row, on screen.

## Follow-ups

- The seam in the paper on item pages at 21:9.
