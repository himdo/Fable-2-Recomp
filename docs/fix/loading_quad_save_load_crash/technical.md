# Fix: menu re-entry after a save load crashed reading guest state

**Status:** OPEN — not confirmed fixed · **Commits:** — · **Last checked against:** this branch

**Date:** 2026-12-01
**Symptom:** loading a save, going back to the main menu, then changing the
locale crashes the game with:

```
Unhandled guest access violation: read of guest 0x00000021 (host 0x0000000200000021)
```

The crash is deterministic: same instruction, same guest address (`0x21`),
in the same log shape every run (`[ui-layout]` main-menu dump, then the
language `lang.ini` load attempts, then the crash, all within ~500 ms).

## Root cause (host-side)

The menu re-entry path has three unguarded guest reads (all host-side):

- the native-2d quad builders (`sub_8235B110` / `sub_8235B350`) pass a raw rect
  and verts pointer taken from registers; the original quad builder reads the
  rect unconditionally.
- `CurrentGuestLanguage()` dereferences the language-table record with no
  sanity check on the `records` pointer.
- `AddItem()` reads the menu at offset 20 without checking the menu pointer.

These are now guarded (see below).

## What changed (host-side)

- `src/core/fable2_fit_window_ui.h` — the quad builders and `SqueezeQuad()`.
  New `QuadReadable(address, bytes)` helper: resolves the heap through
  `memory->LookupHeap()`, then requires `QueryRangeAccess() != kNoAccess`.
  Both hooks and `SqueezeQuad()` skip the whole quad when the rect or the
  verts are not readable. `QuadWritable()` requires read AND write access, so
  the cosmetic 16:9 squeeze is only applied to a fully writable quad.
- `src/menu/guest_language.h` — `CurrentGuestLanguage()` requires
  `records >= 0x10000` and a non-empty, sane count/selected before
  dereferencing the record.
- `src/menu/main_menu.cpp` — `FrontMenu_Populate()` bails when the menu pointer
  is missing or not in guest memory; `FindChosenItem()` returns nullptr for a
  tiny event pointer.

## NOT fixed (guest-side)

The crash persists after the guards. The faulting instruction is in the game's
own compiled code (the deterministic crash address `fable_2.exe+0x208e9df`, a
`movzbl` byte-read with pattern `(%r8,%rdx)` where `rdx = base + (0 + 0x21)`),
in the same log flow. It is a guest-side fault in the language re-init path
(`sub_823746F0` / `sub_82373240` / `sub_823735B0` / `sub_823753F0`), which reads
the language records after the `lang.ini` load attempts fail. The host guards
above do not touch it, and the missing `lang.ini` files are a data issue that
the launch path tolerates but this path apparently does not.

The game cannot be reproduced headless in this environment, so the guest-side
fix is unverified: a host hook is needed to tolerate or bypass the broken
record load.

## Status

Open — the host-side guards are in place and verified by build + pytest, but
the crash still reproduces. Next steps:

- identify the exact guest function at the faulting address (the debug symbols
  are not loadable by the available symbolizers),
- find the `lang.ini` record it reads (probably in the record-population path of
  the re-init),
- add a mid-asm or hot-function guard on the exact guest function.

## Verification

- Release build: `fable_2` succeeds.
- `python -m pytest -q`: 539 passed.
- In-game: NOT verified — the crash still reproduces.
