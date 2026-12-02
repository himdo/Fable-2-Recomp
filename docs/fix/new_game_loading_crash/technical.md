# Crash on the loading screen after New Game: technical notes

**Status:** no commit yet (research only) · **Commits:** none · **Last checked against:** 57dfcbf

Claims are labelled **Verified** (checked in this repo or a primary source), **Reported** (a source says so, not checked here) or **Inference** (reasoned, not tested). Sources: the project's Discord (21 Nov 2026), as summarised on 2 Dec 2026, and the November research first written up in [player_reports](../player_reports/technical.md) (code read at master 7863041, SDK at 22ef700).

## Symptom

- **Reported (a player on Discord):** the game starts, but choosing New Game shows a loading screen and then crashes.
- **Reported environment:** Windows 10 64-bit, Intel i7-3770, GTX 1650, 16 GB RAM.
- The player was asked to open a GitHub issue with specs and crash logs. Not known whether they did.
- There's no official minimum spec. A comment in the channel that the CPU is about 20% below the minimum was an estimate, not a measured threshold.

## Root cause

Unknown. **Inference:** a crash is more likely an unsupported CPU instruction or a missing GPU feature than plain slowness. A slow CPU usually means low FPS, not a crash.

### The CPU: AVX2

- **Reported (Intel ARK):** the i7-3770 (Ivy Bridge) supports "Intel® SSE4.1, Intel® SSE4.2, Intel® AVX", with no AVX2 (introduced with 4th-gen Core).
- **Reported:** another recomp confirmed exactly this CPU fails on AVX2 builds (illegal instruction 0xC000001D), and shipped a `*_SSE4.exe` that the normal executable launches on non-AVX2 CPUs. The LCS recomp moved to an AVX1 baseline.\[1\] LASRecomp kept AVX2 for speed.\[2\]
- **Verified: master's build doesn't ask the compiler for AVX or AVX2, apart from zlib-ng.**
  - The project's `windows-base` preset in `CMakePresets.json` sets no `-march`. The only `-march` values there are `armv8-a`, for the ARM64 presets.
  - The recompiled game code (`fable_2_recomp`) gets `-msse4.1` and nothing wider, from `rexglue_apply_target_settings` in the SDK's `cmake/rexglue_helpers.cmake`, applied by `rexglue_setup_target` in `generated/rexglue.cmake`.
  - The runtime and the D3D12 plugin are built by `tools/build_runtime_sdk.cmd` with `-march=x86-64-v2` (SSE4.2 and POPCNT, no AVX). So are the Vulkan plugin (`tools/build_sdk_vulkan.cmd`) and the Linux SDK build in `build.sh`.
  - The SDK's own presets use `x86-64-v2` on Windows and Linux. Only its `mac-base` preset uses `x86-64-v3` (AVX2), and this project doesn't build that one.
  - `include/rex/ppc/intrinsics.h` in the SDK includes SIMDe's `avx.h` and `avx2.h`. **Inference:** SIMDe falls back to SSE code when the compiler isn't allowed AVX2, so this doesn't add AVX2 instructions on its own.
  - No CPUID or CPU-feature check exists in `src/` or in the SDK's `src/` and `include/` (no `cpuid`, `__builtin_cpu_supports` or `IsProcessorFeaturePresent`).
  - **The exception is zlib-ng**, the host inflate library that `src/core/hotfunc/zlib/native_inflate.cmake` fetches. It builds a few files per instruction set: `-mavx2` for `adler32_avx2.c`, `chunkset_avx2.c`, `compare256_avx2.c` and `slide_hash_avx2.c`, and `-mavx512*` for four more (**Verified** in the Debug build's `compile_commands.json` on Windows). zlib-ng picks one of these at runtime with its own CPUID check, and `native_inflate.cmake` doesn't turn that off. **Inference:** so an i7-3770 runs the SSE versions and this isn't the crash. It is the one place where AVX2 code is in the binary.
- **Not on master:** the `202_2` branch's Steam Deck build (`72b2b56`) adds `build.sh --cpu deck` with `-march=znver2`, which does allow AVX2. A Windows build made with similar flags would crash on an i7-3770, but nothing on master does that.
- **Inference:** a source build of master shouldn't hit an AVX2 illegal instruction, so the AVX2 explanation is doubtful for current builds. Still open: the build the player used (an older release, a prebuilt plugin, or a fork may have been compiled differently), a third-party DLL, or a cause unrelated to the CPU.

### The GPU

- **Inference:** the GTX 1650 (Turing) supports D3D12 and Vulkan, so a missing GPU feature is less likely than on older cards, but its 4 GB of VRAM is small. Not checked: which D3D12 feature level and Vulkan version the renderer requires.
- See also [integrated_graphics_crash](../integrated_graphics_crash/technical.md), a different crash after the opening cutscene, and its proposal to log the pipeline-creation HRESULT.

## Proposed fixes

1. Ask the reporter for `fable2_crash.log`, the `logs/` folder and the build they used (see [player_reports](../player_reports/technical.md#what-every-report-can-use-the-logs-a-windows-build-already-writes)). An illegal-instruction crash is logged with code 0xC000001D, and the module+offset shows which file holds the instruction (`fable_2.exe`, `rexruntime.dll`, the GPU plugin or a third-party DLL).
2. If it is AVX2 after all, find what turns it on in that build, and add a startup check: `__builtin_cpu_supports` behind `#ifdef _WIN32` with a non-Windows branch, called from `OnPostInitLogging` in `src/core/fable_2_app.h`, that shows a clear message instead of crashing.\[3\]
3. A second, baseline binary is only worth it if a wider `-march` is ever adopted (for example a Deck-style Windows build).\[4\]
4. Write down the GPU requirements (feature level, Vulkan version) and, if feasible, check them at startup with a clear message. This also feeds the specs page in [player_faq](../../feature/player_faq/technical.md).

## What changed

Nothing yet.

## Verification

How to test a fix: on a CPU without AVX2 (or with AVX2 masked in a VM), start a new game and check it either loads or shows a clear message. Check the startup check doesn't fire on AVX2 machines.

## Not tested

- Not reproduced, and no build was run.
- The build the player used is unknown. Only master's build files were checked.
- The SIMDe fallback wasn't checked.

## Sources

1. [GitHub - NicoWayne95/lcs-ps2-recomp: Experimental PS2-to-Windows recompilation project focused on compatibility, graphics rendering and performance. · GitHub](https://github.com/NicoWayne95/lcs-ps2-recomp)
2. [No AVX2 for older CPUs request · Issue #186 · peiikai/LASRecomp · GitHub](https://github.com/peiikai/LASRecomp/issues/186)
3. [github.com](https://github.com/browseros-ai/BrowserOS/issues/202)
4. [Avx2 Cpu Instructions: Fix Unsupported Errors (patches)](https://laptopjudge.com/avx2-cpu-instructions-fix-unsupported-errors/)
