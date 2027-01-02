# HUD mini-map: technical notes

**Status:** open PR #365 · **Commits:** 0c69611 · **Last checked against:** 7a07bdb

Labels: **Verified** means read in the generated code or measured in the game. **Inference** means reasoned, not tested.

## Goal

The pause menu's round region map on the HUD, bottom right, whole or zoomed in on the hero, with a row (Off / Standard / Zoom) on the game's own Options > Game page between Glowing Trail Brightness and Tutorials. Demon doors and family members on both maps.

## Design

### How the pause menu does it (Verified)

- `MapScreen_ReadRegionInfo_82410740` reads the region's `MinimapInfo` def: the picture's texture, its turn to north, an icon rotation, offset and scale, and `HasProperMinimap`.
- `MapScreen_SetUp_8240DD98` puts that texture on the map element: `*(element+4)` is the render record, type 2 (+10) is a model, with the texture handle at +512 and a changed flag at +548. It keeps the larger side of the region's bounds (region info +152) at page+52.
- `MapScreen_WorldToMap_8240FFB8` turns a world position into a place on the map from those page fields.
- The hero's arrow turns by (icon rotation + map rotation) minus the angle of `Entity_GetForward_821E70C8`.
- `MapScreen_UpdateQuestMarkers_8240F508` picks the markers and calls `MapScreen_PlaceMarker_82410390` for each.
- The map is only shown when byte +53 of the hero's player component (type 33) is set.

The HUD has code for a mini-map of its own (`Hud_BindMinimapElements_827CEAA8`), but `hud.bgf` has none of its elements, so it does nothing.

### The elements

`src/core/hotfunc/hud/HudMiniMap.cpp` overrides `Hud_Update_82293568`. The first update that wants the map gives the HUD's presentation a GUI Lua string with `GuiPresentation_RunLuaString_823F8908`, as the pause page does from native code. (`gui_auto_chunk.h` wasn't used: it waits for the HUD's own Lua to call something, which an idle HUD doesn't.) During play that function only queues the string (byte 100 of the GUI root is 0), so the pieces are looked up on later updates, and the string is given again every 30 updates until they are all there. After 600 it gives up with a warning in the log.

- Every picture in `hud.bgf` is inside a component, and GameFace only clones within one time context. So the chunk clones a small component, `HenchmanOffScreenWorldIcon`, into `Scene.Layer` as `HudMiniMap`, and then copies the picture inside it once per piece: map, frame, glass, north mark, dog, hero, eight quest markers, twelve demon doors and family members, thirty-two orbs for people, sixteen for friendly fighters, sixteen for enemies, six for Heroes, twelve for sellers, the twenty-two strips of Zoom and forty-eight parts of shop coins.
- For Lua, `clone()` keeps the old name and puts the copy last, so each copy is renamed. The game's own lookup, `Gui_FindElement_823F8C30`, goes by the name given to `clone()` instead: an element that was only renamed isn't found.
- The component draws nothing until it is sent to a slide. Slide 3 (`NonClamped`) keeps the picture up without an animation. The slides set the size of the component's own picture, so that one is hidden and isn't used as a piece.
- A component that hasn't been started lists no children once the HUD is running. With the map Off at start and turned On later, the first run therefore only starts it, and the next one adds the pieces.
- The component's own opacity doesn't reach what is in it, but its `Icon` group's does, so the map's opacity is set on that group.
- Sizes and offsets are the pause menu's own, scaled as one group (`kScale` in `src/core/hud_minimap.h`).
- `g_HUD.Enable` / `Disable` set the opacity of `Scene.Layer`, so the map fades with the HUD.
- The group is looked up on every update. A new HUD doesn't have it, and gets one.

### Every update

