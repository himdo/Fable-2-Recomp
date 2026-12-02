// fable_2 - Co-op gate: is actual gameplay running?
//
// In co-op player 2's device is routed to guest user 1
// (src/input/device_routing.h). Fable 2's front end cannot cope with a
// non-primary guest user driving it: a press arriving as user 1 at the main
// menu is exactly what the SDK's primary-slot remap
// (FABLE2_PRIMARY_SLOT_REMAP, thirdparty/rexglue-sdk/src/kernel/xam/xam_input.cpp)
// was added to prevent, and that remap has to be switched off in co-op
// because it fights the per-player routing. Rather than let player 2 exist
// everywhere and warn the player about the black main menu, player 2's device
// simply reports not connected until gameplay is running.
//
// The signal is photo mode's own world_is_top() predicate -- the world state
// is on top of the game-state stack, i.e. not the front end, not a menu, not
// a loading screen -- sampled from the GameWorldState_Update override in
// src/core/fable2_photo_mode.h and published here. It decays
// (kSampleStaleMs), so quitting to the main menu disconnects player 2 again
// without needing a matching "left gameplay" sample.
//
// Header-only and dependency-free (std only), so tests/native/test_coop.cpp
// builds it on its own.
#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>

namespace fable2::coop {

// A sample older than this counts as "no longer gameplay". It must comfortably
// exceed the sampling interval in fable2_photo_mode.h (kSampleIntervalMs,
// 250 ms) so an ordinary frame-time spike or a long guest hitch cannot drop
// player 2's controller mid-fight.
inline constexpr int64_t kSampleStaleMs = 2000;

inline int64_t NowMs() {
  using namespace std::chrono;
  return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

namespace detail {
// NowMs() of the last sample that saw gameplay, or 0 when none has been seen
// yet. Only a `top == true` sample is recorded, so a stale timestamp means
// "not gameplay" and no second flag is needed.
inline std::atomic<int64_t>& last_gameplay_ms() {
  static std::atomic<int64_t> value{0};
  return value;
}
}  // namespace detail

// Record one sample. Called from the world-update override on the guest
// thread; `top` is world_is_top()'s result.
inline void NoteWorldTop(bool top, int64_t now_ms) {
  if (top) detail::last_gameplay_ms().store(now_ms, std::memory_order_relaxed);
}

// True when gameplay was seen within kSampleStaleMs. Safe from any thread;
// called from the input poll (a different thread from the sampler).
inline bool GameplayActive(int64_t now_ms) {
  const int64_t last = detail::last_gameplay_ms().load(std::memory_order_relaxed);
  return last != 0 && now_ms - last < kSampleStaleMs;
}

inline void NoteWorldTop(bool top) { NoteWorldTop(top, NowMs()); }
inline bool GameplayActive() { return GameplayActive(NowMs()); }

// Forget every sample. For the native test; also makes "never sampled" an
// explicit state rather than something only a fresh process can reach.
inline void Reset() { detail::last_gameplay_ms().store(0, std::memory_order_relaxed); }

}  // namespace fable2::coop
