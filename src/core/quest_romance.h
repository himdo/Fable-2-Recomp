// Quest Romance Gender Swap ([patches] Quest_Romance_Gender_Swap): "Till Death Do Us Part" gives
// the hero the other gender's version of the quest (docs/feature/quest_romance_gender_swap/).
//
// The quest (QO240_HauntedShore) has two versions. A male hero meets Victor's ghost and is sent to
// the female Alex, a female hero meets Victoria's ghost and is sent to the male Alex. Its script
// asks for the hero's gender in one place, where it compares it with EG_MALE and keeps the answer in
// the quest's PlayerIsMale. Everything after that goes by PlayerIsMale. FindGenderCheck finds the
// comparison in the compiled function, and FlipComparison turns "equal" into "not equal".
//
// No dependencies, so the native test (tests/native/test_quest_romance.cpp) builds it on its own.
#pragma once

#include <cstdint>
#include <optional>

#include "lua_bytecode.h"

namespace fable2::questromance {

using namespace fable2::lua;

// EQ's A says which outcome takes the jump after it, so flipping it negates the comparison.
inline constexpr uint32_t FlipComparison(uint32_t eq) { return eq ^ (1u << 6); }

// The EQ of the check above, if this function of `count` instructions has it exactly once.
template <typename Code, typename IsConstant>
std::optional<uint32_t> FindGenderCheck(uint32_t count, Code code, IsConstant is_constant) {
  const Reader at{code, is_constant};
  std::optional<uint32_t> found;
  for (uint32_t n = 0; n + 10 <= count; ++n) {
    if (!at.Global(n, "Gender") || !at.Field(n + 1, "Get")) continue;
    if (!at.Global(n + 2, "QuestManager") || !at.Field(n + 3, "HeroEntity")) continue;
    if (!at.Is(n + 4, kCall)) continue;
    if (!at.Global(n + 5, "EGender") || !at.Field(n + 6, "EG_MALE")) continue;
    if (!at.Is(n + 7, kEq) || !at.Is(n + 8, kJmp)) continue;
    const uint32_t set = code(n + 9);
    if (Opcode(set) != kSetTable || B(set) < 256) continue;
    if (!is_constant(B(set) - 256, "PlayerIsMale")) continue;
    if (found) return std::nullopt;
    found = n + 7;
  }
  return found;
}

// The two Alexes: their rows in the game's database (data/Globals/globals.gdb), which an entity
// keeps at +28.
inline constexpr uint32_t kAlexFemale = 0xB9B3BA2B;  // QO240_AlexFemale
inline constexpr uint32_t kAlexMale = 0x21A47989;    // QO240_AlexMale
inline constexpr bool IsAlex(uint32_t row) { return row == kAlexFemale || row == kAlexMale; }

// EGenderPreference, from the game's scripts.
enum Preference : uint32_t { kOppositeSex = 0, kSameSex = 1, kEitherSex = 2, kAsexual = 3 };

// Both Alexes only like the opposite sex, so the swapped one would never fall for the hero. True
// when that is the only thing in the way.
inline constexpr bool NeedsSameSex(uint32_t row, uint32_t preference, uint32_t alex_gender,
                                   uint32_t hero_gender) {
  return IsAlex(row) && preference == kOppositeSex && alex_gender == hero_gender;
}

}  // namespace fable2::questromance
