# Shader-compile stutter in the first minutes: technical notes

**Status:** no commit yet (research only) · **Commits:** none · **Last checked against:** 57dfcbf (SDK 22ef700)

Claims are labelled **Verified** (checked in this repo, in the SDK at the pinned commit, or in the named upstream source), **Reported** (a source says so, not checked here) or **Inference** (reasoned, not tested). The symptom comes from the project's Discord (21 Nov to 2 Dec 2026), as summarised on 2 Dec 2026.

The code was read on a Mac without game files, so nothing was built or run. SDK paths are relative to `thirdparty/rexglue-sdk/`. The upstream comparison is xenia-project/xenia `master` and xenia-canary `canary_experimental`, both fetched on 2 Dec 2026.

## Symptom

- **Reported (two players on Discord, both on high-end PCs):** periodic stutter right after starting, as if shaders were loading. One was on v1.6.1 with an RTX 5070 and a Ryzen 7 7800X3D; the other on Windows 11 with a 9850X3D and an RTX 5080. One confirmed it gets better after the game has run a while.
- **Reported (himdo):** 1.5 fixed some of the shader-loading stutter. Most shaders should be compiled after 5 to 10 minutes of play.
- This is the most-reported issue in the channel.

## Summary

- **The disk store works by design on both backends.** It lives in `<exe>/cache/shaders/shareable/` and survives launcher upgrades. It isn't in release zips. It is wiped by `build.cmd -clean` or by unzipping a release into a new folder. At launch it is preloaded, with blocking, before the guest starts. So later sessions should stall only on pipelines never seen before.
- **On D3D12, every new pipeline still blocks the frame.** In the default "async + wait" mode, the draw thread waits for a new pipeline right after queuing it, so async gains almost nothing. The wait can also take longer than it needs to, for the reasons in "Mid-game: a new pipeline on D3D12".
- **On Vulkan, a new pipeline means a skipped draw**, and by default the whole frame isn't presented. That's a hitch too.
- **No driver-level cache is used.** The D3D12 startup preload also never starts its extra threads. That bug comes from upstream xenia and is fixed in canary.

## Root cause

### Where the store lives, what it's keyed on, what invalidates it

- **Verified: the location is `<exe>/cache/shaders/shareable/`.**
  - `src/core/fable_2_app.h:774-775` sets `paths.cache_root = exe_dir / "cache"` unconditionally. This also overrides the SDK's `cache_root` cvar and its per-user default (`src/ui/rex_app.cpp:134-153`), because the `OnConfigurePaths` hook runs after both.
  - Both backends append `shaders/shareable`: `src/graphics/d3d12/pipeline_cache.cpp:238-246` and `src/graphics/vulkan/pipeline_cache.cpp:404-405`.
- **Verified: three kinds of file.**
  - `<TITLEID>.xsh` holds the guest Xenos shader ucode and is shared by both backends (`d3d12/pipeline_cache.cpp:341-343`, `vulkan/pipeline_cache.cpp:508-509`).
  - `<TITLEID>.rtv.d3d12.xpso` or `<TITLEID>.rov.d3d12.xpso` holds the D3D12 pipeline descriptions. The render-target path picks the name (`d3d12/pipeline_cache.cpp:264-266`).
  - `<TITLEID>.fbo.vk.xpso` or `<TITLEID>.fsi.vk.xpso` is the Vulkan equivalent (`vulkan/pipeline_cache.cpp:424-426`).
- **Verified: the store is keyed on four things.**
  - the title id (file name);
  - the API and render-target path (file name, plus `magic_api` in the header);
  - a version. On D3D12 that's `max(PipelineDescription::kVersion, DxbcShaderTranslator::Modification::kVersion)` (`d3d12/pipeline_cache.cpp:279-291`). Today that's `max(0x20210425, 0x20260226)` (`include/rex/graphics/d3d12/pipeline_cache.h:229`, `include/rex/graphics/pipeline/shader/dxbc_translator.h:114`). The `.xsh` has its own `ShaderStoredHeader::kVersion` (0x20201219).
  - each record's XXH3 hash. A corrupt tail is truncated; the rest of the file is kept.

  The key doesn't include the driver version, the resolution scale or the recomp version.
- **Verified:** the fork last bumped the modification version in 8b2672d (0x20220720 → 0x20260226), together with a bitfield change. So an SDK update that touches these structures invalidates the store, but that's rare. **Inference:** recomp releases that keep the same SDK constants keep the store valid.
- **Verified: what wipes the store and what keeps it.**
  - `build.cmd -clean` runs `rmdir /s /q out\build\<config>` (`build.cmd:110-113`), which wipes it.
  - Release zips carry no cache: `tools/package_release.py:17` allowlists only the exe, the two SDK DLLs and the build info.
  - The launcher's in-place upgrade keeps `cache` (`launcher/Fable2.Launcher/ReleaseUpgrade.cs:53-54`, `UserRoots`).
