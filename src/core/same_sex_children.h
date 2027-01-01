// Same Sex Children ([patches] Same_Sex_Children): a hero can have children with a spouse of the
// same gender (docs/feature/same_sex_children/).
//
// The game's scripts rule it out in two places, and nowhere else:
//
// 1. SexFunction.Begin, which decides whether there will be a child. It passes over a partner whose
//    gender equals the hero's before it asks PlayerFamily.CanHaveChildWithThisEntityOnThisLevel.
//    FindBirthCheck finds the jump taken for equal genders, and NoJump makes it go nowhere, so only
//    the second question counts (married, a home, no baby yet).
//
// 2. OnActionUseBed.Sex, which greys out "protected" in the bed's menu when everybody is female.
//    That was fine while no child could come of it. Now it would leave a female couple no way to
//    say no to one, so FindProtectionCheck finds the `false` that greys it out, and Allow makes it
//    `true`. The next check, whether the hero has a condom, still counts.
//
// No dependencies, so the native test (tests/native/test_same_sex_children.cpp) builds it on its
// own.
#pragma once

#include <cstdint>
#include <optional>

#include "lua_bytecode.h"

namespace fable2::samesexchildren {

using namespace fable2::lua;

inline constexpr uint32_t NoJump(uint32_t jmp) { return (jmp & 0x3FFF) | kJumpBias << 14; }
inline constexpr uint32_t Allow(uint32_t load_false) { return load_false | 1u << 23; }

// The JMP of check 1, if this function of `count` instructions has it exactly once.
template <typename Code, typename IsConstant>
std::optional<uint32_t> FindBirthCheck(uint32_t count, Code code, IsConstant is_constant) {
  const Reader at{code, is_constant};
  const auto gender = [&](uint32_t n) {  // Gender.Get(somebody)
    return at.Global(n, "Gender") && at.Field(n + 1, "Get") && at.Is(n + 2, kMove) &&
           at.Is(n + 3, kCall);
  };
  std::optional<uint32_t> found;
  for (uint32_t n = 0; n + 12 <= count; ++n) {
    if (!gender(n) || !gender(n + 4)) continue;
    // A = 1: the jump is taken when they are equal.
    if (!at.Is(n + 8, kEq) || A(code(n + 8)) != 1 || !at.Is(n + 9, kJmp)) continue;
    if (!at.Global(n + 10, "PlayerFamily")) continue;
    if (!at.Field(n + 11, "CanHaveChildWithThisEntityOnThisLevel")) continue;
    if (found) return std::nullopt;
    found = n + 9;
  }
  return found;
}

// The LOADBOOL false of check 2, if this function of `count` instructions has it exactly once.
template <typename Code, typename IsConstant>
std::optional<uint32_t> FindProtectionCheck(uint32_t count, Code code, IsConstant is_constant) {
  const Reader at{code, is_constant};
  std::optional<uint32_t> found;
  for (uint32_t n = 0; n + 8 <= count; ++n) {
    const uint32_t before = code(n), off = code(n + 3);
    if (!at.Is(n, kLoadBool) || B(before) != 1) continue;
    if (!at.Is(n + 1, kTest) || !at.Is(n + 2, kJmp) || Bx(code(n + 2)) != kJumpBias + 1) continue;
    if (!at.Is(n + 3, kLoadBool) || B(off) != 0 || C(off) != 0 || A(off) != A(before)) continue;
    if (!at.Global(n + 4, "Inventory") || !at.Field(n + 5, "GetNumberOfItemsOfType")) continue;
    if (!at.Is(n + 6, kMove) || !at.Is(n + 7, kLoadK)) continue;
    if (!is_constant(Bx(code(n + 7)), "ObjectInventoryCondom")) continue;
    if (found) return std::nullopt;
    found = n + 3;
  }
  return found;
}

}  // namespace fable2::samesexchildren
