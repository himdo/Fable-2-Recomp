# Minimap: overview

**Status:** no commit yet (research only) · **Commits:** none · **Last checked against:** 36dc2bc

## What this is

Research towards a minimap in the corner of the screen. Fable II never had one: it shows the way with the glowing trail, and the full map is in the pause-menu book. The goal is a small map showing where you are and which way you face, where your current quest leads, the people and enemies around you, and in the end the map of the region itself. Nothing has been added to the game yet. The details are in [technical.md](technical.md).

## What we found

- **The game has the logic for a minimap, but not the picture.** There's a hidden switch, and behind it real code for a small round map in the corner with a ring, an arrow for you and markers. In the running game, the pieces it would draw on the screen aren't there, so it can't show anything. Telling the game directly to show it made the game crash.
- **Turning the switch on doesn't show it by itself.** It lets you bring the minimap up by holding something for under a second. We tried all 16 controller buttons in the game, one at a time, and none of them did it.
- **Each area has its own map picture.** The game files hold 70 round, hand-painted maps, one per town, region, cave and dungeon, plus 24 small marker icons. Caves get a picture instead of a map. The game also stores, per area, which way north is and how big the area is, which is what's needed to put you in the right spot on the picture.
- **The recomp can draw its own minimap** on top of the game, as it already does for photo mode, and use those same pictures.
- **Most of what a minimap needs can already be read:** which way the camera faces, where you stand, which area you're in and who is nearby. Where the quest trail leads and which people are enemies still need a test in the game.

## What's next

Draw our own minimap on top of the game, using the game's hand-painted maps. The first version would show the round map of the area you're in, with an arrow for where you are and which way you face. The quest trail, villagers and enemies come after that.

## What players need to do

Nothing yet.
