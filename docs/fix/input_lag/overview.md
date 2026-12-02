# Input lag: overview

**Status:** no commit yet (research only) · **Commits:** none · **Last checked against:** 57dfcbf

## What players saw

Some players feel a clear delay between pressing a button and seeing the hero react. Others, including the maintainer, don't notice it.

**How much it hurts:** annoying, and worse in combat.

## What caused it

Not known. Delay can build up in several places: frames waiting in line to be shown, frame-rate limits, how often the game checks the controller, and how often the game itself updates. Because the maintainer doesn't feel it, the first step is a way to measure it, so it can be compared between PCs.

## What's different now

Nothing yet.

## What players need to do

- **Things to try:** turn off vsync, try borderless instead of exclusive fullscreen (or the other way round), and try with and without a frame limit. Say which helped.
- **You can help by saying:** your display mode, refresh rate, vsync and frame-limit settings, render scale, whether High Tick Rate is on, and whether you use a controller or keyboard and mouse.
