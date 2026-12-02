# Texture-load stutter, also in visited areas: technical notes

**Status:** no commit yet (research only) · **Commits:** none · **Last checked against:** 57dfcbf (SDK 22ef700)

Claims are labelled **Verified** (checked in this repo, in the SDK at the named commit, or in the named public source), **Reported** (a source says so, not checked here) or **Inference** (reasoned, not tested). The symptom comes from the project's Discord (21 Nov to 2 Dec 2026), as summarised on 2 Dec 2026.

The code was read on a Mac without game files, so nothing was built or run. SDK paths are relative to `thirdparty/rexglue-sdk/` and are at the pinned 22ef700 unless they say otherwise. Also read on 2 Dec 2026:
- himdo/rexglue-sdk `main` at b8ed2b9;
- xenia-canary `canary_experimental` (`src/xenia/gpu/texture_cache.cc`);
- the community fork rexed02/Fable-2-recomp-60fps-optimization (branch `mejoras-d3d12`), and its SDK fork rexed02/rexglue-sdk at 86737e3, through GitHub's compare view.

## Symptom

- **Reported (rexed02 on Discord):** stutter whenever new textures load, even for parts of a scene already visited. Hardware: GTX 1650 with 4 GB VRAM, i5-13600K, 32 GB DDR4.
- **Reported (another player):** the game ran fine on a 7700X, but there were still texture issues. No detail, so this may be a different problem.
- rexed02's fork claims to fix this ([community_60fps_fork](../community_60fps_fork/technical.md)).

## Summary

- A host texture is converted again for one of three reasons:
  - the CPU wrote near it (invalidation);
  - the cache evicted it (the memory limits);
  - the game reused its memory for something else (its own streaming).

  Only the first two are host problems.
- **Invalidation is coarse.** A guest CPU write near a texture invalidates the whole 256 KB block around it, and every texture in that block is uploaded and converted again on its next draw, even if its data didn't change. This is the most likely cause of reloads in places just visited.
- **The fix exists, but not on D3D12 or on master yet.**
  - himdo/rexglue-sdk `main` skips reloads whose data is unchanged, for Vulkan only (`shared_memory_skip_unchanged_uploads`, default on). That arrived after master's SDK pin.
  - The community fork ports it to D3D12, default off. That port is almost certainly the fork's texture improvement: the fork doesn't change the cache limits.
- **Eviction** keeps every texture used in the last 30 s unless the hard limit is passed (840 MB at the default 2x scale). So it explains reloads after longer trips away, not quick out-and-backs. The limits are fixed numbers, not sized from the GPU's memory.

## Root cause

### How the texture cache evicts (D3D12 and Vulkan share this code)

- **Verified** `src/graphics/pipeline/texture/cache.cpp:29-46`:

  | Cvar | Default | Range | Lifecycle |
  |---|---|---|---|
  | `texture_cache_memory_limit_soft` | 384 MB | 64–4096 | requires restart |
  | `texture_cache_memory_limit_hard` | 768 MB | 128–8192 | requires restart |
  | `texture_cache_memory_limit_soft_lifetime` | 30 s | 1–3600 | hot reload |
  | `texture_cache_memory_limit_render_to_texture` | 24 MB | 1–256 | requires restart |

- **Verified** the "requires restart" flag is conservative. `CompletedSubmissionUpdated` reads all four with `REXCVAR_GET` on every call (`cache.cpp:263-269`), so a change would apply at once.
- **Verified** eviction (`cache.cpp:256-305`) runs whenever the command processor sees GPU submissions finish:
  - D3D12: `src/graphics/d3d12/command_processor.cpp:3394`;
  - Vulkan: `src/graphics/vulkan/command_processor.cpp:5106`.

  That's at least once a frame. It walks the least-recently-used list from the oldest texture, and stops when any of these holds:
  - memory is at or under the soft limit;
  - the oldest texture's last submission hasn't finished on the GPU;
  - memory is under the hard limit and the oldest texture was used less than `soft_lifetime` ago (`:282`).

  Otherwise it destroys that texture and continues.
