// fable_2 - Co-op gate: is a game running (rather than Fable 2's front end)?
//
// In co-op player 2's device is routed to guest user 1
// (src/input/device_routing.h). Fable 2's front end cannot cope with a
// non-primary guest user driving it: a press arriving as user 1 at the main
// menu is exactly what the SDK's primary-slot remap
// (FABLE2_PRIMARY_SLOT_REMAP, thirdparty/rexglue-sdk/src/kernel/xam/xam_input.cpp)
// was added to prevent, and that remap has to be switched off in co-op
// because it fights the per-player routing. Rather than let player 2 exist
// everywhere and warn the player about the black main menu, player 2's device
// reports not connected until a game is running.
//
// The samples come from the GameWorldState_Update_821D43D8 override in
// src/core/fable2_photo_mode.h, which publishes photo mode's own
// world_is_top() predicate here: the world state is on top of the game-state
// stack, i.e. the world is updating and nothing is over it.
//
// What this gate must NOT do is treat "something is over the world" as "player
// 2 has left": the co-op join screen itself is one of those somethings. Fable 2
// shows it over the world when the second player presses Start (choose your own
// profile, or play with player 1's heroes), and so are the pause menu, the map,
// the inventory, dialogue and the cutscenes. Dropping player 2's controller
// there is indistinguishable from unplugging it, which is why the screen asking
// player 2 to choose could not be operated by player 2 at all
// (docs/feature/enable-coop/). So the first world-on-top sample LATCHES
// "a game is running", and only two things clear it again:
//
//   - Game_QuitToFrontEnd_8233CAC8 (its override calls NoteLeftGameplay()):
//     the game's single entry point into the front-end transition, used by
//     Quit and Save-and-Quit from the pause menu and by the frame loop.
//   - the world update going quiet for kPumpStaleMs: a backstop for any other
//     route back to the menu. It is deliberately far longer than a region
//     load, a cutscene or a browse through the menus, because none of those
//     may disconnect player 2.
//
// Header-only and dependency-free (std only), so tests/native/test_coop_routing.cpp
// builds it on its own.
#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>

namespace fable2::coop {

// With no world-update sample for this long, no game is running any more
// (the world state is gone, or the guest thread that pumps it is). The
// sampling interval is 250 ms (kSampleIntervalMs in fable2_photo_mode.h), so
// this is 240 missed samples: long enough that a region load, a long
// cutscene or a slow frame cannot reach it, short enough that a session that
// ends up back in the front end without going through
// Game_QuitToFrontEnd_8233CAC8 still disconnects player 2 within a minute.
inline constexpr int64_t kPumpStaleMs = 60000;

inline int64_t NowMs() {
  using namespace std::chrono;
  return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

namespace detail {
// NowMs() of the last world-update sample of any kind, or 0 when none has
// arrived (or since the latch was cleared). "The world update is being
// pumped", not "the world is on top".
inline std::atomic<int64_t>& last_sample_ms() {
  static std::atomic<int64_t> value{0};
  return value;
}

// Latched by the first sample that saw the world on top; cleared by
// NoteLeftGameplay(). "A game is running", as opposed to the front end.
inline std::atomic<bool>& in_game() {
  static std::atomic<bool> value{false};
  return value;
}
}  // namespace detail

// Record one sample of the world state's update. Called from the world-update
// override on the guest thread; `world_on_top` is world_is_top()'s result.
inline void NoteWorldSample(bool world_on_top, int64_t now_ms) {
  detail::last_sample_ms().store(now_ms, std::memory_order_relaxed);
  if (world_on_top) detail::in_game().store(true, std::memory_order_relaxed);
}

// The game is on its way back to the front end: player 2 stops existing until
// the next game. Called from the Game_QuitToFrontEnd_8233CAC8 override on the
// guest thread.
inline void NoteLeftGameplay() {
  detail::in_game().store(false, std::memory_order_relaxed);
  detail::last_sample_ms().store(0, std::memory_order_relaxed);
}

// True while a game is running: the world has been on top at least once and
// its update is still being pumped. Safe from any thread; called from the
// input poll (a different thread from the sampler).
inline bool GameplayActive(int64_t now_ms) {
  if (!detail::in_game().load(std::memory_order_relaxed)) return false;
  const int64_t last = detail::last_sample_ms().load(std::memory_order_relaxed);
  return last != 0 && now_ms - last < kPumpStaleMs;
}

inline void NoteWorldSample(bool world_on_top) { NoteWorldSample(world_on_top, NowMs()); }
inline bool GameplayActive() { return GameplayActive(NowMs()); }

// Forget every sample. For the native test; also makes "never sampled" an
// explicit state rather than something only a fresh process can reach.
inline void Reset() { NoteLeftGameplay(); }

}  // namespace fable2::coop
