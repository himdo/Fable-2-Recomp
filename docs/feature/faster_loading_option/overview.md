# Faster loading option: overview

**Status:** merged · **Commits:** cee7637 (#356) · **Last checked against:** dbdd03b (SDK bd4654f)

## What it does

Loads can take a while partly because the game sits in timed waits of its own. This option briefly speeds up the game's clock while a load runs, so those waits end sooner. The engine already had this as a hidden setting; it is now in the launcher.

## What's different now

Nothing, unless you turn it on. The new option is in the launcher under Advanced Options → Patches → Experimental, in red, as **Faster loading**. In the engine's own tests it saved about 4 to 6 seconds of a 22-second load.

## What players need to do

To try it, tick **Faster loading** and save, or set `faster_loading = true` under `[perf]` in `fable2_config.toml`, then start the game.

## Known issues

- Game time jumps ahead a few seconds during each load, so something timed in game time can briefly run fast right after one.
- Not yet tested in the game through this option. Please report loads that hang or anything that goes wrong just after a load.
