// Online co-op: the XLiveBase call the game's Orb loop waits on.
//
// Once the game believes it is signed in to Live it posts XLiveBase message
// 0x00058035 about 21 times a second and is refused every time: the runtime's
// xlivebase_app.cpp has no case for it, so it logs "Unimplemented XLIVEBASE
// message" and returns X_E_FAIL. Its sender is XLiveBase_Call58035_82CFAFF0
// and its one caller is the state machine at 0x8238E7D8, which sits among the
// Orb code -- the "see your friends' worlds" feature.
//
// What that state machine does with it, read in the generated code:
//
//     [stack+80] = 1024                 // the result buffer's size, in/out
//     call(handle, 3, 0, 0, key, stack+176, &stack+80)
//     if (result != 0) return 0x80004005          // E_FAIL, state left alone
//     copy 256 units from stack+176 into this+index*512+8268
//     index++;  again, with the next key from a table
//     then clear the state and carry on
//
// So it is a string fetch: a key per slot, 512 bytes a slot, 1024 bytes of
// room for each answer (a run shows three distinct keys -- 820A8440,
// 820A8454, 820A84C4). A refusal leaves the state untouched, the caller
// retries, and that is the whole 21-a-second loop -- the online path's first
// real stopping point after the sign-in gate.
//
// What this does
// --------------
// Answers the call the way a console with nothing to say would: the result
// buffer is zeroed, the written-size is set to 0, and the call succeeds. The
// copy that follows then copies an empty string, the index moves on, and the
// state machine finishes instead of failing.
//
// That is a guess at the *shape* of the answer, not at its meaning: what
// 0x00058035 really asks Live for is still unknown, and no string this
// produces is real. It is here to find out where the state machine goes once
// it is not stuck -- which is exactly how the sign-in gate and the QoS
// advertise before it were found.
//
// Behind [net] online_coop like the rest, so with the switch off the call
// forwards to the runtime and is refused exactly as before.
#include "fable_2_pch.h"

#include <cstdint>

#include <rex/logging/macros.h>
#include <rex/ppc/context.h>

#include "net_online.h"  // OnlineCoop(), Ptr()

extern "C" void __imp__XLiveBase_Call58035_82CFAFF0(PPCContext& ctx, uint8_t* base);

namespace {

using fable2::net::Ptr;

// The caller hands over at most this much; anything larger is not something
// this code should be zeroing on the guest's behalf.
constexpr uint32_t kMaxResultBytes = 4096;

}  // namespace

// r3 = the Live handle, r4 = 3 (the kind of lookup), r5/r6 = 0, r7 = the key,
// r8 = the result buffer, r9 = its size in and out.
extern "C" void XLiveBase_Call58035_82CFAFF0(PPCContext& __restrict ctx, uint8_t* base) {
  if (!fable2::net::OnlineCoop()) return __imp__XLiveBase_Call58035_82CFAFF0(ctx, base);

  const uint32_t key = ctx.r7.u32;
  const uint32_t buffer = ctx.r8.u32;
  const uint32_t size_out = ctx.r9.u32;
  const uint32_t size = Ptr(size_out) ? REX_LOAD_U32(size_out) : 0;

  if (Ptr(buffer) && size != 0 && size <= kMaxResultBytes)
    for (uint32_t i = 0; i < size; ++i) REX_STORE_U8(buffer + i, 0);
  if (Ptr(size_out)) REX_STORE_U32(size_out, 0);
  ctx.r3.u64 = 0;  // S_OK: answered, with nothing in it

  static uint32_t answered = 0;
  if (++answered <= 4)
    REXSYS_INFO("[net] XLiveBase 0x58035 (key {:08X}, {} bytes of room) answered empty: the "
                "runtime has no case for it and the game's Orb loop retries for ever on the "
                "refusal ([net] online_coop)",
                key, size);
}
