# HUD mini-map: overview

**Status:** open PR #365 · **Commits:** 0c69611 · **Last checked against:** 85ff8f0

## What it does

The round region map from the pause menu is now also on the screen while you play, at the bottom right. It shows:

- the region you are in, as the pause menu draws it;
- your hero, as an arrow that turns with you;
- your dog;
- enemies near you, as red orbs. They are the ones hostile to you, up to 60 metres away and at most the nearest 16, and an orb goes when its enemy dies. Animals get none;
- friendly people near you, as pale orbs: townspeople, traders and so on, up to 60 metres away and at most the nearest 32. One who turns on you becomes a red orb. Your family keeps its own icon;
- friendly people who can fight, such as guards, sheriffs and bodyguards, as plain green orbs, up to 60 metres away and at most the nearest 16;
- Hammer, Garth, Reaver and Theresa, as green orbs with a gold rim, also up to 60 metres away;
- the region's demon door, as an orange-red square while it is locked and a green one once it is open;
- your spouses and children who are in the region, as yellow arrowheads;
- the quest markers the pause menu shows: a gold seal for the current quest, green seals for other quests and a yellow cross for the exit towards the current one. One beyond the map's edge sits on the edge, in its direction.

## What's different now

- **Options > Game** has a new row, **Mini-Map**, between Glowing Trail Brightness and Tutorials. Press Accept to apply it.
  - **Off** (the default): no map, as before.
  - **Standard**: the whole region.
  - **Zoom**: 130% larger, so 2.3 times as large. The launcher can change that, from 1 to 200%: Advanced Options > Patches > Mini-Map Zoom. Your hero stays in the middle and the map moves. Past the region's edge the frame is dark brown.
- The **pause menu's map** shows the demon doors and your family too, and its legend has a row for each: Demon Door (Locked), Demon Door (Open) and Family. This doesn't depend on the Mini-Map row. The orbs for people and enemies are only on the mini-map.
- A demon door is on the map before you have found it.
- Places without a map of their own don't show one, as in the pause menu.
- Carriage drivers, town criers and travelling traders have a shop's coin, anywhere in the region. Drivers and criers are blue. A trader's coin goes by what they sell: red for weapons and augments, green for clothes, dyes, hair and tattoos, blue for the rest.
- The icons for people, enemies, demon doors and family are as large as the map's own shop coins and exit crosses. In Zoom all icons grow with the map. A Hero's gold rim comes on top of that.
- Where icons lie on each other, the order from the bottom up is: people, friendly fighters and Heroes, demon doors, shops and sellers, family, quest markers, enemies. Your dog and your own arrow are above them all.
- It comes and goes with the gestures at the bottom left: it fades with them for the pause menu and when the game fades the screen, comes back with the picture, and moves up while there is a subtitle. On a journey to another region both stay until the loading screen covers them, as the gestures always have.
- The gestures also hide when they have nothing to offer, with every swing of a sword for one. The map stays up then.
- It fades out for the expression wheel's buttons and the trade box, which use the same corner.

## What players need to do

The map is off until you turn it on. Use the row in Options > Game, or `hud_minimap = "off"`, `"standard"` or `"zoom"` under `[patches]` in `fable2_config.toml`. The zoom is `hud_minimap_zoom_percent` there.

Each of the new icons can be switched off in the same place, with `false`. It is then not shown, and nobody gets another icon instead. Restart the game to apply it.

| Setting | Icon | Where |
|---|---|---|
| `map_icon_enemies` | enemies | mini-map |
| `map_icon_people` | friendly people | mini-map |
| `map_icon_fighters` | friendly fighters, such as guards | mini-map |
| `map_icon_heroes` | Hammer, Garth, Reaver and Theresa | mini-map |
| `map_icon_sellers` | carriage drivers, town criers and travelling traders | mini-map |
| `map_icon_locked_doors` | a locked demon door | both maps and the legend |
| `map_icon_open_doors` | an open demon door | both maps and the legend |
| `map_icon_family` | your spouses and children | both maps and the legend |

With the last three off, the pause menu's map is the original one.
