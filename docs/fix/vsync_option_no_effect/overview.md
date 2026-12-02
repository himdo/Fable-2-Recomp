# Vsync option has no effect: overview

**Status:** no commit yet (research only) · **Commits:** none · **Last checked against:** 57dfcbf (SDK 22ef700)

## What players saw

Ticking "Vertical synchronization" in the launcher seemed to change nothing.

**How much it hurts:** annoying. Without working vsync you may see tearing (a horizontal line where two frames meet).

## What caused it

The option doesn't do what most players expect vsync to do. It never stops tearing.

- **What it does:** it stops the game sending more pictures to your screen than your screen can show. It also changes some timing behind the scenes, most noticeably with the 30 FPS cap.
- **What it doesn't do:** wait for the right moment in your screen's refresh before showing a new picture. That's the part that prevents tearing, and the game skips it whether the option is on or off. This choice comes from the emulator the recomp is built on, which does the same, because it gives the lowest delay and works with G-Sync and FreeSync.

So whatever you pick, the picture looks the same:

- in **windowed** mode, Windows itself prevents tearing, with or without the option;
- in **borderless** or **fullscreen**, the game can tear, with or without the option.

The FPS counter on F3 counts the game's own frames, not the pictures sent to the screen, so it doesn't change either.

## What's different now

Nothing yet. A small fix has been found: when the box is ticked, the launcher could also turn off the two settings that allow tearing. It hasn't been made or tested yet. The team would also like the reporter's details (see below).

## What players need to do

- **Things to try** (not yet tested on this game):
  - play in windowed mode, which doesn't tear;
  - open `fable_2.toml` next to the game, and add the line `d3d12_allow_variable_refresh_rate_and_tearing = false` at the top, before any line that starts with `[` (default graphics mode), or `vulkan_allow_present_mode_immediate = false` (Vulkan). This should stop tearing. Leave these out if you use G-Sync or FreeSync;
  - turn on vsync for the game in your graphics driver's control panel.
- **If you see this too, please say:**
  - your operating system, graphics card and driver version;
  - your monitor's refresh rate, and whether G-Sync or FreeSync is on;
  - whether you play windowed, borderless or fullscreen, and with the default graphics mode or Vulkan;
  - your frame limit settings in the launcher;
  - what you saw: tearing, or an FPS counter going above your refresh rate (and whether that was F3 or another counter).
