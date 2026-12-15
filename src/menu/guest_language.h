// The guest's own language selection, read live from the guest's language
// table. FrontMenu_HandleEvent selects the language through
// Locale_SetActiveByIndex_82373D60; read the same table on each menu rebuild
// so a language change updates the label.
// The selected record carries its locale code as a NUL-terminated string at
// offset 0; anything missing, unreadable or unparseable falls back to English.
#pragma once

#include <cstdint>
#include <cctype>
#include <string>

namespace fable2::menu {

inline std::string CurrentGuestLanguage(uint8_t* base) {
  constexpr uint32_t kLanguageTable = 0x833197BC;
  constexpr uint32_t kLanguageRecordSize = 0x60;
  const uint32_t records = REX_LOAD_U32(kLanguageTable);
  const uint32_t count = REX_LOAD_U32(kLanguageTable + 4);
  const uint32_t selected = REX_LOAD_U32(kLanguageTable + 8);
  // The table is rewritten during the language re-init that follows a locale
  // change; transient garbage (e.g. records = 0x21) must fall back to
  // English rather than crash on the bad pointer. A valid heap pointer is
  // never that small.
  if (records < 0x10000u || !count || selected >= count) return "en";
  const uint32_t code = records + selected * kLanguageRecordSize;
  std::string out;
  for (size_t i = 0; i + 1 < kLanguageRecordSize; ++i) {
    const char c = static_cast<char>(REX_LOAD_U8(code + i));
    if (c == 0) break;
    out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
  }
  if (!out.empty()) return out;
  return "en";
}

}  // namespace fable2::menu
