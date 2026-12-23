# Porting PR #301: the plan from here

**Status:** in progress · **Last updated:** 2026-12-23 · **Last checked against:** 86c7d0b

The state of every piece is in [technical.md](technical.md), and how to pick the work up is in
[handover.md](handover.md). This file is the plan: the order, what each remaining piece needs, and
how each one is checked before its PR.

## Principles (unchanged from the start)

1. **One piece, one branch, one PR.** `fix/<name>` or `feature/<name>`, made with
   `git switch -c <name> --no-track origin/master` (`origin/main` in the SDK).
2. **No `N#` names, no environment switches.** New behaviour goes behind a `[perf]` key (game) or a
   cvar (SDK). It defaults to the current behaviour unless it is a clear bug fix.
3. **No hash-checked patches of `generated/`.** Use a hot-function override (`/hotfunc`), a mid-asm
   hook, or don't port it.
4. **Name every function a piece touches** (`/name-functions`), with Verified/Inference labels.
5. **Docs per piece** (`/work-doc`), tests in the house style (pytest-describe, flat bodies;
   Catch2 for native code), and `/run-tests before` and `after`.
6. **Credit.** Every commit ends with `Co-authored-by: NSA88 <331100511+NSA88@users.noreply.github.com>`.
   Credit darokk where #301 adapted darokk's commits (`ab78a1c`, `41c1b20`, SDK `d67a9a6`,
   `853644b`, `d6e72d4`, `dd39e5c`). Check the licence before copying anything #301 took from Return
   to Albion or Fable2RE (Fable2RE is MIT).
7. **Link each new PR on #301** (a comment listing them).

## Phase 1: get the open PRs merged

Nothing else should pile up until these move. All of it needs a Windows machine with the game
files.

| Step | PR | What to do | Pass when |
| --- | --- | --- | --- |
| 1.1 | #308 | Release build. In game: `gui status`, a few `gui` commands, resize the window several times with a menu open | Commands answer; no crash; `gui status` shows the queue draining |
| 1.2 | #309 | Same build. Menus and HUD text; start once with `FABLE2_TEXT_PROBE=1` and once with `FABLE2_DEADBEEF=1` | Text draws as before; both probes still work |
| 1.3 | #310 | Key off: menus at 16:9 and 21:9 look as on master. Key on: same screens, resize away from 16:9 and back, the Abilities preview video, the shop front page and its shadow, pause-menu map tokens, the New Game cards; time the menu callback against master with logging off | Identical layout with the key on and off; `[menu-layout-cache] … cached` lines appear; callback time drops |
| 1.4 | #311 | Read the generated `MemCpy_SdkRuntime_82CA2C60` (does it `dcbz` the destination before reading the source? does it end with `ld r3,-8(r1)`?). Compare `NativeRefcount.cpp` with the generated `DestructRefCounted_82214F08` and `CopyAssign_RefCounted_821F0108`. Run `tests\run_native_tests.cmd`. Turn each key on in turn: load, walk, fight, travel, save and reload | The transcription matches; native tests pass; no crash or save difference; FPS compared |
| 1.5 | rexglue-sdk#61 | Build the SDK branch, point the game at it, Vulkan renderer: minimize/restore, alt-tab out of exclusive fullscreen, windowed↔borderless↔fullscreen, desktop resolution change, display sleep, monitor unplug or move; each with a menu open and without. Also Linux | Picture keeps updating with no manual resize; one "dropped" log line per event |
| 1.6 | rexglue-sdk#62–#66 | Listening test on a crowded route (busy town, a big fight), alt-tab, pause, loading, save load, `audio_mute` toggled. Stereo and 5.1. Then each #64 cvar on its own, and `audio_maxqframes=16` | No new dropouts or clicks; underruns per minute no worse (better is the aim) |
| 1.7 | all | `python tools/check_manifest_collisions.py fable_2_manifest.toml out/tooling/runtime-sdk/win-amd64/bin/rexruntime.dll` on #308, #310 | No collisions |

After each SDK PR merges:

