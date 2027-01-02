// fable2_settings.h - the game's own settings (scope "fable2"): fable_2.toml, the F4 menu,
// REX_FABLE2_* environment variables and the command line. Fable2App::OnConfigure registers them.

#pragma once

#include <string>
#include <string_view>

#include <rex/setting.h>
#include <rex/settings_registry.h>

namespace fable2 {

class GameSettings final : public rex::SettingOwner {
 public:
  GameSettings() : SettingOwner("fable2") {}

  // Host keyboard -> guest gamepad map (see src/input/keyboard_gamepad.h).
  // Format: "Key:Button,Key:Button,...".
  // The default layout is NOT baked in here: it lives in the config layer
  // (fable2::config::kDefaultKeyboardGamepadMap) and is editable in
  // fable2_config.toml under [input]. Fable2App::OnConfigure seeds this
  // setting from the config at startup (a higher-priority source still
  // wins). Override at runtime with --keyboard_gamepad_map "..." or in the
  // console; empty string disables the keyboard gamepad.
  REX_SETTING(std::string, keyboard_gamepad_map, "",
              "Map host keyboard keys / mouse buttons to guest gamepad input "
              "(Key:Button,...; key names: keyboard keys plus LMB/RMB/MMB and "
              "XMB1/XMB2 mouse buttons; targets: A/B/X/Y, LB/RB, LT/RT, "
              "Up/Down/Left/Right, Pause, Select, L3/R3, StickUp/StickDown/"
              "StickLeft/StickRight). "
              "Default comes from fable2_config.toml [input] keyboard_gamepad_map.");

  // Player 2 keyboard -> guest gamepad map (co-op only). See src/input/keyboard_gamepad.h.
  // Same format as keyboard_gamepad_map. Empty string disables keyboard control for player 2.
  // Fable2App::OnConfigure seeds this setting from fable2_config.toml [input] at startup, so
  // the compiled default is "" rather than a copy of the real (numpad) default in
  // fable2_config.h -- one long binding string in two places only drifts.
  REX_SETTING(std::string, keyboard_gamepad_map_p2, "",
              "Player 2 keyboard -> guest gamepad map (co-op only). "
              "Same format as keyboard_gamepad_map. Empty string disables keyboard control for player 2. "
              "Default comes from fable2_config.toml [input] keyboard_gamepad_map_p2.");

  // Device assignment for co-op: maps players to input devices (keyboard or specific gamepad).
  // Format: "P1:keyboard,P2:gamepad1,..." where device is "keyboard" or "gamepad1"-"gamepad4".
  // Fable2App::OnConfigure seeds this setting from fable2_config.toml [input] at startup.
  REX_SETTING(std::string, device_assignment, "P1:keyboard,P2:gamepad1",
              "Device assignment for co-op: maps players to input sources. "
              "Format: 'P1:keyboard,P2:gamepad1,...' where device is 'keyboard' or 'gamepad1'-'gamepad4'. "
              "Default comes from fable2_config.toml [input] device_assignment.");

