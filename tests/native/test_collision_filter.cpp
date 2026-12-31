#include "catch_amalgamated.hpp"
#include "core/hotfunc/physics/collision_filter.h"

TEST_CASE("A shared system checks exclusions in both directions", "[physics]") {
  PPCContext ctx{};
  ctx.r9.u64 = 99;
  ctx.r10.u64 = 88;
  ctx.xer.so = 1;
  for (uint32_t a : {0u, 1u, 31u}) {
    for (uint32_t b : {0u, 2u, 31u}) {
      ctx.r5.u64 = 0x80018000u | (1u << 5) | (a << 10);
      ctx.r6.u64 = 0x80010000u | (2u << 5) | (b << 10);
      const bool expected = a != 2 && b != 1;
      unsigned writes = 0;
      fable2::collision::CheckPair(ctx, [](uint32_t) -> uint32_t {
        FAIL("Shared systems must not touch the layer table");
        return 0;
      }, [&](uint32_t, uint8_t value) {
        ++writes;
        CHECK(value == expected);
      });
      CHECK(writes == 1);
      CHECK(ctx.cr6.raw() == (expected ? 5 : 3));
      CHECK(ctx.r9.u64 == 99);
      CHECK(ctx.r10.u64 == 88);
    }
  }
}

TEST_CASE("Layer reads precede overlapping result stores and see updates", "[physics]") {
  PPCContext ctx{};
  ctx.r4.u64 = 0xffffffd0u;
  ctx.r3.u64 = 128;
  ctx.r6.u64 = 31;
  for (uint32_t system : {0u, 1u}) {
    ctx.r5.u64 = (system << 16) | 31;
    for (uint32_t row : {0x80000000u, 0x7fffffffu}) {
      unsigned steps = 0;
      fable2::collision::CheckPair(ctx, [&](uint32_t address) {
        CHECK(steps == 0);
        ++steps;
        CHECK(address == 128);
        return row;
      }, [&](uint32_t address, uint8_t value) {
        CHECK(steps == 1);
        ++steps;
        CHECK(address == 128);
        CHECK(value == (row >> 31));
      });
      CHECK(steps == 2);
      CHECK(ctx.r9.u64 == 1);
      CHECK(ctx.r10.u64 == 0x80000000u);
      CHECK(ctx.r11.u64 == (row >> 31));
      CHECK(ctx.cr6.raw() == (system ? 4 : 2));
    }
  }
}
