#pragma once

#include <cstdint>

#include <rex/ppc/context.h>

namespace fable2::lua {

// LuaTable_FindString_82228570. The guest first follows every link just to
// prefetch the nodes. The recompiler emits no host instruction for dcbt.
// Keep the search itself, including the order of loads and the register
// values visible to the caller. Load takes a guest address and returns a
// big-endian word converted to host order.
template <typename Load>
inline void FindString(PPCContext& ctx, Load load) {
  constexpr uint32_t kStringTag = 4;
  const uint32_t table = ctx.r3.u32;
  const uint32_t key = ctx.r4.u32;
  const uint32_t count = load(table + 8);
  const uint32_t hash = load(key + 8);
  ctx.r8.s64 = int64_t(count) - 1;
  ctx.r10.u64 = load(table + 20);

  // A node is five words. Each guest shift truncates to 32 bits before
  // the following 64-bit addition.
  const uint32_t index = hash & ctx.r8.u32;
  ctx.r9.u64 = index << 2;
  ctx.r7.u64 = index + ctx.r9.u64;
  ctx.r3.u64 = ctx.r10.u64 + (ctx.r7.u32 << 2);

  for (;;) {
    const uint32_t node = ctx.r3.u32;
    if (load(node + 12) == kStringTag && load(node + 8) == key) {
      ctx.r11.u64 = key;
      ctx.cr6.compare<uint32_t>(key, key, ctx.xer);
      return;
    }
    ctx.r3.u64 = load(node + 16);
    if (!ctx.r3.u32) {
      // The last comparison was the null link, before loading the fixed
      // nil object. Preserve the sign-extended high half in r11 too.
      ctx.cr6.compare<uint32_t>(0, 0, ctx.xer);
      ctx.r11.s64 = -0x7DF60000;
      ctx.r3.s64 = ctx.r11.s64 - 0x68A0;
      return;
    }
  }
}

}  // namespace fable2::lua
