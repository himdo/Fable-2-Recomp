#pragma once

// [perf] preload_game_data: one background thread reads every file under
// <game data root>/data once, so the OS keeps it in its file cache and the
// game's later reads (zone loads, streaming) come from RAM instead of a slow
// disk. On Windows the thread runs in background mode (very low I/O and CPU
// priority), so the game's own reads are served first. The launcher's Play
// button does the same read before it starts the game; a second pass over
// cached files is quick. Started from Fable2App::OnPreSetup.

#include <rex/logging/log_category.h>  // REXSYS_* logging

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <system_error>
#include <thread>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#endif

namespace fable2 {

inline void StartDataPreload(const std::filesystem::path& game_root) {
  std::thread([data = game_root / "data"]() {
#ifdef _WIN32
    SetThreadPriority(GetCurrentThread(), THREAD_MODE_BACKGROUND_BEGIN);
#endif
    const auto start = std::chrono::steady_clock::now();
    std::vector<char> buffer(size_t(4) << 20);
    uint64_t total = 0;
    uint32_t files = 0;
    std::error_code ec;
    for (std::filesystem::recursive_directory_iterator
             it(data, std::filesystem::directory_options::skip_permission_denied, ec),
         end;
         !ec && it != end; it.increment(ec)) {
      if (!it->is_regular_file(ec)) {
        continue;
      }
      std::ifstream file(it->path(), std::ios::binary);
      if (!file) {
        continue;
      }
      while (file.read(buffer.data(), std::streamsize(buffer.size())) || file.gcount() > 0) {
        total += uint64_t(file.gcount());
      }
      ++files;
    }
#ifdef _WIN32
    SetThreadPriority(GetCurrentThread(), THREAD_MODE_BACKGROUND_END);
#endif
    const double seconds =
        std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    REXSYS_INFO("[perf] preload_game_data: {} files, {:.2f} GB read into the file cache in {:.1f} s",
                files, double(total) / (1024.0 * 1024.0 * 1024.0), seconds);
  }).detach();
}

}  // namespace fable2
