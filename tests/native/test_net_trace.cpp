// The guest network trace's own logic (src/core/net_trace.h): how often a call
// site prints, and how the arguments it decodes are spelled. The overrides that
// use it (src/core/hotfunc/net/NetTrace.cpp) need a recompiled game to run, but
// everything here is pure and needs nothing.
#include <cstdint>
#include <string>

#include "catch_amalgamated.hpp"
#include "net_trace.h"

namespace {

using namespace fable2::net;

// How many of the first `total` calls at one site print.
int Printed(Site& site, int total, bool hot) {
  int printed = 0;
  for (int i = 0; i < total; ++i) {
    uint64_t calls = 0;
    if (Count(site, calls, hot)) ++printed;
  }
  return printed;
}

}  // namespace

TEST_CASE("how often a call site prints") {
  SECTION("a structural site prints every call") {
    Site site;
    CHECK(Printed(site, 1000, false) == 1000);
  }

  SECTION("a per-packet site prints its first calls and then one in kEvery") {
    Site site;
    // The first kFirst, plus one for each whole kEvery in the run.
    CHECK(Printed(site, 1000, true) == static_cast<int>(kFirst + 1000 / kEvery));
  }

  SECTION("the count is the call's own number, printing or not") {
    Site site;
    uint64_t first = 0;
    Count(site, first, true);
    CHECK(first == 1);
    for (int i = 0; i < 8; ++i) {
      uint64_t calls = 0;
      Count(site, calls, true);
      CHECK(calls == static_cast<uint64_t>(i) + 2);
    }
  }

  SECTION("the kEvery-th call prints even after the quiet stretch") {
    Site site;
    uint64_t calls = 0;
    bool printed_at_every = false;
    for (uint64_t i = 0; i < kEvery; ++i) printed_at_every = Count(site, calls, true);
    CHECK(calls == kEvery);
    CHECK(printed_at_every);
  }

  SECTION("sites count on their own") {
    Site one;
    Site two;
    uint64_t calls = 0;
    Count(one, calls, false);
    Count(one, calls, false);
    CHECK(calls == 2);
    Count(two, calls, false);
    CHECK(calls == 1);
  }
}

TEST_CASE("decoding what the game passed") {
  SECTION("an IN_ADDR is spelled in network byte order") {
    CHECK(InAddr(0x7F000001u) == "127.0.0.1");
    CHECK(InAddr(0xC0A80102u) == "192.168.1.2");
    CHECK(InAddr(0) == "0.0.0.0");
    CHECK(InAddr(0xFFFFFFFFu) == "255.255.255.255");
  }

  SECTION("the families, types and protocols the game uses are named") {
    CHECK(std::string(AddressFamily(2)) == "AF_INET");
    CHECK(std::string(SocketType(1)) == "SOCK_STREAM");
    CHECK(std::string(SocketType(2)) == "SOCK_DGRAM");
    // 254 is the 360's console-to-console protocol: the one worth spotting.
    CHECK(std::string(Protocol(254)) == "IPPROTO_VDP");
    CHECK(std::string(Protocol(17)) == "IPPROTO_UDP");
    CHECK(std::string(Protocol(6)) == "IPPROTO_TCP");
  }

  SECTION("anything else is marked unknown rather than named wrongly") {
    CHECK(std::string(AddressFamily(23)) == "AF_?");
    CHECK(std::string(SocketType(99)) == "SOCK_?");
    CHECK(std::string(Protocol(1)) == "IPPROTO_?");
  }
}
