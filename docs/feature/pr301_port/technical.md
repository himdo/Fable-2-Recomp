# Porting PR #301 ("N7" performance work): technical notes

**Status:** in progress, 10 PRs open (4 here, 6 on rexglue-sdk) · **Commits:** see the tables · **Last checked against:** 86c7d0b

The plan for the remaining work is in [plan.md](plan.md); how to pick it up is in
[handover.md](handover.md).

Labels: **Verified** (read in the code), **Reported** (seen by someone, not reproduced here),
**Inference** (reasoned, not checked).

## Goal

[PR #301](https://github.com/himdo/Fable-2-Recomp/pull/301) by NSA88 (85 files, +11,469/−213)
bundles about fifteen unrelated changes. They span game performance, ReXGlue SDK performance,
diagnostics, codegen flags, co-op, a gameplay mod, a second launcher with a binary-delta
installer, and a README banner. himdo requested changes on 2026-12-21:

- the PR is too large;
- "N#" names (N1…N7) mean nothing outside it;
- the SDK changes come as a `.patch` file;
- functions are left unnamed;
- several changes are made without saying why.

NSA88 replied that anyone may use what is useful. This work carries the useful parts over as
small PRs that follow CLAUDE.md, and drops the rest. NSA88 is credited as co-author on every
commit (`Co-authored-by: NSA88 <331100511+NSA88@users.noreply.github.com>`). darokk is credited
where #301 adapted darokk's commits.

## How each piece is brought to the standard

| In #301 | In the ports |
| --- | --- |
| `n7/rexglue-sdk.patch` (4.9k lines, against SDK `bc85af4`) | Real commits on `himdo/rexglue-sdk` branches made from current `main`, then a submodule bump here |
| ~34 `FABLE_N1_*`…`FABLE_N7_*` environment switches | `[perf]` config keys, default off, wired in every place `tests/config/test_config_template.py` checks; SDK cvars for SDK timing changes |
| `N1Frame.h`, `fable_n1::`, `[n7-layout]`, … | Names that say what the thing is |
| Generic function names it relies on | Named in `fable_2_manifest.toml` in the branch that first touches them |
| `tools/apply_recomp_patches.py` patching `generated/` against SHA-256 hashes of whole functions | Hot-function overrides or nothing. The hashes break on every rename or codegen-flag change, so they can't coexist with naming functions |
| One docs folder for everything | A `docs/fix/` or `docs/feature/` folder per piece |

## Done

### Game repo (himdo/Fable-2-Recomp)

| # | PR | Branch | What | Settings | Functions named |
| --- | --- | --- | --- | --- | --- |
| G1 | [#308](https://github.com/himdo/Fable-2-Recomp/pull/308) | `fix/gui-lua-pending-race` | The GameFace hooks read the GUI Lua queue without its lock while the console thread and window resizes pushed onto it. An atomic `has_work`, written under the lock, replaces that read. Adds `tests/core/test_gui_lua_queue.py`. Docs: `docs/fix/gui_lua_pending_race/` | none | `GameFace_LuaGetElement_82BB68D8`, `GameFace_LuaGetAttribute_82BB6CA0`, `GameFace_LuaSetAttribute_82BB7100` |
| G3 | [#309](https://github.com/himdo/Fable-2-Recomp/pull/309) | `fix/text-append-draw-tracking` | `UITextElement_Draw` no longer keeps an unused list of drawn elements. The text-probe and DEADBEEF switches are read once instead of on every UI text item. Docs: `docs/fix/text_item_hook_overhead/` | none | none needed |
| G2 | [#310](https://github.com/himdo/Fable-2-Recomp/pull/310) | `feature/menu-layout-cache` | The fit-window menu script records one pass and replays it, and at 16:9 stops after the first pass. #301 measured 137 ms → 3 ms in its combined build. Adds `lupa` to `tests/requirements.txt` (approved) and `tests/core/test_fit_window_ui.py`. `fit_window_ui_log` now defaults to false. Docs: `docs/feature/menu_layout_cache/` | `[perf] menu_layout_cache` (off) | `GuiPresentation_RunLoadScripts_823FE988`, `GuiPresentation_RunLuaString_823F8908` |
| G4 | [#311](https://github.com/himdo/Fable-2-Recomp/pull/311) | `feature/native-memory-refcount` | Native memcpy/memmove/memset fall back to the guest code in every case where a native copy might not match it. Optional native refcount and overlapping-copy paths. `NativeRefcount.cpp` is a hand transcription that **must be compared with the generated bodies before merge**. Docs: `docs/feature/native_memory_refcount/` | `[perf] native_refcount`, `[perf] native_overlapping_copy` (both off) | none; three manifest comments corrected (live-object count at `0x83496EB8`) |

### SDK (himdo/rexglue-sdk), with a game branch waiting for the submodule bump

| # | SDK PR | SDK branch | What | Game branch (no PR yet) |
| --- | --- | --- | --- | --- |
| S1 | [#61](https://github.com/himdo/rexglue-sdk/pull/61) | `fix/vulkan-present-recovery` | Reconnect to the surface in the same paint after a dropped Vulkan present, instead of relying on one follow-up paint request that can be lost | `fix/vulkan-present-recovery` (docs: `docs/fix/vulkan_present_recovery/`) |
| S2-A | [#62](https://github.com/himdo/rexglue-sdk/pull/62) | `fix/audio-worker-empty-wake` | The audio worker no longer sleeps 500 ms after a wait that timed out or was ended by an APC | `feature/audio-mixer-latency` (docs: `docs/feature/audio_mixer_latency/`) |
| S2-D | [#63](https://github.com/himdo/rexglue-sdk/pull/63) | `fix/xma-kick-double-decode` | `XmaContext::Work()` checks again under its lock, so one kick is never decoded twice | same |
| S2-E | [#64](https://github.com/himdo/rexglue-sdk/pull/64) | `feature/audio-timing-cvars` | `audio_worker_high_priority` (off), `audio_volume_mask_yield` (on), `xma_kick_wakes_worker` (on): defaults keep current behaviour | same |
| S2-B | [#65](https://github.com/himdo/rexglue-sdk/pull/65) | `feature/sdl-audio-frame-pipe` | Lock-free SDL frame pipe. Permits are returned before the put, so a failed put no longer leaks one. Only the silence SDL asks for on an underrun | same |
| S2-C | [#66](https://github.com/himdo/rexglue-sdk/pull/66) | `feature/sdl-audio-underrun-fade` | 1 ms fade out and in around underruns. **Stacked on #65**: retarget to `main` after #65 merges | same |

When an SDK PR merges, bump `thirdparty/rexglue-sdk` on its game branch to the squash commit on
SDK `main` (not the branch commit, which the squash leaves off `main`). Fill in the doc headers,
then open the game PR.

### Testing so far

All of this was made on a Mac, without the game files or `generated/`:

- the Python tests, launcher tests and manifest checks were run on each game branch;
- SDK files were syntax-checked with clang++ for x86-64;
- the new Catch2 tests (`test_guest_memory_views.cpp`, the audio frame pipe and fade tests) were built and run with Apple clang.

**Nothing has been built as the game or run in the game.** Each PR lists its own Windows (and,
for the SDK, Linux) checks.

## Left to do

### Before any of the open PRs can merge

- [ ] A Windows Release build of each game branch, and the in-game checks in its PR description.
- [ ] #311: read the generated `MemCpy_SdkRuntime_82CA2C60` (does its loop `dcbz` the destination
  before reading the source? does it end with `ld r3,-8(r1)`?). Compare `NativeRefcount.cpp` with
  the generated `DestructRefCounted_82214F08` and `CopyAssign_RefCounted_821F0108`. Run
  `tests\run_native_tests.cmd`.
- [ ] SDK PRs: a Vulkan run on Windows and Linux for #61 (minimize, alt-tab out of exclusive
  fullscreen, display sleep). Listening tests for #62–#66 (busy town, fight, alt-tab, pause, both
  stereo and 5.1).
- [ ] `check_manifest_collisions.py` on each branch that names functions (needs a built SDK).
- [ ] Answer review comments. Retarget #66 to `main` after #65 merges.

### Not ported yet

| # | Piece | From #301 | Blocker or note |
| --- | --- | --- | --- |
| G5 | Native pose and matrix maths | `NativeMatrix.cpp`, `NativePose.h`, `NativeBlend.h` | #301 inserts these into `Pose_BlendForDraw_8222E300` by hash-patching generated code. Needs `/hotfunc` overrides, so it needs Windows with `generated/`. AVX2 only, so it needs a non-AVX2 fallback |
| G6 | Native particle, trail and effect loops | `NativeTrail.h`, `N5Particle.h`, `Phases.h`, `EffectBounds.h`, `EffectStats.h` | Same as G5. Name `sub_82A07398`, `sub_82A07E18`, `sub_82A08758`, `sub_832288F8`, `sub_8322A4A8`, `ProcessAndProcessAndProcess594_8321BA10` |
| G7 | Windows wait and yield timing | `OcclusionQueryWait_8220BDD8.cpp`, `hotfunc_yield.h`, `hotfunc_idle_sleep.h`, `FrameLimiterWait_82242628.cpp` | darokk's #202 already has the first two files. Build on #202, not against it |
| G8 | Frame, menu and path timing probes | `N1Frame.h`, `N3GuiTime.h`, `N4MenuSpan.h`, `N5Menu.h`, `N5Path.h`, `N6Menu.h`, `fable2_n3_menu.h`, `fable2_console_status.h` | Diagnostics only. Input for the performance profiler being written. `N5Menu.h` cites Return to Albion sources, so check that project's licence before copying code |
| G9 | Codegen register flags (`cr/ctr/xer/reserved_as_local = true`) | `fable_2_manifest.toml` | Changes all generated code. Wait for #232, then a PR that turns on only these four flags, with a full test pass and a playthrough |
| G10 | Lua GC and table-lookup specialisations | `tools/n7_gc.py`, `n7_world_gc.py`, `n7_lookup.py` | Generates hash-keyed copies of generated code and overlaps #202's `NativeLuaGC.cpp`. Ask himdo whether he wants this approach at all |
| G11 | Difficulty slot poll | `Difficulty.cpp` | Optional. Error-code-safe directory iteration, a header-only read. Take it only with a reason written down |
| S3 | Vulkan descriptor and pipeline reuse | `n6_descriptor_batch.h`, `pipeline_cache.*`, `texture_cache.*` | Adapted from darokk's SDK commits, so credit both. Likely conflicts with rexglue-sdk#58's texture-cache change |
| S4 | Vulkan upload batching | `n1_index_binding.h`, `n3_vertex_batch.h`, `n5_float_constants.h`, `n6_copy.h`, Vulkan `shared_memory.cpp`, `render_target_cache.cpp`, `command_processor.*` | The largest SDK piece (~1k lines). Split by file group if review asks. `fable2_skinning.cpp`, `fable2_draw_hacks.cpp` and `graphics/shared_memory.cpp` still need reading, probably here |
| S5 | Stream read cache | `fable_stream_cache.h`, `n5_disc_view.h`, `host_path_file.cpp` | The external preloader (`n7/windows/Vorladen.cpp`) is dropped |
| S6 | Terrain tessellation SIMD | `fable2_terrain_tess.cpp`, `tools/generate_terrain_tess_simd.py` | darokk's work. Check whether it's already on darokk's SDK branch |
| S7 | Scheduling and pacing | `threading_win.cpp`, `clock.cpp`, `xthread.cpp`, `function_dispatcher.cpp`, `graphics_system.cpp`, `fable2_pacing.h`, `n1_vblank.h`, `n1_command_wake.h`, #301's `fable_fresh_present` (left out of S1) | Port once the profiler can measure it |

Smaller follow-ups found on the way:

- `fable2_modmenu.h` and the trace-window switch in `fps_meter.h` read the environment on every
  call.
- `append_segment()`, `is_clone()` and the clone table in `fable2_text_append.h` are dead code.
- The lost-paint-request hang that #61 fixes may still be possible on the guest-output-thread path
  (`RefreshGuestOutput`).
- `Release_RefCounted_829FF648` needs `/hotfunc` before #301's `NativeRelease.h` can be ported.
- `CopyAssign_RefCounted_821F0108` looks like a copy constructor (Inference), so its name should be
  checked against the generated body.

### Dropped on purpose

- The co-op device menu (End/F6): co-op is already merged as #272.
- The villager rules (`src/lua/n7_villagers.lua`): a gameplay mod that changes saved state.
- The N7 WinForms launcher, its binary-delta installer, `Start-N7.ps1` and the launcher's N7 mode.
- The README banner and the `n7/` folder.
- The co-op join code in the SDK input files.
- The unexplained `GuestMem(base, …)` refactor in `fable2_hooks.cpp`.
- Pure instrumentation (`FABLE2_AUDIO_STATS`), the AVX2-only `ConvertFrame`, and the
  `audio_maxqframes` 8→16 default change.

## Workflow notes for whoever continues

- Make branches with `git switch -c <name> --no-track origin/master` (or `origin/main` in the
  SDK), and check where the branch tracks after pushing.
- Before `git add` in a game worktree, check `git status thirdparty`: a submodule pointer moved for
  SDK work must not be committed until the SDK PR has merged.
- #301's full diff can be fetched with `gh pr diff 301 --repo himdo/Fable-2-Recomp`. Inside it, the
  SDK patch's lines carry an extra leading `+`.
