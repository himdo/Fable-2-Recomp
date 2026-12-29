// fable2_bench_scenes.h - the scenes the benchmark can play
// (docs/feature/benchmark/technical.md). What a scene needs inside the game is
// in src/lua/bench_stage.lua, under the same id.
//
// Standard library only.
#pragma once

#include <cmath>
#include <numbers>
#include <utility>
#include <vector>

#include "fable2_bench_films.h"
#include "fable2_bench_run.h"

namespace fable2::bench {

// Bowerstone Market at noon with nobody in it: the city gate, the statue, the
// bridge, the clock tower and into the tavern.
inline Scene MarketTour() {
  return {"market",
          1,
          "Game_Benchmark_Scene_Market",
          {{115.800, 108.080, 41.220, 0.40, -8.00},
           {116.240, 121.640, 43.670, -1.60, -0.90},
           {116.930, 146.150, 43.310, -1.60, -0.90},
           {116.850, 159.830, 51.400, 0.90, -5.30},
           {116.340, 186.370, 46.970, 0.40, -8.60},
           {116.920, 230.720, 43.460, -0.40, -4.30},
           {117.400, 256.830, 42.740, -0.20, -1.60},
           {117.340, 285.880, 42.130, 1.10, -0.10}}};
}

// Guards in Memory Lane, five more at a time: what does a crowd cost? The
// camera hangs still above the hero, with all twenty places in view, so the
// guards are the only thing that changes.
inline Scene CrowdTest() {
  Scene scene{"crowd", 1, "Game_Benchmark_Scene_Crowd", {{97.74, 109.35, 21.50, 74.90, -12.00}}};
  scene.lap_seconds = 20.0;
  scene.laps = 1;
  scene.crowd = {0, 5, 10, 15, 20};
  return scene;
}

// A flight along the roads of a region, with its own people in it.
inline Scene Film(std::string id, const char* name_key, const std::vector<CameraPoint>& route) {
  Scene scene{std::move(id), 1, name_key, route};
  scene.lap_seconds = static_cast<double>(route.size() - 1);
  scene.living = true;
  return scene;
}

// Two sides of creatures that fight around (x, y), with the ground at `ground`.
// The camera circles them once a lap, 5 m up, and looks at the middle. The game's
// own rays found nothing in the way at these radii.
inline Scene Battle(std::string id, const char* name_key, double x, double y, double ground,
                    double radius) {
  constexpr double kHeight = 5.0, kLookAt = 1.0;
  constexpr int kPoints = 16;
  const double pitch = std::atan2(kLookAt - kHeight, radius) * 180.0 / std::numbers::pi;
  Scene scene{std::move(id), 1, name_key, {}};
  for (int i = 0; i <= kPoints; ++i) {
    const double angle = 2.0 * std::numbers::pi * i / kPoints;
    scene.route.push_back({x + radius * std::cos(angle), y + radius * std::sin(angle),
                           ground + kHeight, 90.0 + 360.0 * i / kPoints, pitch});
  }
  scene.living = true;
  return scene;
}

inline std::vector<Scene> Scenes() {
  return {MarketTour(),
          CrowdTest(),
          Film("bowerstone", "Game_Benchmark_Scene_Bowerstone", films::kBowerstone),
          Film("oldtown", "Game_Benchmark_Scene_OldTown", films::kOldTown),
          Film("bloodstone", "Game_Benchmark_Scene_Bloodstone", films::kBloodstone),
          Film("bowerlake", "Game_Benchmark_Scene_BowerLake", films::kBowerLake),
          Film("brightwood", "Game_Benchmark_Scene_Brightwood", films::kBrightwood),
          Film("wraithmarsh", "Game_Benchmark_Scene_Wraithmarsh", films::kWraithmarsh),
          Battle("bowerlake-battle", "Game_Benchmark_Scene_BowerLakeBattle", 182.0, 98.0, 31.0, 11.0),
          Battle("brightwood-battle", "Game_Benchmark_Scene_BrightwoodBattle", 51.0, 270.0, 25.9, 8.0),
          Battle("wraithmarsh-battle", "Game_Benchmark_Scene_WraithmarshBattle", 276.0, 176.0, 20.4, 11.0)};
}

}  // namespace fable2::bench
