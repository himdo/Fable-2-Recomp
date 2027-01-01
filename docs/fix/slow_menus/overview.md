# Slow menus: overview

**Status:** open PR · **Commits:** none · **Last checked against:** 1940984

Reported in [#299](https://github.com/himdo/Fable-2-Recomp/issues/299).

## What players saw

The main menu and the menus in the game felt slow, mostly on computers with an older processor. The frame rate looked fine, and lowering the graphics settings didn't help.

## What caused it

The recomp moves the menus to the edges of a wide window. To do that, it searched through the whole menu for the parts to move, many times a second, even on a normal 16:9 window where nothing has to move. On a slower processor that search took so long that the menu itself fell behind. The picture was still drawn at full speed, so the frame rate didn't show it.

## What's different now

The recomp remembers which parts it moves and only searches again when something changes. This option (**Menu layout cache**) already existed, but it was off. It is now on for everyone.

On our test PC (an Intel i5-8600K from 2017) the main menu went from about 16 to about 29 updates a second. The game aims for 30.

## What players need to do

Nothing. If you used a test build from after 29 December 2026, your settings file may still have the option off: turn on **Menu layout cache** in the launcher, under **Advanced Options → Patches**.

## Known issues

If a part of a menu is in the wrong place, turn **Menu layout cache** off, and report which menu it was and the shape of your window.
