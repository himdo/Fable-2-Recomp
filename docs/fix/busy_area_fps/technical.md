# Low FPS in large or busy outdoor areas: technical notes

**Status:** no commit yet (research only) · **Commits:** none · **Last checked against:** 57dfcbf

Claims are labelled **Verified** (checked in this repo), **Reported** (a source says so, not checked here) or **Inference** (reasoned, not tested). Source: the project's Discord (21 Nov to 2 Dec 2026), as summarised on 2 Dec 2026.

## Symptom

- **Reported (three players on Discord):**
  - i9-12900K, GPU not given, 1440p, 2× internal scale, anisotropic filtering, borderless fullscreen, experimental FPS cap. Interiors are fine; Oakfield and Bower Lake are slow, with stutter and low FPS.
  - Linux through Proton: about 30 FPS in populated areas, 60 to 70 elsewhere.
  - Ryzen 7 3700X, RTX 4070, 16 GB DDR4: playable, with noticeable dips. The player thinks the 3700X's single-thread speed is the cause.

## Root cause

Unknown. **Inference:** the pattern (busy or open areas slow, interiors fine, weaker single-thread CPUs hit harder) fits a CPU-bound guest thread: more NPCs and AI means more recompiled code per frame. A GPU limit would track resolution and scale more than population. Profile to confirm before acting on it.

Related work on master: the 1.6 speed-ups ([rendering_and_performance](../rendering_and_performance/technical.md)), `[perf] prefer_performance_cores` for hybrid Intel CPUs ([prefer_performance_cores](../../feature/prefer_performance_cores/technical.md)), and the High Tick Rate patch, which runs the game update more often ([high_tick_rate_side_effects](../high_tick_rate_side_effects/technical.md)).

## Proposed fixes

1. Pick a fixed route in Bower Lake or Oakfield at a fixed time of day, and a quiet interior as the baseline.
2. Measure with `FABLE2_FPS_METER=1` on a release build. Then drop the internal scale to 1×: if FPS doesn't change, it's CPU-bound.
3. Profile the guest threads (`tools/run_profiler.cmd`, or a time-windowed `FABLE2_FUNC_TRACE`) to find the hottest guest functions in the busy area. Name them with `/name-functions`.
4. Check whether High Tick Rate makes it worse (it doubles the update work).
5. Hot spots found that way are candidates for hand-tuned overrides ([hotfunc_overrides](../../reference/hotfunc_overrides.md)).

## What changed

Nothing yet.

## Verification

How to test a fix: the same route before and after, on a release build, reporting average FPS and the slowest 1 %, on at least one weaker CPU (a 3700X-class chip) and one fast one.

## Not tested

- Not reproduced or profiled.

## How the performance reports relate

Four reports are about speed or latency: [shader_compile_stutter](../shader_compile_stutter/technical.md), [texture_reload_stutter](../texture_reload_stutter/technical.md), [busy_area_fps](../busy_area_fps/technical.md) and [input_lag](../input_lag/technical.md). **Inference:**

- **Shader stutter and texture stutter** are both one-off GPU-side costs when something is drawn for the first time (or again, after eviction). They show up as single long frames, they fade as play goes on (shaders) or come back (textures), and they don't depend much on the CPU. They may share a fix: do the work earlier, on a loading screen or in the background.
- **Busy-area FPS** is a steady low frame rate that tracks how much is going on, and hits weaker single-thread CPUs harder. That points at guest CPU work, a separate cause.
- **Input lag** is separate again, but any of the three makes it worse: long frames and low FPS both add time between a press and the screen.
- Always compare **release** builds. A debug build ran at about half the FPS.
