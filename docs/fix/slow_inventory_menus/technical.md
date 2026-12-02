# Slow inventory menus: technical notes

**Status:** no commit yet (research only) · **Commits:** none · **Last checked against:** 57dfcbf

Claims are labelled **Verified** (checked in this repo), **Reported** (a source says so, not checked here) or **Inference** (reasoned, not tested). Sources: the project's Discord (21 Nov to 2 Dec 2026), as summarised on 2 Dec 2026, and the November research first written up in [player_reports](../player_reports/technical.md) (code read at master 7863041).

## Symptom

- **Reported (a player on Discord):** the inventory menus are slow, with no further detail. Hardware: Ryzen 7 3700X, RTX 4070, 16 GB DDR4.
- Earlier reports of slow menus came from several players during the November research.
- Not known: slow to open, slow to scroll, or low FPS while open, and whether it happens on high-end machines too.

## Root cause

Unknown.

- **Reported:** this matches the most-cited 2008 complaint about the original game ([player_complaints](../../feature/player_complaints/technical.md#inventory-and-menus)).
- **Verified:** the menus are Anark GameFace 4.0.5 presentations whose scripts run in GameFace's own Lua 5.1 state, separate from the game's Lua ([gui_lua_bridge](../../reference/gui_lua_bridge.md), code in `src/core/fable2_gui_lua.h`).
- **Verified:** `GuiManager_Update_82286B40` is the front-end GUI manager's update (subtitles, HUD text). It is vtable[2] of the front-end object, called from `GameFrame_HfTickUpdate_82278C90`, and it times itself with `Timer_GetElapsed_822B6D70` (comments in `fable_2_manifest.toml`). `[patches] gui_every_hf_tick` (default true, `config/fable2_config.toml`) calls it on every HF tick instead of only on LF ticks. Because it measures elapsed time, calling it more often only refreshes the text more often.

Hypotheses, all **Inference**:

1. The original game's own code is slow here, and the recomp runs it the same way.
2. The inventory shows many item icons and models, so first-use shader or texture loading ([shader_compile_stutter](../shader_compile_stutter/technical.md), [texture_reload_stutter](../texture_reload_stutter/technical.md)) could make it worse, especially the first time it opens.
3. CPU-heavy UI logic in GameFace Lua, which would hit weaker single-thread CPUs harder ([busy_area_fps](../busy_area_fps/technical.md)).

It isn't known whether the inventory screens update through `GuiManager_Update_82286B40` or through another GameFace path.

## Proposed fixes

1. Fill the inventory with the console's `giveall items` command ([console_commands](../../feature/console_commands/technical.md)) so the slowdown can be reproduced on demand.
2. Measure with `FABLE2_FPS_METER=1` (worst frame and hitches while opening and scrolling). Open the menu twice: if only the first time is slow, it's loading, not UI logic.
3. Run a time-windowed trace (`FABLE2_TRACE_WINDOW=1`, `FABLE2_TRACE_DELAY`, `FABLE2_TRACE_DUR`) around one menu open, and read `fable2_func_summary.log` to see which guest functions run most.
4. Name what turns up with `/name-functions` (priority 2 on the [mapping list](../../feature/function_mapping/technical.md#prioritised-systems-to-map-next)). Use `tools/run_profiler.cmd` for host-side hot spots.

## What changed

Nothing yet.

## Verification

How to test a fix: with a full inventory, compare the time to open the menu, scroll a full page and switch tabs, before and after, on a release build (debug builds are much slower). Note the CPU.

## Not tested

- Not reproduced or measured.
- The path the inventory screens use wasn't checked.

## Missing info to request

- Slow to open, slow to scroll, or low FPS while open? Only the first time?
- Game version, CPU and GPU, render scale.
