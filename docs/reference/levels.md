# The level list: every region, cave, tomb, demon door, DLC level and debug level

**Status:** no commit yet (research only) · **Last checked against:** 730ef80

Fable II's worlds are made of **levels**. Every level has a folder under `data\worlds\albion\` (inside `levels.bnk` / `streaming.bnk`), a **region path** the game loads it by, and usually a display name. This doc collects every level name found on the disc, grouped by kind, with the evidence for each. It is the reference for the console's `warp level <region> [marker] [world]` command and the `travel` presets in `src/lua/console_cmds.lua`.

Claims are labelled **Verified** (read out of a file in this repo), **Reported** (a source says so, not checked here) or **Inference** (reasoned, not tested).

## How levels are named and loaded (Verified)

- The engine loads a level with `Debug.LoadLevel(world, region, marker)`. The console's `warp level <region> [marker] [world]` and every `travel` preset call it. Every `Debug.LoadLevel` call in the three script banks passes the world `"Albion"`; the `"TestWorld"` calls live in `DebugMenu.txt` and the trade-show startup scripts.
- **Two worlds exist:** `Albion` (the game) and `TestWorld` (developer levels). No script or debug-menu entry uses any other world.
- A region is a folder path under `worlds\albion\`: a bare name for a region (`BWSMarket`), or `Caves\<parent>\<cave>`, `Tombs\<parent>\<tomb>`, `DemonDoors\<door>`, `DLC2\<dlc2 level>`.
- **Lookups are case-insensitive** (Inference from Verified evidence): the scripts spell the same level `Bowerlake` and `BowerLake`, `Caves\RavenScar\RVSRitualCave` and `Caves\Ravenscar\RVSRitualCave`, `caves\deepwood\rivercave` and `Caves\Deepwood\RiverCave`, `DreamWorld` (gameflow's debug-quest table) and `Dreamworld` everywhere else — and all of them work. Spelling still matters: `BWSCemetary` (the cemetery region and its cave parent) and `BWSCemetery` (the tombs parent) are two different folder names, both on the disc.
- Each level folder holds one or more **scenario** sub-folders (`defaultscenario`, plus chapter variants such as `chapter3_good`); the game activates one with `Layers.ActivateScenario(world, level, scenario)`. The debug menu switches Mystery Island's season this way. See "Scenario variants" below.
- The level data itself is in `levels.bnk` (2.5 GB, ~2103 file entries) and `streaming.bnk` (1.1 GB, 529 entries). Both TOCs use the compact bank layout (`nameLen` includes the NUL; 8-byte per-entry metadata: offset + size, not the script-bank 16 + 4·chunks). `tools/bnk.lua` does not parse them yet. **`levels.bnk`'s TOC is truncated**: its header declares a 65536-byte TOC holding only the first 751 of 2103 entries (alphabetical, from `bloodstone` to `caves\westcliff\palace…`); the rest of the stream never terminates. `streaming.bnk` parses completely and is the better source for the folder list.

## The main regions (11)

All Verified in the debug menu's Level page, the connection graph, the loading-screen data and the banks. Display names from the debug menu labels, `loadingscreendata.txt` and `fasttravellist.txt`.

| Region (warp path) | Name | Notes |
| --- | --- | --- |
| `BWSMarket` | Bowerstone Market | `travel bowerstone`, `travel colosseum` presets; map group "Bowerstone" |
| `BWSSlums` | Bowerstone Slums | `travel slums` |
| `BWSCemetary` | Bowerstone Cemetery | folder is misspelled "Cemetary" (no second "e"); the tombs use `Tombs\BWSCemetery\` |
| `BowerLake` | Bower Lake | `travel bowerlake` |
| `Brightwood` | Brightwood | `travel brightwood` |
| `FairfaxCastleGardens` | Fairfax Castle Gardens | `travel fairfax`; map shows it as "Fairfax Castle"; contains `Fairfax Castle` and `LuciensTower` (below) |
| `Ravenscar` | Oakfield | `travel ravenscar`; "formerly Ravenscar" per the debug menu label |
| `DunecrestNew` | Rookridge | "formerly Dunecrest" per the debug menu label; the old name survives in `Caves\Dunecrest\*`, audio sets and quest scripts |
| `Westcliff` | Westcliff | `travel westcliff` |
| `Wraithmarsh` | Wraithmarsh | `travel wraithmarsh` |
| `Bloodstone` | Bloodstone | `travel bloodstone` |

## Story and special levels (8)

| Region | Name | Evidence / notes |
| --- | --- | --- |
| `Crucible` | The Crucible (Westcliff arena) | Debug menu "Load Crucible (WC)"; connects from Westcliff |
| `Dreamworld` | Dreamworld | The music-box dream level (quest QC230); debug menu entry; scripts also spell it `DreamWorld` |
| `TatteredSpire` | The Tattered Spire | `travel spire`; final-dungeon level with `chapter3`/`chapter4` scenarios |
| `TempleOfEvil` | Temple of Evil / Temple of Shadows | `travel temple`; in Rookridge |
| `Reaver Beach (Bloodtsone)` | Reaver's Beach / Bloodstone Cove | Graph + debug menu; the folder name keeps the disc's "Bloodtsone" typo |
| `Fairfax Castle` | Fairfax Castle (interior) | Connection graph only: loads from `FairfaxCastleGardens`, connects to `LuciensTower`. The castle interior (Lord Lucien's house; the post-story "Castle Fairfax" quest) |
| `LuciensTower` | Lucien's Tower | Connection graph only, reached from `Fairfax Castle`. The castle's tall tower (Lucien's study; Reported: the walkthroughs call it the crenellated tower where Rose and the hero were shot) |
| `Deepwood` | Deepwood (sub-area of Brightwood) | Graph target only (`Caves\Deepwood\*` connect to it); the `Caves\Deepwood\` folder exists in `streaming.bnk`, but there is no `Deepwood` region folder or debug-menu entry — Inference: a sub-area of Brightwood, not a standalone level |

## Caves (28)

`Caves\<parent>\<cave>`. Display names from `loadingscreendata.txt` / `fasttravellist.txt` / debug menu labels. All Verified except the notes.

| Region | Name | Notes |
| --- | --- | --- |
| `Caves\Bloodstone\Bloodstone_Assault` | Reaver's Back Passage | The Bloodstone Assault quest cave (QC200); connects from Bloodstone |
| `Caves\Bloodstone\PirateCave` | — | Graph only |
| `Caves\Bloodstone\SinkHole` | Sink Hole | |
| `Caves\Bloodstone\SunkenShip` | — | Graph only |
| `Caves\Bloodstone\TreasureIsland` | Treasure Island | Map group "Uncharted" |
| `Caves\BowerLake\HillCave` | — | Graph only |
| `Caves\BowerLake\ThagsCave` | Thag's Cave / the Guild Cave | `travel thagscave` |
| `Caves\Brightwood\BWFarmCellar` | Farm Cellar / Secret Cellar | |
| `Caves\Brightwood\BrightwoodToDeepwoodCave` | — | Graph only; connector cave |
| `Caves\Brightwood\HengePit` | Henge Pit | The cut **Singing Sword** quest (QO390) runs entirely here — its script ships and checks `IsLevelLoaded("Caves/Brightwood/HengePit")`; not in the debug-menu list |
| `Caves\Brightwood\RuinsCave` | — | Graph only |
| `Caves\Brightwood\WellCave` | Well Cave | |
| `Caves\BWSCemetary\GravekeepersCave` | Gravekeeper's Cave / Shelly's Crypt | |
| `Caves\Deepwood\LakeDiveCave` | — | Graph only |
| `Caves\Deepwood\RiverCave` | River Cave / Forsaken Fortress | `travel rivercave`; fast-travel sign `Travel_ForsakenFortress` |
| `Caves\Deepwood\StatueCave` | — | Graph only |
| `Caves\Dunecrest\BanditStores` | — | Graph only |
| `Caves\Dunecrest\HobbeCave` | Hobbe Cave | |
| `Caves\Dunecrest\InnCave` | Inn Cave / Gemstone Grotto | |
| `Caves\Dunecrest\WaterfallCave` | Waterfall Cave / The Wellspring | |
| `Caves\GargoylesCave` | Gargoyle's Cave / Gargoyle's Trove | Directly under `Caves\`, no parent folder |
| `Caves\Ravenscar\HobbesCavern` | Hobbe Cavern / Echo Mine | |
| `Caves\Ravenscar\RVSRitualCave` | Ritual Cave | `travel ritualcave` |
| `Caves\Westcliff\PalaceCave` | Palace Cave / Howling Halls | |
| `Caves\Westcliff\RiverCave` | Forsaken Fortress? | Graph only; Inference: the same cave as `Caves\Deepwood\RiverCave` before a parent-folder rename — both carry the Forsaken Fortress name in `loadingscreendata.txt`/`fasttravellist.txt` |
| `Caves\Westcliff\SmugglersCave` | Smuggler's Cave | |
| `Caves\Westcliff\WestcliffExterior` | The Green Mile | Map group "TheGreenMile" |
| `Caves\Wraithmarsh\WellCave` | Well Cave | Distinct from the Brightwood Well Cave |

## Tombs (15)

`Tombs\<parent>\<tomb>`.

| Region | Name | Notes |
| --- | --- | --- |
| `Tombs\BowerLake\BowerLakeTomb` | Bower Lake Tomb | Graph only; QC060 hands out a `BowerLakeTombSeal` item |
| `Tombs\BowerLake\RescueMyBabyTomb` | Rescue My Baby Tomb | |
| `Tombs\BowerLake\SinkHole` | — | Graph only |
| `Tombs\BWSCemetery\HallOfTheDead` | Halls of the Dead | Fast-travel sign `Travel_ArchonsHeart`; the LCE/CE dungeon candidate |
| `Tombs\BWSCemetery\LadyGreysTomb` | Lady Grey's Tomb | |
| `Tombs\BWSCemetery\Warren1` | — | Graph only |
| `Tombs\BWSCemetery\Warren2` | — | Graph only |
| `Tombs\BWSMarket\EnchantedBook` | — | Graph only |
| `Tombs\BWSMarket\Nightmare Hollow` | Nightmare Hollow | `travel nightmarehollow`; the folder name contains a space |
| `Tombs\FairfaxCastleGardens\FairfaxTomb` | Fairfax Tomb / Fairfax Catacombs | |
| `Tombs\FairfaxCastleGardens\FountainTomb` | — | Graph only |
| `Tombs\TombBrightwood\TombBrightwood` | the Tomb (Old) | See "Cut and legacy" — the debug menu also loads the old path `TombBrightwood` directly |
| `Tombs\Wraithmarsh\ArchonsKnot` | Archon's Knot | Graph only |
| `Tombs\Wraithmarsh\HOTCrypt` | Shadow Court | |
| `Tombs\Wraithmarsh\WraithmarshToBloodstoneTomb` | Twin Blade's Tomb | |

## Demon doors (12)

`DemonDoors\<door>`. The folder name does **not** always match the region the door belongs to — the debug-menu labels and the connection graph agree with each other but not with the folder names (the regions were renamed during development). Verified against `levelconnectiongraph.txt` and `DebugMenu.txt`.

| Region | Debug-menu label | Graph: loads into |
| --- | --- | --- |
| `DemonDoors\BloodstoneDD` | Bloodstone DD | Bloodstone |
| `DemonDoors\BowerLakeDD` | Bower Lake DD | BowerLake |
| `DemonDoors\BrightwoodDD` | Bowerstone Cemetery DD | BWSCemetary |
| `DemonDoors\BWSCemeteryDD` | — (graph only) | BWSCemetary |
| `DemonDoors\CastleGardensDD` | — (graph only) | FairfaxCastleGardens |
| `DemonDoors\DeepwoodDD` | Wraithmarsh DD | Wraithmarsh |
| `DemonDoors\DunecrestDD` | Rookridge DD | DunecrestNew |
| `DemonDoors\Homestead` | Oakfield DD | Ravenscar |
| `DemonDoors\MarcusMemorial` | Fairfax Castle Gardens DD | FairfaxCastleGardens |
| `DemonDoors\RavenscarDD` | Brightwood DD | Brightwood |
| `DemonDoors\WestcliffDD` | Westcliff DD | Westcliff |
| `DemonDoors\WraithmarshDD` | — (graph only) | Wraithmarsh |

## DLC1 — Knothole Island (5)

| Region | Name | Notes |
| --- | --- | --- |
| `MysteryIsland` | Knothole Island | `travel mysteryisland`; has `summer`, `winter` and `defaultscenario` (autumn) scenarios — the debug menu switches seasons with `Debug.DLC_ActivateSummer/Winter` and `Layers.ActivateScenario` |
| `WinterShrine` | Winter Shrine | |
| `SummerShrine` | Summer Shrine | |
| `Tombs\Wraithmarsh\AutumnShrine` | Autumn Shrine | Despite the path, it belongs to the island (map group "MysteryIsland") |
| `ChamberOfSeasons` | Chamber of Seasons | |

## DLC2 — the Past / Present / Future / Colosseum (4)

`DLC2\DLC2_Past`, `DLC2\DLC2_Present`, `DLC2\DLC2_Future`, `DLC2\DLC2_Colosseum` (map group "DLC2"). Reported (Wikipedia): the pack is *See the Future*; its quests are QD050/060/070/100 and QO860 "Wraithmarsh Revisited", which loads `DLC2\DLC2_Past` — so the Past/Present/Future levels are Wraithmarsh across time (Inference from the quest scripts). The debug menu lists all four.

## TestWorld — developer levels (10)

Loaded with `warp level <name> "" TestWorld`. All Verified in `DebugMenu.txt` unless noted.

| Region | Notes |
| --- | --- |
| `TestLevel1` | The engine's default startup level: `startup.lua` calls `SetInitialWorldName("TestWorld")` / `SetInitialLevelName("TestLevel1")` |
| `E3_Demo` | The E3 2007 demo level (`E3Startup.lua`); not in the debug-menu list |
| `DogBed` | The GDC 2008 demo level (`GDCStartup.lua`; debug menu: "GDC DogBed Level") |
| `AlexDTestLevel` | Developer test level |
| `AndrzejTestBed` | Developer test bed |
| `combattestlevel` | Combat test level |
| `simulationtestlevel` | Simulation test level; `opinionsdebug.lua` also names `TestWorld`/`SimulationTestLevel` for its gossip tests |
| `populationtestlevel` | Population test level |
| `dogtest` | Dog test level |
| `ianltestworld2` | Developer test world |

## Cut and legacy content

- **Old region names.** Ravenscar → Oakfield and Dunecrest → Rookridge happened during development; the old names survive in folder paths (`Caves\Dunecrest\*`, `DemonDoors\DunecrestDD`), audio sets (`atmos_dunecrest`, `region_specific_dunecrest`) and the debug-menu labels ("formerly …"). `gameflow.lua`'s debug-quest table still registers QO235/QO240/QO470 to a level named `Dunecrest` (the retail region folder is `DunecrestNew`) — stale registrations, or a legacy level that still loads (Inference).
- **`TombBrightwood` — "the Tomb (Old)".** The debug menu loads the bare path `TombBrightwood` with that label; the connection graph carries `Tombs\TombBrightwood\TombBrightwood`. An old/removed Brightwood tomb level (Inference: superseded by `Caves\Brightwood\BWFarmCellar` and friends).
- **`Caves\Brightwood\HengePit` + the Singing Sword.** The cut QO390 quest's scripts ship and its only level reference is HengePit; the cave is in the connection graph but not the debug-menu list.
- **Graph-only levels (24).** `Fairfax Castle`, `LuciensTower`, `Deepwood`, `Caves\Bloodstone\PirateCave`, `Caves\Bloodstone\SunkenShip`, `Caves\BowerLake\HillCave`, `Caves\Brightwood\BrightwoodToDeepwoodCave`, `Caves\Brightwood\HengePit`, `Caves\Brightwood\RuinsCave`, `Caves\Deepwood\LakeDiveCave`, `Caves\Deepwood\StatueCave`, `Caves\Dunecrest\BanditStores`, `Caves\Westcliff\RiverCave`, `Tombs\BowerLake\BowerLakeTomb`, `Tombs\BowerLake\SinkHole`, `Tombs\BWSCemetery\Warren1`, `Tombs\BWSCemetery\Warren2`, `Tombs\BWSMarket\EnchantedBook`, `Tombs\FairfaxCastleGardens\FountainTomb`, `Tombs\TombBrightwood\TombBrightwood`, `Tombs\Wraithmarsh\ArchonsKnot`, `DemonDoors\BWSCemeteryDD`, `DemonDoors\CastleGardensDD`, `DemonDoors\WraithmarshDD` — real load targets in the game's own connection graph, but absent from the debug-menu list. Some are sub-levels loaded from a parent (the Warrens, the interior tombs); whether each one still loads in the retail game is untested.
- **The legacy `ScriptEnum.Regions` enum.** `luaenums.lua` defines a 27-name region enum that no script reads: mostly Fable-2 names plus Fable-1 leftovers (`OakvaleRuins`, `HerosGuild`, `BowerTomb`, `Burrows`, `EyrieCaverns`, `SlavePits`, `TempleOfSkorm`, `TheOldLands`, `TowerInterior`, `TowerTop`, `BowerstoneHeights`, `BowerstoneSewers`). Dead code — a leftover from the first game's or an early build's region list (Inference).
- **Demo levels.** `E3_Demo` and `DogBed` above; `E3Startup.lua` / `GDCStartup.lua` / `FeatureCompleteStartup.lua` are the trade-show startup variants, and `E3StartupConsoleScript.lua` reloads `TestWorld\E3_Demo` on F11.
- **Unused-engine-function leads** (bows, rapiers, `AddDebugPubItems`, …) live in [cut_content](../feature/cut_content/technical.md); they are items, not levels.

## Scenario variants (story states)

Levels ship several scenario folders and swap them as the story progresses (Verified in the two banks' TOCs; `Layers.ActivateScenario(world, level, scenario)` switches them). From `streaming.bnk` (complete) plus the readable part of `levels.bnk`:

| Level | Scenarios on the disc |
| --- | --- |
| `BWSMarket` | `defaultscenario`, `bwsmarket_chapter3` |
| `BWSSlums` | `defaultscenario`, `chapter2posh`, `chapter2slums`, `chapter3posh`, `chapter3slums` |
| `BWSCemetary` | `defaultscenario`, `ch3_cemetary` |
| `BowerLake` | `defaultscenario`, `chapter3` (plus `mainlevel`, `vistasspring` sub-areas) |
| `Brightwood` | `defaultscenario`, `chapter3abandonedfarm`, `chapter3bigfarm` (plus `mainregion`) |
| `DunecrestNew` | `defaultscenario`, `chapter3` (plus `centralregion`) |
| `FairfaxCastleGardens` | `defaultscenario`, `ff_chapter1`, `ff_chapter3` |
| `Ravenscar` | `defaultscenario`, `chapter3_good`, `chapter3_evil` |
| `TatteredSpire` | `defaultscenario`, `chapter3`, `chapter4` |
| `Westcliff` | `defaultscenario`, `chapter3` |
| `MysteryIsland` | `defaultscenario` (autumn), `summer`, `winter` |

`levels.bnk`'s TOC is truncated (751 of 2103 entries), so levels after `caves\westcliff\palace…` alphabetically may hold more variants that this list cannot see; `streaming.bnk` covers the levels that have streaming assets. The `_Area1` entries in `loadingscreendata.txt` (`DunecrestNew_Area1`, `Ravenscar_Area1`, `Westcliff_Area1`) are streaming sub-areas, not separate levels.

## Warp cheatsheet

`f2 travel <place>` uses the game's own script pairs (from `console_cmds.lua`'s `TRAVEL` table); `f2 warp level <region> [marker] [world]` takes any region from this doc. A region with spaces must be wrapped in single quotes, which the console strips: `f2 warp level 'Tombs\BWSMarket\Nightmare Hollow'`, `f2 warp level 'Reaver Beach (Bloodtsone)'`.

| Preset | Region | Marker |
| --- | --- | --- |
| `bowerstone` | `BWSMarket` | `PlayerStart` |
| `colosseum` | `BWSMarket` | `QO890_ColosseumHeroMarker` |
| `slums` | `BWSSlums` | `BSStartFromBMkt` |
| `bloodstone` | `Bloodstone` | `BloodstoneStartFromTreasureIsland` |
| `bowerlake` | `BowerLake` | `QC060_PStart` |
| `thagscave` | `Caves\BowerLake\ThagsCave` | `BLThagCaveStartFromBL_2` |
| `brightwood` | `Brightwood` | `Chapter3BigFarm` |
| `treasureisland` | `Caves\Bloodstone\TreasureIsland` | `""` |
| `ritualcave` | `Caves\Ravenscar\RVSRitualCave` | `PlayerStart` |
| `fairfax` | `FairfaxCastleGardens` | `FCGStartFromBMkt` |
| `mysteryisland` | `MysteryIsland` | `""` |
| `ravenscar` | `Ravenscar` | `QC160_StartMarker` |
| `spire` | `TatteredSpire` | `QC140_OfficersQuartersMarker` |
| `temple` | `TempleOfEvil` | `TOEStartFromDune` |
| `nightmarehollow` | `Tombs\BWSMarket\Nightmare Hollow` | `""` |
| `westcliff` | `Westcliff` | `WestcliffStartFromCrucible` |
| `wraithmarsh` | `Wraithmarsh` | `QC170_TempTeleportMarker` |
| `rivercave` | `caves\deepwood\rivercave` | `PlayerStart` |

Examples:

```
f2 warp level BWSMarket PlayerStart
f2 warp level Caves\Brightwood\HengePit
f2 warp level DemonDoors\BloodstoneDD
f2 warp level TestLevel1 "" TestWorld
```

## Sources

| File | What it gave |
| --- | --- |
| `data/scripts/Startup/DebugMenuLevelList.txt`, `DebugMenu.txt` | The game's own debug-menu level list (59 Albion entries; the 69-entry `DebugMenu.txt` Level page adds 9 TestWorld levels and "the Tomb (Old)") |
| `data/miscellaneous/levelconnectiongraph.txt` | The load-connection graph: 74 level keys + 3 target-only names; the source of truth for what connects to what |
| `data/miscellaneous/loadingscreendata.txt`, `fasttravellist.txt` | Map groups and display names; fast-travel points |
| `data/levels.bnk`, `data/streaming.bnk` TOCs | The level folder layout and scenario variants (levels.bnk truncated — see above) |
| `scratch/lua_dump/decompiled/**` | Decompiled script banks: `Debug.LoadLevel` calls, `gameflow.lua`'s debug-quest table, QO390's HengePit reference, `luaenums.lua`'s legacy region enum, `opinionsdebug.lua`'s TestWorld use |
| `data/scripts/Startup/startup.lua`, `E3Startup.lua`, `GDCStartup.lua` | Default startup level (`TestWorld`/`TestLevel1`), `E3_Demo`, `DogBed` |
| `src/lua/console_cmds.lua` | The `travel` presets and `warp level` wiring |

## Totals

94 level entries: 11 main regions + 8 story/special + 28 caves + 15 tombs + 12 demon doors + 5 DLC1 + 4 DLC2 + 10 TestWorld levels + the legacy `TombBrightwood` path. 24 of them (listed under "Cut and legacy") appear only in the connection graph; the rest are reachable through the debug menu, the `travel` presets, fast travel or the DLC fronts.

## Not tested

- No level was warp-loaded in a running build to confirm each one still loads (the graph-only and legacy ones especially).
- The truncated tail of `levels.bnk`'s TOC (entries 752–2103) was not recovered; the scenario-variant table may be incomplete for levels after `caves\westcliff\palace…`.
- Whether `DemonDoors\CastleGardensDD`, `BWSCemeteryDD` and `WraithmarshDD` are reachable in the retail game (they are graph entries but have no debug-menu or fast-travel point).

## Full list (copy-paste)

Every level's region path, one per line, in the order of the sections above: 11 main regions, 8 story/special, 5 DLC1, 4 DLC2, 28 caves, 15 tombs, 12 demon doors, the legacy `TombBrightwood` path, then the 10 TestWorld levels. Feed them to `warp level <region>`; for the last ten add the world: `warp level TestLevel1 "" TestWorld`. The two paths that contain spaces (`Tombs\BWSMarket\Nightmare Hollow`, `Reaver Beach (Bloodtsone)`) need single quotes on the command line: `warp level 'Tombs\BWSMarket\Nightmare Hollow'`.

```
BWSMarket
BWSSlums
BWSCemetary
BowerLake
Brightwood
FairfaxCastleGardens
Ravenscar
DunecrestNew
Westcliff
Wraithmarsh
Bloodstone
Crucible
Dreamworld
TatteredSpire
TempleOfEvil
Reaver Beach (Bloodtsone)
Fairfax Castle
LuciensTower
Deepwood
MysteryIsland
WinterShrine
SummerShrine
Tombs\Wraithmarsh\AutumnShrine
ChamberOfSeasons
DLC2\DLC2_Past
DLC2\DLC2_Present
DLC2\DLC2_Future
DLC2\DLC2_Colosseum
Caves\Bloodstone\PirateCave
Caves\Bloodstone\SinkHole
Caves\Bloodstone\SunkenShip
Caves\Bloodstone\TreasureIsland
Caves\Bloodstone\Bloodstone_Assault
Caves\BowerLake\HillCave
Caves\BowerLake\ThagsCave
Caves\Brightwood\BrightwoodToDeepwoodCave
Caves\Brightwood\BWFarmCellar
Caves\Brightwood\HengePit
Caves\Brightwood\RuinsCave
Caves\Brightwood\WellCave
Caves\BWSCemetary\GravekeepersCave
Caves\Deepwood\LakeDiveCave
Caves\Deepwood\RiverCave
Caves\Deepwood\StatueCave
Caves\Dunecrest\BanditStores
Caves\Dunecrest\HobbeCave
Caves\Dunecrest\InnCave
Caves\Dunecrest\WaterfallCave
Caves\GargoylesCave
Caves\Ravenscar\HobbesCavern
Caves\Ravenscar\RVSRitualCave
Caves\Westcliff\PalaceCave
Caves\Westcliff\RiverCave
Caves\Westcliff\SmugglersCave
Caves\Westcliff\WestcliffExterior
Caves\Wraithmarsh\WellCave
Tombs\BowerLake\BowerLakeTomb
Tombs\BowerLake\RescueMyBabyTomb
Tombs\BowerLake\SinkHole
Tombs\BWSCemetery\HallOfTheDead
Tombs\BWSCemetery\LadyGreysTomb
Tombs\BWSCemetery\Warren1
Tombs\BWSCemetery\Warren2
Tombs\BWSMarket\EnchantedBook
Tombs\BWSMarket\Nightmare Hollow
Tombs\FairfaxCastleGardens\FairfaxTomb
Tombs\FairfaxCastleGardens\FountainTomb
Tombs\TombBrightwood\TombBrightwood
Tombs\Wraithmarsh\ArchonsKnot
Tombs\Wraithmarsh\HOTCrypt
Tombs\Wraithmarsh\WraithmarshToBloodstoneTomb
DemonDoors\BloodstoneDD
DemonDoors\BowerLakeDD
DemonDoors\BrightwoodDD
DemonDoors\BWSCemeteryDD
DemonDoors\CastleGardensDD
DemonDoors\DeepwoodDD
DemonDoors\DunecrestDD
DemonDoors\Homestead
DemonDoors\MarcusMemorial
DemonDoors\RavenscarDD
DemonDoors\WestcliffDD
DemonDoors\WraithmarshDD
TombBrightwood
TestLevel1
E3_Demo
DogBed
AlexDTestLevel
AndrzejTestBed
combattestlevel
simulationtestlevel
populationtestlevel
dogtest
ianltestworld2
```

All Entires after the demon doors do crash on load.