// Family Protection ([patches] family_protection): the game's scripts can't delete or kill the hero's
// family by mistake (docs/fix/family_protection/).
//
// 1. Quests switch off a region's prostitutes, coach drivers or travellers while they need it empty.
//    The villagers of that job are deleted, at once or the next time the region loads, and nobody asks
//    whether one of them is the hero's spouse or child:
//
//      for i, villager in pairs(villagers) do
//        if Villager.GetOccupation(villager) == EJobType.JOB_WHORE ... then
//          villager:Destroy()
//
//    FindCleanupLoops finds those loops, and each turn of the loop then starts with
//
//      if PlayerFamily.IsFamilyMember(GetPlayerHero(), villager) then (next villager)
//
//    The clean-ups of only guards and sheriffs, or only ship captains, stay as they are: the game never
//    lets the hero marry one of those.
//
// 2. "Till Death Do Us Part" (QO240_HauntedShore) keeps Alex from dying and instead kills them once
//    they are below 20% of their health, whoever did it: the ending where the hero killed Alex. It
//    still does that after the wedding, until the quest is over:
//
//      AlexPerson and AlexPerson:IsAlive() and
//        Health.Get(AlexPerson) < self.ParentQuest.InitialHealth * 0.2 or Gameflow.QO240_AlexSacrificed
//
//    FindAlexHealthCheck finds it, and the health then only counts if
//    PlayerFamily.IsMarriedTo(GetPlayerHero(), AlexPerson) is false. Before the wedding, and for
//    Alex's sacrifice at the Temple of Shadows, nothing changes.
//
// 3. The second monk quest (QC085_MonksQuest2) deletes every man in Oakfield who works as a monk. Its
//    Update function waits, so the loop there stays as it is; its filter FilterMonks gets the check
//    instead, and answers "no" for the hero's husband. QC080_MonksQuest has the same filter, and only
//    prints the names.
//
// None of these functions ever waits, so none is part of a script that a save has stopped halfway
// through: making one longer can't put such a script in the wrong place.
//
// No dependencies, so the native test (tests/native/test_family_protection.cpp) builds it on its own.
#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "lua_bytecode.h"

