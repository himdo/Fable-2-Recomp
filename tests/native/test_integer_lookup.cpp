#include "catch_amalgamated.hpp"
#include "core/hotfunc/lua/integer_lookup.h"

#include <array>
#include <bit>
#include <vector>

namespace {
struct Table {
  PPCContext ctx{};
  std::array<uint32_t, 256> words{};
  std::vector<uint32_t> reads;
  uint64_t spill = 0;
  unsigned stores = 0;

  void find(uint32_t key) {
    ctx.r1.u64 = 944;
    ctx.r3.u64 = 64;
    ctx.r4.u64 = 0xabcdef0000000000ull | key;
    fable2::lua::FindInteger(ctx, [&](uint32_t address) -> uint32_t {
      reads.push_back(address);
      if (address == 0x820994b4u) return 0;
      return words.at(address / 4);
    }, [&](uint32_t address) {
      CHECK(address == 928);
      return spill;
    }, [&](uint32_t address, uint32_t word) {
      CHECK(address == 928);
      ++stores;
      words.at(address / 4) = word;
    }, [&](uint32_t address, uint64_t value) {
      CHECK(address == 928);
      ++stores;
      spill = value;
    });
  }
};
}  // namespace

TEST_CASE("Integer array hits read only length and base", "[lua]") {
  for (uint32_t key : {1u, 32u, 0x20000000u}) {
    Table t;
    t.words[96 / 4] = key;
    t.words[80 / 4] = 0xfffffff8u;
    t.find(key);
    CHECK(t.reads == std::vector<uint32_t>{96, 80});
    CHECK(t.stores == 0);
    CHECK(t.ctx.cr6.lt);
    CHECK(t.ctx.r3.u64 == 0xfffffff8ull + (key << 3) - 8);
  }
}

TEST_CASE("Integer hash lookup respects tags, key precision and nil", "[lua]") {
  Table t;
  t.words[72 / 4] = 8;
  t.words[84 / 4] = 256;
  t.words[96 / 4] = 1;
  SECTION("zero goes straight to the first bucket") {
    t.words[268 / 4] = 3;
    t.find(0);
    CHECK(t.ctx.r3.u64 == 256);
    CHECK(t.reads == std::vector<uint32_t>{96, 0x820994b4u, 84, 268, 264});
  }
  SECTION("negative key follows a link past a non-number") {
    const uint32_t bits = std::bit_cast<uint32_t>(-1.0f);
    const uint32_t head = 256 + 20 * (bits % 7);
    t.words[(head + 12) / 4] = 4;
    t.words[(head + 16) / 4] = 512;
    t.words[524 / 4] = 3;
    t.words[520 / 4] = bits;
    t.find(0xffffffffu);
    CHECK(t.ctx.r3.u64 == 512);
    CHECK(t.spill == UINT64_MAX);
    CHECK(t.ctx.cr6.eq);
  }
  SECTION("large keys round to a float before hashing") {
    const uint32_t bits = std::bit_cast<uint32_t>(16777216.0f);
    const uint32_t head = 256 + 20 * (bits % 7);
    t.words[(head + 12) / 4] = 3;
    t.words[(head + 8) / 4] = bits;
    t.find(16777217);
    CHECK(t.ctx.r3.u64 == head);
    CHECK(t.words[928 / 4] == bits);
  }
  SECTION("end of chain returns the sign-extended nil address") {
    t.find(2);
    CHECK(t.ctx.r3.u64 == 0xffffffff82099760ull);
  }
  CHECK(t.stores == 2);
}
