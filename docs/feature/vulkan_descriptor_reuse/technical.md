# Vulkan descriptor and pipeline reuse: technical notes

**Status:** merged, not measured in game · **Commits:** SDK 5d952bc (rexglue-sdk#68), d338560 (rexglue-sdk#69), pin in e6f81a1 (#350) · **Last checked against:** 819fd85 (SDK main dadba2b)

The text describes SDK 0.10. The names in SDK 0.15, and the settings it doesn't have, are in the [settings map](../engine_0_15/technical.md#settings-map).

Ported from NSA88's original #301 ("N7"), whose SDK part was a `.patch` file. Its descriptor set cache is darokk's SDK commit [d67a9a6](https://github.com/darokk/rexglue-sdk/commit/d67a9a662b82b72633dff985ce11b285f4652fed) ("Allocation-free texture descriptor set cache"), taken unchanged. NSA88 agreed that anyone may use the work. The constant-update part of #301 (darokk's [853644b](https://github.com/darokk/rexglue-sdk/commit/853644bda28992543247320754177fb3ca2da55b)) belongs to another piece and isn't in these branches.

## Goal

Cut CPU work on the GPU command thread in the Vulkan mode without changing what is drawn:

- reuse texture descriptor sets without allocating memory for every submission;
- bind a draw's descriptor sets with one call instead of two in the common case;
- let the driver reuse compilation work between pipelines, and stop creating a placeholder pipeline that a draw never uses;
- fix two bugs in the pipeline cache: a race that could draw with the placeholder pipeline, and pipeline storage records that were lost at exit.

Nothing here is specific to Fable II.

## Design

The work is split into two SDK branches, because the descriptor and pipeline changes share no code (**Verified**: no hunk of one touches a function of the other).

### SDK branch `feature/vulkan-descriptor-reuse`

**1. Allocation-free texture descriptor set cache** (darokk d67a9a6, `src/graphics/vulkan/command_processor.cpp`, `include/rex/graphics/vulkan/command_processor.h`).

- *What it reuses:* the per-submission cache of texture descriptor sets (`texture_descriptor_set_cache_`, added by #40) that lets a draw reuse a set written earlier in the same submission with identical image views, samplers and layouts. Main kept it as an `unordered_map` whose entries each held a `std::vector`, so every submission freed and allocated them again. It is now an open-addressing table per stage (at most half full, power-of-two size, at least 1024 slots), emptied for a new submission by advancing a generation counter, with all image infos in one flat array.
- *Invalidation:* unchanged. **Verified** by reading: the key (`HashImageInfos`), the full comparison of every image info before a hit (`entry_matches` / `SameImageInfo`), the "hash collision replaces the older entry" rule and the lifetime (one submission) are the same as on main. Growing the table moves entries, so the "last entry" index of that stage is reset.
- *Thread safety:* only the GPU command thread uses it (`UpdateBindings`). The deferred command buffer copies the set handles when it records the bind (**Verified** in `DeferredCommandBuffer::CmdVkBindDescriptorSets`).
- *Cvar:* none. It is a data-structure change with the same behaviour, and the existing `vulkan_reuse_texture_descriptor_sets` (default on) still turns the reuse off.
- *Risk:* low. darokk measured malloc on the GPU command thread dropping from 0.54% to 0.17% on the Steam Deck (**Reported**, d67a9a6's message).

**2. One bind call for a draw's descriptor sets** (`vulkan_merge_descriptor_set_binds`, default off; new `src/graphics/vulkan/descriptor_set_bind_merge.h`, renamed from N7's `n6_descriptor_batch.h`).

- *What it reuses:* the guest draw sets are 0 shared memory, 1 constants (the only set with dynamic offsets), 2 vertex textures and 3 pixel textures. After the first draw of a pass, sets 1 and 3 (sometimes 0) usually change while set 2 doesn't, and `UpdateBindings` binds each run separately: two `vkCmdBindDescriptorSets`. With the cvar on, `PlanMergedDescriptorSetBind` joins them into one call binding sets 0 or 1 to 3. Set 2 in the middle is the valid, already bound vertex texture set (binding it again changes nothing) or, when the vertex shader has no textures, a set of the empty layout. That empty set is allocated once in `SetupContext` from the shared memory pool (`maxSets` 1 → 2) and freed with it.
- *Invalidation:* nothing is kept between draws. The plan uses only this draw's needed, pending and valid bits, and refuses any other shape, a null handle, or a set it would bind that isn't valid; then the old per-run loop runs. The set 2 handle is never read when the layout has no vertex textures (it may be stale).
- *Thread safety:* GPU command thread only, as above.
- *Why a cvar, default off:* it changes the command stream, and nothing measured shows it helps yet. N7 had it behind an environment switch (`FABLE_N6_DRAW`), also off by default. It can be switched while the game runs.
- *Risk:* low. Rebinding an unchanged compatible set is valid Vulkan (**Inference**, from the spec's rules on pipeline layout compatibility); validation layers should confirm. If the empty set can't be allocated, a warning is logged and only draws with vertex textures are merged.

### SDK branch `feature/vulkan-pipeline-reuse`

**3. Driver pipeline cache** (`vulkan_pipeline_driver_cache`, default off, needs a restart; `src/graphics/vulkan/pipeline_cache.cpp`, `include/rex/graphics/vulkan/pipeline_cache.h`, `include/rex/ui/vulkan/functions/device_1_0.inc`).

- *What it reuses:* main passes no `VkPipelineCache` to `vkCreateGraphicsPipelines`. With the cvar on, one in-memory cache is created in `VulkanPipelineCache::Initialize` (before the creation threads start) and passed to every graphics pipeline creation, so the driver can reuse work between pipelines that share shaders (placeholder and real pipeline, the texture-sign variants, the warm-up from the pipeline storage).
- *Invalidation:* none needed. The driver keys its entries by the full creation info, and the cache only lives for the session: it is destroyed in `Shutdown` after the creation threads are joined and is never written to disk, so a driver update can't load stale data.
- *Thread safety:* created without `VK_PIPELINE_CACHE_CREATE_EXTERNALLY_SYNCHRONIZED_BIT`, so the implementation synchronizes the creation threads' use of it (**Inference**, from the Vulkan spec).
- *Risk:* memory grows with every pipeline for the session; the gain may be small where the driver already has its own shader cache (RADV, NVIDIA). That is why it is off by default.
- `vkCreatePipelineCache` and `vkDestroyPipelineCache` join the SDK's device function table (core 1.0) instead of N7's `vkGetDeviceProcAddr` lookup.

**4. No placeholder when the draw waits anyway** (`vulkan_skip_placeholder_on_wait`, default off, hot reload).

- With `async_shader_compilation` and `async_pipeline_wait` (both on by default), a new pipeline first gets a placeholder pipeline compiled on the GPU command thread, then the real one is queued, and the draw waits for it (**Verified** in `ConfigurePipeline` and `IssueDraw`): the placeholder is compiled and never drawn with. With the cvar on, the real pipeline is created straight away instead.
- *Risk:* no 5 s timeout (the draw blocks until the pipeline exists, as with async compilation off), and a pipeline that fails to compile is retried by the next draw instead of keeping the placeholder. Hence off by default.
- N7 also dropped the `async_shader_compilation` check in `IssueDraw`'s placeholder wait. It isn't needed for this change, so it was left out.

**5. Priority only on a miss** (no cvar). `ConfigurePipeline` computed the creation priority before looking the pipeline up; it is now computed only for a new pipeline. Same result (**Verified**: the lookup path doesn't use it).

**6. Placeholder race fix** (no cvar: a bug fix). `GetPipelineAndLayoutByHandle` read the pipeline handle before the placeholder flag. `EnsurePipelineCreated` stores the real handle and then clears the flag with release order, so a reader could get the placeholder handle with a clear flag and draw with the discard-only placeholder as if it were the real pipeline (one missing object) (**Inference** from the memory ordering, not seen in the game). The flag is now read first.

**7. Pipeline storage writer fixes** (no cvar: bug fixes).

- On shutdown the writer thread returned at once and `ShutdownShaderStorage` dropped the queued shaders and pipelines, so those created just before exit were compiled again in the next session. It now writes what is queued before returning (**Verified** by reading).
- A flush taken from the queue with nothing else queued waited for the next request before it ran. It now runs at once, so a crash loses fewer records.
- A failed `fflush` (or a write error) is logged.
- The D3D12 pipeline cache has the same writer code; it was left alone.

### #58 (reload a texture the CPU wrote to while it was loading)

SDK #58 changed the texture cache base (`src/graphics/pipeline/texture/cache.cpp`): a texture written during its load stays outdated so the next draw loads it again. The descriptor set cache doesn't keep a stale descriptor for such a texture (**Verified** by reading): a reload writes the new data into the same `VkImage`, so the view, sampler and layout in the descriptor are unchanged and the set reads the new contents (the load's copy and barriers are recorded before the draw, as without reuse). A texture that gets a different image has a different view handle, which misses the cache. A texture still used by a pending submission is never destroyed (`TextureCache::CompletedSubmissionUpdated`), so a handle can't be reused for another image within the cache's lifetime. Neither SDK branch touches the files #58 changed, and both apply cleanly on dadba2b.

### What was not ported, and why

From the files of this piece:

- `vulkan/texture_cache.cpp/.h`: the `check_dependents` parameter of `PrepareDirectResolve` and its `FABLE_N1_NO_RESOLVE` switch skip a scan of texture watches during direct resolves. Only `render_target_cache.cpp` passes it, so it belongs to the resolve piece; on its own it is dead code. The early return in `RequestTextures` for a draw with no textures is not descriptor reuse and saves a few branches.
- `pipeline_cache.cpp`: the hard-coded reordering of one Fable II pipeline in the startup warm-up (`FABLE_N6_CACHE`, fixed hashes and title id); the `[n1-pipelines]` counters and the `DriverCacheReport` added to the GPU time report; the timing of each pipeline build and the `[vk-build]` log; lowering "Creating graphics pipeline state" from info to debug; skipping a mutex in `EndSubmission` when no pipelines are queued. These are diagnostics, a game-specific hack or a negligible saving.
- `command_processor.cpp`: only the descriptor cache hunks, the empty-set allocation and the bind call are ported. Index binding, vertex batching, float constant tracking, the viewport cache, register-write vectorization, timestamp windows, frame zones and the `PublishSubmitJob` change belong to other pieces.
- Every `FABLE_N*` environment switch and `N#` name: replaced by cvars and descriptive names.

## What changed

SDK `feature/vulkan-descriptor-reuse`:

- `include/rex/graphics/vulkan/command_processor.h`: the open-addressing cache types and members; `empty_descriptor_set_`.
- `src/graphics/vulkan/command_processor.cpp`: `FindTextureDescriptorSetCacheEntry`, `InsertTextureDescriptorSetCacheEntry` and their use in `UpdateBindings`; cvar `vulkan_merge_descriptor_set_binds`; the empty set in `SetupContext`/`ShutdownContext`; the merged bind in `UpdateBindings`.
- `src/graphics/vulkan/descriptor_set_bind_merge.h` (new): `PlanMergedDescriptorSetBind`.
- `tests/unit/graphics/descriptor_set_bind_merge_test.cpp` (new) and `tests/unit/CMakeLists.txt`.

SDK `feature/vulkan-pipeline-reuse`:

- `src/graphics/vulkan/pipeline_cache.cpp`, `include/rex/graphics/vulkan/pipeline_cache.h`: cvars `vulkan_pipeline_driver_cache` and `vulkan_skip_placeholder_on_wait`, `driver_pipeline_cache_`, changes 3 to 7.
- `include/rex/ui/vulkan/functions/device_1_0.inc`: `vkCreatePipelineCache`, `vkDestroyPipelineCache`.

Game repo: this folder and its row in `docs/README.md`. No game functions are involved, so nothing was named in the manifest. The submodule pointer reached an SDK main with #68 and #69 in #350 (e6f81a1, SDK bd4654f).

## Verification

On a Mac (the SDK can't be built here):

- `clang++ --target=x86_64-apple-darwin -march=x86-64-v2 -std=c++23 -fsyntax-only -Wall -DREX_HAS_VULKAN=1` with the SDK's include folders and its fmt, spdlog, simde, xxHash, glslang, Vulkan headers, VMA, toml++ and SPIRV-Headers submodules: `vulkan/command_processor.cpp` on both branches, `vulkan/pipeline_cache.cpp` and `ui/vulkan/vulkan_device.cpp` on the pipeline branch. No errors; no new warnings on the changed lines.
- The new unit test, built with Catch2's amalgamated source: 29 assertions pass.
- `clang-format` 20.1.8 (the version the SDK's lint pins): the new files are clean, and the changed hunks add no violations (main already has some in these files).

## Not tested

- No build of the SDK or the game, on any platform; no run of the game.
- Not checked in Vulkan with validation layers, RenderDoc or frame timing.

Before merging, on Windows (Vulkan mode) and Linux:

1. Build and run the SDK unit tests.
2. With each new cvar on and off: a RenderDoc capture of the same frame (Bowerstone market, a pub game, an interior), compared draw by draw (bound sets and pipelines) and pixel by pixel.
3. Vulkan validation layers on (`vulkan_validation_enabled`) for a few minutes of play, including loading a save and fast travel: no new errors, in particular none about descriptor sets or pipeline caches.
4. Visual diff on scenes with texture streaming and with textures the CPU writes (the pub game letters, the minimap): no stale or missing textures.
5. Frame times and `work_stats_` descriptor-set bind counts with `vulkan_merge_descriptor_set_binds` on and off; pipeline creation stutter on a fresh cache with `vulkan_pipeline_driver_cache` and `vulkan_skip_placeholder_on_wait` on and off.
6. Exit right after reaching a new area, then start again: the pipelines created just before exit should load from storage instead of compiling.

## Follow-ups

- If the measurements show a gain, turn `vulkan_merge_descriptor_set_binds` (and maybe the pipeline cvars) on by default in a later PR.
- The D3D12 pipeline storage writer has the same shutdown bug.
- The resolve-watch skip from #301 goes with the resolve piece.
