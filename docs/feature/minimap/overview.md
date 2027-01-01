# Minimap: overview

**Status:** open draft PR #336 · **Commits:** none on master yet · **Last checked against:** dbdd03b

## What this is

A minimap in the corner of the screen. Fable II never had one: it shows the way with the glowing trail, and the full map is in the pause-menu book. The goal is a small map showing where you are and which way you face, where your current quest leads, the people and enemies around you, and in the end the map of the region itself. A first version works. It's off by default; a setting turns it on. The details are in [technical.md](technical.md).

## What works now

- The round, hand-painted map of the area you're in shows in the bottom-right corner, with a gold arrow for where you are and which way you face.
- We tried it in Bowerstone Market, Old Town, Bower Lake and Westcliff. The arrow points the way you walk. Standing in Bowerstone's city gate, it's exactly in the gap in the wall on the map.
- The green crosses painted on Bowerstone's map for the exits aren't exact: the loading screen comes a bit before you reach them.
- When the glowing trail is on, its route shows on the map as a thin gold line, with a dot where it ends. With a real quest (Slave Rescue) it followed the road out of Bowerstone Market and got shorter along the way. The game works out a new route every time you step off the trail; the map keeps the last one until the new one is ready, and draws the way you walked back to it, so the line goes around a corner with you. We tried corners in the game, and they work well enough for now.
- The trail also works in the next area: in Bower Lake the path is drawn nicely across the map.
- The map can also show merchants (green dots), villagers (white dots) and enemies (red dots). Each of those, the arrow and the trail has its own switch. Villagers are off at first, because a town has a lot of them; the rest is on.
- We tried those dots one evening. There were a lot of green ones, even with the shops closed, and the town crier had one too. That's fine for now: you can switch them off. Enemies kept their red dot after they died; we fixed that, and it works in the game. So do the separate switches.
- The shop coins you see on some maps are painted into the game's own picture, so they're always there. We tried marking shops ourselves, but found none to mark in Bower Lake or Bowerstone Market, so we took that out again.
- Some quests have no trail at first, and then the map has no line either. Slave Rescue only gets one once you've spoken to the guard.
- Caves show their own picture, without an arrow, because that picture isn't a map.
- It hides on loading screens, in the pause menu, in shops, behind message boxes, with the expression wheel open, in photo mode, in videos and in cutscenes. We tried the cutscenes with the opening of a new game: it was gone during the video and the scenes with Rose, and there while walking in between. After a menu or a cutscene it waits about a second and then fades in, so it doesn't show over a closing menu or flash between two scenes that follow each other closely.
- It costs about 1 millisecond a frame.
- It only reads from the game. The saves were unchanged after the tests.
- The pause menu's own map shows you in the same place as ours.

## What we found

- **The game has the logic for a minimap, but not the picture.** There's a hidden switch, and behind it real code for a small round map in the corner with a ring, an arrow for you and markers. In the running game, the pieces it would draw on the screen aren't there, so it can't show anything. Telling the game directly to show it made the game crash.
- **Turning the switch on doesn't show it by itself.** It lets you bring the minimap up by holding something for under a second. We tried all 16 controller buttons in the game, one at a time, and none of them did it.
- **Each area has its own map picture.** The game files hold 70 round, hand-painted maps, one per town, region, cave and dungeon, plus 24 small marker icons. Caves get a picture instead of a map. The game also stores, per area, which way north is and how big the area is, which is what's needed to put you in the right spot on the picture.
- **The recomp can draw its own minimap** on top of the game, as it already does for photo mode, and use those same pictures.
- **Most of what a minimap needs can already be read:** which way the camera faces, where you stand, which area you're in and who is nearby. Which people are enemies still needs a test in the game.

## What's next

Nothing is planned right now. What hasn't been tried is listed at the end of [technical.md](technical.md).

## What players need to do

Nothing: it's off by default. To turn it on, choose **Advanced options → Minimap → Show a minimap** in the launcher and save, or set `show_minimap = true` under `[minimap]` in `fable2_config.toml`. It takes effect the next time the game starts. While playing, the console commands `minimap overlay on` and `minimap overlay off` change it until you quit.

The switches for what it shows are in the same places: under the minimap's own switch in the launcher (greyed out while the minimap is off), and as `minimap_arrow`, `minimap_trail`, `minimap_merchants`, `minimap_villagers` and `minimap_enemies` in the file. In the console, for example `minimap trail off`.
