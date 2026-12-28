# Native matrix product: technical notes

**Status:** open PR #312 (branch feature/native-matrix; not built, not tested in game) · **Commits:** 6f09676 · **Last checked against:** 819fd85

## Goal

Take the native matrix product from [#301](https://github.com/himdo/Fable-2-Recomp/pull/301) by NSA88 (its `src/core/hotfunc/render/NativeMatrix.cpp`, preserved at NSA88/Fable-2-Recomp 3f6d8ec) and bring it to the project's standard. NSA88 said anyone may take what is useful from that PR. #301 describes the function as a 4x4 matrix product used by the effect renderer and other callers.

Nothing else from #301 is in this branch: not its pose, blend, trail, particle or bounds code, not its `EffectStats.h` counters (`FABLE2_NATIVE_STATS`), and nothing from `apply_recomp_patches.py`.

## Design

### What the function does

`Matrix_Multiply4x4_8221ACC0` (was `ProcessAndProcessAndProcess904_8221ACC0`) computes D = A × B for 4x4 float matrices, each stored as four 16-byte rows: r3 = D, r4 = A, r5 = B. It has no calls and 84 callers (the manifest's old automatic description). Its instruction sequence, as NSA88 transcribed it from the generated body in #301 (**Inference** here: there is no `generated/` on the machine this was written on, so it hasn't been compared with the body):

| Step | Guest instructions | Registers |
| --- | --- | --- |
| Index registers | `li r9,32`, `li r10,48`, `li r11,16` | left as set |
| Load | 8 × `lvx` | B rows in v0, v9, v12, v11; A rows in v13, v6, v4, v3 |
| Transpose B | 4 × `vmrghw`/`vmrglw`, then 4 more | v10, v8, v7, v5; then the columns of B in v2, v31, v1, v30 |
| Dot products | 16 × `vmsum4fp128` | each Dij in all four lanes of one of v14–v29 |
| Rows | 12 × `vmrghw` | pairs in v54, v55, v57, v58, v60–v63; the rows of D in v59, v56, v53, v52 |
| Store | 4 × `stvx` | D |

All eight loads come before the first store, so D may be the same memory as A or B.

The values in each register follow from what each instruction computes (**Verified** by deriving them from NSA88's AVX2 lane shuffles and checking that they form this standard transpose, dot and merge pattern; for example v63 = guest [D00, D02, D00, D02] = `vmrghw v29, v28`). The test checks each one.

### What the recompiled code runs

**Verified** in the SDK at the pinned commit dadba2b (`src/codegen/builders/vector.cpp`, `memory.cpp`):

- `vmsum4fp128` is `simde_mm_dp_ps(a, b, 0xFF)`, so DPPS on x86-64. DPPS rounds each product to float, then adds host lanes (0 + 1) + (2 + 3). Host lane 0 is guest element 3 (w), because `lvx` reverses all 16 bytes. So each Dij is `(Aw·B3j + Az·B2j) + (Ay·B1j + Ax·B0j)`, with five roundings, no fused multiply-add. This is not what the Xbox 360's own `vmsum4fp128` does; the recomp's behaviour is what has to be kept.
- `vmrghw`/`vmrglw` are `unpackhi`/`unpacklo` with the operands swapped.
- The first VMX float instruction is preceded by one `ctx.fpscr.enableFlushMode()` (flush-to-zero and denormals-are-zero on), and `lvx`/`stvx` use `REX_RAW_ADDR` and `VectorMaskL`.

### The native path

`src/core/hotfunc/render/matrix_multiply.h` (new, no PPCContext or guest memory) does each row as four broadcasts, four MULPS and three ADDPS in exactly DPPS's order: `(pw + pz) + (py + px)`. So a finite result is bit for bit the recompiled one, under any rounding mode and with or without flushing (**Verified** on 125,000 random products against `_mm_dp_ps`, see Verification). An infinite or NaN result could differ from DPPS in which NaN comes out, so the override then runs the recompiled body instead, before it has written anything. A finite result means every product and partial sum was finite too.

`src/core/hotfunc/render/Matrix_Multiply4x4_8221ACC0.cpp` (new, hand-tuned) then writes every register the recompiled body writes (r9–r11, v0–v31, v52–v63) and stores D. It runs the recompiled code (`__imp__Matrix_Multiply4x4_8221ACC0`) when:

- `[perf] native_matrix` is off (the default);
- A, B or D starts 16–48 bytes below `0xE0000000` or the 4 GB wrap, the only places a 64-byte block isn't contiguous in host memory (`CrossesMappingSeam`; Windows and ARM64 macOS put the `0xE0000000` view 4 KB further in, `REX_PHYS_HOST_OFFSET`);
- a host FP exception is unmasked in `ctx.fpscr.csr` (it would trap at a different instruction);
- a result is infinite or NaN;
- the build has no SSSE3 (any ARM64 host) or uses `-ffast-math`. Then only the recompiled code is built.

Why it could be faster: sixteen DPPS (4 µops each on recent Intel, more on AMD) become 16 MULPS + 12 ADDPS + shuffles, and the sixteen dot results come from four rows. The register and memory traffic is the same, because every register is still written. **Nobody has measured it**, here or in #301, which only measured its build as a whole. Expect a small gain at most.

### Register model

Master's codegen keeps every register in `PPCContext`: since #232 the eight register flags sit in `[entrypoint]`, where codegen reads them, and all are `false` (before #232 they sat under the last hook, where codegen never saw them, with the same effect). #301 was written for a build with `cr_as_local`, `ctr_as_local`, `xer_as_local` and `reserved_as_local` on. This function touches no CR, XER, CTR, reservation or MSR, and both builds keep GPRs, vector registers and `fpscr` in `ctx`, so every `ctx.` access in the override means the same in both (**Verified** against the SDK's `include/rex/ppc/context.h` and `pch_h.inja`).

### AVX2 and the compile flags

NSA88's version had only an AVX2 path (`#if defined(__AVX2__)`, two rows per 256-bit register); without AVX2 it just called the recompiled code. #301's own build used `-march=haswell`, set in its own build script. This project never compiles with AVX2: its presets set no `-march` for x86-64, and the SDK's `rexglue_apply_target_settings` adds only `-msse4.1` (**Verified** in `CMakePresets.json` and the SDK's `cmake/rexglue_helpers.cmake`). So as written, the port would have been dead code. This branch has an SSE path instead (SSE2 for the maths, SSSE3 for the `lvx` byte reversal), which every x86-64 build of the game compiles: Windows and Linux.

