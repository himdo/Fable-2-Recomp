# Minimap: technical notes

**Status:** no commit yet (research only) · **Commits:** none · **Last checked against:** 36dc2bc

Claims are labelled **Verified** (read in this repo's code, docs or logs), **Tested** (seen working in the game, with where) or **Inference** (reasoned, not tested).

## Goal

A minimap on the HUD showing, in the end, the player's position and facing, the direction of the current quest (where the glowing trail leads), nearby villagers and enemies, and the region's map image. Retail Fable II has no HUD minimap: it has the glowing breadcrumb trail and the world map in the pause-menu book.

This first round is research done on a Mac (no game files, no `generated/`). It answers three questions from the code and docs: can the host draw on screen, what can be read about where the player is, and does the game already contain anything minimap-like. A second round on Windows runs the two probe scenarios below before any build work starts.

## Findings

### A. The game may already contain an unused minimap

- **Verified:** the GameFace HUD presentation `art/gui/gameface/hud.bgf` has an element called `Minimap` (it is in `HUD_ELEMENTS`, `src/lua/console_cmds.lua`).
- **Verified:** the engine registers a Lua function `SetMinimapEnabled` that no shipped script calls (`FABLE2_LUA_API.md`, section 4). Its table and arguments are unknown. **Inference:** its neighbours in that list (`SetConsoleScale`, `SetDrawCombatTargetingDebug`, `SetDrawGUIScreenNamesAndStates`, ...) are `Debug.*` functions, so it is probably `Debug.SetMinimapEnabled`.
- **Tested** (`tools/scenarios/console_bindings.txt`, `docs/feature/scenario_runner/`): `ui show Minimap` and `ui hide Minimap` (`GUI.ToggleElement`) run without an error. Nobody looked at whether anything appeared.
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
  - **Verified:** an image that changes at runtime, such as a per-region map, would need `immediate_drawer()->CreateTexture`. The SDK has it, but the app doesn't use it yet.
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
  - No offset for the entity's world position is known.
  - **Inference:** `AimTargetGetWorldPos_827BB550` returns any game object's world position and might work on the hero; untested.
  - The camera eye plus 3.1 m forward (the camera distance) gives an approximation.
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

### D. The pause-menu world map

- **Verified:** region map textures are under `Art\GUI\WorldMap\<Region>\` (`docs/reference/lua_call_shapes.md`). `src/gui/gui_texture_bank.h` reads `gui_textures.bnk`. Whether it can pull out those textures is unknown.
- **Verified:** the map screen's own code isn't mapped. The known entry points still have generic names: the callers of `WorldMap_QuestCardRewards_828D69A8` and `WorldMap_QuestPageRewards_82901E30`. The id of the map screen in `PauseMenu_HandleEvent_82412378` is unknown.
- There is no mapping from world coordinates to map-image pixels yet. A minimap with the real map image needs one.

## Round 2: checks on Windows

Run in one game session, on a backed-up save, outdoors in daylight, with a quest active:

```sh
python tools/run_scenario.py --root <game root> tools/scenarios/minimap_data_probe.txt
python tools/run_scenario.py --root <game root> tools/scenarios/minimap_probe.txt
```

Both are research scenarios: a FAIL is a result, not a broken scenario. Read the replies.

- **`minimap_probe.txt`**:
  1. Finds which global table holds `SetMinimapEnabled` (`find`, `dbg list`, and a search of every global table).
  2. Takes a picture of the normal HUD.
  3. Shows the `Minimap` element, then calls the switch with `true` and with no arguments, taking a picture after each.
  4. Turns everything off again.
  - Pictures go to `console/shots/minimap/`.
- **`minimap_data_probe.txt`**:
  1. Prints the region name, the hero's position (`GetX`/`GetY`), facing next to the camera's forward vector, the primary quest and the breadcrumb functions.
  2. Prints how many entities within 30 m are enemies.
  3. Last, because it might crash: the breadcrumb entity's position.

By hand, in the same session:

1. If the switch turned something on, walk and turn for a minute with it on (`f2 lua Debug.SetMinimapEnabled(true)`, or the table step 1 found) and take `shot` pictures. Do markers move? Does it rotate?
2. **Map calibration:** in one region (Bowerstone Market), stand at three or more landmarks far apart, and note `pos` and `level` at each. Then open the pause-menu map and take a picture of it.
3. **Argument shapes for `SearchTools`, `Breadcrumber`, `Faction` and `QuestTracker`:** run `python tools/lua_callshapes.py <data dir> <out.md> --json <out.json>` into a folder outside the repo, and look these functions up in the JSON. The Markdown only summarises some tables.
4. **Map textures:** check whether `src/gui/gui_texture_bank.h` can list the `Art\GUI\WorldMap\` entries in `gui_textures.bnk`.

### Results (fill in)

| Check | Result | Notes |
| --- | --- | --- |
| Table that holds `SetMinimapEnabled` | | |
| `ui show Minimap` alone | | picture 1 |
| Switch `true` | | picture 2 |
| Switch, no arguments | | picture 3 |
| Walking with it on | | |
| `GetLevelLoaded()` format | | |
| `GetPosition():GetX()` works | | |
| `GetFacingDirection()` shape, and does it match the camera? | | |
| `Breadcrumber.GetTargetPosition` shape and value | | |
| `GetBreadcrumbEntity()` position | | |
| `Faction.IsMyEnemy(hero, e)` works | | |
| Landmarks: `pos` at 3+ points | | |
| WorldMap textures readable | | |

## Plan after round 2

- **If the switch shows a working minimap:**
  - Add a `[patches]` key that calls it when a world loads.
  - Then see whether our own markers can be added to that element through the GameFace bridge.
- **If it shows nothing, or an empty frame:**
  - Build a host-drawn overlay: a `MinimapDialog` that draws a circular frame, a player arrow turned by the camera yaw, and dots for nearby entities and the quest target.
  - Its data comes from a snapshot. The existing camera hook writes the camera, and a slow Lua poll run from the world-thread service writes the entities and the quest target.
  - It gets a `[minimap]` config section, kept in step in all four places, with its strings in `locales.txt`.
- **Either way, a later PR:** the region map image and the world-to-map calibration.

## What changed

- `tools/scenarios/minimap_probe.txt` and `tools/scenarios/minimap_data_probe.txt`: the round-2 research scenarios.
- `tests/tools/test_run_scenario.py`: the two files added to the list of shipped scenarios. `tests/README.md` and `docs/feature/scenario_runner/technical.md` describe them.
- This folder and its row in `docs/README.md`.
- No code, no manifest names. Neither scenario hooks, calls or overrides a native function by address. Any function a later change touches gets named then, starting with the two world-map callers above.

## Verification

On macOS:

| Suite | Before | After |
| --- | --- | --- |
| `python tools/generate_game_versions.py --check` | up to date | up to date |
| `python tools/check_manifest_names.py --base origin/master` | OK, 0 new or renamed | OK, 0 new or renamed |
| `python -m pytest -q` | 698 passed, 2 skipped, 15 xfailed | 710 passed, 2 skipped, 15 xfailed (the 12 new ones are the per-file scenario checks on the two new files) |
| Launcher tests (`DOTNET_ROLL_FORWARD=Major`) | all passed | all passed |

Every `lua` line in both scenarios compiles, checked with a Lua 5.4 compiler the way the console's `lua` command loads them (`return <code>` first, then `<code>`).

## Not tested

- Neither scenario has run in the game yet: that is round 2.
- The native tests (Windows only).
