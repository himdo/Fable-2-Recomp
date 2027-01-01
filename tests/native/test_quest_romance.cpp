// Quest Romance Gender Swap (src/core/quest_romance.h): finding and turning round the quest's gender
// check, and when Alex's preference has to change. No game needed.
#include "catch_amalgamated.hpp"

#include <string>
#include <vector>

#include "src/core/quest_romance.h"

using namespace fable2::questromance;

namespace {
constexpr uint32_t Abc(uint32_t op, uint32_t a, uint32_t b, uint32_t c) {
  return op | a << 6 | c << 14 | b << 23;
}
constexpr uint32_t Abx(uint32_t op, uint32_t a, uint32_t bx) { return op | a << 6 | bx << 14; }

const std::vector<std::string> kConstants = {"Gender",  "Get",     "QuestManager", "HeroEntity",
                                             "EGender", "EG_MALE", "PlayerIsMale", "EG_FEMALE"};
constexpr uint32_t K(uint32_t n) { return 256 + n; }

// The hero's gender compared with EG_MALE, then PlayerIsMale is set.
std::vector<uint32_t> Check() {
  return {Abx(kGetGlobal, 1, 0), Abc(kGetTable, 1, 1, K(1)), Abx(kGetGlobal, 2, 2),
          Abc(kGetTable, 2, 2, K(3)), Abc(kCall, 1, 2, 2), Abx(kGetGlobal, 2, 4),
          Abc(kGetTable, 2, 2, K(5)), Abc(kEq, 0, 1, 2), Abx(kJmp, 0, 131072),
          Abc(kSetTable, 0, K(6), K(9))};
}

std::optional<uint32_t> Find(const std::vector<uint32_t>& code) {
  return FindGenderCheck(
      static_cast<uint32_t>(code.size()), [&](uint32_t n) { return code[n]; },
      [](uint32_t n, const char* text) { return n < kConstants.size() && kConstants[n] == text; });
}
}  // namespace

TEST_CASE("Quest romance: the gender check") {
  auto code = Check();
  SECTION("found, wherever it is") {
    CHECK(Find(code) == 7u);
    code.insert(code.begin(), 5, Abx(kJmp, 0, 131071));
    code.push_back(Abx(kJmp, 0, 131071));
    CHECK(Find(code) == 12u);
  }
  SECTION("only the whole check counts") {
    for (size_t n = 0; n < code.size(); ++n) {
      auto other = Check();
      other[n] = Abc(0, 0, 0, 0);
      CHECK_FALSE(Find(other).has_value());
    }
    code[6] = Abc(kGetTable, 2, 2, K(7));  // EG_FEMALE
    CHECK_FALSE(Find(code).has_value());
    CHECK_FALSE(Find({}).has_value());
  }
  SECTION("two of them: leave both alone") {
    const auto again = Check();
    code.insert(code.end(), again.begin(), again.end());
    CHECK_FALSE(Find(code).has_value());
  }
  SECTION("turning it round only changes which outcome jumps") {
    const uint32_t eq = Abc(kEq, 0, 1, 2), flipped = FlipComparison(eq);
    CHECK(A(flipped) == 1);
    CHECK(Opcode(flipped) == kEq);
    CHECK(B(flipped) == B(eq));
    CHECK(C(flipped) == C(eq));
    CHECK(FlipComparison(flipped) == eq);
  }
}

TEST_CASE("Quest romance: Alex's preference") {
  constexpr uint32_t kFemale = 1, kMale = 2;
  CHECK(NeedsSameSex(kAlexFemale, kOppositeSex, kFemale, kFemale));
  CHECK(NeedsSameSex(kAlexMale, kOppositeSex, kMale, kMale));
  CHECK_FALSE(NeedsSameSex(kAlexMale, kOppositeSex, kMale, kFemale));
  CHECK_FALSE(NeedsSameSex(kAlexFemale, kSameSex, kFemale, kFemale));
  CHECK_FALSE(NeedsSameSex(kAlexFemale, kEitherSex, kFemale, kFemale));
  CHECK_FALSE(NeedsSameSex(0x699D9FBA, kOppositeSex, kFemale, kFemale));  // Theresa
}
