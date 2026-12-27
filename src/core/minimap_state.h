// fable_2 - What the minimap's three parts share: the console switches it, the world
// thread (fable2_minimap.h) fills the snapshot, the UI thread (minimap_dialog.h) draws it.
#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <mutex>
#include <vector>

#include "minimap_math.h"

namespace fable2::minimap {

struct Place {
  float x = 0, y = 0;  // in the world
};

struct Snapshot {
  LevelMap level;
  float x = 0, y = 0;                // the hero's position
  float facing_x = 0, facing_y = 1;  // and direction, in the world
  bool cutscene = false;             // a foreground cutscene is playing: don't draw
  bool quick_menu = false;           // the expression wheel is open: don't draw either
  std::vector<Place> trail;          // the glowing trail's route, from the hero to its target
  std::chrono::steady_clock::time_point when{};
};

struct Shared {
  std::atomic<bool> overlay_on{false};    // [minimap] show_minimap, `minimap overlay on|off`
  std::atomic<bool> check_wanted{false};  // `minimap check`
  std::mutex mu;
  Snapshot snapshot;  // under mu
};

inline Shared& State() {
  static Shared s;
  return s;
}

}  // namespace fable2::minimap
