# Co-op: crash after "pick profile": technical notes

**Status:** no commit yet (research only) · **Commits:** none · **Last checked against:** 57dfcbf

Claims are labelled **Verified** (checked in this repo), **Reported** (a source says so, not checked here) or **Inference** (reasoned, not tested). Source: the project's Discord (28 Nov 2026), as summarised on 2 Dec 2026. The reporter says they opened a GitHub issue; its number isn't known yet (`gh` wasn't signed in on this machine). Find it and link it here.

## Symptom

- **Reported (a player on Discord):** pressing a button on a second paired controller brought up a menu. Choosing "pick profile" crashed the game. After restarting, every controller was player 1, which is the expected 1.6 behaviour ([coop_all_player_one](../coop_all_player_one/technical.md)).
- Version, OS and hardware not given.

## Root cause

Unknown. Hypotheses, all **Inference**:

- The menu is probably the game asking the second player to sign in. On a console that opens the system sign-in UI; here, the SDK's stand-in for it. **Verified (docs):** `XamShowSigninUI` in the SDK's `src/kernel/xam/xam_user.cpp` sends "sign-in changed" and then "system UI closed" ([title_unlock_black_screen](../title_unlock_black_screen/technical.md#root-cause)).
- The runtime hosts only one profile (user 0). Every user-1 query answers "signed out" or "no such user" ([two_controller_black_menu](../two_controller_black_menu/technical.md)). The game probably asks about user 1 after the picker closes and crashes on an answer a console would never give.
- That the menu appears at all in 1.6, where co-op is meant to be off, suggests the primary-slot remap doesn't cover this path: the game sees the second controller as another user and offers it a sign-in.

## Proposed fixes

1. Find the GitHub issue and ask for the version, `fable2_crash.log` and the `logs/` folder.
2. Reproduce on 1.6.1, master and PR #272 with two controllers.
3. Run with `FABLE2_XAM_TRACE=1` (writes `fable2_xam_trace.log`, see [two_controller_black_menu](../two_controller_black_menu/technical.md)) to see which `XamUser*` calls the game makes after the picker.
4. **Inference:** the anonymous-user emulation proposed in [coop_all_player_one](../coop_all_player_one/technical.md) would likely fix this too, so check it against this repro.

## What changed

Nothing yet.

## Verification

How to test a fix: with two controllers, press a button on the second one in game, open the profile picker, choose a profile, and check the game carries on. Then check player 2 can join (with co-op on) or is ignored (with co-op off).

## Not tested

- Not reproduced. The issue wasn't found.

## Missing info to request

- The issue number, game version, OS, and how the controllers are connected (USB, Bluetooth, wireless adapter).
- `fable2_crash.log` and the `logs/` folder from the crashed session.
