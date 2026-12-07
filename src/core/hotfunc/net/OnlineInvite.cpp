// Online co-op: answering the game's "what invite was accepted?".
//
// The notification that says one was accepted is delivered by
// fable2_hook_coop_invite_notification (src/core/fable2_hooks.cpp); this is
// the call the game makes immediately afterwards, and the one that hands it
// the host's address. The runtime refuses it (xlivebase_app.cpp logs
// "CXLiveMessaging::XMessageGameInviteGetAcceptedInfo ... unimplemented" and
// returns X_E_FAIL), so without this the invite leads nowhere.
//
// The structure, the offsets and why a session id can be derived rather than
// exchanged are all in src/core/net_invite.h.
//
// Behind [net] online_coop and [net] coop_peer: with no peer configured this
// forwards to the runtime and is refused exactly as before, and the hook never
// delivers a notification either, so nothing about a single-player session
// changes.
#include "fable_2_pch.h"

#include <cstdint>

#include <rex/logging/macros.h>
#include <rex/ppc/context.h>

#include "net_invite.h"

extern "C" void __imp__XLiveBase_GetAcceptedInviteInfo_82CFA080(PPCContext& ctx, uint8_t* base);

// r3 = the user index the notification carried, r4 = where the XINVITE_INFO
// goes (the game passes its own object's +1380).
extern "C" void XLiveBase_GetAcceptedInviteInfo_82CFA080(PPCContext& __restrict ctx,
                                                         uint8_t* base) {
  const fable2::net::Peer peer = fable2::net::ConfiguredPeer();
  const uint32_t user = ctx.r3.u32;
  const uint32_t invite_at = ctx.r4.u32;

  if (!peer.valid || !fable2::net::WriteInvite(invite_at, peer))
    return __imp__XLiveBase_GetAcceptedInviteInfo_82CFA080(ctx, base);

  ctx.r3.u64 = 0;  // S_OK: here is the invite
  REXSYS_INFO("[net] handed the game an invite for user {} to {}.{}.{}.{}:{} (title {:08X}, "
              "session {:016X}) at {:08X}",
              user, (peer.address >> 24) & 0xFF, (peer.address >> 16) & 0xFF,
              (peer.address >> 8) & 0xFF, peer.address & 0xFF, peer.port,
              fable2::net::kTitleId,
              fable2::net::SessionIdFor(peer.address,
                                        static_cast<uint32_t>(fable2::net::Identity().machine_id)),
              invite_at);
}
