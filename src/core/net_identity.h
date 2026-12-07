// fable_2 - Online co-op: what machine the game thinks it is
//
// `XNetGetTitleXnAddr` is how a title asks "who am I on the network?", and the
// runtime answers the same thing on every machine: `127.0.0.1`, a MAC of six
// `0xCC` bytes and an all-zero online id
// (`NetDll_XNetGetTitleXnAddr_entry`, thirdparty/rexglue-sdk/src/kernel/xam/xam_net.cpp).
// `XNetXnAddrToMachineId` then refuses outright (returns 1, "not signed in to
// Live").
//
// Two copies of the game would therefore believe they are the same machine,
// which no peer protocol can work with: the MAC in particular is what 360
// network code keys its own "random" machine identity off (the runtime's own
// comment says RakNet fails outright on a zero one), and the online id is what
// a session carries to say which console a player is on.
//
// So with `[net] online_coop` on, this fills in an identity that is **stable on
// one machine and different on another**, without claiming anything that is not
// true:
//
//   * the MAC is `02:xx:xx:xx:xx:xx` -- `02` marks a locally administered
//     address, which is exactly what this is, and the rest is a hash of the
//     computer name;
//   * the online id's 20 bytes come from the same hash, so it is non-zero and
//     machine-specific;
//   * the machine id is that hash again, 64 bits of it, which is what
//     `XNetXnAddrToMachineId` wants and it now answers success.
//
// What it deliberately does **not** touch is the address itself (`ina` /
// `inaOnline`): finding this machine's LAN address needs an API the host does
// not link today, and a direct-connect design does not need it -- the peer's
// address comes from configuration, not from the peer's own XNADDR. That is
// phase 3's problem, and until then the runtime's loopback stands.
//
// The status flags are left exactly as the runtime returned them, too. Claiming
// `XNET_GET_XNADDR_ONLINE` would be a separate experiment with its own result:
// it may be what makes the game offer its online rows, or it may push it into
// Live paths that have nothing behind them.
#pragma once

#include <cstdint>
#include <cstring>

#include "net_endpoint.h"  // PortShift(): what tells two instances apart

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>  // GetComputerNameA: the only machine-specific name the host already links for
#else
#include <unistd.h>  // gethostname
#endif

namespace fable2::net {

// The identity, worked out once and then read-only. Guest threads only ever
// read it (see Identity() below), which is what keeps the override cheap and
// free of anything that touches the OS.
struct MachineIdentity {
  uint8_t mac[6] = {};
  uint8_t online[20] = {};
  uint64_t machine_id = 0;
};

// FNV-1a, 64-bit. Any stable hash would do; this one is short enough to read.
inline uint64_t Fnv1a(const char* text, size_t length) {
  uint64_t hash = 0xCBF29CE484222325ull;
  for (size_t i = 0; i < length; ++i) {
    hash ^= static_cast<uint8_t>(text[i]);
    hash *= 0x100000001B3ull;
  }
  return hash;
}

// This machine's name, or "fable2-recomp" when the OS will not say. A fallback
// that is the same everywhere is worth saying out loud: two machines that both
// fail this would look identical again.
inline uint64_t MachineNameHash() {
  static constexpr char kFallback[] = "fable2-recomp";
  char name[256] = {};
  bool named = false;
#ifdef _WIN32
  DWORD length = sizeof(name);
  named = ::GetComputerNameA(name, &length) != 0 && length != 0;
#else
  named = ::gethostname(name, sizeof(name) - 1) == 0 && name[0] != 0;
#endif
  if (!named) std::memcpy(name, kFallback, sizeof(kFallback));
  return Fnv1a(name, std::strlen(name));
}

// The identity of whoever plays at `address` on `port`.
//
// **It has to be a function of the endpoint, and nothing else.** A direct
// connect has no service to exchange identities through: the invite this
// project hands the game has to describe the peer, and the only thing it knows
// about the peer is where it is. So the description the inviting machine
// computes and the identity the invited machine claims for itself must come
// out of the same arithmetic, or the host receives a handshake from a console
// it was never told about and drops it. That is exactly what happened the
// first time two instances were pointed at each other: this machine's identity
// came from a hash of the *computer name*, while the invite guessed the peer's
// from its address, and the host sat there receiving a handshake it would not
// answer.
//
// The port is in it so that two instances on one machine are two consoles. On
// two real machines both play on 1001 and the addresses differ; on one machine
// the addresses are both loopback and the ports differ. Either way the pair is
// unique, and either way both sides compute it the same.
inline MachineIdentity IdentityFor(uint64_t endpoint) {
  MachineIdentity id;
  const uint64_t hash = Fnv1a(reinterpret_cast<const char*>(&endpoint), sizeof(endpoint));
  id.machine_id = hash;
  // 02 = locally administered, then five bytes of the hash.
  id.mac[0] = 0x02;
  for (int i = 0; i < 5; ++i) id.mac[1 + i] = static_cast<uint8_t>(hash >> (8 * i));
  // Twenty bytes, each a different mix of the same hash, so none of it is zero.
  for (int i = 0; i < 20; ++i) {
    const uint64_t mixed = hash * (static_cast<uint64_t>(i) + 1) + 0x9E3779B97F4A7C15ull;
    id.online[i] = static_cast<uint8_t>((mixed >> 32) ^ mixed) | 0x01u;
  }
  return id;
}

// An address and a port as one number, so the two sides hash the same bytes.
inline uint64_t Endpoint(uint32_t address, uint16_t port) {
  return (static_cast<uint64_t>(address) << 16) | port;
}

inline MachineIdentity IdentityFor(uint32_t address, uint16_t port) {
  return IdentityFor(Endpoint(address, port));
}

// Built on first use and never again. Called from a guest thread, so it must
// not be allowed to do this work twice: a function-local static is initialised
// exactly once, with the thread-safe initialisation C++ guarantees.
//
// Our own endpoint is the address the routing table would use to reach the peer
// and the port we play on. With no peer configured there is no such address, and
// the computer name's hash stands in: nothing can be derived from it by a peer,
// but nothing is trying to -- an unconfigured machine joins nobody, and what
// still matters (that the identity is not the runtime's all-zero one) holds.
inline const MachineIdentity& Identity() {
  static const MachineIdentity identity = [] {
    const uint32_t own = OwnAddress();
    if (own != 0) return IdentityFor(own, static_cast<uint16_t>(kPlayPort + PortShift()));
    return IdentityFor(MachineNameHash());
  }();
  return identity;
}

// The first four bytes of our online id, as a big-endian word, which is how an
// XNADDR in guest memory holds them. Enough to recognise an XNADDR that came
// from this machine without comparing all twenty.
inline uint32_t OnlineIdFirstWord() {
  const MachineIdentity& id = Identity();
  return (static_cast<uint32_t>(id.online[0]) << 24) |
         (static_cast<uint32_t>(id.online[1]) << 16) |
         (static_cast<uint32_t>(id.online[2]) << 8) | static_cast<uint32_t>(id.online[3]);
}

}  // namespace fable2::net
