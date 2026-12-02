# Texture-load stutter, also in visited areas: technical notes

**Status:** no commit yet (research only) · **Commits:** none · **Last checked against:** 57dfcbf

Claims are labelled **Verified** (checked in this repo), **Reported** (a source says so, not checked here) or **Inference** (reasoned, not tested). Source: the project's Discord (21 Nov to 2 Dec 2026), as summarised on 2 Dec 2026.

## Symptom

- **Reported (rexed02 on Discord):** stutter whenever new textures load, even for parts of a scene already visited. Hardware: GTX 1650 with 4 GB VRAM, i5-13600K, 32 GB DDR4.
- **Reported (another player):** the game ran fine on a 7700X, but there were still texture issues. No detail, so this may be a different problem.
- rexed02's fork claims to fix this ([community_60fps_fork](../community_60fps_fork/technical.md)).

## Root cause

- **Verified (SDK at 22ef700):** the texture cache has memory limits in `src/graphics/pipeline/texture/cache.cpp`: `texture_cache_memory_limit_soft` 384 MB, `texture_cache_memory_limit_hard` 768 MB, `texture_cache_memory_limit_soft_lifetime` 30 s, and 24 MB for render-to-texture. The soft and hard limits need a restart.
- **Inference:** reloading textures that were already seen means they were evicted and uploaded again. Two candidates:
  1. The cache limits evict textures too eagerly for this game. These are Xenia-era defaults; with the soft limit at 384 MB and a 30 s lifetime, a texture not drawn for 30 s may be dropped once the cache is over the soft limit.
  2. A cache-invalidation bug drops textures that didn't change (for example when guest memory that overlaps them is written).
- 4 GB of VRAM can make either worse, but the limits above are well below 4 GB, so VRAM may not be the trigger.

## Proposed fixes

1. Reproduce on a 4 GB card and on a card with more VRAM, walking the same route back and forth.
2. Raise `texture_cache_memory_limit_soft`, `texture_cache_memory_limit_hard` and `texture_cache_memory_limit_soft_lifetime` in `fable_2.toml` and compare. If that helps, consider new defaults (by VRAM size) or a launcher option.
3. If it doesn't help, log evictions and invalidations with their reason to tell candidate 1 from 2.
4. Compare with what the community fork changed.

## What changed

Nothing yet.

## Verification

How to test a fix: walk a fixed route out and back, and compare hitches (`FABLE2_FPS_METER=1`, frames over 50 ms) on the way back, before and after, on a 4 GB card and on a larger one. Check VRAM use doesn't run out.

## Not tested

- Not reproduced. The eviction code wasn't read beyond the cvar definitions.

## How the performance reports relate

Four reports are about speed or latency: [shader_compile_stutter](../shader_compile_stutter/technical.md), [texture_reload_stutter](../texture_reload_stutter/technical.md), [busy_area_fps](../busy_area_fps/technical.md) and [input_lag](../input_lag/technical.md). **Inference:**

- **Shader stutter and texture stutter** are both one-off GPU-side costs when something is drawn for the first time (or again, after eviction). They show up as single long frames, they fade as play goes on (shaders) or come back (textures), and they don't depend much on the CPU. They may share a fix: do the work earlier, on a loading screen or in the background.
- **Busy-area FPS** is a steady low frame rate that tracks how much is going on, and hits weaker single-thread CPUs harder. That points at guest CPU work, a separate cause.
- **Input lag** is separate again, but any of the three makes it worse: long frames and low FPS both add time between a press and the screen.
- Always compare **release** builds. A debug build ran at about half the FPS.