- The region is read again when it changes, and every 64 updates, because its picture can change with the story.
- Positions come from the game's projection, called with a block of guest memory that has the pause page's fields.
- The quest markers come from the game's own function, every fourth update. `MapScreen_MeasureMap_82410150` and `MapScreen_PlaceMarker_82410390` are overridden: while the HUD asks, the first says yes and the second writes the marker down. At any other time they are the game's.
- Their pictures: `minimap1.tex` (gold seal) for the current quest, `minimap3.tex` (green seal) for other quests, `minimap17.tex` (yellow cross) for the exit towards the current quest. Read in game from the page's marker elements (texture hash at +512 of the model) and the same as in the legend. The picture names in `pausemainmenu.bgf` (`minimap2`, `minimap4`) are out of date. The seals are drawn at 0.23, which gives them the size they have against the map in the pause menu.
- Markers beyond the picture's edge are put on the edge. The dog is hidden there instead.
- The map makes way for what the game puts in the same corner: the expression wheel's buttons (`wheelmenu.Buttons`) and the trade box (`CornerBox`). Their opacity is 0 while they are off, and the map gets what they leave (`CornerFree`).
- On a wide window the map moves out as far as the HUD's own edge elements (`EdgeShift`).

### Coming and going with the gestures

The gestures at the bottom left are the HUD's `dpad` element. Logged in game on every update:

| Element | What the game does with it |
|---|---|
| `dpad` | at y -260; a pause fades its opacity to 0 and back, each in about 0.45 s |
| `dpad.dpad` | y goes from 0 to 130 at once when a subtitle starts, and back at the end of its fade |
| `dpad.dpad.dpadmenu` | y goes from 60 to 0 when the HUD starts, before anything shows |
| `dpad.dpad.dpadmenu.group` | the gestures' own fade: out in about 0.2 s, in in about 0.27 s |

- The map's opacity is the product of the first three, times its own fade, times what the corner leaves it. Its height is the sum of their offsets (`ReadGestures`).
- The last one can't simply be copied. `Hud_Update_82293568` closes the gestures whenever none of the four has something to offer (`Hud_UpdateGestures_82406650`), also in the middle of play: with every swing of a sword in one test. That would take the enemies off the map in a fight.
- So the map has a fade of its own (`FadeStep`). It follows the last element only while the screen is dark, and comes back when the picture has.
- Dark is read from the game's screen fade (Verified in `ScreenFade_Start_823B3E00` and `ScreenFade_GetColour_822C7968`): the object at +64 of the one at 0x834968A4 has the progress at +0, the seconds at +4, and the colours it goes from and to at +8 and +12, opacity last. `GUI.FadeScreenOut` / `FadeScreenIn`, loading and region changes all use it.
- During a region change the game leaves the gestures up on the black screen until the loading screen covers them (seen in game). The map does the same.

### Layers

From the bottom up: people, friendly fighters, Heroes, demon doors, shops, sellers, family, quest markers, enemies, dog, hero. Smaller z is nearer (`kFriendZ` to `kEnemyZ`).

- The shops aren't icons of the game's: their coins are painted into the region's picture, with the exits. So the parts of the picture with a coin are drawn a second time in their layer (`DrawShops`), each through three rectangles that cover its circle.
- `src/core/hud_minimap_shops.h` has the places of the 59 coins on the ten pictures with shops, out of 70 in `art/gui/minimaps`. They were found by comparing `minimap22.tex` to `minimap24.tex` with every picture that has anything painted on it. A picture is known by its texture handle, the FNV-1 hash of its path.
- The coins' opacity is 99. The region's picture has no see-through parts, and at 100 the orbs were drawn over the coins whatever their z (seen in game). `GuiElement_SetVisible_823F86F8` is made for an opacity of 100 and left such pieces on the map, so their opacity is set directly.
- A coin that touches the frame is left to the map itself, which goes under the frame.
- The pause menu's map has no such layers: there the doors and family lie on the painted shops.

### Sizes

The shops' coins and the exits' crosses are painted into the region's picture, about 18 of its 512 pixels across. Our icons are made as large (`IconScale` in `src/core/hud_minimap.h`).

| Icon | Pixels it fills of its 32 | Scale |
|---|---|---|
| people, friendly fighters, enemies (`minimap9`, `4`, `7`) | 14 | `kOrbScale` 0.281 |
| demon doors (`minimap20`, `21`) | 15 | `kDoorScale` 0.263 |
| family (`minimap14`) | 13 x 21, so 16.5 | `kFamilyScale` 0.239 |
| Heroes (`minimap6`) | 18, of which the green is 13 | `kHeroScale` 0.303, which makes the green as large as a fighter's orb |