  // Mouse -> right stick (camera look). See src/input/keyboard_gamepad.h.
  // The defaults below are a fallback only: Fable2App::OnConfigure
  // seeds these settings from fable2_config.toml [input] at startup (a
  // higher-priority source still wins). Keep the values in sync with the
  // defaults in fable2::config::Values (src/core/fable2_config.h).
  REX_SETTING(bool, mouse_look, true,
              "Map mouse movement to the guest right stick (camera "
              "look): sweep to look, stop to stop. Default comes from "
              "fable2_config.toml [input] mouse_look.");
  REX_SETTING(i32, mouse_look_scale, 256,
              "Mouse-look sensitivity: right-stick units per pixel of "
              "mouse movement (larger = more sensitive). Default comes "
              "from fable2_config.toml [input] mouse_look_scale.",
              rex::Range{1, 4096});
  REX_SETTING(bool, mouse_look_smoothing, true,
              "Turn the mouse into an even camera turn: report the mouse's "
              "velocity over one camera update and undo the game's stick "
              "deadzone and diagonal boost (src/input/mouse_stick.h). false = "
              "the previous per-poll mapping. Default comes from "
              "fable2_config.toml [input] mouse_look_smoothing.");
  REX_SETTING(i32, mouse_look_window_ms, 0,
              "Mouse-look velocity window in milliseconds; 0 = one camera "
              "update (67 ms, or 33 ms with high_tick_rate). Default comes "
              "from fable2_config.toml [input] mouse_look_window_ms.",
              rex::Range{0, 500});
  REX_SETTING(bool, mouse_look_diag, false,
              "Write mouse-look diagnostics to fable2_mouse.log next to the "
              "exe: every input poll, camera updates from `f2 mouse trace`, "
              "and a per-second summary (see src/input/mouse_diag.h). "
              "Default comes from fable2_config.toml [input] mouse_look_diag.");
  REX_SETTING(bool, pubgame_mouse_cursor, true,
              "Pub games: the mouse points at the board while a table is open "
              "(hover a Keystone space to choose it, keys from pubgame_key_map, "
              "wheel = bet). See src/input/pubgame_cursor.h. Default comes from "
              "fable2_config.toml [input] pubgame_mouse_cursor.");
  REX_SETTING(std::string, pubgame_key_map, "LMB:A,RMB:B,E:X,Q:Y,F:LT",
              "Pub games: the keys at a table, laid over keyboard_gamepad_map "
              "(same format; a key listed here replaces its usual job). The "
              "tables' prompts are built from it at startup. Default comes from "
              "fable2_config.toml [input] pubgame_key_map.");
  REX_SETTING(std::string, pubgame_movie, "auto",
              "Pub games, for checks: the movie a table loads. auto = the recomp's "
              "(keys.swf, which shows keycaps or Xbox art by device), game = the "
              "original game.swf, pads / keys = that one. Read when a table opens. "
              "Not in the config file.");
  // Direct mouse camera (src/input/mouse_direct.h, scripts/recomp/mouse_direct.lua).
  REX_SETTING(std::string, mouse_look_mode, "direct",
              "How the mouse turns the camera: \"direct\" (the gameplay camera "
              "turns by a fixed angle per count, no top speed or coasting) or "
              "\"stick\" (the mouse drives the right stick). Default comes from "
              "fable2_config.toml [input] mouse_look_mode.");
  REX_SETTING(f64, mouse_look_sens_x, 0.06,
              "Direct mouse camera: yaw degrees per count of mouse movement "
              "(times mouse_look_scale / 256 and the in-game camera sensitivity).");
  REX_SETTING(f64, mouse_look_sens_y, 0.06,
              "Direct mouse camera: up/down sensitivity, as degrees per count "
              "(moves the camera height; times mouse_look_scale / 256).");
  REX_SETTING(bool, mouse_controller_priority, true,
              "Ignore mouse buttons and movement while a controller is in use, so tools\n"
              "that turn the controller into a mouse (Steam's Desktop layout: A = left\n"
              "click, B = right click, sticks = cursor) don't press X/Y or move the camera.");
  // Disable MSAA ([patches] disable_msaa, seeded from fable2_config.toml in
  // src/core/fable_2_app.h): src/core/hotfunc/render/InitRenderSettings_8238DE58.cpp.
  // Listed in the F4 settings menu; the render setup reads it at start-up.
  // Never saved to fable_2.toml: a change in the menu goes to fable2_config.toml.
  // Not kRequiresRestart, which would hold back the callback that writes it there.
  REX_SETTING(bool, disable_msaa, false,
              "Disable MSAA (restart to apply): no 2x anti-aliasing, faster, jaggier edges",
              rex::kNoSave);
  REX_SETTING(bool, mouse_look_invert_y, false,
              "Direct mouse camera: true = moving the mouse up makes the camera look down.");
  REX_SETTING(f64, mouse_look_direct_smoothing, 0.0,
              "Direct mouse camera: share of the mouse movement held back at each "
              "camera update for the following ones (0 = none, up to 0.9).");
  // Mouse aiming (src/input/mouse_aim.h). Seeded from fable2_config.toml
  // [input] (keys of the same names); `f2 mouse aim|aiminput|aimsens|aiminvert|
  // aimscale` change them live.
  REX_SETTING(std::string, mouse_aim_mode, "both",
              "When the mouse moves the ranged aim reticle instead of the camera: "
              "\"off\", \"rmb\" (aim button held), \"detect\" (the game is aiming) "
              "or \"both\" (held and aiming).",
              rex::Allowed("off", "rmb", "detect", "both"));
  REX_SETTING(std::string, mouse_aim_input, "direct",
              "How the mouse moves the aim reticle: \"direct\" (added straight to the "
              "game's aim cursor: no top speed, deadzone or stick smoothing) or "
              "\"stick\" (drives the left stick, through the game's stick handling).",
              rex::Allowed("direct", "stick"));
  REX_SETTING(f64, mouse_aim_sens, 0.0007,
              "Direct aim: sideways reticle movement per count of mouse movement "
              "(the game's aim box is about -0.8..0.8). Up/down follows the screen "
              "shape (see mouse_aim_y_ratio).",
              rex::Range{0.000001, 1.0});
  REX_SETTING(f64, mouse_aim_y_ratio, 1.0,
              "Direct aim: up/down speed on screen against sideways (1 = the same). "
              "Up/down per count = mouse_aim_sens x the game's aspect ratio x this.",
              rex::Range{0.1, 10.0});
  REX_SETTING(bool, mouse_aim_invert_y, false,
              "Direct aim: true = moving the mouse up moves the reticle down.");
  // Invert Camera / Invert Aim for player 1 (src/input/look_invert.h). Set from
  // fable2_config.toml, Options > Controls and the F4 settings menu, and saved
  // to fable2_config.toml only, like disable_msaa above.
  REX_SETTING(std::string, invert_camera, "game",
              "Which stick directions are flipped for the camera: \"game\" (the hero's "
              "own Invert Aim: up/down), \"off\", \"vertical\", \"horizontal\" or \"both\".",
              rex::Allowed("game", "off", "vertical", "horizontal", "both"), rex::kNoSave);
  REX_SETTING(std::string, invert_aim, "game",
              "Which stick directions are flipped while aiming a ranged weapon and in "
              "first-person view: \"game\" "
              "(the hero's own Invert Aim: up/down), \"off\", \"vertical\", "
              "\"horizontal\" or \"both\".",
              rex::Allowed("game", "off", "vertical", "horizontal", "both"), rex::kNoSave);
  // HUD mini-map ([patches] hud_minimap, src/core/hotfunc/hud/HudMiniMap.cpp). Set from
  // fable2_config.toml, Options > Game and the F4 settings menu, and saved to
  // fable2_config.toml only, like disable_msaa above.
  REX_SETTING(std::string, hud_minimap, "off",
              "Mini-map at the bottom right of the HUD (also in Options > Game): \"off\", "
              "\"standard\" (the whole region) or \"zoom\" (enlarged, follows the hero).",
              rex::Allowed("off", "standard", "zoom"), rex::kNoSave);
  REX_SETTING(i32, hud_minimap_zoom_percent, 130,
              "How much larger the mini-map's \"zoom\" is than \"standard\", in percent "
              "(100 = twice as large).",
              rex::Range{1, 200}, rex::kNoSave);
  // Console only (`f2 mouse aimrelease on|off`), not in fable2_config.toml.
  REX_SETTING(bool, mouse_aim_release, true,
              "Direct aim: moving the mouse lets go of a highlighted target, and the "
              "game's target pick waits until the mouse rests (false = the game's own "
              "behaviour: only the left stick lets go). Also turns on the wheel target "
              "hop and mouse_aim_assist.");
  // Console only (`f2 mouse aimassist <x>`), not in fable2_config.toml.
  REX_SETTING(f64, mouse_aim_assist, 1.0,
              "Direct aim with mouse_aim_release: how far the game's resting target "
              "pick reaches around the reticle, times the game's own (1 = the game's).",
              rex::Range{0.5, 8.0});
  // Console only (`f2 mouse aimsticky <x>`), not in fable2_config.toml.
  REX_SETTING(f64, mouse_aim_stickiness, 0.1,
              "Direct aim with mouse_aim_release: how far (aim cursor units; the aim "
              "box is about -0.8..0.8) the mouse has to pull while a target is "
              "highlighted before it lets go. The reticle stays on the target until "
              "then. 0 = any movement lets go.",
              rex::Range{0.0, 0.5});
  // Console only (`f2 mouse aimhop <ms>`), not in fable2_config.toml.
  REX_SETTING(i32, mouse_aim_hop_ms, 100,
              "Direct aim with mouse_aim_release: the shortest time between two mouse "
              "wheel target hops, in ms (the game's own wait between stick flicks is "
              "skipped).",
              rex::Range{0, 1000});
  // Console only (`f2 mouse aimmagnet <x>`), not in fable2_config.toml.
  REX_SETTING(f64, mouse_aim_magnet_speed, 0.35,
              "Direct aim with mouse_aim_release: below this reticle speed (aim cursor "
              "units per second; the aim box is about -0.8..0.8) the game's own "
              "moving pick runs while the mouse moves, looking ahead like the pad's "
              "stick (magnetism). Faster movement never snaps. 0 = off.",
              rex::Range{0.0, 5.0});
  REX_SETTING(i32, mouse_aim_scale, 256,
              "Stick aim (mouse_aim_input = \"stick\"): sensitivity while the mouse "
              "drives the left stick (same units as mouse_look_scale; larger = faster).",
              rex::Range{1, 4096});

