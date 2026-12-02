# Vsync option has no effect: overview

**Status:** no commit yet (research only) · **Commits:** none · **Last checked against:** 57dfcbf

## What players saw

Ticking "Vertical synchronization" in the launcher seemed to change nothing.

**How much it hurts:** annoying. Without working vsync you may see tearing (a horizontal line where two frames meet).

## What caused it

Not known yet. One likely explanation: the option limits how many frames are sent to the screen, but it doesn't line them up with the moment the screen refreshes. So you can still see tearing with it on.

## What's different now

Nothing yet. **The team is waiting for the reporter's details** (see below) before it can make progress.

## What players need to do

- **Workaround:** turn on vsync in your graphics driver's control panel for the game, or use a frame limit at or below your monitor's refresh rate.
- **If you see this too, please say:**
  - your operating system, graphics card and driver version;
  - your monitor's refresh rate, and whether G-Sync or FreeSync is on;
  - whether you play windowed, borderless or fullscreen, and with the default graphics mode or Vulkan;
  - your frame limit settings in the launcher;
  - what you saw: tearing, or an FPS counter going above your refresh rate.
