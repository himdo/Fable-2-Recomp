// fable2_bench_scenes.h - the scenes the benchmark can play
// (docs/feature/benchmark/technical.md). What a scene needs inside the game is
// in src/lua/bench_stage.lua, under the same id.
//
// Standard library only.
#pragma once

#include <vector>

#include "fable2_bench_run.h"

namespace fable2::bench {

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

inline std::vector<Scene> Scenes() { return {CrowdTest()}; }

}  // namespace fable2::bench
