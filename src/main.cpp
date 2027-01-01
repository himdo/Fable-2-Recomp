// fable_2 - ReXGlue Recompiled Project

#include "generated/default/fable_2_init.h"

// F5 -> run external Lua file. Must be included before fable_2_app.h (which
// pulls in keyboard_gamepad.h, which calls fable2::f5lua::poll_f5() per frame).
#include "fable2_f5_lua.h"
#include "fable2_console.h"  // opt-in developer command line

// Photo mode (F6): world freeze, free camera, lens and colour settings,
// screenshots. Defines strong overrides of three recompiled functions and must
// come before fable2_state_probe.h (which chains the pad-read override).
#include "fable2_photo_mode.h"

#include "fable_2_app.h"
#include "fps_meter.h"
#include "fable2_morph_release_defer.h"
#include "fable2_text_probe.h"
#include "fable2_glyph_probe.h"
#include "fable2_hotfuncs.h"
#include "fable2_heap_scan.h"
#include "fable2_text_append.h"
#include "fable2_state_probe.h"
#include "fable2_menu_probe.h"  // main-menu input path (mod-menu hook points)
#include "fable2_modmenu.h"  // 6th "MOD OPTION" selectable main-menu item
#ifdef _WIN32
// Windows-only diagnostics (vectored exception handler / toolhelp thread dump).
#include "fable2_av_probe.h"  // self-installs a guest-PC AV logger (VEH)
#include "fable2_stall_dump.h"  // self-installs a render-stall thread dumper
#endif
// #include "fable2_ui_render_probe.h"
#include "keyboard_gamepad.h"

#include <rex/cvar.h>

// Host keyboard -> guest gamepad map (see src/input/keyboard_gamepad.h).
// Format: "Key:Button,Key:Button,...".
// The default layout is NOT baked in here: it lives in the config layer
// (fable2::config::kDefaultKeyboardGamepadMap) and is editable in
// fable2_config.toml under [input]. Fable2App::OnPostInitLogging seeds this
// cvar from the config at startup (only when no higher-priority source set
// it). Override at runtime with --keyboard_gamepad_map "..." or in the
// console; empty string disables the keyboard gamepad.
REXCVAR_DEFINE_STRING(
    keyboard_gamepad_map,
    "",
    "Input",
    "Map host keyboard keys / mouse buttons to guest gamepad input "
    "(Key:Button,...; key names: keyboard keys plus LMB/RMB/MMB and "
    "XMB1/XMB2 mouse buttons; targets: A/B/X/Y, LB/RB, LT/RT, "
    "Up/Down/Left/Right, Pause, Select, L3/R3, StickUp/StickDown/"
    "StickLeft/StickRight). "
    "Default comes from fable2_config.toml [input] keyboard_gamepad_map.");

// Player 2 keyboard -> guest gamepad map (co-op only). See src/input/keyboard_gamepad.h.
// Same format as keyboard_gamepad_map. Empty string disables keyboard control for player 2.
// Fable2App::OnPostInitLogging seeds this cvar from fable2_config.toml [input] at startup, so
// the compiled default is "" rather than a copy of the real (numpad) default in
// fable2_config.h -- one long binding string in two places only drifts.
REXCVAR_DEFINE_STRING(
    keyboard_gamepad_map_p2,
    "",
    "Input",
    "Player 2 keyboard -> guest gamepad map (co-op only). "
    "Same format as keyboard_gamepad_map. Empty string disables keyboard control for player 2. "
    "Default comes from fable2_config.toml [input] keyboard_gamepad_map_p2.");

// Device assignment for co-op: maps players to input devices (keyboard or specific gamepad).
// Format: "P1:keyboard,P2:gamepad1,..." where device is "keyboard" or "gamepad1"-"gamepad4".
// Fable2App::OnPostInitLogging seeds this cvar from fable2_config.toml [input] at startup.
REXCVAR_DEFINE_STRING(
    device_assignment,
    "P1:keyboard,P2:gamepad1",
    "Input",
    "Device assignment for co-op: maps players to input sources. "
    "Format: 'P1:keyboard,P2:gamepad1,...' where device is 'keyboard' or 'gamepad1'-'gamepad4'. "
    "Default comes from fable2_config.toml [input] device_assignment.");