### Differences from NSA88's version

- SSE (128-bit, one row at a time) instead of AVX2 (two rows at a time); the same products and sums in the same order, the same registers and values.
- Off by default behind `[perf] native_matrix`; #301's was always on in an AVX2 build.
- All register writes happen after the finite check, not some before it. The recompiled body overwrites them all on a hand-over anyway, so the result is the same.
- No `fable2::fx::Report` counter and no `FABLE2_NATIVE_STATS` environment switch.
- The arithmetic and the address check are in a header with no generated-code dependency, so they can be tested.

## What changed

- `src/core/hotfunc/render/Matrix_Multiply4x4_8221ACC0.cpp` (new): the override.
- `src/core/hotfunc/render/matrix_multiply.h` (new): the maths, `MergeHigh`/`MergeLow`, the finite check and `CrossesMappingSeam`.
- `[perf] native_matrix` (default `false`, read once at the first call): `config/fable2_config.toml`, `kTemplate`, `Values` and `Load()` in `src/core/fable2_config.{h,cpp}`, `launcher/Fable2.Launcher/Fable2ConfigFile.cs` (read and written), a row in the launcher's red Experimental section under Advanced Options > Patches (`MainWindow.axaml`, `MainWindow.axaml.cs`; the same section as in PRs #313 to #315 and #325 to #327) with its strings in `locales.txt` (`en` only), and the roundtrip and default-off checks in `tests/Fable2.Launcher.ConfigTests/Program.cs`. Like `[perf] native_refcount` (#311): no `recomplauncher.json` entry, no cvar.
- `tests/native/test_matrix_multiply.cpp` (new), run by `tests/run_native_tests.cmd` with `-msse4.1`; `tests/README.md`.
- `docs/reference/hotfunc_overrides.md`: the new override in both lists.
- `fable_2_manifest.toml`:

| Address | Name | Was | Evidence |
| --- | --- | --- | --- |
| `0x8221ACC0` | `Matrix_Multiply4x4_8221ACC0` | `ProcessAndProcessAndProcess904_8221ACC0` | Inference (NSA88's transcription of the generated body in #301; no generated code here) |

Three automatic descriptions that listed it as a callee now use the new name.

## Verification

On a Mac (Apple M1 Max), so no game build and no Windows test runner:

| Command | Before | After |
| --- | --- | --- |
| `python3 tools/generate_game_versions.py --check` | up to date | up to date |
| `python3 tools/check_manifest_names.py --base origin/master` | OK, 0 new or renamed | OK, 1 new or renamed |
| `python -m pytest -q` | 747 passed, 4 skipped, 15 xfailed | 747 passed, 4 skipped, 15 xfailed |
| `dotnet run --project tests/Fable2.Launcher.ConfigTests -c Release` | passed | passed (with the new `native_matrix` roundtrip and default-off checks) |

`tests/native/test_matrix_multiply.cpp` was built for x86-64 with Apple clang (`--target=x86_64-apple-darwin -msse4.1`, the SDK's Catch2) and run under Rosetta 2: 85 assertions in 7 test cases, all passed. It compares the product with `_mm_dp_ps` on 20,000 random pairs each of ordinary values, values from 2^-60 to 2^60 (big cancellations), and denormals (flushing on and off), 15,000 under the three other rounding modes, and 20,000 of random bit patterns (NaN, infinity) where every non-finite result must be handed over; with a scalar sum in the same order; the hand-over on NaN, infinity, overflow and infinity × 0; every register's value; and `CrossesMappingSeam` against a plain range check on every 16-byte aligned address. Swapping the sum to left-to-right order, or giving one dot product to the wrong register, makes it fail. Rosetta's DPPS is an emulation, so the run on real x86 hardware (`tests\run_native_tests.cmd`) is the one that counts.

The override itself was syntax-checked with `-fsyntax-only` against a stand-in `fable_2_pch.h` (the SDK's `rex/ppc.h` plus the memory and prologue macros from `pch_h.inja`): x86-64 with `-msse4.1` and with `-march=haswell` build the native path, ARM64 builds only the call to the original. No warnings from the new files.

## Not tested

- No Release build, so codegen hasn't run with the new name and the override hasn't been linked.
- The register list and order haven't been compared with the generated body of `Matrix_Multiply4x4_8221ACC0` (`generated/default/fable_2_recomp.*.cpp`). Check that it writes exactly r9–r11, v0–v31 and v52–v63, with these values, and nothing else (no CR6, no other registers).
- `tests\run_native_tests.cmd` on Windows.
- Not run in the game: effects, characters, anything drawn through this function, with `native_matrix = true`. No FPS measurement.
- Linux build (CI doesn't build the game).
- `check_manifest_collisions.py` (needs a built `rexruntime.dll`); the name is not an XAPI export.

## Follow-ups

- On Windows: build Release, read the generated body and compare it with the table above, run the native tests, then play with `native_matrix = true` (effects-heavy areas, spells, combat) and compare frame times with it off.
- If it is measurably faster and correct, consider making it the default.
