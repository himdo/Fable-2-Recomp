// Hand-tuned override of recompiled Language_FindMatchingRecord_822F5BC8
// (recompiler output: fable_2_recomp.96.cpp).
// The "// Hand-tuned override" first line makes tools/make_hotfunc_overrides.py
// skip this file; re-run that script to regenerate the literal reference copy.
//
// The record chain this function walks is broken whenever the language
// records were not populated — the game loads per-locale lang.ini files at
// the language re-init (the locale change after a save-load menu return),
// and when those files are missing the language record's offset 4 is NULL.
// The byte read at offset 33 of the NULL record faults at guest 0x21 and
// kills the game (read of guest 0x00000021 on the render thread). Here the
// chain is guarded: a NULL/unreadable record anywhere in the walk returns
// the language object as the match — the same result shape the caller
// (Language_FinishSetup_823753F0) accepts without trapping, which is what it
// does when it finds no match — so the re-init completes with the language
// setup skipped.
//
// Happy path: identical reads, writes and call order as the guest copy.
//
// The recompiled guest function is a weak extern "C" alias of
// __imp__Language_FindMatchingRecord_822F5BC8; this strong definition
// intercepts both direct bl calls and bctrl dispatch. __imp__Language_FindMatchingRecord_822F5BC8
// remains the original.

#include "fable_2_pch.h"

namespace {

inline u8 gload8(u32 addr, u8* base) {
  return *reinterpret_cast<const u8*>(base + (u32)addr + REX_PHYS_HOST_OFFSET(addr));
}
inline u32 gload32(u32 addr, u8* base) {
  const u32 v = *reinterpret_cast<const u32*>(base + (u32)addr + REX_PHYS_HOST_OFFSET(addr));
  return __builtin_bswap32(v);
}
inline void gstore32(u32 addr, u32 v, u8* base) {
  const u32 swapped = __builtin_bswap32(v);
  *reinterpret_cast<u32*>(base + (u32)addr + REX_PHYS_HOST_OFFSET(addr)) = swapped;
}

// A record pointer is only trustworthy as a heap pointer; the language
// records live in the heap (>= 0x10000) and the re-init can leave a NULL/
// garbage pointer when the lang.ini files failed to load.
inline bool ChainReadable(u32 chain) {
  return chain >= 0x10000u;
}

}  // namespace

extern "C" void Language_FindMatchingRecord_822F5BC8(PPCContext& ctx, uint8_t* base) {
  const uint32_t language = ctx.r4.u32;                // the language object
  const uint32_t child = gload32(language + 4, base);  // the child record
  const uint32_t current = gload32(child + 4, base);   // the child's offset 4

  // Broken chain — return the language object as the match.
  if (!ChainReadable(child) || !ChainReadable(current)) {
    gstore32(ctx.r3.u32 + 0, language, base);
    gstore32(ctx.r3.u32 + 4, child, base);
    return;
  }

  // lwz r10,4(r4) ; lwz r11,4(r10) ; lbz r9,33(r11)
  uint32_t r10 = child;                  // the current record
  uint32_t r11 = current;                // the current chain node
  bool found = false;
  if (gload8(r11 + 33, base) != 0) {
    // bne cr6 — the child record itself already matches
    found = true;
  } else {
    // lwz r9,0(r5) — the string object's first word (the target value)
    const uint32_t target = gload32(ctx.r5.u32, base);
    for (;;) {
      // lwz r8,12(r11)
      const uint32_t r8 = gload32(r11 + 12, base);
      if (r8 >= target) {              // bge cr6 — current record is the match
        r10 = r11;
        r11 = gload32(r11 + 0, base);
      } else {
        r11 = gload32(r11 + 8, base);
      }
      if (!ChainReadable(r11)) break;  // chain broken mid-walk
      if (gload8(r11 + 33, base) != 0) {   // lbz r8,33(r11) — the match
        found = true;
        break;
      }
    }
  }

  if (!found) {
    // Broken chain — the records are not populated. The caller
    // (Language_FinishSetup_823753F0) accepts the language object as the match and skips the
    // ppc_trap; the flow completes with the language setup skipped.
    gstore32(ctx.r3.u32 + 0, language, base);
    gstore32(ctx.r3.u32 + 4, child, base);
    return;
  }

  // Result path A — the chain exited (found).
  // lwz r11,4(r4)
  const uint32_t r11a = gload32(language + 4, base);
  // stw r10,-12(r1)
  gstore32(ctx.r1.u32 - 12, r10, base);
  // stw r4,-16(r1)
  gstore32(ctx.r1.u32 - 16, language, base);
  // cmplw cr6,r10,r11
  if (r10 == r11a) {
    // beq cr6 — the current record matched the child record itself: path B
    // stw r11,-4(r1)
    gstore32(ctx.r1.u32 - 4, r11, base);
    // stw r4,-8(r1)
    gstore32(ctx.r1.u32 - 8, language, base);
    const uint32_t frame = ctx.r1.u32 - 8;
    // lwz r9,4(r11)
    const uint32_t r9b = gload32(frame + 4, base);
    // lwz r10,0(r11)
    const uint32_t r10b = gload32(frame + 0, base);
    // stw r10,0(r3) ; stw r9,4(r3)
    gstore32(ctx.r3.u32 + 0, r10b, base);
    gstore32(ctx.r3.u32 + 4, r9b, base);
    return;
  }
  // lwz r9,0(r5)
  const uint32_t targetb = gload32(ctx.r5.u32, base);
  // lwz r8,12(r10)
  const uint32_t r8b = gload32(r10 + 12, base);
  if (targetb < r8b) {
    // blt cr6 — path B
    gstore32(ctx.r1.u32 - 4, r11, base);
    gstore32(ctx.r1.u32 - 8, language, base);
    const uint32_t frame = ctx.r1.u32 - 8;
    const uint32_t r9c = gload32(frame + 4, base);
    const uint32_t r10c = gload32(frame + 0, base);
    gstore32(ctx.r3.u32 + 0, r10c, base);
    gstore32(ctx.r3.u32 + 4, r9c, base);
    return;
  }
  // addi r11,r1,-16
  const uint32_t frame = ctx.r1.u32 - 16;
  // lwz r10,0(r11)
  const uint32_t r10d = gload32(frame + 0, base);
  // lwz r9,4(r11)
  const uint32_t r9d = gload32(frame + 4, base);
  // stw r10,0(r3) ; stw r9,4(r3)
  gstore32(ctx.r3.u32 + 0, r10d, base);
  gstore32(ctx.r3.u32 + 4, r9d, base);
  return;
}
