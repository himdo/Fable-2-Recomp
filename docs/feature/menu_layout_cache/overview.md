# Menu layout cache: overview

**Status:** open PR #310 (branch `feature/menu-layout-cache`), not tested in game · **Commits:** aec2f3d · **Last checked against:** 86c7d0b

Based on work by NSA88 in [PR #301](https://github.com/himdo/Fable-2-Recomp/pull/301).

## What it does

When the game window is wider or narrower than 16:9, the recomp moves the menus (the main menu, the pause menu, the inventory books, shops) out to the edges of the window. To do that, it looks through every menu screen for the parts to move, many times a second, even when the window is 16:9 and nothing needs to move.

With the menu layout cache on, it remembers what it moved and only looks again when something changes: the window's shape, a page turning, a new page appearing. At 16:9 it stops after the first look. NSA88 measured menus updating several times faster in their own test build, which also had other changes in it.

The option also turns off a detailed menu and HUD log that test builds always write to the game log.

## What's different now

Nothing, unless you turn the option on. With it off, the menus behave exactly as before.

## What players need to do

Nothing. To try it: in the launcher, open **Advanced Options → Patches → Experimental**, turn on **Menu layout cache** and save, or set `menu_layout_cache = true` under `[perf]` in `fable2_config.toml`. It takes effect at the next start.

## Known issues

- Not yet tested in the game. If a menu looks wrong with it on (a cover, a page or the character cards in the wrong place), turn it off and report which screen and window shape.
- With the option on, the detailed layout log is off. The developer console's `ws log on` turns it back on, and the cache then does less.
