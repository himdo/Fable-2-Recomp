// Hand-tuned override of LuaTable_FindString_82228570.
#include "fable_2_pch.h"
#include "string_lookup.h"

extern "C" void LuaTable_FindString_82228570(PPCContext& __restrict ctx, uint8_t* base) {
  REX_FUNC_PROLOGUE();
  fable2::lua::FindString(ctx, [base](uint32_t address) { return REX_LOAD_U32(address); });
}
