// The main-menu items that start an online co-op session.
//
// Fable II's own way in is an invite: the console says one was accepted and the
// game joins what it names (src/core/net_invite.h). On a 360 that came from the
// Guide, which is not here, so a player needs somewhere to ask for it -- and
// without that the game would either never join, or join on a timer, which is
// not a feature but a surprise.
//
// Two items, because a direct connect has two sides and they need different
// things:
//
//   * **Host co-op** has nothing to do but tell the player their own address,
//     which is the one thing a friend cannot work out. The game is already
//     listening; a host does not join anyone.
//   * **Join co-op** asks for the invite, and the game joins the machine
//     `[net] coop_peer` names.
//
// Both appear only while `[net] online_coop` is on, so a normal build's menu is
// untouched. Join also needs a readable peer, and says so in its own label when
// there is none rather than being a button that does nothing.
#pragma once

#include <string>
#include <string_view>

#include "../core/net_endpoint.h"
#include "../core/net_invite.h"
#include "game_locales.h"

namespace fable2::menu {

// Shown only when the feature is on: a player who has not turned co-op on
// should not find co-op items in their menu.
inline bool CoopItemsVisible() {
  return fable2::config::Get().online_coop;
}

inline std::u16string CoopHostLabel(std::string_view locale) {
  return locales_detail::Utf8ToUtf16(ResolveGameTextF("Game_CoopHostMenuItem", locale,
                                     {fable2::net::AddressText(fable2::net::HostAddress())}));
}

inline std::u16string CoopJoinLabel(std::string_view locale) {
  const fable2::net::Peer peer = fable2::net::ConfiguredPeer();
  if (!peer.valid) return ResolveGameText("Game_CoopJoinNoPeerMenuItem", locale);
  if (fable2::net::InviteDelivered() || fable2::net::InviteRequested())
    return locales_detail::Utf8ToUtf16(ResolveGameTextF("Game_CoopJoiningMenuItem", locale,
                                       {fable2::net::AddressText(peer.address)}));
  return locales_detail::Utf8ToUtf16(ResolveGameTextF("Game_CoopJoinMenuItem", locale,
                                     {fable2::net::AddressText(peer.address)}));
}

// Nothing to do but be read: the label carries the address, and the game is
// listening already. Logged so a player who cannot read the menu (or who is
// reading a log afterwards) finds the same answer.
inline void CoopHost() {
  REXSYS_INFO("[net] hosting co-op as {}: a friend sets [net] coop_peer to that address",
              fable2::net::AddressText(fable2::net::HostAddress()));
}

// Ask for the invite. The pump hands it over at its next poll
// (fable2_hook_coop_invite_notification), once per session.
inline void CoopJoin() {
  const fable2::net::Peer peer = fable2::net::ConfiguredPeer();
  if (!peer.valid) {
    REXSYS_ERROR("[net] cannot join: [net] coop_peer is empty or not an IPv4 address");
    return;
  }
  if (fable2::net::InviteDelivered()) {
    REXSYS_INFO("[net] already joining {} this session", fable2::net::AddressText(peer.address));
    return;
  }
  fable2::net::RequestInvite();
  REXSYS_INFO("[net] joining {}: the game is told an invite was accepted at its next poll",
              fable2::net::AddressText(peer.address));
}

}  // namespace fable2::menu
