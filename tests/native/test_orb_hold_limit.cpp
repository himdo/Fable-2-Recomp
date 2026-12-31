#include "catch_amalgamated.hpp"
#include "orb_hold_limit.h"

using fable2::orbs::HoldClock;
using namespace std::chrono_literals;

namespace {
constexpr uint32_t kOrb = 0x42793670;
constexpr uint32_t kEntity = 0x41000000;
constexpr auto kTick = 66ms;

// Ticks until Tick() returns true, or 0 if it hasn't after `most` ticks.
int TicksToCollect(HoldClock& clock, HoldClock::Clock::time_point& now, double limit, int most,
                   uint32_t entity = kEntity) {
  for (int tick = 1; tick <= most; ++tick) {
    now += kTick;
    if (clock.Tick(kOrb, entity, limit, now)) return tick;
  }
  return 0;
}
}  // namespace

TEST_CASE("An orb is collected after the limit of unbroken absorbing") {
  HoldClock clock;
  auto now = HoldClock::Clock::now();
  SECTION("6 seconds is 90 ticks") { CHECK(TicksToCollect(clock, now, 6.0, 200) == 90); }
  SECTION("a fraction of a second counts") { CHECK(TicksToCollect(clock, now, 0.5, 200) == 8); }
}

TEST_CASE("A limit of 0 or less leaves the orb to the game") {
  HoldClock clock;
  auto now = HoldClock::Clock::now();
  CHECK(TicksToCollect(clock, now, 0.0, 1000) == 0);
  CHECK(TicksToCollect(clock, now, -1.0, 1000) == 0);
}

TEST_CASE("The count starts again") {
  HoldClock clock;
  auto now = HoldClock::Clock::now();
  REQUIRE(TicksToCollect(clock, now, 6.0, 89) == 0);
  SECTION("when absorbing stops") {
    clock.Forget(kOrb);
    CHECK(TicksToCollect(clock, now, 6.0, 200) == 90);
  }
  SECTION("when the ticks have a gap") {
    now += HoldClock::kMaxGap;
    CHECK(TicksToCollect(clock, now, 6.0, 200) == 90);
  }
  SECTION("when another orb takes the address") {
    CHECK(TicksToCollect(clock, now, 6.0, 200, kEntity + 4) == 90);
  }
}

TEST_CASE("Orbs are counted separately") {
  HoldClock clock;
  auto now = HoldClock::Clock::now();
  REQUIRE(TicksToCollect(clock, now, 6.0, 89) == 0);
  CHECK_FALSE(clock.Tick(kOrb + 0x50, kEntity + 4, 6.0, now));
  CHECK(clock.Tick(kOrb, kEntity, 6.0, now));
}
