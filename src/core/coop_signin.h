// fable_2 - Co-op: player 2's profile, and the sign-in overlay that is not there
//
// Why any of this exists
// ----------------------
// The ReXGlue runtime hosts exactly one Xbox profile, so
// XamUserGetSigninState (thirdparty/rexglue-sdk/src/kernel/xam/xam_user.cpp)
// answers "signed in" for guest user 0 and "not signed in" for every other
// user, always. Fable 2 reads that for the player behind each controller:
//
//   * CoopProfile_NeedsSignIn_8247B510 asks it for the user index at the co-op
//     profile screen's +300, and says "this player has to sign in first".
//   * CoopProfile_HandleInput_82479F18 (the screen's input handler) then calls
//     Xam_EnsureUserSignedIn_828867C0, which calls XamShowSigninUI and spins:
//       while (!System_UiIsUp_82378CA0()) { sleep(1ms); pump; }     // (1)
//       while ( System_UiIsUp_82378CA0()) { sleep(1ms); pump; }     // (2)
//     waiting for the system sign-in overlay to open and then close. The
//     runtime's XamShowSigninUI opens nothing: it broadcasts XN_SYS_SIGNINCHANGED
//     and then XN_SYS_UI(off), so the game's "the system UI is up" flag never
//     goes up, loop (1) never ends, and the whole guest thread stops there --
//     the game freezes the moment the second player picks "use my profile".
//
// What this does about it
// -----------------------
// Player 2 is reported to the guest as signed in locally on player 1's single
// profile, which is also the only honest answer this runtime can give and
// matches what the screen's other option does anyway (play with player 1's
// heroes). The screen then never asks for an overlay, so the loops above are
// never entered. See src/core/hotfunc/coop/CoopSignIn.cpp for the overrides.
//
// The overlay pulse below is the belt to that braces: should any path still
// reach Xam_EnsureUserSignedIn_828867C0 (or either of the two other wrappers
// around XamShowSigninUI the game has), the sign-in thunk arms a single "the
// overlay is up" reply, which lets loop (1) finish on its first check and
// loop (2) finish on its second. The game has then done its wait, and
// Xam_EnsureUserSignedIn_828867C0 answers from the signed-in-user mask that
// System_PumpXamNotifications_82184968 rebuilds -- with player 2 in it, since
// it rebuilds the mask from Xam_GetSigninState_82CBC150. A freeze becomes
// either a successful join or a refusal, never a hang.
//
// The pulse is one-shot and host-side only: no guest memory is written, and if
// nothing consumes it, it simply expires (kPulseMaxAgeMs) instead of leaving
// the guest believing a system overlay is open for ever.
#pragma once

#include <atomic>
#include <cstdint>

#include "fable2_config.h"
#include "coop_gate.h"  // NowMs()

namespace fable2::coop {

// An armed pulse that nothing reads is dropped after this long. Only a guest
// thread inside one of the sign-in wait loops consumes it, and it checks
// within a millisecond or two of the call that armed it.
inline constexpr int64_t kPulseMaxAgeMs = 1000;

// Is player 2 (guest user 1) reported to the guest as signed in?
//
// Only while a game is running (coop_gate.h), never in the front end: Fable 2's
// main menu is single-player, it is the one place a second guest user is known
// to cause trouble, and it has no reason to ask about player 2 anyway. So this
// changes nothing before the first world update and nothing after a quit to
// the main menu, which also keeps the front end's behaviour identical to a
// single-player build.
//
// coop_player2_profile = false gives the pre-fix behaviour (the guest sees no
// profile for player 2), which is only useful for telling this apart from
// another problem in a bug report.
inline bool Player2SignedIn() {
  const auto& cfg = config::Get();
  return cfg.enable_coop && cfg.coop_player2_profile && GameplayActive();
}

namespace detail {
// NowMs() when the "the sign-in overlay is up" reply was armed, 0 when none is.
inline std::atomic<int64_t>& ui_pulse_ms() {
  static std::atomic<int64_t> value{0};
  return value;
}
}  // namespace detail

// Called from the XamShowSigninUI thunk: the game is about to wait for an
// overlay the runtime never opens.
inline void ArmSystemUiPulse(int64_t now_ms) {
  detail::ui_pulse_ms().store(now_ms, std::memory_order_relaxed);
}

// Called from the "is the system UI up" predicate: answers true exactly once
// per armed pulse (and never for a pulse that has gone stale).
inline bool ConsumeSystemUiPulse(int64_t now_ms) {
  // Taken either way: a pulse nobody got to in time is spent, not kept, and
  // two threads cannot both consume one.
  const int64_t armed = detail::ui_pulse_ms().exchange(0, std::memory_order_relaxed);
  if (armed == 0) return false;
  return now_ms - armed <= kPulseMaxAgeMs;
}

inline void ArmSystemUiPulse() { ArmSystemUiPulse(NowMs()); }
inline bool ConsumeSystemUiPulse() { return ConsumeSystemUiPulse(NowMs()); }

// For the native test.
inline void ResetSystemUiPulse() { detail::ui_pulse_ms().store(0, std::memory_order_relaxed); }

}  // namespace fable2::coop
