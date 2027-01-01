# Terrain tessellation, four vertices at a time: technical notes

**Status:** merged, not measured in game · **Commits:** SDK 8727bd7 (rexglue-sdk#70), pin in e6f81a1 (#350) · **Last checked against:** 819fd85

The text describes SDK 0.10. The names in SDK 0.15, and the settings it doesn't have, are in the [settings map](../engine_0_15/technical.md#settings-map).

## Goal

Make the CPU copy of Fable II's terrain tessellation shader faster by computing four vertices per call on 128-bit vectors, without changing a single output bit.

The work is darokk's ([darokk/rexglue-sdk dd39e5c](https://github.com/darokk/rexglue-sdk/commit/dd39e5c25e13cac6e9525858c7fb09984ee42338), "Vectorize Fable II terrain tessellation on Clang", on darokk's `steam-deck-vulkan` branch, never proposed to himdo/rexglue-sdk), adapted by NSA88 in #301 (which added explicit UTF-8 text encoding to the generator and left the generated file out). This port is just that piece, on its own SDK branch.

## Design

**Background (Verified, SDK source).** With `[patches] terrain_tess_cpu = true` (the default; SDK cvar `terrain_tess_cpu`), `src/graphics/fable2/fable2_draw_hacks.cpp` recognises the terrain tessellation vertex shader (hash `695413A9831D88DA`) and `ComputeFable2TerrainTess` in `src/graphics/fable2/fable2_terrain_tess.cpp` computes its memexport output on the CPU, so the GPU readback wait is skipped (see [rendering_and_performance](../../fix/rendering_and_performance/technical.md)). The shader body is `fable2_terrain_tess_vs.inc`, a C++ transcription of the shader's disassembly: one vertex per call, up to 4096 vertices per draw, four tessellation factors (`r1`) out per vertex.

**The four-lane path (Verified, code).**

- `RunTerrainTessVSSimd` runs the same statements on Clang `ext_vector_type(4)` values: lane *n* is vertex *n* of a group of four. Constants are splatted to all lanes. `std::fabs`, `std::floor`, `std::min` and `std::max` become `__builtin_elementwise_abs`, `__builtin_elementwise_floor` and `TerrainMin`/`TerrainMax`, written as `b < a ? b : a` and `a < b ? b : a`, exactly how libc++ and libstdc++ define `std::min` and `std::max`, so NaNs and signed zeros pick the same operand.
- A predicated block `if (p0) { x = a; }` becomes `if (AnyLane(p0)) { x = p0 ? (a) : x; }`: inactive lanes keep their old value, and the block is skipped when no lane is active. Texture samples inside a predicated block take the mask and sample only the active lanes, so the scalar texel lookup runs exactly as often as before.
- `LoadTerrainInputs` and `StoreTerrainFactor` are now shared by both paths. Draws are processed in groups of four; the last 0–3 vertices use the scalar path.

**The generated include.** `tools/generate_terrain_tess_simd.py` turns `fable2_terrain_tess_vs.inc` into `fable2_terrain_tess_vs_simd.inc` by text substitution, and fails if anything scalar (an unconverted `if`, `std::`, `const float`/`const bool`, or an unpredicated `sample(`) is left. `src/graphics/CMakeLists.txt` runs it as a build step (`add_custom_command`) and writes the result into the build folder (`<build>/src/graphics/generated/fable2/`), adds that folder to the GPU plugin's include path and defines `REX_FABLE2_TERRAIN_TESS_SIMD=1` for the plugin. It is generated rather than checked in so that it always matches the checked-in scalar include (darokk's commit checked in a generated copy). If CMake finds no Python 3, it says so and the plugin builds with the scalar path only, so the build never fails on a missing include. The game's own build needs Python anyway.

**Cvar `terrain_tess_simd` (GPU, hot reload):** `0` scalar, `1` four-vertex path, `2` both, comparing each group of four and logging and repairing any difference (`Terrain SIMD output mismatch at vertex …`, plus a count every 65536 vertices). The default is `1` on x86-64 and `0` on arm64 (see Verification). There's no `[patches]` key or launcher option, because the result is the same either way.