  // Key that toggles the debug menu (F4). While the menu is open the mouse lock
  // is released (free cursor); closing it re-locks. This key is excluded from
  // the gamepad map so it doesn't double as a button. Set empty to always lock
  // while focused (no menu-based unlock).
  REX_SETTING(std::string, mouse_unlock_key, "F4",
              "Key that toggles the debug menu; while the menu is open the mouse lock is "
              "released (free cursor) and re-engaged when it closes. Empty = always lock "
              "while focused. This key is excluded from the gamepad map.");

  // Skip the default.xex SHA-256 integrity check at startup (see
  // Fable2App::OnLoadXexImage). When set, the XEX hash is still computed and
  // written to the log, but a mismatch (or an unreadable file) no longer blocks
  // the launch. Useful for running a modified or non-catalogue default.xex.
  REX_SETTING(bool, skipHash, false,
              "Skip the default.xex SHA-256 integrity check. The hash is "
              "still logged, but a mismatch no longer blocks the launch "
              "(useful for a modified or non-catalogue XEX). Pass "
              "--skipHash on the command line.");

  // The launcher's Benchmark button (FrontMenu_Populate in src/menu/main_menu.cpp).
  REX_SETTING(bool, benchmark, false,
              "Open Options > Benchmark as soon as the main menu is there. Pass "
              "--benchmark=true on the command line.");

