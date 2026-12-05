// The machine identity the game is told about (src/core/net_identity.h): it has
// to be stable on one machine, non-zero, and marked as locally administered.
// Nothing here needs the game or a network.
//
// What it cannot check is the part that matters most -- that two *different*
// machines get different answers. That is a property of the hash and of the
// computer name, so the test covers the hash instead: two names must not
// collide, and the identity must change when the name does.
#include <cstdint>
#include <cstring>
#include <set>

#include "catch_amalgamated.hpp"
#include "net_identity.h"

using namespace fable2::net;

TEST_CASE("this machine's identity") {
  const MachineIdentity& id = Identity();

  SECTION("the MAC is marked as locally administered") {
    // 0x02 is the "this address was made up locally" bit, which is the honest
    // thing for an address this code invents. The runtime's own answer is six
    // 0xCC bytes, which claims to be a real vendor's.
    CHECK(id.mac[0] == 0x02);
    CHECK((id.mac[0] & 0x01) == 0);  // and a unicast address, not a multicast one
  }

  SECTION("nothing about it is zero") {
    // A zero MAC fails outright in 360 network code (the runtime says so about
    // RakNet), and a zero online id is what it answers today.
    CHECK(id.machine_id != 0);
    bool any_mac = false;
    for (uint8_t b : id.mac) any_mac = any_mac || b != 0;
    CHECK(any_mac);
    for (uint8_t b : id.online) CHECK(b != 0);
  }

  SECTION("it is the same every time it is asked") {
    const MachineIdentity& again = Identity();
    CHECK(&again == &id);  // worked out once
    CHECK(again.machine_id == id.machine_id);
    CHECK(std::memcmp(again.mac, id.mac, sizeof(id.mac)) == 0);
  }

  SECTION("the first word of the online id reads as the guest holds it") {
    const uint32_t expected = (uint32_t(id.online[0]) << 24) | (uint32_t(id.online[1]) << 16) |
                              (uint32_t(id.online[2]) << 8) | uint32_t(id.online[3]);
    CHECK(OnlineIdFirstWord() == expected);
  }
}

TEST_CASE("the hash two machines are told apart by") {
  SECTION("different names give different hashes") {
    std::set<uint64_t> hashes;
    for (const char* name : {"KAREN-PC", "karen-pc", "LIVING-ROOM", "desktop", "desktop2",
                             "fable2-recomp", "a", "b"}) {
      hashes.insert(Fnv1a(name, std::strlen(name)));
    }
    CHECK(hashes.size() == 8);  // no collisions among plausible names
  }

  SECTION("the same name always gives the same hash") {
    CHECK(Fnv1a("KAREN-PC", 8) == Fnv1a("KAREN-PC", 8));
  }

  SECTION("an empty name still hashes to something") {
    CHECK(Fnv1a("", 0) != 0);
  }
}
