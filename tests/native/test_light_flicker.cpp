#include "catch_amalgamated.hpp"
#include "light_flicker.h"

TEST_CASE("Light flicker halves both excursions around the authored value") {
  using fable2::lighting::HalfModulation;
  CHECK(HalfModulation(1.0) == 1.0f);
  CHECK(HalfModulation(0.0) == 0.5f);
  CHECK(HalfModulation(2.0) == 1.5f);
  for (int step = -128; step <= 128; ++step) {
    const double state = step / 128.0;
    for (double strength : {0.0, 0.125, 0.5, 1.0}) {
      const auto scaled = HalfModulation(1.0 + strength * state);
      CHECK(2.0 * (scaled - 1.0) == strength * state);
    }
  }
}

TEST_CASE("Independent light targets use monotonic time and meet continuously") {
  namespace light = fable2::lighting;
  for (uint32_t id : {0x81000000u, 0x81000200u, 0xe0008400u}) {
    const auto key = light::detail::Mix(id);
    const auto phase = 2500 + key % 2500;
    for (uint64_t slot = 2; slot < 100; ++slot) {
      const auto a = light::detail::Target(key, slot);
      const auto b = light::detail::Target(key, slot + 1);
      const auto span = b.ms - a.ms;
      CHECK(span >= 2000);
      CHECK(span <= 3000);
      const auto at = a.ms - phase;
      CHECK(light::detail::Curve(id, at) == a.value);
      CHECK(std::abs(light::detail::Curve(id, at - 1) - a.value) < 0.000002);
      CHECK(std::abs(light::detail::Curve(id, at + 1) - a.value) < 0.000002);
      const auto mid = light::detail::Curve(id, at + span / 2);
      CHECK(std::abs(mid - (a.value + b.value) * 0.5) < 0.001);
    }
  }
  CHECK(light::detail::Curve(0x81000000u, 3000) != light::detail::Curve(0x81000200u, 3000));
  CHECK(light::RealtimeSample(1, -0.25, 0, 1, 1) == -0.25);
  CHECK(light::RealtimeSample(1, 0.125, 0.5, 0, 0) == 0.125);
  CHECK(std::abs(light::RealtimeSample(1, 0.5, 0.1, 1, 1)) <= std::sqrt(0.1 / 1.9));
}
