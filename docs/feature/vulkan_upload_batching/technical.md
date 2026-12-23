# Vulkan upload batching and draw-path work: technical notes

**Status:** open rexglue-sdk PRs [#71](https://github.com/himdo/rexglue-sdk/pull/71), [#72](https://github.com/himdo/rexglue-sdk/pull/72), [#73](https://github.com/himdo/rexglue-sdk/pull/73), [#74](https://github.com/himdo/rexglue-sdk/pull/74), [#75](https://github.com/himdo/rexglue-sdk/pull/75), [#76](https://github.com/himdo/rexglue-sdk/pull/76), [#77](https://github.com/himdo/rexglue-sdk/pull/77), [#78](https://github.com/himdo/rexglue-sdk/pull/78), not built; the game-side submodule bump follows their merge · **Commits:** SDK 75271f3, f473db5, c081a1e, fa471f6, 9124663, ba4377a, ddb974f, 860941a · **Last checked against:** c9b4832 (SDK main 22d2ca4)

Ported from NSA88's original [#301](https://github.com/himdo/Fable-2-Recomp/pull/301) ("N7"), whose SDK part was a `.patch` file. NSA88 agreed that anyone may use the work. Two of the changes are darokk's: the constant updates of [853644b](https://github.com/darokk/rexglue-sdk/commit/853644bda28992543247320754177fb3ca2da55b) ("Skip unchanged Vulkan constants", its constant half) and the residency half of [d6e72d4](https://github.com/darokk/rexglue-sdk/commit/d6e72d494613105bcb26b4cc6a3f609dddd4de42) ("vectorize fetch constant writes and residency invalidation"). Neither was on SDK main or in an open SDK PR (**Verified**: `git grep` of SDK main and of the open PR branches, `gh pr list`).

## Goal

Cut CPU work on the GPU command thread, and render pass breaks, in the Vulkan mode's draw path without changing what is drawn: fewer redundant uploads, binds, barriers and dispatches per draw and per resolve. One pre-existing bug found on the way (a page uploaded twice in one copy) is fixed. Nothing here is specific to Fable II.

## Design

### Hunk map

Every hunk of #301's SDK patch in the files of this piece, and where it went.

| #301 hunk | Logical change | Where it is now |
| --- | --- | --- |
| `shared_memory.cpp`: join upload runs that share a boundary page | Shared-page upload fix | `fix/shared-memory-shared-page-upload` |
| `shared_memory.cpp`: stack scratch for `merged_ranges` | Allocation avoidance | Left out: only the slow path (pages to upload) allocates, next to a sort, a lock and an upload |
| `vulkan/texture_cache.cpp/.h`: `PrepareDirectResolve(check_dependents)`, `FABLE_N1_NO_RESOLVE`, `[n1-resolve]` counters; `render_target_cache.cpp` callers | Resolve watch-scan skip | `feature/vulkan-direct-resolve-skip-dependents-scan` (no switch, no counters) |
| `vulkan/texture_cache.cpp`: early return in `RequestTextures` for no textures | Micro-saving | Left out: every loop after it is over the empty mask already |
| `vulkan/command_processor.cpp`: `InvalidateVertexBufferResidencyRange` a word at a time | Residency words (darokk d6e72d4) | `feature/vulkan-vertex-residency-words` |
| `vulkan/command_processor.cpp`: skip a fetch-bitmap word whose slots are all in sync (part of `n3`) | Residency words | `feature/vulkan-vertex-residency-words` |
| `vulkan/command_processor.cpp`: `vulkan_skip_unchanged_constants`, `copy_if_changed` | Constant updates (darokk 853644b) | `feature/vulkan-skip-unchanged-constants` |
| `vulkan/command_processor.cpp`, `n5_float_constants.h`: per-stage "used register changed" tracking (`FABLE_N5_FX`, off in #301), AVX2 compare | Finer float constant tracking | Left out (follow-up, see below); the AVX2 half is dead code |
| `vulkan/command_processor.cpp`: AVX2 fetch-constant compare loop (darokk d6e72d4) | AVX2 register writes | Left out: dead code, the game builds without AVX2 (game presets set no `-march`, the SDK adds `-msse4.1`) |
| `vulkan/command_processor.cpp`, `n1_index_binding.h`: index binding reuse (`FABLE_N1_NO_INDEX`, on in #301) | Index binding reuse | `feature/vulkan-index-binding-reuse` (state as members, not `thread_local`) |
| `vulkan/command_processor.cpp`, `n3_vertex_batch.h` (`VertexBatch`, `FABLE_N3_NO_BATCH`) | Vertex buffer request batching | `feature/vulkan-vertex-buffer-request-batching` |
| `n3_vertex_batch.h` `PassWindow`, `n3_full_query_slots`, `n3_delayed_pass_ns`, `VertexStats` | GPU-time window bookkeeping | Dropped (instrumentation) |
| `vulkan/shared_memory.cpp`: put the transfer barrier off until a page really changed (`FABLE_N1_NO_UPLOAD`, on in #301), `[n1-upload]` counters | Upload barrier skip | `feature/vulkan-skip-unchanged-upload-barrier` (no counters) |
| `render_target_cache.cpp`, `n6_copy.h`: join dump dispatches, bind EDRAM and source sets together, push pitches and offsets together (`FABLE_N6_COPY`, off in #301) | EDRAM dump batching | `feature/vulkan-edram-dump-batching` |
| `render_target_cache.cpp`: reuse the transfer mesh of a single depth/stencil transfer, save one `GetRectangles` | Transfer mesh reuse | Left out: re-indents about 50 lines to save one ~100-byte vertex upload per depth and stencil transfer pair |
| `render_target_cache.cpp` `[n6-copy]` log, `n6_copy::Measure` | Counters | Dropped (instrumentation) |
| `vulkan/command_processor.cpp`: host viewport memo ("adapted from ReXGlue #764") | Viewport cache | Left out: upstream rexglue-sdk#764 (merged there) measured 12.5 ns per draw computed against 7.5 ns cached, and it carries a key-completeness risk; port #764 itself (with its key tests) if wanted |
| `vulkan/command_processor.cpp`, `include/.../vulkan/command_processor.h`: open-addressing texture descriptor set cache, `n6_descriptor_batch.h`, empty set | Descriptor reuse | Already in SDK PR #68 |
| `vulkan/command_processor.cpp`: `if (pipeline_is_placeholder)` without the `async_shader_compilation` check | Placeholder wait | Belongs to #69's area, which left it out on purpose (not needed there) |
| `vulkan/command_processor.cpp`: `REX_FRAME_ZONE(kSwap/kDraw/kCopy/kFenceWait/kEndSubmission)`, `rex/perf/frame_recorder.h` | Frame zones | S7 (pacing/timing) |
| `vulkan/command_processor.cpp`: `PublishOnReturn` moved after the early returns, `submit_publishes_since_wake_ = 0` | Submission publishing | S7 |
| `vulkan/command_processor.cpp`: timestamp slot only with `log_guest_fps`, `n1_vblank.h`, `Take*Report`, `[gpu-details]` | GPU timestamps and reports | S7 / instrumentation |
| `include/rex/graphics/command_processor.h`: atomic `counter_`, `pending_fns_mutex_`, `has_pending_fns_`, `write_ptr_wait_slot_` | Command wake, vblank counter | S7 (the `CallInThread` lock fixes a real data race on `pending_fns_` and could be its own small fix there) |
| `src/graphics/command_processor.cpp`: spin and wait loop (`n1_command_wake.h`, `_mm_pause`, `ClaimWake`), `CallInThread` lock, `fable_ring_progress` (read pointer per packet), `WAIT_REG_MEM` fast retries and `PreciseSleeper`, `counter()`/`increment_counter()`, `[n1-queue]`/`[n3-queue]`/`[vk-hitch]` logs, the split `[gpu-details]` line | Pacing, wake, timing | S7 / instrumentation; no hunk of this file is upload batching |
| `fable2/fable2_skinning.cpp`: `TrySkinHaswell` (AVX2 + F16C) | Skinning | Left out: dead code without `-mavx2 -mf16c`; the scalar path is unchanged |
| `fable2/fable2_draw_hacks.cpp`: parse `depth_bias_shader` only when it changes | Micro-saving | Left out: one `strtoull` of a short string per draw becomes a string compare |

All `FABLE_N*` environment switches and `N#` names are gone: each change has a descriptive name and, where it changes behaviour, a cvar.

### SDK branches

All are made from SDK main (22d2ca4), none is stacked on another, and all run only on the GPU command thread (the thread that records the deferred command buffer; the submit worker only replays recorded commands) (**Verified** by reading the call sites). Each new cvar is hot-reloadable and read per call.

**1. `fix/shared-memory-shared-page-upload`** ([rexglue-sdk#71](https://github.com/himdo/rexglue-sdk/pull/71)) (no cvar: a bug fix). `SharedMemory::RequestRanges` merges the requested byte ranges, but two disjoint ranges can share a page (one ends mid-page, the next starts later in it). Both found the page invalid (it only becomes valid in `UploadRanges`), so the page was in two upload runs: hashed and made valid twice, and with `shared_memory_skip_unchanged_uploads` off copied twice with overlapping destination regions in one `vkCmdCopyBuffer`, which Vulkan forbids (VUID-vkCmdCopyBuffer-pRegions-00117) (**Inference** from the code; with the default `shared_memory_skip_unchanged_uploads = true` the second copy is skipped as unchanged). The texture cache already makes multi-range requests on main. Runs that touch or overlap are now joined (`AppendUploadPageRange`, new `src/graphics/shared_memory_upload_ranges.h`). D3D12 shares this code.

**2. `feature/vulkan-direct-resolve-skip-dependents-scan`** ([rexglue-sdk#72](https://github.com/himdo/rexglue-sdk/pull/72)) (no cvar: same results). `PrepareDirectResolve` walked the watches of the destination under the global lock to find `only_dependents_out`, which the caller only reads when it may skip the memory copy (`!memory_copy_required && resolve_direct_skip_memory > 0`; mode 2 needs it for `direct_invalidate_others`). With the default `resolve_direct_skip_memory = 0` the scan was always wasted. It now gets a `check_dependents` argument (**Verified**: the scan has no other effect, `direct_resolve_watchers_` is used nowhere else). D3D12 has the same pattern and was left alone (can't be compiled here).

**3. `feature/vulkan-vertex-residency-words`** ([rexglue-sdk#73](https://github.com/himdo/rexglue-sdk/pull/73)) (no cvar: same results; darokk d6e72d4's portable half). `InvalidateVertexBufferResidencyRange` clears a 64-bit word of residency bits at a time, and `IssueDraw` skips a 32-slot word of the vertex fetch bitmap whose used slots are all in sync without visiting its bits. New `src/graphics/vulkan/vertex_buffer_residency.h`; the unit test compares the word mask with the old slot-by-slot loop for every range.

**4. `feature/vulkan-skip-unchanged-constants`** ([rexglue-sdk#74](https://github.com/himdo/rexglue-sdk/pull/74)) (`vulkan_skip_unchanged_constants`, default off; darokk 853644b's constant half). In `WriteRegistersFromMem`, a bulk write of float constants (with a frame open) or of bool/loop constants, while at least one affected constant buffer is up to date, is compared with the register file as it is copied; if no register changed, nothing is invalidated. *Invalidation:* an up-to-date buffer holds what the registers hold for its current map (`UpdateBindings` invalidates it on a map change and on a pixel constant override change), so a write that changes no register leaves it valid; the comparison is of bits, so NaN payloads and signed zeroes count (**Verified** by reading and by the test). *Cost:* a scalar compare-and-swap loop instead of `copy_and_swap`, only while a buffer is clean. *Why off:* darokk had it on by default; it is off here as the project rule for behaviour changes asks, and can be turned on after a capture comparison. New `src/graphics/vulkan/constant_register_copy.h`.

**5. `feature/vulkan-index-binding-reuse`** ([rexglue-sdk#75](https://github.com/himdo/rexglue-sdk/pull/75)) (`vulkan_reuse_index_buffer_binding`, default off). A guest-DMA index buffer read straight from shared memory is bound at offset 0 and the draw gets the address in indices as `firstIndex`; the next such draw with the same index size doesn't bind. *Invalidation:* index bindings are command buffer state; `bound_index_buffer_` is reset with the other cached command buffer state in `BeginSubmission`, and every other index buffer bind (scratch, converted, built-in) binds at its own offset and clears it. This is the only `CmdVkBindIndexBuffer` in the guest command buffer (**Verified** by `git grep`; the immediate drawer uses its own command buffer), and one submit job is replayed into one `VkCommandBuffer` (**Verified** in `ExecutePublished`). *Bounds:* falls back to the own binding for an unaligned address, an unknown index size, indices past the 512 MiB buffer, or a `firstIndex + indexCount` beyond 32 bits, so `indexSize × (firstIndex + indexCount) ≤ buffer size` holds. *Risk:* driver behaviour with large `firstIndex` values (**Inference**: valid Vulkan; to check on AMD, NVIDIA, Intel and RADV). On by default in #301 (`FABLE_N1_NO_INDEX` turned it off). New `src/graphics/vulkan/index_buffer_binding.h`.

**6. `feature/vulkan-vertex-buffer-request-batching`** ([rexglue-sdk#76](https://github.com/himdo/rexglue-sdk/pull/76)) (`vulkan_batch_vertex_buffer_requests`, default off). The vertex buffers of a draw that aren't known to be resident are requested with one `RequestRanges` call (up to 8 at a time) instead of one `RequestRange` each, so those with changed pages are uploaded with one barrier (which ends the render pass) and one copy. *Same ranges:* `RequestRanges` only joins ranges that touch or overlap, never across a gap. *Invalidation:* a slot is recorded as resident only after the request that covers it succeeds, so after a failure every slot of the batch is requested again by the next draw, as after a failed single request. Nothing on this thread can clear a residency bit while a batch is open (only register writes, `IssueSwap` and `InvalidateAllVertexBufferResidency` do) (**Verified** by `git grep`). With the cvar off the code path makes the same calls as main (one range per request). With `vulkan_shared_memory_upload_first`, a batch goes to the upload command buffer only if none of its pages was accessed yet (more conservative than per range). Merge branch 1 first: batching makes shared pages more common. New `src/graphics/vulkan/vertex_buffer_request_batch.h`.

**7. `feature/vulkan-skip-unchanged-upload-barrier`** ([rexglue-sdk#77](https://github.com/himdo/rexglue-sdk/pull/77)) (`vulkan_skip_unchanged_upload_barrier`, default off). `VulkanSharedMemory::UploadRanges` placed the transfer barrier and ended the render pass before hashing the pages; when every page turned out unchanged (`shared_memory_skip_unchanged_uploads`), nothing was copied. The barrier is now placed by the first copy. *Invalidation:* no copy means no write, so the buffer's usage tracking (`Use`) stays as it was and the next user places its own barrier; barriers others queued are still submitted at the same point, but without ending the render pass for nothing (`SubmitBarriers(false)`). The failure path is unchanged (the barrier is placed before the upload buffer is requested). The `vulkan_shared_memory_upload_first` path is unchanged.

**8. `feature/vulkan-edram-dump-batching`** ([rexglue-sdk#78](https://github.com/himdo/rexglue-sdk/pull/78)) (`vulkan_batch_edram_dumps`, default off). In `DumpRenderTargets`: a rectangle of full tile rows (row length used = pitch) is dumped with one dispatch instead of up to three, the EDRAM and first source descriptor sets are bound with one call, and the first pitch and offset push constants (adjacent) are pushed with one call. *Correctness:* the dump shader indexes tiles as `first + y × pitch + x` (**Verified** in the generated SPIR-V builder code), so a single row over the same consecutive tiles touches the same tiles with the same indices; dispatches of narrower rows, with gaps, past the EDRAM size, or over 65535 groups along X (Vulkan's minimum `maxComputeWorkGroupCount[0]`) are left alone, and so are merged-tile dumps with a source shift. New `src/graphics/vulkan/edram_dump_dispatch.h`.

### Overlap with SDK #68 and between the branches

- **#68:** every branch merges with `feature/vulkan-descriptor-reuse` without conflicts (**Verified** with `git merge-file` on each changed file). The new includes go before `#include "../fable2/fable2_draw_hacks.h"` (#68 adds its include after it), the cvars sit at other places than #68's, and the new test lines follow `graphics/hdr_output_test.cpp` (#68 adds its line after `shader_constant_overrides_test.cpp`). A plain `git apply --check` of the patches on #68's branch fails only because the 3-line context includes #68's new lines.
- **#69, #70, #67:** every branch applies cleanly on them.
- **Between the branches:** the branches that add a header to `vulkan/command_processor.cpp` (3, 4, 5, 6) conflict with each other only on that include line, and every branch with a test (1, 3, 4, 5, 6, 8) on the `tests/unit/CMakeLists.txt` line: keep both lines. Branches 2 and 8 both change `render_target_cache.cpp` and merge cleanly. All eight together compile.

## What changed

SDK (each branch from main 22d2ca4; nothing committed yet):

| Branch | Files | Lines (+/−, new files included) |
| --- | --- | --- |
| `fix/shared-memory-shared-page-upload` | `src/graphics/shared_memory.cpp`, new `src/graphics/shared_memory_upload_ranges.h`, new test `tests/unit/graphics/shared_memory_upload_ranges_test.cpp` | +116 / −11 |
| `feature/vulkan-direct-resolve-skip-dependents-scan` | `include/rex/graphics/vulkan/texture_cache.h`, `src/graphics/vulkan/texture_cache.cpp`, `src/graphics/vulkan/render_target_cache.cpp` | +19 / −7 |
| `feature/vulkan-vertex-residency-words` | `src/graphics/vulkan/command_processor.cpp`, new `src/graphics/vulkan/vertex_buffer_residency.h`, new test | +127 / −2 |
| `feature/vulkan-skip-unchanged-constants` | `src/graphics/vulkan/command_processor.cpp`, new `src/graphics/vulkan/constant_register_copy.h`, new test | +156 / −4 |
| `feature/vulkan-index-binding-reuse` | `include/rex/graphics/vulkan/command_processor.h`, `src/graphics/vulkan/command_processor.cpp`, new `src/graphics/vulkan/index_buffer_binding.h`, new test | +216 / −7 |
| `feature/vulkan-vertex-buffer-request-batching` | `src/graphics/vulkan/command_processor.cpp`, new `src/graphics/vulkan/vertex_buffer_request_batch.h`, new test | +217 / −8 |
| `feature/vulkan-skip-unchanged-upload-barrier` | `src/graphics/vulkan/shared_memory.cpp` | +43 / −18 |
| `feature/vulkan-edram-dump-batching` | `src/graphics/vulkan/render_target_cache.cpp`, new `src/graphics/vulkan/edram_dump_dispatch.h`, new test | +216 / −10 |

New cvars (all `GPU/Vulkan`, hot reload, default off): `vulkan_skip_unchanged_constants`, `vulkan_reuse_index_buffer_binding`, `vulkan_batch_vertex_buffer_requests`, `vulkan_skip_unchanged_upload_barrier`, `vulkan_batch_edram_dumps`.

Game repo: this folder and its row in `docs/README.md`. No game functions are involved, so nothing was named in the manifest. The submodule pointer is not bumped; that follows the SDK merges.

## Verification

On a Mac (the SDK can't be built here):

- Syntax check of every changed `.cpp` on every branch (`vulkan/command_processor.cpp`, `vulkan/render_target_cache.cpp`, `vulkan/shared_memory.cpp`, `vulkan/texture_cache.cpp`, `shared_memory.cpp`) and of each new header: `clang++ --target=x86_64-apple-darwin -march=x86-64-v2 -msse4.1 -std=c++23 -fsyntax-only -Wall -DREX_HAS_VULKAN=1` with the SDK's include folders and its fmt, spdlog, simde, xxHash, glslang, Vulkan headers, VMA, toml++, SPIRV-Headers and Tracy submodules. No errors, and the same warnings as main for each file. Also with all eight branches merged together.
- The six new unit tests, built natively with Catch2's amalgamated source (not through the SDK's CMake): 124 assertions in 19 test cases pass, also all in one binary. They also pass `-fsyntax-only -Wall -Wextra` for x86_64. Each test was checked to fail when the logic it covers is broken (a mutated copy of the header).
- `clang-format` 20.1.8 (the SDK lint's version): the new files are clean and the changed hunks add no violations. LF line endings.

## Not tested

- No build of the SDK or the game, on any platform; the SDK unit tests did not run through CMake/ctest; no run of the game.
- No RenderDoc capture, validation layer run or frame time measurement. Whether each change saves anything measurable is not known yet.

Before merging, on Windows (Vulkan mode) and Linux:

1. Build and run the SDK unit tests.
2. With each new cvar on and off: a RenderDoc capture of the same frame (Bowerstone market, a pub game, an interior, a resolve-heavy scene such as water reflections), compared draw by draw (bound index buffers and `firstIndex`, vertex buffer uploads, constant buffer uploads, barriers and render pass breaks, dump dispatches) and pixel by pixel.
3. Vulkan validation layers on (`vulkan_validation_enabled`) for a few minutes of play with all five cvars on, including loading a save and fast travel: no new errors, in particular about index buffer bounds, buffer copies and barriers. With `shared_memory_skip_unchanged_uploads` off, branch 1 should remove any overlapping-copy error.
4. Visual diff on skinned characters (the hero and crowds), terrain, water and the UI.
5. Frame times and CPU time of the GPU command thread on a crowded route (Bowerstone market at midday) with each cvar on and off, with `log_guest_fps` and the frame recorder; `work_stats_` and the upload counters for the number of uploads, binds and render pass breaks.

## Follow-ups

- Turn on the cvars that measure as a gain, in a later PR each.
- #301's finer float constant tracking (`n5_float_constants.h`: invalidate a stage only when a register its shader uses changed, not when any written register is used) could follow on top of branch 4, behind its own cvar; it was off by default in #301.
- The D3D12 `PrepareDirectResolve` has the same wasted scan.
- If the viewport cache is wanted, port rexglue-sdk#764 rather than #301's version.