## What changed

SDK (`thirdparty/rexglue-sdk`, branch `feature/terrain-tess-simd` from `main` dadba2b):

- `src/graphics/fable2/fable2_terrain_tess.cpp`: the four-lane kernel, the shared input and output helpers, the cvar and the group-of-four loop (darokk's code, as in #301), guarded by `REX_COMPILER_CLANG && REX_FABLE2_TERRAIN_TESS_SIMD`, with an architecture-dependent cvar default.
- `tools/generate_terrain_tess_simd.py` (new): darokk's generator with NSA88's explicit encoding; it now takes `--source`/`--output`, so the build writes into its own folder, and the `--check` mode for a checked-in copy is gone.
- `src/graphics/CMakeLists.txt`: the generation step.

Game repo: this doc pair and its `docs/README.md` row. No manifest names: no guest function is involved. The submodule pointer reached an SDK main with #70 in #350 (e6f81a1, SDK bd4654f).

## Verification

All on a Mac (Apple clang 21), without the game:

- **Generator:** its output, apart from the two header comment lines, is identical to the `fable2_terrain_tess_vs_simd.inc` darokk checked in.
- **Bit identity:** a host test (not committed) runs the scalar and the four-lane kernels from the real `.inc` files side by side on random registers, constants (mostly with `c255 = (0, 1)` as the real draw requires), textures (1- and 4-channel), sizes and swizzles, with zeros, ±1, denormals, infinities, NaNs and raw bit patterns. In about two thirds of the groups the four lanes took different predicated branches. Exported `r1`: **0 differences** in 2,000,000 groups (8 million vertices) each on arm64 and on x86-64-v2 (`-O3 -ffp-model=strict`, x86 under Rosetta), and 0 in 300,000 groups each for arm64 `-O3` strict, `-O0` strict and `-O3` default FP, x86-64-v2 `-O3` strict, `-O0` strict and `-O3` default FP, and x86-64-v3 (FMA) `-O3` strict and default FP. The only differences anywhere were the sign bit of a NaN in the intermediate register `r2`, which LLVM leaves unspecified (it flips between `-O0` and `-O3` in the scalar code too) and which never reached `r1`.
- **Speed (micro-benchmark of the kernel alone, `-O3 -ffp-model=strict` as the SDK builds):** x86-64-v2 under Rosetta: scalar 262 ns, four-lane 125 ns per vertex (2.1×); x86-64-v3: 1.9×. Native arm64: scalar 162 ns, four-lane 333 ns (0.5×), hence the arm64 default of `0`. Rosetta timings are only a guide; the real numbers need an x86 PC.
- **Build:** `-fsyntax-only -Wall -Wextra` is clean for x86-64-v2 (`-msse4.1`), x86-64-v3 and arm64, with and without the generated include. A small CMake project using the same generation block built the real `fable2_terrain_tess.cpp` (x86-64-v2, precompiled header, Unix Makefiles) from a clean folder, rebuilt it when the scalar `.inc` changed, did nothing on a no-op build, and without Python built the scalar-only path.

## Not tested

- No SDK or game build on Windows or Linux, and nothing run in the game. Ninja wasn't available, so the generation step wasn't tried with the Ninja Multi-Config generator the presets use.
- Terrain in the game: several regions (Bowerstone, Oakvale, Wraithmarsh), tessellation-heavy scenes, frame times with `terrain_tess_simd` 0 and 1, and a session with `terrain_tess_simd = 2` to confirm the log reports no mismatches.
- Real speed on x86-64 (Windows and the Steam Deck) and arm64.

## Follow-ups

- If the in-game speed-up holds, consider an SDK test that runs both kernels, like the host test above.
- Why the four-lane path is slower on arm64 under strict FP (probably constrained vector intrinsics), and whether it is still worth it there.
