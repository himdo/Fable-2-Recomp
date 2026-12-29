# Performance settings, tracker and recommended settings: technical notes

**Status:** merged · **Commits:** 779aa24 (#318) · **Last checked against:** c9b4832

## Goal

Players say the game runs badly, and 1.7.0 didn't help at least one of them. This project:

1. measures performance per session, in the game, and shows the history in the launcher (Phase 1);
2. uses those measurements to recommend settings for the player's PC, replacing the launcher's Quick Presets (Phase 2);
3. finds and ranks real optimizations (Phase 3).

This document is Phase 0. It covers:

- every setting that affects performance today, with what is measured about it;
- what changed in 1.7;
- a ranked list of optimizations;
- the metric definitions the tracker will use;
- the test protocol for testers.

It also records what other launchers do.

**Licensing:** the launcher that inspired this work (victory-bogdy, a Tauri/Rust launcher) is GPL-3.0, and this repo is MIT. We reuse its ideas only, never its code. bogdy-menu is MIT, but it is an in-game trainer with nothing to reuse here beyond one pattern (below).

## Settings inventory

Numbers are copied from the source named; "—" means nothing has been measured. *Launcher* says whether `Fable2Launcher` can change the setting today. *Preset role* is the planned use:

- *tier*: changes between Low/Medium/High/Ultra;
- *rule*: set from detected hardware;
- *never*: never changed by a preset.

### `fable2_config.toml`

| Key | Default | Measured | Risk | Launcher | Preset role |
| --- | --- | --- | --- | --- | --- |
| `[patches] disable_msaa` | false | 28.0 → 32.1 FPS (+14.5%), 1x, uncapped, Radeon 880M, Bowerstone (5f5f55f, #226) | Jaggier edges; start-up only | Yes | tier |
| `[patches] disable_motion_blur` | false | — | Cosmetic | Yes | tier (preference) |
| `[patches] terrain_tess_cpu` | true | 28.7 → 61.3 and 27.3 → 49.7 FPS at 2x with SDK #25 (`docs/fix/rendering_and_performance/technical.md`) | — | No | never (keep on) |
| `[patches] skinning_cpu` | true | Same change as above | — | No | never (keep on) |
| `[patches] faster_render_targets` | true | 33 → about 57 FPS at 2x in a busy town (config comment) | — | No | never (keep on) |
| `[patches] gpu_frame_sync` | true | "Costs a few FPS where the GPU is the limit" (no number) | Off brings back blue trees and dog/sun flicker | No | never |
| `[perf] refresh_gpu_memory_each_frame` | false | 34 → 38 FPS indoors at 2x with it off (#151) | On is a safety net | No | never |
| `[perf] hotfunc_yield_every` | 1 | The work-loop yield was ~13.7% of total CPU in the 475 render chain (`src/core/hotfunc/hotfunc_yield.h`); no FPS figure for other values | 0 = never yield (untested) | Yes (slider) | expert only, until measured |
| `[perf] idle_yield_sleep_us` | -1 (off on Windows, 100 elsewhere) | Stops idle threads pinning a core | On Windows, the limiter can wake ~0.5 ms late | No | expert only |
| `[perf] prefer_performance_cores` | false | "Smoother" on an i5-13600K under Windows 10, not measured alone | None on non-hybrid CPUs | No | rule (hybrid CPU, Windows 10) |
| `[perf] preload_game_data` | false | "Noticeably smoother" from a USB disk (report) | Needs ~6.6 GB free RAM | Yes | rule (HDD/USB and ≥16 GB RAM) |
| `[patches] high_tick_rate`, `higher_hf_tick_rate` | false | — (doubles logic and UI work) | Marked unstable | Yes | never |
| `[patches] realtime_texture_morphing` | true | Avoids a CPU readback; a few MB more memory | — | Yes | never (correctness) |
| `[patches] hero_dog_texture_readback` | false | Forced readback stall | Only matters with the row above off | Yes | never |
| `shadow_*` keys, `dog_fur_depth_bias` | — | Shader constants; "no effect on cost" (config comment) | Visual | No | never |

### `fable_2.toml` (SDK cvars)

The launcher writes these through `GraphicsSettings.ManagedKeys`.

| Cvar | Launcher default | Notes | Preset role |
| --- | --- | --- | --- |
| `resolution_scale` (1–4) | **2** (`MainWindow.axaml.cs` `SetDefaults`); RecompLauncher's default is 1 | The biggest GPU cost. Every measured gain above was at 2x | tier; capped by rule on iGPUs |
| `anisotropic_override` | 5 | — | tier |
| `swap_post_effect` | none | none / fxaa / fxaa_extreme | tier |
| `vsync` | true | Since SDK #52 (1.7) it really paces guest swaps on the display vblank. Before that it had no effect on D3D12 | rule (display) |
| `frame_limit` | **0 = "Unlimited — experimental"** | `guest_vblank_pacing` is written true only when this is 30 (`GraphicsSettings.cs`) | rule (30 or 60 from the refresh rate; never Unlimited) |
| `host_frame_limit` | 0 | Display-side cap | rule |
| `fullscreen`, `fullscreen_exclusive` | borderless | — | never (preference) |
| `gpu_plugin` | `xenos` (D3D12 on Windows, Vulkan on Linux) | Since SDK 0.15 `terrain_tess_cpu`, `skinning_cpu`, `faster_render_targets` and `gpu_frame_sync` work with both. FPS with D3D12 and with Vulkan: [engine_0_15](../engine_0_15/technical.md#verification) | rule (Vulkan on Windows only for a known vendor or driver reason) |

### SDK cvars the launcher doesn't expose

These are settable from the `~` console or `fable_2.toml`.

| Cvar | Default | Reload | Measured | Notes |
| --- | --- | --- | --- | --- |
| `rt_pipeline_prewarm` | false | start-up | Removed a ~75 ms freeze before the title screen's "Press A" from the second launch on. Together with other changes, 117 → ≤44 ms (SDK #48) | Rebased branch only compile-checked |
| `frame_limit_vblank_sync` | false | hot | PresentMon, Bowerstone: display hitches 16.3% → 0.3% of frames (SDK #46) | Windows only. Use with `frame_limit` = refresh rate or half of it |
| `frame_limit_at_vdswap` | false | hot | Input-to-screen latency down by about 25–40 ms (SDK #46) | Windows only |
| `memexport_skip_cpu_computed`, `shared_memory_skip_unchanged_uploads` | true | hot | GPU time ~14.5 → ~12 ms/frame in Bowerstone, GTX 1650 (SDK #47, with the EDRAM skip) | New on D3D12 in 1.7; rebased branch only compile-checked |
| `occlusion_query_enable` | true | hot | Not measured alone (SDK #45). #53 batches the resolves: one RenderDoc frame had 438 queries in 2665 draws | New on D3D12 in 1.7 |
| `resolve_direct_to_texture` | 2 | hot | — (SDK #49, compile-checked only) | New on D3D12 in 1.7 |
| `resolve_direct_skip_memory` | 0 | hot | — | Off by default |
| `clock_no_scaling` | false | — | — | Would skip the clock mutex in `UpdateGuestClock` (guess, untested) |
| `log_guest_fps` | false | hot | — | Diagnostics, see below |
| `frame_recorder` (0–2) | 0 | hot | "Nothing measurable standing still, about 1 to 2% while moving" (SDK #39) | The tracker's data source |

The game seeds its SDK settings from `fable2_config.toml` in `ConfigureEngine` (`src/core/fable2_engine_settings.h`). A value the player set wins over a seed. The names above are those of SDK 0.10; `docs/feature/engine_0_15/technical.md` maps them.

### What the current Quick Presets do

`MainWindow.axaml.cs` `PresetClicked`:

| Preset | Output | Scale | Anisotropic |
| --- | --- | --- | --- |
| Original | 720p | 1 | -1 |
| Balanced | 1080p | 2 | 4 |
| Enhanced | 4k | 3 | 5 |
| Ultra | 4k | 4 | 5 |

Every preset also forces borderless and no FXAA. None of them touches MSAA, the frame limit, vsync or any `[perf]` key, and nothing looks at the hardware.

## What changed for performance in 1.7.0

- **Recomp (1.6.1..1.7.0):**
  - Disable MSAA (#226);
  - Prefer Performance Cores (#260);
  - Preload Game Data (#261);
  - FPS meter 1% lows (#228);
  - stall dumper fix (#209);
  - the Windows Vulkan renderer (#291).
- **SDK pin c26d8b6 → bc85af4.** These are on by default and affect frames:
  - vsync now paces guest swaps (#52). With `frame_limit` 0 and vsync on, that means at most one swap per refresh;
  - D3D12 occlusion queries (#45) and their batched resolves (#53);
  - D3D12 memexport, upload and EDRAM skips (#47);
  - D3D12 direct resolves to textures (#49).
- Opt-in only: vblank pacing (#46), pipeline prewarm (#48), and the frame recorder (#39).
- Most of these PRs say the rebased branch was only compile-checked. The combined build was tested in the game later on one PC (i5-13600K, GTX 1650).

The settings that are new in 1.7 are hot-reloadable, so the comparison below can switch them off one at a time in a running 1.7 build. 1.6.1 behaves as if they were all off. There, vsync did not pace guest swaps.

## Ranked optimization opportunities

| # | Opportunity | Impact | Effort | Risk | Kind |
| --- | --- | --- | --- | --- | --- |
| 1 | Hardware-based recommended settings: scale 1 on iGPUs, `disable_msaa` on weak GPUs, `frame_limit` 30/60 instead of Unlimited, `prefer_performance_cores` on hybrid CPUs, preload on HDD/USB, `rt_pipeline_prewarm`, `frame_limit_vblank_sync` | High | Low | Low | Config (launcher UI and plumbing) |
| 2 | Find whether a 1.7 default regressed some PCs (protocol B below) | Unknown, possibly high | Low | Low | Config, then SDK fix |
| 3 | Measure `hotfunc_yield_every` 4/8/16 and `idle_yield_sleep_us` on Linux; change the defaults if they win | Medium | Low | Medium | Config |
| 4 | Generated code has 8424 `std::fma` calls. On the `-msse4.1` baseline (SDK `cmake/rexglue_helpers.cmake`) each is a libm call costing ~100–300 cycles (`plans/process-game-frame-hand-tune.md`). A runtime-dispatched FMA3 path in codegen would fix all of them | Medium–high (guess: depends how many are hot) | Medium | Low if dispatched | SDK codegen |
| 5 | ThinLTO and/or PGO for the game; today it is `-O3` without LTO or PGO | Medium (guess) | Medium | Medium (build time on the generated code) | Build |
| 6 | Make the per-function trace check optional at compile time. Today every guest function entry does an atomic load and branch, also in Release (`src/core/fable2_func_trace.h`) | Low–medium (unmeasured) | Low | Low | Code |
| 7 | Lock-free guest tick count (the global mutex in SDK `src/core/clock.cpp`) | Low–medium | Medium | Medium | SDK |
| 8 | More hand-tuned hot functions, guided by the `win-amd64-release-profiling` preset | Medium | High | Medium | Code |
| 9 | A real fix for iGPU-only machines: under 1 FPS on Iris Xe (`docs/fix/integrated_graphics_crash`) | High for those players | High | — | SDK |

**Found along the way, separate fix:** `guest_fma` in `src/core/hotfunc/frame/ProcessGameFrame_82276C30.cpp` is compiled with `target("fma")` and called with no CPU check. That is an illegal instruction on CPUs without FMA3, such as the i7-3770 in the player reports. It belongs on its own `fix/` branch.

## Telemetry that exists today

| Source | What | How to turn on |
| --- | --- | --- |
| Title bar | `FPS/Host: real/guest` once a second (`src/core/fable2_title_bar.h`) | Always on |
| F3 overlay | Guest FPS and ms (the SDK's `GetFrameStats`) | F3 |
| `log_guest_fps` (SDK `src/gpu/xenos/command_processor.cpp`) | `[guest-fps]` lines every 5 s in the log: average fps; the slowest frame with its texture loads, upload KB, shaders and pipelines; frames over 33 ms; present rate; GPU waits by kind. GPU ms/frame only on Vulkan | `~` → `log_guest_fps true` |
| `FABLE2_FPS_METER=1` (`src/diagnostics/fps_meter.h`) | `fps_meter.log` every 5 s: main-loop rate, 1% low, worst frame, hitches > 50 ms | Environment variable |
| SDK frame recorder (`include/rex/perf/frame_recorder.h`) | Last 4096 frames with time per section (idle, register wait, limiter, swap, draw, copy, fence wait, pipeline wait, present); `rex_frame_recorder_summary()` / `_dump()` | `frame_recorder 1`. The recomp never reads it today |
| Logs | `<data root>/logs`. The `[fable2-config] seeded …` lines show which settings were active | Always on |

Tracy and `REXGLUE_ENABLE_PERF_COUNTERS` are compiled only into non-Release builds.

The job meter in `context/feature/job_meter` is the blacksmith minigame meter, not telemetry.

## Planned design (summary)

### Phase 1: tracker and session history

- **SDK:** an incremental read of the frame recorder, plus per-frame event counts.
- **Game:** a writer thread (never on the frame path) writes `<data>/perf/sessions/<timestamp>/`:
  - `session.json`: build, renderer, hardware, a snapshot of both settings files, a summary;
  - `frames.csv`: one row per game frame, with a G/M/L/P state from `world_is_top()`;
  - `seconds.csv`: per-second aggregates.
- **Why files, not a live link:** the launcher closes when the game starts, so there is nothing to talk to live. Files also survive a crash and can be attached to a bug report.
- **Launcher:**
  - a Performance window with the last session, a frame-time chart and a percentile curve;
  - a session list with pin and delete;
  - A-vs-B compare with a settings diff;
  - export with the username removed.

### Phase 2: recommended settings

- **Hardware probe:**
  - DXGI on Windows (64-bit VRAM; not WMI, which caps at 4 GB);
  - sysfs on Linux;
  - CPU P/E cores, as `src/core/fable2_cpu_affinity.h` does;
  - RAM, display refresh rate and disk type;
  - Steam Deck, and hybrid-graphics laptops.
- **`presets.json`:**
  - presets that set keys in both files;
  - GPU tiers;
  - rules, each with a reason.
- **Picker UI:**
  - "Recommended for your PC" and a reason per pick;
  - impact labels;
  - a confirm dialog listing the changes;
  - Custom on any edit;
  - revert to previous;
  - a first-launch prompt, never a silent overwrite.
- **Pattern borrowed from bogdy-menu:** a preset is a table of values, and the launcher tracks only what differs from it. That makes "Custom (3 changes)" and "Reset to recommended" easy.

### Ideas taken from victory-bogdy (reimplemented, not copied)

- A reason on every pick.
- An unknown hardware value shows "?", never a warning.
- A confirm dialog that lists exactly what will change.
- A preset only touches the keys it manages.
- Loading screens and menus are left out of the numbers.
- When comparing two sessions:
  - a ±3% noise band before calling a change better or worse;
  - a warning when the two sessions used different settings.
- A settings snapshot is saved beside each run.
- A cleaned-up "copy report" for bug reports.

### Where we do better than victory-bogdy

Their "low" is a percentile of 5-second window medians, not a frame-time 1% low. Their "GPU %" is time spent waiting on the GPU. Their tiers use VRAM only, from one test PC.

## Metric definitions

The tracker and the launcher will use these.

- **Average FPS** = frames ÷ elapsed time (1000 ÷ mean frame time in ms). Not the mean of per-frame FPS.
- **1% low / 0.1% low** = the mean of the frame times at or above the 99th / 99.9th percentile, shown as FPS. This is CapFrameX's "1% low average".
  - The details also show P99 itself.
  - The 0.1% low is shown only with at least 3000 frames.
- **Stutter** = a frame more than 2× the moving average of recent frame times **and** at least 50 ms.
  - The 33 ms threshold in `log_guest_fps` trips on ordinary jitter at Fable II's 30 FPS cap.
  - Reported as stutters per minute, plus the share of time spent in stutters.
- **Pacing** = the share of frames within ±2 ms of the cap's target frame time, plus the standard deviation of frame time.
- **Gameplay vs all:**
  - one set of numbers for gameplay only (state G, skipping the first ~10 s after the world comes on top);
  - one set for all frames.
- **"Limited by" hint**, from the recorder's sections:
  - mostly limiter → capped, there is headroom;
  - fence wait → GPU;
  - idle or register wait → the game's CPU work;
  - pipeline wait → shader or pipeline compiles.

## Test protocol

Until the tracker exists, testers use the title bar and `log_guest_fps`.

**Setup (every run):**

- Release build. Same save, same settings except the one under test.
- Note the PC: CPU, GPU, driver version, RAM, display resolution and refresh rate, and whether the game is on an SSD, HDD or USB drive.
- Open the `~` console and type `log_guest_fps true`. The `[guest-fps]` lines then go to the newest file in `logs/`.

**Spots.** Save a warp spot once with `f2 warp save <name>`, then return to it with `f2 warp <name>`. Set the time with `f2 time 12.00` for repeatable lighting. At each spot, stand still for 30 s, then walk the same short route for 60 s.

1. **Bowerstone Market**, noon. The busy town; the reference spot for most earlier numbers.
2. **An indoor tavern.** Indoor, light GPU load.
3. **The road out of Bloodstone**, or any open-country spot with trees. Lots of foliage and occlusion queries.

**What to record:**

- the title-bar `FPS/Host` numbers;
- the `[guest-fps]` lines from the log (copy them or attach the log);
- anything seen (flicker, missing objects).

### A. Settings sweep (for presets)

At each spot, one change at a time from the player's normal settings:

- `resolution_scale` 1 / 2 / 3;
- `disable_msaa` on / off (restart needed);
- `frame_limit` 30 / 60 / 0;
- `vsync` on / off;
- renderer D3D12 / Vulkan (restart needed);
- `hotfunc_yield_every` 1 / 4 / 8 / 16.

### B. 1.6.1 vs 1.7.0

1. Play the same spots on 1.6.1 and on 1.7.0 with the same settings files.
2. Then, in 1.7.0, switch off one new default at a time in the `~` console. Record each spot again before turning it back on:
   - `vsync false`;
   - `occlusion_query_enable false`;
   - `resolve_direct_to_texture 0`;
   - `memexport_skip_cpu_computed false`;
   - `shared_memory_skip_unchanged_uploads false`.
3. If one of them brings 1.7 back to the 1.6 numbers on a PC, that change regressed there. It becomes an SDK fix.

Results go in the table below.

## Results

| Date | PC (CPU / GPU / RAM / display) | Version | Spot | Settings | FPS | Notes |
| --- | --- | --- | --- | --- | --- | --- |
| — | — | — | — | — | — | No results yet |

## Open items

- Get the hardware details and a log from the player for whom 1.7 didn't help, on both 1.6.1 and 1.7.0. None are recorded yet.
- No D3D12 vs Vulkan comparison exists on Windows.
- No measurements yet for:
  - the `hotfunc_yield_every` values other than 1;
  - `clock_no_scaling`;
  - `rt_pipeline_prewarm` on the merged build.
- This research PR adds no code, so it names no functions. The code PRs that follow name what they touch in `fable_2_manifest.toml`.