// Mouse -> right stick (camera look). See src/input/keyboard_gamepad.h.
// The defaults below are a fallback only: Fable2App::OnPostInitLogging
// seeds these cvars from fable2_config.toml [input] at startup (when no
// higher-priority source set them). Keep the values in sync with the
// defaults in fable2::config::Values (src/core/fable2_config.h).
REXCVAR_DEFINE_BOOL(mouse_look, true, "Input",
                    "Map mouse movement to the guest right stick (camera "
                    "look): sweep to look, stop to stop. Default comes from "
                    "fable2_config.toml [input] mouse_look.");
REXCVAR_DEFINE_INT32(mouse_look_scale, 256, "Input",
                     "Mouse-look sensitivity: right-stick units per pixel of "
                     "mouse movement (larger = more sensitive). Default comes "
                     "from fable2_config.toml [input] mouse_look_scale.")
    .range(1, 4096);
REXCVAR_DEFINE_BOOL(mouse_look_smoothing, true, "Input",
                    "Turn the mouse into an even camera turn: report the mouse's "
                    "velocity over one camera update and undo the game's stick "
                    "deadzone and diagonal boost (src/input/mouse_stick.h). false = "
                    "the previous per-poll mapping. Default comes from "
                    "fable2_config.toml [input] mouse_look_smoothing.");
REXCVAR_DEFINE_INT32(mouse_look_window_ms, 0, "Input",
                     "Mouse-look velocity window in milliseconds; 0 = one camera "
                     "update (67 ms, or 33 ms with high_tick_rate). Default comes "
                     "from fable2_config.toml [input] mouse_look_window_ms.")
    .range(0, 500);
REXCVAR_DEFINE_BOOL(mouse_look_diag, false, "Input",
                    "Write mouse-look diagnostics to fable2_mouse.log next to the "
                    "exe: every input poll, camera updates from `f2 mouse trace`, "
                    "and a per-second summary (see src/input/mouse_diag.h). "
                    "Default comes from fable2_config.toml [input] mouse_look_diag.");
REXCVAR_DEFINE_BOOL(pubgame_mouse_cursor, true, "Input",
                    "Pub games: the mouse points at the board while a table is open "
                    "(hover a Keystone space to choose it, keys from pubgame_key_map, "
                    "wheel = bet). See src/input/pubgame_cursor.h. Default comes from "
                    "fable2_config.toml [input] pubgame_mouse_cursor.");
REXCVAR_DEFINE_STRING(pubgame_key_map, "LMB:A,RMB:B,E:X,Q:Y,F:LT", "Input",
                      "Pub games: the keys at a table, laid over keyboard_gamepad_map "
                      "(same format; a key listed here replaces its usual job). The "
                      "tables' prompts are built from it at startup. Default comes from "
                      "fable2_config.toml [input] pubgame_key_map.");
REXCVAR_DEFINE_STRING(pubgame_movie, "auto", "Debug",
                      "Pub games, for checks: the movie a table loads. auto = the recomp's "
                      "(keys.swf, which shows keycaps or Xbox art by device), game = the "
                      "original game.swf, pads / keys = that one. Read when a table opens. "
                      "Not in the config file.");
// Direct mouse camera (src/input/mouse_direct.h, scripts/recomp/mouse_direct.lua).
REXCVAR_DEFINE_STRING(mouse_look_mode, "direct", "Input",
                      "How the mouse turns the camera: \"direct\" (the gameplay camera "
                      "turns by a fixed angle per count, no top speed or coasting) or "
                      "\"stick\" (the mouse drives the right stick). Default comes from "
                      "fable2_config.toml [input] mouse_look_mode.");
REXCVAR_DEFINE_DOUBLE(mouse_look_sens_x, 0.06, "Input",
                      "Direct mouse camera: yaw degrees per count of mouse movement "
                      "(times mouse_look_scale / 256 and the in-game camera sensitivity).");
REXCVAR_DEFINE_DOUBLE(mouse_look_sens_y, 0.06, "Input",
                      "Direct mouse camera: up/down sensitivity, as degrees per count "
                      "(moves the camera height; times mouse_look_scale / 256).");
REXCVAR_DEFINE_BOOL(mouse_controller_priority, true, "Input",
                    "Ignore mouse buttons and movement while a controller is in use, so tools\n"
                    "that turn the controller into a mouse (Steam's Desktop layout: A = left\n"
                    "click, B = right click, sticks = cursor) don't press X/Y or move the camera.");