  REX_SETTING(bool, fit_game_to_window, true,
              "Render the game at the window's aspect ratio (a wide window "
              "shows a wider view) and stretch the frame to fill the window. "
              "false = original 16:9 with letterboxing");
  REX_SETTING(bool, fit_window_hud_to_edges, true,
              "With fit_game_to_window: move the HUD's edge elements to "
              "the edges of a wide window");
  REX_SETTING(bool, fit_window_native_16x9, true,
              "With fit_game_to_window: keep the game's own 2D screens "
              "(loading screens, the saving banner) at 16:9 in the "
              "middle of a wide window instead of stretching them");
  REX_SETTING(f64, fit_window_quad_power, 1.0,
              "With fit_window_native_16x9: the game's own 2D quads are "
              "squeezed by ((16/9)/aspect)^this (clip space)");
  REX_SETTING(f64, fit_window_text_power, 1.0,
              "With fit_window_native_16x9: the game's own 2D text x "
              "moves toward the centre by ((16/9)/aspect)^this");
  REX_SETTING(bool, fit_window_ui_log, false,
              "Log [ui-layout] lines: the element tree of each menu "
              "and HUD screen as it loads, plus Gameface script messages");

  // External Lua file to run on F5. Path is resolved by CScriptManager::RunScript
  // relative to the VFS root (data/). Default lands at
  // <gamedataroot>/data/scripts/recomp/F5.lua.
  REX_SETTING(std::string, f5_lua_path, "scripts/recomp/F5.lua",
              "External Lua file run by pressing F5 (host keyboard). Path as the "
              "CScriptManager::RunScript / loadfile resolves it, relative to the VFS "
              "root (data/). Default scripts/recomp/F5.lua -> <gamedataroot>/data/scripts/recomp/F5.lua.");
  REX_SETTING(bool, console_enabled, true,
              "Developer command file transport (console\\in.txt / out.txt / state.txt "
              "next to the game data). On by default; false or FABLE2_CONSOLE=0 turns it off.");

  // Values the launcher and older versions write to fable_2.toml that have no single setting in
  // the SDK. BindLegacySettings() (fable2_engine_settings.h) passes them on, and a save keeps the
  // SDK's settings instead. The default means "not set": a value equal to it isn't passed on.
  // Not kRequiresRestart, which would hold back the callbacks that pass them on.
  REX_SETTING(i32, resolution_scale, 0,
              "Draw resolution scale for both axes (restart to apply), 0 = gpu.resolution_scale_x "
              "and _y",
              rex::Range{0, 8}, rex::kNoSave);
  REX_SETTING(std::string, guest_vblank_pacing, "",
              "Pace the game on the console's vblank; false = only on the frame limit, "
              "empty = gpu.vblank_rate",
              rex::Allowed("", "true", "false"), rex::kNoSave);
  REX_SETTING(std::string, gpu_plugin, "",
              "Renderer: xenos (D3D12 on Windows, Vulkan on Linux) or xenos-vulkan, "
              "empty = gpu.driver",
              rex::kInitOnly, rex::kNoSave);
};

inline GameSettings& Settings() {
  static GameSettings settings;
  return settings;
}

namespace detail {
// A bare name is one of the settings above, or else an old name the registry maps.
inline std::string FullSettingName(std::string_view name) {
  const std::string own = "fable2." + std::string(name);
  return REX_SETTINGS().Find(own) ? own : std::string(name);
}
}  // namespace detail

// Sets a setting from text as the console does. False when the name or the value is refused.
inline bool SetSetting(std::string_view name, std::string_view value) {
  return REX_SETTINGS().SetText(detail::FullSettingName(name), value).has_value();
}

// The setting's value as text, empty when nothing has that name.
inline std::string SettingText(std::string_view name) {
  const auto setting = REX_SETTINGS().Find(detail::FullSettingName(name));
  return setting ? (*setting)->GetText() : std::string{};
}

}  // namespace fable2
