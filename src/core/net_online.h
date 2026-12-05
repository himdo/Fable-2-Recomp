// fable_2 - Online co-op: the overlapped receive the game's net layer needs
//
// What this fixes
// ---------------
// Fable II runs two UDP peer layers. One (`0x822Exxxx`, the VDP socket on port
// 1001) receives with plain `recvfrom`, which the runtime implements properly.
// The other (`0x82FExxxx`, a VDP socket on port 1000, brought up about a minute
// after a world loads) receives with the overlapped `WSARecvFrom`, and the
// runtime's `NetDll_WSARecvFrom_entry` is
//
//     // we're not going to be receiving packets any time soon
//     // return error so we don't wait on that - Cancerous
//     return -1;
//
// -- a hardcoded failure that never sets a last-error code
// (thirdparty/rexglue-sdk/src/kernel/xam/xam_net.cpp). Its caller
// (`sub_82FEF510`, read in the generated code) does this with the result:
//
//     if (WSARecvFrom(...) != -1)        -> process the datagram, go again
//     error = WSAGetLastError()
//     if (error == 997)                  -> ERROR_IO_PENDING: wait, all is well
//     if (error == 10040 || == 10054)    -> WSAEMSGSIZE / WSAECONNRESET: go again
//     otherwise                          -> release the buffer and shut the
//                                           whole net stack down
//
// `WSAGetLastError` answers 0, which is none of those, so the layer tears
// itself down: `closesocket`, `WSACleanup`, `XNetCleanup`, a minute into every
// session. One wrong error code is what stops Fable II's online receive loop.
// Captured in docs/feature/online_coop/technical.md.
//
// What this does
// --------------
// Implements that one call host-side, out of the parts of the runtime that do
// work:
//
//   * a datagram is waiting -> receive it through `NetDll_recvfrom` into the
//     caller's WSABUF, write the count into its out parameter and return 0.
//     The caller's success path reads exactly those two things, so completing
//     synchronously is enough -- no overlapped completion to emulate.
//   * nothing waiting (`WSAEWOULDBLOCK`) -> return -1 and answer the
//     `WSAGetLastError` that follows with **997** (`ERROR_IO_PENDING`), which
//     is the truth (the request is outstanding) and the one answer that keeps
//     the loop alive. Any other error passes straight through, so a genuine
//     failure still reaches the game as a failure. That rule, and the slot the
//     error travels in, are in src/core/net_errors.h.
//
// The layer polls the same request with `WSAGetOverlappedResult` as well, and
// that is REX_EXPORT_STUB too -- it returns without setting r3, so the poller
// reads "completed, 0 bytes" and runs its receive handler on an empty datagram
// ~95 times a second. Since this receive never leaves an operation
// outstanding, that call is answered FALSE ("nothing completed") while
// online_coop is on, and the poller goes straight on to issue the next receive.
//
// Only for *this* request, though: the same layer polls its **sends** through
// the same call with a different OVERLAPPED (`sub_82FEE920`, at the object's
// +356, where the receive's is at +408), and that one reads a FALSE as a send
// failure and goes on to report an error. So the receive remembers the pointer
// it was given (`RememberOverlapped`) and only that pointer is answered; every
// other one is forwarded to the runtime exactly as before.
//
// All of it behind `[net] online_coop`, off by default: with it off every
// override forwards to the runtime and the game tears its net stack down
// exactly as before.
#pragma once

#include <atomic>
#include <cstdint>

#include <rex/hook.h>
#include <rex/ppc/context.h>

#include "fable2_config.h"
#include "net_errors.h"  // the error rule and the one-shot slot

