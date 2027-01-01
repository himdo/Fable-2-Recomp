// Same Sex Children (src/core/same_sex_children.h): finding and changing the two checks in the game's
// scripts. No game needed.
#include "catch_amalgamated.hpp"

#include <string>
#include <vector>

#include "src/core/same_sex_children.h"

using namespace fable2::samesexchildren;

namespace {
constexpr uint32_t Abc(uint32_t op, uint32_t a, uint32_t b, uint32_t c) {
  return op | a << 6 | c << 14 | b << 23;
}
constexpr uint32_t Abx(uint32_t op, uint32_t a, uint32_t bx) { return op | a << 6 | bx << 14; }

const std::vector<std::string> kConstants = {
    "Gender",    "Get",
    "PlayerFamily", "CanHaveChildWithThisEntityOnThisLevel",
    "Inventory", "GetNumberOfItemsOfType",
    "ObjectInventoryCondom"};
constexpr uint32_t K(uint32_t n) { return 256 + n; }
constexpr uint32_t kNothing = Abc(13, 0, 0, 0);

using Function = std::vector<uint32_t>;

// Two genders compared, then CanHaveChildWithThisEntityOnThisLevel.
Function Birth() {
  return {Abx(kGetGlobal, 19, 0),       Abc(kGetTable, 19, 19, K(1)), Abc(kMove, 20, 0, 0),
          Abc(kCall, 19, 2, 2),         Abx(kGetGlobal, 20, 0),       Abc(kGetTable, 20, 20, K(1)),
          Abc(kMove, 21, 18, 0),        Abc(kCall, 20, 2, 2),         Abc(kEq, 1, 19, 20),
          Abx(kJmp, 0, kJumpBias + 12), Abx(kGetGlobal, 19, 2),       Abc(kGetTable, 19, 19, K(3))};
}

// A variable set to true, then to false under a condition, then the condoms are counted.
Function Protection() {
  return {Abc(kLoadBool, 10, 1, 0),    Abc(kTest, 6, 0, 0),     Abx(kJmp, 0, kJumpBias + 1),
          Abc(kLoadBool, 10, 0, 0),    Abx(kGetGlobal, 11, 4),  Abc(kGetTable, 11, 11, K(5)),
          Abc(kMove, 12, 4, 0),        Abx(kLoadK, 13, 6)};
}

template <typename Find>
auto Run(Find find, const Function& code) {
  return find(
      static_cast<uint32_t>(code.size()), [&](uint32_t n) { return code[n]; },
      [](uint32_t n, const char* text) { return n < kConstants.size() && kConstants[n] == text; });
}
const auto kFindBirth = [](auto... a) { return FindBirthCheck(a...); };
const auto kFindProtection = [](auto... a) { return FindProtectionCheck(a...); };

template <typename Find>
void CheckFinder(Find find, const Function& check, uint32_t at) {
  auto code = check;
  CHECK(Run(find, code) == at);
  code.insert(code.begin(), 5, kNothing);
  code.push_back(kNothing);
  CHECK(Run(find, code) == at + 5);
  // Only the whole check counts.
  for (size_t n = 0; n < check.size(); ++n) {
    auto other = check;
    other[n] = kNothing;
    CHECK_FALSE(Run(find, other).has_value());
    CHECK_FALSE(Run(find, Function(check.begin(), check.begin() + n)).has_value());
  }
  // Two of them: leave both alone.
  auto twice = check;
  twice.insert(twice.end(), check.begin(), check.end());
  CHECK_FALSE(Run(find, twice).has_value());
}
}  // namespace

TEST_CASE("Same-sex children: the gender check before a child") {
  SECTION("found, wherever it is") { CheckFinder(kFindBirth, Birth(), 9); }
  SECTION("not when it asks for equal genders") {
    auto code = Birth();
    code[8] = Abc(kEq, 0, 19, 20);
    CHECK_FALSE(Run(kFindBirth, code).has_value());
  }
  SECTION("the jump goes nowhere") {
    auto code = Birth();
    code[9] = NoJump(code[9]);
    CHECK(Opcode(code[9]) == kJmp);
    CHECK(Bx(code[9]) == kJumpBias);
  }
}

TEST_CASE("Same-sex children: protection for a female couple") {
  SECTION("found, wherever it is") { CheckFinder(kFindProtection, Protection(), 3); }
  SECTION("false becomes true, in the same variable") {
    auto code = Protection();
    code[3] = Allow(code[3]);
    CHECK(code[3] == code[0]);
    CHECK_FALSE(Run(kFindProtection, code).has_value());
  }
  SECTION("not for another variable") {
    auto code = Protection();
    code[3] = Abc(kLoadBool, 9, 0, 0);
    CHECK_FALSE(Run(kFindProtection, code).has_value());
  }
}

TEST_CASE("Same-sex children: the two checks aren't mixed up") {
  CHECK_FALSE(Run(kFindBirth, Protection()).has_value());
  CHECK_FALSE(Run(kFindProtection, Birth()).has_value());
}
