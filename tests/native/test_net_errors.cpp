// The rule that keeps Fable II's online receive loop alive
// (src/core/net_errors.h): which error a failed non-blocking receive is
// reported as, and the one-shot slot it travels in. No game or sockets needed.
//
// The loop these numbers are for is in src/core/net_online.h: 997 means "still
// outstanding, wait", 10040 and 10054 mean "retry", and anything else makes the
// game shut its own network stack down.
#include <cstdint>
#include <thread>

#include "catch_amalgamated.hpp"
#include "net_errors.h"

using namespace fable2::net;

TEST_CASE("which error a failed receive is reported as") {
  SECTION("nothing has arrived yet is pending, not a failure") {
    CHECK(ErrorToReport(kWsaEWouldBlock) == kErrorIoPending);
  }

  SECTION("the runtime's silence means the same thing") {
    // Its WSARecvFrom returns -1 without setting any error at all, which is
    // the whole reason this exists.
    CHECK(ErrorToReport(0) == kErrorIoPending);
  }

  SECTION("a real failure passes straight through") {
    CHECK(ErrorToReport(10040) == 10040u);  // WSAEMSGSIZE: the loop retries
    CHECK(ErrorToReport(10054) == 10054u);  // WSAECONNRESET: the loop retries
    CHECK(ErrorToReport(10038) == 10038u);  // WSAENOTSOCK: genuinely broken
    CHECK(ErrorToReport(10022) == 10022u);  // WSAEINVAL
  }

  SECTION("pending is never turned into something else") {
    CHECK(ErrorToReport(kErrorIoPending) == kErrorIoPending);
  }
}

TEST_CASE("the slot the error travels in") {
  SECTION("nothing armed means nothing to answer") {
    uint32_t error = 0xDEAD;
    CHECK_FALSE(ConsumeError(error));
    CHECK(error == 0xDEADu);  // left alone, so the caller falls back
  }

  SECTION("an armed error is answered exactly once") {
    uint32_t error = 0;
    ArmError(kErrorIoPending);
    REQUIRE(ConsumeError(error));
    CHECK(error == kErrorIoPending);
    CHECK_FALSE(ConsumeError(error));
  }

  SECTION("arming twice keeps the newer error, never a queue") {
    uint32_t error = 0;
    ArmError(10054);
    ArmError(kErrorIoPending);
    REQUIRE(ConsumeError(error));
    CHECK(error == kErrorIoPending);
    CHECK_FALSE(ConsumeError(error));
  }

  SECTION("one thread's error is invisible to another") {
    // The net layer has its own thread, and the last-error this stands in for
    // is per-thread on the console too.
    ArmError(kErrorIoPending);
    bool armed_elsewhere = true;
    uint32_t seen = 0;
    std::thread other([&] { armed_elsewhere = ConsumeError(seen); });
    other.join();
    CHECK_FALSE(armed_elsewhere);
    uint32_t mine = 0;
    CHECK(ConsumeError(mine));  // still here on the thread that armed it
    CHECK(mine == kErrorIoPending);
  }
}

TEST_CASE("pointers the game would follow") {
  CHECK_FALSE(Ptr(0));
  CHECK_FALSE(Ptr(0xFFFF));  // page zero: never read
  CHECK(Ptr(0x10000));
  CHECK(Ptr(0x82000000));  // the image
  CHECK(Ptr(0x70000000));  // a guest stack
}
