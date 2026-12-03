# Fix: menu re-entry after a save load crashed reading guest state

**Status:** OPEN — guest-side fix in place, not yet confirmed in-game · **Commits:** — · **Last checked against:** this branch

**Date:** 2026-12-01
**Symptom:** loading a save, going back to the main menu, then changing the locale crashes the game with:

```
Unhandled guest access violation: read of guest 0x00000021 (host 0x0000000200000021) on thread 0xF80000E4
```

The crash is deterministic: same instruction (`fable_2.exe+0x208e9df`, a `movzx` byte-read), same fault shape every run (the `[ui-layout]` main-menu dump, then the language `lang.ini` load attempts, then the crash within ~500 ms). It is not specific to the save-load path — the same fault occurs on launch.

## Root cause

The faulting instruction is in the game's own compiled code, in `Language_FindMatchingRecord_822F5BC8` (the language record search, called from the language re-init completion `Language_FinishSetup_823753F0`, itself called from the `lang.ini` loader in `sub_823735B0`, which `sub_82373240` calls once per locale). The function walks the language-record chain:

```
r10 = REX_LOAD_U32(r4 + 4)        // the child record
r11 = REX_LOAD_U32(r10 + 4)       // the child's offset 4
r9  = REX_LOAD_U8(r11 + 33)      // bytes at the offset — the faulting read
```

`data/language/` has no `lang.ini` files, so the record chain fails to populate and the child record's offset 4 is NULL. The byte read at `0x21` then faults on the protected zero page and the game crashes.

The host-side guards (below) cannot fix this: the fault happens inside the guest function, not in a host hook.

## What changed (guest-side)

- `src/core/hotfunc/subsystems/Language_FindMatchingRecord_822F5BC8.cpp` — a strong hot-function override of `Language_FindMatchingRecord_822F5BC8`. It walks the same chain with identical reads and writes, but guards the record links: a NULL/unreadable link (or a chain broken mid-walk) returns the language object as the match — the same result shape the caller (`Language_FinishSetup_823753F0`) accepts without trapping, which is what it does when the chain finds no match. The re-init completes with the language setup skipped instead of faulting. Happy path is a faithful 1:1 port of the guest function (same reads, writes, control flow and frame layout); `__imp__Language_FindMatchingRecord_822F5BC8` remains the original.

## What changed (host-side, kept)

- `src/core/fable2_fit_window_ui.h` — the quad builders and `SqueezeQuad()`. `QuadReadable(address, bytes)` rejects rect/verts pointers that are null, below the heap floor (`0x10000`), or not accessible; both hooks and `SqueezeQuad()` skip the whole quad when the pointers are unreadable.
- `src/menu/guest_language.h` — `CurrentGuestLanguage()` requires `records >= 0x10000` and a non-empty, sane count/selected before dereferencing the record.
- `src/menu/main_menu.cpp` — `FrontMenu_Populate()` bails when the menu pointer is missing or not in guest memory; `FindChosenItem()` returns nullptr for a tiny event pointer.

## NOT fixed (data-side)

`data/language/` contains no `lang.ini` files for any locale (cs-cz, en-uk, hu-hu, ko-kr, pl-pl, sk-sk, zh-cht all absent), so the language re-init cannot load records. The override tolerates that by skipping the record setup — the game continues and the locale change has no visible effect — but the intended behavior is that the game loads the correct language. Supplying the missing `lang.ini` files (or installing the language data pack) is the real fix, and it is out of scope for this repo.

## Verification

- Release build: `fable_2` succeeds.
- `python -m pytest -q`: 539 passed, 1 skipped, 15 xfailed.
- Manifest: `tools/check_manifest_names.py --base origin/master` — clean (two new entries: `Language_FinishSetup_823753F0`, `Language_MatchRecord_82375D40`).
- In-game: NOT verified — the crash should no longer reproduce, but the full locale-change flow was not run here (the game needs a display/GPU to launch).
