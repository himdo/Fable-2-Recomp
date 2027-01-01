# Menu layout cache: technical notes

**Status:** merged · **Commits:** dbdd03b (#310) · **Last checked against:** 86c7d0b

Ported from NSA88's [PR #301](https://github.com/himdo/Fable-2-Recomp/pull/301) (the "Layout" part of its `docs/feature/lua_performance/`), with the environment switch replaced by a config key. NSA88 offered the PR's work for anyone to take.

## Goal

The fit-window feature (`docs/feature/fit_window/`) runs one Lua chunk (`kScript` in `src/core/fable2_fit_window_ui.h`) in every Gameface presentation as it loads. In a menu (the main menu, the pause menu and the other book screens, shops) it hooks `GUI.onUpdate`, and on every update `fixMenus` finds the menu's elements again (`find`, `child` and `kids`, which search the element tree through Gameface's Lua API) and nudges each one to its target. That also happens at 16:9, where every target is the authored value and nothing moves.

**Reported (PR #301):** in paired 16:9 development builds on one Windows machine, the menu callback averaged 137.45 ms before and 3.01 ms after, and menu updates rose from 7.02 to 26.93 per second. That build also had the PR's other changes (Lua collector, string lookup, SDK patch), and it had the forced layout log off, so the figure is not this change on its own. The PR saw no matching gain in gameplay frame rate.

The goal: an opt-in setting that skips the repeated searches, without changing anything while it is off.

## Design

One config key, `[perf] menu_layout_cache` (default `false` in #310, `true` since [slow_menus](../../fix/slow_menus/technical.md)), read through `fable2::config::Get()` by `detail::MenuLayoutCache()`. `BuildScript` passes it to the chunk as `layoutCache` on the chunk's first line, next to `A`, `dx`, `moveHud` and `logTree`. The chunk is built when a presentation loads, so the setting takes effect for screens loaded after a change (in practice, at the next start).

With `layoutCache` true (all **Verified** in the Lua tests, `tests/core/test_fit_window_ui.py`; in the game, see [slow_menus](../../fix/slow_menus/technical.md#verification)):

- **16:9 shortcut.** A menu loaded at 16:9 (`|A - 16/9| < 0.00005`, which allows for `BuildScript`'s four decimals) makes one full pass and then returns early from `fixMenus` on later updates. It still sends the `[fitwin-menu]` marker every ten updates (`TickVideo` uses it to keep a menu's preview videos from letterboxing the screen) and still runs the pause-fade camera. The first update at another aspect ends the shortcut for good, so the full passes put everything back when the window returns to 16:9.
- **Recorded moves.** A full pass records every `nudge` (element, key, attribute, delta) in `recording`, which becomes `plan` when the pass ends. Later updates replay the plan through `track()`, which still reads each value fresh, so the animation, settle and re-send logic is unchanged. `replay` makes a full pass instead when: there is no plan; the children of `Layer` changed (it then also finds `LeftFrame`, `RightFrame`, `ExpandableMenu`, `Pages` and the cards again); the children of `Pages`, the menu column or the right cover changed; an offset changed (aspect, `__fitwin_tune`, the cards waiting or not); `rebuild` is set (a read failed, or a value turned out to be driven by the game, so `childMove` has to go one level down); the tree log is on; or every 30th update, for nested page components.
- **Swapped elements.** `owners` remembers which element each key was applied to. When a full pass finds a key on another element that does not sit at the value set last, that key's history is dropped, so the new element's own position becomes its base.
- **Map tokens.** A failed `find(layer, "ReusableTokens")` is kept as `false` until a full pass after a page change, instead of searching the whole tree on every update.
- **Errors.** A full pass that fails half way (`pcall(fixMenus)` returns false) never becomes the plan.
- **Log line.** On its first update each menu sends `[menu-layout-cache] <screen> native` (loaded at 16:9) or `cached`; `OnGamefaceMessage` writes it to the game log even with the layout log off.

**The layout log.** On master, `kAlwaysLogLayout = true` makes `LogLayout()` true whatever `fit_window_ui_log` says (test builds always log). `replay` never replays while `logTree` is on, so with the cache on `LogLayout()` returns `fit_window_ui_log` alone, and that cvar's default goes from `true` to `false` (as in PR #301). With the cache off the log stays forced on, so the default change has no effect there; only the `ws` status line now shows `log false`. With the cache on, the whole `[ui-layout]` log (HUD element trees, menu dumps, Gameface script messages, `[native-2d]` quad lines) is off unless `fit_window_ui_log` (`ws log on`) turns it back on, and while it is on the cache only uses the 16:9 shortcut.

**With the cache off** the chunk does exactly what it did on master: the tests that cover the cache-off path pass against master's chunk too (checked once by running them on `origin/master`'s `kScript`). The code moved for the cache (the early `applied` check in `track`, the `waiting` read before `spreadMenu`, `updateShadow`) gives the same results.

**Differences from PR #301:**

- `FABLE_N7_MENU=1` (read once with `getenv`) became `[perf] menu_layout_cache`; the "original path for comparison" is the same key set to false.
- The `[n7-layout]` tag became `[menu-layout-cache]`; `fastLayout` became `layoutCache`; `FastLayout()` became `MenuLayoutCache()`. The forced-log constant `kAlwaysLogLayout` and its comment are kept instead of being folded into `!FastLayout()`.
- The startup line `[fit-window] HUD edge script ready` also says whether the cache is on.
- Comments explain each part of the cache. They are inside the chunk, so they count against its 32 KB guest buffer: the chunk is now about 30 KB (master: 24 KB), and a test fails if it ever stops fitting.
- Not ported: everything else in PR #301, including its `fable2_gui_lua.h` queue-flag change (a separate fix) and its `fable2_hooks.cpp` changes (not needed by the cache).

**Behaviour differences between cache on and off** (Verified in the Lua tests, both arguably fixes): with the cache on, a page the game swaps in is moved on the next update, while the uncached script waits ten updates for it to settle; and pages that replace `Pages` itself while at 16:9 are found on the first resize, while the uncached script keeps its handle to the old `Pages`.

## What changed

- `src/core/fable2_fit_window_ui.h`: the cache in `kScript`; `MenuLayoutCache()`; `LogLayout()` with the cache; `fit_window_ui_log` defaults to `false`; `layoutCache` in `BuildScript`; the `[menu-layout-cache]` line in `OnGamefaceMessage`; the cache in the startup line. Uses the two new names below.
- `config/fable2_config.toml`, `src/core/fable2_config.cpp` (template and reader), `src/core/fable2_config.h`: `[perf] menu_layout_cache`, default `false`.
- Launcher: `Fable2ConfigFile.cs` reads and writes the key; `MainWindow.axaml` and `MainWindow.axaml.cs` add a red Experimental section under Advanced Options > Patches (the same section as in PRs #313 to #315 and #325 to #327) with a row for the key; `locales.txt` has `Launcher_PatchMenuLayoutCache` and `Launcher_DescriptionPatchMenuLayoutCache` (`en` only).
- Tests: `tests/core/test_fit_window_ui.py` (new; restyled from PR #301's `tests/lua/test_fit_window_ui.py` and part of its `tests/core/test_gameface_menu.py`), `tests/Fable2.Launcher.ConfigTests/Program.cs` (the key in the roundtrip), `tests/requirements.txt` (`lupa`, so CI runs the Lua tests instead of skipping them), `tests/README.md`.
- Not in `recomplauncher.json`: like the other `[perf]` keys it is a developer option, not one of the player settings there.

Functions named in `fable_2_manifest.toml`:

| Address | Name | Was | Evidence |
| --- | --- | --- | --- |
| 0x823FE988 | `GuiPresentation_RunLoadScripts_823FE988` | `ProcessAndProcessAndProcess21_823FE988` | Verified at runtime by the fit-window work (the host override after it reaches every Gameface screen, r4 = the presentation); the Lua strings it runs are Reported in the fit-window comment; that this is all it does is Inference |
| 0x823F8908 | `GuiPresentation_RunLuaString_823F8908` | `ProcessAndVcallAndProcess16_823F8908` | Verified at runtime by the fit-window work (the host calls it with r3 = a string object, r4 = the presentation, and the HUD script runs); the vtable +20 step is from the old automatic description; what that slot returns is Inference |

## Verification

On a Mac (no game files, no build), before and after the change:

| Command | Before | After |
| --- | --- | --- |
| `python3 tools/generate_game_versions.py --check` | up to date | up to date |
| `python3 tools/check_manifest_names.py --base origin/master` | OK, 0 new or renamed | OK, 2 new or renamed |
| `python -m pytest` | 747 passed, 4 skipped, 15 xfailed | 780 passed, 4 skipped, 15 xfailed (the 33 new tests in `tests/core/test_fit_window_ui.py`, with `lupa` 2.9 installed) |
| `DOTNET_ROLL_FORWARD=Major dotnet run --project tests/Fable2.Launcher.ConfigTests -c Release` | all passed | all passed |
| `dotnet build launcher/Fable2.Launcher -c Release` | — | builds, no new warnings |

`python3 tools/locale_coverage.py`: `en` complete with the two new keys.

## Not tested

As of #310. The build, the speed and most menus were tested later: [slow_menus](../../fix/slow_menus/technical.md#verification).

- Any build: Windows, Linux, Release or Debug. The renamed override (`GuiPresentation_RunLoadScripts_823FE988`) needs codegen to run with the new manifest.
- In the game: menus at 16:9 and at other aspects with the cache on, a resize away from 16:9 and back, a menu with a preview video (Abilities), the shop front page, the pause menu's map tokens, the main menu's character cards on New Game, and whether menus are faster.
- `tools/check_manifest_collisions.py` (needs a built SDK).
- CI installing `lupa` on Windows.
- No scenario in `tools/scenarios`: the console cannot measure the menu callback's time or read a menu element's position yet.

## Follow-ups

- Measure the cache on its own against master in the same build, with the layout log off in both, to separate the cache from the log.
- If it holds up in the game, decide whether it can become the default, and whether `kAlwaysLogLayout` should go.
