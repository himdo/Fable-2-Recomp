// Hand-tuned override of LuaTable_GetValue_822286D0.
#include "fable_2_pch.h"

#include "../../fable2_config.h"
#include "string_dispatch.h"

extern "C" void __imp__LuaTable_GetValue_822286D0(PPCContext&, uint8_t*);
extern "C" void __savegprlr_23(PPCContext&, uint8_t*);
extern "C" void __restgprlr_23(PPCContext&, uint8_t*);

extern "C" void LuaTable_GetValue_822286D0(PPCContext& __restrict ctx, uint8_t* base) {
  REX_FUNC_PROLOGUE();
  const auto load = [base](uint32_t addr) { return REX_LOAD_U32(addr); };
  // A TValue in either callee frame must observe the original store order.
  const auto spills = [sp = ctx.r1.u32](uint32_t p) {
    return uint32_t(p - (sp - 279u)) < 279u;
  };
  if (!fable2::config::Get().native_string_dispatch ||
      spills(ctx.r4.u32) || spills(ctx.r5.u32) ||
      !fable2::lua::PlainStringRead(ctx.r4.u32, ctx.r5.u32, load)) {
    return __imp__LuaTable_GetValue_822286D0(ctx, base);
  }

  ctx.r12.u64 = ctx.lr;
  __savegprlr_23(ctx, base);
  fable2::lua::ReadString(
      ctx, load,
      [base](uint32_t addr, uint32_t value) { REX_STORE_U32(addr, value); },
      [base](uint32_t addr, uint64_t value) { REX_STORE_U64(addr, value); });
  __restgprlr_23(ctx, base);
}
