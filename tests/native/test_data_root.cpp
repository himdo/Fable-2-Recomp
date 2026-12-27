// Where the game writes the files it makes (src/core/fable2_data_root.h): the
// one data path RecompLauncher hands the game (RECOMPLAUNCHER_DATA), or the
// executable's own folder when nothing set it. No game or GPU needed.
#include <cstdlib>
#include <filesystem>

#include "catch_amalgamated.hpp"
#include "fable2_data_root.h"

namespace {

using namespace fable2::dataroot;

// Sets RECOMPLAUNCHER_DATA for one test. An empty value is how the variable is
// cleared on Windows and on Linux alike, and Resolve treats it as unset, which
// is what the last case checks.
void SetData(const char* value) {
#ifdef _WIN32
  _putenv_s("RECOMPLAUNCHER_DATA", value);
#else
  if (value == nullptr || *value == '\0') {
    unsetenv("RECOMPLAUNCHER_DATA");
  } else {
    setenv("RECOMPLAUNCHER_DATA", value, 1);
  }
#endif
}

}  // namespace

TEST_CASE("DataRoot", "[data-root]") {
  const std::filesystem::path exe_dir = std::filesystem::path("C:/games/Fable 2 Recompiled");

  SECTION("uses the executable's own folder when the launcher set nothing") {
    SetData("");
    CHECK(Resolve(exe_dir) == exe_dir);
  }

  SECTION("uses RecompLauncher's {data} folder when it started the game") {
    SetData("D:/recompdata");
    CHECK(Resolve(exe_dir) == std::filesystem::path("D:/recompdata"));
  }

  SECTION("keeps a relative {data} path as the launcher gave it") {
    SetData("recompdata");
    CHECK(Resolve(exe_dir) == std::filesystem::path("recompdata"));
  }

  SECTION("never writes through a {data} path that is empty") {
    SetData("");
    CHECK(Resolve(exe_dir / "saves") == exe_dir / "saves");
  }

  SECTION("creates nothing: the game makes the folders it writes to") {
    SetData("D:/recompdata/not/created/yet");
    const std::filesystem::path data = Resolve(exe_dir);
    CHECK(!std::filesystem::exists(data));
  }
}
