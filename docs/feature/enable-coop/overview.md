# Enable co-op: overview

**Status:** no commit yet · **Commits:** — · **Last checked against:** 431d23c

## What it does

Adds a configuration option to allow multiple Xbox controllers to work as separate players in co-op mode, instead of all controllers being remapped to player 1.

## What caused the limitation

When two controllers are plugged in, the game's input system would remap all controller input to player 1 to work around a bug where pressing a button on the second controller at the main menu would turn the screen black. This workaround prevented co-op gameplay.

## What's different now

A new config setting `enable_coop` in `fable2_config.toml` lets players choose:
- **enable_coop = false** (default): all controllers map to player 1 (preserves the current behaviour)
- **enable_coop = true**: each plugged-in controller works as a separate player, enabling co-op gameplay

## What players need to do

To play co-op:
1. Set `enable_coop = true` in `fable2_config.toml` (next to `fable_2.exe`)
2. Plug in multiple Xbox controllers
3. Start a co-op game

**Note:** With `enable_coop = true`, the original black menu bug may return if two controllers are plugged in and the second one presses a button at the main menu. This is an acceptable trade-off for co-op support.

## Known issues

- With `enable_coop = true` and two controllers plugged in, pressing a button on the second controller at the main menu may cause it to turn black (the original bug this workaround fixed). This can be worked around by unplugging the second controller before the menu, or using only one controller for menu navigation.
