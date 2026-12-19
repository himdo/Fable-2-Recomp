# Minimap: overview

**Status:** no commit yet (research only) · **Commits:** none · **Last checked against:** 36dc2bc

## What this is

Research towards a minimap in the corner of the screen. Fable II never had one: it shows the way with the glowing trail, and the full map is in the pause-menu book. The goal is a small map showing where you are and which way you face, where your current quest leads, the people and enemies around you, and in the end the map of the region itself. Nothing has been added to the game yet. The details are in [technical.md](technical.md).

## What we found

- **The game has a finished-looking minimap that was switched off.** There's a hidden switch, and behind it real code: a small round map in the corner with a ring, an arrow for you and markers, which steps between off, small and large with a sound. No part of the finished game turns the switch on.
- **Turning the switch on doesn't show it by itself.** It lets you bring the minimap up by holding one button for under a second. We don't know which button yet.
- **Each area has its own map picture.** The game files hold 70 round, hand-painted maps, one per town, region, cave and dungeon, plus 24 small marker icons. Caves get a picture instead of a map. The game also stores, per area, which way north is and how big the area is, which is what's needed to put you in the right spot on the picture.
- **If the hidden minimap turns out broken, the recomp can draw its own** on top of the game, as it already does for photo mode, and use those same pictures.
- **Most of what a minimap needs can already be read:** which way the camera faces, where you stand, which area you're in and who is nearby. Where the quest trail leads and which people are enemies still need a test in the game.

## What's next

One short session in the game: turn the switch on, hold each button in turn to find the one that brings up the minimap, and take pictures of what it looks like. That decides whether the feature switches on the game's own minimap or draws a new one with the game's pictures.

## What players need to do

Nothing yet.
