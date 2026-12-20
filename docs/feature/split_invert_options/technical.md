# Invert Camera and Invert Aim: technical notes

**Status:** no commit yet · **Commits:** — · **Last checked against:** 5162170

Labels: **Verified** means read in the generated code or measured in the game. **Inference** means reasoned, not tested.

## Goal

Options > Controls has one option, Invert Aim, Off or On. On flips up/down for the camera **and** for ranged aiming; left/right can't be flipped at all. Players who want one without the other, or left/right, have no way to get it.

Wanted: two options, each Off / Vertical / Horizontal / Both, in the game's own menu, with no change for anyone who doesn't touch them.

## Design

### How the game does it (Verified)

One saved byte, +42 of the player component (type 33; `Player_Serialize_823CA178` saves it as `CameraLookInverted`):

- **Camera:** `CameraManager_DispatchGameAction_8244E7B8` negates the y of every game action if the byte is set, then calls the camera script's `ProcessGameAction`. The look stick arrives as two actions: ROTATE_CAMERA (2), whose x turns the camera, and ZOOM_CAMERA (4), whose y raises and lowers it.
- **Ranged aiming:** `AimRanged_Update_827B4450` copies the byte to +90 of the aiming mode each tick. `AimRanged_HandleCursorMovementAction_82747090` (action 71) stores the stick at +68 / +72 and negates y if that byte is **0**; the reticle's y runs the other way. The stored stick is also what the target flicks are read from (`AimTargetingUpdate_827B6228`).
- **Options page:** `OptionsControls_LoadSettings_828D9490` and `OptionsControls_Accept_828D9658` read and write the byte.

### The settings

`[input] invert_camera` and `invert_aim` in `fable2_config.toml`: `game` (default), `off`, `vertical`, `horizontal`, `both`.

- **`game`** follows the hero's saved byte: On is Vertical. Until the player picks something, both overrides below pass straight through.
- **Why not in the save:** extra fields in the hero's save risk breaking it for the original game. In the config file the launcher can show them too.
- **They are player 1's.** In co-op, player 2 keeps the game's one option and its one-row page.

The logic (names, what to flip, what the rows show, what Accept stores) is in `src/input/look_invert.h`, with no game code, so it is tested natively.

### The stick

`src/core/hotfunc/camera/LookInvert.cpp` overrides the two functions above. It flips the stick in the game action **before** the original runs, so that the original's own up/down flip ends at the wanted result, and puts the action back afterwards.

Overrides rather than mid-asm hooks, because left/right needs to ask the game for the player's mode, which means calling a game function:

- **Locked on** (mode 4): left/right on the look stick picks the next target, so it isn't flipped.
- **First person** (mode 3): this view follows `invert_aim`, not `invert_camera` (`ForView` in `look_invert.h`), because looking around there is like aiming. The movement stick looks around too, so its left/right is flipped as well. The game already flips its up/down there.

The mode check is the game's own `LuaPlayer_HasPlayerMode_821AA740`. The direct mouse camera and direct mouse aim don't pass through these functions and keep their own settings. The `stick` mouse modes do, as they always have for Invert Aim.

### The menu rows

`src/core/hotfunc/camera/OptionsControlsRows.cpp`, built the way the Difficulty row is (`docs/feature/difficulty_settings/technical.md` 24):

- A second picker at index 1, made in the page's constructor.
- Its label and picker elements are clones of the Invert Aim ones, made by a GUI Lua chunk (`src/core/gui_auto_chunk.h`).
- The options screen fills all its pages when it opens, so this chunk and the Difficulty row's wait at the same time. `gui_auto_chunk.h` used to keep only the last one posted (the Difficulty row went missing); it is a queue now.
- `Picker_Bind_828860E8` sets the picker's bound byte (+12) but doesn't clear it when it fails, and `Picker_Construct_82886070` doesn't set it. A new picker could look bound to an element that isn't there: the row stayed away on the second opening of the menu, and moving to it crashed. `options_row.h` clears the byte when it makes a picker and before each bind, for the Difficulty row too.
- The page object, and our picker in it, outlive the menu's elements. `OptionsControls_Populate_828D9268` ends by moving the focus to row 0, which first turns off the light of the row that was left in focus (`OptionsPage_MoveFocus_828D8FF0`). If that was Invert Camera, it used an element from the last time the menu was open: a crash once that memory had been reused (seen after about 50 s of play). The override unbinds our picker before it calls the original. The Difficulty row isn't affected: its page makes its pickers anew each time.
- The copy is made from the row in focus just after the game filled it, so it starts lit up and takes Invert Aim's value text with it. `SettleRows` sets the copy's highlight (`Picker_SetHighlighted_82886558`) and puts both rows' values right. `GuiElement_SetText_823F8268` ignores a text equal to the one it has (`WideString_NotEqual_822D6998`), so it selects another choice first and then the right one. Without that, a fresh menu with both rows on Off showed Invert Aim blank and a second "Off" under Invert Camera's value, every time.
- `OptionsControls_FillInvertAim_828D93A0` fills the first row with four choices instead of two for player 1. "Off" is the game's own text; the rest is in `locales.txt` (`Game_Controls_*`).
- **Down:** `OptionsControls_HandleInput_828D9850` stops at row 0 because of a constant. Two mid-asm hooks (`fable2_hook_options_controls_down_limit`, `fable2_hook_options_controls_down_row`) shift that check by one while the second row is in place, so the game's code still moves the focus and plays the sound.
- **Accept:** the choices go live at once. The app saves them on the UI thread (no file access on a game thread). The game's own byte becomes the aim row's up/down part, so the save still makes sense without the recomp.
- **Accept without a change keeps `game`.** Changing one row also pins the other to what it showed: the aim row sets the game's byte, so a camera left on `game` would change with it.

