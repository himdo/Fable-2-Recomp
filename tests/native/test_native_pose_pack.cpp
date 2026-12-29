#include "catch_amalgamated.hpp"
#include "core/hotfunc/render/pose_pack.h"

#include <array>
#include <cstdint>

TEST_CASE("Pose packing truncates and keeps the sign on zeros and overflows", "[pose]") {
  using fable2::pose::PackRow;
  uint16_t dst[8];
  const uint32_t usual[] = {0x80000000, 0x3f801fff, 0xc0000000, 0x477fe000};
  PackRow(dst, usual);
  for (unsigned i = 0; i < 4; ++i) REQUIRE(dst[i] == 0);
  REQUIRE(dst[4] == 0x8000);
  REQUIRE(dst[5] == 0x3c00);
  REQUIRE(dst[6] == 0xc000);
  REQUIRE(dst[7] == 0x7bff);

  const uint32_t special[] = {0x477fe001, 0xff800000, 0x7fc00001, 0xff800001};
  PackRow(dst, special);
  REQUIRE(dst[4] == 0x7fff);
  REQUIRE(dst[5] == 0xffff);
  REQUIRE(dst[6] == 0x7fff);
  REQUIRE(dst[7] == 0xffff);

  const uint32_t tiny[] = {0x337fffff, 0xb3800000, 0x387fffff, 0x38800000};
  PackRow(dst, tiny);
  REQUIRE(dst[4] == 0);
  REQUIRE(dst[5] == 0x8001);
  REQUIRE(dst[6] == 0x03ff);
  REQUIRE(dst[7] == 0x0400);
}

TEST_CASE("Pose rows match scalar packing across exponent and mantissa boundaries", "[pose]") {
  for (uint32_t high = 0; high < 65536; ++high) {
    uint32_t x = high << 16;
    const uint32_t src[] = {x, x | 0x1fff, x | 0x2000, x | 0xffff};
    uint16_t dst[8];
    fable2::pose::PackRow(dst, src);
    for (unsigned i = 0; i < 4; ++i) {
      if (dst[i] || dst[i + 4] != fable2::pose::PackComponent(src[i])) {
        CAPTURE(high, i);
        FAIL("Packed row differs from scalar conversion");
      }
    }
  }
  SUCCEED();
}
