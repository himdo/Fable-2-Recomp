# Shader-compile stutter in the first minutes: technical notes

**Status:** no commit yet (research only) · **Commits:** none · **Last checked against:** 57dfcbf

Claims are labelled **Verified** (checked in this repo), **Reported** (a source says so, not checked here) or **Inference** (reasoned, not tested). Source: the project's Discord (21 Nov to 2 Dec 2026), as summarised on 2 Dec 2026.

## Symptom

- **Reported (two players on Discord, both on high-end PCs):** periodic stutter right after starting, as if shaders were loading. One was on v1.6.1 with an RTX 5070 and Ryzen 7 7800X3D; the other on Windows 11 with a 9850X3D and RTX 5080. One confirmed it gets better after the game has run a while.
- **Reported (himdo):** 1.5 fixed some of the shader-loading stutter. Most shaders should be compiled after 5 to 10 minutes of play.
- This is the most-reported issue in the channel.

## Root cause

- **Verified (docs):** since the 1.6 fixes, a draw whose pipeline isn't ready yet *waits* for it instead of being skipped, so the first use of a pipeline can stall the frame. Async compilation stays on. `async_pipeline_wait = false` brings back the old skipping (with its flicker), and `async_pipeline_wait_timeout_ms` (default 5000) bounds one wait ([runtime_fixes](../runtime_fixes/technical.md)).
- **Verified (SDK at 22ef700):** the SDK has a disk shader store. The `store_shaders` cvar defaults to true (`src/graphics/graphics_system.cpp`), and `src/ui/rex_app.cpp` calls `GraphicsSystem::InitializeShaderStorage` at launch with blocking on, for both D3D12 and Vulkan (`pipeline_cache.cpp` in each backend).
- **Inference:** so the stutter should mostly happen on the first session and get rarer on later ones, as the store fills. If players see the same stutter every session, either the store isn't being written or read (wrong folder, no write permission, a version mismatch that discards it), or the store holds shaders but the driver still compiles pipelines from scratch.

## Proposed fixes

1. Ask reporters: does the stutter come back on every launch, or only the first? On which version?
2. Find where the store lives (the runtime's `cache_root`), check it is written and reused across launches, and log its size and hit rate at startup.
3. Measure first and second sessions with `FABLE2_FPS_METER=1` (worst frame, frames over 50 ms) on the same route.
4. If the store works, consider warming it: compile a shipped list of pipeline descriptions (hashes only, no game data) on a loading screen. Check the legal rules in [legal_and_distribution](../../feature/legal_and_distribution/technical.md) first: shader blobs translated from the game may count as game data.

## What changed

Nothing yet.

## Verification

How to test a fix: delete the store, play the same 10-minute route twice in two sessions, and compare hitches (frames over 50 ms) between the sessions and against master.

## Not tested

- Not reproduced. The store's location and whether it's reused weren't checked.

## How the performance reports relate

Four reports are about speed or latency: [shader_compile_stutter](../shader_compile_stutter/technical.md), [texture_reload_stutter](../texture_reload_stutter/technical.md), [busy_area_fps](../busy_area_fps/technical.md) and [input_lag](../input_lag/technical.md). **Inference:**

- **Shader stutter and texture stutter** are both one-off GPU-side costs when something is drawn for the first time (or again, after eviction). They show up as single long frames, they fade as play goes on (shaders) or come back (textures), and they don't depend much on the CPU. They may share a fix: do the work earlier, on a loading screen or in the background.
- **Busy-area FPS** is a steady low frame rate that tracks how much is going on, and hits weaker single-thread CPUs harder. That points at guest CPU work, a separate cause.
- **Input lag** is separate again, but any of the three makes it worse: long frames and low FPS both add time between a press and the screen.
- Always compare **release** builds. A debug build ran at about half the FPS.
