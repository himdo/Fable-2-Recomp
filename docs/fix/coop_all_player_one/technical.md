# Co-op: every controller is player 1: technical notes

**Status:** no commit yet (research only) · **Commits:** none · **Last checked against:** 57dfcbf

Claims are labelled **Verified** (checked in this repo), **Reported** (a source says so, not checked here) or **Inference** (reasoned, not tested). Sources: issue #258, PR #272 and the project's Discord (28 Nov 2026), as summarised on 2 Dec 2026. The issue wasn't re-read from this machine (`gh` wasn't signed in); PR #272's branch was fetched with git and read at 608d583.

**A fix is in review:** PR #272 by Imaths, which needs the SDK PR himdo/rexglue-sdk#50 first. The PR brings its own design doc, `docs/feature/enable-coop/` (read from the PR branch at 608d583). This doc is the research around the bug report, not a replacement for it.

## Symptom

- **Reported (#258, mixelvain):** every controller acts as player 1, so couch co-op isn't possible. The reporter was told this was on purpose, to work around an earlier bug.
- **Reported (himdo, Discord):**
  - 1.5.1: co-op works, but the black main-menu bug is present.
  - 1.6: every controller is forced to player 1 to avoid the black screen. Players who want co-op are pointed back to 1.5.1.
  - Black-screen repro: at the title screen's "press A", press A on the controller that is player 2 (the one connected to the PC second). The screen goes black. Player 1's A works. Once in game, player 2 can join with Start.

## Root cause

- **Verified (docs):** "every controller is player 1" is the primary-slot remap from [two_controller_black_menu](../two_controller_black_menu/technical.md) (a4b0274). On every button press, the SDK swaps the pressing controller into guest user slot 0 (`src/kernel/xam/xam_input.cpp` in `thirdparty/rexglue-sdk`, "primary-slot remap"). `FABLE2_PRIMARY_SLOT_REMAP=0` turns it off.
- **Verified (docs):** that doc also gives the black menu's root cause. The runtime hosts exactly one signed-in profile, user 0. Every query about user 1 returns signed-out or "no such user", where a real console reports an anonymous user (signed in as anonymous, XUID 0). The front end's path for a user-1 primary player can't finish against those answers, so the menu goes black.
- **Inference:** the remap hides the black menu by never letting the game see a press from user 1, and that is exactly what breaks co-op. The real fix is the one that doc lists as the larger alternative: emulate an anonymous user for the extra slots (sign-in state, XUID 0, `XamEnumerate` entries, sign-in notifications) in the SDK's `src/kernel/xam/xam_user.cpp`.
- **Verified:** the SDK already has `InputSystem::SetDeviceAssignment` (`include/rex/input/input_system.h`). **Reported:** SDK #50 exports it from `rexruntime.dll` so the game can use it.

## What PR #272 does (Reported, per Imaths, and read on its branch)

- Per-player device assignment (keyboard and mouse, or a given gamepad) under Advanced Options in the launcher.
- An "Enable co-op" checkbox. **Verified:** master has no `enable_coop` key; the PR adds `[input] enable_coop = false` to `config/fable2_config.toml` and the matching template and launcher code.
- Keeps player 2 off the front end. A launcher note warns that co-op may still cause the black main menu if player 2 presses a button before the menu loads.
- Tested with two controllers, with a screenshot of two players in game.
- **Reported:** the first version showed only "Gamepad 1/2/3/4 (connected/not connected)", because XInput gives no names, and himdo asked whether controllers can be identified. **Verified:** commit 2f8c461 on the PR now labels them with the controller's name ("Gamepad 1 - Xbox Wireless Controller") through Windows.Gaming.Input. Its own caveat: that API's order isn't guaranteed to match the game's order when several different brands of controller are connected.

## Proposed fixes

1. Review and merge SDK #50, then #272. #272 doesn't build from a fresh checkout without #50.
2. Fix the black menu at its root (anonymous-user emulation, above) instead of relying on the warning text. Check whether that makes the remap and the "player 2 off the front end" rule unnecessary.
3. Controller identification: covered by 2f8c461 on the PR, apart from the ordering caveat. If mixed-brand setups turn out to be common, a "press a button on the controller you want" prompt would sidestep the order question.
4. Check how #272 interacts with [coop_profile_picker_crash](../coop_profile_picker_crash/technical.md).
5. The `&amp;` heading bug on the same screen was in the PR's own code and is already fixed there: [launcher_ampersand_heading](../launcher_ampersand_heading/technical.md).

## What changed

Nothing on master yet. See PR #272.

## Verification

How to test a fix, with two controllers:

1. Press A on each controller at the title screen, in both connection orders. The menu must never go black.
2. Start or load a game, then join with player 2.
3. Check each player's input moves only their own character.
4. Repeat with keyboard and mouse as player 1.
5. Disconnect and reconnect a controller mid-game.

## Not tested

- Nothing was run. PR #272 was only read, and SDK PR #50 wasn't read.