- **Inference:** players who unzip each release into a new folder, or who build with `-clean`, start every update with an empty store. That alone could explain "it stutters every time" from frequent updaters.

### Startup: preload, blocking, no progress UI

- **Verified: the preload blocks the UI thread before the game starts.**
  - `ReXApp::LaunchModule` runs on the UI thread (`CallInUIThreadDeferred`, `src/ui/rex_app.cpp:458`).
  - It calls `InitializeShaderStorage(..., blocking=true)` before `main_thread->Resume()` (`src/ui/rex_app.cpp:487-495`).
  - `GraphicsSystem::InitializeShaderStorage` waits on a fence until the command-processor thread finishes (`src/graphics/graphics_system.cpp:363-385`).
  - D3D12 then waits until every stored pipeline is created (`d3d12/pipeline_cache.cpp:688-697`).
- **Verified:** D3D12 translates the stored shaders on up to N−1 "Shader Translation" threads, each with its own translator (`d3d12/pipeline_cache.cpp:383-490`). Translations aren't stored; only the ucode is. So every launch re-translates everything.
- **Verified (bug, D3D12 only):** the extra "D3D12 Pipelines" threads for the preload are never created.
  - The loop is `while (creation_threads_.size() < creation_thread_original_count)` (`d3d12/pipeline_cache.cpp:548`), which is false from the start. It should compare against `creation_thread_needed_count`.
  - Upstream xenia `master` has the same line. xenia-canary fixed it.
  - **Inference:** the impact is limited. The preload still uses the runtime creation threads (by default 3/4 of the logical CPUs, `d3d12/pipeline_cache.cpp:165-172`) plus the processor thread. It mainly matters with `d3d12_pipeline_creation_threads` set low.
  - **Verified:** Vulkan's preload starts its own worker threads correctly (`vulkan/pipeline_cache.cpp:634-690`).
- **Verified: there's no progress UI.** The only signs are INFO log lines:
  - `Initializing shader storage for title XXXXXXXX...` (`rex_app.cpp:490`);
  - `Translated N shaders from the storage in M milliseconds` (`d3d12/pipeline_cache.cpp:526`);
  - `Created N graphics pipelines ... from the storage in M milliseconds` (`d3d12/pipeline_cache.cpp:702`);
  - on Vulkan, `Created N graphics pipelines from Vulkan storage (M requested)`.

  The default `log_level` is `info` (`src/core/logging.cpp:39`), so every player's log already has these lines.
- **Inference:** with a large store, the window is blank or unresponsive for some seconds before the title screen, because the UI thread is blocked.

### Mid-game: a new pipeline on D3D12

- **Verified: in the default settings, the frame blocks on every new pipeline.**
  1. `PipelineCache::ConfigurePipeline` (`d3d12/pipeline_cache.cpp:911-1063`) turns on async when `async_shader_compilation` is set, creation threads exist and the draw has a pixel shader.
  2. It queues the new, still untranslated pipeline for the creation threads.
  3. `D3D12CommandProcessor` then sees the pipeline isn't ready and immediately calls `WaitForPipeline(handle, 5000)` (`d3d12/command_processor.cpp:2580-2590`).
- **Verified: `WaitForPipeline` (`d3d12/pipeline_cache.cpp:3287-3345`) stretches the stall in two ways.**
  - It pops the highest-priority queued pipeline, not the one the draw needs, and builds it on the render thread. It loops until the target is done or the queue is empty (`:3297-3318`).
  - If the target is being built on another thread, it waits for the completion event of all busy creation threads, not just the target (`:3325-3343`).
- **Verified: translation is serialized.** Async creation translates under one global `translation_request_lock_`, with the single shared `shader_translator_` (`PrepareRuntimeDescriptionForQueuedCreation`, `d3d12/pipeline_cache.cpp:3164-3167`). The sync path does the same (`:942`, `:968`). So when several new shaders appear at once, such as a new area or an effect, they're translated one after another, however many creation threads exist.
  - **Verified (upstream):** xenia-canary gives each creation thread its own `DxbcShaderTranslator`, with the comment "thread-local translator to avoid contention".
- **Inference:** in the default D3D12 mode, `async_shader_compilation` buys almost nothing. A new pipeline costs about the same as sync mode (translation plus `CreateGraphicsPipelineState`), and more when several arrive in one frame. `async_shader_compilation = false` should perform about the same, which is worth measuring.

### Mid-game: a new pipeline on Vulkan

