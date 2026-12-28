// fable2_bench_scenes.h - the scenes the benchmark can play
// (docs/feature/benchmark/technical.md). What a scene needs inside the game is
// in src/lua/bench_stage.lua, under the same id.
//
// Standard library only.
#pragma once

#include <vector>

#include "fable2_bench_run.h"

namespace fable2::bench {

inline std::vector<Scene> Scenes() { return {}; }

}  // namespace fable2::bench