// Runtime exports (thirdparty/rexglue-sdk/src/system/rexruntime.def). The host
// links against the runtime, so these are the same entry points the guest's own
// wrappers reach, called here with a CallFrame of our own.
extern "C" void __imp__NetDll_recvfrom(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__NetDll_WSAGetLastError(PPCContext& ctx, uint8_t* base);

namespace fable2::net {

// XNCALLER_TITLE, the first argument of every NetDll_* import
// (thirdparty/rexglue-sdk/src/kernel/xam/xam_net.cpp).
inline constexpr uint32_t kXnCallerTitle = 1;

inline bool OnlineCoop() { return fable2::config::Get().online_coop; }

// The OVERLAPPED the receive below was last asked about, so the completion
// poller can be answered for that request and no other (see the header
// comment). Not thread-local: the layer has issued its receive from more than
// one thread across a session, and there is one such request at a time. A
// pointer that does not match simply forwards, which is the old behaviour.
inline std::atomic<uint32_t> g_recv_overlapped{0};

inline void RememberOverlapped(uint32_t pointer) {
  g_recv_overlapped.store(pointer, std::memory_order_relaxed);
}

// Is this the overlapped request our own receive is standing in for?
inline bool IsReceiveOverlapped(uint32_t pointer) {
  return Ptr(pointer) && g_recv_overlapped.load(std::memory_order_relaxed) == pointer;
}

// --- Guest memory (big-endian) ----------------------------------------------

// One XWSABUF: len at +0, the buffer pointer at +4 (xam_net.cpp's XWSABUF).
struct WsaBuf {
  uint32_t length = 0;
  uint32_t data = 0;
};

inline WsaBuf ReadWsaBuf(const uint8_t* base, uint32_t array, uint32_t index) {
  WsaBuf buffer;
  if (!Ptr(array)) return buffer;
  const uint32_t entry = array + index * 8;
  buffer.length = REX_LOAD_U32(entry);
  buffer.data = REX_LOAD_U32(entry + 4);
  return buffer;
}

// The arguments of the title's WSARecvFrom(), as its wrapper
// (Net_WSARecvFrom_82CFAB40) is entered: eight in registers, the completion
// routine on the caller's stack and unused here.
struct RecvFromCall {
  uint32_t socket = 0;      // r3
  uint32_t buffers = 0;     // r4: the XWSABUF array
  uint32_t buffer_count = 0;// r5
  uint32_t received = 0;    // r6: where the byte count goes
  uint32_t flags = 0;       // r7: in/out
  uint32_t from = 0;        // r8: the peer's address, filled on success
  uint32_t from_length = 0; // r9: its length, in/out
  uint32_t overlapped = 0;  // r10
};

inline RecvFromCall ReadRecvFromCall(const PPCContext& ctx) {
  RecvFromCall call;
  call.socket = ctx.r3.u32;
  call.buffers = ctx.r4.u32;
  call.buffer_count = ctx.r5.u32;
  call.received = ctx.r6.u32;
  call.flags = ctx.r7.u32;
  call.from = ctx.r8.u32;
  call.from_length = ctx.r9.u32;
  call.overlapped = ctx.r10.u32;
  return call;
}

// --- The receive ------------------------------------------------------------

// Does one non-blocking receive for `call` and returns what the guest's r3
// should be: 0 when a datagram was taken (with the count written through
// `call.received`), or -1 with the error armed for the WSAGetLastError that
// follows.
//
// Only the first WSABUF is used. The game asks with one (seen in the trace),
// and the runtime's socket layer cannot scatter into several anyway; a call
// with more is answered from buffer 0 and the rest left alone, which is a short
// read rather than a wrong one.
inline int32_t OverlappedRecvFrom(PPCContext& ctx, uint8_t* base) {
  const RecvFromCall call = ReadRecvFromCall(ctx);
  RememberOverlapped(call.overlapped);
  const WsaBuf buffer = ReadWsaBuf(base, call.buffers, 0);
  if (call.buffer_count == 0 || !Ptr(buffer.data) || buffer.length == 0) {
    ArmError(kWsaEWouldBlock);  // nothing to receive into: not our failure to invent
    return -1;
  }

  // An in/out length the caller left unset would make the receive fail for the
  // wrong reason; an XSOCKADDR_IN is 16 bytes.
  if (Ptr(call.from_length) && REX_LOAD_U32(call.from_length) != 16)
    REX_STORE_U32(call.from_length, 16);

  rex::CallFrame frame(ctx);
  frame.ctx.r3.u64 = kXnCallerTitle;
  frame.ctx.r4.u64 = call.socket;
  frame.ctx.r5.u64 = buffer.data;
  frame.ctx.r6.u64 = buffer.length;
  frame.ctx.r7.u64 = 0;  // flags: the caller's are in/out and it passes none in
  frame.ctx.r8.u64 = call.from;
  frame.ctx.r9.u64 = call.from_length;
  __imp__NetDll_recvfrom(frame.ctx, base);
  const int32_t result = frame.ctx.r3.s32;

  if (result >= 0) {
    if (Ptr(call.received)) REX_STORE_U32(call.received, static_cast<uint32_t>(result));
    if (Ptr(call.flags)) REX_STORE_U32(call.flags, 0);
    return 0;
  }

  // NetDll_recvfrom stored the real code with XThread::SetLastError, so ask for
  // it the way the guest would.
  rex::CallFrame error_frame(ctx);
  __imp__NetDll_WSAGetLastError(error_frame.ctx, base);
  const uint32_t error = error_frame.ctx.r3.u32;
  ArmError(ErrorToReport(error));
  return -1;
}

}  // namespace fable2::net
