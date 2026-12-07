// fable_2 - Online co-op: the invite that carries a host's address to the game
//
// Fable II joins a co-op partner when the console tells it an invite was
// accepted. Live_PumpNotifications_822CAD30 pumps XNotifyGetNext, and on
// XN_LIVE_INVITE_ACCEPTED (0x02000002) it does this, read in the generated
// code:
//
//     XLiveBase_GetAcceptedInviteInfo_82CFA080(user, obj+1380)
//     [obj+1464] = the user index
//     if ([obj+1396] == 0x4D5307F1) [obj+1468] = 1    // an invite is pending
//
// 0x4D5307F1 is Fable II's own title id (the save folder is named after it),
// and obj+1396 is obj+1380 + 16, which in the XDK's XINVITE_INFO is dwTitleID.
// So the structure the game fills is an XINVITE_INFO, and the XSESSION_INFO
// after that field is where an invite carries the host's session id, address
// and key -- everything a joining console needs, through the game's own front
// door, with no friends list, no Guide and no menu.
//
// That is what this builds, out of [net] coop_peer:
//
//     XINVITE_INFO                     at the address the game passes
//       +0   xuidInvitee               this machine's XUID
//       +8   xuidInviter               the host's, made up from its address
//       +16  dwTitleID                 0x4D5307F1, or the game ignores it
//       +20  XSESSION_INFO
//            +0  XNKID    sessionID    8 bytes, the same on both machines
//            +8  XNADDR   hostAddress  36 bytes: the host's ina is its real
//                                      address, so XNetXnAddrToInAddr has
//                                      something true to map
//            +44 XNKEY    keyExchange  16 bytes, the same on both machines
//       +80  fFromGameInvite           1
//
// The session id and key are derived rather than exchanged, from the pair of
// addresses the two machines make -- sorted, so "A joins B" and "B joins A"
// come out the same. That is the whole trick of a direct connect: the values a
// session is identified by can be a function of what both sides already know.
// It needs each side to know its own address, which is what
// src/core/net_endpoint.h works out.
//
// Everything here is Inference where the XDK layout is concerned -- the
// offsets are the XDK's XINVITE_INFO matched to the one field the game checks
// -- and Verified for the title id, the notification id and the pending flag.
#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <string>

#include <cstring>

#include "fable2_config.h"
#include "fable2_patches.h"  // fable2::patches::GuestBase
#include "net_errors.h"    // Ptr()
#include "net_endpoint.h"  // the peer, our own address, the ports
#include "net_identity.h"  // this machine's identity

