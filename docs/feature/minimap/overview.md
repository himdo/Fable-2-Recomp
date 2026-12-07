# Minimap: overview

**Status:** no commit yet (research only) · **Commits:** none · **Last checked against:** 36dc2bc

## What this is

Research towards a minimap in the corner of the screen. Fable II never had one: it shows the way with the glowing trail, and the full map is in the pause-menu book. The goal is a small map showing where you are and which way you face, where your current quest leads, the people and enemies around you, and in the end the map of the region itself. Nothing has been added to the game yet. The details are in [technical.md](technical.md).

## What we found

- **The game may already have a minimap that was never switched on.** Its screen layout contains a part called "Minimap", and the engine has a matching on/off switch that nothing in the finished game uses. Nobody has turned it on and looked yet. If it works, the feature could be as small as switching it on.
- **If it doesn't, the recomp can draw its own.** It already draws photo mode and the difficulty cards on top of the game, and a minimap would be drawn the same way.
- **Most of what a minimap needs can already be read:** which way the camera faces, where you stand, which region you're in and who is nearby. A few pieces, such as where the quest trail leads and which nearby people are enemies, haven't been tried yet.
- **The map image is the hardest part.** The region maps are in the game files, but there is no way yet to tell where on the picture a spot in the world is.

## What's next

Two short test runs on a Windows PC: one that turns the hidden minimap on and takes pictures, and one that checks what the remaining pieces of information look like. What they show decides whether the feature switches on the game's own minimap or draws a new one.

## What players need to do

Nothing yet.