// Disable MSAA ([patches] disable_msaa, seeded from fable2_config.toml in
// src/core/fable_2_app.h): src/core/hotfunc/render/InitRenderSettings_8238DE58.cpp.
// Listed in the F4 settings menu; the render setup reads it at start-up.
REXCVAR_DEFINE_BOOL(disable_msaa, false, "Patches",
                    "Disable MSAA (restart to apply): no 2x anti-aliasing, faster, jaggier edges")
    .lifecycle(rex::cvar::Lifecycle::kRequiresRestart);
// HUD mini-map ([patches] hud_minimap, seeded from fable2_config.toml in src/core/fable_2_app.h):
// src/core/hotfunc/hud/HudMiniMap.cpp. Also a row on the game's Options > Game page.
REXCVAR_DEFINE_STRING(hud_minimap, "off", "Patches",
                      "Mini-map at the bottom right of the HUD (also in Options > Game): \"off\", "
                      "\"standard\" (the whole region) or \"zoom\" (enlarged, follows the hero).")
    .allowed({"off", "standard", "zoom"});
REXCVAR_DEFINE_INT32(hud_minimap_zoom_percent, 130, "Patches",
                     "How much larger the mini-map's \"zoom\" is than \"standard\", in percent "
                     "(100 = twice as large).")
    .range(1, 200);
REXCVAR_DEFINE_BOOL(mouse_look_invert_y, false, "Input",
                    "Direct mouse camera: true = moving the mouse up makes the camera look down.");
REXCVAR_DEFINE_DOUBLE(mouse_look_direct_smoothing, 0.0, "Input",
                      "Direct mouse camera: share of the mouse movement held back at each "
                      "camera update for the following ones (0 = none, up to 0.9).");
// Mouse aiming (src/input/mouse_aim.h). Seeded from fable2_config.toml
// [input] (keys of the same names); `f2 mouse aim|aiminput|aimsens|aiminvert|
// aimscale` change them live.
REXCVAR_DEFINE_STRING(mouse_aim_mode, "both", "Input",
                      "When the mouse moves the ranged aim reticle instead of the camera: "
                      "\"off\", \"rmb\" (aim button held), \"detect\" (the game is aiming) "
                      "or \"both\" (held and aiming).")
    .allowed({"off", "rmb", "detect", "both"});
REXCVAR_DEFINE_STRING(mouse_aim_input, "direct", "Input",
                      "How the mouse moves the aim reticle: \"direct\" (added straight to the "
                      "game's aim cursor: no top speed, deadzone or stick smoothing) or "
                      "\"stick\" (drives the left stick, through the game's stick handling).")
    .allowed({"direct", "stick"});
REXCVAR_DEFINE_DOUBLE(mouse_aim_sens, 0.0007, "Input",
                      "Direct aim: sideways reticle movement per count of mouse movement "
                      "(the game's aim box is about -0.8..0.8). Up/down follows the screen "
                      "shape (see mouse_aim_y_ratio).")
    .range(0.000001, 1.0);
REXCVAR_DEFINE_DOUBLE(mouse_aim_y_ratio, 1.0, "Input",
                      "Direct aim: up/down speed on screen against sideways (1 = the same). "
                      "Up/down per count = mouse_aim_sens x the game's aspect ratio x this.")
    .range(0.1, 10.0);
REXCVAR_DEFINE_BOOL(mouse_aim_invert_y, false, "Input",
                    "Direct aim: true = moving the mouse up moves the reticle down.");
// Invert Camera / Invert Aim for player 1 (src/input/look_invert.h). Set from
// fable2_config.toml, Options > Controls and the F4 settings menu.
REXCVAR_DEFINE_STRING(invert_camera, "game", "Input",
                      "Which stick directions are flipped for the camera: \"game\" (the hero's "
                      "own Invert Aim: up/down), \"off\", \"vertical\", \"horizontal\" or \"both\".")
    .allowed({"game", "off", "vertical", "horizontal", "both"});
REXCVAR_DEFINE_STRING(invert_aim, "game", "Input",
                      "Which stick directions are flipped while aiming a ranged weapon and in "
                      "first-person view: \"game\" "
                      "(the hero's own Invert Aim: up/down), \"off\", \"vertical\", "
                      "\"horizontal\" or \"both\".")
    .allowed({"game", "off", "vertical", "horizontal", "both"});
