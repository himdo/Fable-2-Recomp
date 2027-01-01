// Applies Family Protection (src/core/family_protection.h) to a script function that was just loaded.
#pragma once

#include <cstdint>

#include <rex/ppc/context.h>

namespace fable2::familyprotection {

// `proto` is the new function, `lua` the Lua state it was loaded with. Called by ScriptPatches.cpp on
// the loading thread; leaves the registers as they were.
void PatchFunction(PPCContext& ctx, uint8_t* base, uint32_t lua, uint32_t proto);

}  // namespace fable2::familyprotection