- **Verified** "lifetime" counts from the start of the last submission that used the texture. `MarkAsUsed` copies `current_submission_time_` (`cache.cpp:708-719`), which `BeginSubmission` sets (`:308-312`).
- **Verified** the render-to-texture budget grows with the render scale: both limits get `24 MB × (scale_x × scale_y − 1)` added (`cache.cpp:259-268`). The launcher defaults to scale 2 (`launcher/Fable2.Launcher/MainWindow.xaml.cs:581`), giving 456 MB soft and 840 MB hard.
- **Verified** nothing sizes the limits from the GPU's memory:
  - there is no `QueryVideoMemoryInfo` or other DXGI budget query in the SDK;
  - on Vulkan, `VK_EXT_memory_budget` only feeds the VMA allocator (`src/ui/vulkan/vulkan_mem_alloc.cpp:69`).

  The memory counted per texture is the driver's real allocation size (`GetResourceAllocationInfo`, `src/graphics/d3d12/texture_cache.cpp:1422`).
- **Verified** xenia-canary uses the same four defaults (384 / 30 / 768 / 24), in its "GPU.Debug" category. **Inference:** they date from Xenia's original texture cache and weren't tuned for this game.

### What a reload costs

- **Verified** a reload is host-only. The texture is converted again from guest memory already mirrored in the GPU's shared-memory buffer (`CommitPreparedTextureLoad`, `cache.cpp:416-449`), and the game isn't asked for anything.
- **Verified** on D3D12, inline on the command-processor thread in the draw that needs the texture:
  1. the outdated guest pages are copied through an upload buffer into the shared-memory buffer (`src/graphics/d3d12/shared_memory.cpp:304`, `UploadRanges`);
  2. one compute dispatch untiles and converts the texture (`d3d12/texture_cache.cpp:1560`, dispatch at `:1873`);
  3. after an eviction, the texture also needs a new `CreateCommittedResource` (`d3d12/texture_cache.cpp:1552`) and new descriptors.
- **Inference:** step 3 is the costliest on the CPU, and step 2 costs GPU time. All of it lands in the frame that needs the texture, which is why it shows up as a hitch.

### Why a texture gets reloaded

**1. Coarse invalidation (most likely).**

- **Verified** the chain from a CPU write to a reload:
  - a guest CPU store to a watched page raises an access violation, and the handler calls `TriggerCallbacks` with `unwatch_exact_range = false` (`src/system/xmemory.cpp:565`);
  - `SharedMemory::MemoryInvalidationCallback` then widens the range to the surrounding 64-page block, 256 KB with 4 KB pages, stopping only at GPU-written pages (`src/graphics/shared_memory.cpp:543-562`). The comment there explains this is cheaper than catching more access violations;
  - `FireWatches` (`:577`) marks every texture whose range overlaps as outdated (`cache.cpp:735-756`), and it is uploaded and converted again on its next draw.