1. On its game branch (`fix/vulkan-present-recovery`, or `feature/audio-mixer-latency` for #62–#66),
   `cd thirdparty/rexglue-sdk && git fetch && git checkout <squash commit on main>`.
2. `git add thirdparty/rexglue-sdk`. Update the doc headers (status and commits) and the
   `docs/README.md` row.
3. Commit, push, and open the game PR.

For the audio branch, bump once after all five have merged, or once per merge if himdo prefers.
Retarget #66 to `main` as soon as #65 merges (`gh pr edit 66 --repo himdo/rexglue-sdk --base main`),
and rebase it if #65 was squashed.

## Phase 2: the remaining pieces, in order

The order puts the cheap and independent pieces first, then the ones that need Windows, then the
ones that wait on other people.

### 2.1 G5a: native 4×4 matrix product (Mac possible)

- **Source:** `src/core/hotfunc/render/NativeMatrix.cpp` (144 lines). It is already a complete strong
  override of `ProcessAndProcessAndProcess904_8221ACC0` that calls `__imp__` on fallback, so it
  doesn't depend on generated code.
- **Do:**
  - name `0x8221ACC0`: #301 calls it a 4×4 matrix product used by `RenderEffectInstance` and other
    callers, which is Inference until the generated body is read;
  - gate it on `[perf] native_matrix` (off);
  - keep the AVX2 path behind `#if defined(__AVX2__)`, with `__imp__` as the fallback. The project
    builds with `-march=x86-64-v2`, so check whether the AVX2 path is ever compiled at all;
  - put its own `EffectStats.h` counters in the profiler, or drop them.
- **Test:** a Catch2 test comparing the native product with a scalar reference (including the PPC
  vector temporaries the override promises to preserve, if they can be modelled), then an
  in-game check of effects.

### 2.2 S6: terrain tessellation SIMD (SDK, Mac possible)

- **Source:** `src/graphics/fable2/fable2_terrain_tess.cpp` (+118/−26) and
  `tools/generate_terrain_tess_simd.py` (+65). This is darokk's work (SDK `dd39e5c`).
- **First:** check whether darokk's SDK branch or #202 already carries it. If it does, coordinate
  there instead of porting.
- **Do:** port the generator; leave the generated SIMD include out, as #301 did; and say how the
  build produces it.

### 2.3 S5: stream read cache (SDK, Mac possible)

- **Source:** `src/filesystem/devices/fable_stream_cache.h` (+202), `n5_disc_view.h` (+88),
  `host_path_file.cpp` (+57).
- **Do:**
  - rename `n5_disc_view.h`;
  - put the cache behind a cvar (off);
  - define and document the memory budget;
  - leave the external preloader (`n7/windows/Vorladen.cpp`) out.
- **Test:** a Catch2 test for the cache (hit, miss, eviction under the budget, a file changed on
  disk), then loading times on Windows and Linux.

### 2.4 S3: Vulkan descriptor and pipeline reuse (SDK)

- **Source:** `n6_descriptor_batch.h` (+65), `pipeline_cache.cpp` (+105/−26), `pipeline_cache.h`,
  `texture_cache.cpp` (+34/−2), `texture_cache.h`. Adapted from darokk's `d67a9a6` and `853644b`,
  so credit both.
- **Watch:** rexglue-sdk#58 (`dadba2b`) changed the texture cache after #301's base, so expect
  conflicts there.
- **Do:** split descriptors and pipelines into two PRs if they are independent. Put any behaviour
  change behind a cvar.

### 2.5 S4: Vulkan upload batching (SDK, the largest)

- **Source:**
  - `n1_index_binding.h` (+111), `n3_vertex_batch.h` (+82), `n5_float_constants.h` (+132),
    `n6_copy.h` (+62);
  - Vulkan `shared_memory.cpp` (+66/−19), `render_target_cache.cpp` (+161/−70),
    `vulkan/command_processor.cpp` (+419/−63) and its header;
  - shared `command_processor.cpp` (+328/−56).
  - Read these first: `fable2_skinning.cpp` (+164/−49), `fable2_draw_hacks.cpp` (+11/−3) and
    `graphics/shared_memory.cpp` (+20/−8). They are probably part of this piece, but that isn't
    checked.
- **Do:** split by what each header does: index binding, vertex batching, float constants
  (darokk's `853644b`), copies. One PR each, each behind a cvar. The `command_processor.cpp` hunks
  have to be divided between them.
- **Test:** RenderDoc captures before and after on the same frame, a visual diff, and frame times
  on a crowded route.

### 2.6 G5b and G6: native pose and particle loops (Windows only)

- **Source:**
  - G5b: `NativePose.h` (92) and `NativeBlend.h` (121), inserted into `Pose_BlendForDraw_8222E300`.
  - G6: `NativeTrail.h` (159) into `sub_82A07398`, `sub_82A07E18` and `sub_82A08758`;
    `N5Particle.h` (97) into `sub_832288F8`; `Phases.h` (63) into
    `ProcessAndProcessAndProcess594_8321BA10`; `EffectBounds.h` (79) into `sub_8322A4A8`.
  - The generators: `tools/n5_particle.py` and the `NATIVE_LOOPS` table in #301's
    `apply_recomp_patches.py`.
- **Do:**
  - `/hotfunc <name>` for each host function on a Windows checkout with `generated/`;
  - insert the native prefix at the label #301 used, gated on `[perf] native_pose` /
    `[perf] native_particles` (off), and `/cleanuphotfunc` if it helps review;
  - name every function on the list.
- **Watch:** #301's inserts assume the register flags turned on in G9. Under master's flags the
  temporaries live in `PPCContext`, so each insert's register use has to be rechecked.
- **Test:** in-game animation and effects at many points (towns, fights, spells), a visual
  comparison with the key off, and frame times.

### 2.7 G11: difficulty slot poll (optional, Mac possible)

- **Source:** `src/core/hotfunc/difficulty/Difficulty.cpp` (+19/−14). It uses error-code-safe
  `directory_iterator::increment`, reads only the 0x128-byte header, and reads the difficulty
  component once per update.
- **Do:** only with a written reason. A `directory_iterator` that throws while the save folder
  changes is a real one, if it can be shown.

### 2.8 G7: Windows wait and yield timing (after #202)

- **Source:** `OcclusionQueryWait_8220BDD8.cpp`, `hotfunc_yield.h` (+32/−17),
  `hotfunc_idle_sleep.h`, `FrameLimiterWait_82242628.cpp` (+9/−2), the `always_inline` in
  `ProcessGameFrame_82276C30.cpp`, and the generator `tools/n7_occlusion.py` (patches `sub_8220BDD8`).
- **Wait for** darokk's #202, which has the first two files. Then offer NSA88's Windows changes as
  a follow-up on top of it, or as review comments on #202.
- **Name** `sub_8220BDD8` (an occlusion query wait, per #301 and darokk).

### 2.9 G8 and S7: timing probes and pacing (with the profiler)

- **Source:**
  - game: `N1Frame.h`, `N3GuiTime.h`, `N4MenuSpan.h`, `N5Menu.h`, `N5Path.h`, `N6Menu.h`,
    `fable2_n3_menu.h`, `fable2_console_status.h`, and the generators `tools/n5_menu.py`,
    `n5_path.py`, `n6_menu.py`;
  - SDK: `threading_win.cpp`, `clock.cpp`, `xthread.cpp`, `function_dispatcher.cpp`,
    `graphics_system.cpp`, `fable2_pacing.h`, `n1_vblank.h`, `n1_command_wake.h`, and
    `fable_fresh_present` (left out of #61).
- **Do:** read these as input for the performance profiler rather than porting them as they are.
  Use real names and cvars. The functions they touch need names: `ProcessAndProcessAndProcess1604_821A5840`,
  `ProcessAndProcessAndProcess1614_82379C10`, `sub_82355460`, `sub_8262DE70`,
  `ProcessAndProcessAndProcess10_822AC668`, `ProcessAndProcessAndProcess_82174D38`.
- **Licence:** `N5Menu.h` cites Return to Albion source files, so check that licence before
  copying code.

### 2.10 G9: codegen register flags (after #232)

- **Source:** #301's manifest change, which turns on `cr_as_local`, `ctr_as_local`, `xer_as_local`
  and `reserved_as_local`.
- **Wait for** #232, which moves the flags to where codegen reads them, all false.
- **Do:** one PR that turns on only these four flags. It changes all generated code, so it needs a
  full test pass, a long playthrough (prologue, a save and load, a fight, travel, pub games) and
  frame times. Every hand-written override that touches `ctx.cr*`, `ctx.xer`, `ctx.ctr` or
  `ctx.reserved` (for example the refcount overrides in #311) must be checked under the new flags.

### 2.11 G10: Lua GC and lookup specialisations (ask first)

- **Source:** `tools/n7_gc.py` (130), `n7_world_gc.py` (44), `n7_lookup.py` (62) and
  `tests/tools/test_n7_codegen.py`. They generate hash-keyed inline copies of generated functions:
  - `ProcessLoopDispatch_8227B8B8` and its callees (GameFace GC);
  - `sub_82179350` and `sub_82A2C778`…`sub_82A2DAC0` (world LuaPlus GC);
  - `HashLookupByKey_82228570`.
- **Do:** ask himdo whether he wants this approach at all, since it overlaps #202's
  `NativeLuaGC.cpp`. If he does, redo it as overrides without hashes. If not, close it out in
  technical.md.

## Testing matrix for every new piece

| Check | Where | Command |
| --- | --- | --- |
| Version constants | any | `python tools/generate_game_versions.py --check` |
| Manifest names | any | `python tools/check_manifest_names.py --base origin/master` |
| Python tests | any (Mac: the repo `.venv`) | `python -m pytest -q` |
| Launcher tests | any (Mac: `DOTNET_ROLL_FORWARD=Major`) | `dotnet run --project tests/Fable2.Launcher.ConfigTests -c Release` |
| Native tests | Windows | `tests\run_native_tests.cmd` |
| Collisions | Windows, built SDK | `python tools/check_manifest_collisions.py fable_2_manifest.toml out/tooling/runtime-sdk/win-amd64/bin/rexruntime.dll` |
| Game build | Windows | `build.cmd -release fable_2` |
| SDK syntax (Mac fallback) | Mac | `clang++ --target=x86_64-apple-darwin -march=x86-64-v2 -std=c++23 -fsyntax-only -Wall -Iinclude -Isrc` plus the SDK's `thirdparty/*/include` |
| In game | Windows (and Linux for SDK pieces) | The PR's own list; a `tools/scenarios/` scenario where one can assert the change |
