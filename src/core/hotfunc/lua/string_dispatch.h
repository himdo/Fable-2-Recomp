#pragma once

#include "string_lookup.h"

namespace fable2::lua {

// A read from a table without a metatable cannot invoke __index. Restrict
// the shortcut to that case and to interned strings. The caller has not
// changed the guest state if this returns false.
template <class Load>
inline bool PlainStringRead(uint32_t object, uint32_t key, Load load) {
  return load(object + 4) == 5 && load(key + 4) == 4 &&
         load(load(object) + 12) == 0;
}

// Both the caller and the dispatch helper have a guest stack frame. Leave
// the same spill slots behind even though the host inlines the lookup.
template <class Load, class Store, class Store64>
inline void ReadString(PPCContext& ctx, Load load, Store store, Store64 store64) {
  const uint32_t sp = ctx.r1.u32 - 160;
  const uint32_t table = load(ctx.r4.u32);
  const uint32_t dst = ctx.r6.u32;
  store(sp, ctx.r1.u32);
  store(sp - 8, 0x8222871Cu);
  store64(sp - 16, table);
  store(sp - 112, sp);
  ctx.r3.u64 = table;
  ctx.r4.u64 = load(ctx.r5.u32);
  FindString(ctx, load);

  // The nil branch also loads the metatable pointer into r3 and compares it.
  const uint32_t node = ctx.r3.u32;
  const uint32_t tag = load(node + 4);
  ctx.cr6.compare<int32_t>(static_cast<int32_t>(tag), 0, ctx.xer);
  if (!tag) {
    ctx.r3.u64 = load(table + 12);
    ctx.cr6.compare<uint32_t>(ctx.r3.u32, 0, ctx.xer);
  }
  // The destination may alias a source word. Keep the two loads separated.
  ctx.r11.u64 = load(node);
  store(dst, ctx.r11.u32);
  ctx.r10.u64 = load(node + 4);
  store(dst + 4, ctx.r10.u32);
}

}  // namespace fable2::lua
