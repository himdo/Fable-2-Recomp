# Input lag: technical notes

**Status:** no commit yet (research only) · **Commits:** none · **Last checked against:** 57dfcbf

Claims are labelled **Verified** (checked in this repo), **Reported** (a source says so, not checked here) or **Inference** (reasoned, not tested). Source: the project's Discord (21 Nov to 2 Dec 2026), as summarised on 2 Dec 2026.

## Symptom

- **Reported (two players on Discord):** a very noticeable delay between a button press and the action on screen. One played at 2× internal resolution with no frame generation; the other is rexed02, whose fork claims to reduce it ([community_60fps_fork](../community_60fps_fork/technical.md)).
- **Reported (himdo):** some players report a lot of input lag, but himdo doesn't see it, so can't debug it. PRs welcome.

## Root cause

Unknown, and not yet measurable: nobody can compare one machine with another. Places latency can come from, all **Inference** unless marked:

1. **Present queue.** How many frames the swapchain holds before one is shown. **Verified (SDK at 22ef700):** the D3D12 presenter presents with sync interval 0 and allows dropping outdated queued frames "for lower latency" (comment in `src/ui/d3d12/d3d12_presenter.cpp`). The Vulkan presenter wasn't read.
2. **Vsync and frame caps.** The launcher already warns that vsync may limit FPS below the cap ([vsync_option_no_effect](../vsync_option_no_effect/technical.md), [fps_cap](../fps_cap/technical.md)). A cap that queues frames adds latency; one that sleeps before polling input removes it.
3. **When input is polled** relative to the guest frame. The guest polls pads through `InputGetPadState_822B2D60` ([two_controller_black_menu](../two_controller_black_menu/technical.md)); the keyboard and mouse come through `KeyboardGamepadDriver` in `src/input/keyboard_gamepad.h`.
4. **The game tick.** **Reported:** the game's low-frequency tick runs at 15 Hz, and High Tick Rate raises it ([high_tick_rate_side_effects](../high_tick_rate_side_effects/technical.md)). Actions decided on that tick could wait up to one tick (about 67 ms).
5. **Low FPS** from [busy_area_fps](../busy_area_fps/technical.md), which adds a frame time to every step.

That himdo doesn't notice it while others do suggests it depends on the machine or the settings (display mode, refresh rate, vsync, frame cap, render scale).

## Proposed fixes

1. **Measure first.** Add a debug-only latency probe: stamp the host time when a button press edge is seen in the input path, and log when the first frame after it is presented (and, ideally, when that frame shows a change). Log the frame count and milliseconds between them. That gives a number to compare across machines even if the maintainer can't feel it.
2. A cheaper first number: film the screen and a button press with a phone at 240 fps and count frames.
3. With a number in hand, A/B the settings above one at a time (vsync, frame cap, host frame limit, display mode, High Tick Rate).
4. Look at what rexed02's fork changed for latency.

## What changed

Nothing yet.

## Verification

How to test a fix: the probe (or the phone video) before and after, on the reporters' settings, with the median and worst-case latency in milliseconds.

## Not tested

- Not reproduced or measured. The Vulkan presenter and the input polling order weren't read.

## Missing info to request

- Display mode, refresh rate, vsync, frame limit and host frame limit, render scale, High Tick Rate on or off.
- Controller or keyboard and mouse; wired or wireless.
- Whether it's worse in busy areas.
