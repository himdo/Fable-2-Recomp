// Native memcpy / memmove / memset for the game's CRT memory routines.
//
// These SDK-runtime routines are called from thousands of sites (memcpy
// 0x82CA2C60: ~1300 direct callers, memset 0x82CA3190: ~670) during loading
// and every frame. Recompiled, they copy 1-4 bytes per guest instruction;
// here they become one host memcpy/memset/memmove on guest RAM.
//
//   0x82CA2C60 MemCpy_SdkRuntime   memcpy(r3 dst, r4 src, r5 n) -> r3 = dst.
//                                  Saves dst with `std r3,-8(r1)` (done here too).
//   0x82CA30E8 MemCpy_Aligned      same copy, r3 left = dst, no stack write.
//   0x82CAA2E0 MemMove_SdkRuntime  memmove(r3 dst, r4 src, r5 n) -> r3 = dst.
//   0x82CA3190 MemSet_SdkRuntime   memset(r3 dst, r4 value, r5 n) -> r3 = dst.
//
// Fidelity: a call runs the original code unless the native copy gives the
// same guest memory:
//   - Every range must be one contiguous host block (inside one guest view,
//     no MMIO, no wrap), and the source and destination must not be two
//     views of the same bytes (the 0x8/0x9 XEX views, the 0xA/0xC/0xE
//     physical views). See guest_memory_views.h.
//   - memcpy's destination must not cover its own `std r3,-8(r1)` slot, so
//     the slot still holds dst when the copy is done.
//   - The guest memcpy copies forward, so an overlapping memcpy has a defined
//     (if odd) result. It runs the original code, unless [perf]
//     native_overlapping_copy is on: then a copy with dst below src is a host
//     memmove (OverlapCopyNatively below).
//   - memmove with dst below src (signed, like the guest's cmpw) runs the
//     original, which tail-calls memcpy (the override above); so does one
//     whose length has bits set above the low 32.
//   - The guest memset fills the middle with a word built from r4 by two
//     rlwimi; if the caller passed garbage above the low byte that word is
//     not a byte repeat, so those calls run the original code too.
// As before, the volatile registers the guest loops leave behind (r4-r12,
// ctr, cr0/cr1/cr6/cr7, XER[CA]) are not reproduced; callers don't read them
// after a call.
//
// The view, alias and overlapping-copy handling is adapted from NSA88's #301
// (docs/feature/native_memory_refcount/).
#include "fable_2_pch.h"

#include <cstring>

#include "fable2_config.h"
#include "guest_memory_views.h"

extern "C" void __imp__MemCpy_SdkRuntime_82CA2C60(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__MemCpy_Aligned_82CA30E8(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__MemMove_SdkRuntime_82CAA2E0(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__MemSet_SdkRuntime_82CA3190(PPCContext& ctx, uint8_t* base);

namespace {

namespace views = fable2::hotfunc::memory;

// The 32-bit fill word the guest memset builds from r4.
inline uint32_t FillWord(uint32_t v) {
  v = (v & ~0x0000FF00u) | ((v << 8) & 0x0000FF00u);
  v = (v & ~0xFFFF0000u) | ((v << 16) & 0xFFFF0000u);
  return v;
}

// [perf] native_overlapping_copy, read once. The config is loaded in
// OnPostInitLogging, before any guest code runs; caching it keeps this a
// plain load on the guest thread.
bool NativeOverlappingCopyEnabled() {
  static const bool enabled = fable2::config::Get().native_overlapping_copy;
  return enabled;
}

// Whether memcpy may do this overlapping copy as a host memmove. The guest
// copies forward: with dst below src, each source byte is read before the
// copy writes over it, which is what memmove gives. That only holds if the
// copy loop doesn't clear a destination cache line (dcbz) before it has read
// the source bytes in it, which is why this is behind a setting until the
// generated body is checked (docs/feature/native_memory_refcount/technical.md).
// The other limits are the ones #301 used: not into the first 4 KB, at least
// 64 bytes, and not a short copy whose distance is a multiple of 8 (the
// generated code already does that one quickly).
bool OverlapCopyNatively(uint32_t d, uint32_t s, uint32_t n) {
  if (!NativeOverlappingCopyEnabled()) return false;
  return d < s && d >= 4096 && n >= 64 && !(n < 128 && ((s - d) & 7) == 0);
}

}  // namespace

extern "C" void MemCpy_SdkRuntime_82CA2C60(PPCContext& __restrict ctx, uint8_t* base) {
  const uint32_t d = ctx.r3.u32, s = ctx.r4.u32, n = ctx.r5.u32;
  const uint32_t spill = ctx.r1.u32 - 8;
  const bool overlap = views::Overlap(d, s, n);
  if (!views::FlatAndUnaliased(d, s, n) || views::Intersect(spill, 8, d, n) ||
      (overlap && !OverlapCopyNatively(d, s, n))) [[unlikely]] {
    __imp__MemCpy_SdkRuntime_82CA2C60(ctx, base);  // stores the spill itself
    return;
  }
  REX_STORE_U64(spill, ctx.r3.u64);  // std r3,-8(r1)
  if (overlap) [[unlikely]] {
    std::memmove(REX_RAW_ADDR(d), REX_RAW_ADDR(s), n);
  } else {
    std::memcpy(REX_RAW_ADDR(d), REX_RAW_ADDR(s), n);
  }
  // r3 stays = dst, as in the guest routine.
}

extern "C" void MemCpy_Aligned_82CA30E8(PPCContext& __restrict ctx, uint8_t* base) {
  const uint32_t d = ctx.r3.u32, s = ctx.r4.u32, n = ctx.r5.u32;
  if (views::Overlap(d, s, n) || !views::FlatAndUnaliased(d, s, n)) {
    __imp__MemCpy_Aligned_82CA30E8(ctx, base);
    return;
  }
  std::memcpy(REX_RAW_ADDR(d), REX_RAW_ADDR(s), n);  // r3 stays = dst
}

extern "C" void MemMove_SdkRuntime_82CAA2E0(PPCContext& __restrict ctx, uint8_t* base) {
  const uint32_t d = ctx.r3.u32, s = ctx.r4.u32, n = ctx.r5.u32;
  // dst < src (signed, like the guest's cmpw) tail-calls memcpy, which the
  // override above already handles - keep that path exactly.
  if (static_cast<int32_t>(d) < static_cast<int32_t>(s) || ctx.r5.u64 != n ||
      !views::FlatAndUnaliased(d, s, n)) {
    __imp__MemMove_SdkRuntime_82CAA2E0(ctx, base);
    return;
  }
  std::memmove(REX_RAW_ADDR(d), REX_RAW_ADDR(s), n);
  ctx.r3.u64 = d;
}

extern "C" void MemSet_SdkRuntime_82CA3190(PPCContext& __restrict ctx, uint8_t* base) {
  const uint32_t d = ctx.r3.u32, n = ctx.r5.u32;
  const uint32_t word = FillWord(ctx.r4.u32);
  const uint8_t byte = static_cast<uint8_t>(word);
  if (word != byte * 0x01010101u || !views::WithinOneView(d, n)) {
    __imp__MemSet_SdkRuntime_82CA3190(ctx, base);
    return;
  }
  std::memset(REX_RAW_ADDR(d), byte, n);
}
