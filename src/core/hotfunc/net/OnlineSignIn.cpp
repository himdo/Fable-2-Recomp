// Online co-op: what the game is told about being signed in to Xbox Live.
//
// Fable II asks one question before any of its online code does anything:
// XamUserGetSigninState, through the thunk Xam_GetSigninState_82CBC150. A run
// with FABLE2_XAM_TRACE=1 shows the whole of what it asks the runtime about the
// player in a two-minute session -- the sign-in state for all four users, an
// XUID, some profile settings, and no privilege check at all -- and the answer
// for user 0 is always **1**, "signed in locally", because the runtime's
// UserProfile::signin_state() returns a hard-coded 1
// (thirdparty/rexglue-sdk/include/rex/system/xam/user_profile.h).
//
// 1 means "there is a player here, but they are not on Live". A title that
// wants to find another console has no reason to try from that state, and the
// experiment in docs/feature/online_coop/technical.md ruled out the other
// candidate (claiming XNET_GET_XNADDR_ONLINE changed nothing at all), which
// leaves this as the next thing to answer honestly: say 2.
//
// Gated on [net] online_coop, off by default, and only for user 0 -- the one
// profile this runtime hosts. Users 1-3 keep answering whatever the runtime
// says, which is 0, so nothing here invents a second player; that is
// docs/feature/enable-coop/'s follow-up, not this one's.
//
// What this does NOT do is make any of Live real. There are no friends, no
// presence, no sessions behind it. It is the answer to one question, and the
// point of it is to see which door that opens -- the trace says what the game
// does next.
#include "fable_2_pch.h"

#include <cstdint>

#include <rex/logging/macros.h>
#include <rex/ppc/context.h>

#include "net_online.h"  // OnlineCoop()

extern "C" void __imp__Xam_GetSigninState_82CBC150(PPCContext& ctx, uint8_t* base);

namespace {

// X_USER_SIGNIN_STATE: 0 not signed in, 1 signed in locally, 2 signed in to Live.
constexpr uint32_t kSignedInToLive = 2;

}  // namespace

extern "C" void Xam_GetSigninState_82CBC150(PPCContext& __restrict ctx, uint8_t* base) {
  const uint32_t user = ctx.r3.u32;
  __imp__Xam_GetSigninState_82CBC150(ctx, base);
  if (user != 0 || !fable2::net::OnlineCoop()) return;
  if (ctx.r3.u32 == 0) return;  // nobody is signed in at all: say so, as before

  static bool logged = false;
  if (!logged) {
    logged = true;
    REXSYS_INFO("[net] telling the game player 1 is signed in to Live (state {} -> {}): "
                "[net] online_coop is on, and the game's online code asks this before it does "
                "anything. Nothing behind it is real",
                ctx.r3.u32, kSignedInToLive);
  }
  ctx.r3.u64 = kSignedInToLive;
}
