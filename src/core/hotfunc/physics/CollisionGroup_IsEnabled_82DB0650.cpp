// Hand-tuned override of CollisionGroup_IsEnabled_82DB0650.
#include "fable_2_pch.h"
#include "fable2_config.h"
#include "collision_filter.h"

// Use the generated entry when scratch registers or flags are local.
#if !defined(REX_CONFIG_CR_AS_LOCAL) && !defined(REX_CONFIG_XER_AS_LOCAL) && \
    !defined(REX_CONFIG_NON_ARGUMENT_AS_LOCAL)
extern "C" void __imp__CollisionGroup_IsEnabled_82DB0650(PPCContext& ctx, uint8_t* base);

extern "C" void CollisionGroup_IsEnabled_82DB0650(PPCContext& __restrict ctx, uint8_t* base) {
  if (!fable2::config::Get().native_collision_filter) {
    __imp__CollisionGroup_IsEnabled_82DB0650(ctx, base);
    return;
  }
  REX_FUNC_PROLOGUE();
  fable2::collision::CheckPair(ctx,
      [base](uint32_t address) { return REX_LOAD_U32(address); },
      [base](uint32_t address, uint8_t value) { REX_STORE_U8(address, value); });
}
#endif
