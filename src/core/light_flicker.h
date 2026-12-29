#pragma once

#include <chrono>
#include <cmath>
#include <cstdint>

namespace fable2::lighting {

// The light update writes multipliers relative to 1. Apply this to its
// clamped brightness and variable reach only, before camera distance fade.
// Never scale the evolving random state or feed the result into the next tick.
constexpr float HalfModulation(double factor) noexcept {
  return static_cast<float>((1.0 + factor) * 0.5);
}

namespace detail {
// Stateless per-light noise. The address supplies a phase, never a pointer
// to retained state. No allocation, locks or frame counter on the render path.
constexpr uint32_t Mix(uint32_t x) noexcept {
  x ^= x >> 16;
  x *= 0x7feb352du;
  x ^= x >> 15;
  x *= 0x846ca68bu;
  return x ^ (x >> 16);
}

struct Knot {
  uint64_t ms;
  double value;
};

// Every 2500 ms slot contains one target in its first 500 ms. Consecutive
// targets are thus always 2000..3000 ms apart, even across a missed frame.
constexpr Knot Target(uint32_t key, uint64_t slot) noexcept {
  const auto bits = Mix(key + static_cast<uint32_t>(slot));
  return {2500 * slot + ((bits >> 16) % 501),
          (bits & 65535u) * (2.0 / 65535.0) - 1.0};
}

constexpr double Curve(uint32_t light, uint64_t elapsed_ms) noexcept {
  const auto key = Mix(light);
  const auto time = elapsed_ms + 2500 + key % 2500;
  auto slot = time / 2500;
  auto left = Target(key, slot);
  if (left.ms > time) {
    --slot;
    left = Target(key, slot);
  }
  const auto right = Target(key, slot + 1);
  const double t = double(time - left.ms) / double(right.ms - left.ms);
  return left.value + (right.value - left.value) * (t * t * (3.0 - 2.0 * t));
}
}  // namespace detail

inline double RealtimeSample(uint32_t light, double state, double rate,
                             double brightness, double reach) noexcept {
  if (!(rate > 0.0) || (brightness == 0.0 && reach == 0.0)) return state;
  using namespace std::chrono;
  const auto now = duration_cast<milliseconds>(steady_clock::now().time_since_epoch());
  // A filter with gain a and retention 1-a has steady-state variance
  // a/(2-a) times the input variance for independent samples. Use that
  // ratio for the target depths. Interpolation smooths them further.
  const double depth = rate < 1.0 ? std::sqrt(rate / (2.0 - rate)) : 1.0;
  return depth * detail::Curve(light, static_cast<uint64_t>(now.count()));
}

}  // namespace fable2::lighting
