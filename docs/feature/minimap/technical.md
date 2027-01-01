# Minimap: technical notes

**Status:** open draft PR #336 · **Commits:** none on master yet · **Last checked against:** dbdd03b

Claims are labelled **Verified** (read in this repo's code, docs or logs), **Tested** (seen working in the game, with where) or **Inference** (reasoned, not tested).

## Goal

A minimap on the HUD showing, in the end, the player's position and facing, the direction of the current quest (where the glowing trail leads), nearby villagers and enemies, and the region's map image. Retail Fable II has no HUD minimap: it has the glowing breadcrumb trail and the world map in the pause-menu book.

This first round is research done on a Mac (no game files, no `generated/`). It answers three questions from the code and docs: can the host draw on screen, what can be read about where the player is, and does the game already contain anything minimap-like. A second round on Windows runs the two probe scenarios below before any build work starts.

## Findings

### A. The game contains an unused HUD minimap, without its screen elements

Found on Windows in the decrypted image (`tools/xex_image.py`, `tools/image_refs.py`, `tools/image_dis.py`) and the generated code. All **Verified** there unless marked; names are in `fable_2_manifest.toml` under "Minimap research".

- **The switch.** `LuaDebug_SetMinimapEnabled_823AC5F8` is registered in the same block as `LuaDebug_SetDrawGUI_823AC520`, so the Lua name is `Debug.SetMinimapEnabled(bool)`. It only writes the byte at `0x83496970`. No shipped script calls it.
- **The switch only arms a gesture.** The one reader of that byte is `Minimap_UpdateHoldToCycle_823B4FA0`. Two input-event dispatchers (`InputEvents_Dispatch_823B41B0`, `InputEvents_DispatchSecond_82845ED0`) call it when all of these hold:
  - the event's type (`+44`) is 14;
  - the game state on top of the state stack has id 6. That is the world state (vtable `0x8200249C`), so normal play. **Tested:** the stack read `[6, 0]` while walking around. (Round 1 took this 6 for the event kind.)
  - an earlier handler, `InputEvents_OfferToHandlers_823B4590`, hasn't already used the event.

  When the event's id byte (`+8`) is then 7, it marks the event handled and adds the frame time to a timer. After 0.75 s it calls `Minimap_CycleSize_823FF4C0`. Event type 15 with id 7 resets the timer (`InputEvents_OnReleased_823B5010`). So turning the switch on shows nothing by itself. **Inference:** types 13, 14 and 15 are pressed, held and released. What sends id 7 is unknown: **Tested**, none of the 16 controller buttons does it in normal play (Results below).
- **Where to read it live** (**Tested**): `G` = the word at `0x834968A4`; the minimap object is `*(*(G+32)+24)`; the frame time is the float at `G+128`. `Minimap_CycleSize_823FF4C0` does nothing unless byte `+1` of the object is set and the cooldown (float at `+0x38`) is 0. In Bowerstone Market, `+1` was 1, `+2` and `+3` were 0, the cooldown and the size were 0, and the map size was 384.
- **Sizes.** `Minimap_CycleSize_823FF4C0` steps a state at `+0x3C`: 0 → 1 → 2 → 0. When flag `+2` or `+3` is set it skips 2 and goes 1 → 0. Each step:
  - plays a slide on HUD element 13 (2, 3, 1, or 4 for the short cycle) with `Gui_GoToSlide_823F9140`;
  - plays a sound;
  - blocks the next step for 2.25 s.

  **Inference:** the states are off, small and large. The sound is `SE_GUI_MINIMAP_SIZE`, and the skip flags come from the level fields `LargeMinimapAllowedInNewLevel` and `HasProperMinimap` (all three strings are in the image).
- **The screen elements are missing** (**Tested**, 2026-12-27, Bowerstone Market): all six slots below hold 0 in the running game, while other HUD slots (0, 2, 7 to 10, 12) are filled. So the lookups found nothing, and the native minimap has nothing to draw with. `Minimap_CycleSize_823FF4C0` doesn't check for this: calling it crashed the game with a read of guest `0x40`. **Inference:** that read is in `Gui_GoToSlide_823F9140`, which passes the empty element on to a virtual call (the crash's call chain wasn't symbolized).
- **The HUD elements.** `Hud_BindMinimapElements_827CEAA8` looks up, by name, `Minimap` (HUD slot 13) > `Icons` (14) > `RingAndPlayer` (15) > `Map` (16) and `Player` (17), and `Icons` > `MasterMapTokens` (18). That is a radar layout: a ring, a player arrow, a map image and marker tokens. The list is at `*(*(*(object+8)+32)+32)+8`, 8 bytes a slot. The `.bgf` files weren't found in the banks searched (`guiscripts.bnk`, `gui_models.bnk`, `gui_streaming.bnk`). **Open:** the Lua lookup `ui get Minimap` replied `ok`, but with no position or scale, and a check with a made-up name got no reply, so it doesn't show that an element exists.
- **The GameFace script is a stub.** `scripts\gameface\hud\minimap.lua` in `guiscripts.bnk` (loaded as `g_Minimap` by `guisetup.lua`) defines only an empty `onInitialize`. All the logic is native.
- **Per-level settings.** `Minimap_LoadLevelInfo_823FF658`:
  - stores max(width, height) of the level's integer bounds as the map's size (`+0x2C`);
  - sets the rotation (`+0x14`) to 0 and the image (`+0x0C`) to `Art\GUI\Legacy\mm_barrowfields.tex`, which isn't in the shipped bank;
  - then, if the level's `LevelData` def has a `MinimapInfo` node, overrides both with its `MinimapDegreesRotationToNorth` and `MinimapBackgroundImage`.

  Those field names, and `ShowMinimapInNewLevel` and `LargeMinimapAllowedInNewLevel`, are in the def-field tables in `levels.bnk`. Whether any level fills them in isn't checked.
- **Other flags.** `MiniMapEnabled` is one of a list of named feature flags (next to `RightStickCameraZoomEnabled` and `ExperienceSpendingEnabled`) that `sub_823CA178` reads or writes; **inference:** part of the save. A level-load function (`sub_821ED1E8`) reads `ShowMinimapInNewLevel` from the level def and passes the inverse to `sub_8240F0F8`. Neither is named yet.
- **Tested** (`tools/scenarios/console_bindings.txt`, `docs/feature/scenario_runner/`): `ui show Minimap` and `ui hide Minimap` (`GUI.ToggleElement`) run without an error. Nobody looked at whether anything appeared. **Inference:** nothing will, since the element's look is driven by its slides.
- **Verified:** the GameFace Lua bridge (`getElement`, `setAttribute`) did nothing while idle in gameplay. Chunks stay pending until a HUD script calls in (`docs/reference/gui_lua_bridge.md`, `docs/feature/scenario_runner/technical.md`, "Why not the HUD bridge (yet)"). Adding our own markers to the `Minimap` element would depend on that bridge.
- **Verified:** the "minimap quest markers" in `src/core/fable2_fit_window_ui.h` are on the pause-menu book's world map (clones of `ReusableTokens`), not on a HUD minimap.

### B. The host can draw its own overlay

- **Verified:** the SDK has an ImGui overlay layer that is painted on top of the game. The app already uses it for photo mode and the difficulty cards.
  - The pattern: subclass `rex::ui::ImGuiDialog`, override `OnDraw(ImGuiIO&)` and draw on `ImGui::GetForegroundDrawList()`.
  - Create the dialog in `Fable2App::OnCreateDialogs` (`src/core/fable_2_app.h`) and reset it in `OnShutdown`.
  - Templates: `DeadbeefDialog` (`src/diagnostics/fable2_deadbeef_overlay.h`, the smallest; currently disabled), `PhotoModeDialog` (`src/core/photo_mode_dialog.h`), `DifficultyDialog` (`src/core/difficulty_dialog.h`).
- **Verified:** `OnDraw` runs on the UI thread, inside the platform paint event (`thirdparty/rexglue-sdk/include/rex/ui/presenter.h`). It must read guest data from atomics or a snapshot that guest-side code writes, as photo mode does.
- **Images:**
  - **Verified:** static images go into ImGui's font atlas in `OnConfigureFonts` (`src/core/photo_mode_icons.h`).
  - **Verified:** an image that changes at runtime, such as a per-region map, would need `immediate_drawer()->CreateTexture`. The minimap is the first thing in the app to use it (section E).
  - **Verified:** some ImGui functions aren't exported from the runtime DLL (for example `ImDrawList::AddImageRounded`), so each call has to be checked.
- **Config and keys:**
  - **Verified:** a `[minimap]` section can follow `[photo_mode]` (`config/fable2_config.toml`).
  - **Verified:** `rex::ui::RegisterBind` can add a toggle key, as the SDK does for F3/F4/F7.

### C. Where the player is

- **Camera (Verified, used by the mouse camera and photo mode):** in `CECCamera`:
  - the eye position is at `+144`;
  - the current orientation quaternion is at `+176`;
  - `+108` is 1.0 for the hero camera and 0.0 for cutscene cameras.
  - The world is Z-up.
  - The yaw is `atan2(-f.x, f.y)`, where `f` is the camera's forward vector (`src/core/fable2_photo_mode.h`).
  - The `fable2_hook_direct_mouse_look` hook already reads the camera every frame, inside `CECCameraUpdateFrame_822A47C0` (`src/core/fable2_hooks.cpp`, `r31` = the camera).
- **Hero entity (Verified, matched in game):**
  - `Player1Entity()` in `src/core/hotfunc/difficulty/Difficulty.cpp` follows the chain from the player list, via `Player_GetEntity_8222C210`.
  - **Tested:** its position comes from its transform (`+124`), virtual function `+64` (`r3` = where to write it, `r4` = the transform). Its direction comes from `Entity_GetForward_821E70C8` (`r3` = where to write it, `r4` = the entity).
- **Lua (Tested, console scenarios):**
  - `hero:GetPosition()`, used by `pos` and `info`.
  - `Player.GetPositionOfCameraAssociatedWithPlayer` and `Player.GetForwardOfCameraAssociatedWithPlayer`, used by `campos`.
  - `GetLevelLoaded()`, used by `level`.
  - `Debug.GetAllEntitiesAroundHero(type, range)`, used by `near`.
- **Lua, not tried yet:**
  - `GetX()` on a position (`noclip` uses it, but no scenario checks it).
  - `hero:GetFacingDirection()`.
  - `Breadcrumber.GetTargetPosition` / `GetTargetLockingPosition`, `GetBreadcrumbEntity()`.
  - `QuestTracker.GetPrimaryQuestName`, `Faction.IsMyEnemy` (its native body is `LuaFaction_IsMyEnemy_82540338`).
  - `SearchTools.*`.
- **Limits (Verified):**
  - Console Lua runs on the world thread, one command per frame.
  - A per-frame script must never be registered with `GeneralScriptManager`, which writes it into saves (`src/lua/console_pump.lua`).
  - `GetPosition()` on a dead or missing entity crashes the engine, and `pcall` doesn't catch it (`src/lua/getPlayerPos.lua`).
  - **Inference:** so read the camera natively every frame, and poll Lua slowly (a few times a second) for entities and the quest target.

### D. Map images and the pause-menu world map

- **Verified (Windows):** `gui_textures.bnk` has 70 per-level minimap images under `Art\GUI\Minimaps\`, for example `Bowerstone`, `Bowerlake`, `Westcliff`, `bws_market`, `caves_*`, `demondoors_*`, `tombs_*`, `DLC2_Past/Present/Future`. It also has 24 legend icons, `Art\GUI\WheelIcons\Minimap\minimap1..24.tex` (32×32, coloured round tokens).
- **Verified (Windows):** `src/gui/gui_texture_bank.h` plus `DecodeCompressedIconToTile` (`src/gui/gui_tex_codec.h`) decode them. A throwaway exporter built on `tools/texture_export/main.cpp` wrote PNGs of a sample. What they show:
  - The minimap images are 512×512 (format `0xB0`), painted top-down and already cut to a circle.
  - `bws_market` is in an older style, with shop and exit markers baked in.
  - The cave ones are a picture of a cave, not a map. **Inference:** that is what `HasProperMinimap` = false means.
- **Verified:** the pause-menu book has a minimap page too. The image has the paths `Foreground.Pages.Contents.MiniMap.Player`, `.Dog`, `.Bowerstone`, `.Legend.CurrentObjective` and `.Legend.Fixed.KeyImage`, and the legend icons above. Its code is named `MapPage_...` in the manifest: `MapPage_SetUp_8240DD98`, `MapPage_GetLevelSettings_82410740`, `MapPage_PlacePlayerAndDog_8240F350`, `MapPage_PlaceMarker_824102E8` and `MapPage_WorldToPage_8240FFB8`. It places the player and dog on the same images with per-level settings, and our minimap uses the same formula (section E).
- **Verified:** region map textures are under `Art\GUI\WorldMap\<Region>\` (`docs/reference/lua_call_shapes.md`). The exporter decodes those too (format `0x10`).
- **Verified:** the map screen's own code isn't mapped. The known entry points still have generic names: the callers of `WorldMap_QuestCardRewards_828D69A8` and `WorldMap_QuestPageRewards_82901E30`. The id of the map screen in `PauseMenu_HandleEvent_82412378` is unknown.
- The mapping from world coordinates to the map image is in section E.

### E. Our own minimap (first version)

Off by default. `[minimap] show_minimap` in `fable2_config.toml` turns it on; it's read once at start-up, into the same switch that `minimap overlay on|off` changes during play (the command doesn't write the file). It only reads from the game.

The key isn't called `enabled`, because `Fable2ConfigFile.Write` and `tests/config/test_config_template.py` tell keys apart by name, without their section, and `[photo_mode]` already has an `enabled`: the launcher would never have added it to an existing file.

**Parts**

| File | Thread | What it does |
| --- | --- | --- |
| `src/core/minimap_math.h` | any | The arithmetic below. No game or SDK headers, so the native tests build it on its own |
| `src/core/minimap_state.h` | shared | The on/off switch and the snapshot (behind a mutex) |
| `src/core/fable2_minimap.h` | world | Once per world update: the level's settings, the hero's position and direction, into the snapshot. Does nothing while the minimap is off |
| `src/core/minimap_dialog.h` | UI | Draws the picture and the arrow; decodes a new picture on a separate thread |

**From world to picture** (**Verified** in `MapPage_WorldToPage_8240FFB8`, **Tested** with `minimap check`). `M` is the larger side of the level's integer bounds (`+152` to `+164` of the level). For a position `(x, y)`:

1. `u = (x / M - 0.5) * IconTransformScale` and `v = (y / M - 0.5) * IconTransformScale`.
2. Turn `(u, v)` counter-clockwise by `MinimapDegreesRotationToNorth + IconTransformRotation`.
3. Multiply by 240 and add `(IconTransformX, IconTransformZ)`: the place in page units, from the picture's centre.
4. Divide by 350, the picture's width in page units.

The result is in picture widths, right and up. The picture itself is turned by `MinimapDegreesRotationToNorth` alone. A world direction `(fx, fy)` points `atan2(fx, fy)` minus both rotations, clockwise from up.

**The picture's width** isn't in the code but in the page's layout, `pausemainmenu.bgf` (in `guiscripts.bnk`). The picture is the element `MiniMap.Bowerstone`, with scale 3.5; **inference:** the base rectangle is 100 units, so 350. Checked against the game (**Tested**): the places below are on drawn roads at 350, and the hero in the city gate is in the gap in the drawn wall. The first version used 240, which put the arrow 46% too far from the centre. `minimap check` can't notice such a mistake: it only compares steps 1 to 3 with the game's function.

The green exit crosses painted on the Bowerstone Market picture aren't exact. Loading starts nearer the town than each cross, and no single width fits all three (they would need about 280, 215 and 295).

**Settings.** `MapPage_GetLevelSettings_82410740` returns them for the current level and story chapter. The host calls it on a new level and every 2 seconds, on a scratch frame below the game's stack pointer.

**Picture.** The settings hold the picture as an id: the 32-bit FNV-1 hash of its lower-case path, for example `0xADF7DF7B` for `art\gui\minimaps\bws_market.tex`. `LoadPicture` looks for the entry of `gui_textures.bnk` with that hash.

**Drawing**

- Bottom-right, 26% of the window's height, 3% from the edges.
- `ImDrawList::AddImageQuad` isn't exported by the runtime DLL, so the picture is added upright and its corners are turned.
- The arrow is about 9% of the picture's width from tip to tail.
- When `HasProperMinimap` is false the picture shows without an arrow, because it isn't a map.
- It hides in photo mode, and when the snapshot is older than 300 ms (a menu, a loading screen or the title).
- It hides while the game says a foreground cutscene is playing (below).
- After any of these except photo mode and the expression wheel it stays hidden for one more second. The world runs again before the pause menu is off the screen: without the wait the map was drawn over the menu page for about 0.2 s and over the black screen after it for about 0.35 s. **Inference:** a hitch of more than 300 ms during play also hides it for that second.
- It hides while the expression wheel is open (`LuaGUI_IsQuickMenuOpen_82907BD8`), because the game draws the wheel's button hints in the same corner. There is no wait afterwards: the game never stopped.
- It fades in over 0.4 s whenever it wasn't on the screen just before, and goes away at once, so it doesn't linger over a menu.

**What it shows, and the switches**

- Each element (`Element` in `src/core/minimap_state.h`) has a switch: `[minimap] minimap_arrow`, `minimap_trail`, `minimap_merchants`, `minimap_villagers` and `minimap_enemies`. They are read at start-up into one set of bits; `minimap <name> [on|off]` in the console changes a bit until the game is closed. The keys carry the `minimap_` prefix because the launcher tells keys apart by name, without their section. All are on by default except villagers.
- **Verified:** what an entity is, from its components. A component class's table of virtual functions has one that returns its type, just before the one that returns its name: `CECVillager` 26, `CECShopkeeper` 27, `CECShop` 124, `CECFaction` 133. The last two match the numbers found earlier from their use.
- **Verified:** the entities come from the grid the game searches for things nearby (`EntityGrid_FindInRect_823B1B30`). `Entities` in `fable2_minimap.h` walks its cells itself, so it calls nothing and leaves the game's search counters alone.
- An entity with a shopkeeper component is a merchant, and one with a villager component a villager. Anyone within 60 units whose faction regards the hero as an enemy (`Faction_GetRelationship_822040D0` = 4) is an enemy, whatever else they are. The dead are left out. Villagers only show within 60 units too; merchants in the whole level.
- The list is read four times a second, and not at all when those three switches are off. `minimap check` prints how many of each it finds, the first five places and the time it took.
- **Tested:** the dead stay in the grid: in the first try, enemies kept their red dot after they died. **Verified:** the health component (type 36) has the health at +20, and the game counts 0.0001 or less as dead, after putting anyone who can't die back to 1 (`HealthComp_CheckDeath_8268E3A0`). `Dead` in `fable2_minimap.h` uses that limit. **Tested** since: the dots go away.
- **Tested:** there are more merchants than open shops. In the evening, with the shops closed, there were green dots all over town, and the town crier had one. So the shopkeeper component doesn't mean someone is selling right now. Left as it is: the dots have a switch.
- **Tested:** there is no element for shops. A first version drew a blue square for each entity in the grid with a `CECShop` component and no shopkeeper or villager one, and `minimap check` found none in Bower Lake (1,998 entities) or Bowerstone Market (3,678 entities, 18 merchants), so it was taken out. The shop coins on the map are painted into the picture. **Inference:** `CECShop` is a shop's stock, not its building; what it is on isn't known.

**The quest trail**

- **Verified** and **Tested:** the game keeps the whole route of the glowing trail, from the hero to its target, with a point about every 3 units. The minimap draws it as a thin gold line with a dot at the target.
- Where it is: the hero's player component (type 33) has a weak handle at `+316` to a helper entity, "Crummi" (`Player_GetBreadcrumbEntity_82788558`). That entity has the trail component, `CECBreadcrumber` (type 162):

  | Offset | What |
  | --- | --- |
  | `+32` | the target, a vector |
  | `+144` | the target set with `Breadcrumber.OverrideTargetPosition` |
  | `+296`, `+308` | two routes, each a linked list with its end marker at `+4` and its length at `+8`. A node is next, previous, position (`+8`) |
  | `+320` | points to the route in use, one of those two |
  | `+330` | a byte that has to be on for `LuaBreadcrumber_IsActive_822D3508` to say yes (it also wants a target other than zero) |

- **Verified:** when the hero leaves the trail, the game drops its route and builds a new one. While the hero ran in circles, its length went 24, 16, 4, 3, 10, 6, 11, 17, 23, 0, 9 in readings a second apart. The first version of the minimap drew every one of those, so the line kept vanishing and growing back.
- `TrailKeeper` (`src/core/minimap_trail.h`) therefore keeps the last finished route until the game has the next one. A route counts as finished when it ends at the target (within 1.5 units; a finished one ended exactly on it) and starts near the hero (within 10; it was 2.6). It's forgotten when the target changes, the trail ends, another level loads or the hero is moved (more than 10 units in one update). Until there is a first finished route, the unfinished one shows.
- While the hero is off the kept route, `TrailKeeper` adds the way they walk to the front of it, a point every 2 units, so the line goes back around a corner and not across the buildings. When the hero is within 3 units (about 4 pixels on a 1440p screen) of a later part of the line, it starts there from then on. That drops circles, and rejoins the route further along.
- Two more cases drew a straight line across a corner. The game can give the same finished route again on every update while the hero is only a little off it: it is taken once, so it doesn't wipe the walked part. And a new route can start up to 10 units behind the hero, who walked on while the game built it: the hero's last 40 steps, a unit apart, fill that gap. **Inference:** both follow from the rules above and are covered by native tests; neither was singled out in the game.
- **A selected quest doesn't always have a trail.** Slave Rescue had none until the guard was spoken to and the quest accepted: its script takes the guard out of the trail's targets (`QuestTracker.SetObjectiveEntity` with `false`, `LuaQuestTracker_SetObjectiveEntity_825FAA58`). After that the target was in Brightwood, and the trail led to a place on the road out of Bowerstone Market.
- The world thread reads the route on every update, at most 2,000 points. The line stops where the route leaves the round picture; the dot is only drawn when the whole route fits.
- A test trail from the console: `lua Breadcrumber.OverrideTargetPosition(GetBreadcrumbEntity(), CVector3(x, y, z))`, and `lua Breadcrumber.ClearOverriddenTargetPosition(GetBreadcrumbEntity())` to remove it. A second target is only taken after the first is cleared.

**Cutscenes**

- **Verified:** the game keeps the state in the hero's player component (type 33). Byte `+59` is on during a cutscene; `+64` is the frame it last went off.
- **Verified:** the game's cutscene script sets it through `Player.SetForegroundCutsceneInEffect` (`LuaPlayer_SetForegroundCutsceneInEffect_823C5CE8`) at the start and end of a cutscene, but not for scenes it marks as background ones. The minimap stays up during those.
- The world thread asks `LuaPlayer_IsCutsceneInEffect_821A0310` on every update and puts the answer in the snapshot. That function also says yes for 10 frames after the end, which covers scenes that follow each other at once.
- **Tested:** with the flag switched on from the console, the game also hides its own quest text and quest-giver icon.
- **Tested:** the opening video hides it too. The world doesn't update during a video, so the snapshot gets old.
- **Tested:** the flag can go off for a moment between two scenes, longer than those 10 frames. In the opening it was off once for less than 7 seconds, between Rose's first lines and the look at the castle. The one-second wait above covers a short gap like that; a longer one still shows the minimap.

## Round 2: checks on Windows

### Done offline (2026-12-19, Windows, no game running)

The findings marked "Windows" or "decrypted image" in A and D, and the `lua_callshapes.py` look-ups below. They changed the plan: the switch exists and the size cycler, the HUD element binding and the per-level settings are all native, so the main question is now what the minimap looks like when it cycles on.

Call shapes in the shipped scripts (`python tools/lua_callshapes.py <data dir> <out.md> --json <out.json>`, written outside the repo):

| Function | How the scripts call it |
| --- | --- |
| `QuestTracker.GetPrimaryQuestName` | `(hero)` |
| `QuestTracker.GetObjectiveLevel` | `(hero, quest name)` |
| `Breadcrumber.IsActive` | `(GetBreadcrumbEntity())` |
| `Breadcrumber.GetTargetPosition` | `(entity, false)`, once |
| `Breadcrumber.GetTargetLockingPosition` | one argument, once |
| `Faction.IsMyEnemy` | `(other, hero)`: round 1's probe had the arguments the other way round |
| `SearchTools` | `StartNewSearch("All")`, then filters such as `FilterWithinDistanceOfPos(search, pos, radius)` and `FilterByMarkerType(search, EMarkerType.…)`, then `GetSearchResults(search)` |
| `GetFacingDirection`, `GetLevelLoaded`, `GetBreadcrumbEntity` | no arguments |

Both scenarios were updated to match: the data probe now calls those shapes, and the minimap probe leaves the switch on so the button can be found by hand.

### In the game

Run in one game session, on a backed-up save, outdoors in daylight (Bowerstone Market), with a quest active:

```sh
python tools/run_scenario.py --root <game root> tools/scenarios/minimap_data_probe.txt
python tools/run_scenario.py --root <game root> tools/scenarios/minimap_probe.txt
```

Both are research scenarios: a FAIL is a result, not a broken scenario. Read the replies.

- **`minimap_probe.txt`**:
  1. Confirms the switch is `Debug.SetMinimapEnabled`.
  2. Takes a picture of the normal HUD, then one with `ui show Minimap` (expected: no change).
  3. Turns the switch on and takes a picture (expected: no change yet).
  4. Leaves the switch on.
  - Pictures go to `console/shots/minimap/`.
- **`minimap_data_probe.txt`**:
  1. Prints the region name, the hero's position (`GetX`/`GetY`), facing next to the camera's forward vector, the primary quest and the breadcrumb state.
  2. Prints how many entities within 30 m are enemies.
  3. Last, because it might crash: the breadcrumb entity's position and the trail's target.

By hand, in the same session, right after `minimap_probe.txt`:

1. **Find the button.** Hold each controller button (and d-pad direction) for about a second, one at a time, and note which one brings up a minimap. Holding it again should step to the next size, at most once every 2.25 s, with a sound. Take a `shot` of each size.
2. **If it appears:** walk and turn for a minute. Does the arrow turn? Does the map rotate or scroll? Are there markers? Then load a cave and see what it shows there. Run `ui tree Minimap 4` to see whether its children exist.
3. **Map calibration:** in Bowerstone Market, stand at three or more landmarks far apart, and note `pos` and `level` at each. Then open the pause-menu map's region page and take a picture of its minimap.

### Results

First session: 2026-12-27, save slot 1, Bowerstone Market, daytime, Release build of 2026-12-23. Saving was off (`SetSavingAsAllowed(false)`), and the saves were identical afterwards. Empty rows are still open.

| Check | Result | Notes |
| --- | --- | --- |
| Table that holds `SetMinimapEnabled` | `Debug` | registered next to `Debug.SetDrawGUI`; the call sets the byte at `0x83496970` to 1 |
| `ui show Minimap` alone | Replies ok | picture 1 taken, not compared with picture 0 |
| Switch on, no button | No minimap | picture 2; the size in memory stayed 0 |
| Button that cycles it | None of the 16 | each held for 90 frames with `pad`, once, with the switch on: d-pad, LB, RB, L3, R3, LT, RT, B, A, Y, X, Back, Start. The size and cooldown stayed 0. The CPU was busy, and stick directions and button combinations weren't tried |
| `Minimap_CycleSize_823FF4C0` called from the host | Crash on the first step | read of guest `0x40`; the saves were unaffected. `minimap cycle` now refuses when the element is missing (seen working) |
| Sizes seen | None: there is no element to show | |
| Walking with it on | Not possible | |
| `ui tree Minimap 4` | `ok Minimap`, no children listed | see "Open" in section A |
| `GetLevelLoaded()` format | Two strings: `"albion", "bwsmarket"` | |
| `GetPosition():GetX()` works | Yes, `GetY()` too | matches `pos` |
| `GetFacingDirection()` shape, and does it match the camera? | A flat unit `CVector3`; no | hero (-0.66, -0.75, 0), camera (-0.12, -0.96, -0.24): the hero turns apart from the camera |
| `Breadcrumber.GetTargetPosition(bc, false)` value | (0, 0, 0) | `IsActive` was false, so there was no trail to follow; repeat with one |
| `GetBreadcrumbEntity()` position | The hero's own position | the entity is named "Crummi"; no crash |
| `Faction.IsMyEnemy(e, hero)` works | Not tested | `Debug.GetAllEntitiesAroundHero(nil, 30)` returned nil, so there was nothing to ask about |
| Landmarks: `pos` at 3+ points | Done, in Bowerstone Market | loading starts at (115.1, 104.8) towards Bower Lake, (189.7, 265.4) towards Old Town and (113.9, 347.3) towards the castle, each to within a few steps; the middle of the Bower Lake gate is near (116, 135) |
| Our minimap: arithmetic | Same as the game's | `minimap check` in five levels: the largest difference from `MapPage_WorldToPage_8240FFB8` was 0.0000 units, for the hero, the level's corners and its middle |
| Our minimap: place on the picture | Right with the width at 350 | seen in the game at the three arrival points and in the gate of Bowerstone Market. For Old Town and Westcliff worked out from their pictures: 0.4 and 1.2 pixels from a road, on a map 374 pixels wide. Bower Lake's start point is 13 pixels from the nearest road at any likely width, so it says nothing |
| Our minimap: picture | Right one, right way up | `ADF7DF7B`, size 384, rotation 0 + 90, scale 1.6, offset 36, 68 |
| Our minimap: the setting | On from the start | with `show_minimap = true` and no console command, in the tavern of Bowerstone Market; the arrow stood by the drawn tavern marker |
| Our minimap: other levels | The right picture each time | Bower Lake (`43A6CD12`), Westcliff (`A69CD7EF`), Old Town (`D341B789`, size 288, rotation 0 - 90), and back to Bowerstone Market. The arrow pointed the way the hero walked in each |
| Our minimap: cave | Its picture, no arrow | Thag's cave (`9D805AD4`, `HasProperMinimap` false) |
| Our minimap: loading screens | Hidden | seen on the way to Bower Lake |
| Our minimap: cutscene flag | Hidden while it's on | switched with `Player.SetForegroundCutsceneInEffect(GetPlayerHero(), true)` and `false` in the tavern of Bowerstone Market; a picture before, during and after |
| Our minimap: a short gap between cutscenes | Stays hidden | the flag switched off for between 0.4 and 1 second and on again, with one pixel of the map sampled about eight times a second: hidden throughout, and back once, between 1.6 and 2 seconds after the flag last went off |
| Our minimap: the opening of a new game | Hidden in the video and in the scenes, shown in play | new game without saving, childhood Bowerstone (`32AB5FBD`, size 288, rotation 0 - 90). Checked about once a second, with pictures: no world update during the video (about 75 s); hidden in Rose's scenes and in the talk with Arfur, shown with the arrow while the hero walked in between |
| Our minimap: pause menu | Hidden, back about 0.8 s after the game | pictures about every 0.1 s, opened and closed twice with the one-second wait: gone with the first picture of the change, and not seen over the closing menu or the black screen |
| Our minimap: against the game's own map page | Same place | the hero's arrow in the pause menu's map is at the same spot as ours, at the west end of the drawn market in Bowerstone Market |
| Our minimap: photo mode | Hidden, back right after | same pictures; `photo on` and `photo off` in the tavern |
| Our minimap: shop | Hidden, fades back in | the barman's shop in the tavern of Bowerstone Market, opened with `GUI.DisplayShopScreen(<barman>)`, the way the barman's script does |
| Our minimap: message box | Hidden, fades back in | `ui msg`; the box covers the whole screen |
| Our minimap: Quests/Maps page of the pause menu | Hidden, fades back in | closed with Start from that page |
| Our minimap: expression wheel | Hidden, fades back in at once | opened and closed three times with RB. Before this was added, the map covered the game's Close and Select hints. `GUI.IsQuickMenuOpen()` was true with the wheel open and false before and after; `GUI.IsUIActive()` stayed false |
| Our minimap: quest trail | Follows the drawn road | two test trails from the tavern in Bowerstone Market: 19 points to the bridge, 66 to the south gate, over the bridge and through the gap in the wall. Gone once cleared |
| Our minimap: a real quest's trail | Follows the road out | Slave Rescue, accepted in Bowerstone Market, target in Brightwood: 19 points, about 51 units, through the archway like the trail in the scene, with its dot about 20 units before the painted exit. It got shorter as the player ran along it. Off the trail it blinked and grew back; with `TrailKeeper` the player saw it stay steady, but look odd around corners |
| Our minimap: the trail around corners | Works well enough for now | the player's words, 2026-12-30, on a copy of the saves: the line goes back the way the hero walked |
| Our minimap: a trail in the next area | Drawn nicely across the map | Bower Lake, seen by the player, 2026-12-30 |
| Our minimap: people on the map | Works, two remarks | the player, 2026-12-30, on a copy of the saves, evening: many green dots all over town, one of them the town crier; enemies kept their dot after they died (since fixed) |
| Our minimap: dots and switches, after the fix | Works | the player, 2027-01-01, commit 73dde27, on a copy of the saves: enemies' dots go away when they die; the arrow, trail, merchants, villagers and enemies each switch off and on from the console |
| The launcher's Minimap panel | Works | the player, 2027-01-01: the switch for the minimap and the five for what it shows look right, and changed settings are saved |
| Our minimap: smoothness with people on it | As before | the player's impression, same session: "fine, or as ok as ever (not great)"; not measured |
| Our minimap: fade-in | Smooth, about 0.4 s | same pictures, after the pause menu and after photo mode; after the menu it starts about 0.8 s after the game is back on the screen |
| Our minimap: cost | About 1 ms a frame | 180 frames each with it on and off, taken in turns, in Bowerstone Market: median 16.4 against 15.4 ms. Frames of about 50 ms came with it off too (36 against 45 of 180) |
| Our minimap: walking | The arrow follows | from (117.4, 256.8) to (116.0, 241.9): it moved on the map in a direction of about 96 degrees and pointed at 96 degrees (reported as -264). In the picture it stood at the west end of the bridge, pointing along it, as in the scene (near the centre, where the wrong width hardly showed) |
| Minimap and WorldMap textures readable | Yes | 70 `Art\GUI\Minimaps\` images and 24 legend icons decoded (section D) |

## Plan after round 2

**Outcome (2026-12-27):** the second branch below. The native minimap can't draw, so we draw our own with the game's map images. Its first version is in section E; markers are still to do.

- **If the hidden minimap works when cycled on:**
  - Add a `[patches]` key that calls `Debug.SetMinimapEnabled(true)` on world load, and maybe a host key that calls `Minimap_CycleSize_823FF4C0` directly, so players don't need to find a hold gesture.
  - Check what it shows: markers in `MasterMapTokens`, the map image, rotation.
- **If it shows nothing, or an empty frame (the HUD's `.bgf` may lack the children):**
  - Build a host-drawn overlay: a `MinimapDialog` that draws a circular frame, a player arrow turned by the camera yaw, and dots for nearby entities and the quest target.
  - Use the game's own `Art\GUI\Minimaps\<level>.tex` images (already circular) and `minimapN.tex` icons, uploaded with `immediate_drawer()->CreateTexture`.
  - Read the image and rotation from the minimap object `Minimap_LoadLevelInfo_823FF658` fills, and work out the world-to-image formula from the pause-menu page's `MiniMap.Player` code.
  - Its data comes from a snapshot. The existing camera hook writes the camera, and a slow Lua poll run from the world-thread service writes the entities and the quest target.
  - It gets a `[minimap]` config section, kept in step in all four places, with its strings in `locales.txt`.

## What changed

- `tools/scenarios/minimap_probe.txt` and `tools/scenarios/minimap_data_probe.txt`: the round-2 research scenarios. On Windows: the minimap probe leaves the switch on for the button search, and the data probe uses the shipped scripts' call shapes.
- `tests/tools/test_run_scenario.py`: the two files added to the list of shipped scenarios. `tests/README.md` and `docs/feature/scenario_runner/technical.md` describe them.
- `src/core/fable2_console.h`: the console command `minimap` (state) and `minimap cycle` (the game's own size step, run from `service_world_thread`, refused when the element is missing). Documented in `docs/feature/console_commands/technical.md`.
- `fable_2_manifest.toml`: `InputEvents_Dispatch_823B41B0`, `InputEvents_DispatchSecond_82845ED0`, `InputEvents_OfferToHandlers_823B4590`, `InputEvents_OnReleased_823B5010` and `Minimap_SetShown_82401C88` (2026-12-27).
- `fable_2_manifest.toml`: six new names under "Minimap research": `LuaDebug_SetMinimapEnabled_823AC5F8`, `Minimap_UpdateHoldToCycle_823B4FA0`, `Minimap_CycleSize_823FF4C0`, `Minimap_LoadLevelInfo_823FF658`, `Hud_GetElementByIndex_827CE1E0` and `Hud_BindMinimapElements_827CEAA8`. `minimap cycle` calls `Minimap_CycleSize_823FF4C0`.
- `src/core/minimap_math.h`, `minimap_state.h`, `fable2_minimap.h` and `minimap_dialog.h`: our own minimap (section E), connected in `src/core/fable_2_app.h`.
- `src/core/fable2_console.h`: `minimap overlay [on|off]` and `minimap check`.
- `[minimap] show_minimap`: `config/fable2_config.toml`, `src/core/fable2_config.{h,cpp}`, `src/core/fable_2_app.h` (applied after `Load`), the launcher (`Fable2ConfigFile.cs`, `MainWindow.axaml`, a Minimap panel under Advanced options, texts in `locales.txt`) and `recomplauncher.json`. It isn't an SDK cvar, so `src/main.cpp` has nothing to change.
- Hiding in cutscenes: `minimap_state.h`, `fable2_minimap.h`, `minimap_dialog.h`, and the names `LuaPlayer_IsCutsceneInEffect_821A0310` and `LuaPlayer_SetForegroundCutsceneInEffect_823C5CE8` in `fable_2_manifest.toml`. `minimap check` also prints whether a cutscene is playing.
- The quest trail: the same three files, and the names `LuaBreadcrumber_IsActive_822D3508`, `LuaBreadcrumber_GetTargetPosition_82794ED8`, `LuaBreadcrumber_GetTargetLockingPosition_824DC6B0`, `LuaBreadcrumber_OverrideTargetPosition_824DA608` and `Player_GetBreadcrumbEntity_82788558`. `minimap check` also prints the number of points.
- Keeping the finished trail: `src/core/minimap_trail.h`, used by `fable2_minimap.h`, and the name `LuaQuestTracker_SetObjectiveEntity_825FAA58`. `minimap check` prints the length of the game's own route next to that of the line drawn.
- The switches and people: `minimap_state.h`, `fable2_minimap.h`, `minimap_dialog.h`, `fable2_console.h`, the five settings in every place `show_minimap` is in, and the names `EntityGrid_FindInRect_823B1B30` and `HealthComp_CheckDeath_8268E3A0`.
- Hiding with the expression wheel: the same three files, and the name `LuaGUI_IsQuickMenuOpen_82907BD8`.
- `tests/native/test_minimap_math.cpp` (the arithmetic and `TrailKeeper`: corners, circles, back on the route, a route that starts behind the hero, a teleport), run by `tests/run_native_tests.cmd`.
- `fable_2_manifest.toml`: the five `MapPage_` names in section D and `Entity_GetForward_821E70C8`.
- This folder and its row in `docs/README.md`.

## Verification

On macOS (round 1):

| Suite | Before | After |
| --- | --- | --- |
| `python tools/generate_game_versions.py --check` | up to date | up to date |
| `python tools/check_manifest_names.py --base origin/master` | OK, 0 new or renamed | OK, 0 new or renamed |
| `python -m pytest -q` | 698 passed, 2 skipped, 15 xfailed | 710 passed, 2 skipped, 15 xfailed (the 12 new ones are the per-file scenario checks on the two new files) |
| Launcher tests (`DOTNET_ROLL_FORWARD=Major`) | all passed | all passed |

Every `lua` line in both scenarios compiles, checked with a Lua 5.4 compiler the way the console's `lua` command loads them (`return <code>` first, then `<code>`).

On Windows (round 2, offline part):

| Suite | Before | After |
| --- | --- | --- |
| `python tools/generate_game_versions.py --check` | up to date | up to date |
| `python tools/check_manifest_names.py --base <merge base>` | OK, 0 new or renamed | OK, 6 new |
| `python tools/check_manifest_collisions.py` (against `rexruntime.dll`) | — | OK, no collisions |
| `python -m pytest -q` | 711 passed, 1 skipped, 15 xfailed | 711 passed, 1 skipped, 15 xfailed |

Every `lua` line in both scenarios compiles (Lua 5.5 through `lupa`, `return <code>` first, then `<code>`).

On Windows (the console command and our own minimap, 2026-12-27):

| Suite | Before | After |
| --- | --- | --- |
| `python tools/check_manifest_names.py --base origin/master` | OK | OK, 25 new |
| `python tools/check_manifest_collisions.py` (against `rexruntime.dll`) | — | OK, no collisions |
| `python -m pytest -q` | 810 passed, 1 skipped, 15 xfailed | 810 passed, 1 skipped, 15 xfailed |
| `tests\run_native_tests.cmd` | 23 programs, all passed | 24 programs, all passed (the new one is `minimap-math.exe`) |
| Launcher tests | all passed | all passed (`show_minimap` round trip, and added to a file from before it) |
| Release build | — | builds |

In the game: thirteen sessions on save slot 1 with saving off and one new game without saving, all but the first on a copy of the saves (`RECOMPLAUNCHER_DATA` set to a test folder). The real saves were identical afterwards, and the game closed normally each time.

## Not tested

- Levels whose picture is turned (`MinimapDegreesRotationToNorth` other than 0): it was 0 in every level visited.
- Cutscenes later in the game, and the opening again with the one-second wait.
- Shop pages behind the first one, questions with a choice (`GUI.AskYesNoQuestion`, `GUI.ShowMenuBox`), and other things the game may draw in the bottom-right corner during play, such as hints while aiming or in pub games.
- The Linux build.

- Whether the minimap's screen elements exist in another level or HUD state: only Bowerstone Market was checked.
- A successful `minimap cycle` step: only the refusal has been seen.
- The trail while walking in circles, when rejoining it further along, and while walking beside it more than 3 units away (the line may briefly run back and forward again): no result noted from the game; the first two are covered by the native tests.
- `Faction.IsMyEnemy`.
