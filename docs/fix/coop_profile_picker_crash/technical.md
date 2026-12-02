# Co-op: crash after "pick profile": technical notes

**Status:** no commit yet (research only) · **Commits:** none · **Last checked against:** 57dfcbf (SDK 22ef700)

Claims are labelled **Verified** (checked in this repo or a primary source), **Reported** (a source says so, not checked here) or **Inference** (reasoned, not tested).

**Sources:**

- The project's Discord (28 Nov 2026), as summarised on 2 Dec 2026.
- A read-only code pass on 2 Dec 2026:
  - master 57dfcbf;
  - the SDK at its pinned 22ef700;
  - PR #272 at 608d583, whose SDK pin b8ed2b9 has the same XAM and input code (`git diff 22ef700..b8ed2b9 -- src/kernel/xam src/input include/rex/input src/system/xam` is empty);
  - xenia-canary at `canary_experimental` 8db8b2e.

No guest code (`generated/`) was available, and nothing was built or run.

SDK paths below are in `thirdparty/rexglue-sdk`.

## Symptom

- **Reported (a player on Discord):** pressing a button on a second paired controller brought up a menu, and choosing "pick profile" crashed the game. After a restart, every controller was player 1, the expected 1.6 behaviour ([coop_all_player_one](../coop_all_player_one/technical.md)).
- Version, OS and hardware weren't given.
- The reporter said they opened a GitHub issue, but none was found on 2 Dec 2026. The public API was searched for issues since 26 Nov, and for "profile" and "crash controller"; the only recent issues are #256, #258, #262, #263 and #270, all on other topics.

## Root cause

Not confirmed: nothing was reproduced. What the code shows:

### The menu is the game's, and the SDK fakes a completed sign-in

- **Verified:** the SDK draws no sign-in UI. `XamShowSigninUI` (`src/kernel/xam/xam_user.cpp:545-556`) ignores its arguments, returns `X_ERROR_SUCCESS` straight away, and broadcasts `0xA` (XN_SYS_SIGNINCHANGED) with data `1`, then `0x9` (XN_SYS_UI) with data `0`. It never sends XN_SYS_UI `1` first. So the menu the player saw, with its profile option, is **the game's own co-op join menu**, not an SDK dialog. (An earlier version of this doc called it "the SDK's stand-in"; there is none.)
- **Verified:** `XamShowSigninUIEx` and `XamShowSigninUIp` are `REX_EXPORT_STUB` (`src/kernel/xam/xam_ui.cpp:683-684`). `REX_STUB` logs a warning and doesn't set r3 (`include/rex/hook.h:52-56`), so the guest gets its own first argument back as the result, and the Ex form's overlapped never completes. Which of the three Fable II imports isn't known here. **Inference:** the plain `XamShowSigninUI`, since the game predates the Ex form.
- **Verified (xenia-canary, `src/xenia/kernel/xam/xam_ui.cc:1024-1067`, `ui/signin_ui.cc`, `profile_manager.cc:317-396`):** xenia-canary shows a real picker.
  - It sends XN_SYS_UI on, then off.
  - On OK it sends SIGNINCHANGED with a mask of the signed-in slots.
  - On Cancel it sends **no** SIGNINCHANGED.
- So the SDK's "SIGNINCHANGED with nobody new signed in" is a state a console never produces.

### What the game gets back for player 2

**Verified**, at SDK 22ef700. The runtime has one profile, user 0:

| Call, user 1–3 | Result | Where |
|---|---|---|
| `XamUserGetSigninState` | 0, not signed in | `xam_user.cpp:77-92` |
| `XamUserGetXUID` | `X_E_NO_SUCH_USER`, XUID 0 | `xam_user.cpp:41-75` |
| `XamUserGetSigninInfo` | `X_E_NO_SUCH_USER`, struct zeroed | `xam_user.cpp:104-131` |
| `XamUserGetName`, `XamUserGetGamerTag` | `X_E_NO_SUCH_USER`, **buffer left as it was** (not zeroed) | `xam_user.cpp:133-171` |
| `XamUserReadProfileSettings(Ex)` by index | `X_ERROR_NO_SUCH_USER` | `xam_user.cpp:247-255` |
| … by XUID | Player 1's settings for any XUID. The check is an assert, compiled out in Release (`include/rex/assert.h`) | `xam_user.cpp:185-196` |
| `XamUserCheckPrivilege`, `XamUserWriteProfileSettings` | `X_ERROR_NO_SUCH_USER` | `xam_user.cpp:354-362`, `:429-437` |
| `XamContentCreateEnumerator`, `XamContentCreate(Ex)`, `XamContentGetCreator`, `XamContentGetThumbnail` | **Ignore the user index** and use player 1's XUID, so player 2 is shown player 1's saves | `src/kernel/xam/xam_content.cpp:61-101`, `:118-135`, `:293`, `:328` |
| `XamShowDeviceSelectorUI` | Success, dummy device 1 | `xam_ui.cpp:503-517` |

