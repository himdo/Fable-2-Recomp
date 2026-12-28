// fable2_bench_scenes.h - the scenes the benchmark can play
// (docs/feature/benchmark/technical.md). What a scene needs inside the game is
// in src/lua/bench_stage.lua, under the same id.
//
// Standard library only.
#pragma once

#include <vector>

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

inline std::vector<Scene> Scenes() { return {MarketTour()}; }

}  // namespace fable2::bench
