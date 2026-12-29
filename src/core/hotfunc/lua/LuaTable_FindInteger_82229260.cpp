#include "fable_2_pch.h"
#include "fable2_config.h"
#include "integer_lookup.h"

// Use the generated entry when scratch registers or flags are local.
#if !defined(REX_CONFIG_CR_AS_LOCAL) && !defined(REX_CONFIG_XER_AS_LOCAL) && \
    !defined(REX_CONFIG_NON_ARGUMENT_AS_LOCAL)
extern "C" void __imp__LuaTable_FindInteger_82229260(PPCContext& ctx, uint8_t* base);

extern "C" void LuaTable_FindInteger_82229260(PPCContext& __restrict ctx, uint8_t* base) {
  if (!fable2::config::Get().native_integer_lookup) {
    __imp__LuaTable_FindInteger_82229260(ctx, base);
    return;
  }
  REX_FUNC_PROLOGUE();
  fable2::lua::FindInteger(ctx,
      [base](uint32_t address) { return REX_LOAD_U32(address); },
      [base](uint32_t address) { return REX_LOAD_U64(address); },
      [base](uint32_t address, uint32_t word) { REX_STORE_U32(address, word); },
      [base](uint32_t address, uint64_t value) { REX_STORE_U64(address, value); });
}
#endif