Earlier this doc said every user-1 query answers "signed out" or "no such user". That holds for `XamUser*`, but not for content.

### How the second controller reaches the game on 1.6

The primary-slot remap (`src/kernel/xam/xam_input.cpp:45-118`, see [two_controller_black_menu](../two_controller_black_menu/technical.md)) should make every press come from user 0. **Verified** ways a second pad can still appear as user 1:

1. **Race between picking the slot and noticing the press (TOCTOU).** `XamInputGetState` picks the host slot under the lock (`:206`), reads the pad without it (`:209`), then notes the press (`:212`). If two threads poll user 1 at the same moment, the second one can return the press as user 1 after the first has already swapped. **Inference:** this needs the game to poll the same user from two threads. The black-menu doc mentions a separate front-end input thread.
2. **Triggers and sticks don't count as presses.** Only `gamepad.buttons` is checked for a press (`:105`), so triggers and sticks on the second pad reach the game as user 1. This is a weak lead, because joining needs Start, which is a button.
3. **Keystrokes carry the host slot.** `InputSystem::GetKeystroke` sets `user_index` to the host slot (`src/input/input_system.cpp:332`), and `XamInputGetKeystrokeEx` hands that to the guest (`xam_input.cpp:321`). After a swap, keystrokes are labelled with the wrong player. This only matters if Fable II imports the keystroke calls, which isn't checked.

The report doesn't say which version was used, so the first session may not have been 1.6 at all.

### Likely chain (Inference)

1. Player 2 presses Start and the game opens its join menu. "Pick profile" calls `XamShowSigninUI`.
2. The SDK reports a finished sign-in.
3. The game's player-2 path then finds no XUID, no name (an uninitialised buffer), no settings and, if it gets that far, player 1's saves offered as player 2's.
4. Any of those is a plausible crash in 2008 code that trusts the sign-in result.

## PR #272

- **Verified (608d583):**
  - With `enable_coop`, #272 turns the remap off (`src/core/fable_2_app.h:146-160` on the PR) and routes player 2's chosen device to guest user 1 (`src/input/device_routing.h`).
  - It keeps player 2 disconnected unless `GameplayActive()` (`device_routing.h:202-203`). That needs a `world_is_top()` sample within 2000 ms (`src/input/coop_gate.h:34,61`), taken every 250 ms (`src/core/fable2_photo_mode.h:1285-1300`).
