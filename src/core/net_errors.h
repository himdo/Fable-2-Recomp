// fable_2 - Online co-op: which error the game's receive loop is told
//
// The whole of Fable II's online receive loop turns on one value. Its reader
// (`sub_82FEF510`, read in the generated code) does this after a failed
// `WSARecvFrom`:
//
//     error = WSAGetLastError()
//     if (error == 997)                 -> ERROR_IO_PENDING: wait, all is well
//     if (error == 10040 || == 10054)   -> WSAEMSGSIZE / WSAECONNRESET: retry
//     otherwise                         -> release the buffer and shut the
//                                          net stack down (closesocket,
//                                          WSACleanup, XNetCleanup)
//
// The runtime's `WSARecvFrom` is a hardcoded -1 that sets no error, so the loop
// reads 0, falls down the last branch and tears the stack down about a minute
// into every session. See src/core/net_online.h for the receive this is part of
// and docs/feature/online_coop/technical.md for the capture.
//
// This header is the part of that with no runtime in it: the rule for which
// code to report, and the one-shot per-thread slot it is handed over in. Kept
// dependency-free so tests/native/test_net_errors.cpp can cover it.
#pragma once

#include <cstdint>

namespace fable2::net {

// 997 is a Win32 error rather than a WSA one, which is what the 360's
// overlapped sockets report for "the request is still outstanding".
inline constexpr uint32_t kErrorIoPending = 997;
inline constexpr uint32_t kWsaEWouldBlock = 10035;

// What to report for a non-blocking receive that returned -1 with `error` from
// the socket layer.
//
// WSAEWOULDBLOCK means "nothing has arrived yet", which for a request the
// caller made with an OVERLAPPED is not a failure at all: it is pending, and
// 997 says exactly that. A zero error is the runtime's own silence (its
// WSARecvFrom never sets one) and means the same thing here. Every other code
// is a real failure and passes straight through, so a genuinely broken socket
// still looks broken to the game.
inline uint32_t ErrorToReport(uint32_t error) {
  return (error == kWsaEWouldBlock || error == 0) ? kErrorIoPending : error;
}

// The slot the receive leaves its error in for the WSAGetLastError that
// follows.
//
// Per-thread because the real last-error it stands in for is per-thread and the
// net layer runs on its own; one-shot because the caller asks exactly once,
// immediately. An error nothing consumes is simply overwritten by the next --
// never queued, so a missed read cannot answer a later call with a stale code.
inline thread_local uint32_t g_pending_error = 0;
inline thread_local bool g_pending_error_armed = false;

inline void ArmError(uint32_t code) {
  g_pending_error = code;
  g_pending_error_armed = true;
}

// Returns true and fills `out` when an error was armed, clearing the slot.
inline bool ConsumeError(uint32_t& out) {
  if (!g_pending_error_armed) return false;
  g_pending_error_armed = false;
  out = g_pending_error;
  return true;
}

// Only follow pointers the game itself would follow, and never page zero (the
// same rule as the rest of the repo).
inline bool Ptr(uint32_t address) { return address >= 0x10000u; }

}  // namespace fable2::net
