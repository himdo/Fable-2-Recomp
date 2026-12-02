# Hit objects stay visible: technical notes

**Status:** no commit yet (research only) · **Commits:** none · **Last checked against:** 57dfcbf (SDK 22ef700)

Claims are labelled **Verified** (checked in this repo, in the SDK at the pinned commit, or in the named public source), **Reported** (a source says so, not checked here) or **Inference** (reasoned, not tested). Issue #270 and its comments were re-read through the public GitHub API on 2 Dec 2026.

The code was read on a Mac without game files or `generated/`, so nothing was built, run or reproduced, and no guest code was read. SDK paths are relative to `thirdparty/rexglue-sdk/`.

## Symptom

- **Reported (#270, roguestick, 1 Dec 2026):** in the Westcliff shooting-range minigame, targets that have been shot stay standing. Shooting one again scores nothing, so the game has registered the hit. The player can't tell which targets are still live.
- **Reported (same author, a later comment):** in the *Costume Party* quest, a rock blown up with a Hobbe stays visible, but the player can walk through it.
- **Reported environment:** Windows 11 26H2 (build 26300.10075), Ryzen 9 7950X, 64 GB RAM, RTX 4070 with driver 621.47. The game version, graphics backend and `[patches]`/`[perf]` settings weren't given.
- **Reported (delta4o, 2 Dec):** has a Wraithmarsh save that should reach the shooting range.

## Summary

- In both reports the game's state changed (the hit counted, the collision went away) but the picture didn't. Something between the game deciding and the GPU drawing is stale or skipped.
- **The leading suspect is the GPU's copy of guest memory going stale.** The recomp turns off the SDK's per-frame "forget what was uploaded" safety net by default (`[perf] refresh_gpu_memory_each_frame = false`, which sets `clear_memory_page_state = false`). The last time that was turned off, it exposed a stale-memory bug (the logo flash, SDK #28). Xenia players have been told to turn the same setting **on** for Fable II for over a year.
- **Second suspect: the CPU skinning path** (`[patches] skinning_cpu`, on by default, D3D12 only). A target tipping over and a rock breaking apart could both be bone-driven meshes. The CPU code reads fresh data and has no cache, so this is less likely, but it's a one-line switch to rule out.
- Ruled out by reading the code: the `interpolation` patch (cloth only) and the native `memcpy`/`memset` override (same addressing as ordinary guest stores).
- Each suspect predicts a different A/B result, so a single save and a few config switches should settle which one it is.

## Root cause

Unknown. What the code shows about each part of the path:

### The recomp's options and overrides on this path

| Option or override | Default | Could it cause this? | Evidence |
|---|---|---|---|
| `[perf] refresh_gpu_memory_each_frame` → SDK `clear_memory_page_state` | `false` (SDK default `true`) | **Yes, leading suspect.** See below. | **Verified:** `src/core/fable_2_app.h:259-263`, `config/fable2_config.toml:377-383`; the cvar is read by both backends (`src/graphics/d3d12/command_processor.cpp:3659`, `src/graphics/vulkan/command_processor.cpp:5513`) |
| `[patches] skinning_cpu` → SDK `skinning_cpu` | `true` | Possible, less likely. See below. | **Verified:** `src/core/fable_2_app.h:264-275`; SDK `src/graphics/fable2_skinning.cpp`, `src/graphics/d3d12/command_processor.cpp:2457-2470` |
| `[patches] terrain_tess_cpu` | `true` | Unlikely: it only matches the terrain tessellation shader by hash. | **Verified:** `src/graphics/d3d12/command_processor.cpp:2465-2467` |
| `[patches] faster_render_targets` (`execute_unclipped_draw_vs_on_cpu`, `skip_depth_clear_transfers`) | `true` | Unlikely: it narrows render-target copies; it doesn't drop draws of individual objects. | **Inference** from [rendering_and_performance](../rendering_and_performance/technical.md) |
| `[patches] interpolation` | `true` | **No.** It only blends cloth colliders between poses. | **Verified:** `src/core/fable2_hooks.cpp:593-602`, `config/fable2_config.toml:262-265` |
| `MemCpy_SdkRuntime_82CA2C60`, `MemSet_SdkRuntime_82CA3190` and friends (native `memcpy`/`memset`, since 1.6.0) | always on | **No.** They write through `REX_RAW_ADDR`, the same host address an ordinary recompiled store uses, so page protection sees them the same way. | **Verified:** `src/core/hotfunc/memory/NativeMemory.cpp:30-60`; SDK `resources/templates/codegen/pch_h.inja:128-133` |
| `[patches] high_tick_rate` | `false` | Only if the reporter turned it on (not stated). | [high_tick_rate_side_effects](../high_tick_rate_side_effects/technical.md) |
| The other hot-function overrides (`src/core/hotfunc/`) | always on | No sign of it from their names: camera aim, entity init, frame dispatch, OS notifications, ref counting, subsystem lookups, vblank, yield, zlib. None is in a physics, destruction or animation path by name. | **Inference** (names only; generated code not read) |

### Suspect 1: a stale GPU copy of guest memory

- **Verified:** with `clear_memory_page_state = false`, the SDK keeps its GPU copy of each guest page until the page's write watch fires. The fable_2 config comment calls the per-frame refresh "a safety net for CPU writes the page protection cannot see" (`config/fable2_config.toml:377-381`).
- **Verified (history):** turning the refresh off (#151) exposed the Lionhead logo flash: pages freed and reallocated weren't watched, so the GPU drew old frames. SDK #28 fixed that class, and the refresh stayed off ([rendering_and_performance](../rendering_and_performance/technical.md), "Bug 2").
- **Reported (xenia-canary/game-compatibility#74, Fable II):** players turn `clear_memory_page_state = true` on to fix flicker and stale textures in Fable II (comments of 8 Aug 2025, 25 Nov 2025 and 9 Feb 2026). None of them mentions the shooting range or the rock.
- **Inference:** if the game hides a hit target or swaps the intact rock for nothing by changing data the GPU reads from memory (a draw list, instance data, a vertex or index buffer), and that write isn't seen, the GPU keeps drawing the old object while the game, which reads guest memory directly, behaves correctly. That matches both reports.
- **Predicts:** `refresh_gpu_memory_each_frame = true` makes the targets fall and the rock vanish; both D3D12 and Vulkan show the bug with it off.

### Suspect 2: the CPU skinning path

- **Verified:** for the vertex shader with hash `F6C546D6C2645541`, `ComputeFable2Skinning` computes the skinned vertices on the CPU from guest memory and writes them where the game expects the memexport output. The GPU draw still runs (`src/graphics/d3d12/command_processor.cpp:2457-2470`).
- **Verified:** the CPU code reads the vertices and bones fresh on every draw and keeps no cache (`src/graphics/fable2_skinning.cpp:84-200`). It gives up (falls back to the GPU path) on any unexpected stream format, binding layout or bone index.
- **Verified (side note):** `written_start` and `written_length` are filled in and then dropped at the end of that block. That's harmless today, because the GPU draw writes the same output into its own copy, but it would matter if the draw were ever skipped.
- **Reported:** a CPU-vs-GPU comparison matched 1180 of 1180 skinning draws after SDK #27 ([rendering_and_performance](../rendering_and_performance/technical.md), "Bug 1").
- **Inference:** a shot target tipping over and a rock breaking apart may be bone-driven meshes. If one of them uses this shader in a way the comparison didn't cover, the drawn pose could be wrong.
- **Predicts:** `skinning_cpu = false` fixes it; Vulkan doesn't show it (the CPU path is D3D12 only).

### Suspect 3: the game or the recompiled code

- **Inference:** the state change that should start the fall animation or remove the rock's mesh may not run at all (a recompilation error, a hook that changes timing, or a scripted event that doesn't fire). Because the hit still counts and the collision goes away, the failure would have to be limited to the visual part.
- **Predicts:** no setting changes it; Vulkan, 1.5.1 and every option combination show it. xenia-canary would then be the comparison: if canary draws the targets falling, the difference is in the recomp.

## Proposed fixes

1. **Reproduce and A/B with one save.** Use delta4o's Wraithmarsh save or any save near Westcliff. Change one setting at a time in `fable2_config.toml` and restart:
   1. `[perf] refresh_gpu_memory_each_frame = true` (suspect 1);
   2. `[patches] skinning_cpu = false` (suspect 2);
   3. the Vulkan backend in the launcher (D3D12-only paths);
   4. `high_tick_rate = false` if it was on;
   5. if all four still show it, release 1.5.1 (`origin/1.5.1`), then bisect with `git bisect start --first-parent` between it and master.
2. **If suspect 1 is confirmed:** find the write that isn't seen rather than turning the refresh back on for everyone (removing it took one indoor scene from 34 to 38 FPS at 2x). A debug build that compares the GPU copy with guest memory at the end of a frame, as was done for the logo flash, would name the page and the guest function that wrote it. Turning the refresh back on by default is the fallback if that takes too long.
3. **If suspect 2 is confirmed:** run the CPU-vs-GPU skinning comparison at the shooting range and fix the mismatch in `fable2_skinning.cpp`, or add the case to the fallback conditions.
4. **If suspect 3:** trace the hit with `FABLE2_FUNC_TRACE` and `FABLE2_TRACE_FILTER` around the shot, and compare with xenia-canary.
5. **Either way:** check other objects that change on an event (doors, barrels, breakable crates), which tells us how wide the bug is.

### Reaching the spots without a full playthrough

- **Verified:** the developer console has `f2 warp level <region> [marker] [world]`, which calls the game's `Debug.LoadLevel`, and `f2 gotoent <name>`, which moves the hero to a named entity (`src/lua/console_cmds.lua:304-332`). **Not tested:** whether a Westcliff region path and the shooting-range targets can be reached this way, or whether the minigame starts without its quest state.

## Names needed

None yet. Every function mentioned above already has a name. Once the failing path is found, the guest functions for the target's hit reaction and for the rock's destruction will need names in `fable_2_manifest.toml`.

## What changed

Nothing yet.

## Verification

How to test a fix: shoot every target and check each one falls; shoot a fallen target and check it still scores nothing; blow up the *Costume Party* rock and check it disappears. Repeat on D3D12 and Vulkan, and with `refresh_gpu_memory_each_frame` both on and off.

## Not tested

- Neither report was reproduced, and nothing was built or run.
- No guest code was read (no `generated/` on this machine), so which data the game changes when a target falls or a rock breaks is unknown.
- Whether the bug also happens on Vulkan, on 1.5.1, on other GPUs, or on xenia-canary is unknown.

## Missing info to request

- The game version, the graphics backend (default or Vulkan) and the `[patches]` and `[perf]` sections of `fable2_config.toml`.
- Whether `refresh_gpu_memory_each_frame = true` changes anything.
- A save close to the shooting range or the *Costume Party* rock.

## Sources

1. [Westcliff shooting range persistant targets · Issue #270 · himdo/Fable-2-Recomp](https://github.com/himdo/Fable-2-Recomp/issues/270)
2. [4D5307F1 - Fable 2 · Issue #74 · xenia-canary/game-compatibility](https://github.com/xenia-canary/game-compatibility/issues/74)
