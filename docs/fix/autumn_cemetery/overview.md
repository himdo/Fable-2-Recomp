# The autumn cemetery after the Spire: overview

**Status:** no commit yet (branch fix/cemetery-autumn-scenario) · **Commits:** — · **Last checked against:** 5162170

## What players saw

After the Spire, ten years pass and several places in Albion change: Bowerlake, Bowerstone Market, Fairfax Gardens and more. The Bowerstone Cemetery was meant to change too, to an autumn version that ships on the disc. It never did, on the Xbox 360 either, so the cemetery looked the same as before the Spire.

## What caused it

A spelling mistake in the game's own story script. The level is called "Cemetary" (with an "a") everywhere else in the game, but the line that switches it after the Spire spells it "Cemetery". That line matches no place, so nothing happened.

## What's different now

The recomp corrects that one call. When you finish the Spire, the cemetery switches to its autumn version along with the other places. A save that is already past the Spire switches the next time you load it (if you load it standing in the cemetery, it switches at the load after that).

This is new to players, and the autumn version was never finished by the original developers as far as anyone knows, so it may have rough edges.

## What you need to do

Nothing: it is on by default. To keep the original cemetery, untick **Autumn Cemetery After the Spire** under Patches in the launcher, or set `fix_autumn_cemetery = false` under `[patches]` in `fable2_config.toml`. Turning it off doesn't change a save that has already switched.
