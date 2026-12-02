# Crash on the loading screen after New Game: technical notes

**Status:** no commit yet (research only) · **Commits:** none · **Last checked against:** 57dfcbf (SDK 22ef700)

Claims are labelled **Verified** (checked in this repo or a primary source), **Reported** (a source says so, not checked here) or **Inference** (reasoned, not tested). Sources:
- the project's Discord (21 Nov 2026), as summarised on 2 Dec 2026;
- issue #102\[1\];
- the November research first written up in [player_reports](../player_reports/technical.md).

The code was read on a Mac on 2 Dec 2026, at master 57dfcbf, with the SDK at the pinned 22ef700. Nothing was built or run.

## Symptom

- **Reported (a player on Discord):** the game starts, but choosing New Game shows a loading screen and then it crashes.
- **Reported environment:** Windows 10 64-bit, Intel i7-3770, GTX 1650, 16 GB RAM.
- **Reported (issue #102\[1\], comment of 29 Oct 2026):** a second player, on an Ivy Bridge Xeon (CPU family 6, model 0x3E), crashes "after I select the hero and it starts loading". That happens with the unmodified GOTY files too. Their minidump shows exception `0xC000001D` (illegal instruction) at `fable_2.exe + 0x624B970`, on `vfmadd213sd xmm0, xmm1, xmm2` (bytes `C4 E2 F1 A9 C2`). They asked for a non-FMA fallback. Nobody replied. The issue was opened as a language request and is closed.
- The Discord player was asked to open a GitHub issue with specs and crash logs. It's not known whether they did.
- There's no official minimum spec. Someone in the channel said the CPU is about 20% below the minimum. That was an estimate, not a measured threshold.

## Root cause

**Most likely (high confidence): an FMA3 instruction in `fable_2.exe` that runs without any CPU check.** The i7-3770 and the Xeon in #102 are both Ivy Bridge, which has AVX but not FMA3.

### The FMA3 instruction in ProcessGameFrame

- **Verified:** `src/core/hotfunc/frame/ProcessGameFrame_82276C30.cpp:162-175` defines a helper `guest_fma(a, b, c)` as `__builtin_fma` with `__attribute__((target("fma")))`. Its comment says it "Needs an FMA3-capable x86-64 host (any modern CPU)".
  - No CPUID check, `__builtin_cpu_supports` or `IsProcessorFeaturePresent` exists anywhere in `src/` or in the SDK's `src/` and `include/`.
- **Verified:** it's called in three places:
  - twice in `compute_loop_timing` (`:494`, `:515`), which runs on every pass of the per-frame work loop after `frame_gate` (`:1072-1084`);
  - once in `process_frame_work` (`:611`).
- **Verified:** `plans/process-game-frame-hand-tune.md:368-381` records the change. It replaced three libm `std::fma` calls with "3 `guest_fma` calls each holding one `vfmadd213sd`". It notes that the change "Requires an FMA3-capable x86-64 host" and treats that as a safe baseline.
- **Verified:** that is the instruction in the #102 minidump. The bytes decode as a 3-byte VEX prefix, map 0F38, W1, vvvv = xmm1, prefix 66, opcode A9 (`VFMADD213SD`), ModRM C2. That computes xmm0 = xmm1 × xmm0 + xmm2. With the Windows x64 calling convention (`a`, `b` and `c` in xmm0, xmm1 and xmm2, result in xmm0), this is exactly `a * b + c`, the whole body of `guest_fma`. It's the only `target(...)` attribute in `src/` and in the SDK's `src/` and `include/`.
- **Verified:** every file under `src/core/hotfunc/` is compiled into every build (`CMakeLists.txt:72`), with no config switch.
- **Verified:** the helper arrived in 0161801 (24 Sep 2026). `git tag --contains 0161801` lists every release from **1.2.0 to 1.6.1**, and 1.1.1 doesn't have it. So every official release since 25 Sep 2026 needs FMA3.
- **Inference:** `ProcessGameFrame_82276C30` is the game's tick scheduler (see [high_tick_rate_side_effects](../high_tick_rate_side_effects/technical.md)). Both reports put the crash at world load, so the loop probably doesn't reach `compute_loop_timing` on the title screen. That would explain why the menu works and New Game crashes. Not confirmed in the code.
- **Reported (general CPU documentation, not checked here):**
  - FMA3 arrived with Intel Haswell (4th-gen Core, 2013) and AMD Piledriver (2012).
  - It's missing on Sandy and Ivy Bridge (2nd and 3rd-gen Core, Xeon E3/E5 v1 and v2), on Pentium and Celeron models without AVX, on older Atoms, on AMD Phenom and Athlon II, on Bulldozer (FMA4 only) and on Jaguar.
  - Virtual machines that hide AVX or FMA from the guest are affected too.
  - Intel ARK lists the i7-3770 as "Intel® SSE4.1, Intel® SSE4.2, Intel® AVX".

### Corrections to the earlier notes

- **Wrong: "master's build doesn't ask the compiler for AVX or AVX2, apart from zlib-ng".** The earlier check only searched compile flags, so it missed a `target("fma")` attribute on a single function. FMA3 is VEX-encoded and needs AVX state as well as its own CPUID bit.
- **Wrong in emphasis: AVX2.** The instruction that fails is FMA3. It came in the same CPU generation, which is why "no AVX2" CPUs crash too, but looking for AVX2 flags finds nothing.
- **Still right, all Verified:**
  - No preset or build script for Windows x64 sets `-march`, `-mavx*` or `-mfma`.
  - The game code gets `-msse4.1` (`thirdparty/rexglue-sdk/cmake/rexglue_helpers.cmake:57-61`).
  - The runtime and the GPU plugins get `-march=x86-64-v2` (`tools/build_runtime_sdk.cmd:42`, `tools/build_sdk_vulkan.cmd:55`, `build.sh:100`).
  - The SDK presets use `x86-64-v2` (`x86-64-v3` only for `mac-base`).
  - zlib-ng builds AVX2 and AVX-512 copies of some functions, but picks one at runtime.
- **Still right:** the `202_2` branch's Steam Deck flags (`-march=znver2`, 72b2b56) would allow AVX2 too. Nothing on master uses them.

### Other CPU hazards checked: none found

- **lzcnt/tzcnt (Verified):** on old CPUs, `LZCNT` and `TZCNT` silently run as `BSR`/`BSF` and give wrong answers. The SDK's `rex::lzcnt`/`rex::tzcnt` avoid this: they use `_BitScanReverse`/`_BitScanForward` with an explicit zero check on Windows (`thirdparty/rexglue-sdk/src/core/math_msvc.cpp:10-57`) and `__builtin_clz`/`ctz` with a zero check elsewhere (`math_gcc.cpp:10-33`). The `__builtin_clz` calls in `src/` are guarded against zero too (`src/core/hotfunc/yield/Yield_82CBD098.cpp:49`, `src/core/hotfunc/player/QueryActivePlayerMethod_821EC8A0.cpp:123`, `src/core/hotfunc/os_notifications/DispatchOsNotifications_82185080.cpp:130`).
- **Other intrinsics (Verified):** none of `_mm256_*`, `_pdep`/`_pext`, `_bzhi`, `movbe`, F16C or FMA intrinsics appear outside SIMDe. `movbe` in `thirdparty/rexglue-sdk/src/system/mmio_handler.cpp:149-162` only shows up in comments listing the instruction bytes that code decodes. The other `std::fma` calls (for example `src/core/hotfunc/unsorted/InterpolateFloatArray_82C62548.cpp:65`) go to libm, which is safe.
- **SIMDe (Verified):** `include/rex/ppc/intrinsics.h:20-23` includes SIMDe's `avx.h` and `avx2.h`, and nothing in the SDK defines a `SIMDE_*_NATIVE` override. **Inference:** so SIMDe follows the compiler flags and uses its SSE fallbacks.
- **Bundled libraries (Inference):**
  - FFmpeg (`thirdparty/rexglue-sdk/thirdparty/CMakeLists.txt:406-703`, which includes `libavutil/x86/cpu.c`) and SDL3 pick their SIMD code at runtime.
  - xxHash picks its SIMD code from the compiler flags, so here it uses SSE2.
  - zlib-ng 2.2.4 (`src/core/hotfunc/zlib/native_inflate.cmake:12-21`) keeps its upstream defaults: runtime detection on, native instructions off.
- **Baseline (Inference):** `x86-64-v2` and `-msse4.1` mean a CPU without SSE4.2 and POPCNT (Core 2, Phenom II) would also fail, but at launch. That's a minimum-spec line, not this bug.

### The GPU: ruled out

- **Verified:** the D3D12 backend requires only feature level 11_0. It uses the first hardware adapter that can create an 11_0 device (`thirdparty/rexglue-sdk/src/ui/d3d12/d3d12_provider.cpp:259`, `:308`). Everything else is checked and logged as optional (`:410-455`): rasterizer-ordered views, resource binding tier, tiled resources, programmable sample positions, unaligned block-compressed textures and non-zeroed heaps.
- **Reported (NVIDIA specifications):** the GTX 1650 (Turing) supports feature level 12_1.
- **Inference:** a missing GPU feature isn't the cause. Its 4 GB of VRAM causes stutter in other reports ([texture_reload_stutter](../texture_reload_stutter/technical.md)), not a crash. A driver timeout like the Intel integrated-graphics reports (#42, #48; see [integrated_graphics_crash](../integrated_graphics_crash/technical.md)) would show `D3D12 device removed` in the log.

### Memory: ruled out

- **Verified:** `Memory::Initialize` (`thirdparty/rexglue-sdk/src/system/xmemory.cpp:134-148`) creates one page-file-backed mapping of `0x120000000` bytes (4.5 GiB) plus one allocation granule. It's reserved but not committed. If that fails, the game logs "Unable to reserve the 4gb guest address space." and stops.
- **Inference:** that would fail at launch, not at New Game. 16 GB is plenty.

### Ranked explanations

| # | Explanation | Confidence |
|---|---|---|
| 1 | `guest_fma`'s `vfmadd213sd` raises an illegal-instruction exception on CPUs without FMA3 the first time the tick loop runs at world load | High: the code, the matching minidump on the same CPU generation, and the same moment in both reports |
| 2 | The Discord player's build was made with wider flags (a fork, or a self-build with `-march=native` or `x86-64-v3`) | Low: #1 already explains it for official releases |
| 3 | A GPU driver timeout at world load | Low on a GTX 1650 |
| 4 | Memory or address-space reservation | Very low: it would fail at launch |

## Proposed fixes

1. **Recommended: go back to `std::fma`** at the three call sites (or have `guest_fma` return `std::fma(a, b, c)`). This is what 1.1.1 did.
   - **Effect:** the result is identical. Both are the single-rounding multiply-add, and `scratch/verify_pgf_breakup.py` already treats `guest_fma` as `std::fma`.
   - **Cost:** at most three libm calls per tick, about 180 calls a second at 60 Hz, which is negligible.
   - **Risk:** none.
2. **Alternative: check the CPU at runtime.** Read CPUID once into a `static const bool`: leaf 1 ECX bit 12 (FMA), bit 27 (OSXSAVE), and `XGETBV(0) & 6 == 6`. Then use the FMA helper when the CPU supports it, and `std::fma` otherwise. Use `__cpuid` from `<intrin.h>` or `__get_cpuid` from `<cpuid.h>`. **Inference:** avoid `__builtin_cpu_supports` on the windows-msvc target, because it needs compiler-rt's `__cpu_model`, which may not be linked. Only worth it if the speed ever matters.
3. **Stop it coming back:** add a pytest check in `tests/core/` that fails when a source under `src/` uses `__attribute__((target(`, or a SIMD header beyond the baseline, without an allowlist entry. Also correct `plans/process-game-frame-hand-tune.md:368-381` ("any modern CPU" → "Haswell or newer, not a safe baseline").
4. **Optional startup message:** this is only needed if a wider instruction set is ever adopted on purpose.
   - **Where:** early in `OnConfigurePaths` (`src/core/fable_2_app.h:727`), straight after `InitializeGameLocales()`.
   - **How:** follow the existing `Game_ErrorDialog_*` pattern: `rex::ShowSimpleMessageBox` then `std::exit(1)`, as in `src/core/fable_2_app.h:681-711`, with the keys at `locales.txt:379-394`. Use a new `Game_ErrorDialog_UnsupportedCpu` key, behind `#if defined(__x86_64__) || defined(_M_X64)`.
   - **Inference:** it can't protect against SSE4.1 or SSE4.2 instructions the compiler places before that point.
5. **Ask the Discord player for `fable2_crash.log`** (expected: `0xC000001D` in `fable_2.exe`) and the version they ran. The #102 reporter has already given the decisive data. Link them to the fix PR.

### Draft minimum spec

> **Processor:** 64-bit x86 with SSE4.2 and POPCNT.
> - Versions 1.2.0 to 1.6.1 also need FMA3: Intel Haswell (4th-gen Core, 2013) or newer, or AMD Piledriver (2012) or newer.
> - Once fix 1 ships: Intel Nehalem (2008) or newer, or AMD Bulldozer (2011) or newer.
>
> **Graphics:** Direct3D 12 at feature level 11_0, or Vulkan.
>
> **Memory:** not measured yet. The game reserves about 4.5 GB of address space at startup.

The processor lines come from the build flags and the `guest_fma` finding above. The CPU generations are **Reported** (vendor documentation). The memory line needs a measured peak working set on Windows before it goes on [player_faq](../../feature/player_faq/technical.md).

## Function names

None needed. `ProcessGameFrame_82276C30` already has a name (`fable_2_manifest.toml:48195-48196`). Fix 1 only changes a host helper in that file. If the fix's comment describes the scheduler, use the existing names `GetTimebase_8221EB58` and `GameFrame_HfTickUpdate_82278C90`.

## What changed

Nothing yet.

## Verification

How to test a fix:

1. Release build with fix 1. Check that `fable_2.exe` contains no `vfmadd` instruction (`llvm-objdump -d fable_2.exe | grep -c vfmadd` should print 0). Then check for any other VEX-encoded instruction outside zlib-ng's runtime-selected functions.
2. On a CPU without FMA3, or in a VM with FMA and AVX hidden (for example QEMU `-cpu IvyBridge`, or Hyper-V with processor compatibility mode on), start a new game. Before the fix it should crash with `0xC000001D`. After the fix it should load.
3. On a recent CPU, check that High Tick Rate timing is unchanged with an `FABLE2_FPS_METER=1` run. It's identical by construction.

## Not tested

- Nothing was reproduced, built or run. The code was read on a Mac.
- The #102 minidump wasn't checked against a symbolised build. The offset `0x624B970` wasn't mapped to `guest_fma`. The match rests on the instruction bytes and on this being the only FMA site.
- It wasn't confirmed in code or at runtime that the title screen never reaches `compute_loop_timing`.
- The Discord player's build and crash log are unknown.

## Sources

1. [(REQUEST) Please add Latin Spanish support · Issue #102 · himdo/Fable-2-Recomp · GitHub](https://github.com/himdo/Fable-2-Recomp/issues/102) (comment of 29 Oct 2026 with the minidump)
2. [GitHub - NicoWayne95/lcs-ps2-recomp: Experimental PS2-to-Windows recompilation project focused on compatibility, graphics rendering and performance. · GitHub](https://github.com/NicoWayne95/lcs-ps2-recomp): the same CPU failing on another recomp's AVX2 build, which then shipped an SSE4 fallback exe
3. [No AVX2 for older CPUs request · Issue #186 · peiikai/LASRecomp · GitHub](https://github.com/peiikai/LASRecomp/issues/186)
