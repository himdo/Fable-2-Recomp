# Fable 2 — ReXGlue Recompiled Project

First and for most this project was made to test the capabilities of local and open source AI. This project was made using Qwen3.8 27b. After about an hour it got the game running. Then after a large amount of human trial and error I was able to get enough of the functions mapped to be able to complete the game. I currently do not consider this to be fully complete as I have yet to 100% the game. The sha256 of the iso that started this project is: "685a0d3bea9718812f17bcd155907a5359a548b6d3d8342dd2a6c944f45e35ff" and its the Fable 2 GOTY for USA and Europe.

Recompilation of Fable 2 (Xbox 360, title ID 4D5307F1) using the [ReXGlue SDK](https://github.com/rexglue/rexglue-sdk) v0.10.0, with the SDK built from [the project's fork](https://github.com/himdo/rexglue-sdk). Guest PPC code is statically recompiled to C++ at build time by `rexglue codegen`, driven by `fable_2_manifest.toml`.

# Important Note:
**This project does not condone Piracy, any mentions or links will result in removal and an instant ban from this repo!**

# Playing the game

You need your own Fable 2 GOTY disc image (`.iso`) and about 7 GB of free space.

1. Download the `windows` zip from the [latest release](https://github.com/himdo/Fable-2-Recomp/releases/latest) and unzip it anywhere.
2. Open `Fable2Launcher.exe`.
3. Click **Extract from ISO** and pick your `.iso`. The game files go into the launcher's folder.
4. Click **Play Fable II**.

**Or let RecompLauncher do it.** [RecompLauncher](https://recomplauncher.com/game/fable-2-recomp) installs, updates and backs up the release itself. Drop your disc image on its setup screen: it copies the game files out of it once (about 6.3 GB, the same extraction the button above runs), shows this game's settings on the game's page, and starts `fable_2.exe` with your saves and settings kept in its own folder. The steps above are the same ones it does for you; both work side by side.

**Updating:** when the launcher shows **Update to x.y.z**, click it. It downloads the release, checks it and replaces the program files in place; your saves, settings and extracted game files stay as they are. To update by hand instead, unzip the new release into its own folder, copy your `saves` folder across and extract your `.iso` again.

**Need help?** Ask on the [Discord](https://discord.gg/8TQUZpPNeR). To compile the game yourself, see [Building](#building).

**Testing an unreleased version?** The [playtest scripts](tools/playtest/README.md) install the build tools and build any branch from your own disc image, without any programming.

# Current and planned features

Original GOTY USA/Europe and German GOTY dumps are supported by the default
`goty-compatible` build profile. Other XEX revisions remain rejected. See
[German GOTY validation and known limits](docs/feature/german_goty_support/technical.md).
[x] Can be used to beat the game\
[x] Guild chest fully unlocked\
[x] Uncapped framerate / increased framerate\
[ ] Higher Resolution support\
[x] Built in Debug Menu
  - [x] Enabling custom lua to run in game

[x] Keyboard / Mouse Support\
[ ] In game Text changed to respect keyboard and mouse
  - [ ] Automatic swapping between text

[ ] Increased performance / framerate\
[x] Hero / Dog Texture bug fix (upstream renderer, verified on German GOTY)\
[ ] Vulkan support\
[ ] Linux Builds\
[x] Custom commands to aid in debugging\
[ ] Improved Graphics rendering\
[ ] Custom menu(s) / modifying menus for extra functionality (like closing the game)\
[x] Supporting other languages
  - [x] Germany
  - [x] France
  - [x] Italy
  - [x] Russia
  - [x] Spain

[x] Custom Launcher
  - [x] Built in ISO extractor

## Windows launcher

The optional launcher (Avalonia, the same one on Linux) detects the original game edition and configures
output resolution, internal render scale, anisotropic filtering, FXAA, VSync,
window/fullscreen mode, and separate 30/60/120/144/165/240/unlimited FPS limits for the game
and for presenting to the display. It keeps its preferences
in `launcher-settings.toml` and writes `fable_2.toml`, preserving other settings
and a one-time backup. Preferences survive the runtime rewriting its config.
It can also extract the game straight from a disc image: the **Extract from
ISO** button opens a raw `.iso`, pulls out just `default.xex` first, checks its
SHA-256 against the supported-version list, and only once it matches does it
extract the rest of the disc (`default.xex` and `data/`) into the launcher's own
folder, with a live progress screen and a Stop button. It reads Xbox 360 GDFX
discs with the shared [X360Extract](tools/x360extract/) library, so its output
matches the `x360extract` tool byte for byte — making the launcher the simplest
way to get the game files in place, with no separate extractor tool.

**Brazilian Portuguese (optional, Windows).** After extracting the game, open **Merge Locales → Merge Brazilian Portuguese** in the launcher menu bar and select the local ZIP. Start the game and choose **Language → Portuguese (Brazil)**. Enable **Subtitles** for translated dialogue with the original English voices. To restore the original files, close the game and choose **Merge Locales → Remove Brazilian Portuguese**. Tested with GOTY USA/Europe and Dio Carvalho's Beta 0.9.1. [Get the translation from its author](https://github.com/diocarvalho/Fable2-PTBR-Project/releases)

Packaged releases check GitHub for a newer release when the launcher opens and
show an **Update to x.y.z** button. It downloads the release, checks it against
the checksums GitHub and the release itself state, and replaces the program
files in the launcher's folder. Saves, settings and the extracted game files
are never overwritten, and a failed or interrupted update is undone. See
[updating in place](launcher/README.md#updating-in-place). Local builds don't
check, and a failed check is ignored.

The game-folder selection defaults to the launcher's own folder on first launch
and then remembers the user's saved location. Game files can live separately;
the launcher uses `--game_data_root`. Both applications are named Fable 2
Recompiled and use new project-owned icons.


# There is now a discord!
I've made a custom discord for this project, as well as forks and other recomps and decomps of the fable series

https://discord.gg/8TQUZpPNeR



# Notes for running the game
- **How to extract (built-in, recommended):** the launcher has an **Extract from ISO** button. Click **Extract from ISO** and pick your disc image (`.iso`). It first checks the iso against the supported-version list, and only once that matches does it extract disc (`default.xex` and `data/`) into the launcher's own folder. No separate tool is required.
- **How to extract (external GUI tool):** alternatively, rip the disc to an ISO and open it with **[XboxImageExtractor](https://github.com/dromex1/XboxImageExtractor)** — a GUI tool for Xbox 360 game images. It lists the image's filesystem; select `default.xex` and `data` and extract them into the project root (`data` extract as folders).
- **You must supply the game content yourself** (it is not in the repo): rip the Fable 2 GOTY (USA/EU) disc (see the hashes in [German GOTY support](docs/feature/german_goty_support/technical.md)) and put `default.xex` and `data/` in the project root. The build does not copy this into the build directories   
- **Saves live in `<build dir>\saves\`** — back that folder up to keep your progress, and copy it between build trees (Debug/Release) or machines to carry a save over.
- **Started by RecompLauncher**, saves, caches, the logs and both config files
  (`fable2_config.toml`, `fable_2.toml`) go into its own data folder next to the
  program instead (`recompdata\saves`, `recompdata\cache`, …), so its backups and
  updates carry exactly the files you made. That is one environment variable
  (`RECOMPLAUNCHER_DATA`, see `src/core/fable2_data_root.h`); run the game by hand
  and everything is where it was.
- The `--game_data_root <path>` override still points the content root at a different tree (e.g. to run from a shared content copy without staging); saves/cache still land next to the exe. The recomp Lua scripts (`data/scripts/recomp`) are copied from next to the exe into that tree at each start, and the exe's copies win.
- Although this was made for the US / Europe GOTY version I have been able to run the following regions: Germany, France, Italy, Russia, and Spain. Your milage may very if you use those regions.


## Running

To run the game you must:
1) Extract a downloaded copy release of the game 
2) Extract the "data" and "default.xex" from your copy of the game — easiest with the launcher's **Extract from ISO** button, or an external GUI tool (see "How to extract")
3) Run the fable_2.exe program and if no errors pop up then the game should launch and you are good to go
  - If an error pops up about the hash being wrong try to extract a different version of the game and then try again.


Optional command-line overrides (all normal `--cvar value` args):

| Argument | Effect |
|---|---|
| `--game_data_root <path>` | Use a different content directory (beats the exe-dir-only search) |
| `--update_data_root <path>` | Optional update content root |
| `--window_width` / `--window_height` / `--fullscreen` | Presentation options |
| `--keyboard_gamepad_map <map>` | Host keyboard -> guest gamepad button map (see below) |
| `--skipHash` | Skip the `default.xex` SHA-256 integrity check. The hash is still written to the log, but a mismatch no longer blocks launch (useful for a modified or non-catalogue XEX) |

## User config (fable2_config.toml)

The recomp has its own human-readable user config, `fable2_config.toml`, next
to the exe — separate from `fable_2.toml`, which is the ReXGlue SDK's cvar
config. It is staged by the build (once; user edits survive rebuilds) and the
game recreates it with defaults on launch if it is ever missing. Loaded in
`Fable2App::OnPostInitLogging()`; code in `src/core/fable2_config.{h,cpp}`.

- Missing keys -> built-in defaults; wrong types / unknown sections -> logged
  warnings, defaults used; a syntax error -> dialog + defaults (never blocks
  launch).
- To add a setting: add a member to `fable2::config::Values` (with default),
  read it in `Load()`, and document the key in `config/fable2_config.toml`
  **and** the embedded template in `src/core/fable2_config.cpp` (keep both in
  sync).
- Settings that back an SDK cvar (the `[input]` settings with a cvar of the
  same name, such as `keyboard_gamepad_map` and the `mouse_look_*` and
  `mouse_aim_*` keys) are seeded into
  the cvar at startup — but only when no higher-priority
  source set it: `fable_2.toml` (cvar config), `REX_*` env vars, and the
  command line (e.g. `--keyboard_gamepad_map`) still win, and the F3 console
  can still change the value live.
- The `[patches]` section holds runtime toggles for the recomp-level
  (mid-asm hook) patches, consulted by the hook bodies on every call
  (`src/core/fable2_hooks.cpp`) — flip one and relaunch to A/B a patch with no
  rebuild. This includes `high_tick_rate` and `higher_hf_tick_rate` (Xenia
  "High Tick Rate" / "Higher HF Tick Rate"; turn both on together), which
  also drive the guest-image data writes below, and `gui_every_hf_tick` (on
  by default), which updates subtitles and HUD text every HF tick
  (`docs/feature/guest_patches/technical.md`, "GUI every HF tick"), and `interpolation` (on by
  default), which keeps cloth in step with the drawn body (`docs/feature/guest_patches/technical.md`,
  "Interpolation"). There is no separate patch file.
- The `[perf]` section holds performance options, including the session log
  and the experimental ones that are off by default (`menu_layout_cache`,
  `native_refcount`, `native_overlapping_copy`, `native_string_dispatch`,
  `native_constant_packets`, `native_pose_pack`, `native_matrix`,
  `faster_loading`); each is described in `config/fable2_config.toml`, and the
  experimental ones are in red in the launcher's Advanced Options → Patches →
  Experimental, with `[patches] smooth_light_flicker`.



## Keyboard controls

The game normally reads a gamepad via the Xbox 360 `XamInputGetState` API. A
synthetic "keyboard gamepad" input driver (`src/input/keyboard_gamepad.h`) is added
on top of the default SDL driver, so host keyboard keys can drive the guest on
top of (OR-merged with) whatever a real gamepad reports. The physical pad
keeps working; the keyboard just adds buttons. It is wired up in
`Fable2App::OnPreSetup` via `config.input_factory`.

The mapping is the `keyboard_gamepad_map` cvar, format `Key:Button,Key:Button,...`. Its default is no longer hardcoded in the binary: it comes from `[input] keyboard_gamepad_map` in `fable2_config.toml` (see User config above), which you can edit to remap permanently. The command line and the F3 console still override it per-launch / live.

- **Key** — a host key name understood by `rex::ui::ParseVirtualKey`
  (`E`, `Space`, `LeftShift`, `F1`, ...), or a mouse button: `LMB` (left),
  `RMB` (right), `MMB` (middle), and `XMB1`/`XMB2` (side buttons). Mouse
  button names are case-insensitive; a held mouse button behaves exactly like
  a held key.
- **Button** — a guest gamepad input: `A`, `B`, `X`, `Y`, `LB`/`RB` (shoulders),
  `LT`/`RT` (triggers), `Up`/`Down`/`Left`/`Right` (dpad), `Pause` (Start),
  `Select` (Back), `L3`/`R3` (thumb clicks), and `StickUp`/`StickDown`/
  `StickLeft`/`StickRight` (left thumbstick, full deflection while held).

The default layout (mouse buttons plus keyboard) is:

| Key(s) | Guest input |
|---|---|
| `LMB` | `X` |
| `RMB` | `Y` |
| `MMB` / `B` | `B` |
| `Shift` / `E` | `A` |
| `W` `A` `S` `D` | Left stick (up / left / down / right) |
| `Q` / `R` | Left / Right trigger |
| `Z` / `Tab` | Left / Right shoulder |
| Arrow keys | Dpad up / down / left / right |
| `Escape` | Pause (Start) |
| `M` | Select (Back) |


Remap at launch without recompiling, e.g.

```
fable_2.exe --keyboard_gamepad_map "E:A,B:B,Space:L3,Enter:Start"
```

### Mouse look

The mouse turns the camera in one of two modes:

- **`direct` (default):** the gameplay camera turns by a fixed angle per count
  of mouse movement, with no top speed and no coasting after the mouse stops.
  Up/down moves the camera height, like the stick, within the same limit.
  Target lock, cutscenes and other cameras still get the mouse as the right
  stick.
- **`stick`:** the mouse always drives the guest **right stick**, like a
  controller, with the stick's top speed.

| Argument | Effect |
|---|---|
| `--mouse_look <bool>` | Enable/disable mouse look (default `true`) |
| `--mouse_look_mode <direct\|stick>` | How the mouse turns the camera (default `direct`) |
| `--mouse_look_scale <n>` | Overall sensitivity, the launcher's slider (default `256` = 1×; larger = more sensitive) |
| `--mouse_look_sens_x <deg>` / `--mouse_look_sens_y <deg>` | Direct mode: degrees per count (default `0.06`, before `mouse_look_scale`) |
| `--mouse_look_invert_y <bool>` | Direct mode: up/down the other way than Invert Camera, for the mouse only (default `false`) |
| `--mouse_look_smoothing <bool>` | Stick mode: smooth the stick over a camera update (default `true`) |

The defaults come from the `[input]` section of `fable2_config.toml` (edit
there to change them permanently; the launcher's Advanced Options set the mode
and `mouse_look_scale`), the command line overrides per launch, and the cvars
are hot-reloadable from the in-game console. `f2 mouse` shows the current
settings, and `f2 mouse mode|sens|invert` change them live (see
`docs/feature/console_commands/technical.md`, "Mouse look"). Example: `fable_2.exe
--mouse_look_scale 512` for a more sensitive camera.

### Mouse aim

While you aim a gun or crossbow (hold the aim button, `RMB` by default), the
mouse moves the aim reticle instead of the camera, and WASD stops moving it.
The reticle moves exactly as far as the mouse, with no top speed or deadzone.
A real controller aims as before.

| Argument | Effect |
|---|---|
| `--mouse_aim_mode <both\|rmb\|detect\|off>` | When the mouse aims: `both` (default) = the aim button is held and the game is aiming; `rmb` = the button alone; `detect` = the game aiming alone |
| `--mouse_aim_input <direct\|stick>` | `direct` (default) moves the reticle itself; `stick` drives the left stick, with its deadzone and top speed |
| `--mouse_aim_sens <x>` | Direct aim: sideways reticle movement per count (default `0.0007`). Up/down follows the screen shape |
| `--mouse_aim_y_ratio <r>` | Direct aim: up/down speed on screen against sideways (default `1` = the same) |
| `--mouse_aim_invert_y <bool>` | Direct aim: up/down the other way than Invert Aim, for the mouse only (default `false`) |
| `--mouse_aim_scale <n>` | Stick aim: sensitivity (default `256` = 1×) |

These also come from `[input]` in `fable2_config.toml`, and the launcher's
Advanced Options set the mode and `mouse_aim_sens`. `f2 mouse aim|aiminput|
aimsens|aiminvert|aimscale` change them live.

### Invert Camera and Invert Aim

| Argument | Effect |
|---|---|
| `--invert_camera <game\|off\|vertical\|horizontal\|both>` | Which stick and mouse directions are flipped for the camera (default `game`: the hero's own Invert Aim, up/down) |
| `--invert_aim <game\|off\|vertical\|horizontal\|both>` | The same while aiming a ranged weapon and in first-person view (default `game`) |

These also come from `[input]` in `fable2_config.toml`, and both can be set in
the game's Options > Controls. They count for the controller and the mouse;
`mouse_look_invert_y` and `mouse_aim_invert_y` turn up/down around once more for
the mouse only (`docs/feature/split_invert_options/`).

All cvars above are hot-reloadable, so they can also be changed from the in-game console.

## F5 — run an external Lua script

Pressing **F5** (host keyboard) runs an external Lua file in the in-game Lua
state, exactly the way the game's own `RunScript(path)` global does — but
triggered from the host. This lets you drop a plain `.lua` file on disk and run
it against the live game (no recompile of the scripts needed).

- **Default file:** `data/scripts/recomp/F5.lua` (the build stages
  `src/lua/*.lua` into `data/scripts/recomp/` next to the exe). The shipped
  `F5.lua` snapshots the hero's position (`QuestManager.HeroEntity:GetPosition()`)
  and shows `X / Y / Z` in a message box.
- **Path:** set by the `f5_lua_path` cvar (default `scripts/recomp/F5.lua`,
  resolved relative to the VFS root `data/`). Override per-launch with
  `fable_2.exe --f5_lua_path "scripts/other/MyScript.lua"`.
- **How it works:** `src/core/fable2_f5_lua.h` captures the
  `CScriptManager::RunScript` callable the first time the game loads a `.lua`
  script (via a probe on the LuaPlus bound-method dispatcher), then replays that
  call with your path when F5 is pressed. The file is loaded fresh on each press,
  so you can edit it live (the VFS re-reads it).
- **The script runs in the game's global Lua environment**, so it has the full
  game API (`QuestManager`, `Debug`, `GUI`, `Creature`, `Player`, ...). Plain
  text is fine — `RunScript`/`loadfile` compile it for you.

Implementation: F5 edge-detection in `src/input/keyboard_gamepad.h`, a per-frame
replay from the `MainRenderLoop` hook in `src/diagnostics/fps_meter.h`, and the
string-build + `RunScript` call in `src/core/fable2_f5_lua.h`.\
<br>
<br>
<br>
<br>

---


# Notes for dev who want to work on the build:

## Guest-image patches

Data patches for the loaded `default.xex` guest image (Xenia game-patches
ops), applied before the guest module launches: `Fable2App::OnPostLoadXexImage()`
→ `fable2::patches::ApplyAll()` (code in `src/core/fable2_patches.{h,cpp}`).
There is no patch file: each patch is switched on by a `[patches]` key in
`fable2_config.toml` (currently `high_tick_rate` and `higher_hf_tick_rate`).
**Scope: data patches only** — code-region ops are inert in this recomp
(guest `.text` is never executed); code patches are mid-asm hooks instead.
Full details: `docs/feature/guest_patches/technical.md`.

## Guest function-call tracing (fable2_func_trace.log)

To figure out what each recompiled function does, every guest function entry
can be logged by name. Codegen emits `REX_FUNC_PROLOGUE()` at the top of
every function in `generated/default/fable_2_recomp.*.cpp`; the build hooks
that one macro (via `src/core/fable2_func_trace.h`, appended to the recompiled
PCH after the generated pch — no generated files are modified) so each entry
logs its name to `fable2_func_trace.log` next to the exe. Consecutive calls
of the same function are run-length encoded (per thread) to keep the file
small:

```
GetNewGameLoadingGlobal
sub_82189708 x 4821
LoadingScreen_Virtual43
sub_82CC1BC0 x 3
...
```

(`x N` means that function was called N times in a row; a bare name is a run
of one.)

**Session summary:** call counts are accumulated separately and written to
`fable2_func_summary.log` (same folder), one line per function, sorted by
total count:

```
18422331 x MainRenderLoop_82B9CD68
9711204 x __restgprlr_28
54 x Story_FirstChildCombat
```

It's refreshed every 5 s while tracing (and once more on clean exit), so you
can watch it in another window to see at a glance what's being called; the
last write is at most ~5 s stale even if the game exits via ExitProcess.
Counts respect the same on/off + filter as the text log.

Off by default (one atomic load per call when off). Enable with:

```
set FABLE2_FUNC_TRACE=1            rem every guest function entry
set FABLE2_FUNC_TRACE_FILTER=LoadingScreen   rem optional: only names containing this
```

Either output can be turned off independently (default: both on):
`FABLE2_FUNC_TRACE_LOG=0` skips `fable2_func_trace.log` (summary only),
`FABLE2_FUNC_TRACE_SUMMARY=0` skips `fable2_func_summary.log` (trace only).

or at runtime from a named-function override (see `src/diagnostics/fps_probe.h` for the
override pattern): `Fable2FuncTraceSetEnabled(true)` /
`Fable2FuncTraceSetFilter("LoadingScreen")` /
`Fable2FuncTraceSetSubsOnly(true)` /
`Fable2FuncTraceSetLogEnabled(false)` /
`Fable2FuncTraceSetSummaryEnabled(false)` / `Fable2FuncTraceFlush()`
(declared `extern "C"` in `src/core/fable2_func_trace.h`).

**Naming mode** (`FABLE2_FUNC_TRACE_SUBS_ONLY=1`): log only the unnamed
guest functions - names matching `sub_` + hex digits - dropping named
functions, the `__savegprlr_*`/`__restgprlr_*`/`__savevmx_*` register
helpers, and `xstart`. Both the text log and the summary honor it, so the
summary becomes a ranked list of the unnamed hot functions to name next.
Composes with the substring filter (`FABLE2_FUNC_TRACE_FILTER=82B9` narrows
to an address range).

**Launcher:** `fable2-functrace.cmd` (staged next to the exe) does the env
var dance for you and renames the previous session's log to
`fable2_func_trace_prev.log` first:

Arguments are keywords in any order (`subs` enables naming mode,
`trace`/`summary` pick which output file(s) are written, the backend word
picks the GPU path, anything else is the substring filter):

```
fable2-functrace.cmd                  D3D12, trace every call
fable2-functrace.cmd vulkan           Vulkan, trace every call
fable2-functrace.cmd subs             naming mode: only sub_<hex> functions
fable2-functrace.cmd subs LoadingScreen   naming mode + substring filter
fable2-functrace.cmd d3d12 82B9 subs  D3D12, address-range naming mode
fable2-functrace.cmd summary          summary file only, no trace log
fable2-functrace.cmd trace            trace log only, no summary file
```

With no `trace`/`summary` keyword both files are written (the default).
`summary` is the cheap option for long sessions - it avoids the multi-GB
sequential log while still accumulating the call counts.

It writes its own lightweight log (same pattern as `fps_probe.log`) rather
than the SDK spdlog logger, which would be far too slow at Fable 2's call
rate. To remove the feature: delete the `target_precompile_headers` block in
CMakeLists.txt + `src/core/fable2_func_trace.h` and rebuild.



## Remote control (automated input channel)

`fable_2.exe` runs a localhost TCP **remote control server** so an external
automation harness can drive the guest gamepad over JSON-lines messages —
no human at the keyboard. Design doc: `plans/ai-remote-input-control.md`.

**Debug builds only.** This is a debugging/automation channel — it opens a
localhost TCP port and injects guest input — so it must not ship to players.
It is gated on the `FABLE2_REMOTE_CONTROL` macro, defined only for the Debug
build; Release / RelWithDebInfo builds compile out the pad driver + server
entirely (no port is opened and `fable2_control.py` is not staged).

- **Where:** `127.0.0.1:8791` by default (configurable, see below). One JSON
  object per line; every request gets exactly one response line; keep-alive
  connections are supported.
- **How:** a second synthetic pad driver
  (`src/input/remote_gamepad_driver.h`) is registered next to the keyboard driver,
  fed by the server (`src/input/remote_control_server.h`). It OR-merges with the
  human pads and is **not** gated on window focus, so the AI can drive the
  game while it's in the background.

Quick start (from the build dir, game running):

```
python tools\fable2_control.py ping
python tools\fable2_control.py press A --hold 120
python tools\fable2_control.py get-state
python tools\fable2_control.py script --file repro.json
```

Or speak the protocol directly (any language):

```
> {"cmd":"press","input":"RT","hold_ms":900}
< {"ok":true,"input":"RT","release_in_ms":900}
> {"cmd":"script","steps":[
      {"delay_ms":500,"op":"press","input":"LB","hold_ms":2000},
      {"delay_ms":1000,"op":"press","input":"A","hold_ms":80}]}
< {"ok":true,"duration_ms":2500}
```

`hold_ms` ≤ 0 (or omitted) means *hold until released/cleared*; a positive value
auto-releases after that many ms. In a `script`, each step's `delay_ms` is a **gap
since the previous step** on a single clock — the example presses LB at t=500 (held to
t=2500) and A at t=1500 (held to t=1580), so `duration_ms` (when the last input stops
being active) is 2500.

Commands: `ping`, `info`, `auth`, `press` (`input`, `hold_ms`, `value`),
`release`, `stick` (`input` = `StkLx`/`StkLy`/`StkRx`/`StkRy`, `value`,
`hold_ms`), `state` (sticky baseline: `buttons[]`, `triggers{LT,RT}`,
`stk{lx,ly,rx,ry}`), `clear`, `script` (atomic timed sequence), `get_state`,
`game_state` (current boot/menu state, see below), `screenshot` (`path`; save
the current game frame as a PNG, see below), `cvar` (get/set any
cvar by name), `enable`/`disable`. Input names match the
keyboard-gamepad vocabulary (`A`/`B`/`X`/`Y`, `LB`/`RB`, `LT`/`RT`,
`Up`/`Down`/`Left`/`Right`, `Start`/`Back`, `L3`/`R3`, stick direction
shorthands). `StkLy` positive = forward (Fable 2 convention). `script` is a
single atomic message, so a repro sequence runs with no network round-trips
between steps.

### Game state

`game_state` reports which boot/menu screen the game is on so the AI can
navigate and verify its actions:

```
python tools\fable2_control.py game-state
> {"cmd":"game_state"}
< {"ok":true,"state":{"code":2,"name":"PressAScreen"}}
```

The classifier samples once per second on a background thread (independent of
the render loop, so it keeps working during the movie, which renders video with
no UI text) and reports one of:

| State | Meaning |
|---|---|
| `?` (Unknown) | Arena not mapped yet / undetermined (first ~1 s). |
| `PreMainMenu` | Splash / intro, before the "Press A" prompt. |
| `PressAScreen` | The "Press A to start" prompt is on screen. |
| `MainMenuMovie` | The idle movie is playing (no prompt / menu). |
| `MainMenu` | The main menu (reached by pressing A on the prompt). |

This follows the game's own state machine:
`PreMainMenu →(time)→ PressAScreen →(time)→ MainMenuMovie →(time)→
PressAScreen`, with `PressAScreen →(A)→ MainMenu` and
`MainMenuMovie →(A)→ PressAScreen`. The prompt vs. the menu are visually
indistinguishable (same element-list draw rate), so the transition into the
menu is driven by the A-press, observed on the final merged pad state (remote +
keyboard + physical — it works no matter which input drives A) and latched with
its exact timestamp. State changes are logged to the in-game logger
(`REXSYS_INFO`, same channel as the remote control) on transition only, and
every sample is written to `fable2_state_probe.log` when
`FABLE2_STATE_PROBE=1` is set.

### Screenshot

`screenshot` saves the **current game frame** as a PNG so the AI harness can
see what the game is showing:

```
python tools\fable2_control.py screenshot shots/after_jump.png
> {"cmd":"screenshot","path":"C:/shots/after_jump.png"}
< {"ok":true,"path":"C:/shots/after_jump.png","width":1280,"height":720,"bytes":2765798,"avg_luma":120}
```

`path` (required, UTF-8) is where the PNG is written; parent directories are
created automatically. The frame is read **in-process from the renderer's guest
output texture** — the exact frame the game just rendered, in GPU memory at the
guest's native resolution (1280x720 for Fable 2) — not from the desktop. So the
picture is the complete game frame even while other windows cover it or the game
is unfocused, and occluding windows never appear in it. Works with both the D3D12
and Vulkan GPU plugins (each implements `CaptureGuestOutput`). Each capture
blocks the connection for a few hundred milliseconds. Implementation:
`src/diagnostics/fable2_frame_capture.h`.

The server has no config options: it is always on in Debug builds, listens on
`127.0.0.1:8791` (if busy, `+1..+9` are tried and the bound port is logged at
startup) and needs no token. Every received command is logged (audit trail) to
`logs/`.

## Building

Everything the build needs is either in this repo or auto-fetched — **no
hardcoded paths**. Prerequisites (all standard tools):

- **CMake** ≥ 3.25 (on PATH)
- **LLVM** 22 or newer (clang/clang++/lld) — on PATH or the default `C:\Program Files\LLVM` install. The STL of MSVC 14.52 and later refuses older Clang (error STL1000)
- **Ninja** (on PATH, `%USERPROFILE%\bin`, or the WinGet package dir)
- **Internet** on first build — `build.cmd` fetches the
  [SDK fork](https://github.com/himdo/rexglue-sdk) and its submodules, then builds the
  SDK, including the `rexglue` codegen tool, under `out\`. Later builds don't rebuild it.
- **Python and Git** for code generation and source-SDK preparation, plus the
  `pefile` package (`pip install pefile`) for the post-build PE cleaning; **Visual
  Studio Build Tools / Windows SDK** (x64 developer shell) for the native build.

```
build.cmd               # configure + fable_2_codegen (runs rexglue codegen on the manifest)
build.cmd fable_2       # configure + build the full executable
build.cmd <target>      # any other CMake target
build.cmd -release [t]  # build as Release (-O3) instead of Debug (-r is short form)
```

Both Debug and Release build the pinned, patched SDK from source, and a first Debug
build also builds the Release SDK because only that one ships the codegen tool; see
[runtime build requirements](docs/fix/runtime_fixes/technical.md). Game content is required
for code generation but is never published with this repository.

Manual/advanced setup (normally not needed):

```
tools\setup_sdk_src.cmd  # fetch the SDK SOURCE for the Vulkan plugin: clones
                         # rexglue/rexglue-sdk at the pinned commit
                         # (f5337cdc), pins its submodules to the SHAs in
                         # thirdparty/rexglue-sdk-submodule-pins.txt, and
                         # applies thirdparty/rexglue-sdk-local.patch. LONG
                         # (several GB).
git                     # only needed for setup_sdk_src.cmd
```

The build also accepts explicit overrides if you keep the SDK elsewhere:
`cmake -DREXGLUE_SDK_ROOT=<staged SDK root> -DREXGLUE_SDK_SOURCE=<SDK source>`
(`build.cmd` sets `REXGLUE_SDK_ROOT`/`REXGLUE_SDK_SOURCE` itself).

- Toolchain: the `win-amd64-debug` preset (Ninja + clang) by default. The SDK's public headers use clang builtins (`__builtin_bswap32`, `__VA_OPT__`), so plain MSVC `cl` cannot compile the generated code — a `win-msvc-debug` preset exists but only works for targets that don't compile `generated/`.
- **Release builds:** `build.cmd` defaults to the `win-amd64-debug` preset (`-O0`, `out\build\win-amd64-debug`). Pass the `-release` flag (short form: `-r`) to select the `win-amd64-release` preset (`-O3`, `out\build\win-amd64-release`):

  ```
  build.cmd -release fable_2
  ```

  Both configurations build the patched source SDK, with separate SDK build/staging trees. Release stages `rexruntime.dll` and `rexgpu-xenos.dll`; Debug stages `rexruntimed.dll` and `rexgpu-xenosd.dll`. **Debug builds are drastically slower at runtime** — the recompiled guest code, the runtime, and the Xenos GPU emulator all run at `-O0` with assertions enabled — so use Release for any performance-sensitive run. Omit the flag to build Debug again; the two build trees are independent and can coexist. After updating, rerun `build.cmd` to refresh the SDK selection in an existing CMake cache.
- Codegen runs as part of the build and re-runs automatically when `fable_2_manifest.toml` or `default.xex` change (tracked via the generated DEPFILE).
- A full clean build recompiles ~291 generated translation units (60,462 guest functions).

## Packaging a release

```
build.cmd package
```

This builds the Release game and the launcher, then writes the player zip, a
separate zip of debug symbols and `SHA256SUMS` to `out\dist`. The version comes
from `git describe --tags`, so build from a release tag. Only the files listed
in `tools/package_release.py` are packaged, so game files, saves and logs stay out.

Attach the `windows` zip to the GitHub release as it is. Launchers that are
already installed upgrade themselves from it: they need exactly one
`Fable_2_recomp_v*_windows.zip` on the release, and the list of files and
checksums that packaging writes into the zip's `fable2_build.json`. A zip that
was repacked by hand, or a release with a second `windows` zip, still works
for a manual download, but the launcher then only links to the release page.

On Linux, `./build.sh package` writes the same list of files twice: a
`Fable_2_recomp_v<version>_linux.tar.gz` and an
`Fable_2_recomp_v<version>_linux.AppImage` of that same folder (the AppImage
needs `appimagetool`, and is skipped with a note without it). That pair is what
RecompLauncher installs from; see `Linux.md`, "Package a release".

## Vulkan renderer

The goal is a Vulkan rendering path for the game (the SDK's Windows GPU plugin only ships a
D3D12 Xenos backend; the SDK's own Vulkan backend lives in `rexglue-sdk-src/src/graphics/vulkan/`
but is not compiled into the shipped plugin). Per the project constraint, all Vulkan work lives in
this repo. The SDK source itself is built from [the project's fork](https://github.com/himdo/rexglue-sdk)
**plus this project's tracked local patch** (`thirdparty/rexglue-sdk-local.patch` —
see below).

**Stage 1 — foundation (DONE, verified).** A self-contained Vulkan pipeline that creates a window,
inits Vulkan, and presents a clear color, proving the whole stack on a real GPU:

```
build.cmd -release fable_2_vulkan_smoke
out\build\win-amd64-release\fable_2_vulkan_smoke.exe   # -> stable blue window
```

Pipeline: dynamic `vulkan-1.dll` loader (no import lib needed) → `VkInstance` → Win32 surface →
device (graphics+present queue) → swapchain (3 images) → render pass → per-image framebuffers +
command buffers (clear-color subpass) → semaphores/fences → present loop. Logs to
`vulkan_smoke.log` next to the exe.

Key implementation notes (hard-won):
- **Window via the SDK's UI framework, not raw Win32/SDL.** The window is created with
  `rex::ui::SDLWindowedAppContext` + `rex::ui::Window` from the *shared* `rexruntime.dll` — the
  same mechanism the game uses. Raw `CreateWindowExW` and the *static* SDL build both fail to
  create/init a window here; only the shared-SDL path (the `rex::ui::*` exports) works. The target
  links the `rexruntime.lib` import lib and stages `rexruntime.dll` next to the exe.
- `#define NOMINMAX` before `<windows.h>` is required (the SDK's `math.h` uses `std::min` /
  `std::numeric_limits::max`, which the Windows `min`/`max` macros would break).
- Image views backing the swapchain **must outlive the framebuffers** (destroying them early makes
  the driver fault in `vkCmdBeginRenderPass`).
- Vendored Khronos headers live in `thirdparty/vulkan` + `thirdparty/vk_video` (Vulkan 1.3.282).

**Stage 2 — render the game via Vulkan (in progress).** The SDK's Vulkan backend is a complete,
~1.4 MB renderer compiled into `rexgpu-xenos` only when `REXGLUE_USE_VULKAN=ON` (OFF by default on
Windows). Rather than re-implementing it, we build the SDK source **plus the
project's local patch** (`thirdparty/rexglue-sdk-local.patch`) into a Vulkan GPU
plugin and load it via the `gpu_plugin` mechanism, so the renderer can be **swapped at launch, no
rebuild of the game**:

```
tools\build_sdk_vulkan.cmd     # builds the SDK source with REXGLUE_USE_VULKAN=ON
                               # (auto-fetches it first via tools\setup_sdk_src.cmd:
                               # clone at the pinned commit + submodule pins +
                               # thirdparty\rexglue-sdk-local.patch, into
                               # thirdparty\rexglue-sdk-src) -> the plugin lands
                               # in <SDK source>\out\win-amd64\Release\rexgpu-xenos.dll
```

The SDK source is the stock `rexglue/rexglue-sdk` repo **plus this project's
local modifications** (`thirdparty/rexglue-sdk-local.patch`: the main-menu
crash fix in `exception_handler_win.cpp` + `xmemory.cpp`, and the Vulkan/
FPS instrumentation — see `docs/fix/main_menu_crash/technical.md` and the patch
header). `tools/setup_sdk_src.cmd` reproduces that exact tree from the
tracked patch + submodule pins, so the source never has to live outside
this repo.

Two plugins are staged next to the exe, selected by the `gpu_plugin` argument:

```
out\build\win-amd64-release\fable_2.exe --gpu_plugin=xenos           # D3D12 (default)
out\build\win-amd64-release\fable_2.exe --gpu_plugin=xenos-vulkan    # Vulkan (source-built plugin)
```

- `rexgpu-xenos.dll` is the D3D12 plugin, built from the patched SDK source.
- `rexgpu-xenos-vulkan.dll` is the source-built plugin (staged by CMake from the SDK build tree,
  Release-only). `Fable2App::OnPreSetup` loads it with `LoadGpuPlugin("xenos-vulkan", "vulkan")`,
  forcing the Vulkan backend (the plugin is compiled with both; the default `"any"` would pick D3D12).
- The source plugin must match the game's runtime: the Release source plugin imports `rexruntime.dll`,
  so it is staged for the Release game only (the Debug game links `rexruntimed.dll`).
- The SDK source location is resolved relative to this repo (`thirdparty/rexglue-sdk-src`,
  or a sibling `..\rexglue-sdk-src` for pre-existing setups) and can be overridden with
  `-DREXGLUE_SDK_SOURCE=<path>`.

## Manifest highlights (fable_2_manifest.toml)

Migrated from the XenonRecomp config (`XenonRecomp/fable2.toml`):

- 87 manual function boundaries. ReXGlue forbids the overlapping boundaries XenonRecomp allowed: three nested pairs were trimmed to end where the inner function begins, and `0x82C8D3F0` keeps its original full size with the nested `0x82C8D4E8` entry removed (the gap-fill otherwise extended the outer and emitted an illegal cross-function `goto`). Original sizes are recorded in the file's comments and in `XenonRecomp/fable2.toml`.
- 13 "gap seed" function entries (no size — the scanner sizes them) for branch targets the auto-discovery never registered: a chain of 8-byte thunks at `0x82C000F0`–`0x82C00128` plus stragglers (`0x82BEA25C`, `0x82CD7948`, `0x82C14D58`, `0x82F279D8`, `0x82E7E4F8`, ...).
- `setjmp_address = 0x83000200`, `longjmp_address = 0x82CA9260`, and two `[[invalid_instructions]]` data-table skips, carried over verbatim.
- The XenonRecomp register save/restore helper addresses (`restgprlr_14` etc.) have no ReXGlue equivalent and are preserved only as comments.
- Known runtime risk: codegen logs a handful of non-fatal "Unresolved conditional branch" warnings (e.g. `0x82C8D408`, `0x82C99E74`, `0x82C9A0BC`); those paths emit `REX_FATAL` if hit.

## Function naming rule (important)

**Name what you discover.** The long-term goal is a readable decompilation
that supports modding. When a PR calls, hooks, overrides or explains a game
function, give it a real name in `fable_2_manifest.toml` in the same PR
(`Subsystem_WhatItDoes_ADDRESS`, e.g. `Cloth_Step_8219ADD8`), with a comment
saying what it does and how you know. Rename generic `sub_` /
`ProcessAndProcessAndProcessN_` names and wrong ones. `CLAUDE.md` has the
details, and Claude Code users can run `/name-functions`.

A manifest `name` becomes a C symbol: codegen emits the function body as
`__imp__<name>` (extern "C"). A name must therefore NOT equal an XAPI export
of `rexruntimed.dll` (the DLL exports `__imp__<XAPI name>` for every
xboxkrnl/xam hook). If it does, the local definition silently shadows the
DLL import at link time (no linker error), and the generated import-thunk
registration (`fable_2_register.cpp`) routes XAPI calls into the guest
function body instead of the SDK kernel hook. That is what broke audio when
the game-internal KeWait re-implementations were named
`KeWaitForSingleObject` / `KeWaitForMultipleObjects`: the xboxkrnl import
thunks (0x832B28AC / 0x832B2CDC) started landing in the guest wrappers,
whose timeout field is milliseconds while kernel callers pass 100ns units
(0 = infinite). They are named `..._Guest` for this reason — keep it that
way. Check before committing name changes:

```
python tools/check_manifest_collisions.py
```
