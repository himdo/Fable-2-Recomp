// Family Protection (src/core/family_protection.h): finding the scripts' villager clean-ups and the
// quest's check on Alex's health, and putting a check in front of them. No game needed.
#include "catch_amalgamated.hpp"

#include <algorithm>
#include <string>
#include <vector>

#include "src/core/family_protection.h"

using namespace fable2::familyprotection;

namespace {
const std::vector<std::string> kConstants = {"pairs",  "Destroy",     "Health",      "Get", "Gameflow",
                                             "ParentQuest", "InitialHealth", "QO240_AlexSacrificed",
                                             "PlayerFamily", "IsFamilyMember", "GetPlayerHero", "0.2", "Gender"};
constexpr uint32_t K(uint32_t n) { return 256 + n; }
constexpr uint32_t kNothing = Abc(13, 0, 0, 0);
constexpr uint32_t kReturn = Abc(30, 0, 1, 0);
constexpr uint32_t Jump(uint32_t at, uint32_t target) { return JumpTo(Abx(kJmp, 0, 0), at, target); }

using Function = std::vector<uint32_t>;
const auto kIsConstant = [](uint32_t n, const char* text) {
  return n < kConstants.size() && kConstants[n] == text;
};
std::vector<Check> Loops(const Function& code) {
  return FindCleanupLoops(static_cast<uint32_t>(code.size()), [&](uint32_t n) { return code[n]; },
                          kIsConstant);
}
std::optional<Check> Alex(const Function& code) {
  return FindAlexHealthCheck(static_cast<uint32_t>(code.size()), [&](uint32_t n) { return code[n]; },
                             kIsConstant);
}

// for i, villager in pairs(r4) do <something>; villager:Destroy() end
Function Cleanup() {
  return {Abx(kGetGlobal, 5, 0), Abc(kMove, 6, 4, 0),      Abc(kCall, 5, 2, 4),     Jump(3, 7),
          kNothing,              Abc(kSelf, 10, 9, K(1)),  Abc(kCall, 10, 2, 1),
          Abc(kTForLoop, 5, 0, 2), Jump(8, 4),             kReturn};
}

// if not alive goto 9; Health.Get(alex) < self.ParentQuest.InitialHealth * 0.2; 9: the sacrifice
Function AlexCheck() {
  return {Abc(kTest, 0, 0, 0),           Jump(1, 12),
          Abx(kGetGlobal, 0, 2),         Abc(kGetTable, 0, 0, K(3)),
          Abc(kGetUpval, 1, 0, 0),       Abc(kCall, 0, 2, 2),
          Abc(kGetUpval, 1, 1, 0),       Abc(kGetTable, 1, 1, K(5)),
          Abc(kGetTable, 1, 1, K(6)),    Abc(14, 1, 1, K(11)),
          Abc(24, 1, 0, 1),              Jump(11, 15),
          Abx(kGetGlobal, 0, 4),         Abc(kGetTable, 0, 0, K(7)),
          Jump(14, 16),                  Abc(kLoadBool, 0, 1, 0),
          Abc(30, 0, 2, 0)};
}

// if Gender... then return true else return false end
Function MonkFilter() {
  return {Abx(kGetGlobal, 1, 12),  Abc(kEq, 0, 1, 2),      Jump(2, 6),            Abc(kLoadBool, 1, 1, 0),
          Abc(30, 1, 2, 0),        Jump(5, 8),             Abc(kLoadBool, 1, 0, 0), Abc(30, 1, 2, 0),
          kReturn};
}
std::optional<Check> Monks(const Function& code) {
  return FindMonkFilter(static_cast<uint32_t>(code.size()), [&](uint32_t n) { return code[n]; }, kIsConstant);
}

std::vector<uint32_t> Targets(const Function& code) {
  std::vector<uint32_t> out;
  for (uint32_t n = 0; n < code.size(); ++n)
    if (Opcode(code[n]) == kJmp) out.push_back(JumpTarget(n, code[n]));
  return out;
}
}  // namespace