namespace fable2::net {

// Fable II's title id, from the compare in Live_PumpNotifications_822CAD30
// (and the name of the game's save folder).
inline constexpr uint32_t kTitleId = 0x4D5307F1;

// --- Writing the structure into guest memory --------------------------------
//
// Big-endian, like everything the guest reads. The PCH's REX_STORE_* macros
// are only in scope in the recompiled translation units, and this header is
// also included by src/core/fable2_hooks.cpp, so guest memory is reached the
// way that file already reaches it.

inline uint8_t* GuestAt(uint32_t address) {
  uint8_t* guest = fable2::patches::GuestBase();
  if (guest == nullptr) return nullptr;
  return guest + address + (address >= 0xE0000000u ? 0x1000u : 0u);
}

inline void Store8(uint32_t at, uint8_t value) {
  if (uint8_t* p = GuestAt(at)) *p = value;
}
inline void Store16(uint32_t at, uint16_t value) {
  if (uint8_t* p = GuestAt(at)) {
    const uint16_t swapped = __builtin_bswap16(value);
    std::memcpy(p, &swapped, 2);
  }
}
inline void Store32(uint32_t at, uint32_t value) {
  if (uint8_t* p = GuestAt(at)) {
    const uint32_t swapped = __builtin_bswap32(value);
    std::memcpy(p, &swapped, 4);
  }
}
inline void Store64(uint32_t at, uint64_t value) {
  if (uint8_t* p = GuestAt(at)) {
    const uint64_t swapped = __builtin_bswap64(value);
    std::memcpy(p, &swapped, 8);
  }
}

inline void WriteXnAddr(uint32_t at, uint32_t address, uint16_t port) {
  Store32(at + 0, address);  // ina
  Store32(at + 4, address);  // inaOnline
  Store16(at + 8, port);     // wPortOnline
  // The MAC and online id stand for the *peer*, and they go through exactly
  // the same derivation the peer uses for itself (net_identity.h): its play
  // endpoint, hashed. Anything else and the host is told about a console that
  // never calls -- which is the shape of the bug this replaced.
  const MachineIdentity peer_id = IdentityFor(address, PeerPort());
  for (uint32_t i = 0; i < 6; ++i) Store8(at + 10 + i, peer_id.mac[i]);
  for (uint32_t i = 0; i < 20; ++i) Store8(at + 16 + i, peer_id.online[i]);
}

// Fills an XINVITE_INFO for `peer` at `at`. Returns false when there is no
// peer to invite from or no guest memory yet, in which case nothing is
// written.
inline bool WriteInvite(uint32_t at, const Peer& peer) {
  if (!peer.valid || !Ptr(at) || GuestAt(at) == nullptr) return false;
  const MachineIdentity& id = Identity();
  const uint64_t session = SessionFor(peer);

  Store64(at + 0, id.machine_id);                 // xuidInvitee: us
  Store64(at + 8, session ^ 0xFAB1E2ull);         // xuidInviter: the host
  Store32(at + 16, kTitleId);                     // dwTitleID
  Store64(at + 20, session);                      // XNKID sessionID
  WriteXnAddr(at + 28, peer.address, peer.port);  // XNADDR hostAddress
  for (uint32_t i = 0; i < 16; ++i)               // XNKEY keyExchangeKey
    Store8(at + 64 + i, static_cast<uint8_t>((session >> (8 * (i % 8))) ^ 0xA5u));
  Store32(at + 80, 1);                            // fFromGameInvite
  return true;
}

// --- Arming the one invite ---------------------------------------------------
//
// The game is told about the invite through the notification its own pump is
// already polling for (fable2_hook_coop_invite_notification, declared in the
// manifest at the instruction after that poll). It is delivered once per
// session, and only after the game has been polling for a while: the pump runs
// from early in start-up, and an invite handed over before the world and the
// net layer are up would be answered by a game that is not ready for it.
//
// "A while" is measured from the first poll rather than from process start, so
// it does not depend on how long the title screens took.

inline constexpr int64_t kDeliverAfterMs = 20000;

inline int64_t NowMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(
             std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

inline std::atomic<int64_t> g_first_poll_ms{0};
inline std::atomic<bool> g_invite_delivered{false};
inline std::atomic<bool> g_invite_requested{false};

// A player chose to join: the main-menu item, or the `coop join` console
// command. Nothing happens without one of those, unless a test asked for
// FABLE2_COOP_AUTO_INVITE.
inline void RequestInvite() {
  g_invite_requested.store(true, std::memory_order_relaxed);
}

// Whether a join has already been handed over this session, so a caller can
// say so rather than silently doing nothing.
inline bool InviteDelivered() {
  return g_invite_delivered.load(std::memory_order_relaxed);
}

inline bool InviteRequested() {
  return g_invite_requested.load(std::memory_order_relaxed);
}

// Called from the hook on every empty poll. True exactly once a session: when
// a peer is configured and a player has asked to join.
//
// The timer is the other way in, and it is off unless a test turns it on
// (FABLE2_COOP_AUTO_INVITE): a scenario cannot choose a main-menu item, so
// something has to stand in for the player. In a real session the player
// chooses, which is the whole point of the menu item -- a game that started
// joining someone 20 seconds after boot, every boot, would be a bug.
inline bool ShouldDeliverInvite() {
  if (g_invite_delivered.load(std::memory_order_relaxed)) return false;
  if (!ConfiguredPeer().valid) return false;

  const int64_t now = NowMs();
  int64_t first = g_first_poll_ms.load(std::memory_order_relaxed);
  if (first == 0) {
    g_first_poll_ms.store(now, std::memory_order_relaxed);
    first = now;
  }

  const bool asked = g_invite_requested.load(std::memory_order_relaxed);
  const bool timed_out = AutoInvite() && (now - first >= kDeliverAfterMs);
  if (!asked && !timed_out) return false;

  bool expected = false;
  return g_invite_delivered.compare_exchange_strong(expected, true,
                                                    std::memory_order_relaxed);
}

}  // namespace fable2::net
