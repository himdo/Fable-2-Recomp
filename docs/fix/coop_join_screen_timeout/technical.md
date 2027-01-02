# Player 2 disconnected on the join screen: technical notes

**Status:** open PR #370 · **Commits:** 1b2afcc (#370) · **Last checked against:** 7a07bdb

## Symptom

With `enable_coop` on, player 2 presses Start in the game and the join screen opens. After about a minute there player 2's pad is reported as not connected and can't finish the join. Seen with two virtual Xbox pads (`docs/feature/engine_0_15/technical.md`).

## Root cause

- **Verified** (`src/input/coop_gate.h`): `GameplayActive` turns false when no sample of the world update arrives for `kPumpStaleMs`, 60 s, and `CoopDeviceAssignment` (`src/input/device_routing.h`) then gives player 2 no device.
- **Verified** (read in the code): the only samples came from the `GameWorldState_Update_821D43D8` override. The pause menu stops that update: the Hardcore window close steps in from the pad read for that reason (`src/core/hotfunc/difficulty/Difficulty.cpp`), and the session log has seen it (`docs/feature/perf_session_log/technical.md`).
- **Verified** (`[perf] session_log`, `frames.csv`): the join screen stops it too, the state is O from a second after it opens until it closes.
- (Inference) A pause of more than a minute disconnected player 2 as well, until the game went on.

## What changed

- `src/core/fable2_photo_mode.h`: `on_pad_read`, which runs on every screen, also sends a sample for user 0 while player 1 has a hero (`difficulty::CurrentIndex`). The sample says "not on top", so it can't open the gate, only keep it open.
- `src/input/coop_gate.h`: comments only.

The 60 s limit stays for the main menu, where there is no hero, and so does `Game_QuitToFrontEnd_8233CAC8`, which closes the gate at once. No function was named.

## Verification

In the game on Windows 11 (Direct3D 12, GOTY Italy, two virtual Xbox pads), with the join screen left open for 125 s. Before: player 2's A does nothing any more. After: player 2 accepts, player 1 accepts, and player 2's hero is in the game. Then back in the main menu for more than two minutes: player 2's A and Start do nothing there and the menu stays as it is.

In the game on Linux (Vulkan, two virtual Xbox pads), with the change and the join screen open for 125 s: both players accept and player 2's hero is in the game.

`python -m pytest` passes. `tests/native/test_coop_routing.cpp` already checks that samples with "not on top" keep the gate open and never open it. No test was added: the new call reads the hero from the game's memory.

## Not tested

- Real controllers.
- On Linux, the game without the change and the main menu afterwards.
- A long pause before player 2 presses Start.
- No scenario was added: it needs a second controller.
