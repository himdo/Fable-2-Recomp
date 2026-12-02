# Option to turn off the UI text shadow: overview

**Status:** no commit yet (research only) · **Commits:** none · **Last checked against:** 57dfcbf

## What it does

It's a requested option, not built yet. The game draws a soft shadow under its on-screen text (HUD, quest titles, subtitles). On a large, sharp PC screen that shadow can make the text look blurry or heavy. The option would let you turn the shadow off. By default nothing would change.

## What's known

The player who asked for it already did a lot of digging. The shadow isn't stored in the menu layouts, the scripts or the fonts, so it must be drawn by the game's code or its graphics shader. There are two ways to find it, and the quicker one will be tried first.

## What players need to do

Nothing yet. When it's ready, it will be a setting in the config file and probably in the launcher.
