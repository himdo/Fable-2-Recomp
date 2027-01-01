// Hand-tuned override
//
// Quest Romance Gender Swap ([patches] quest_romance_gender_swap, src/core/quest_romance.h,
// docs/feature/quest_romance_gender_swap/technical.md). The version of the quest is swapped by
// hotfunc/lua/ScriptPatches.cpp. This is a wrapper of the check whether somebody could like the
// hero: with the setting on, the quest's Alex can, whatever their gender.
#include "fable_2_pch.h"

#include <rex/logging/log_category.h>
#include <rex/ppc/context.h>

#include "fable2_config.h"
#include "hotfunc/guest_entity.h"
#include "quest_romance.h"

extern "C" void __imp__LuaOpinionReaction_DoesPlayerFitGenderPreference_8226B098(PPCContext& ctx,
                                                                                 uint8_t* base);

namespace {

namespace qr = fable2::questromance;
using namespace fable2::guest;

bool Enabled() { return fable2::config::Get().quest_romance_gender_swap; }

// The gender component: EGender at +12, as LuaOpinionReaction_DoesPlayerFitGenderPreference_8226B098
// reads it from the hero and from the other person.
constexpr uint32_t kGenderComponent = 12;
constexpr uint32_t kGenderValue = 12;

// The opinion component: its entity at +4, EGenderPreference at +512, and at +516 a byte that
// LuaOpinionReaction_SetGenderPreference_82755E98 sets along with it.
constexpr uint32_t kOpinionEntity = 4;
constexpr uint32_t kOpinionPreference = 512;
constexpr uint32_t kOpinionPreferenceSet = 516;

constexpr uint32_t kEntityRow = 28;  // the row in globals.gdb it was made from

uint32_t GenderOf(uint32_t entity) {
  const uint32_t gender = FindComponent(entity, kGenderComponent);
  return Ptr(gender) ? U32(gender + kGenderValue) : 0;
}

}  // namespace

// r3 = a person's opinion component. Returns whether the hero's gender is one they like.
extern "C" void LuaOpinionReaction_DoesPlayerFitGenderPreference_8226B098(
    PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t opinion = ctx.r3.u64, lr = ctx.lr;
  __imp__LuaOpinionReaction_DoesPlayerFitGenderPreference_8226B098(ctx, base);
  if ((ctx.r3.u32 & 0xFF) != 0 || !Enabled()) return;

  const uint32_t component = static_cast<uint32_t>(opinion);
  const uint32_t entity = U32(component + kOpinionEntity);
  if (!Ptr(entity) || !qr::IsAlex(U32(entity + kEntityRow))) return;
  const uint32_t alex = GenderOf(entity), hero = GenderOf(Player1Entity());
  if (alex == 0 || !qr::NeedsSameSex(U32(entity + kEntityRow), U32(component + kOpinionPreference),
                                     alex, hero))
    return;
  W32(component + kOpinionPreference, qr::kSameSex);
  *Mem(component + kOpinionPreferenceSet) = 1;
  REXLOG_INFO("[quest_romance] Alex can like the hero now");
  ctx.r3.u64 = opinion;
  ctx.lr = lr;
  __imp__LuaOpinionReaction_DoesPlayerFitGenderPreference_8226B098(ctx, base);
}
