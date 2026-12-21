// The golden shader recording seed (src/core/fable2_golden_cache.h): the
// stamp parser, the "cache already holds storage" gate and the copy itself.
// Filesystem only; no game, GPU or runtime needed.
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>

#include "catch_amalgamated.hpp"
#include "fable2_golden_cache.h"

namespace {

using namespace fable2::goldencache;
namespace fs = std::filesystem;

// A throwaway tree under the temp folder, removed on destruction.
struct TempDir {
  fs::path path = fs::temp_directory_path() /
                  ("fable2_golden_cache_test_" + std::to_string(reinterpret_cast<uintptr_t>(this)));
  TempDir() { fs::remove_all(path); fs::create_directories(path); }
  ~TempDir() { fs::remove_all(path); }
};

void Write(const fs::path& path, const std::string& text) {
  fs::create_directories(path.parent_path());
  std::ofstream out(path, std::ios::binary);
  out << text;
}

// An exe folder with a golden recording (stamped with <stamp_json>) and an
// empty cache; the game root holds a default.xex whose hash the test knows.
struct Scenario {
  TempDir tmp;
  fs::path exe_dir = tmp.path / "exe";
  fs::path game_root = tmp.path / "game";
  fs::path cache_root = tmp.path / "cache";

  Scenario(const std::string& stamp_json) {
    Write(game_root / "default.xex", std::string(64, 'x'));
    Write(exe_dir / "golden" / "shaders" / "4D5307F1.xsh", "shader storage");
    Write(exe_dir / "golden" / "golden.json", stamp_json);
  }

  // The sha256 of the test default.xex, for stamping a matching recording.
  std::string XexHash() const {
    std::string hash;
    fable2::xexverify::Sha256File(game_root / "default.xex", hash);
    return hash;
  }
};

constexpr const char* kStampOne =
    R"({"format": 1, "xex_sha256": ["aa"], "captured": null, "files": {}})";
constexpr const char* kStampTwo =
    R"({"format": 1, "xex_sha256": ["aa", "bb"], "files": {}})";

}  // namespace

TEST_CASE("StampedXexHashes reads the stamp list", "[golden_cache]") {
  TempDir tmp;
  Write(tmp.path / "golden" / "shaders" / "x.xsh", "x");
  SECTION("a list yields every hash") {
    Write(tmp.path / "golden" / "golden.json", kStampTwo);
    REQUIRE(StampedXexHashes(tmp.path / "golden" / "shaders") ==
            std::vector<std::string>{"aa", "bb"});
  }
  SECTION("a bare string is one hash") {
    Write(tmp.path / "golden" / "golden.json",
          R"({"format": 1, "xex_sha256": "aa", "files": {}})");
    REQUIRE(StampedXexHashes(tmp.path / "golden" / "shaders") ==
            std::vector<std::string>{"aa"});
  }
  SECTION("a missing or malformed stamp yields nothing") {
    REQUIRE(StampedXexHashes(tmp.path / "golden" / "shaders").empty());
    Write(tmp.path / "golden" / "golden.json", R"({"format": 1})");
    REQUIRE(StampedXexHashes(tmp.path / "golden" / "shaders").empty());
  }
}

TEST_CASE("Seed copies the recording into an empty cache once", "[golden_cache]") {
  SECTION("empty cache, matching stamp: seeds and copies every file") {
    Scenario scenario(kStampOne);
    // Re-stamp with the test xex's real hash so the seed gate passes.
    Write(scenario.exe_dir / "golden" / "golden.json",
          R"({"format": 1, "xex_sha256": [")" + scenario.XexHash() + R"("], "files": {}})");
    auto result = Seed(scenario.exe_dir, scenario.game_root, scenario.cache_root);
    REQUIRE(result.seeded);
    REQUIRE(fs::is_regular_file(scenario.cache_root / "shaders" / "shareable" /
                                "4D5307F1.xsh"));
    // Seeding again is a no-op: the cache now holds storage.
    Write(scenario.cache_root / "shaders" / "shareable" / "4D5307F1.xsh", "grown");
    auto again = Seed(scenario.exe_dir, scenario.game_root, scenario.cache_root);
    REQUIRE_FALSE(again.seeded);
    std::ifstream check(scenario.cache_root / "shaders" / "shareable" / "4D5307F1.xsh");
    std::string contents((std::istreambuf_iterator<char>(check)),
                         std::istreambuf_iterator<char>());
    REQUIRE(contents == "grown");  // the player's recording is never overwritten
  }
  SECTION("a stamp for another default.xex does not seed") {
    Scenario scenario(kStampOne);  // stamped "aa"; the test xex is not it
    auto result = Seed(scenario.exe_dir, scenario.game_root, scenario.cache_root);
    REQUIRE_FALSE(result.seeded);
    REQUIRE_FALSE(fs::is_directory(scenario.cache_root / "shaders" / "shareable"));
  }
  SECTION("no golden recording: records normally") {
    TempDir tmp;
    Write(tmp.path / "game" / "default.xex", "x");
    auto result = Seed(tmp.path / "exe", tmp.path / "game", tmp.path / "cache");
    REQUIRE_FALSE(result.seeded);
    REQUIRE(result.detail.find("no golden") != std::string::npos);
  }
  SECTION("an unstamped recording seeds any build") {
    TempDir tmp;
    Write(tmp.path / "game" / "default.xex", "x");
    Write(tmp.path / "exe" / "golden" / "shaders" / "t.xsh", "t");
    Write(tmp.path / "exe" / "golden" / "golden.json", R"({"format": 1, "files": {}})");
    auto result = Seed(tmp.path / "exe", tmp.path / "game", tmp.path / "cache");
    REQUIRE(result.seeded);
    REQUIRE(fs::is_regular_file(tmp.path / "cache" / "shaders" / "shareable" / "t.xsh"));
  }
}

TEST_CASE("HasStorageFiles recognises the SDK's streams", "[golden_cache]") {
  TempDir tmp;
  REQUIRE_FALSE(HasStorageFiles(tmp.path / "shareable"));
  fs::create_directories(tmp.path / "shareable");
  Write(tmp.path / "shareable" / "warm_vulkan", "not storage");
  REQUIRE_FALSE(HasStorageFiles(tmp.path / "shareable"));
  Write(tmp.path / "shareable" / "4D5307F1.xsh", "x");
  REQUIRE(HasStorageFiles(tmp.path / "shareable"));
}
