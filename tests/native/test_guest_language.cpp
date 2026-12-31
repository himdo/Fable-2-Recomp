// The game's selected language (src/menu/guest_language.h), read from a language table made here.

#include <cstdint>
#include <map>
#include <string>
#include <string_view>

namespace {

// Guest memory by address; what isn't there reads as zero. The real macros come
// from the generated precompiled header and read from `base`.
std::map<uint32_t, uint8_t> memory;

uint8_t Load8(uint32_t address) {
  const auto it = memory.find(address);
  return it == memory.end() ? uint8_t(0) : it->second;
}
uint32_t Load32(uint32_t address) {
  return uint32_t(Load8(address)) << 24 | uint32_t(Load8(address + 1)) << 16 |
         uint32_t(Load8(address + 2)) << 8 | Load8(address + 3);
}

}  // namespace

#define REX_LOAD_U8(address) ((void)base, Load8(uint32_t(address)))
#define REX_LOAD_U32(address) ((void)base, Load32(uint32_t(address)))

#include "catch_amalgamated.hpp"
#include "menu/guest_language.h"

namespace {

constexpr uint32_t kTable = 0x833197BC, kRecords = 0x40100000, kRecordSize = 0x60;

void Store32(uint32_t address, uint32_t value) {
  for (int i = 0; i < 4; ++i) memory[address + i] = uint8_t(value >> (24 - 8 * i));
}

void SetTable(uint32_t records, uint32_t count, uint32_t selected) {
  Store32(kTable, records);
  Store32(kTable + 4, count);
  Store32(kTable + 8, selected);
}

void SetCode(uint32_t index, std::string_view code) {
  for (size_t i = 0; i < code.size(); ++i)
    memory[kRecords + index * kRecordSize + uint32_t(i)] = uint8_t(code[i]);
}

std::string Language() { return fable2::menu::CurrentGuestLanguage(nullptr); }

}  // namespace

TEST_CASE("CurrentGuestLanguage", "[locale]") {
  memory.clear();
  SetCode(0, "en-uk");
  SetCode(1, "DE-de");
  SetCode(2, "fr-fr");  // left over behind the two that count

  SECTION("reads the selected record, in lower case") {
    SetTable(kRecords, 2, 0);
    CHECK(Language() == "en-uk");
    SetTable(kRecords, 2, 1);
    CHECK(Language() == "de-de");
  }

  SECTION("is English before the game has filled the table") { CHECK(Language() == "en"); }

  SECTION("is English while the table is being rewritten") {
    SetTable(0x21, 2, 1);  // seen in the game: not a pointer
    CHECK(Language() == "en");
    SetTable(kRecords, 0, 0);
    CHECK(Language() == "en");
    SetTable(kRecords, 2, 2);
    CHECK(Language() == "en");
  }

  SECTION("is English for a record without a code") {
    SetTable(kRecords, 4, 3);
    CHECK(Language() == "en");
  }

  SECTION("never reads past the record") {
    SetCode(0, std::string(2 * kRecordSize, 'x'));
    SetTable(kRecords, 2, 0);
    CHECK(Language().size() == kRecordSize - 1);
  }
}
