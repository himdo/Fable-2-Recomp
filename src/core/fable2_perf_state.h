// fable2_perf_state.h - what the game is doing, for the performance session log.
//
// The session writer (fable2_perf_session.h) tags every recorded frame with a
// state, so the gameplay numbers leave out menus, loading and photo mode
// (fable2_perf_metrics.h's GameState):
//
//   G  the world is on top of the game-state stack: playing;
//   M  the world is updating, but something is over it (pause, map,
//      inventory, dialogue, cutscenes);
//   O  the world isn't updating at all (front end, loading screens);
//   P  photo mode is on.
//
// The samples come from the GameWorldState_Update_821D43D8 override in
// src/core/fable2_photo_mode.h, the same throttled world_is_top() check the
// co-op gate (src/input/coop_gate.h) uses; it samples for this log only while
// the writer runs (Wanted()). The writer reads Current() from its own thread.
//
// Header-only and dependency-free (std only), so tests/native/test_perf_metrics.cpp
// builds it on its own.
#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>

#include "fable2_perf_metrics.h"

namespace fable2::perfstate {

// A world update that hasn't been sampled for this long isn't running: the
// samples come every 250 ms while it is.
inline constexpr int64_t kStaleMs = 1000;

namespace detail {
inline std::atomic<bool>& wanted() {
  static std::atomic<bool> value{false};
  return value;
}
inline std::atomic<int64_t>& last_sample_ms() {
  static std::atomic<int64_t> value{0};
  return value;
}
inline std::atomic<bool>& world_on_top() {
  static std::atomic<bool> value{false};
  return value;
}
inline std::atomic<bool>& photo_mode() {
  static std::atomic<bool> value{false};
  return value;
}
}  // namespace detail

inline int64_t NowMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(
             std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

// Whether the world update should sample for this log: true while the session
// writer runs.
inline bool Wanted() { return detail::wanted().load(std::memory_order_relaxed); }
inline void SetWanted(bool wanted) { detail::wanted().store(wanted, std::memory_order_relaxed); }

// One sample, from the world-update override on the guest thread.
inline void NoteWorldSample(bool world_on_top, bool photo_mode, int64_t now_ms) {
  detail::world_on_top().store(world_on_top, std::memory_order_relaxed);
  detail::photo_mode().store(photo_mode, std::memory_order_relaxed);
  detail::last_sample_ms().store(now_ms, std::memory_order_relaxed);
}

// The state now, from any thread.
inline perf::GameState Current(int64_t now_ms) {
  const int64_t last = detail::last_sample_ms().load(std::memory_order_relaxed);
  if (last == 0 || now_ms - last >= kStaleMs) return perf::GameState::kOther;
  if (detail::photo_mode().load(std::memory_order_relaxed)) return perf::GameState::kPhotoMode;
  return detail::world_on_top().load(std::memory_order_relaxed) ? perf::GameState::kGameplay
                                                                : perf::GameState::kMenu;
}
inline perf::GameState Current() { return Current(NowMs()); }

// Forget every sample (the native test; a new session).
inline void Reset() {
  detail::last_sample_ms().store(0, std::memory_order_relaxed);
  detail::world_on_top().store(false, std::memory_order_relaxed);
  detail::photo_mode().store(false, std::memory_order_relaxed);
}

}  // namespace fable2::perfstate