TEST_CASE("Family protection: villager clean-ups") {
  SECTION("finds the loop, its villager and where the next villager starts") {
    CHECK(Loops(Cleanup()) == std::vector<Check>{{4, 7, 10, 9, false, "IsFamilyMember"}});
  }
  SECTION("finds two loops, the last one first") {
    auto code = Cleanup();
    const auto one = Cleanup();
    code.insert(code.end(), one.begin(), one.end());
    const auto found = Loops(code);
    REQUIRE(found.size() == 2);
    CHECK(found[0].at == 14);
    CHECK(found[1].at == 4);
  }
  SECTION("leaves a loop alone that deletes something else, or nothing") {
    auto code = Cleanup();
    code[5] = Abc(kSelf, 10, 3, K(1));
    CHECK(Loops(code).empty());
    code[5] = Abc(kSelf, 10, 9, K(3));
    CHECK(Loops(code).empty());
  }
  SECTION("recognises the clean-up functions by the names they use") {
    const auto uses = [](std::vector<std::string> names) {
      return [names](const char* name) { return std::find(names.begin(), names.end(), name) != names.end(); };
    };
    for (const char* name : {"DisableAmbientPopulationInLevel", "DisableWhoresInLevel",
                             "DisableCoachDriversInLevel", "AreWhoresDisabled"}) {
      CHECK(IsCleanup(uses({"Destroy", "GetSearchResults", "AmbientPopulationManager", name})));
      CHECK_FALSE(IsCleanup(uses({"GetSearchResults", "AmbientPopulationManager", name})));
    }
  }
  SECTION("leaves the clean-ups of jobs alone that nobody can marry") {
    const auto uses = [](std::vector<std::string> names) {
      return [names](const char* name) { return std::find(names.begin(), names.end(), name) != names.end(); };
    };
    for (const char* name : {"DisableGuardsInLevel", "DisableShipCaptainsInLevel"})
      CHECK_FALSE(IsCleanup(uses({"Destroy", "GetSearchResults", "AmbientPopulationManager", name})));
    // QO400_Derek.DestroyAllSheriffs
    CHECK_FALSE(IsCleanup(uses({"Destroy", "GetSearchResults", "FilterWithScriptFilter", "FindAllAvailableEntities"})));
  }
}

TEST_CASE("Family protection: Alex's health") {
  SECTION("finds the check, and skips to the sacrifice") {
    CHECK(Alex(AlexCheck()) == Check{2, 12, 0, 0, true, "IsMarriedTo"});
  }
  SECTION("only the whole check counts") {
    for (uint32_t n = 1; n < 9; ++n) {
      auto code = AlexCheck();
      code[n] = kNothing;
      CHECK_FALSE(Alex(code).has_value());
    }
  }
}

TEST_CASE("Family protection: the monk quest") {
  SECTION("asks first, and a yes goes to the filter's no") {
    auto code = MonkFilter();
    REQUIRE(Monks(code) == Check{0, 6, 1, 0, false, "IsFamilyMember"});
    const auto check = *Monks(code);
    REQUIRE(Insert(code, check, Instructions(check, 8, 9, 10)));
    CHECK(Targets(code) == std::vector<uint32_t>{14, 14, 16});
    CHECK(code[4] == Abc(kMove, 3, 0, 0));
  }
  SECTION("leaves a filter without a no alone") {
    auto code = MonkFilter();
    code[6] = kNothing;
    CHECK_FALSE(Monks(code).has_value());
  }
  SECTION("recognises the filter by the names it uses") {
    const auto all = [](const char*) { return true; };
    const auto no_monk = [](const char* name) { return std::string(name) != "JOB_MONK"; };
    CHECK(IsMonkFilter(30, all));
    CHECK_FALSE(IsMonkFilter(300, all));
    CHECK_FALSE(IsMonkFilter(30, no_monk));
  }
}

TEST_CASE("Family protection: putting a check in") {
  SECTION("in a loop: every turn goes through it, and a yes goes to the next villager") {
    auto code = Cleanup();
    const auto check = Loops(code).front();
    REQUIRE(Insert(code, check, Instructions(check, 8, 9, 10)));
    REQUIRE(code.size() == Cleanup().size() + kCheckLength);
    // into the loop, the check's own jump, and back to the start of the loop
    CHECK(Targets(code) == std::vector<uint32_t>{15, 15, 4});
    CHECK(code[4] == Abx(kGetGlobal, 10, 8));
    CHECK(code[8] == Abc(kMove, 12, 9, 0));
    CHECK(code[10] == Abc(kTest, 10, 0, 1));
    CHECK(code[12] == kNothing);
  }
  SECTION("in the quest's check: a yes goes to the sacrifice") {
    auto code = AlexCheck();
    const auto check = *Alex(code);
    REQUIRE(Insert(code, check, Instructions(check, 8, 9, 10)));
    CHECK(Targets(code) == std::vector<uint32_t>{20, 20, 23, 24});
    CHECK(code[6] == Abc(kGetUpval, 2, 0, 0));
    CHECK(code[10] == AlexCheck()[2]);
  }
  SECTION("not in code with a word that isn't an instruction") {
    auto code = Cleanup();
    const auto check = Loops(code).front();
    code[4] = Abc(kSetList, 0, 1, 0);
    const auto before = code;
    CHECK_FALSE(Insert(code, check, Instructions(check, 8, 9, 10)));
    CHECK(code == before);
  }
}
