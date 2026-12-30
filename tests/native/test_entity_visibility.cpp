// Policy boundaries independent of the host renderer or the local game.
#include <bit>
#include <cstdint>
#include <limits>

#include "catch_amalgamated.hpp"
#include "core/hotfunc/entity/entity_visibility.h"

namespace {
using namespace fable2::visibility;

TEST_CASE("A visibility check is consumed once, apart from the refresh timestamp", "[entity]") {
  CHECK(NextCheck(42, 42, 0) == Check::AlreadyChecked);
  CHECK(NextCheck(41, 42, 0) == Check::AlreadyChecked);
  CHECK(NextCheck(42, 41, 37) == Check::CheckPhase);
  CHECK(NextCheck(42, 41, 36) == Check::Refresh);
  CHECK(NextCheck(1, UINT32_MAX, UINT32_MAX - 3) == Check::CheckPhase);
  CHECK(NextCheck(1, UINT32_MAX, UINT32_MAX - 4) == Check::Refresh);
  CHECK(NextCheck(0x80000000u, 0x7fffffffu, 5) == Check::AlreadyChecked);
}

TEST_CASE("The phase uses both actor words and selects exactly one frame in four", "[entity]") {
  for (uint32_t key : {0u, 1u, 251u, 9377u, 0x80000000u, 0xffffffffu}) {
    for (uint32_t second : {0u, 1u, 0x87654321u}) {
      const auto phase = ActorPhase(key, second);
      const auto expected = std::rotl((key | second) * 9377u + 9439u, 19) % 251u;
      CHECK(phase.offset == expected);
      unsigned refreshes = 0;
      for (uint32_t i = 0; i < 4; ++i) {
        const auto frame = UINT32_MAX - 1 + i;
        CHECK(phase.Due(frame) == ((frame + expected) % 4u == 0));
        refreshes += phase.Due(frame);
      }
      CHECK(refreshes == 1);
    }
  }
}

TEST_CASE("Recent and stale render timestamps keep their strict boundaries", "[entity]") {
  CHECK(Age(0, UINT32_MAX) == 1);
  CHECK(Age(UINT32_MAX, 0) == -1);
  CHECK(RenderHistory(-1, true) == Decision::Accept);
  CHECK(RenderHistory(3, true) == Decision::Accept);
  CHECK(RenderHistory(3, false) == Decision::UseCached);
  for (bool nearby : {true,false}) {
    CHECK(RenderHistory(4, nearby) == Decision::UseCached);
    CHECK(RenderHistory(30, nearby) == Decision::UseCached);
    CHECK(RenderHistory(31, nearby) == Decision::Reject);
  }
}
}  // namespace