- In Zoom the painted ones are enlarged with the map, and so is every icon: also the quest seals, the quest's yellow exit cross, the dog and the hero's arrow.
- The sellers' coins (`minimap22` to `24`) are what was painted into the pictures, pixel for pixel: `kCoinScale` 0.219.
- On the pause menu's map every marker is 20 units wide: `MapScreen_SetMarkerCorners_82410620` sets the corners of each copy, whatever its model says (Verified). The doors and family are scaled right after it. The game's own markers aren't touched.

### Enemies and people

The idea and the way to find them come from #336, checked here against the generated code.

- `OnWorldUpdate` (`HudMiniMap.cpp`, called from `fable_2_app.h`'s world hook) looks for them five times a second, only while the map is on the screen, and reads where they are on every world update. It runs at the start of a world update, on the world's thread, because the lists it walks belong to the world. It leaves up to 16 enemies, 32 friendly people, 16 friendly fighters and 6 Heroes, the nearest ones, behind a lock for the HUD's thread.
- Between two searches only their ids are kept (`Tracked`). `EntityById` is the game's own lookup, `EntityTable_FindById_82264448`: r3 = the world's entity table, the first word of the world object, r4 = the address of the id. It returns the entity, or 0 when it is gone.
- The positions used to come from the search itself, so the icons hopped: up to 3.1 map units at a time in Bowerstone Market, now 0.8 (somebody running). Following them costs about 18 us a world update, 44 at most.
- Everyone keeps their icon as long as they are shown (`AssignSlots`). In the order of who is nearest, icons that overlap changed places, 105 times in 145 seconds there.
- `EntitiesNear` reads the grid the game searches for things nearby (Verified in `EntityGrid_CollectNearby_823B1B30`): from the world object +12, +4, +4, +36, +4, +100. Bounds at +36 to +48, and per layer (count at 0x83496B1C, cell size as a shift at 0x8331A228 + 16 * layer + 4) the cells in a row at *(+8) + 20 * layer + 4 and the cells at *(+24) + 16 * layer + 4. Only the cells within 60 units of the hero are read (`CellsNear` in `hud_minimap.h`). An entity can be in several cells.
- An enemy is in the world, not a player, has health (component 36, the health at +20) above the game's own limit for dead, 0.0001, and a faction (component 133) that regards the hero as an enemy: `Faction_GetRelationship_822040D0` returns 4. That is also the test the difficulty's enemy health makes.
- The orb is `minimap7.tex`, from the same set as the pause menu's marker icons. It is hidden past the map's edge.
- A friendly person is alive, not an enemy by that test, not in the hero's family, and has the gossip component (type 155). Measured in game on everybody near the hero in three regions: all people have it, the dog, birds, chickens and a hobbe don't. The villager component (type 26) isn't enough: Hammer, Garth and Reaver don't have it. The picture is `minimap9.tex`, unused by the game.
- A friendly fighter is such a person with the block component (type 119, `CECBlock`: can parry), and gets `minimap4.tex`, a plain green orb. Measured in game: guards, a sheriff and a thug have it, like bandits and Lucien's guards, also the ones with guns; townspeople, monks and Spire slaves don't. In `globals.gdb` the bodyguards and the quests' own fighters have it too. The combat talk component (type 101) looks the same in game but is also on children.
- The Heroes (Hammer, Garth, Reaver, Theresa) get `minimap6.tex`. The word at +28 of an entity is the id of the row in `globals.gdb` it was made from (+32 points at the row). The quests have rows of their own, such as `QC140_Garth`, some without a known name, so `src/core/hud_minimap_heroes.h` lists all 73 that descend from the four characters' first rows. The lead hero component (type 144) doesn't tell them apart: Lucien has it too.
- How `globals.gdb` was read for that (Verified: it comes out exactly at the end of the rows, and the offsets match the addresses in the running game): number of rows at +4, size of the rows at +8, size of the layouts at +12, number of names at +16. The rows start at 0x18, each a layout's offset and then its values. A layout is a 16-bit count at +1, the field names' hashes and as many type words; value n belongs to field n. After the layouts come the rows' ids, in the same order as the rows, then a 16-bit number per row, then the names as pairs of name hash and id. Hashes are FNV-1, case kept. The field `parent` is the id of the row it is based on.
- Cost, measured in game: 0.1 to 0.3 ms for one search, with 260 to 810 entities near the hero.
- Not used from that pull request: its trail line and its dots for shops. The game has its own glowing trail.

### Sellers

Carriage drivers, town criers and travelling traders get a shop's coin instead of an orb (`src/core/hud_minimap_sellers.h`).

- The job is at +156 of the villager component (type 26; read by `LuaVillager_GetOccupation_8278A6B0`, Lua's `Villager.GetOccupation`). From `EJobType` in the game's scripts: 14 `JOB_COACH_DRIVER`, 31 `JOB_TOWN_CRIER`, 41 `JOB_TRAVELLING_TRADER`.
- A driver and a crier get the blue coin. A trader's coin goes by their shop: the word at +28 of their shop component (type 124) is the id of its row in `globals.gdb`. It has to be read from the trader, because two of the trader rows list 46 shops and get one at random.
- The lists hold every shop a trader can have: 23 with weapons or augments (red), 19 with clothes, dyes, hair or tattoos (green). The other 16 (food, drink, gifts, books, potions, dog collars) are blue. A shop's row gives its `Type` and the goods it buys, and its stock names the groups.
- The colours follow the region maps. Bower Lake's gypsy camp has three sellers, with augments, tattoos and general goods, and the map has a red, a green and a blue coin there. So augments count as weapons.
- Ship captains (job 29) and the gypsy traders (13) aren't included. Neither is Murgo, whose rows have other jobs.
- They are shown in the whole region, as the shops are (`FindSellersAndFamily`, once a second on the world's thread, the nearest 12), and followed like the others. One whose faction regards the hero as an enemy is a red orb, a family member the family's arrow.
- Cost, measured in game: about 1 ms once a second, 2.9 ms at most.

### Demon doors and family

`src/core/hotfunc/hud/MapPlaces.cpp` finds them for both maps (`Places`), once a second at most: on the HUD's update while its map is on, and when the pause menu's map is filled. It goes through the whole region's grid (`EntitiesNear` in `map_world.h`).

- A door is an entity with the demon door component (type 62). It stays in the world after it has opened, and so says nothing about its state. Each door's quest (`QO900` to `QO990`) switches a layer on when it opens, which the save keeps, so the door is open when that layer is active: `LuaLayers_IsLayerActive_82340768`, with the layer manager at *(world object +8) +4. `kDoors` has the layer for each of the nine regions, read in the quest scripts. `QO960` and `QO970` are never started.
- Bloodstone's door is the exception: it is in its quest's own layer, which goes when the quest ends. Its place is written in `kDoors`, and used when the open layer is active and there is no door.
- Family: the hero's family component (type 136) has a linked list of households at +16 (end marker at +20), with the spouse's id at +8 of a node and a list of children's ids at +16 (Verified in `PlayerFamily_IsFamilyMember_828259A0`, Lua's `PlayerFamily.IsFamilyMember`). An entity's id is at +20. The dead are left out.
- The pictures are in the game but unused: `minimap20.tex` (locked), `minimap21.tex` (open) and `minimap14.tex` (family).
- On the HUD they are hidden past the map's edge.
- On the pause menu's map they are added after the game's own (`MapScreen_UpdateQuestMarkers_8240F508`, once each time the page opens) with the game's `MapScreen_PlaceMarker_82410390`. That copies the model of a hidden element, `QuestGiver`, which has our picture for the length of the call.
- The legend's nine rows are all in use, so `MapScreen_FillLegend_8240FA10` is overridden to add rows 10 to 12, copies of the last one made with GUI Lua. That runs at once here, unlike in the HUD. The page's scroller is set up afterwards and measures what is there, so it reaches them. `PageGui()` is 0 on this page, so the presentation is the one the legend is given.
- On the HUD's map the family comes from `FindSellersAndFamily` in `HudMiniMap.cpp` instead, which follows them as they walk.
- Cost, measured in game: 0.4 to 1.6 ms, once a second.

### Zoom

The picture is a square with a round map in it. Enlarged, it would stick out of the frame, and GameFace offers no mask here. So it is drawn through a stack of eleven strips (`WindowStrip`, `ZoomWindow` in `src/core/hud_minimap.h`). Together they cover the frame's opening, and their corners end under its ring, which is opaque from about 169 to 185 units from the centre (measured on screenshots). They don't overlap, because that would show while the map fades.

- Each strip shows its own part of the texture. The game draws a texture at `scale * uv + pivot`, with v going up, from the texture's `scaleu`, `scalev`, `pivotu` and `pivotv` (`GuiTexture_ApplyScaleAndPivot_82815E00` passes only these four on). `positionu`, `positionv` and `rotationuv` exist too, but do nothing (tried in game).
- They are set natively on every update, through the same interface function as the opacity (`SetNumber`: vtable+72 of what the GUI's vtable+32 returns).
- The outermost two pixels of the picture are left out: its first row and column are a pale line, which the pause menu has under the ring.
- A strip is cut off at the picture's edge, because the game would smear the last pixels.
- In a region whose picture is turned to put north up (Fairfax Castle, -90 degrees), the strips are turned with it, and the hero's place is turned back to find it on the picture.
- The icons move, spread and grow with the map (see Sizes).
- Eleven more strips behind it fill what the map leaves open past the region's edge. They show a single point of the frame's texture, on its dark inner rim, so they need no picture of their own. A tint on the material (`diffuse.r`, `g`, `b`) had no effect.

### The options row

`src/core/hotfunc/difficulty/OptionsDifficultyRow.cpp` already added the Difficulty row to this page, and an override can only be defined once, so the Mini-Map row is there too. Its picker has index 6 and three choices: the game's own Off (`AddGameChoice` in `options_row.h`, shared with the invert rows), then our Standard and Zoom. The page's handler counts rows 0-4 in order, so `NextRow` corrects up and down around rows 1, 6 and 2.

Seven rows only fit closer together: 63 apart, with each value 28 below its label (85 and 40 in the game). Copying the Auto Joinable row a second time leaves its value blank, although the setting is right. `RedrawAutoJoinable` selects the other choice and then the right one, because `GuiElement_SetText_823F8268` ignores a text that stays the same.

### The setting

`[patches] hud_minimap` in `fable2_config.toml`: `"off"` (the default), `"standard"` or `"zoom"`, in any case. Anything else keeps the default. Accept applies it at once; the app writes the file on the UI thread (no file access on a game thread). Like `disable_msaa`, the config file wins over `fable_2.toml`, and a change in the F4 menu is written back. The launcher has no option for it, and its saves leave the line alone.

`[patches] hud_minimap_zoom_percent`: how much larger Zoom is than Standard, 1 to 200, by default 130 (`ZoomFactor`: 2.3 times as large). The launcher has a slider and a number box for it on Advanced Options > Patches, and keeps what is typed in the range. So does the game when it reads the file. The cvar of the same name takes effect on the next HUD update, refuses anything outside the range, and is written back to the file.

`[patches] map_icon_*`, eight switches, all `true` by default: `enemies`, `people`, `fighters`, `heroes`, `sellers`, `locked_doors`, `open_doors`, `family`. Read once, when the game starts; there is no cvar and no launcher option, and the launcher's saves leave the lines alone. What someone is gets decided first and the switch is looked at after that (`IconOn` in `HudMiniMap.cpp` and `MapPlaces.cpp`), so nobody falls back to another icon. The sellers' switch doesn't touch the shops' coins, which are part of the game's own picture. The legend gets a row only for the kinds that are on (`LegendKinds`).

## What changed

| File | Change |
|---|---|
| `src/core/hotfunc/hud/HudMiniMap.cpp` | new: makes, places and hides the map |
| `src/core/hotfunc/hud/MapPlaces.cpp`, `map_places.h` | new: demon doors and family, and their place on the pause menu's map and legend |
| `src/core/hotfunc/hud/map_world.h` | new: the region, its entities and their places, for both files |
| `src/core/hud_minimap_shops.h` | new: where the shops' coins are on the region pictures |
| `src/core/hud_minimap_sellers.h` | new: who gets a shop's coin, and which |
| `src/core/hud_minimap_heroes.h` | new: the database rows of Hammer, Garth, Reaver and Theresa |
| `src/core/hotfunc/hud/hud_minimap_world.h` | new: the search for enemies and people, called on the world's thread from `src/core/fable_2_app.h` |
| `src/core/hud_minimap.h` | new: the setting, the layout, the zoom maths and the grid cells to search, without game code |
| `src/core/hotfunc/options_row.h`, `src/core/hotfunc/camera/OptionsControlsRows.cpp` | `AddGameChoice`, moved out of the invert rows |
| `src/core/hotfunc/difficulty/OptionsDifficultyRow.cpp` | the Mini-Map row, the row spacing, `NextRow`, `RedrawAutoJoinable` |
| `src/core/fable2_config.{h,cpp}`, `src/core/fable_2_app.h`, `src/core/fable2_settings.h`, `src/core/fable2_engine_settings.h`, `config/fable2_config.toml` | `[patches] hud_minimap`, `hud_minimap_zoom_percent` and their cvars; `map_icon_*` |
| `launcher/Fable2.Launcher/Fable2ConfigFile.cs`, `MainWindow.axaml`, `MainWindow.axaml.cs` | Mini-Map Zoom |
| `locales.txt` | the texts of the row, of the legend and of the launcher's option |
| `fable_2_manifest.toml` | names for the functions used here |
| `tests/native/test_hud_minimap.cpp` | tests |

## Verification

In game (Windows, release build, 2026-12-31), one save:

- Bowerstone Market: picture, north mark, hero arrow, shops and quest markers match the pause menu's map side by side. Brightwood and Bower Lake show their own maps. The arrow turns with the hero.
- No map in a cave without one (Hobbe cave, Thag's cave), and it comes back in the next region.
- Logged on every update next to the gestures: the map's opacity is theirs throughout a pause, and it rises and falls with them in the same update for a subtitle. With `GUI.FadeScreenOut` it goes within 0.1 s of them, and with `FadeScreenIn` it is back about 0.3 s before them, as soon as the picture is. On a journey both stay up until the loading screen.
- Sellers: the driver and the crier of Bowerstone Market, Oakfield's crier, and three traders at Bower Lake. Two of those were asked for their goods: the red coin sold blunderbusses, a green one dyes.
- Sizes: next to the painted coins and crosses on screenshots of Bowerstone Market, Bloodstone and Brightwood, in Standard and Zoom; a locked door on the pause menu's map in Bloodstone. A Hero's green next to a guard's orb in Zoom.
- Layers, in Bowerstone Market's crowd, in Standard and Zoom: the coins lie over the people and under the quest seals, in exactly the colours and places of the painted ones. Bloodstone's and Oakfield's coins too. None are left after going from Bloodstone to Brightwood, which has no shops.
- It comes back after pausing, and hides with `ui hud off`, a message box, the expression wheel and the trade box.
- 21:9 and 4:3: it stays at the right edge.
- Options > Game: seven rows in the right order, up and down through all of them. Off, Standard and Zoom come round in both directions. Accept applies the choice at once and saves it, Cancel changes nothing, and the page shows the right value when opened again. Started in Off, both other choices work, and so does going back to Off. Options > Controls still shows its own choices.
- Zoom at 1.5x, compared with an enlarged screenshot of Standard: the same picture at the same place in Bowerstone Market, Bower Lake, Westcliff, Wraithmarsh and Fairfax Castle (turned picture). Nothing sticks out of the frame, the hero stays in the middle while walking, markers outside sit on the edge. No map in the `TempleOfEvil` region, which has none, and it is back in the next region. 21:9 and 4:3 too.
- Zoom at 1.65x (an earlier value): the same comparison in Westcliff and Fairfax Castle. The dog's icon shows in both views, at the same place on the map.
- Zoom at 1.8x (an earlier value): the same comparison in Bowerstone Market and Bower Lake.
- Enemies, in Bower Lake and Bowerstone Market, in Standard and Zoom: three hobbes made with `spawn` and four enemies already there got orbs (7 found), three chickens and the people of Bowerstone none. After `kill` on the three hobbes, 4 were left with the bodies still lying there, and none after `killall`. The orbs keep their place on the map while the hero walks. None after going to another region, none with the map Off.
- People, in Bowerstone Market, in Standard and Zoom: townspeople and shopkeepers are pale, a spawned bandit and one of Lucien's guards red, a made family keeps its arrowheads. A guard made hostile with `Faction.AddTemporaryEntityRelationship` turns red, and the orb goes when they die. None are left after going to another region.
- Heroes: `QC080_Hammer`, `QC090_BWGarth`, `QC180_Reaver` and `GuildTheresa`, spawned in Bowerstone, are green with a gold rim; so are the Garth and Theresa the game itself places at the start of `QC160`.
- Friendly fighters, in Standard and Zoom: Oakfield's own guard on patrol is green among pale townspeople. In Bower Lake a guard, monk, Hammer, bandit and bodyguard made in a line are green, pale, green with a gold rim, red and green. A child is pale. A guard made hostile turns red, and a killed one's orb goes.
- Quest markers, side by side with the pause menu's map: green seals in Oakfield, a gold one there after The Sculptor was made the current quest, and the yellow cross for it in Bower Lake.
- Demon doors: in all nine regions, orange-red at first and green with the open layer switched on by hand. Bloodstone is also green with its quest's layer off and the door gone. The same on the pause menu's map in Bower Lake and Bloodstone, with the HUD's map Off too.
- Family: a family made with `quick family` shows on both maps and moves with its members; one killed with the console goes. The three legend rows show after scrolling down.
- Saving in the launcher keeps the choice made in the game.
- The zoom percentage, in Bowerstone Market: 1, 130 and 200 against Standard, changed while playing; 201 is refused. In the launcher: 500 is saved as 200, 0 as 1, and text leaves the last number.

Again on 2027-01-01 after the move to SDK 0.15 (Windows, Vulkan only): in Bowerstone Market, Off, Standard and Zoom from the console and from Options > Game (Accept and Cancel), saving to `fable2_config.toml`, zoom at 130 and 200 percent with 201 refused, hiding with `ui hud off`, and the orbs of two hollow men coming and going. The other regions, sizes and markers were not repeated.

The icon switches, on 2027-01-02 (Windows, Vulkan, SDK 0.15; the same runs on the SDK before it with D3D12), in Bower Lake with a monk, a guard, Hammer, a hobbe and a family made from the console:

- No `map_icon_*` lines in the file: every icon shows, as before.
- All eight off: only the hero, the dog, the quest markers, the exits and the painted coins are left, and the pause menu's legend ends with its own last row.
- People, Heroes, sellers and locked doors off: enemies, the open door and the family stay, and the legend has two new rows.
- People, fighters and Heroes off one at a time: only that orb goes, and nobody gets another one.

Automated: the native layout tests, the launcher config tests, the Python tests and the manifest name check.

## Not tested

- A demon door opened by playing its quest, and a family from a normal marriage.
- The shops on the maps of the later chapters (`bowerlake_ch3`, `bws_slums_ch2`, `bws_slums_ch3`, `ravenscar_ch2`, `westcliff_ch2`): their places were found in the same way, but not looked at in game.
- The sellers whose coin is known only from the database: the traders with blue coins, hair, tattoos and augments.
- The trade box since the map fades for it instead of going at once. It uses the same code as the expression wheel, which was looked at.
- Legend texts in other languages: they are in English only.
- Cutscenes, co-op and loading a second save in one session.
- Guards who turn on the hero after a real crime (tested with the script call only).
- People and Heroes added by the two add-ons: a version of a Hero that isn't in `globals.gdb` would show as a pale orb.