- **Verified** file reads use the exact range (`src/system/xfile.cpp:186`).
- **Inference:** the game keeps data it changes often (streaming buffers, morph targets, its own heaps) in the same physical memory as textures. So unchanged textures near those writes keep being reloaded, which fits "even in places I've just been" better than eviction does.
- **Verified** himdo/rexglue-sdk `main` (b8ed2b9; it arrived with #40, after master's pin 22ef700) fixes this for Vulkan:
  - each uploaded page gets an XXH3 fingerprint (`include/rex/graphics/shared_memory.h:162,211`);
  - a texture whose pages all still have the fingerprints from its last load isn't converted again (`src/graphics/pipeline/texture/cache.cpp:460-517` on main, counted as `texture_loads_skipped`);
  - the switch is `shared_memory_skip_unchanged_uploads`, defined only in `src/graphics/vulkan/shared_memory.cpp:28`, default **true**.

  On D3D12, main never fills the fingerprints, so nothing is skipped.
- **Verified (fork):** rexed02/rexglue-sdk 86737e3 ("D3D12: occlusion queries, frame pacing and fewer GPU stalls", based on c26d8b6) ports the same change to D3D12:
  - `shared_memory_skip_unchanged_uploads` in `src/graphics/d3d12/shared_memory.cpp`, default **false**;
  - fingerprints for each uploaded page in `UploadRanges`;
  - the same skip in `CommitPreparedTextureLoad`.

  Its comment names the cause: a CPU write invalidates the 256 KB around it, "and with it unrelated textures". It calls itself a port of the Vulkan change (himdo/rexglue-sdk PR #34, which was closed; the content landed through #40).

**2. The game's own streaming (inherent).**

- **Inference:** when the game loads a new area into memory it used before, the file read invalidates the old textures there, and the new data has to be converted. That's real work, not waste.
- The disk read itself can stall too. The fork adds `preload_game_data`, which reads every file under `data/` once at low I/O priority so later reads come from the OS file cache, plus a launcher step that does the same with a progress bar. That targets disk stalls, not the texture cache.

**3. Eviction by the limits.**

- **Inference:** below the hard limit, only textures unused for 30 s or more are evicted. So a quick out-and-back under 30 s shouldn't hit this, but longer trips can once the cache passes 456 MB.
- **Inference:** host textures whose guest memory the game has reused stay cached until they're evicted, so the cache fills up over a session.
- **Verified:** the fork changes none of the limits.

**4. Running out of video memory on a 4 GB card.**

- **Inference:** the game's VRAM use is roughly:
  - the shared-memory buffer, up to 512 MB, committed in 4 MB pieces on first use and never released (`d3d12/shared_memory.cpp:24-56`, `include/rex/graphics/shared_memory.h:110`);
  - the scaled render targets;
  - up to 840 MB of textures;
  - the pipelines and the swapchain.

  That fits in 4 GB, but if Windows has to page the game's memory because of other apps, that shows up as hitches unrelated to the cache.
- **Inference:** a lower render scale saves render-target memory, but it also shrinks the texture budget's render-to-texture part, so it hardly changes eviction. It can only help with case 4.

### What fable_2 sets today

- **Verified:** nothing in `src/`, `config/`, `launcher/` or `tools/` sets or exposes a texture-cache cvar.
- **Verified:** there's a pattern for seeding an SDK cvar from this project's config: `[perf] refresh_gpu_memory_each_frame` → `clear_memory_page_state` (`src/core/fable_2_app.h:259-263`).
  - With `clear_memory_page_state` on, CPU-uploaded pages are forgotten every frame (`shared_memory.cpp:100-106`). That causes re-uploads, but not texture reloads, because it doesn't fire the watches.
- **Verified:** `fable_2.toml` is a flat file of cvars, which the launcher also writes (`launcher/Fable2.Launcher/GraphicsSettings.cs:36-50`). So the limits can be tried without a build by adding top-level keys such as `texture_cache_memory_limit_soft = 1024`.
- A real setting would follow the four-place rule in `CLAUDE.md`, and be seeded the same way.

## Corrections to the first version of this doc

- **"The soft and hard limits need a restart":** they're flagged that way, but the eviction loop reads them on every call.
- **"A cache-invalidation bug drops textures that didn't change":** it isn't a bug. The 256 KB widening is a deliberate trade-off, and Vulkan already has a fix on the SDK's `main`.
- **"Compare with what the community fork changed":** done. Its texture change is the D3D12 port of the unchanged-data skip, not new limits.
- **"4 GB of VRAM can make either worse":** only through driver paging. Nothing in the cache reacts to VRAM.

## Proposed fixes (ranked)

1. **Measure first.** Walk a fixed route on a 4 GB card and count reloads per frame. That separates causes 1–4. Two ways to count:
   - the SDK `main`'s per-frame recorder (#39) and its `texture_loads_skipped` counter;
   - the fork's `d3d12_gpu_time_log`.

   Low effort.
2. **Port `shared_memory_skip_unchanged_uploads` to D3D12 in himdo/rexglue-sdk.**
   - The fork's 86737e3 is a ready candidate. Ask rexed02 for a focused SDK PR with only this change.
   - Default it off at first, then on after testing.
   - Medium effort. Low-to-medium risk: it hashes each uploaded 4 KB page, and it relies on GPU writes clearing the fingerprints (`MakeRangeValid(..., written_by_gpu)`).
   - Most likely the actual fix.
3. **Bump master's SDK pin to himdo/rexglue-sdk `main`.**
   - That gives Vulkan the fix today.
   - Medium effort and risk, because many changes landed since 22ef700. It's needed anyway, so it's worth doing as its own PR.
4. **Raise the limits, only if step 1 shows eviction.**
   - Fixed higher numbers (for example soft 1024 MB, hard 1536 MB, lifetime 120 s) through a `[perf]` key seeded like `refresh_gpu_memory_each_frame`.
   - Or size them at start-up from `IDXGIAdapter3::QueryVideoMemoryInfo`.
   - Low to medium effort. On 4 GB cards, higher limits risk driver paging.
5. **Preload the game data into the OS file cache**, as the fork's `preload_game_data` does. This is for disk stalls (cause 2): low effort, at the cost of RAM and one extra read at start-up.

## Names needed

None. Everything here is SDK or host code, and no guest function is involved.

## What changed

Nothing yet.

## Verification

How to test, on Windows with game files and a release build:

1. **Route test.** Walk a fixed route in a town and come back, once within 30 s and once after 60 s or more. Use `FABLE2_FPS_METER=1` (frames over 50 ms), and watch dedicated GPU memory in Task Manager.
2. **Isolate the skip.** Run the fork's build with `shared_memory_skip_unchanged_uploads` on and off.
3. **Limits.** Try raised limits in `fable_2.toml` on a 4 GB card and on an 8 GB or larger card.
4. **Disk.** Put the game data on an HDD and on an SSD, with and without a preload.

A fix passes if fewer hitches show on the way back, with no texture that fails to update. The hero's look after an appearance change is the one to watch, given the fork's regression.

## Not tested

- Nothing was reproduced, built or run.
- The fork's build wasn't run, so it isn't known which of its changes reduces the stutter.
- It isn't known how much of the game's memory near textures is written by the CPU each frame.
- The reporter's VRAM use, render scale, backend and disk are unknown.

## Missing info to request

- **GPU memory:** dedicated GPU memory in use while playing (Task Manager).
- **Settings:** the render scale, and the default graphics mode or Vulkan.
- **Disk:** whether the game data is on an HDD or an SSD.
- **When it hitches:** whether it also stutters right after turning around on the spot, or only after walking away and back.

## How the performance reports relate

Four reports are about speed or latency: [shader_compile_stutter](../shader_compile_stutter/technical.md), [texture_reload_stutter](../texture_reload_stutter/technical.md), [busy_area_fps](../busy_area_fps/technical.md) and [input_lag](../input_lag/technical.md). **Inference:**

- **Shader stutter and texture stutter** are both one-off GPU-side costs when something is drawn for the first time (or again, after eviction or invalidation). They show up as single long frames, they fade as play goes on (shaders) or come back (textures), and they don't depend much on the CPU. They may share a fix: do the work earlier, on a loading screen or in the background.
- **Busy-area FPS** is a steady low frame rate that tracks how much is going on, and hits weaker single-thread CPUs harder. That points at guest CPU work, a separate cause.
- **Input lag** is separate again, but any of the three makes it worse: long frames and low FPS both add time between a press and the screen.
- Always compare **release** builds. A debug build ran at about half the FPS.

## Sources

1. [himdo/rexglue-sdk](https://github.com/himdo/rexglue-sdk) (`main`, #34, #40)
2. [rexed02/Fable-2-recomp-60fps-optimization](https://github.com/rexed02/Fable-2-recomp-60fps-optimization) and [rexed02/rexglue-sdk](https://github.com/rexed02/rexglue-sdk/tree/mejoras-d3d12)
3. [xenia-canary texture_cache.cc](https://github.com/xenia-canary/xenia-canary/blob/canary_experimental/src/xenia/gpu/texture_cache.cc)
