#pragma once

#include <cstdint>
#include <rex/ppc/context.h>

namespace fable2::collision {

// Each word contains layer, subgroup, excluded subgroup and system ID.
// Read the live filter on every cross-system test. Never cache a row.
template <typename Load, typename Store>
inline void CheckPair(PPCContext& ctx, Load load, Store store) {
  const uint32_t first = ctx.r5.u32;
  const uint32_t second = ctx.r6.u32;
  const uint32_t different = (first ^ second) >> 16;
  bool enabled;
  if (!different && (first >> 16)) {
    const auto excludes = [](uint32_t a, uint32_t b) {
      return ((a >> 10) & 31u) == ((b >> 5) & 31u);
    };
    enabled = !excludes(second, first) && !excludes(first, second);
    // The last guest comparison tests a nonnegative masked difference.
    ctx.cr6.compare<uint32_t>(enabled, 0, ctx.xer);
  } else {
    ctx.cr6.compare<uint32_t>(different, 0, ctx.xer);
    ctx.r9.u64 = 1;
    ctx.r10.u64 = second & 31u;
    ctx.r11.u64 = 52u + 4u * (first & 31u);
    const uint32_t row = load(ctx.r4.u32 + ctx.r11.u32);
    ctx.r10.u64 = uint32_t{1} << (second & 31u);
    enabled = (row & ctx.r10.u32) != 0;
  }
  ctx.r11.u64 = enabled;
  store(ctx.r3.u32, ctx.r11.u8);
}

}  // namespace fable2::collision