// Console only (`f2 mouse aimrelease on|off`), not in fable2_config.toml.
REXCVAR_DEFINE_BOOL(mouse_aim_release, true, "Input",
                    "Direct aim: moving the mouse lets go of a highlighted target, and the "
                    "game's target pick waits until the mouse rests (false = the game's own "
                    "behaviour: only the left stick lets go). Also turns on the wheel target "
                    "hop and mouse_aim_assist.");
// Console only (`f2 mouse aimassist <x>`), not in fable2_config.toml.
REXCVAR_DEFINE_DOUBLE(mouse_aim_assist, 1.0, "Input",
                      "Direct aim with mouse_aim_release: how far the game's resting target "
                      "pick reaches around the reticle, times the game's own (1 = the game's).")
    .range(0.5, 8.0);
// Console only (`f2 mouse aimsticky <x>`), not in fable2_config.toml.
REXCVAR_DEFINE_DOUBLE(mouse_aim_stickiness, 0.1, "Input",
                      "Direct aim with mouse_aim_release: how far (aim cursor units; the aim "
                      "box is about -0.8..0.8) the mouse has to pull while a target is "
                      "highlighted before it lets go. The reticle stays on the target until "
                      "then. 0 = any movement lets go.")
    .range(0.0, 0.5);
// Console only (`f2 mouse aimhop <ms>`), not in fable2_config.toml.
REXCVAR_DEFINE_INT32(mouse_aim_hop_ms, 100, "Input",
                     "Direct aim with mouse_aim_release: the shortest time between two mouse "
                     "wheel target hops, in ms (the game's own wait between stick flicks is "
                     "skipped).")
    .range(0, 1000);
// Console only (`f2 mouse aimmagnet <x>`), not in fable2_config.toml.
REXCVAR_DEFINE_DOUBLE(mouse_aim_magnet_speed, 0.35, "Input",
                      "Direct aim with mouse_aim_release: below this reticle speed (aim cursor "
                      "units per second; the aim box is about -0.8..0.8) the game's own "
                      "moving pick runs while the mouse moves, looking ahead like the pad's "
                      "stick (magnetism). Faster movement never snaps. 0 = off.")
    .range(0.0, 5.0);
REXCVAR_DEFINE_INT32(mouse_aim_scale, 256, "Input",
                     "Stick aim (mouse_aim_input = \"stick\"): sensitivity while the mouse "
                     "drives the left stick (same units as mouse_look_scale; larger = faster).")
    .range(1, 4096);

// Key that toggles the debug menu (F4). While the menu is open the mouse lock
// is released (free cursor); closing it re-locks. This key is excluded from
// the gamepad map so it doesn't double as a button. Set empty to always lock
// while focused (no menu-based unlock).
REXCVAR_DEFINE_STRING(
    mouse_unlock_key,
    "F4",
    "Input",
    "Key that toggles the debug menu; while the menu is open the mouse lock is "
    "released (free cursor) and re-engaged when it closes. Empty = always lock "
    "while focused. This key is excluded from the gamepad map.");

// Skip the default.xex SHA-256 integrity check at startup (see
// Fable2App::OnLoadXexImage). When set, the XEX hash is still computed and
// written to the log, but a mismatch (or an unreadable file) no longer blocks
// the launch. Useful for running a modified or non-catalogue default.xex.
REXCVAR_DEFINE_BOOL(skipHash, false, "Launch",
                    "Skip the default.xex SHA-256 integrity check. The hash is "
                    "still logged, but a mismatch no longer blocks the launch "
                    "(useful for a modified or non-catalogue XEX). Pass "
                    "--skipHash on the command line.");

// The launcher's Benchmark button (FrontMenu_Populate in src/menu/main_menu.cpp).
REXCVAR_DEFINE_BOOL(benchmark, false, "Launch",
                    "Open Options > Benchmark as soon as the main menu is there. Pass "
                    "--benchmark=true on the command line.");

#ifdef _WIN32
// Hybrid-graphics laptops (Intel/AMD iGPU + NVIDIA/AMD dGPU): ask the drivers
// to run us on the discrete GPU. Without this Windows may hand the game the
// integrated GPU, which hits D3D12 DEVICE_HUNG (TDR) shortly after boot
// (issue #42). These must be exported from the .exe itself; a user's own
// per-app setting in Windows Graphics settings / NVIDIA Control Panel still
// takes priority.
extern "C" {
__declspec(dllexport) unsigned long NvOptimusEnablement = 0x00000001;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}
#endif

REX_DEFINE_APP(fable_2, Fable2App::Create)