- **Verified:** while the real pipeline is being built, the draw gets a placeholder pipeline handle and is skipped (`vulkan/command_processor.cpp:3893-3895`). If any draw in a frame was skipped, the frame isn't presented, because `vulkan_async_skip_incomplete_frames` defaults to true (`vulkan/command_processor.cpp:70-73, 2306-2316`).
- **Verified:** `async_pipeline_wait` is only read on D3D12 (`d3d12/command_processor.cpp:2585`), so it does nothing on Vulkan.
- **Inference:** on Vulkan, a burst of new pipelines shows up as repeated or dropped frames. That looks like stutter even though nothing blocks.

### Settings that control this

**Verified:** none of these is set or exposed by fable_2's config, `src/main.cpp` or the launcher. They can only be changed in the SDK config `fable_2.toml` next to the exe (`src/ui/rex_app.cpp:147-148`).

| Cvar | Default | Where |
|---|---|---|
| `store_shaders` | true | `src/graphics/graphics_system.cpp:39` |
| `async_shader_compilation` | true | `src/graphics/command_processor.cpp:117` |
| `async_pipeline_wait` | true (D3D12 only) | `src/graphics/command_processor.cpp:123` |
| `async_pipeline_wait_timeout_ms` | 5000 (100–60000) | `src/graphics/command_processor.cpp:130` |
| `d3d12_pipeline_creation_threads` | −1 (3/4 of logical CPUs) | `d3d12/pipeline_cache.cpp:60-63, 165-172` |
| `vulkan_pipeline_creation_threads` | −1 (same rule) | `vulkan/pipeline_cache.cpp:52-56, 376-383` |
| `vulkan_async_skip_incomplete_frames` | true | `vulkan/command_processor.cpp:70` |

### Driver-level caches

- **Verified:** neither backend uses one.
  - D3D12 has no `ID3D12PipelineLibrary` or `CachedPSO`. A comment in `d3d12/pipeline_cache.cpp:239-244` says host PSO blobs were left out on purpose.
  - Vulkan passes `VK_NULL_HANDLE` as the pipeline cache (`vulkan/pipeline_cache.cpp:3488`).
- **Inference:** second launches depend on the GPU driver's own disk shader cache to make the preload's pipeline creation fast. If that cache is off, full, or reset by a driver update, startup gets slower, but gameplay stutter doesn't change.
- **Verified (upstream):** xenia-canary's Vulkan backend creates an in-memory `VkPipelineCache`, but doesn't save it to disk.

### Upstream xenia and other recomps

- **Verified (xenia-canary D3D12):**
  - It skips draws whose pipeline isn't ready ("Skipping draw - pipeline not ready" in `d3d12_command_processor.cc`). That's the behaviour this fork replaced to stop texture corruption ([runtime_fixes](../runtime_fixes/technical.md)).
  - It also has per-thread translators and the fix for the thread-start bug.
- **Verified:** xenia-canary's Vulkan backend uses the same placeholder design as this SDK's Vulkan backend.
- **Inference:** xenia-based recomps share xenia's trade-off: skip the draw and get artifacts, or wait and get stutter. The usual way to soften it is a store that fills up on the player's own machine.
- **Portable here:** per-thread translators, the thread-start fix, and possibly a priority-aware short wait (fix 4 below).

## Corrections to the first version of this doc

- **The store's location:** it isn't "the runtime's `cache_root`". It's `<exe>/cache/shaders/shareable/`, set by fable_2 itself.
- **"Waits instead of being skipped":** that's true for D3D12 only. On Vulkan, draws are still skipped, and so are whole frames.
- **"Only the first use of a pipeline can stall"** ([runtime_fixes](../runtime_fixes/technical.md)) is right about which draws stall, but understates how long they stall (see "Mid-game: a new pipeline on D3D12").
- **The first version's proposed fix "warm the store from a shipped list of pipeline descriptions (hashes only)"** doesn't work on its own. Stored descriptions refer to shaders only by ucode hash (`PipelineStoredDescription`, `include/rex/graphics/d3d12/pipeline_cache.h:229`). Without the ucode, the preload skips the description (the `vertex_shader_it == shaders_.end()` → `continue` in the creation loop of `d3d12/pipeline_cache.cpp`). See fix 6 for a variant that could work.
- **Distribution:** **Inference:** the `.xsh` file holds the game's own shader microcode (written at `d3d12/pipeline_cache.cpp:3127-3141`), so a pre-filled store is game data and can't ship ([legal_and_distribution](../../feature/legal_and_distribution/technical.md)). The `.xpso` holds only render state and 64-bit hashes. Whether that alone may be distributed is the maintainer's call.

## Proposed fixes (ranked by value for effort)

1. **Diagnose first.**
   - **What:** ask reporters for the three storage log lines, the sizes of `cache/shaders/shareable/*.xsh` and `*.xpso` on two launches in a row, and whether they unzip each release into a new folder.
   - **Effort:** none in code.
   - **Why first:** it settles whether the store is reused.
