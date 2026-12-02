# Black screen on a title-unlock notification: technical notes

**Status:** no commit yet (research only) · **Commits:** none · **Last checked against:** 57dfcbf

Claims are labelled **Verified** (checked in this repo or a primary source), **Reported** (a source says so, not checked here) or **Inference** (reasoned, not tested). Sources: issue #237, as summarised on 2 Dec 2026, and the November research first written up in [player_reports](../player_reports/technical.md) (code read at master 7863041, SDK at 22ef700). The issue wasn't re-read from this machine (`gh` wasn't signed in).

## Symptom

- **Reported (#237, delta4o):** playing in widescreen, unlocking two titles in a row (while killing guards) turned the screen partly and then fully black, with the notification still drawn on top.
- Not known: how long it lasted, whether it recovered, and whether it happens at 16:9.
- The November research called this a "free title" notification and couldn't tell whether it came from the game or from Windows. **Reported (#237):** it's the game's own notification for unlocking an in-game title.

## Root cause

Unknown. What's known about the notification paths:

- **Verified:** the game reads system notifications every frame. `ProcessGameFrame_82276C30` (`src/core/hotfunc/frame/ProcessGameFrame_82276C30.cpp`) calls `PollAndProcessOsNotifications_8229A9D8`, which reads the queue with `XNotifyGetNext`. `DispatchOsNotifications_82185080` handles types 9, 10, 11 and above 11 (`fable_2_manifest.toml`; the names come from automatic descriptions, not checked here).
- **Verified:** in the SDK, notification 0x9 (`XN_SYS_UI`, the system UI opening or closing) is sent by `KernelState::BroadcastNotification` from `src/kernel/xam/xam_ui.cpp`. Each XAM dialog helper sends `true` when it opens and `false` when it closes. `XamShowSigninUI` in `src/kernel/xam/xam_user.cpp` sends 0xA (sign-in changed) and then 0x9 `false`.

Hypotheses, all **Inference**:

1. **Now the most likely:** since the notification is the game's own, the black comes from the game's UI. A full-screen fade or dimming quad behind the notification is sized or placed for 16:9 and not adjusted for wider windows (see [fit_window](../../feature/fit_window/technical.md), which makes the HUD follow the window's aspect), or a fade-to-black step isn't cleared when two notifications overlap.
2. A system notification: if anything sends 0x9 "UI opened" without a matching "closed", the game would stay dark. Less likely now that the source is known, but cheap to rule out.
3. A shared mechanism with the black main menu in [coop_all_player_one](../coop_all_player_one/technical.md). Worth checking whether the two share a code path.

## Proposed fixes

1. A reliable repro: a save close to a title unlock, ideally two at once. Try it in widescreen and at 16:9.
2. Turn off fit-window (16:9) and compare. If it only happens in widescreen, look at how the notification's background quad is sized.
3. With a debug build, log every notification `DispatchOsNotifications_82185080` receives (type and data), and check each 0x9 `true` gets a `false`.
4. Find the notification's render path (the GameFace screen and its Lua; see [gui_lua_bridge](../../reference/gui_lua_bridge.md)) and any full-screen effect it starts. Name what turns up with `/name-functions`.
5. If the window loses focus instead, check `fable2_stall_dump.log` and the game log around the moment it happens.

## What changed

Nothing yet.

## Verification

How to test a fix: unlock one title, then two in a row, in widescreen and at 16:9. The screen must stay visible, and the notification must still show and disappear normally.

## Not tested

- Not reproduced.
- The notification handling was read in the manifest and SDK sources, not watched in game.
- The notification's render path wasn't found.
