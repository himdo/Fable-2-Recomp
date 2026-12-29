#pragma once

#include <cstdint>
#include <rex/ppc/context.h>

#include <bit>

namespace fable2::lua {

template <typename Load, typename LoadWide, typename Store, typename StoreWide>
inline void FindInteger(PPCContext& ctx, Load load, LoadWide load64, Store store, StoreWide store64) {
  constexpr uint32_t kZero = 0x820994b4u;
  constexpr int32_t kDataPage = static_cast<int32_t>(0x820a0000u);
  constexpr int32_t kNil = static_cast<int32_t>(0x82099760u);
  const uint32_t table = ctx.r3.u32;
  const uint32_t key = ctx.r4.u32;

  ctx.r11.u64 = load(table + 32);
  ctx.r10.u64 = ctx.r4.u64 - 1;
  ctx.cr6.compare<uint32_t>(ctx.r10.u32, ctx.r11.u32, ctx.xer);
  if (ctx.cr6.lt) {
    // Scale in 32 bits before adding to the zero-extended base.
    ctx.r10.u64 = load(table + 16);
    ctx.r11.u64 = ctx.r10.u64 + (key << 3);
    ctx.r3.u64 = ctx.r11.u64 - 8;
    return;
  }

  // Numeric keys use guest float precision. Preserve the conversion slot
  // and floating-point state even when the lookup misses.
  const uint32_t slot = ctx.r1.u32 - 16;
  ctx.r11.s64 = ctx.r4.s32;
  ctx.r10.s64 = kDataPage;
  store64(slot, ctx.r11.u64);
  ctx.fpscr.disableFlushMode();
  ctx.f0.u64 = load64(slot);
  ctx.f0.f64 = static_cast<float>(static_cast<double>(ctx.f0.s64));
  ctx.f13.f64 = std::bit_cast<float>(load(kZero));
  store(slot, std::bit_cast<uint32_t>(static_cast<float>(ctx.f0.f64)));
  ctx.cr6.compare(ctx.f0.f64, ctx.f13.f64);
  if (ctx.cr6.eq) {
    ctx.r3.u64 = load(table + 20);
  } else {
    ctx.r9.u64 = load(table + 8);
    ctx.r11.u64 = load(slot);
    ctx.r9.u64 -= 1;
    ctx.r10.u64 = load(table + 20);
    // The odd divisor is never zero. Publish the quotient and signed
    // product as well as the bucket offset for callers inspecting scratch.
    ctx.r8.u64 = ctx.r9.u64 | 1;
    ctx.r7.u64 = ctx.r11.u32 / ctx.r8.u32;
    ctx.r6.s64 = int64_t{ctx.r7.s32} * ctx.r8.s32;
    const uint64_t bucket = ctx.r11.u64 - ctx.r6.u64;
    ctx.r9.u64 = uint32_t(bucket) * 4u;
    ctx.r5.u64 = bucket + ctx.r9.u64;
    ctx.r11.u64 = uint32_t(bucket) * 20u;
    ctx.r3.u64 = ctx.r10.u64 + ctx.r11.u64;
  }

  for (;;) {
    const uint32_t node = ctx.r3.u32;
    ctx.r11.u64 = load(node + 12);
    ctx.cr6.compare<int32_t>(ctx.r11.s32, 3, ctx.xer);
    if (ctx.cr6.eq) {
      ctx.f13.f64 = std::bit_cast<float>(load(node + 8));
      ctx.cr6.compare(ctx.f13.f64, ctx.f0.f64);
      if (ctx.cr6.eq) return;
    }
    ctx.r3.u64 = load(node + 16);
    ctx.cr6.compare<uint32_t>(ctx.r3.u32, 0, ctx.xer);
    if (ctx.cr6.eq) break;
  }
  ctx.r11.s64 = kDataPage;
  ctx.r3.s64 = kNil;
}

}  // namespace fable2::lua