## What changed

- `src/input/look_invert.h`, `src/core/hotfunc/camera/LookInvert.cpp`, `src/core/hotfunc/camera/OptionsControlsRows.cpp`: new, as above.
- `src/core/hotfunc/options_row.h`: the general picker, label and string helpers, moved out of `OptionsDifficultyRow.cpp`; both pages use them. No change to the Difficulty row's behaviour.
- `src/core/hotfunc/guest_entity.h`: guest memory access, `FindComponent` and `Player1Entity`, moved out of `Difficulty.cpp`.
- `src/core/fable2_hooks.cpp`, `fable_2_manifest.toml`: the two Down hooks.
- The settings: `config/fable2_config.toml`, `src/core/fable2_config.{h,cpp}`, `src/main.cpp`, `src/core/fable_2_app.h` (like `disable_msaa`: the config file wins over `fable_2.toml`, and a change in the F4 menu or in the game is written back), the launcher's Mouse panel and `recomplauncher.json`.

Functions named in the manifest:

| Address | Name |
| --- | --- |
| `0x8244E7B8` | `CameraManager_DispatchGameAction_8244E7B8` |
| `0x827B4450` | `AimRanged_Update_827B4450` |
| `0x828D9110` | `OptionsControls_Construct_828D9110` |
| `0x828D9268` | `OptionsControls_Populate_828D9268` |
| `0x828D92F0` | `OptionsControls_SetFocus_828D92F0` |
| `0x828D93A0` | `OptionsControls_FillInvertAim_828D93A0` |
| `0x828D9490` | `OptionsControls_LoadSettings_828D9490` |
| `0x828D9658` | `OptionsControls_Accept_828D9658` |
| `0x828D9850` | `OptionsControls_HandleInput_828D9850` |
| `0x821AA740` | `LuaPlayer_HasPlayerMode_821AA740` |
| `0x821E8870` | `Player_HasMode_821E8870` |
| `0x822D34E0` | `LuaPlayer_IsCameraLookInverted_822D34E0` |
| `0x823CA178` | `Player_Serialize_823CA178` |
| `0x822641F0` | `IntMap_Find_822641F0` (was `ProcessAndProcessAndProcess1124_822641F0`) |
| `0x82886558` | `Picker_SetHighlighted_82886558` |
| `0x828D8FF0` | `OptionsPage_MoveFocus_828D8FF0` |
| `0x82301D40` | `Text_FromId_82301D40` (was `ProcessAndProcessAndProcess1726_82301D40`) |

## Verification

In the game (Windows 10, Release build, D3D12, English, a separate copy of the game files), with the console's `pad` as the controller:

- **Options > Controls:** both rows with their four choices in the game's style; up, down, left, right and the wrap from Both to Off; Accept saves both to `fable2_config.toml`; Cancel keeps the old choices; the page is right again after closing and reopening the menu and after a restart. Opened anew with aim / camera on Off / Off, Both / Off, Vertical / Vertical and Horizontal / Both, both rows show their value. Options > Game still has its Difficulty row.
- **Camera**, with the hero's own option on, right stick to the right / up (change of yaw, change of height):

  | `invert_camera` | Right | Up |
  | --- | --- | --- |
  | unmodified build | -32.6 | +0.13 |
  | `game` | -22.9 | +0.10 |
  | `off` | -26.5 | -0.13 |
  | `vertical` | -22.9 | +0.14 |
  | `horizontal` | +23.0 | -0.14 |
  | `both` | +22.9 | +0.14 |

  With the option off, the unmodified build gives -26.5 and -0.10.
- **Aiming a pistol**, left stick to the right / up (reticle x, y): `off` +0.092 / -0.065, `vertical` +0.071 / +0.091, `horizontal` -0.080 / -0.062, `both` -0.144 / +0.091, `game` with the hero's option on +0.071 / +0.065.
- **Reopening the menu:** leave the page with Accept and Invert Camera in focus, close the menu, overwrite the picker's GUI pointer (+4) as reused memory would, open the options again: a crash before the picker was unbound, fine after.
- **First person** (LB): `invert_aim = both` turns both sticks around on both axes; `invert_camera = both` changes nothing there. **Locked on** (LT, no target): the stick doesn't turn the camera, with `off` or `both`.
- **Direct mouse look** turns the same way and amount with `game` and `both`.

Automatic: `tests/native/test_look_invert.cpp` (what each setting flips, the rows, Accept), `tests/native/test_gui_auto_chunk.cpp` (the queue), and the scenario `tools/scenarios/invert.txt` (`invert_camera` on both axes in the running game), which passes.

## Not tested

- Linux and Vulkan.
- A second player in co-op (player 2 keeps the game's own option).
- A real controller, and switching targets with the stick while locked on or aiming at enemies.
- The `stick` mouse modes.
- Languages other than English (the new texts fall back to English; Off is the game's own text).
- The launcher's two new lists were built and their file handling is tested, but the panel wasn't looked at on screen.
