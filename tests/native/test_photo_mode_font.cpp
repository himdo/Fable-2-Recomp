// Where photo mode, the difficulty cards and the benchmark look for the game's
// menu fonts (src/core/photo_mode_font.h). No game files or GPU needed.
#include <filesystem>

#include "catch_amalgamated.hpp"
#include "photo_mode_font.h"

namespace {

namespace fs = std::filesystem;

struct GameFolder {
  fs::path root = fs::temp_directory_path() / "fable2-font-folders";
  explicit GameFolder(std::initializer_list<const char*> languages) {
    fs::remove_all(root);
    for (const char* language : languages) fs::create_directories(root / "data" / "language" / language);
  }
  ~GameFolder() { fs::remove_all(root); }
};

std::vector<std::string> Names(const GameFolder& game) {
  std::vector<std::string> names;
  for (const auto& folder : fable2::gamefont::LanguageFolders(game.root)) {
    if (fs::exists(folder)) names.push_back(folder.filename().string());
  }
  return names;
}

}  // namespace

TEST_CASE("LanguageFolders", "[photo-mode-font]") {
  SECTION("finds the only language of a disc without English") {
    CHECK(Names(GameFolder{"it-it"}) == std::vector<std::string>{"it-it"});
  }

  SECTION("puts English before the other languages") {
    const auto names = Names(GameFolder{"de-de", "it-it", "en-uk"});
    CHECK(names == std::vector<std::string>{"en-uk", "de-de", "it-it"});
  }

  SECTION("gives no existing folder when the game data is missing") {
    CHECK(Names(GameFolder{}).empty());
  }
}
