// fable_2 - Guest network trace (FABLE2_NET_TRACE=1)
//
// Why this exists
// ---------------
// Fable II's co-op and Orb networking is all still in the GOTY executable, and
// it reaches the outside world through exactly 35 entry points, behind 37
// wrappers: the XDK's NetDll_* title-side functions, named Net_* in
// fable_2_manifest.toml (XNetStartup and WSAStartup are a pair each). What it
// does *not* have is anywhere to go -- the runtime answers the secure-socket
// half of XNet with stubs:
//
//   * NetDll_XNetXnAddrToInAddr and NetDll_XNetInAddrToXnAddr return 1
//     (failure) without writing their out parameters, so a peer's XNADDR never
//     becomes an address the socket calls could use;
//   * NetDll_XNetRegisterKey, NetDll_XNetConnect and
//     NetDll_XNetGetConnectStatus are REX_EXPORT_STUB -- they log one line and
//     return *without setting r3 at all*, so the game reads whatever that
//     register happened to hold as their result;
//   * NetDll_XNetGetTitleXnAddr answers a loopback address with a constant
//     0xCC MAC, which is this machine's identity as far as the game knows.
//   (All in thirdparty/rexglue-sdk/src/kernel/xam/xam_net.cpp.)
//
// So "what does the game do when co-op goes online" cannot be answered by
// reading the runtime's own log: the three calls that decide whether a peer
// connection happens are the quietest ones in the build. This trace sits on
// the guest side of them instead -- src/core/hotfunc/net/NetOverrides.cpp
// overrides all 37 of them -- and prints what the game asked for, what it got
// back, and which game function asked (the caller's LR), which is what
// docs/feature/online_coop/ needs in order to replace the stubs with a real
// transport.
//
// It is a developer diagnostic, not a setting: no config key, no cvar, no
// launcher row, the same way the SDK's own FABLE2_XAM_TRACE works
// (thirdparty/rexglue-sdk/src/kernel/xam/xam_diag.h). Off, every override is
// one branch on a cached bool and then the original call.
//
// Volume
// ------
// The structural calls (startup, socket, bind, listen, accept, and every
// XNet*) print every time, because there are few of them and each one matters.
// The per-packet calls (send/recv and friends, select, WSAGetLastError) print
// their first kFirst calls and then every kEvery-th, with the running count on
// the line, so a packet loop leaves a readable trail instead of filling the
// log.
#pragma once

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace fable2::net {

// The first calls at a site always print; after that, one in kEvery does.
inline constexpr uint64_t kFirst = 8;
inline constexpr uint64_t kEvery = 256;

// FABLE2_NET_TRACE=1 turns the trace on. Read once: every override calls this
// before anything else, so it has to stay a cached bool.
inline bool Enabled() {
  static const bool on = [] {
#ifdef _WIN32
    char value[8] = {};
    size_t length = 0;
    return ::getenv_s(&length, value, sizeof(value), "FABLE2_NET_TRACE") == 0 && value[0] == '1';
#else
    const char* value = std::getenv("FABLE2_NET_TRACE");
    return value != nullptr && value[0] == '1';
#endif
  }();
  return on;
}

// One per overridden wrapper: how many times the game has called it. Each
// override owns a function-local static Site, so the counts survive for the
// whole session and cost one relaxed increment per call.
struct Site {
  std::atomic<uint64_t> calls{0};
};

// Counts this call and says whether it prints. `hot` marks the per-packet
// sites (see "Volume" above); a structural site always prints. The count goes
// on every line, so a site that stopped printing still says how busy it is the
// next time it does.
inline bool Count(Site& site, uint64_t& out_calls, bool hot) {
  out_calls = site.calls.fetch_add(1, std::memory_order_relaxed) + 1;
  if (!hot) return true;
  return out_calls <= kFirst || (out_calls % kEvery) == 0;
}

// --- Decoding what the arguments mean ---------------------------------------
//
// Only the values the game actually passes are spelled out; anything else is
// printed as a number, so an unexpected value is visible rather than hidden
// behind a wrong name.

inline const char* AddressFamily(uint32_t family) {
  return family == 2 ? "AF_INET" : "AF_?";
}

inline const char* SocketType(uint32_t type) {
  switch (type) {
    case 1: return "SOCK_STREAM";
    case 2: return "SOCK_DGRAM";
    case 3: return "SOCK_RAW";
    default: return "SOCK_?";
  }
}

// 254 is IPPROTO_VDP, the 360's "voice and data" protocol: UDP with the voice
// payload split out by the net stack. A title that opens one is doing
// console-to-console play, which is exactly what this trace is looking for.
inline const char* Protocol(uint32_t protocol) {
  switch (protocol) {
    case 0: return "IPPROTO_DEFAULT";
    case 6: return "IPPROTO_TCP";
    case 17: return "IPPROTO_UDP";
    case 254: return "IPPROTO_VDP";
    default: return "IPPROTO_?";
  }
}

// Dotted quad for an IN_ADDR that is already in network byte order, which is
// how both the guest and XNADDR hold it.
inline std::string InAddr(uint32_t network_order) {
  char text[20] = {};
  std::snprintf(text, sizeof(text), "%u.%u.%u.%u", (network_order >> 24) & 0xFFu,
                (network_order >> 16) & 0xFFu, (network_order >> 8) & 0xFFu, network_order & 0xFFu);
  return text;
}

}  // namespace fable2::net
