// Hand-tuned override
//
// Options that change one check in a game script. This wraps Lua's loader of compiled functions and
// edits the function it returns, in memory only: game files and saves aren't touched, and a function
// is found by what it does, not by its position. Nothing happens while the options are off.
//   - [patches] quest_romance_gender_swap (src/core/quest_romance.h): turns the gender check of the
//     quest "Till Death Do Us Part" around. The quest keeps the outcome once it has been accepted.
//   - [patches] family_protection (FamilyProtection.cpp): villager clean-ups spare the hero's family.
//   - [patches] same_sex_children (src/core/same_sex_children.h): no gender check before a child,
//     and the bed's menu offers "protected" to a female couple too.
#include "fable_2_pch.h"

#include <cstring>

#include <rex/logging/log_category.h>
#include <rex/ppc/context.h>

#include "fable2_config.h"
#include "family_protection_patch.h"
#include "hotfunc/guest_entity.h"
#include "quest_romance.h"
#include "same_sex_children.h"

extern "C" void __imp__LuaUndump_LoadFunction_82A36D00(PPCContext& ctx, uint8_t* base);

namespace {

namespace qr = fable2::questromance;
namespace ssc = fable2::samesexchildren;
using namespace fable2::guest;

// A compiled Lua function (Proto), as LuaUndump_LoadFunction_82A36D00 fills it in.
constexpr uint32_t kProtoConstants = 8;       // 8-byte values: the value, then its type
constexpr uint32_t kProtoCode = 12;
constexpr uint32_t kProtoConstantCount = 40;
constexpr uint32_t kProtoCodeCount = 44;
constexpr uint32_t kTypeString = 4;
constexpr uint32_t kStringLength = 12;        // a Lua string: length, then its text
constexpr uint32_t kStringText = 16;

void PatchFunction(uint32_t proto, bool swap_quest, bool same_sex_children) {
  const uint32_t code = U32(proto + kProtoCode), code_count = U32(proto + kProtoCodeCount);
  const uint32_t constants = U32(proto + kProtoConstants);
  const uint32_t constant_count = U32(proto + kProtoConstantCount);
  if (!Ptr(code) || !Ptr(constants)) return;

  const auto instruction = [&](uint32_t n) { return U32(code + 4 * n); };
  const auto is_constant = [&](uint32_t n, const char* text) {
    if (n >= constant_count || U32(constants + 8 * n + 4) != kTypeString) return false;
    const uint32_t string = U32(constants + 8 * n);
    const size_t length = std::strlen(text);
    return Ptr(string) && U32(string + kStringLength) == length &&
           std::memcmp(Mem(string + kStringText), text, length) == 0;
  };
  // Whether the function mentions this, which rules nearly all of them out at once.
  const auto uses = [&](const char* text) {
    for (uint32_t n = 0; n < constant_count; ++n)
      if (is_constant(n, text)) return true;
    return false;
  };

  // Only this quest has the ghost's layer.
  if (swap_quest && uses("QO240_VictorLayer")) {
    if (const auto check = qr::FindGenderCheck(code_count, instruction, is_constant)) {
      W32(code + 4 * *check, qr::FlipComparison(instruction(*check)));
      REXLOG_INFO("[quest_romance] Till Death Do Us Part: versions swapped");
    }
  }
  if (same_sex_children && uses("CanHaveChildWithThisEntityOnThisLevel")) {
    if (const auto check = ssc::FindBirthCheck(code_count, instruction, is_constant)) {
      W32(code + 4 * *check, ssc::NoJump(instruction(*check)));
      REXLOG_INFO("[same_sex_children] same-sex couples can have children");
    }
  }
  if (same_sex_children && uses("ObjectInventoryCondom")) {
    if (const auto check = ssc::FindProtectionCheck(code_count, instruction, is_constant)) {
      W32(code + 4 * *check, ssc::Allow(instruction(*check)));
      REXLOG_INFO("[same_sex_children] female couples can choose protection");
    }
  }
}

}  // namespace

// r3 = the load state, r4 = the source name. Returns the new function, after the functions inside it.
extern "C" void LuaUndump_LoadFunction_82A36D00(PPCContext& __restrict ctx, uint8_t* base) {
  const uint32_t lua = U32(ctx.r3.u32);
  __imp__LuaUndump_LoadFunction_82A36D00(ctx, base);
  const auto& config = fable2::config::Get();
  const bool swap_quest = config.quest_romance_gender_swap;
  const bool same_sex_children = config.same_sex_children;
  if ((swap_quest || same_sex_children) && Ptr(ctx.r3.u32))
    PatchFunction(ctx.r3.u32, swap_quest, same_sex_children);
  if (config.family_protection && Ptr(ctx.r3.u32))
    fable2::familyprotection::PatchFunction(ctx, base, lua, ctx.r3.u32);
}
