// Where the game writes the files it makes: one data folder.
//
// RecompLauncher (<https://recomplauncher.com>, issue #244) installs a game as
// a folder it moves, backs up, updates and uninstalls, and hands the game one
// path for everything it writes there: `RECOMPLAUNCHER_DATA`, its `{data}`
// folder (`{install}/recompdata`). When it is set, saves, caches, both config
// files and the logs go under it, so the launcher's save backups and cloud
// saves carry exactly the player's own data, and an update that replaces the
// release's files never touches it.
//
// Unset -- the game run by hand, or started by Fable2Launcher -- `Resolve`
// returns the executable's own folder, which is the self-contained layout
// documented in `fable_2_app.h` (`OnConfigurePaths`). Nothing changes for a
// player who never uses RecompLauncher.
#pragma once

#include <cstdlib>
#include <filesystem>

namespace fable2::dataroot {

// The one data path: `RECOMPLAUNCHER_DATA` when the launcher set it, otherwise
// `exe_dir`. A variable that is set but empty falls back to `exe_dir`, so a
// stray `set RECOMPLAUNCHER_DATA=` can't send the saves to the current folder.
inline std::filesystem::path Resolve(const std::filesystem::path& exe_dir) {
  if (const char* env = std::getenv("RECOMPLAUNCHER_DATA"); env != nullptr) {
    const std::filesystem::path path(env);
    if (!path.empty()) return path;
  }
  return exe_dir;
}

}  // namespace fable2::dataroot
