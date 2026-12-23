# Hardware probe ("Your PC"): overview

**Status:** no PR yet (branch `feature/performance-tracking`) · **Commits:** 5c65a74 · **Last checked against:** c9b4832

## What it does

The launcher's main window has a new **Your PC** panel, under "Effective quality". When the launcher opens, it looks at your computer and lists:

- **Graphics card:** its name, video memory, driver version, and whether it is a dedicated card or graphics built into the processor. If your computer has two, the one the game uses is listed first.
- **Processor:** its name, its cores and threads, and, on newer Intel chips, how many are performance and how many are efficiency cores.
- **Memory.**
- **Display:** the main screen's resolution and refresh rate.
- **Game drive:** whether the game's files are on an SSD or a hard disk.
- **Steam Deck**, when you are on one.

Anything the launcher can't find out shows "?".

**Copy details** puts the same list, plus a few technical extras, on the clipboard. That's handy when you report a performance problem.

## Warnings

The panel warns about two setups known to make the game run badly:

- **A laptop with two graphics cards, where Windows is set to use the power-saving one for the game.** The game asks for the fast card by itself, but this Windows setting overrides it. The warning tells you where to change it.
- **A computer with only built-in graphics.** Most built-in chips run the game very slowly, and many crash after the opening cutscene (see [Integrated graphics crash](../../fix/integrated_graphics_crash/overview.md)). The Steam Deck is the exception.

On Linux, a laptop with two graphics cards gets a hint on how to start the game on the dedicated one.

## What's different now

Nothing changes in your settings. This is groundwork: the next step uses this information to suggest settings for your PC, in place of the current Quick presets.

## What players need to do

Nothing. If the panel shows a warning, follow it.

## Known issues

- On Linux the display can show "?" when `xrandr` is not installed or under a pure Wayland session.
- The game folder's drive shows "?" when it is on a network share, and on Linux on some Btrfs setups.
