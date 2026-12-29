# In-game benchmark: technical notes

**Status:** in progress: works in the game, from the menu to the results screen (branch `feature/benchmark-menu`, on top of `feature/benchmark-npc-test` and `feature/benchmark-bowerstone`) · **Commits:** bb79306 (research), adbb4dc (results and commit stamp), f0d5a65 (the run), 53b665e (Bowerstone Market), 9436183 (the test with people), adca002 (limits), 4d62c11 (window size), c6d44b2 (menu) · **Last checked against:** f0de943

Labels: **Verified** means read in the code or measured in the running game. **Inference** means reasoned, not tested.

## Goal

The performance session log ([perf_session_log](../perf_session_log/technical.md)) records whatever the player happens to do, so two sessions are never the same test. The benchmark should play the same scene every time and end with a table: **Current | Previous | Difference**. Players use it to see whether a setting helped, developers to spot a slowdown between builds.

There are two kinds of test:

- **Flying tours, scenery only:** the camera flies a marked route at noon, with the world **frozen** and the whole map cleared of people and animals. Bowerstone Market is written. Westcliff comes next, then maybe Wraithmarsh.
- **[The test with people](#the-test-with-people), in Memory Lane:** 0, 5, 10, 15 and 20 guards, to measure what each group costs. Every step is measured frozen and then **living** (the world runs, so game logic counts too).

This document covers the research (is there a scene that repeats well enough, and what does the build have to respect?) and the code for the results, the camera's route and the run. A run starts from [the main menu](#the-menu-and-the-results), or with `f2 bench run market` or `f2 bench run crowd` in the console.

## Result

| Question | Answer |
| --- | --- |
| Can saves be kept safe? | Yes |
| Is there a scene without a random crowd? | Yes: Memory Lane, with our own cast |
| Is the frozen part repeatable across restarts? | Yes: average FPS within 1.6%, draw calls identical |
| Is the living part repeatable across restarts? | Yes: average FPS within 2.8% |
| Can one run be trusted? | Mostly. On the first PC, two launches in about 25 were about 6% faster for a reason we don't know |
| Does it work on an AMD card? | Yes: [ten runs on a second PC](#a-second-pc-with-an-amd-card), none more than 6.2% apart |

## Design

### The scene

- **Memory Lane**, the area behind a demon door: `Debug.LoadLevel("Albion", "DemonDoors\\DunecrestDD", "DDStartFromDune")`. Outdoors, with no villagers or creature spawners found in its data. (Verified)
- It loads directly from a save in Bowerstone Market in about 9 s, without a cutscene. (Verified) Whether that save had already opened the door isn't known.
- **The usual "loaded" event can't be used.** `FINISHED_TRANSITIONING_TO_GAME` did not fire within 45 s of this jump, although it does after loading a save. (Verified) It doesn't fire for a jump to Bowerstone Market either. What does show in both is that the world stops updating while the area loads (5.5 s for the market, the `O` state in the session log), so that is what the runner waits for.
- **Clock:** `time 12`, then `key = Timing.SetTimeAsStopped(true)`. Keep the key: `LuaTiming_SetTimeAsStopped_8249A910` ignores `false` without it. (Verified)

### The cast

- **20 guards** (`CreatureVillagerGuard`), created with `Debug.CreateEntityAtPosition`, four across and five deep in the lane.
- **Villagers don't work.** Their records pick random clothes, so every launch drew something else. (Verified)
- **Keep them off the rock slope** on the right. In the first test, characters placed there weren't visible in every launch.
- **To hold them still:** `AIManager:ReplaceEntityBrain(e, "IdleBrain")`, `ScriptFunction.DisableSimBehaviours`, `Navigation.StopMoving`, `Navigation.SetMovementPaused(e, true)` and `Health.SetAsInvulnerable(e, true)`. Their reported positions didn't change during a run, or between eight launches. They still sway and turn a little. (Verified)
- **Dog:** `ScriptFunction.DogTeleportToSitAtPosition(position, {direction = vector})` puts it exactly at the position, and it stays there. (Verified) Left alone it stays in place too, but switches between lying and sitting.

### The camera

- **Use photo mode's camera hook** (`src/core/fable2_photo_mode.h`). It works with the world frozen or running.
- **Don't use the console's `freecam`.** It stops the world and with it the game's scripts, so the console gets no more replies. (Verified)
- With the world frozen and the hero left behind, the scenery is still fully detailed about 25 m away. Flying straight ahead leaves the level by about 50 m, so the path has to follow the lane. (Verified; the distances are estimates from speed and time)

### Tours: emptying a town

A tour is a camera flight through a town or area, frozen and without people. The game's own script functions (`scripts\quests\miscfunctions.lua`) empty Bowerstone Market (`BWSMarket`). (Verified in the game)

1. `ScriptFunction.TurnOffTransientsInLevel("Albion", "BWSMarket", true)`, and the same call for `TurnOffGuardsInLevel`, `TurnOffWhoresInLevel` and `TurnOffCoachDriversAndShipCaptainsInLevel`. They stop new arrivals, and `true` also removes the ones already there. Each has a `TurnOn...` counterpart.
2. `ScriptFunction.DebugPutVillageInLimbo()` takes the villagers away.
3. **Some stay behind:** three quest characters on the save used, one of which walks around the tavern, and three crows. Terminate their behaviour and call `Destroy()` on them, as the functions above do. Which ones stay depends on the save's quests, so search for them rather than naming them: `SearchTools.FilterWithEC(SearchTools.StartNewSearch("creature"), Creature.GetECType())` finds everything that lives, the hero and the dog included. Searching for `Villager` misses the animals.
4. **The exit to Bower Lake** (`BMktExitToBL`) stands 9 m from where the hero waits. Close to it, the game shows the journey to Bower Lake on screen, and `Debug.SetDrawGUI(false)` doesn't hide that. Destroying the exit does, and the hero can't leave the map either.
5. **The tavern's door** at the end of the route is closed: `Door.SetOpenImmediately(door, true)`. Don't trust `Door.IsOpen`: it said the door was open while it looked closed.
6. **Let the world run for a few seconds** before it freezes. The area's name stays on screen otherwise.

This only suits a run with saving blocked that ends at the title. The runner also has to:

- **Place the dog.** It follows the hero in one launch and stays behind in the next.
- **Keep the hero and dog out of view, but outdoors.** The runner puts them behind the start of the route. With the hero in a cellar, the sky and the daylight were gone from the whole town.

**The camera can leave the hero behind.** With the hero about 50 m away or right below the camera, the same view had 2631 and 2630 draws and looked the same. (Verified for one view across the bridge) At the end of the market's route the hero is about 175 m away, and the tavern still looked complete.

### Saves

- `SetSavingAsAllowed(false)` (`LuaSaveManager_SetSavingAsAllowed_824EC748`) clears the byte that `SaveManager_CanSave_824EBF30` checks at the start of `SaveManager_Save_824E8990`. An autosave asked for while it was off wrote nothing. (Verified)
- After quitting to the title (`Game_QuitToFrontEnd_8233CAC8`) and loading a save, the same autosave did write. (Verified) `SaveManager_Reset_824EC530` sets the byte back to 1; that the quit is what reaches it is Inference.
- So the run should **block saving before it loads the scene and end at the title screen**, also after an error or a cancel.

### Settings

- `vsync` and `frame_limit` take effect while the game runs, and can be put back: a limit of 30 gave 30 FPS, no limit gave 51 FPS with about 111 screen updates a second. (Verified)
- Resolution scale, MSAA and the renderer need a restart, so comparing those always means comparing two launches.

### What the table should call noise

| Measure | Most launches agree within | Largest difference between two launches | Noise | Run again to confirm |
| --- | --- | --- | --- | --- |
| Average FPS | 2.8% (living, 8 launches) | 7.8% | below 3% | 3% to 8% |
| 1% low | 6.4% (empty scene, 8 launches) | 12.6% | below 9% | 9% to 13% |

- **Now and then a whole launch is about 6% faster by itself,** twice in about 25 launches on the first PC and not in ten on the second. The game draws the same, but waits about 1 ms less per frame for the graphics card. The cause isn't known.
- The limits were first 6% (average FPS) and 7% (1% low). Seven runs of the finished test with people, one of them in such a fast launch, showed that this is too tight: of the 420 comparisons between two of those runs, 21 reached 6% although nothing had changed. None reached 8%. Those runs are described under [Five launches of the test with people](#five-launches-of-the-test-with-people).
- **To confirm a difference, restart the game** and run again. A second run in the same launch would be just as fast.
- These limits come from one PC. Ten runs on [a second one](#a-second-pc-with-an-amd-card) stayed within them.

### Results and comparison

`src/core/fable2_bench_metrics.h` (standard library only) holds everything about a run's numbers. The frame maths comes from `fable2_perf_metrics.h`, so a benchmark and the session log agree on the same frames.

- **`PartRecorder`** collects one part's frames, a lap at a time. A lap's frames count only once it has ended undisturbed. The stutter detector starts afresh for each lap, because the camera jumps back to the start.
- **`SaveRun`** writes `<data>/perf/benchmarks/<yyyyMMdd-HHmmss>/result.json` through a temp file. It holds the scene and its version, the build (version, commit, renderer), the settings, the window's real size and the stats per part. No user names or paths.
- **`LoadPrevious`** returns the newest earlier run that finished, with the same scene and scene version. Raise the scene version whenever its route, cast or location changes. It passes over damaged files: the reader accepts complete JSON only, so a file cut off by a crash never reads as zeros.
- **`CompareRuns`** matches the parts by name, gives a verdict per number and lists the settings, build and renderer that differ. A setting the older run didn't record isn't listed.

| Difference | Average FPS | 1% low |
| --- | --- | --- |
| Below 3% | Noise | Noise |
| 3% to 8% | Small: run again to confirm | Noise |
| 8% to 9% | Better or worse | Noise |
| 9% to 13% | Better or worse | Small: run again to confirm |
| 13% and up | Better or worse | Better or worse |

### The camera's route

A route is a list of points, each a place and a look direction. The first point is the start, so the route never depends on where the game's camera happens to be.

- **`src/core/fable2_bench_path.h`** joins the points into one smooth curve (a centripetal Catmull-Rom spline, which goes through every point and makes no loops) flown at one speed. Ten degrees of turning count as one metre. Where the camera is depends on the time alone, so a slow PC flies the same route in the same time.
- **`src/core/fable2_bench_route.h`** is the tool for marking one, for developers. `f2 bench route <name>` opens a route and keeps it in `console/bench_route_<name>.txt`. From then on, in photo mode:

| Key | Command | What it does |
| --- | --- | --- |
| M | `f2 bench mark` | Marks where the camera is |
| Backspace | `f2 bench unmark` | Takes the last mark back |
| P | `f2 bench preview [seconds]` | Flies the route without measuring (30 s), or stops the preview |

- **Clipping:** the curve between two points can still cut a corner through a wall. Stop the preview there, move the camera to where it should pass and mark it: marks made after a stopped preview go on that stretch instead of at the end.
- `f2 bench points` lists the points in the form the scene list in the code will take.
- The keys do nothing until a route is open, so players' photo mode is unchanged.
- Every route is flown with a field of view of 75 degrees, what the game's camera had when the first route was marked, and no roll.

### The run

`f2 bench run market` plays a whole run by itself, a little over two minutes. It needs a loaded save.

| Step | What happens |
| --- | --- |
| Load | Saving is blocked, then `Debug.LoadLevel` jumps to the area |
| Clear | Noon, clock stopped, everyone removed, hero and dog out of view. The runner counts every creature on the map and clears again, up to four times, until nobody is left |
| Warm-up | One lap that isn't measured: the first lap was about 3% slower in the trials |
| Measure | Two laps of 30 s with VSync and the frame limits off |
| Check | Everyone is counted again. If somebody turned up, the run fails |
| Leave | The player's limits come back, and the game quits to the title without saving. The result is written if the run finished |

| File | What it does |
| --- | --- |
| `src/core/fable2_bench_run.h` | The order of a run. It knows the game only through the `Host` interface, so the native test plays whole runs against a fake game with a fake clock |
| `src/core/fable2_bench_scenes.h` | The list of scenes |
| `src/core/fable2_bench.h` | The real `Host`, on a thread of its own: files, settings and the frame recorder never touch the game's threads |
| `src/core/fable2_bench_state.h` | What the other threads need to know while a run goes on |
| `src/lua/bench_stage.lua` | The steps inside the game. The host writes the step's name to `bench_run.lua`, `console::service_world_thread` runs the script, and it answers through `cprint` |
| `src/core/bench_dialog.h` | The text at the top of the screen |

- **Photo mode's camera flies the route,** also when photo mode is switched off in the settings. The run uses its own photo mode settings, so a player's filter or field of view doesn't count.
- **All controls are off,** the app's and SDK's shortcuts too. Escape or Start stops the run. A stopped run still gives everything back, ends at the title and has no result.
- **An interrupted lap doesn't count.** When the window loses focus or something covers the world, the runner waits up to two minutes for the player and flies that lap again. After five interruptions it gives up.
- **The window has to keep its size** from the warm-up lap to the last one. If it changes, the run ends at the title and doesn't count. The window's shape decides how much of the scene the camera sees: a run at 1718x1360 instead of 2560x1440 drew 2896 objects a frame instead of about 3210, and was 5% faster. (Verified) The result has the size the run was measured at (`window`), not `window_width` and `window_height`, which only say how large the window was at the start. Results made before this don't have it.
- **Which frames count:** only those that began and ended within the lap. The recorder counts from its own first frame, so the runner works out the difference between the two clocks from the frame it read soonest after that frame ended.
- **The text doesn't change during a lap,** so it costs the same in every run.
- **Raise the scene's version** when its route or staging changes. Older results then no longer count as "previous".

### The test with people

`f2 bench run crowd` measures what a crowd costs, in Memory Lane. It takes a little over five minutes.

| Step | Guards | Measured |
| --- | --- | --- |
| 1 and 2 | 0 | 20 s frozen, then 20 s living |
| 3 and 4 | 5 | Same |
| 5 and 6 | 10 | Same |
| 7 and 8 | 15 | Same |
| 9 and 10 | 20 | Same |

- **The guards are the only thing that changes.** The camera hangs still, 3 m above the ground, with all twenty places in view. The hero and the dog are below it, out of view.
- **The same places in the same order:** rows of four, the front row first. These are the places [the cast](#the-cast) was measured in.
- **Placing five more:** the world runs, `people` creates them, `hold` stops them from thinking 3 s later, and they get 8 s to settle before the next part.
- **The check after every part:** exactly the expected number of characters is there, and every guard is within 1 m of their place. Otherwise the run fails.
- **The area counts as deserted** (`deserted` in `bench_stage.lua`), so the switches that empty a town aren't used. Whoever is there is still removed, and the run starts only at zero.
- **The result has ten parts,** `frozen-0`, `living-0`, `frozen-5` and so on, each compared with the same part of the previous run. `CostOfCrowd` gives the difference with nobody there, in FPS and in milliseconds per frame. Milliseconds are the fairer measure per guard: the same extra work costs more FPS in a faster scene.
- An interrupted step is measured again with the same guards.

### The menu and the results

1. **Benchmark** opens a screen that asks which test to play. It is in the main menu, in a submenu of ours called **Options**, above Quit. The game's main menu has no Options of its own. An item is in a submenu when its parent is another item instead of `Root`, as the game's own On and Off are under Subtitles. (Verified in `FrontMenu_Populate`)
2. After the choice, a text at the top asks the player to load a save. The game has the buttons again, so the player loads it as usual. Choosing Benchmark again is the way back, and starting a new game cancels it.
3. Once the save is there, the run starts by itself. It first waits until the game has been going for 20 s without a break, with the controls off. A script right after a load crashed the game for some saves, and photo mode waits as long for the same reason.
4. After the run, at the title screen, the results open by themselves, also for a run from the console.

| File | What it does |
| --- | --- |
| `src/core/fable2_bench_menu.h` | Which screen is open, and its buttons. While one is open the game sees no buttons, and the press that closes it doesn't reach the game |
| `src/core/fable2_bench_view.h` | The table as text: Current, Previous, Difference |
| `src/core/bench_dialog.h` | Draws them, in the style of the difficulty cards |
| `src/menu/menu_items.h`, `main_menu.cpp` | The main menu's items and their submenu |

**The results** are one page for a tour: average FPS, 1% low, slowest frame, stutters and what held the frame rate back. The test with people has a page for the world standing still and one for the world moving, each with the average FPS, what the guards cost in milliseconds, and the 1% low per step.

- Only the average FPS and the 1% low get a verdict. The slowest frame and the stutters vary by chance, and the guards' cost isn't a score.
- Below the table: which settings, build or renderer changed since the previous run, and when to run again.
- The lines get closer together when there are many, so a page fits on any window.

### Commit stamp

A local build had nothing that said which code it was. `tools/stamp_build_info.py` now runs after each link of the game and writes a `commit` key into the `fable2_build.json` next to the exe: the short commit id, with `-dirty` when tracked files had uncommitted changes. The session log's `build` has it too.

- It isn't the `version` key, because the launcher treats a build with a version as a release.
- CMake configures the file in `build_info/` in the build folder. The exe's folder is CMake's own output folder, so a reconfigure would otherwise put the file back without its commit.
- Without git the key is left out, and the build goes on.
- A file whose line endings alone changed doesn't count. Codegen writes `fable_2_manifest.toml` and `generated/rexglue.cmake` back with other line endings, so the first full build called itself `-dirty` straight after a commit. (Verified) That is why the script asks `git diff` and not `git status`.

### What the living part can hide

The living part's slow frames sit on multiples of 66.7 ms: in each of the 13 launches with a cast, 92% to 100% of the gaps between slow frames (more than 1.2 ms above the median) were within 10 ms of one. The frozen part has no such frames. (Verified in `frames.csv`) That is the rhythm of the game's world update: it runs 15 times a second (Verified in photo mode's log: 15 or 16 updates in each second; see `high_tick_rate` in `fable2_config.toml`). That the update is what makes those frames slow is Inference.

When three frames fit exactly in one 66.7 ms step, the average can stay at 45 FPS. Launches `20261224-183152` and `20261224-183855` both averaged 45.01 FPS, although the first was about 6% faster in the empty scene. (The numbers are Verified, the cause is Inference)

So the **frozen part is the one to trust for small differences**, and the results screen should say so.

## What changed

- **Named in the manifest:**
  - `0x824EC530` `SaveManager_Reset_824EC530` (was `sub_824EC530`)
  - `0x824EC748` `LuaSaveManager_SetSavingAsAllowed_824EC748` (was `sub_824EC748`)
  - `0x8249A910` `LuaTiming_SetTimeAsStopped_8249A910` (was `sub_8249A910`)
- `tools/scenarios/benchmark_stage.txt`: sets up the scene and checks it, with its entry in `tests/tools/test_run_scenario.py` and `tests/README.md`.
- `src/core/fable2_bench_metrics.h` and `tests/native/test_bench_metrics.cpp`, added to `tests/run_native_tests.cmd`.
- `src/core/fable2_bench_path.h` and `src/core/fable2_bench_route.h`, each with a native test. The route tool is called from photo mode (`step_bench_route` in `fable2_photo_mode.h`), its keys are in `keyboard_gamepad.h`, its commands in `fable2_console.h` and its messages in `locales.txt` (`Game_Benchmark_Route_*`).
- The files of [the run](#the-run), `tests/native/test_bench_run.cpp`, and an empty `src/lua/bench_run.lua`, which has to exist when the game starts. `recomp_scripts.h` leaves the game folder's copy of it alone, as it does for the console's.
- Hooks for the run: `fable2_photo_mode.h` (camera and pad), `keyboard_gamepad.h` (keys), `fable2_console.h` (script, answers, `bench run` and `bench cancel`), `photo_mode_dialog.h` (no panel) and `fable_2_app.h` (the text, the SDK's shortcuts).
- `tools/stamp_build_info.py` and `tests/tools/test_stamp_build_info.py`, called from `CMakeLists.txt`.
- `src/core/fable2_perf_session.h`: `BuildVersion` became `BuildInfo(folder, key)`, and `session.json` has `build.commit`.

## Verification

**Setup:** Windows 11, i5-8600K, GTX 1080 Ti, D3D12, 2560x1440 with resolution scale 2, VSync and the frame limit off, a local Release build of `feature/performance-optimizations` (d061983), which may include uncommitted work on an MSAA option. Every launch was a full restart. FPS is the game's own frame rate, from `frames.csv` of the session log. The camera stood still.

### Eight launches with the final cast

Sessions `20261225-231519` to `20261225-233321`, 20 s per part.

| Part | Average FPS | Spread | 1% low | Spread | Draws per frame |
| --- | --- | --- | --- | --- | --- |
| Empty scene | 50.5–51.4 | 1.8% | 42.7–45.5 | 6.4% | 2668, identical |
| Frozen | 45.6–46.4 | **1.6%** (limit 2%) | 42.9–44.7 | 4.2% | 3534, identical (limit 1%) |
| Living | 41.5–42.7 | **2.8%** (limit 5%) | 36.2–37.9 | 4.5% | 3541, within 0.01% |

Spread is the highest minus the lowest, divided by the mean. The graphics card ran at 1936 MHz in every launch, and no new pipelines were created while measuring.

### Five launches with a mixed villager cast (rejected)

Sessions `20261224-182929` to `20261224-183855`, 24 s per part. Frozen: average FPS spread 5.3%, draws 4.8%. Living: average FPS spread 2.8%, 1% low 8.5%.

There were two causes. The cast differed per launch, and launch 2 (`20261224-183152`) was faster by itself: its empty scene ran at 53.8 FPS against 50.8–51.1 in the other four, with the same number of draws. Its wait for the graphics card was shorter. The clock speed wasn't logged that day, and it didn't happen again in the eight later launches, so the cause is unknown.

### Other checks

- **Saves:** file hashes matched the backup after each of the 14 staged launches. In the session that tested saving, only the deliberate autosave changed a file.
- **`benchmark_stage.txt`:** PASS in the game (45 s), straight after `smoke.txt`. The picture shows the guards and the sitting dog, the game was still running after the quit to the title, and the saves were unchanged.
- **`python -m pytest`:** 796 passed before, 802 after (3 skipped and 15 xfailed both times). The six new ones are the standard checks on the new scenario file.
- **`tools/check_manifest_names.py`:** OK, three renamed entries.

### Bowerstone Market, emptied

Sessions `20261225-235634`, `20261226-000210` and `20261226-000524`, on the same PC and settings as above. World frozen, camera still, 20 s per view.

| | Launches | Average FPS | Spread | Draws per frame | Spread |
| --- | --- | --- | --- | --- | --- |
| Town square, everyone removed | 2 | 49.2 and 49.2 | below 0.1% | 3606 and 3619 | 0.4% |
| Tavern, three characters left | 3 | 56.7–59.1 | 4.2% | 2650–2706 | 2.1% |

- **Villagers:** 54 at the start, 50 after the four switches, 3 after the limbo call, 0 after removing the rest. The 3 were still 3 after two minutes, so nobody new came.
- The tavern misses the limits (3% FPS, 1% draws). One of the characters left behind, and the dog, were somewhere else each time.
- In the square, the dog was in view in only one of the two launches, which probably explains the 13 draws. (Inference)
- The graphics card's clock speed wasn't logged in these launches.
- Only two launches used the final setup, not the planned three. The tour gets its own test over five launches before it goes in the menu.
- Save files matched the backup after every launch.

### Results code and commit stamp

- **Native tests:** `bench-metrics.exe` passes. It covers laps that count and laps that don't, the verdict limits, runs with other settings, writing and reading back, a file cut off at every possible place, and finding the previous run.
- **`python -m pytest`:** 802 passed before, 811 after (3 skipped and 15 xfailed both times).
- **`stamp_build_info.py`** was run by hand on an existing build's file and gave the right commit. The CMake step gave the same result in a small test project, also after a reconfigure, and `src/main.cpp` compiles with the changed session log. A full build of this branch writes the commit too. So does a session log written by that build, which also lists the settings that changed during the session.

### Route code

- **Native tests:** `bench-path.exe` and `bench-route.exe` pass. They cover the curve (through every point, one speed, the short way round, by time alone), the route's file, marking, taking marks back, previews, and marks on the stretch where a preview was stopped.
- **`python -m pytest`:** 814 passed, 1 skipped, 15 xfailed. The build succeeds.
- **In the game:** the user marked the market's route and watched the preview. Nothing clips except the closed tavern door, and the speed is right. The curve stays within about a metre of the line that was flown.

### Trials of the market route

Laps of 15 s in one session, world frozen, everybody removed, VSync and the frame limit off. Same PC as above. Each row is one lap, so these numbers decided the staging and are not results.

| Hero | Average FPS | 1% low | Draws per frame | |
| --- | --- | --- | --- | --- |
| At the gate | 55.2 | 33.6 | 2935 | The exit's text is on screen |
| In a cellar | 68.7 | 37.6 | 2595 | Rejected: no sky or daylight |
| At the gate, exit removed | 56.8 | 50.0 | 2928 | Used |

Before clearing there were 53 villagers and 3 crows. Afterwards only the hero and the dog were left, before and after the flights. The saves matched the backup.

### The run's code

- **Native tests:** `bench-run.exe` passes. It covers a whole run, a step that fails, an area that won't empty, somebody turning up during the laps, a load that never ends, stopping at three moments, interrupted laps, and a window that changes size before, during and after the laps.
- **In the game** (26 December, one start of the game, a copy of the save, same PC as above, resolution scale 2, 2560x1440):

| Run | Average FPS | 1% low | Slowest frame | Draws per frame |
| --- | --- | --- | --- | --- |
| `20261226-162324` | 53.6 | 47.1 | 22.8 ms | 3207 |
| `20261226-162626` | 53.5 (-0.1%) | 47.7 (+1.2%) | 21.7 ms | 3209 |

- A run takes 2 minutes and 10 seconds. Six characters or animals were left after the game's own functions, and none after the runner's.
- **Stopping:** Escape during the warm-up lap and `f2 bench cancel` during a measured lap both ended at the title within 6 seconds, without a result.
- **Interruptions:** another window in front voided the lap, which started again when the game was back. With the window left there, the run gave up after two minutes and went to the title.
- **Blocked keys:** F4 and F9 did nothing.
- VSync, the 60 FPS limit and the frame recorder had the player's values after every one of these. The saves matched the backup.
- The Start button on a controller wasn't tried.

### Five launches of the market tour

One run per start of the game, 26 December 17:10 to 17:25, same PC and settings as the two runs above. Each run was the first thing the game did after loading the save.

| Run | Average FPS | 1% low | Slowest frame | Draws per frame |
| --- | --- | --- | --- | --- |
| `20261226-171046` | 55.2 | 48.8 | 21.4 ms | 3209 |
| `20261226-171353` | 55.0 | 48.9 | 21.1 ms | 3213 |
| `20261226-171706` | 55.3 | 49.9 | 20.9 ms | 3207 |
| `20261226-172014` | 55.0 | 49.9 | 21.4 ms | 3212 |
| `20261226-172322` | 55.3 | 49.7 | 21.6 ms | 3208 |
| **Spread** | **0.6%** | **2.3%** | 3.3% | 0.2% |

- **Within the limit** of 3% for a frozen part. No run had a stutter, nobody was left on the map before or after the laps, and the saves matched the backup after every launch.
- The graphics card ran at 1936 MHz in all five, at 41 to 45 °C, and was 67% to 68% busy.
- **The two runs of 50 minutes earlier were about 3% slower** (53.6 and 53.5 FPS), so all seven together spread 3.3%. Both the time spent on draws (5.8 ms a frame against 5.4 to 5.5) and the wait for the graphics card (9.4 ms against 9.2) were longer. Why isn't known: the clock speed wasn't logged then, and the game was rebuilt in between, with the same drawing code. So compare runs made shortly after each other, and don't trust a difference of about 3% between two moments of the day.
- `limited_by` says `gpu`: waiting for the graphics card takes half of each frame. The card is still idle for a third of the time, because the processor and the card partly wait for each other. (Inference)

### The test with people

- **Native tests:** `bench-run.exe` and `bench-metrics.exe` pass. They cover the order of the steps, more people each time, somebody else turning up, a guard who is missing or walked away, an interruption while placing and while measuring, and the cost against nobody there.
- **`bench_stage.lua`** ran in Lua 5.1 against a small imitation of the game: every step answers, and the places are within 1 cm of the ones measured in the research.
- **`python -m pytest`:** 814 passed, 1 skipped, 15 xfailed, before and after. The build succeeds.

**In the game:** two runs in one start, `20261226-235317` and `20261226-235923`, on the same PC and settings as above. A run takes 5 min 20 s.

| Guards | Frozen FPS | Against none | Living FPS | Against none | Draws per frame |
| --- | --- | --- | --- | --- | --- |
| 0 | 53.0 and 52.7 | | 51.9 and 51.2 | | 2562 and 2561 |
| 5 | 50.6 and 50.2 | +0.9 ms | 48.3 and 47.7 | +1.4 ms | 2785 and 2784 |
| 10 | 49.1 and 48.8 | +1.5 ms | 45.1 and 45.0 | +2.8 ms | 2976 and 2977 |
| 15 | 47.9 and 47.7 | +2.0 ms | 45.0 and 44.0 | +3.1 ms | 3165 and 3167 |
| 20 | 46.5 and 46.1 | +2.7 ms | 42.9 and 42.1 | +4.1 ms | 3402 and 3404 |

- **The two runs agree** within 0.9% (frozen) and 2.2% (living) for the average FPS. The 1% low agrees within 1.6% (frozen), and in the living parts within 1.1% except for one that differs 7.4% (15 guards).
- **A guard costs about 0.13 ms a frame** when frozen and 0.2 ms when living, on this PC.
- **The steps can be told apart when frozen:** neighbours differ by 2.3% to 4.6%, more than the 0.9% between the runs.
- **Not always when living:** 10 and 15 guards both gave 45 FPS in the first run. That is the 45 FPS effect described [above](#what-the-living-part-can-hide), so don't read it as "five more guards are free".
- **The view:** all twenty places are visible, and the hero and the dog aren't. The game outlines one guard in purple, the one the hero would target, and it was the same guard in every step. So the first five also pay for that outline.
- No stutters, every count right, the player's limits back after the first run, saves identical to the backup. The graphics card ran at 1936 MHz during all measured parts of the second run (not logged in the first). Pictures were taken during the first run, so the second is the cleaner one.

### Five launches of the test with people

One run per start of the game, `20261227-001709` to `20261227-004231`, same PC and settings.

| Part | Launch 1 | Launches 2 to 5 | Spread of 2 to 5 | Spread of all five |
| --- | --- | --- | --- | --- |
| `frozen-0` | 56.1 | 52.8–53.1 | 0.7% | **6.3%** |
| `frozen-5` | 53.3 | 50.4–50.7 | 0.5% | 5.6% |
| `frozen-10` | 51.7 | 49.0–49.3 | 0.7% | 5.6% |
| `frozen-15` | 50.4 | 47.8–48.1 | 0.6% | 5.3% |
| `frozen-20` | 48.7 | 46.2–46.5 | 0.7% | 5.4% |
| `living-0` | 54.6 | 51.6–52.1 | 1.0% | 5.7% |
| `living-5` | 50.8 | 48.2–48.5 | 0.7% | 5.3% |
| `living-10` | 48.5 | 45.0–46.0 | 2.2% | 7.6% |
| `living-15` | 46.1 | 44.5–45.0 | 1.0% | 3.4% |
| `living-20` | 45.0 | 42.6–42.9 | 0.8% | 5.5% |

- **Not within the limits** of 3% (frozen) and 5% (living), because of launch 1. The other four are well within them.
- **Launch 1 was 5% to 6% faster in nearly every part,** from the start to the end. The draws were the same. In the session log, the wait for the graphics card was about 1 ms shorter per frame (9.96 against 10.89 to 11.04 ms in the empty lane); the other times were almost the same. The card ran at 1936 MHz in all five launches. This is what launch `20261224-183152` did too, and it's now the second in about 25 launches. The cause is still unknown. The speed of the card's memory wasn't logged.
- **What a crowd costs doesn't depend on the launch.** Twenty guards added 2.68 to 2.71 ms per frozen frame in all five launches, the fast one included. The comparison is made within one run, so whatever makes a launch fast drops out. Living, it was 3.9 to 4.2 ms.
- **The limits for the verdict were too tight for this.** Launch 1 is 6.3% above launch 2 in `frozen-0`, and `CompareRuns` said "better" from 6%. They have been [raised](#what-the-table-should-call-noise) since.
- **A real interruption:** in launch 5 the player switched to another window for a moment during `frozen-20`. The step was measured again, and its result fits the other launches.
- No stutters, all counts right, and the saves matched the backup before and after every launch.

### A second PC, with an AMD card

Five starts per test on 27 December (`20261227-170102` to `20261227-174055`), after one practice run each, with a build of 6a6d4b1. D3D12, 2560x1440 at resolution scale 2, and the same save and picture settings as on the first PC. AMD's own frame generation, upscaling and limits were reported off.

| | First PC | Second PC |
| --- | --- | --- |
| Processor | Intel Core i5-8600K | Intel Core Ultra 7 270K Plus |
| Graphics card | NVIDIA GTX 1080 Ti | AMD Radeon RX 9070 XT (driver 32.0.32031.5009) |

The FPS below is the middle one of five runs. The first PC's numbers are the five launches described above, its fast launch included.

| Part | First PC | Second PC | Times as fast | 1% low, first and second | Spread, second PC |
| --- | --- | --- | --- | --- | --- |
| Market tour | 55.2 | 109.6 | 1.99 | 49.7 and 92.4 | 1.7% |
| `frozen-0` | 53.0 | 143.3 | 2.70 | 50.5 and 125.1 | 2.3% |
| `frozen-5` | 50.6 | 134.5 | 2.66 | 48.2 and 116.6 | 2.1% |
| `frozen-10` | 49.1 | 127.6 | 2.60 | 47.1 and 109.6 | 3.0% |
| `frozen-15` | 48.0 | 121.8 | 2.54 | 45.8 and 104.1 | 2.0% |
| `frozen-20` | 46.4 | 115.8 | 2.49 | 44.3 and 100.0 | 2.1% |
| `living-0` | 51.9 | 133.4 | 2.57 | 45.5 and 94.9 | 4.6% |
| `living-5` | 48.5 | 119.7 | 2.47 | 42.4 and 89.4 | 3.4% |
| `living-10` | 45.8 | 109.0 | 2.38 | 40.6 and 82.9 | 4.5% |
| `living-15` | 45.0 | 104.9 | 2.33 | 42.2 and 81.4 | 1.0% |
| `living-20` | 42.9 | 98.4 | 2.30 | 37.7 and 74.1 | 6.1% |

- **It works on an AMD card.** All ten runs finished the first time, without stutters, and the saves were unchanged. The draws per frame are within 0.2% of the first PC's, so both drew the same scene.
- **The limits for the verdict hold there too.** Of the 220 comparisons between two of these runs, 31 reached 3% and none reached 8%; the largest was 6.2%. All but one of the 31 were in living parts. The 1% low differed by 7.4% at most, below its 9%.
- **The runs agree a little less well** than on the first PC, where the frozen parts spread 0.5% to 0.7% without the fast launch. No launch stood out as a fast one here.
- **Twenty guards cost less time, but a larger share.** They added 1.6 to 1.8 ms to a frozen frame (2.7 ms on the first PC). That is 19% to 20% of the FPS, against 12% to 13%. Living, it was 2.3 to 2.9 ms.
- **`limited_by` says `gpu` in every part.** Waiting for the card took about half of each frame, yet the card was only about 70% busy, much like on the first PC.
- **In the market the card ran at only about 1600 MHz,** against roughly 2300 to 3200 MHz in the test with people, at a similar load. It was about 50 °C at its hottest point, so heat isn't the reason. The wait for the card became 1.9 times as short in the market, and 2.8 to 3.2 times in the frozen parts with people. The low clock may be why the market gained less, for example because the driver saves power while the card is partly idle. (Inference) If so, the market tour also measures what the driver does with the clock.
- **The [45 FPS effect](#what-the-living-part-can-hide) is hardly visible there.** `living-15` averaged 104.4 to 105.4 FPS in all five runs, close to seven frames per world update, but the frame times don't show a clear lock.
- **What this can't tell:** the processor and the card both differ, so the share of each is unknown.
- **The builds differ.** The first PC's runs came from earlier builds of the benchmark. One run of the test with people there with a later build (f0de943, `20261227-141456`) gave 52.5 FPS in `frozen-0` and 46.2 in `frozen-20`, in line with launches 2 to 5.
- The first PC had a 60 FPS limit in its settings and the second had none. The benchmark lifts the limit, and `limiter` was 0 ms during the runs on both.

### The menu and the results screen

- **Native tests:** `bench-menu.exe` passes. It covers the buttons (one press at a time, and none that reaches the game by accident), the table for both kinds of test, a first run without a previous one, and the notes. `bench-run.exe` also covers the wait after a load.
- **`python -m pytest`:** 814 passed, 1 skipped, 15 xfailed. The build succeeds.
- **In the game:** the user played both tests from the menu in one start (`20261227-143359` and `20261227-143709`) and found the menu fine. Both runs finished, the settings file still had the player's limits and the saves were unchanged. Afterwards Benchmark moved into its Options submenu; the user looked at that too, without starting a run.
- **Another save gives other numbers.** Those two runs used another hero than the runs before them. The camera's route and the settings were the same, but each frame had 30 to 50 fewer draws. In the test with people the average FPS was 3% to 4% higher frozen and 3% to 8% living, and the 1% low 3% to 5% and 11% to 16%. (Verified, one run per hero) The hero and the dog are out of view, so why isn't known. The result doesn't say which save was used, so the table can call this "better".

## Not tested

- **A window that changes size** during a run in the game, only in the native test. The run that led to the check was real.
- **Stopping the test with people** in the game, only in the native test.
- **Warm-up after a settings change.** With a warm shader cache, at most two pipelines were still being created, 10 s or more before measuring.
- **Followers.** None were seen on the save used.
- **Scenery loading** with the hero more than about 50 m from the camera, and any camera distance with the world running.
- **Tours:** a save with other quests, and any area besides Bowerstone Market.
- **Vulkan and Linux,** and PCs other than [these two](#a-second-pc-with-an-amd-card).
- **The market tour with the AMD card's clock held high,** which would show whether the low clock costs FPS. A higher resolution scale wasn't tried there either.
- **Saves other than one single-player save** with a living dog.

## Follow-ups

Still to build, as small pull requests on top of the performance tracker:

1. Done: metrics, comparison, result file and a commit stamp for local builds, with native tests.
2. Written: the runner, camera path and staging, the Bowerstone Market tour, and the test with people in Memory Lane.
3. Written: the menu item, the results screen and the `locales.txt` keys. Tried in the game.
4. More tours: Westcliff, then maybe Wraithmarsh. Enemies there come from spawners that also have to be switched off. The market looks different at different points in the story, so a changed map must not be compared with an earlier run.
5. Find out why some launches are about 6% faster.
6. A hero that is the same for everyone. Until then, don't compare results from different saves.
7. Optional: a launcher view and automatic comparison of settings.

The results screen must give no better or worse verdict on the slowest frame or the number of stutters.

Found along the way: `tools/scenarios/time.txt` ends with `stoptime off`, which passes no key. By the code above, that leaves the clock stopped. (Inference, not checked in the game)
