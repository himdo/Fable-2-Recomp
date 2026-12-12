// fable_2 - Startup timing log.
//
// One stderr line per startup phase, with the milliseconds elapsed since the
// first mark (process start is within a few ms of that). Added to find what
// the start-up delay is spent on (e.g. the white-window delay of the Linux
// release build). Always on: a process emits ~8 lines total.
//
// The SDK-side present happens in the GPU plugin, which is not rebuilt from
// this header's include path, so the last game-side mark is the first guest
// frame; anything after that is the present/video path.
#pragma once

#include <chrono>
#include <cstdio>

namespace fable2::startup {

inline int64_t NowMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(
             std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

// Prints "[startup] <elapsed> ms (abs <ms since boot>)  <what>" on stderr;
// the first call latches the zero point. The absolute value is printed too
// because the SDK-side marks (runtime / GPU plugin DSOs) have their own zero
// point; compare the abs values across DSOs.
inline void Mark(const char* what) {
  static const int64_t t0 = NowMs();
  const int64_t now = NowMs();
  std::fprintf(stderr, "[startup] %6lld ms (abs %lld)  %s\n",
               static_cast<long long>(now - t0), static_cast<long long>(now), what);
  std::fflush(stderr);
}

// Same line without the per-DSO elapsed value (for DSOs whose first mark is
// not the zero point, e.g. the runtime's first present).
inline void MarkAbs(const char* what) {
  const int64_t now = NowMs();
  std::fprintf(stderr, "[startup]        ? ms (abs %lld)  %s\n",
               static_cast<long long>(now), what);
  std::fflush(stderr);
}

}  // namespace fable2::startup