2. **Make `WaitForPipeline` build and wait for only the target.**
   - **What:** if the target is still queued, take it out and build it on the render thread first. If it's in flight, wait for that pipeline alone, not the global completion event. The queue is a `std::priority_queue`, so removing one item needs a flag or a different container.
   - **Effort:** small SDK change. **Risk:** low to medium (threading).
   - **Payoff:** shorter stalls when several pipelines arrive in one frame.
3. **Give each creation thread its own translator, as canary does.**
   - **What:** drop `translation_request_lock_` around translation in the creation threads. The shared state on shader objects (`AnalyzeUcode`, translation slots) still needs care.
   - **Effort:** medium SDK change. **Risk:** medium.
   - **Payoff:** with fix 2, a frame that needs k new pipelines waits about as long as the slowest one, not the sum of all of them.
4. **A short wait budget instead of all-or-nothing.**
   - **What:** for example, wait up to about 30 ms for draws into render targets that other passes sample (the corruption case the wait fixed), and skip the rest, or skip presenting that frame as Vulkan does. `pipeline_util::CalculatePipelinePriority` already ranks pipelines by bound render targets and colour/depth writes.
   - **Effort:** medium. **Risk:** medium, because it brings back some of the artifacts [runtime_fixes](../runtime_fixes/technical.md) removed, so it needs a visual check.
5. **Fix the startup thread start.**
   - **What:** change `creation_thread_original_count` to `creation_thread_needed_count` at `d3d12/pipeline_cache.cpp:548`.
   - **Effort:** one line. **Risk:** low.
   - **Payoff:** a faster startup with a big store. No effect on in-game stutter.
6. **Pre-create pipelines from a shipped `.xpso`**, only if the maintainer agrees the descriptions aren't game data.
   - **What:** when the guest loads a shader whose ucode hash appears in the shipped descriptions, queue those pipelines in the background before their first draw.
   - **Effort:** high. **Risk:** medium.
   - **Payoff:** the only fix here that helps the very first session.
7. **A driver-level cache.**
   - **What:** `ID3D12PipelineLibrary`, or a `VkPipelineCache` saved under `cache/shaders/local/`.
   - **Effort:** medium. **Risk:** low.
   - **Payoff:** mostly startup time, because drivers already cache.
8. **A startup message and hit-rate logging.**
   - **What:** show something like "Preparing shaders (N)" during the blocking preload, and log the store's hits and misses for each session.
   - **Effort:** small.
   - **Payoff:** it explains the startup pause and gives future reports numbers.

Fixes 2, 3, 4, 5 and 7 are SDK changes. They belong in the `himdo/rexglue-sdk` fork followed by a submodule bump, not in a patch here.

## Names needed

None. Everything above is host-side SDK code (pipeline caches and command processors). No guest function is called, hooked or explained. Fix 6 would need the point where the SDK sees shader ucode, and that's a PM4 load, not a named guest function.

## What changed

Nothing yet.

## Verification

How to test a fix, on Windows with a Release build and `FABLE2_FPS_METER=1`:

1. Delete `cache/shaders`.
2. Play a fixed 10-minute route, quit, and play the same route again.
3. Compare frames over 50 ms and the worst frame per 5 s between the two sessions and against master.
4. Record the three storage log lines and the sizes of the store files after each run.

Useful comparisons:

- `async_shader_compilation = false`. **Inference:** about the same as the default on D3D12.
- `async_pipeline_wait = false`: how much stutter goes away, and how many artifacts come back.
- On Vulkan, `vulkan_async_skip_incomplete_frames = false`.

## Not tested

- Nothing was built or run. Every runtime claim (that the store is reused, how long the waits are, the blank window at startup) comes from reading the code.
- The stutter wasn't reproduced. No reporter log has been checked for the storage lines yet.
- Whether players' GPU driver shader caches are on wasn't checked.

## How the performance reports relate

Four reports are about speed or latency: [shader_compile_stutter](../shader_compile_stutter/technical.md), [texture_reload_stutter](../texture_reload_stutter/technical.md), [busy_area_fps](../busy_area_fps/technical.md) and [input_lag](../input_lag/technical.md). **Inference:**

- **Shader stutter and texture stutter** are both one-off GPU-side costs when something is drawn for the first time, or again after eviction. They show up as single long frames. Shader stutter fades as play goes on; texture stutter comes back. Neither depends much on the CPU. They may share a fix: do the work earlier, on a loading screen or in the background.
- **Busy-area FPS** is a steady low frame rate that tracks how much is going on, and hits CPUs with weaker single-thread speed harder. That points at guest CPU work, a separate cause.
- **Input lag** is separate again, but any of the three makes it worse: long frames and low FPS both add time between a press and the screen.
- Always compare **release** builds. A debug build ran at about half the FPS.
