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
    "  pt-br = Sair (credit: lguscouto, human)\n"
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
  // Crude wide-to-narrow for comparison; the test file is ASCII.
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
  // Suffix with a paren-only org name strips the suffix, not the text.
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
