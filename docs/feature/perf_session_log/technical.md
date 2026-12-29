# Performance session log: technical notes

**Status:** in review, PR #318 (branch `feature/performance-tracking`) · **Commits:** 5c5e766 · **Last checked against:** c9b4832

Part of the performance project (`docs/feature/performance_settings/`): Phase 1b. The launcher screen that reads these files is Phase 1c (`docs/feature/perf_history_screen/`).

## F3 panel

The SDK pinned at e85f09f invokes the guest stats provider while its F3 ImGui window is drawing. The game opens and closes one sibling window in that callback, leaving the built-in FPS, graph and recorder display intact. No key handler, SDK change or extra recorder cursor is required.

The UI requests one refresh with a coalescing flag and tries to copy a small snapshot. Only the existing writer computes the tail metrics and samples named threads, at most once per second while requested. The bounded copy of the last 4,096 committed gameplay times uses the session's ComputeStats. Gameplay stutters cover the session. The transition count includes stutters marked O and the held tail discarded on transition to O. Menu and photo frames are excluded. The summary and CSV formats stay unchanged.

The interval uses the writer's process CPU delta, divided by recorded swaps. The extra panel is Windows-only and uses thread descriptions and GetThreadTimes. A missing thread, new ID or changed start time invalidates the delta. These are whole-thread CPU times. GPU Commands CPU and the idle, fence and pipeline wait zones measure different things and must not be added. End submission is host command submission time. Translation and pipeline counts describe host activity, without assigning a particular hitch to a shader.

Run the native performance tests in tests/native/test_perf_metrics.cpp. In game, open F3 during startup, play until the 0.1% low fills, then open a menu and change area. Check that the gameplay count pauses outside play, the transition counter is separate and the panel closes with F3. Compare the last complete interval against frames.csv and seconds.csv. Recheck with session_log off and with an explicit frame_recorder override of zero.

## Goal

Record how the game ran during every play session, in files the launcher can read after the game closes. The launcher closes when the game starts, so there is no live link to talk to; files also survive a crash and can go with a bug report.

## Design

### Where the frames come from

- **Source:** the SDK's frame recorder (`rex/perf/frame_recorder.h`), with the incremental read from SDK `feature/frame-recorder-read` (4499959). That commit adds two functions:
  - `rex_frame_recorder_read` with a cursor;
  - `rex_frame_recorder_end_frame_events`, which records the textures loaded, KB uploaded, shaders translated and pipelines created during each frame.
- **Turning it on:** `Fable2App::OnPostSetup` sets `frame_recorder` to 1 when `[perf] session_log` is on, unless the player set the cvar themselves.
  - This happens in `OnPostSetup` because `frame_recorder` is a GPU-plugin cvar, registered only once the plugin is loaded.
  - Level 1 records the frame sections plus one per draw.

### The writer thread (`src/core/fable2_perf_session.h`)

- **Lifecycle:** started in `OnPostSetup` next to the title-bar meter.
  - **It is stopped in `OnWindowCloseRequested`**, once the close is going ahead (hardcore saving can hold it back). Closing the window ends the process straight away: `ReXApp::OnClosing` calls `std::_Exit(0)` after `TerminateTitle`, and `OnShutdown` never runs.
  - The first in-game test found this: the session stayed `"complete": false`.
  - `OnShutdown` still calls `Stop()` for any other way out. A second `Stop()` does nothing.
- **Every 100 ms** it takes the new rows with `rex_frame_recorder_read`. Each row is tagged with the game state at that moment, so state boundaries are accurate to about 3 frames at 30 FPS.
- **Once a second** it writes the rows and one per-second line, then flushes.
- **Nothing runs on the frame path.** The only per-frame cost is the recorder itself.

### Game state (`src/core/fable2_perf_state.h`)

- **Sampling:** the `GameWorldState_Update_821D43D8` override (`src/core/fable2_photo_mode.h`) already samples `world_is_top()` every 250 ms for the co-op gate. It now takes the same sample while the writer runs (`perfstate::Wanted()`), plus whether photo mode is on (`Phase::kOn`).
- **The states:**

| State | Meaning |
| --- | --- |
| G | The world is on top: gameplay |
| M | The world is updating under something: pause, map, inventory, dialogue, cutscenes |
| O | The world update hasn't been sampled for 1 s: front end, loading |
| P | Photo mode is on |

- **O comes late.** The state only changes once the world has been still for a second, so the first moments of a load or a quit are still marked G. The gameplay numbers leave them out (see Metrics); `frames.csv` keeps the state as it was sampled.
- **The pause menu can be O instead of M.** The one pause menu in the 22 sessions recorded from 20 to 26 December 2026 was. The gameplay numbers leave out both, but after O the 10 s settle time starts again.

### Files

