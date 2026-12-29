#include "catch_amalgamated.hpp"
#include "core/hotfunc/lua/string_dispatch.h"

#include <array>
#include <cstdint>

TEST_CASE("World Lua dispatch accepts only plain table and string reads", "[lua]") {
  std::array<uint32_t, 512> ram{};
  auto load = [&](uint32_t addr) { return ram.at(addr / 4); };
  auto store = [&](uint32_t addr, uint32_t v) { ram.at(addr / 4) = v; };
  auto store64 = [&](uint32_t addr, uint64_t v) {
    store(addr, uint32_t(v >> 32));
    store(addr + 4, uint32_t(v));
  };
  constexpr uint32_t obj = 0x10, key = 0x20, table = 0x80, str = 0xb0;
  constexpr uint32_t node = 0x100, tail = 0x114, dst = 0x200;
  store(obj, table);
  store(obj + 4, 5);
  store(key, str);
  store(key + 4, 4);
  store(table + 8, 1);
  store(table + 20, node);
  store(node + 16, tail);
  store(tail, 0x12345678);
  store(tail + 4, 3);
  store(tail + 8, str);
  store(tail + 12, 4);

  using namespace fable2::lua;
  REQUIRE(PlainStringRead(obj, key, load));
  store(table + 12, 0xc0);
  REQUIRE_FALSE(PlainStringRead(obj, key, load));
  store(table + 12, 0);
  store(key + 4, 3);
  REQUIRE_FALSE(PlainStringRead(obj, key, load));
  store(key + 4, 4);
  store(obj + 4, 7);
  REQUIRE_FALSE(PlainStringRead(obj, key, load));
  store(obj + 4, 5);

  PPCContext ctx{};
  ctx.r1.u64 = 0x700;
  ctx.r4.u64 = obj;
  ctx.r5.u64 = key;
  ctx.r6.u64 = dst;
  ReadString(ctx, load, store, store64);
  REQUIRE(load(dst) == 0x12345678);
  REQUIRE(load(dst + 4) == 3);
  REQUIRE(ctx.r3.u64 == tail);
  REQUIRE(ctx.r4.u64 == str);
  REQUIRE(ctx.r10.u64 == 3);
  REQUIRE(ctx.r11.u64 == 0x12345678);
  REQUIRE(load(0x700 - 160) == 0x700);
  REQUIRE(load(0x700 - 272) == 0x700 - 160);

  SECTION("nil leaves the null metatable in r3") {
    store(tail + 4, 0);
    ctx.r4.u64 = obj;
    ReadString(ctx, load, store, store64);
    REQUIRE(load(dst + 4) == 0);
    REQUIRE(ctx.r3.u64 == 0);
    REQUIRE(ctx.cr6.eq);
  }

  SECTION("an overlapping result sees the preceding word store") {
    ctx.r4.u64 = obj;
    ctx.r6.u64 = tail + 4;
    ReadString(ctx, load, store, store64);
    REQUIRE(load(tail + 8) == 0x12345678);
  }
}
