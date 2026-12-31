#include "catch_amalgamated.hpp"
#include "core/hotfunc/render/constant_packets.h"

#include <array>
#include <cstdint>

using namespace fable2::gpu;

TEST_CASE("Constant runs consume a high-bit-first mask including the full width", "[packets]") {
  uint64_t all = ~uint64_t(0);
  auto run = Next(all);
  REQUIRE(run.skip == 0);
  REQUIRE(run.count == 64);
  REQUIRE(all == 0);

  uint64_t mask = 0x3800000000000003ull;
  run = Next(mask);
  REQUIRE(run.skip == 2);
  REQUIRE(run.count == 3);
  run = Next(mask);
  REQUIRE(run.skip == 57);
  REQUIRE(run.count == 2);
  REQUIRE(mask == 0);
}

TEST_CASE("Packet range guards reject refills, state overlap and mapping changes", "[packets]") {
  REQUIRE(Fits(3, 64, 0x1000, 0x3000, 0x8000, 0x9000));
  REQUIRE_FALSE(Fits(0, 24, 0x1000, 0x3000, 0x8000, 0x9000));
  REQUIRE_FALSE(Fits(3, 64, 0x1000, 0x3000, 0x8000, 0x8080));
  REQUIRE_FALSE(Fits(3, 24, 0x1000, 0x3000, 0x1020, 0x2000));
  REQUIRE_FALSE(Fits(3, 64, 0x1000, 0xdffffff0, 0x8000, 0x9000));
  REQUIRE_FALSE(Fits(3, 24, 0x1000, 0x3000, 0xdffffff0, 0xe0001000));
  REQUIRE_FALSE(Linear(0xfffffff0u, 32));
}

template <unsigned Size>
static void CheckTransfer() {
  std::array<uint8_t, 512> actual{}, expected{};
  for (unsigned shift = 0; shift <= Size; shift += 4) {
    for (unsigned j = 0; j < actual.size(); ++j) actual[j] = expected[j] = uint8_t(j);
    std::array<uint8_t, Size> last{}, reference{};
    for (unsigned block = 0; block < 4; ++block) {
      for (unsigned j = 0; j < Size; ++j) reference[j] = expected[block * Size + j];
      for (unsigned j = 0; j < Size; ++j) expected[shift + block * Size + j] = reference[j];
    }
    Transfer<Size>(actual.data() + shift, actual.data(), 4, last.data());
    REQUIRE(actual == expected);
    REQUIRE(last == reference);
  }
}

TEST_CASE("Overlapping packets read each block before its own stores", "[packets]") {
  CheckTransfer<24>();
  CheckTransfer<64>();
}
