# Player 2's photo mode button in co-op: technical notes

**Status:** open PR #371 · **Commits:** 107f08f (#371) · **Last checked against:** 7a07bdb

## Symptom

On Windows with `enable_coop` and `hid.guide_button` on, player 2's Guide button often does nothing. Seen with two virtual Xbox pads (`docs/feature/engine_0_15/technical.md`).

## Root cause

**Verified** (read in `on_pad_read`, `src/core/fable2_photo_mode.h`, which runs after `InputGetPadState_822B2D60` for each user):

- User 0's read adds the buttons of every controller, which `hostpad::Poll` reads from XInput. Player 2's pad is among them.
- In co-op user 1's read has player 2's pad too. Guide is in it only with `hid.guide_button` on.
- Each user's buttons were compared only with that user's last ones, so both reads counted the press and `request_toggle` ran twice. The second call takes back the first.

A shortcut without Guide, such as L3 + R3, had the same fault with `hid.guide_button` off, because those buttons always reach user 1. On Linux it can't happen: `hostpad::Poll` reads nothing there.

## What changed

- `src/input/photo_mode_state.h`: the new `PadTogglePressed` counts a press only if no user's last read held the shortcut.
- `src/core/fable2_photo_mode.h`: `on_pad_read` uses it. A pad that disconnects no longer leaves its buttons marked as held, or it would block the shortcut for everyone.

No function was named.

## Verification

`tests/native/test_photo_mode_state.cpp`, built with clang 23 on Windows 11, passes. With the old comparison in its place, the new check for player 2's pad fails.

In the game on Windows 11 (Direct3D 12, two virtual Xbox pads, player 2 joined, `hid.guide_button` on), ten presses of Guide on player 2's pad, two seconds apart. Before: photo mode changed on five of them. After: on all ten. Player 1's Guide works as before. With L3 + R3 as the shortcut and `hid.guide_button` off, ten presses on player 2's pad never opened photo mode before. After, all ten changed it, and so did four out of four on player 1's.

The same on Linux (Vulkan) with the change: ten presses of player 2's Guide, ten changes, and four out of four for player 1.

## Not tested

- Real controllers.
- No scenario was added: it needs two controllers.
