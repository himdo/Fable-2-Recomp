# Native memory and refcount: technical notes

**Status:** open PR #311 (branch feature/native-memory-refcount; not built, not tested in game) · **Commits:** a84352a · **Last checked against:** 86c7d0b

## Goal

Take the native memory and reference-count part of [#301](https://github.com/himdo/Fable-2-Recomp/pull/301) by NSA88 and bring it to the project's standard. NSA88 said anyone may take what is useful from that PR. This piece is three files of it:

- `src/core/hotfunc/memory/NativeMemory.cpp` (on master already; #301 changes how it decides when a native copy is safe and adds a native path for overlapping memcpy);
- `src/core/hotfunc/refcount/NativeRefcount.cpp` (new in #301: overrides of `DestructRefCounted_82214F08` and `CopyAssign_RefCounted_821F0108`);
- `src/core/hotfunc/refcount/NativeRelease.h` (new in #301: the decrement loop of `Release_RefCounted_829FF648`, put into the generated code by text-patching it). **Not ported**, see [below](#nativereleaseh-not-ported).

Nothing else from #301 is in this branch. Its environment-variable switches became config keys, its numbered code names are gone, and its change to the codegen register flags in `fable_2_manifest.toml` is not taken.

## Design

### Guest memory views (always on)

The guest's 4 GB address space is a set of views onto one host mapping (**Verified** in the SDK at the pinned commit bc85af4, `src/system/xmemory.cpp`, `map_info`):

| Guest range | What | Backing |
| --- | --- | --- |
| `0x00000000`–`0x7EFFFFFF` | virtual heap (two views) | its own |
| `0x7F000000`–`0x7FFFFFFF` | GPU writeback / MMIO | never touched natively |
| `0x80000000`–`0x8FFFFFFF`, `0x90000000`–`0x9FFFFFFF` | the XEX | the same 256 MB, twice |
| `0xA0000000`–`0xBFFFFFFF`, `0xC0000000`–`0xDFFFFFFF`, `0xE0000000`–`0xFFFFFFFF` | physical memory | the same 512 MB, three times; the E view is 4 KB further in |

Master's override checked that a range did not wrap, reach MMIO or cross `0xE0000000`, and that source and destination did not overlap **by guest address**. It did not know that two different addresses can be the same byte: `memcpy(0xA0010000, 0xC0010010, 64)` copies a range onto itself shifted by 16 bytes, but by address the two ranges are 512 MB apart, so master did one host `memcpy` over two host ranges that share their pages. That is undefined for `memcpy` and need not match the guest's forward copy (**Inference**: reasoned from the map, not seen in game; how often the game copies between views is not known).

`src/core/hotfunc/memory/guest_memory_views.h` (new, plain integer maths, adapted from #301's `Flat`, `Overlap`, `Physical` and `Aliased`) decides instead:

- `WithinOneView(a, n)`: the range is inside one view, not MMIO, not wrapping, and not in the last 4 KB of the E view (which runs past physical memory). Inside one view the host bytes are contiguous.
- `AliasedAcrossViews(d, s, n)`: the two ranges are in different views of the same memory and share a byte (XEX: compare the low 28 bits; physical: compare the physical offsets, with the E view's 4 KB).
- `FlatAndUnaliased(d, s, n)`: both of the above, with a fast first test for the common case of both ranges in the heap.

The override in `NativeMemory.cpp` now runs the original code for any call that fails these tests, and also when:

- memcpy's destination covers the 8 bytes at `r1 - 8`, where the guest saves `r3` (`std r3,-8(r1)`). Then the slot still holds dst after a native copy, whatever the guest later does with it. #301 instead reloaded `r3` from the slot after every copy; that relies on the guest ending with `ld r3,-8(r1)`, which this branch could not check.
- memmove's length has bits set above the low 32 (from #301).

**Why this is not behind a setting:** every one of these changes only sends more calls to the original code. With both new settings off, the set of calls this branch does natively is a subset of what master did natively, and the native operation for them is unchanged. Checked by comparing the branch's helpers with master's on 30 million random and edge-case inputs: no call is native on the branch that was not native on master. The helpers also give the same answers as #301's on 20 million inputs. (Both checks were throwaway programs, not committed; the committed tests are in `tests/native/test_guest_memory_views.cpp`.)

### Overlapping memcpy (`[perf] native_overlapping_copy`, default off)

The guest memcpy copies forward. When the destination is below the source, each source byte is read before the copy writes over it, so the result is the same as `memmove` (**Inference**). That holds as long as the copy loop doesn't clear a destination cache line (`dcbz`, which the recompiler turns into `memset(..., 0, 32)`; `dcbzl` clears 128 bytes) before it has read the source bytes in it. #301's model of the copy (its `FinishForward`, below) aligns the destination to 128 bytes before a 128-byte block loop, which is where a `dcbz` would sit, so this has to be read in the generated body of `MemCpy_SdkRuntime_82CA2C60` before the setting is turned on.

With the setting on, an overlapping memcpy is one host `memmove` when dst < src, dst ≥ 4096, n ≥ 64 and it is not a short copy (n < 128) whose distance is a multiple of 8. Those limits are the ones #301 used; the last one is a speed choice (the generated code is already quick there). Everything else runs the original.

#301 also had `FinishForward`, which set `r4`–`r12`, `ctr`, `cr0`/`cr1`/`cr6`/`cr7` and `XER[CA]` to the values the guest loops would have left. It is not ported: those are volatile registers that callers don't read after a call, master's native path has never reproduced them for non-overlapping copies either, and the values could not be checked without the generated body. In #301's own build `cr_as_local`, `ctr_as_local` and `xer_as_local` were on, so most of those writes went to context fields the generated code no longer read.

### One lock instead of two (`[perf] native_refcount`, default off)

`DestructRefCounted_82214F08` decrements and `CopyAssign_RefCounted_821F0108` increments the global live-object count at `0x83496EB8`, and `CopyAssign_RefCounted_821F0108` also increments the referenced object's own count at object + 12. Each update runs under the guest's "interrupt lock", which the recompiler emits as (**Verified** in the SDK at bc85af4, `src/codegen/builders/system.cpp` and `resources/templates/codegen/pch_h.inja`):

1. `mfmsr`: a fence, then `REX_CHECK_GLOBAL_LOCK()`: lock the mutex, read the depth counter, unlock;
2. `mtmsrd r13`: a fence, an `msr` write, then `REX_ENTER_GLOBAL_LOCK()`: lock the mutex, depth + 1;
3. `lwarx` / `addi` / `stwcx.`;
4. `mtmsrd r9`: a fence, an `msr` write, then `REX_LEAVE_GLOBAL_LOCK()`: depth − 1, unlock.

`REX_CHECK_GLOBAL_LOCK` and `REX_ENTER_GLOBAL_LOCK` take the same recursive mutex, `rex::thread::global_critical_region::mutex()` (a function static in the SDK's `src/core/mutex.cpp`, exported from the runtime DLL), and `ppc_global_lock_count_()` is an inline function in the generated `fable_2_pch.h` (both **Verified** at bc85af4). A thread that has entered the lock keeps the mutex until it leaves. So once this thread holds the mutex, the depth can only be this thread's own nesting, which no other thread can change, and the value before our increment is exactly what step 1 would have read. The override (`src/core/hotfunc/refcount/NativeRefcount.cpp`) therefore locks once, computes `r9` from that value, and keeps everything else: the three fences, the `msr` writes, the reservation, the CAS retry and `cr0`. It saves one mutex lock and unlock per update.

`ConstructRefCounted_8222CF18` and `Release_RefCounted_821C67D8` (already hand-tuned on master) go further and drop the `msr` writes and fences. This override doesn't, so the only difference from the generated code is the lock count.

**The register model.** On master the eight codegen register flags are all `false` (since [#232](https://github.com/himdo/Fable-2-Recomp/pull/232) they sit in `[entrypoint]`, where codegen reads them; before, they were never read), so CR, XER, CTR, the reservation and MSR all live in `PPCContext`. If a later change turns on `cr_as_local`, `xer_as_local` or `reserved_as_local` (#232's notes say six flags pass a short play test on their own), these overrides must be rechecked: they read and write `ctx.cr0`, `ctx.xer` and `ctx.reserved`. The override writes `ctx.cr0`, `ctx.cr6`, `ctx.xer`, `ctx.reserved` and `ctx.msr`, the same way the other refcount overrides do, which is right for master. #301 turned four of the flags on in its manifest (`cr_as_local`, `ctr_as_local`, `xer_as_local`, `reserved_as_local`) and that change is not taken here.

**Where the function bodies come from.** The two overrides were transcribed in #301 from the generated code. This branch has no generated code, so the transcription was not re-checked against it. What was checked: the return addresses (`0x82214F20`, `0x821F016C`) match the instruction count from each entry point, the frame sizes match the registers saved, `lis r11,-31927; addi 28344` is `0x83496EB8`, the address `ConstructRefCounted_8222CF18.cpp` already uses for the same counter, and the control flow matches the manifest's description of both functions.

The setting is read once into a function-local static; the config is loaded in `OnPostInitLogging`, before any guest code runs. With it off, both overrides call `__imp__<name>`, the generated code.

### NativeRelease.h: not ported

In #301 the decrement loop of `Release_RefCounted_829FF648` is replaced by text-patching the generated `fable_2_recomp.135.cpp` from `tools/apply_recomp_patches.py` (`apply_n1`, guarded by SHA-256 hashes of the generated function and of `fable_2_pch.h`). That mechanism is not acceptable here. It also could not work on master: the hashes are of code generated with #301's register flags, and the patched call passes the local variables `xer`, `cr0` and `reserved`, which only exist when those flags are on.

The right port is a hand-tuned override of the whole function (`/hotfunc Release_RefCounted_829FF648` on Windows, which needs the generated body). The header on its own would have no caller, so it is left out. When the override is written, its decrement loop is exactly `UpdateUnderGlobalLock<-1>` in `NativeRefcount.cpp` (with the counter address in `r11`), so that helper can move to a shared header then.

## What changed

- `src/core/hotfunc/memory/guest_memory_views.h` (new): the view, alias and overlap helpers.
- `src/core/hotfunc/memory/NativeMemory.cpp`: uses them; the spill and length checks; the gated overlapping memcpy.
- `src/core/hotfunc/refcount/NativeRefcount.cpp` (new, first line `// Hand-tuned override`): the two gated overrides. Neither function is in `tools/make_hotfunc_overrides.py`'s table, so the generator never writes a second definition.
- `src/core/hotfunc/refcount/ConstructRefCounted_8222CF18.cpp`: comment only. `CopyAssign_RefCounted_821F0108` also increments the live-object count, so the list of writers was incomplete (the reasoning still holds: all writers take the same lock).
- `[perf] native_refcount` and `[perf] native_overlapping_copy`, both default false, in `config/fable2_config.toml`, the `kTemplate` and `Load()` in `src/core/fable2_config.cpp`, `Values` in `src/core/fable2_config.h`, and `launcher/Fable2.Launcher/Fable2ConfigFile.cs` (read and written, so the launcher keeps them). Two keys because they change two unrelated functions that can go wrong independently. The launcher shows both in a red Experimental section under Advanced Options > Patches (`MainWindow.axaml`, `MainWindow.axaml.cs`; the same section as in PRs #313 to #315 and #325 to #327), with their names and descriptions in `locales.txt` (`en` only). No `recomplauncher.json` setting and no cvar: they are experimental, and the game reads them directly (no SDK cvar to seed).
- `tests/native/test_guest_memory_views.cpp` (new) and its two lines in `tests/run_native_tests.cmd`; `tests/README.md`.
- `tests/Fable2.Launcher.ConfigTests/Program.cs`: round trip and defaults of the two keys.
- `docs/reference/hotfunc_overrides.md`: rows for `NativeRefcount.cpp` and `NativeMemory.cpp`.
- `fable_2_manifest.toml`: comments only. The entries for `DestructRefCounted_82214F08` and `ConstructRefCounted_8222CF18` gave the live-object count as "~0x82C489E0"; it is `0x83496EB8` (**Verified** for `ConstructRefCounted_8222CF18` through its hand-tuned override, **Inference** for the other two from #301's transcription). The `CopyAssign_RefCounted_821F0108` entry now names the counter and notes that the slot is cleared before the release test.

### Function names

None added or renamed. Every function this work calls, overrides or mentions already has a name: `MemCpy_SdkRuntime_82CA2C60`, `MemCpy_Aligned_82CA30E8`, `MemMove_SdkRuntime_82CAA2E0`, `MemSet_SdkRuntime_82CA3190`, `DestructRefCounted_82214F08`, `CopyAssign_RefCounted_821F0108`, `ConstructRefCounted_8222CF18`, `Release_RefCounted_821C67D8`, `Release_RefCounted_829FF648`.

`CopyAssign_RefCounted_821F0108` may be misnamed: it clears the slot before it tests it for a value to release, and it increments the live-object count, so it looks like a copy constructor rather than `operator=` (**Inference**). Renaming a function with 2524 callers and uses in `src/core/hotfunc/difficulty/` should wait until the generated body has been read.

## Verification

On a Mac (no game files, no generated code, so no build):

| Check | Before | After |
| --- | --- | --- |
| `python tools/generate_game_versions.py --check` | up to date | up to date |
| `python tools/check_manifest_names.py --base origin/master` | OK, 0 new or renamed | OK, 0 new or renamed |
| `python -m pytest` | 747 passed, 4 skipped, 15 xfailed | 747 passed, 4 skipped, 15 xfailed |
| `dotnet run --project tests/Fable2.Launcher.ConfigTests -c Release` | pass | pass (with the new round-trip checks) |
| `python tools/locale_coverage.py` | — | unchanged (no strings added) |

- `tests/native/test_guest_memory_views.cpp` built with Apple clang 21 against the SDK's Catch2, the same way `tests/run_native_tests.cmd` builds it: 6 test cases, 62 assertions, all pass.
- `NativeMemory.cpp` and `NativeRefcount.cpp` compile with `-Wall -Wextra` and no warnings (`-fsyntax-only`, x86-64) against a stand-in `fable_2_pch.h` made of the SDK's real `rex/ppc/context.h` and `rex/thread/mutex.h` plus the memory and lock macros copied from `pch_h.inja`. That checks the names and types (`ctx.msr`, `ctx.reserved`, `ctx.cr0`, `ctx.xer`, `ppc_global_lock_count_()`, `global_critical_region::mutex()`), not the real build.

## Not tested

- No Windows or Linux build; the real `fable_2_pch.h` and generated code were never compiled against.
- Not run in game, with either setting on or off.
- `tests\run_native_tests.cmd` not run (Windows only); the new test was built and run on the Mac instead.
- The two refcount overrides and the overlapping memcpy were not compared with the generated bodies.
- No speed measurement. #301 gives no number for this part alone.
- No scenario: nothing changes on screen, and a scenario can't see which code path a copy took.

## Follow-ups

On Windows, before either setting is turned on by default:

1. `build.cmd -release fable_2`, then read `MemCpy_SdkRuntime_82CA2C60` in `generated/default/`: is there a `dcbz`/`dcbzl` (`memset(..., 0, 32)` / `128`) on the destination in the copy loop, and does it end with `ld r3,-8(r1)`? If it clears lines before reading them, the overlapping path needs `s - d` of at least the distance it clears ahead.
2. Compare `NativeRefcount.cpp` line by line with the generated `DestructRefCounted_82214F08` and `CopyAssign_RefCounted_821F0108`.
3. `tests\run_native_tests.cmd`.
4. Play with each setting on in turn (load a save, walk Bowerstone, fight, travel, save and reload) and compare the frame rate with it off.
5. `/hotfunc Release_RefCounted_829FF648`, then give it the same one-lock loop (what #301's `NativeRelease.h` did), behind `native_refcount`.
6. If the generated body confirms it, rename `CopyAssign_RefCounted_821F0108` (for example `CopyConstructRefCounted_821F0108`).
