#pragma once

#include <chrono>
#include <cstdint>
#include <mutex>
#include <unordered_map>

namespace fable2::orbs {

// How long each experience orb has been absorbed without a break, counted in the game's own
// 15 Hz ticks. See docs/fix/xp_orbs_stuck/technical.md.
class HoldClock {
 public:
  using Clock = std::chrono::steady_clock;
  static constexpr double kTicksPerSecond = 15.0;
  // An orb that fused with another or was unloaded never reaches Forget(), and a new orb can
  // get its address. A longer gap than this between ticks means the count belongs to such an
  // orb, or that absorbing stopped, so it starts again.
  static constexpr std::chrono::milliseconds kMaxGap{500};

  // Counts one tick of absorbing `orb`, whose owner is `entity`. True once the count has
  // reached limit_seconds. Always false for a limit that isn't above 0.
  bool Tick(uint32_t orb, uint32_t entity, double limit_seconds, Clock::time_point now) {
    if (!(limit_seconds > 0.0)) return false;
    std::lock_guard lock(mutex_);
    Hold& hold = holds_[orb];
    if (hold.entity != entity || now - hold.last > kMaxGap) hold = {entity, 0, now};
    hold.last = now;
    return ++hold.ticks >= limit_seconds * kTicksPerSecond;
  }

  // The orb was collected, or absorbing stopped.
  void Forget(uint32_t orb) {
    std::lock_guard lock(mutex_);
    holds_.erase(orb);
  }

 private:
  struct Hold {
    uint32_t entity = 0;
    uint32_t ticks = 0;
    Clock::time_point last{};
  };
  std::mutex mutex_;
  std::unordered_map<uint32_t, Hold> holds_;  // by the orb component's address
};

}  // namespace fable2::orbs
