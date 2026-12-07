// fable_2 - Online co-op: which address and which ports this process plays on
//
// Three questions the co-op code kept answering badly, now in one place.
//
// **Where is the peer?** `[net] coop_peer`, parsed here. A numeric IPv4 only:
// this is a setting a person types, so it says no rather than guessing, and
// there is no name lookup.
//
// **Where are we?** `src/core/net_identity.h` gives this machine an identity of
// its own but deliberately leaves the *address* at the runtime's `127.0.0.1`,
// because nothing needed it -- the peer's address comes from configuration, not
// from an XNADDR. The session id needed it after all: it has to come out the
// same on both machines, and a machine that does not know its own address
// cannot compute a function of the pair. `OwnAddress()` answers it without the
// adapter-enumeration API the comment in net_identity.h was waiting for: a UDP
// socket `connect()`ed to the peer sends nothing at all, and `getsockname()`
// on it reports the local address the routing table would use to reach that
// peer. That is also the right answer when a machine has several addresses --
// it is the one the packets will actually leave from.
//
// Resolved once, in host context (`Fable2App::OnConfigurePaths`), and cached,
// so every later read is an atomic load and the guest-thread callers stay free
// of anything that touches the OS.
//
// **Which ports?** The game binds 1000, 1001, 1002 and 25002, and sends its
// co-op traffic at **1001** on the peer -- its own play port, not the
// `wPortOnline` the invite carries (run `fable_2_037` settled that). Both of
// those can be moved, by environment variable, for one reason only: running
// two instances on one machine so that there are two peers to test with when
// there is only one computer. They are test instrumentation, like
// `FABLE2_NET_TRACE`, not configuration -- a second machine needs neither.
//
//     FABLE2_COOP_PORT_SHIFT=10   every port this process binds, plus 10
//     FABLE2_COOP_PEER_PORT=1011  send co-op traffic at this port, not 1001
//     FABLE2_COOP_AUTO_INVITE=1   join without being asked, 20 s in
//
// The last one matters for a different reason: a player joins by choosing it
// in the menu, so nothing happens on its own. A scenario cannot click a
// main-menu button, so a test needs a way to say "join now" -- that is this,
// and the `coop join` console command.
//
// So two instances in one folder, sharing one config file, are two distinct
// peers: A with no shift sending at 1011, B shifted by 10 sending at 1001. The
// shift also goes into the machine identity, or both instances would claim to
// be the same console (which is the bug net_identity.h exists to fix).
#pragma once

#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <string>

#include "fable2_config.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace fable2::net {

// The port the game sends its co-op traffic at, read off the trace: it binds
// 0.0.0.0:1001 for the VDP socket it plays over and sends at that same port on
// the peer.
inline constexpr uint16_t kPlayPort = 1001;

// The port a bare "host" in coop_peer means. Kept at the lowest of the four
// the game binds, which is what the setting has always documented.
inline constexpr uint16_t kDefaultPeerPort = 1000;

// A peer, as [net] coop_peer spells it.
struct Peer {
  bool valid = false;
  uint32_t address = 0;  // host byte order
  uint16_t port = kDefaultPeerPort;
};

// "1.2.3.4" or "1.2.3.4:1000". Anything else is not a peer.
inline Peer ParsePeer(const std::string& text) {
  Peer peer;
  if (text.empty()) return peer;

  const size_t colon = text.find(':');
  const std::string host = text.substr(0, colon);
  if (host.empty()) return peer;

  uint32_t parts[4] = {};
  size_t at = 0;
  for (int i = 0; i < 4; ++i) {
    if (at >= host.size() || host[at] < '0' || host[at] > '9') return peer;
    uint32_t value = 0;
    size_t digits = 0;
    while (at < host.size() && host[at] >= '0' && host[at] <= '9' && digits < 3) {
      value = value * 10 + static_cast<uint32_t>(host[at] - '0');
      ++at;
      ++digits;
    }
    if (value > 255) return peer;
    parts[i] = value;
    if (i < 3) {
      if (at >= host.size() || host[at] != '.') return peer;
      ++at;
    }
  }
  if (at != host.size()) return peer;

  peer.port = kDefaultPeerPort;
  if (colon != std::string::npos) {
    const std::string tail = text.substr(colon + 1);
    if (tail.empty() || tail.size() > 5) return peer;
    uint32_t port = 0;
    for (char c : tail) {
      if (c < '0' || c > '9') return peer;
      port = port * 10 + static_cast<uint32_t>(c - '0');
    }
    if (port == 0 || port > 65535) return peer;
    peer.port = static_cast<uint16_t>(port);
  }

  peer.address = (parts[0] << 24) | (parts[1] << 16) | (parts[2] << 8) | parts[3];
  peer.valid = true;
  return peer;
}

