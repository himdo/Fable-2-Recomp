// fable_2 - What the minimap's three parts share: the console switches it, the world
// thread (fable2_minimap.h) fills the snapshot, the UI thread (minimap_dialog.h) draws it.
#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <mutex>
#include <string_view>
#include <vector>

#include "minimap_math.h"
#include "minimap_trail.h"

namespace fable2::minimap {

// What the minimap can show on the picture, each with its own switch: a `[minimap]` setting
// and `minimap <name> on|off` in the console.
enum class Element : uint32_t { kArrow, kTrail, kShops, kMerchants, kVillagers, kEnemies };

inline constexpr std::string_view kElementNames[] = {"arrow", "trail", "shops", "merchants", "villagers", "enemies"};

constexpr uint32_t Bit(Element e) { return 1u << uint32_t(e); }

// A dot on the map.
struct Mark {
  Element kind;
  Place at;
};

struct Snapshot {
  LevelMap level;
  float x = 0, y = 0;                // the hero's position
  float facing_x = 0, facing_y = 1;  // and direction, in the world
  bool cutscene = false;             // a foreground cutscene is playing: don't draw
  bool quick_menu = false;           // the expression wheel is open: don't draw either
  std::vector<Place> trail;          // the line to the glowing trail's target, from the hero
  std::vector<Mark> marks;           // shops and people
  std::chrono::steady_clock::time_point when{};
};

struct Shared {
  std::atomic<bool> overlay_on{false};    // [minimap] show_minimap, `minimap overlay on|off`
  std::atomic<uint32_t> elements{0};      // Bit()s of what to show, from [minimap] and the console
  std::atomic<bool> check_wanted{false};  // `minimap check`
  bool Shows(Element e) const { return (elements.load() & Bit(e)) != 0; }
  std::mutex mu;
  Snapshot snapshot;  // under mu
};

inline Shared& State() {
  static Shared s;
  return s;
}

}  // namespace fable2::minimap