namespace fable2::familyprotection {

using namespace fable2::lua;

inline constexpr uint32_t kGetUpval = 4;
inline constexpr uint32_t kSelf = 11;
inline constexpr uint32_t kReturnOp = 30;
inline constexpr uint32_t kForLoop = 31;
inline constexpr uint32_t kForPrep = 32;
inline constexpr uint32_t kTForLoop = 33;
inline constexpr uint32_t kSetList = 34;

inline constexpr uint32_t Abc(uint32_t op, uint32_t a, uint32_t b, uint32_t c) {
  return op | a << 6 | c << 14 | b << 23;
}
inline constexpr uint32_t Abx(uint32_t op, uint32_t a, uint32_t bx) { return op | a << 6 | bx << 14; }

// Where a jump goes. Unsigned arithmetic wraps as needed for a jump backwards.
inline constexpr uint32_t JumpTarget(uint32_t at, uint32_t i) { return at + 1 + Bx(i) - kJumpBias; }
inline constexpr uint32_t JumpTo(uint32_t i, uint32_t at, uint32_t target) {
  return (i & 0x3FFF) | (target - at - 1 + kJumpBias) << 14;
}

// A question to ask before instruction `at`: PlayerFamily.<question>(GetPlayerHero(), person). If the
// answer is yes, carry on at `skip_to`.
struct Check {
  uint32_t at;
  uint32_t skip_to;
  uint32_t scratch;  // the first of three registers that are free here
  uint32_t person;   // a register, or an upvalue
  bool person_is_upvalue;
  const char* question;
  bool operator==(const Check&) const = default;
};
inline constexpr uint32_t kScratchRegisters = 3;
inline constexpr uint32_t kCheckLength = 8;

// Whether a function is one of the clean-ups that can delete somebody the hero can marry, by the names
// it uses: `uses(name)`. They are TurnOff{Transients,Whores,CoachDrivers}InLevel and
// AIManager.OnLevelLoad, which does it for every job.
template <typename Uses>
bool IsCleanup(Uses uses) {
  if (!uses("Destroy") || !uses("GetSearchResults") || !uses("AmbientPopulationManager")) return false;
  return uses("DisableAmbientPopulationInLevel") || uses("DisableWhoresInLevel") ||
         uses("DisableCoachDriversInLevel") || uses("AreWhoresDisabled");
}

// The loops over villagers that delete them, last one first.
template <typename Code, typename IsConstant>
std::vector<Check> FindCleanupLoops(uint32_t count, Code code, IsConstant is_constant) {
  const Reader at{code, is_constant};
  std::vector<Check> found;
  for (uint32_t end = count; end-- > 0;) {
    if (!at.Is(end, static_cast<Op>(kTForLoop)) || end + 1 >= count || !at.Is(end + 1, kJmp)) continue;
    const uint32_t body = JumpTarget(end + 1, code(end + 1));
    if (body >= end || C(code(end)) != 2) continue;
    const uint32_t villager = A(code(end)) + 4;  // after the three hidden ones and the index
    for (uint32_t n = body; n < end; ++n) {
      const uint32_t i = code(n);
      if (Opcode(i) != kSelf || B(i) != villager || C(i) < 256 || !is_constant(C(i) - 256, "Destroy"))
        continue;
      found.push_back({body, end, villager + 1, villager, false, "IsFamilyMember"});
      break;
    }
  }
  return found;
}

// The health part of the quest's check.
template <typename Code, typename IsConstant>
std::optional<Check> FindAlexHealthCheck(uint32_t count, Code code, IsConstant is_constant) {
  const Reader at{code, is_constant};
  std::optional<Check> found;
  for (uint32_t n = 1; n + 9 < count; ++n) {
    if (!at.Global(n, "Health") || !at.Field(n + 1, "Get")) continue;
    if (!at.Is(n + 2, static_cast<Op>(kGetUpval)) || !at.Is(n + 3, kCall)) continue;
    if (!at.Is(n + 4, static_cast<Op>(kGetUpval)) || !at.Field(n + 5, "ParentQuest")) continue;
    if (!at.Field(n + 6, "InitialHealth")) continue;
    if (!at.Is(n - 1, kJmp)) continue;  // not alive: on to the sacrifice
    if (found) return std::nullopt;
    found = Check{n,    JumpTarget(n - 1, code(n - 1)), A(code(n)), B(code(n + 2)),
                  true, "IsMarriedTo"};
  }
  return found;
}

// Whether a function is the monk quests' FilterMonks: a man, an adult, a monk.
template <typename Uses>
bool IsMonkFilter(uint32_t count, Uses uses) {
  return count <= 40 && uses("EG_MALE") && uses("EAGE_GROUP_ADULT") && uses("JOB_MONK") && uses("GetOccupation");
}

// Asks about the filter's villager (its first argument) before anything else, and skips to the
// filter's "return false".
template <typename Code, typename IsConstant>
std::optional<Check> FindMonkFilter(uint32_t count, Code code, IsConstant is_constant) {
  const Reader at{code, is_constant};
  if (count < 3 || !at.Global(0, "Gender")) return std::nullopt;
  for (uint32_t n = count - 1; n-- > 1;) {
    const uint32_t i = code(n), next = code(n + 1);
    if (Opcode(i) != kLoadBool || B(i) != 0 || C(i) != 0) continue;
    if (Opcode(next) != kReturnOp || A(next) != A(i) || B(next) != 2) continue;
    return Check{0, n, 1, 0, false, "IsFamilyMember"};
  }
  return std::nullopt;
}

// The check's instructions; the numbers are those of the constants. The last one is the jump to
// skip_to, which Insert points there.
inline std::vector<uint32_t> Instructions(const Check& check, uint32_t player_family, uint32_t question,
                                          uint32_t get_player_hero) {
  const uint32_t r = check.scratch;
  return {Abx(kGetGlobal, r, player_family),
          Abc(kGetTable, r, r, 256 + question),
          Abx(kGetGlobal, r + 1, get_player_hero),
          Abc(kCall, r + 1, 1, 2),
          Abc(check.person_is_upvalue ? kGetUpval : uint32_t{kMove}, r + 2, check.person, 0),
          Abc(kCall, r, 3, 2),
          Abc(kTest, r, 0, 1),  // jumps if the answer is yes
          Abx(kJmp, 0, kJumpBias)};
}

// Puts the instructions in front of check.at. Jumps to check.at go through them, all others end up
// where they did. False, with nothing changed, if the code has something this can't move.
inline bool Insert(std::vector<uint32_t>& code, const Check& check,
                   const std::vector<uint32_t>& instructions) {
  const uint32_t added = static_cast<uint32_t>(instructions.size());
  const uint32_t count = static_cast<uint32_t>(code.size());
  const auto moved = [&](uint32_t target) { return target > check.at ? target + added : target; };
  if (check.at >= count || check.skip_to >= count || added == 0) return false;

  std::vector<uint32_t> out;
  out.reserve(count + added);
  for (uint32_t n = 0; n < count; ++n) {
    if (n == check.at) out.insert(out.end(), instructions.begin(), instructions.end());
    uint32_t i = code[n];
    const uint32_t op = Opcode(i);
    if (op == kSetList && C(i) == 0) return false;  // the next word isn't an instruction
    if (op == kJmp || op == kForLoop || op == kForPrep) {
      const uint32_t target = JumpTarget(n, i);
      if (target >= count) return false;
      i = JumpTo(i, static_cast<uint32_t>(out.size()), moved(target));
    }
    out.push_back(i);
  }
  const uint32_t jump = check.at + added - 1;
  out[jump] = JumpTo(out[jump], jump, moved(check.skip_to));
  code = std::move(out);
  return true;
}

}  // namespace fable2::familyprotection
