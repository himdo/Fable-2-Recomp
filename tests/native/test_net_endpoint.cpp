// Where this machine and its co-op peer are, and the session id the two of them
// have to agree on (src/core/net_endpoint.h).
//
// The session id is here because of how it was wrong: the first version mixed
// the peer's address with this machine's *id* (a hash of the computer name), so
// two machines computed different values -- and every test run was one machine
// pointed at itself, where there is only one value and it agrees with itself.
// The property that catches that is symmetry, and it needs two addresses, so it
// is checked here rather than in a run. (Both live in net_endpoint.h: a session
// id is a function of two addresses, which is that header's subject -- writing
// the invite structure, which needs guest memory, stays in net_invite.h.)
#include <cstdint>
#include <set>
#include <string>

#include "catch_amalgamated.hpp"
#include "net_endpoint.h"

using namespace fable2::net;

namespace {

// 1.2.3.4 as ParsePeer returns it: host byte order, high byte first.
constexpr uint32_t Address(uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
  return (a << 24) | (b << 16) | (c << 8) | d;
}

}  // namespace

TEST_CASE("reading a peer out of the setting") {
  SECTION("an address on its own takes the default port") {
    const Peer peer = ParsePeer("192.168.0.12");
    REQUIRE(peer.valid);
    CHECK(peer.address == Address(192, 168, 0, 12));
    CHECK(peer.port == kDefaultPeerPort);
  }

  SECTION("an address with a port") {
    const Peer peer = ParsePeer("10.0.0.7:1011");
    REQUIRE(peer.valid);
    CHECK(peer.address == Address(10, 0, 0, 7));
    CHECK(peer.port == 1011);
  }

  SECTION("the edges of what is still an address") {
    CHECK(ParsePeer("0.0.0.0").valid);
    CHECK(ParsePeer("255.255.255.255").valid);
    CHECK(ParsePeer("127.0.0.1:65535").valid);
  }

  SECTION("anything else is not a peer, rather than a guess") {
    // A person types this setting, so a wrong one has to be refused loudly
    // (the launcher and the `coop` command both say so) instead of becoming
    // some other machine's address.
    for (const char* text : {"", "   ", "localhost", "my-pc", "192.168.0",
                             "192.168.0.12.4", "256.1.1.1", "1.2.3.4:", "1.2.3.4:0",
                             "1.2.3.4:70000", "1.2.3.4:abc", "1.2.3.4 ", " 1.2.3.4",
                             "1.2.3.-4", "0x7f.0.0.1", "::1"}) {
      CHECK_FALSE(ParsePeer(text).valid);
    }
  }
}

TEST_CASE("an address printed back") {
  CHECK(AddressText(Address(192, 168, 0, 12)) == "192.168.0.12");
  CHECK(AddressText(Address(127, 0, 0, 1)) == "127.0.0.1");
  CHECK(AddressText(Address(255, 255, 255, 255)) == "255.255.255.255");
  // 0 means "not worked out", which a label and a console reply both have to
  // be able to say without printing 0.0.0.0 as though it were an address.
  CHECK(AddressText(0) == "?");
}

TEST_CASE("the session id two machines derive") {
  const uint32_t a = Address(192, 168, 0, 12);
  const uint32_t b = Address(192, 168, 0, 40);

  SECTION("it is the same whichever side computes it") {
    // The whole point: A knows its own address and B's, B knows the same two,
    // and neither has anything to ask. This is what the first version got
    // wrong by mixing in a hash of the computer name.
    CHECK(SessionIdFor(a, b) == SessionIdFor(b, a));
  }

  SECTION("different pairs are different sessions") {
    const uint32_t c = Address(10, 0, 0, 7);
    std::set<uint64_t> ids{SessionIdFor(a, b), SessionIdFor(a, c), SessionIdFor(b, c)};
    CHECK(ids.size() == 3);
  }

  SECTION("the top nibble is clear, as an XNKID's flags want") {
    // On a console the high bits of an XNKID carry session flags, so a derived
    // id must not set them.
    for (uint64_t id : {SessionIdFor(a, b), SessionIdFor(0xFFFFFFFFu, 0xFFFFFFFFu),
                        SessionIdFor(0, 0)}) {
      CHECK((id >> 60) == 0);
    }
  }

  SECTION("a machine alone with itself still gets one") {
    // Two instances on one machine, and the loopback runs, are this case.
    CHECK(SessionIdFor(a, a) != 0);
  }
}

TEST_CASE("the session for a peer when our own address is unknown") {
  // OwnAddress() is 0 before InitializeNetEndpoint() has run, or when the
  // socket calls failed. The peer's address then stands in for both halves:
  // both sides know *that*, so they still agree, and a join is not refused
  // over a lookup that did not work.
  Peer peer;
  peer.valid = true;
  peer.address = Address(192, 168, 0, 40);
  REQUIRE(OwnAddress() == 0);
  CHECK(SessionFor(peer) == SessionIdFor(peer.address, peer.address));
  CHECK(SessionFor(peer) != 0);
}

TEST_CASE("the test-only port knobs default to not interfering") {
  // Nothing may change for a player who sets no environment variables: the
  // ports are the game's own, and nobody is joined without being asked.
  CHECK(PortShift() == 0);
  CHECK(PeerPort() == kPlayPort);
  CHECK_FALSE(AutoInvite());
  CHECK(kPlayPort == 1001);
}
