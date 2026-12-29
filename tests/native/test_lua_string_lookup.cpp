#include "catch_amalgamated.hpp"
#include "core/hotfunc/lua/string_lookup.h"

#include <array>
#include <cstdint>
#include <vector>

TEST_CASE("Lua string lookup visits one bucket chain once", "[lua]") {
  constexpr uint32_t table = 0x20, key = 0x40, buckets = 0x100;
  constexpr uint32_t head = buckets + 20 * 3, tail = 0x200;
  std::array<uint32_t, 256> words{};
  words[(table + 8) / 4] = 4;
  words[(table + 20) / 4] = buckets;
  words[(key + 8) / 4] = 7;
  words[(head + 12) / 4] = 4;
  words[(head + 8) / 4] = key;
  words[(head + 16) / 4] = tail;
  words[(tail + 12) / 4] = 4;
  words[(tail + 8) / 4] = key;
  PPCContext ctx{};
  ctx.r3.u64 = 0xFFFFFFFF00000000ull | table;
  ctx.r4.u64 = 0x1234567800000000ull | key;
  ctx.xer.so = 1;
  std::vector<uint32_t> reads;
  auto lookup = [&] {
    fable2::lua::FindString(ctx, [&](uint32_t address) {
      reads.push_back(address);
      return words.at(address / 4);
    });
    CHECK(ctx.r4.u64 == (0x1234567800000000ull | key));
    CHECK(ctx.r7.u64 == 15);
    CHECK(ctx.r8.u64 == 3);
    CHECK(ctx.r9.u64 == 12);
    CHECK(ctx.r10.u64 == buckets);
    CHECK(ctx.cr6.GetRaw() == 3);  // equal with XER.SO set
  };

  SECTION("a head hit never reads the next link") {
    lookup();
    CHECK(ctx.r3.u64 == head);
    CHECK(ctx.r11.u64 == key);
    const std::vector<uint32_t> expected{table + 8, key + 8, table + 20, head + 12, head + 8};
    CHECK(reads == expected);
  }
  SECTION("a non-string node with the right pointer is skipped") {
    words[(head + 12) / 4] = 3;
    lookup();
    CHECK(ctx.r3.u64 == tail);
    CHECK(ctx.r11.u64 == key);
    const std::vector<uint32_t> expected{table + 8, key + 8, table + 20, head + 12,
                                         head + 16, tail + 12, tail + 8};
    CHECK(reads == expected);
  }
  SECTION("a collision followed by a null link returns the sign-extended nil object") {
    words[(head + 8) / 4] = key + 4;
    words[(tail + 12) / 4] = 0;
    lookup();
    CHECK(ctx.r3.u64 == 0xFFFFFFFF82099760ull);
    CHECK(ctx.r11.u64 == 0xFFFFFFFF820A0000ull);
    const std::vector<uint32_t> expected{table + 8, key + 8, table + 20, head + 12,
                                         head + 8, head + 16, tail + 12, tail + 16};
    CHECK(reads == expected);
  }
}
