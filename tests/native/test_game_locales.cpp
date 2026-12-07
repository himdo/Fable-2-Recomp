// Game-side locales.txt loader (src/menu/game_locales.h).
#include <filesystem>
#include <fstream>
#include <string>

#include "catch_amalgamated.hpp"
#include "menu/game_locales.h"

namespace {

namespace fs = std::filesystem;

const char* kSample =
    "# comment\n"
    "\n"
    "[Game_QuitMenuItem]\n"
    "  en = Quit\n"
    // The credit carries parentheses of its own, which is what locales.txt
    // actually ships: the suffix has to be found by its matching bracket.
    "  pt-br = Sair (credit: lguscouto (github), human)\n"
    "  de-de = Beenden (credit: Someone, human)\n"
    "\n"
    "[Launcher_Alpha]\n"
    "  en = Alpha\n"
    "\n"
    "not-a-section\n"
    "[Game_MultiLine]\n"
    "  en = Text with (parentheses)\n"
    "  en2 = not-a-locale\n";

struct LocaleFile {
  fs::path dir;
  fs::path file;
  explicit LocaleFile(const char* name) {
    dir = fs::temp_directory_path() / "fable2-game-locales-test" / name;
    fs::remove_all(dir);
    fs::create_directories(dir);
    file = dir / "locales.txt";
    { std::ofstream out(file, std::ios::binary | std::ios::trunc);
      out << kSample; }
  }
  ~LocaleFile() {
    std::error_code ec;
    fs::remove_all(dir, ec);
  }
};

std::string Width(const std::u16string& text) {
  // Crude wide-to-narrow for comparison; the test files are ASCII.
  std::string out;
  for (auto c : text) out.push_back(static_cast<char>(c));
  return out;
}

}  // namespace

TEST_CASE("game locales loader resolves locale, English fallback, then the raw id") {
  LocaleFile tmp("sample");
  fable2::menu::SetGameLocaleFileOverrideForTest(tmp.file.string());
  fable2::menu::InitializeGameLocales();

  // Requested locale wins.
  CHECK(Width(fable2::menu::ResolveGameText("Game_QuitMenuItem", "pt-br")) == "Sair");
  CHECK(Width(fable2::menu::ResolveGameText("Game_QuitMenuItem", "de-de")) == "Beenden");
  // English fallback when the locale is missing.
  CHECK(Width(fable2::menu::ResolveGameText("Game_QuitMenuItem", "fr-fr")) == "Quit");
  CHECK(Width(fable2::menu::ResolveGameText("Game_QuitMenuItem", "xx")) == "Quit");
  // Unknown key: raw id.
  CHECK(Width(fable2::menu::ResolveGameText("Game_DoesNotExist", "en")) == "Game_DoesNotExist");
  // English line ignores the project credit suffix; parentheses in plain text are kept.
  CHECK(Width(fable2::menu::ResolveGameText("Game_MultiLine", "en")) == "Text with (parentheses)");
  // Case-insensitive key/locale handling.
  CHECK(Width(fable2::menu::ResolveGameText("game_quitmenuitem", "PT-br")) == "Sair");
  // A credit with parentheses of its own is still one suffix: taking the last
  // '(' instead of the matching one left "Sair (credit: lguscouto" on the
  // main menu, which is the bug this pins.
  CHECK(Width(fable2::menu::ResolveGameText("Game_QuitMenuItem", "pt-br")) == "Sair");

  fable2::menu::SetGameLocaleFileOverrideForTest("");
  fable2::menu::InitializeGameLocales();
}

TEST_CASE("game locales loader tolerates missing and malformed files") {
  auto missing = fs::temp_directory_path() / "fable2-game-locales-test" / "nope" / "locales.txt";
  fable2::menu::SetGameLocaleFileOverrideForTest(missing.string());
  fable2::menu::InitializeGameLocales();
  CHECK(Width(fable2::menu::ResolveGameText("Game_QuitMenuItem", "en")) == "Game_QuitMenuItem");
  fable2::menu::SetGameLocaleFileOverrideForTest("");
  fable2::menu::InitializeGameLocales();

  // Unparseable content: no sections, no entries.
  LocaleFile tmp("malformed");
  { std::ofstream out(tmp.file, std::ios::binary | std::ios::trunc);
    out << "garbage\n"
           "[Not An Id]\n"
           "  en = Nope\n"
           "[Game_Broken]\n"
           "  en = \n"
           "  notale = Fine\n"; }
  fable2::menu::SetGameLocaleFileOverrideForTest(tmp.file.string());
  fable2::menu::InitializeGameLocales();
  CHECK(Width(fable2::menu::ResolveGameText("Game_Broken", "en")) == "Game_Broken");
  fable2::menu::SetGameLocaleFileOverrideForTest("");
  fable2::menu::InitializeGameLocales();
}

TEST_CASE("game locales loader formats placeholders and escapes") {
  auto dir = fs::temp_directory_path() / "fable2-game-locales-test" / "fmt";
  fs::remove_all(dir);
  fs::create_directories(dir);
  auto file = dir / "locales.txt";
  { std::ofstream out(file, std::ios::binary | std::ios::trunc);
    out << "[Game_Message]\n"
           "  en = Hello {0}, {1}; bye ({2})\n"
           "\n"
           "[Game_MultiLine]\n"
           "  en = Line one" << std::string("\\") << "n" << "Line two\n"; }
  fable2::menu::SetGameLocaleFileOverrideForTest(file.string());
  fable2::menu::InitializeGameLocales();

  auto formatted_en = fable2::menu::ResolveGameTextF(
      "Game_Message", "en", {"World", "2024", "ok"});
  CHECK(formatted_en == "Hello World, 2024; bye (ok)");
  // Out-of-range placeholders are left as-is.
  CHECK(fable2::menu::ResolveGameTextF("Game_Message", "en", {"World"}) ==
        "Hello World, {1}; bye ({2})");
  // Missing key falls back to the raw id, unformatted.
  CHECK(fable2::menu::ResolveGameTextF("Game_DoesNotExist", "en", {"World"}) ==
        "Game_DoesNotExist");
  // Backslash-n escapes decode to real newlines.
  CHECK(Width(fable2::menu::ResolveGameText("Game_MultiLine", "en")) ==
        "Line one\nLine two");
  // Unknown locale falls back to en (same decoded text).
  CHECK(Width(fable2::menu::ResolveGameText("Game_MultiLine", "xx")) ==
        "Line one\nLine two");

  fs::remove_all(dir);
  fable2::menu::SetGameLocaleFileOverrideForTest("");
  fable2::menu::InitializeGameLocales();
}

TEST_CASE("game locales loader remembers the live guest locale") {
  fable2::menu::SetLastGuestLocale("fr-fr");
  CHECK(fable2::menu::LastGuestLocale() == "fr-fr");
  fable2::menu::SetLastGuestLocale("PT-BR");
  CHECK(fable2::menu::LastGuestLocale() == "pt-br");
  // Empty resolves to English.
  fable2::menu::SetLastGuestLocale("");
  CHECK(fable2::menu::LastGuestLocale() == "en");
  fable2::menu::SetLastGuestLocale("en");
}
