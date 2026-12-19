# Fix: the autumn Bowerstone Cemetery never loads after the Spire

**Status:** no commit yet (branch fix/cemetery-autumn-scenario) · **Commits:** — · **Last checked against:** 5162170

**Date:** 2026-12-19
**Symptom:** A player asked why the Bowerstone Cemetery's "season change" after the Spire never happens. The disc holds a second, autumn version of the cemetery that no one has seen in play, on the console or in the recomp. The Cutting Room Floor lists it as cut for time.

## Root cause

A misspelling in the original game's script, not a recomp bug.

- `data/scenarios.list` gives the cemetery level as `albion\bwscemetary` (with an **a**), with two scenarios: `defaultscenario` and `ch3_cemetary`.
- `levels.bnk` and `streaming.bnk` hold a full `ch3_cemetary` scenario: its own `autumn_heightfield` (the default uses `spring_heightfield`), models, water, mist, light probes, path data and entity database.
- When the Spire's ten years end, the gameflow script (in its `DebugQC140` step, after the soldier quest finishes) switches the regions to their later versions with `Layers.ActivateScenario`: Bowerlake to `Chapter3`, Dunecrest, Bowerstone Market, Fairfax Gardens, and the cemetery. For the cemetery it passes level `BWSCemetery` and scenario `CH3_Cemetery`, both with an **e**. Every other cemetery reference in the scripts (`IsLevelLoaded`, fast travel, quest setup) uses `BWSCemetary`.
- The four other calls in that step match `scenarios.list` (case aside). The cemetery call matches no level, so nothing changes. No other script activates `ch3_cemetary`.

Checked in the shipped bytecode (`gamescripts.bnk` and the `gamescripts_r.bnk` copy the game runs), not only in the plain-text gameflow source that also ships.

## The fix

`src/lua/autumn_cemetery.lua`, a recomp Lua script, run by the host after every save load (`console::service_world_thread`, in the same after-load block that readies `console_pump.lua`), when `[patches] fix_autumn_cemetery` is on (default **true**).

1. **Corrects the call.** It wraps `Layers.ActivateScenario`. A call for the misspelled pair (compared in lower case) goes to the game's function as `BWSCemetary` / `CH3_Cemetary`; every other call passes through unchanged. The gameflow script looks `Layers` up by name at each call, so the wrapper is in place when a save reaches the end of the Spire.
2. **Catches up saves already past that point.** The same gameflow step switches Bowerlake to `chapter3` just before the cemetery, with no condition, and nothing switches Bowerlake back. So "Bowerlake is on `chapter3` and the cemetery is not on `ch3_cemetary`" means the step ran with the wrong names; the script then activates the autumn version. If the cemetery itself is loaded at that moment, it waits; the next load runs the script again.

Design notes:

- A save load clears the Lua globals, and the wrapper with them, hence the rerun after every load. The wrapper is recorded in a weak table in the Lua registry (as `mouse_direct.lua` does), so running the file again never stacks wrappers.
- Nothing is registered with `GeneralScriptManager`, so nothing ends up in a save (`tests/lua/test_recomp_scripts.py`).
- After replacing `Layers.ActivateScenario`, the script reads it back; if the engine didn't keep the assignment, it logs that and does nothing else.
- Switching the patch off later doesn't switch a save back: the active scenario is part of the save.
- Log lines start with `[console] [autumn-cemetery]`: the catch-up result for each load (`before the Spire's end`, `already autumn`, `activated for this save (now ...)`, `waiting: the cemetery is loaded`) and `corrected the gameflow's cemetery call` when the wrapper fires.

## Files

| File | Change |
| --- | --- |
| `src/lua/autumn_cemetery.lua` | New: the wrapper and the catch-up |
| `src/core/fable2_console.h` | `service_world_thread` runs it after each load when the switch is on |
| `src/core/fable2_config.{h,cpp}`, `config/fable2_config.toml` | New key `[patches] fix_autumn_cemetery` (default true) |
| `launcher/Fable2.Launcher/Fable2ConfigFile.cs`, `MainWindow.axaml.cs` | Reads, writes and shows the key on the Patches page |
| `locales.txt` | `Launcher_PatchFixAutumnCemetery`, `Launcher_DescriptionPatchFixAutumnCemetery` (en only) |
| `tests/lua/test_autumn_cemetery.py` | The names the script corrects to, the Bowerlake marker, the host's gated after-load call, the default |
| `tests/Fable2.Launcher.ConfigTests/Program.cs` | Round trip and default of the key |

## Functions named

None. The C++ side calls no game function: it runs the script with the existing `run_world_script`. The script calls three Lua bindings by their Lua names (`Layers.ActivateScenario`, `Layers.GetActiveScenarioForLevel`, `IsLevelLoaded`, listed in `FABLE2_LUA_API.md`). Their native bodies aren't in the manifest yet; finding them needs the binding table in the decrypted image (`tools/xex_image.py`), left for later.

## Verification

- Script analysis: as above (bank extraction with `tools/bnk.lua` and a Lua 5.1 disassembly, scratch only).
- Tests on Windows 11 (the developer's PC), before and after: `python -m pytest` 750 → 755 passed (the 5 new tests), 1 skipped, 15 xfailed both times; the launcher tests passed both times; the native tests passed both times.
- **Not tested in the game yet.** Needs a save past the Spire (catch-up) and one before the end of the soldier quest (the wrapper). Things only the game can answer:
  - whether the engine keeps an assignment to `Layers.ActivateScenario` (the script logs it if not);
  - whether the autumn scenario actually works: TCRF says it couldn't be properly implemented in time, so it may be unfinished;
  - whether quests in the cemetery (the Gravekeeper's door, the demon door, Hall of the Dead, Lady Grey's tomb entrances) still have what they need in the autumn version.
- No scenario in `tools/scenarios` yet: one needs a post-Spire save, which can't be committed.
