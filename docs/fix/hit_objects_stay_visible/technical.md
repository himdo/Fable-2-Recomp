# Hit objects stay visible: technical notes

**Status:** no commit yet (research only) · **Commits:** none · **Last checked against:** 57dfcbf

Claims are labelled **Verified** (checked in this repo), **Reported** (a source says so, not checked here) or **Inference** (reasoned, not tested). Source: issue #270, as summarised on 2 Dec 2026. The issue wasn't re-read from this machine (`gh` wasn't signed in).

## Symptom

- **Reported (#270, roguestick):** in the Westcliff shooting-range minigame, targets that have been shot stay standing. Shooting one again scores nothing, so the game has registered the hit. The player can't tell which targets are still live.
- **Reported (same author):** in the *Costume Party* quest, a rock blown up with a Hobbe stays visible, but the player can walk through it.
- **Reported environment:** Windows 11 26H2 (build 26300.10075), Ryzen 9 7950X, 64 GB RAM, RTX 4070 with driver 621.47. Graphics backend and launcher settings not given.

### Reproducing

- No save that reaches either spot is in the repo's hands yet. **Reported:** delta4o has a Wraithmarsh save that should reach the shooting range.
- Check whether the `f2` console ([console_commands](../../feature/console_commands/technical.md)) can move the player to Westcliff or set the quest stage, so a repro doesn't need a full playthrough.

## Root cause

Unknown. Hypotheses, all **Inference**:

- In both reports the game logic changed (hit counted, collision removed) but the drawn object didn't. That points to one shared cause, so investigate the two together.
- Candidates:
  1. An animation or state transition on interactive or destructible objects (the target falling over, the rock breaking) that doesn't run or doesn't finish.
  2. A skinned-mesh or transform update that is skipped, so the object is drawn in its old pose.
  3. A hide or visibility flag that isn't applied to the draw list.
- Speed-ups that skip or reorder work are worth ruling out first: the 1.6 renderer changes ([rendering_and_performance](../rendering_and_performance/technical.md)) and the `[patches]` options such as `high_tick_rate` ([high_tick_rate_side_effects](../high_tick_rate_side_effects/technical.md)).

## Proposed fixes

1. Get a save near the shooting range and one in the *Costume Party* quest.
2. Reproduce on master, then A/B: turn the `[patches]` and `[perf]` options off one at a time, and try the Vulkan backend. If 1.5.1 (`origin/1.5.1`) behaves, bisect between it and master.
3. Check other objects that change on an event: doors, barrels, breakable crates.
4. Once the code path is found, name the functions involved with `/name-functions`.

## What changed

Nothing yet.

## Verification

How to test a fix: shoot every target and check each one falls; shoot a fallen target and check it still scores nothing; blow up the *Costume Party* rock and check it disappears. Repeat on D3D12 and Vulkan.

## Not tested

- Neither report was reproduced.
- No code was read for this bug.
- Whether it happens on other GPUs or operating systems is unknown.