Each session goes in `<data>/perf/sessions/<yyyyMMdd-HHmmss>/`, where `<data>` is `fable2::dataroot::Resolve` (RecompLauncher's `{data}`, or the exe folder). A second start within the same second gets a `_2` suffix.

- **`session.json`**, written at start with `"complete": false` and rewritten at exit through a temp file. It holds:
  - `format` and `start`/`end`;
  - `build`: the `version` (empty for local builds) and `commit` from `fable2_build.json`, and the renderer name the title bar shows;
  - `pc`: OS, CPU name, logical cores, performance and efficiency cores (Windows, from `GetSystemCpuSetInformation` as in `fable2_cpu_affinity.h`), and RAM;
  - `settings`: the cvars the launcher manages, as the game started with them, read with `rex::cvar::GetFlagByName`;
  - `settings_changed`: those that changed while the game ran, with the last other value they had. Checked once a second, and saved right away. A setting that was put back stays listed, because part of the session ran with the other value;
  - `settings_files`: the raw text of both `fable2_config.toml` and `fable_2.toml` at start;
  - `summary`: the `all` and `gameplay` stats, `target_ms`, `frames_dropped`, the mean gameplay section times and `limited_by`.
- **`frames.csv`**, one row per guest frame, with these columns:
  - `t_ms`, `frame_ms`;
  - the section times `idle`, `reg_wait`, `limiter`, `draw`, `fence_wait`, `pipeline_wait` and `present`;
  - `draws`, `texture_loads`, `upload_kb`, `shaders`, `pipelines` (`shaders` and `pipelines` are counted on D3D12 as well as Vulkan from himdo/rexglue-sdk#79 (e85f09f); sessions recorded on D3D12 before that show 0 there);
  - `state`.
- **`seconds.csv`**, one row per second, with these columns:
  - `t_s`, `frames`, `fps`, `p99_ms`, `max_ms`, `stutters`;
  - `presents` (host presents, from the window's presenter);
  - `cpu_pct`, the process's CPU over all logical cores (`GetProcessTimes` on Windows, `/proc/self/stat` on Linux);
  - `rss_mb`, the working set (`K32GetProcessMemoryInfo` on Windows, `/proc/self/statm` on Linux);
  - `state`.
- **`pinned`** (made by the launcher in Phase 1c) keeps the session from being deleted.

**Size:** about 120 bytes a frame, so roughly 13 MB an hour at 30 FPS. The plan's gzip of `frames.csv` is left out because there is no compression library in the build. The retention cap bounds the disk use instead.

**Retention:** when a session starts, the oldest unpinned sessions are deleted so that `session_keep` are left (this one included) and the folder stays under 500 MB (`SessionsToDelete`).

### Metrics (`src/core/fable2_perf_metrics.h`)

These are the definitions in `docs/feature/performance_settings/technical.md`:

- **average FPS** = frames ÷ time;
- **1% / 0.1% low** = the mean of the slowest 1% / 0.1% of frames, as FPS; the 0.1% low needs at least 3000 frames;
- **stutter** = more than 2× the mean of the previous 30 frames, and at least 50 ms;
- **pacing** = the share of frames within ±2 ms of the rhythm the game ran at: the `frame_limit` frame time, or the multiple of it nearest the median frame (`PacingTarget`). There is no pacing number when `frame_limit` is 0, or when it changed during the session.
  - **Why the multiple:** a PC that can't reach the limit with vsync on shows its frames at a multiple of it, and 33.3 ms frames are then even.
  - **Not because the game waits two vblanks a frame**, as this page used to say. With the same 60 FPS limit and vsync, `20261224-181710` averaged 21.1 ms and `20261222-221329` 24.5 ms a frame, and `reg_wait` was 0 in all four sessions checked. The first test ran at about 33 ms because it was limited by the graphics card.
  - **What the first test showed:** against 16.7 ms itself, 0% of the gameplay frames were "on time". Against 33.3 ms, 70% were (69.9%; the launcher's copy of the maths and a separate Python check agree).

The gameplay set leaves out:

- **the first 10 s after a load:** any change from O to G, including the session start;
- **the last 2.5 s before a load or a quit to the title** (`kGameplayBeforeLoadSeconds`, `GameplayTotals`), measured back from the start of the first O frame. The load's own hitches fall there: in the 22 recorded sessions they came up to 2.07 s before the state changed. A real stutter in those seconds is lost too. A session that ends during play keeps its last seconds.

`limited_by` picks the section furthest over its share of the frame:

| Result | Section share it needs |
| --- | --- |
| `cap` | limiter + reg_wait ≥ 25% |
| `gpu` | fence_wait ≥ 20% |
| `game` | idle ≥ 30% |
| `shaders` | pipeline_wait ≥ 10% |
| `mixed` | none of the above |

These shares are a first guess, to be tuned against tester data.

### Settings

| Key | Default | What |
| --- | --- | --- |
| `[perf] session_log` | true | Write the log and turn the recorder on |
| `[perf] session_keep` | 50 | Sessions kept, clamped to 1–1000 |

Both are in:

- `config/fable2_config.toml`;
- the template in `src/core/fable2_config.cpp`;
- `Values` (`src/core/fable2_config.h`);
- `launcher/Fable2.Launcher/Fable2ConfigFile.cs`.

Neither is a cvar, so `src/main.cpp` doesn't change. The launcher gets no UI for them until Phase 1c.

## Files changed

- New:
  - `src/core/fable2_perf_metrics.h`, `src/core/fable2_perf_state.h`, `src/core/fable2_perf_session.h`;
  - `tests/native/test_perf_metrics.cpp`, added to `tests/run_native_tests.cmd`.
- `src/core/fable_2_app.h`: seed `frame_recorder`, start and stop the writer.
- `src/core/fable2_photo_mode.h`: take the state sample in the world-update override.
- The config: `config/fable2_config.toml`, `src/core/fable2_config.{h,cpp}`, `launcher/Fable2.Launcher/Fable2ConfigFile.cs`, and the launcher roundtrip test.
- `thirdparty/rexglue-sdk`: bumped to 4499959 (SDK branch `feature/frame-recorder-read`), later 1a5be59 and e3d152b on the same branch. That branch merged into the SDK's `main` as himdo/rexglue-sdk#79 (e85f09f), and the submodule now points there. SDK `main` at e85f09f also has #61–#65 (Vulkan present recovery and audio changes), which master didn't have yet.

## Functions named

None new. The override it extends, `GameWorldState_Update_821D43D8`, already has its name.

## Verification

- **Native tests:** `tests\run_native_tests.cmd` includes the new `perf-metrics.exe`, which covers:
  - the averages, lows, percentiles, pacing and stutter counts;
  - the stutter detector;
  - `LimitedBy`;
  - the gameplay filter, the seconds left out before a load, and settings that change during the session;
  - retention, folder names and JSON escaping;
  - the game-state flag.
- **Python and launcher tests:** `python -m pytest` and the launcher ConfigTests, including the new keys' roundtrip and the config-template checks.
- **Replay of 22 recorded sessions** (20 to 26 December 2026, one PC), with and without the 2.5 s before a load. The C++ and the launcher's copy gave the same numbers for all of them.

  | Session | Gameplay stutters | 1% low (FPS) |
  | --- | --- | --- |
  | `20261225-233852`, quits to the title | 2 → 0 | 13.6 → 38.0 |
  | `20261224-181710`, several loads | 13 → 10 | 25.9 → 27.6 |
  | `20261222-221329`, real pipeline hitches | 14 → 13 | 5.3 → 5.0 |
  | `20261225-235634`, one real stutter | 1 → 1 | 35.1 → 35.1 |
  | The other 18 | 0 → 0 | unchanged |

- **Not tested:** `settings_changed` written by a running game. The code compiles, and its logic and the launcher's reading of it have tests.
- **In game:** see Results.

## Results

**Setup:**

- Windows 11 (build 26300), i5-8600K (6 cores), 32 GB RAM, D3D12.
- Release build of this branch, with the settings already in the build folder: `resolution_scale` 3, 1920x1080 windowed, vsync on, `frame_limit` 60.
- The game was started by hand. `tools/run_scenario.py ... smoke.txt` loaded save slot 1, which put the hero in Bowerstone Market at night, standing still. After a minute the window was closed.

**Results:**

| Check | Result |
| --- | --- |
| Folder and files | `perf/sessions/20261220-202508/` with all three files |
| Log lines | `seeded frame_recorder=1` and `4750 frames (1624 of gameplay)` |
| `complete` | true, after the `OnWindowCloseRequested` fix. The first run, before it, stayed false |
| States | 2858 O (front end and loading), 1892 G. No M: no menu was opened |
| Settle time | Gameplay set = 1624 frames, the 10 s after the load left out |
| Hand check from `frames.csv` | Average 39.69 FPS and 1% low 13.608 FPS for all frames, the same as `summary.all` |
| Gameplay numbers | 29.45 FPS, 1% low 25.0, no stutters |
| `limited_by` | `gpu`: the GPU wait averaged 17.1 ms of 33.7 ms frames |
| Per-second rows | About 30 frames, 60 host presents, 47–51% process CPU, 1.5 GB working set |

**Not measured yet:** the recorder's cost. The game was at its 30 FPS gameplay rhythm, so FPS can't show it there. It needs an uncapped spot, comparing `frame_recorder 0` and `1`.

## Not done yet

- **No GPU name.** The SDK exposes only the vendor on D3D12. The log beside the session names the adapter.
- **Not tested:** Linux (it compiles the same code with its `#else` branches, but hasn't been built or run there).
- **The cost of `frame_recorder` 1** has to be measured in the game. If it is too high, the default should become false.