inline Peer ConfiguredPeer() {
  if (!fable2::config::Get().online_coop) return {};
  return ParsePeer(fable2::config::Get().coop_peer);
}

// --- What InitializeNetEndpoint() works out, once ---------------------------

inline std::atomic<uint32_t> g_own_address{0};
inline std::atomic<uint32_t> g_host_address{0};
inline std::atomic<uint16_t> g_port_shift{0};
inline std::atomic<uint16_t> g_peer_port{kPlayPort};
inline std::atomic<bool> g_auto_invite{false};
inline std::atomic<bool> g_endpoint_ready{false};

// This machine's address on the route to the peer, in host byte order, or 0
// when it could not be worked out (no peer configured, or the socket calls
// failed). A caller has to handle 0: see SessionIdFor's use in net_invite.h.
inline uint32_t OwnAddress() {
  return g_own_address.load(std::memory_order_relaxed);
}

// This machine's address on its default route, in host byte order, or 0 when
// it could not be worked out. Unlike OwnAddress() this does not need a peer,
// which is the point: a player hosting has to be able to read their own
// address off the screen and tell a friend to type it in.
inline uint32_t HostAddress() {
  return g_host_address.load(std::memory_order_relaxed);
}

// "1.2.3.4", or "?" when the address is not known.
inline std::string AddressText(uint32_t address) {
  if (address == 0) return "?";
  return std::to_string((address >> 24) & 0xFF) + "." + std::to_string((address >> 16) & 0xFF) +
         "." + std::to_string((address >> 8) & 0xFF) + "." + std::to_string(address & 0xFF);
}

// Added to every port the game binds. 0 unless FABLE2_COOP_PORT_SHIFT says
// otherwise, which only a two-instances-on-one-machine test does.
inline uint16_t PortShift() {
  return g_port_shift.load(std::memory_order_relaxed);
}

// The port co-op traffic is sent at on the peer. kPlayPort unless
// FABLE2_COOP_PEER_PORT says otherwise.
inline uint16_t PeerPort() {
  return g_peer_port.load(std::memory_order_relaxed);
}

// Whether to join without a player asking. False unless
// FABLE2_COOP_AUTO_INVITE says otherwise, which only a test does.
inline bool AutoInvite() {
  return g_auto_invite.load(std::memory_order_relaxed);
}

// The session id both machines have to agree on, without anything to agree
// through: a function of the pair of addresses, sorted, so "A joins B" and
// "B joins A" produce one session and not two.
//
// Sorting is the whole point, and it is what the first version of this got
// wrong: it mixed the peer's address with *this* machine's id, which is a hash
// of the computer name, so the two sides computed different values. One
// machine pointed at itself could never show that, because there was only one
// of them.
inline uint64_t SessionIdFor(uint32_t one, uint32_t other) {
  const uint32_t low = one < other ? one : other;
  const uint32_t high = one < other ? other : one;
  // An XNKID's top nibble carries flags on a real console; keep it clear.
  return ((static_cast<uint64_t>(low) << 32) | high) & 0x0FFFFFFFFFFFFFFFull;
}

// The session for a peer, from the pair of addresses. When this machine does
// not know its own address -- OwnAddress() answers 0 if the socket calls
// failed -- the peer's address is used for both halves: the two sides still
// agree, since both know the peer's address, and all that is lost is that two
// different pairs involving the same host would collide. Saying "no session"
// instead would refuse the join outright, which is worse.
inline uint64_t SessionFor(const Peer& peer) {
  const uint32_t own = OwnAddress();
  return SessionIdFor(own != 0 ? own : peer.address, peer.address);
}