- **Inference: this crash gets more likely with #272.** Pressing Start on player 2's pad in game is now the normal way to join, so every co-op player reaches this menu, and the SDK code behind "pick profile" is unchanged.
- **Inference: a second risk.** `world_is_top()` is false whenever a menu is on top of the world. If the join menu is such a state, player 2's pad reports "not connected" 2 s after the menu opens, in the middle of the join or sign-in flow. That could be another way to crash or get stuck.
- **Reported (#258, lmaths, 2 Dec 2026):** two players in game with #272. So joining without a profile works.
- **Verified:** #272's own doc (`docs/feature/enable-coop/technical.md`, "Not tested") calls the player-2 sign-in question "the biggest open risk" and suggests a guest-profile stub in the SDK. It doesn't mention this report or the profile option.

## Proposed fixes

Ranked by what to do first:

| # | Fix | Effort | Risk |
|---|---|---|---|
| 1 | **Minimal, in the SDK fork:** when `XamShowSigninUI` asks for more users than are signed in, behave like a Cancel: XN_SYS_UI on, then off, with no SIGNINCHANGED. Keep the current behaviour for the single-user case. Gate it on a cvar so other titles aren't affected. **Expected:** "pick profile" goes back to the join menu, and joining without a profile still works. | Small | Low to medium |
| 2 | Route `XamShowSigninUIEx` and `XamShowSigninUIp` through the same code and complete the overlapped, as xenia-canary does. | Small | Low |
| 3 | Make the content calls respect the user index: no profile means no content (or `X_ERROR_NO_SUCH_USER`). | Small to medium | Medium: check that player 1's own calls always pass user 0 or 0xFF |
| 4 | Close the remap leaks: hold the lock from picking the slot to noting the press, or re-check the map after it; give keystrokes the guest user, not the host slot. This explains the menu appearing, not the crash. | Small | Low |
| 5 | **Proper:** a second local profile for player 2: signed in, its own offline XUID, a name, default settings, and content stored under its own XUID. Then "pick profile" works and player 2's saves are kept apart. This is the guest-profile stub #272's doc asks for. | Medium to large (SDK `xam_user.cpp`, `xam_content.cpp`, `user_profile`) | Medium |
| 6 | **For #272:** once gameplay has been seen, keep player 2 connected through menus, and disconnect only on a return to the front end. | Small | Low to medium: it must still keep player 2 off the title screen |

The earlier idea of copying a console's "anonymous user" for the extra slots (from [two_controller_black_menu](../two_controller_black_menu/technical.md)) wouldn't on its own fix this: "pick profile" asks for a real profile. Also, xenia-canary returns 0 (not signed in) for an empty slot, the same as this SDK. So the black-menu doc's claim that a console reports "anonymous" there is **Reported**, not confirmed.

### Functions to name if a hook is added

Roles are **Inference** from manifest comments, until generated code is read:

- `ProcessAndProcessAndProcess479_82CBC150`, the `XamUserGetSigninState` wrapper. Its comment says it "takes nothing", which is probably wrong. Don't name it after the XAPI export, because that name would shadow the import.
- `ProcessAndProcessAndProcess1284_82184968` and `ProcessAndProcessAndProcess1286_82184D38`. They call the sign-in state and XUID wrappers, so they are probably the game's per-frame profile update.
- `sub_822F9408` and `0x82CBC440`, the XUID path from the black-menu doc.
- `ProcessAndProcessAndProcess507_82185228`, which reads notifications.
- Still to find: the caller of `XamShowSigninUI`, the join-menu handler, and the save manager behind the content-enumerator wrapper's callers.
- Already named: `DispatchOsNotifications_82185080` and `PollAndProcessOsNotifications_8229A9D8`.

### How to investigate (Windows, game files)

1. `grep -n '__imp__XamShowSignin\|__imp__XamInputGetKeystroke\|__imp__XamContentCreateEnumerator' generated/default/*.cpp` confirms the imports, and finds the caller of the sign-in UI.
2. Reproduce on master and on #272 with two pads: in game, press Start on pad 2 and choose the profile option. Run with `FABLE2_XAM_TRACE=1` **and** `--log_level=debug`, and keep `fable2_crash.log`, `fable2_av_probe.log` and `logs/`.
   - The XAM trace covers only `xam_user.cpp`, `xam_input.cpp` and `xam_enum.cpp`, and not `XamShowSigninUI` or `XamUserGetGamerTag`.
   - The debug log level adds a line for each notification (`src/system/kernel_state.cpp:1125`).
   - Look for player-2 name, settings or content calls just before the crash.
3. Try fix 1 in a local SDK build. Check that the menu goes back cleanly and that joining without a profile still works.
4. On #272, open the join menu and wait 3 s. Check that player 2's pad still works there.

## What changed

Nothing yet.

## Verification

How to test a fix, with two controllers:

1. In game, press a button on the second controller, open the profile option and choose it. The game must carry on, either back in the join menu or with player 2 joined.
2. With co-op on (#272), check that player 2 can still join without a profile and keeps control while menus are open.
3. With co-op off, check that player 2 is ignored or swapped to player 1 as in 1.6.

## Not tested

- Nothing was reproduced, built or run.
- Which sign-in and keystroke calls Fable II imports wasn't checked (no generated code here).
- Whether the join menu counts as "world not on top" for #272's gate wasn't checked.
- The console behaviour of the join menu (join without a profile, or bring a hero from a profile) is **Inference**, from how the console game is described.

## Missing info to request

- The issue number, game version (1.5.1, 1.6 or a fork) and OS.
- How the controllers are connected (USB, Bluetooth, wireless adapter), and whether the second one was on at launch.
- Which button opened the menu, and when (in game, or at the title screen).
- `fable2_crash.log`, `fable2_av_probe.log` (if there is one) and the `logs/` folder from the crashed session.