namespace detail {

inline bool FlagFromEnv(const char* name) {
  char buffer[8] = {};
  const char* text = nullptr;
#ifdef _WIN32
  size_t length = 0;
  if (::getenv_s(&length, buffer, sizeof(buffer), name) == 0 && length > 1) text = buffer;
#else
  text = std::getenv(name);
#endif
  return text != nullptr && text[0] == '1' && text[1] == 0;
}

inline uint16_t PortFromEnv(const char* name, uint16_t fallback) {
  const char* text = nullptr;
#ifdef _WIN32
  size_t length = 0;
  char buffer[16] = {};
  if (::getenv_s(&length, buffer, sizeof(buffer), name) == 0 && length > 1) text = buffer;
#else
  text = std::getenv(name);
#endif
  if (text == nullptr || *text == 0) return fallback;
  uint32_t value = 0;
  for (const char* c = text; *c != 0; ++c) {
    if (*c < '0' || *c > '9') return fallback;
    value = value * 10 + static_cast<uint32_t>(*c - '0');
    if (value > 65535) return fallback;
  }
  return static_cast<uint16_t>(value);
}

// A UDP socket connect()ed to the peer sends nothing -- connect on a datagram
// socket only records where sends would go -- and getsockname() then reports
// the local address the routing table picked for that destination.
// TEST-NET-2 (RFC 5737), which is never routed anywhere. connect() on a
// datagram socket only consults the routing table, so this picks the default
// route without pretending to talk to anyone real.
inline constexpr uint32_t kDefaultRouteProbe = 0xC6336401;  // 198.51.100.1

inline uint32_t LocalAddressToward(uint32_t peer_address) {
  if (peer_address == 0) return 0;
#ifdef _WIN32
  WSADATA wsa{};
  const bool started = ::WSAStartup(MAKEWORD(2, 2), &wsa) == 0;
  if (!started) return 0;
#endif
  uint32_t own = 0;
#ifdef _WIN32
  const SOCKET handle = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
  const bool open = handle != INVALID_SOCKET;
#else
  const int handle = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
  const bool open = handle >= 0;
#endif
  if (open) {
    sockaddr_in to{};
    to.sin_family = AF_INET;
    to.sin_port = htons(kPlayPort);
    to.sin_addr.s_addr = htonl(peer_address);
    if (::connect(handle, reinterpret_cast<sockaddr*>(&to), sizeof(to)) == 0) {
      sockaddr_in mine{};
#ifdef _WIN32
      int length = sizeof(mine);
#else
      socklen_t length = sizeof(mine);
#endif
      if (::getsockname(handle, reinterpret_cast<sockaddr*>(&mine), &length) == 0)
        own = ntohl(mine.sin_addr.s_addr);
    }
#ifdef _WIN32
    ::closesocket(handle);
#else
    ::close(handle);
#endif
  }
#ifdef _WIN32
  ::WSACleanup();
#endif
  return own;
}

}  // namespace detail

// Host context only, once, before the guest runs: Fable2App::OnConfigurePaths.
// Everything it works out is read through the accessors above, which guest
// threads may call freely.
inline void InitializeNetEndpoint() {
  if (g_endpoint_ready.exchange(true, std::memory_order_relaxed)) return;
  g_port_shift.store(detail::PortFromEnv("FABLE2_COOP_PORT_SHIFT", 0),
                     std::memory_order_relaxed);
  g_peer_port.store(detail::PortFromEnv("FABLE2_COOP_PEER_PORT", kPlayPort),
                    std::memory_order_relaxed);
  g_auto_invite.store(detail::FlagFromEnv("FABLE2_COOP_AUTO_INVITE"),
                      std::memory_order_relaxed);
  g_host_address.store(detail::LocalAddressToward(detail::kDefaultRouteProbe),
                       std::memory_order_relaxed);
  const Peer peer = ConfiguredPeer();
  if (peer.valid)
    g_own_address.store(detail::LocalAddressToward(peer.address), std::memory_order_relaxed);

}

// Everything above in one line, because every co-op question starts with the
// same few facts: whether the feature is on, the address a friend has to type,
// the peer this machine will join, and the ports. The caller logs it (this
// header does no I/O and pulls in no logging, so a test can include it), and
// the `coop` console command prints the same thing on demand.
inline std::string EndpointSummary() {
  const Peer peer = ConfiguredPeer();
  return std::string("online_coop ") + (fable2::config::Get().online_coop ? "on" : "off") +
         ", this machine " + AddressText(HostAddress()) + ", peer " +
         (peer.valid ? AddressText(peer.address) : std::string("(none)")) +
         ", our address toward it " + AddressText(OwnAddress()) + ", binds +" +
         std::to_string(PortShift()) + ", sends at port " + std::to_string(PeerPort()) +
         ", auto-invite " + (AutoInvite() ? "on" : "off");
}

}  // namespace fable2::net
