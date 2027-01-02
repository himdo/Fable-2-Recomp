// fable_2 - ReXGlue Recompiled Project
//
// Recomp user configuration (fable2_config.toml), separate from the ReXGlue
// SDK cvar config (fable_2.toml). Loaded once at startup from next to the
// exe; created with defaults if missing.

#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>

namespace fable2::config {

// Default host keyboard -> guest gamepad map (see src/input/keyboard_gamepad.h).
// It lives here, in the config layer, so the mapping is editable in
// fable2_config.toml instead of being baked into the binary; the
// keyboard_gamepad_map cvar itself defaults to empty and is seeded from
// here at startup (see Fable2App::OnConfigure).
inline constexpr std::string_view kDefaultKeyboardGamepadMap =
    "LMB:X,RMB:Y,MMB:B,Shift:A,E:A,"
    "Q:LT,Tab:RB,R:RT,Z:LB,B:B,"
    "W:StickUp,S:StickDown,A:StickLeft,D:StickRight,"
    "Escape:Pause,M:Select,"
    "Up:Up,Down:Down,Left:Left,Right:Right";

// Parsed values from fable2_config.toml. To add a setting:
//   1. Add a member here with its built-in default.
//   2. Read it in Load() below (ReadInt/ReadBool/ReadString helpers).
//   3. Document the key in the template (DefaultTemplate /
//      config/fable2_config.toml - keep the two in sync).
// Missing keys keep their defaults; wrong types log a warning and keep the
// default, so the file can grow without breaking the game.
struct Values {
  // [general]
  int32_t config_version = 1;
  // [input]
  std::string keyboard_gamepad_map{std::string{kDefaultKeyboardGamepadMap}};
  // Player 2 keyboard -> guest gamepad map (co-op only). Same format as
  // keyboard_gamepad_map. Empty string disables keyboard control for player 2.
  // The default is numpad-only on purpose: it has to share one keyboard with
  // player 1's map, which already uses WASD, the arrows and the letter keys.
  // NumpadEnter is Start, which is the button player 2 presses to join.
  std::string keyboard_gamepad_map_p2 = "Numpad8:StickUp,Numpad5:StickDown,Numpad4:StickLeft,Numpad6:StickRight,Numpad0:A,Numpad1:B,Numpad2:X,Numpad3:Y,Numpad7:LB,Numpad9:RB,NumpadMinus:LT,NumpadPlus:RT,NumpadEnter:Pause,NumpadStar:Select";
  // Device assignment for co-op: "P1:keyboard,P2:gamepad1" or "P1:gamepad1,P2:keyboard"
  // Players can be assigned to: "keyboard" (uses keyboard_gamepad_map_pN),
  // "gamepad1"-"gamepad4" (physical controllers via XInput).
  // Default: "P1:keyboard,P2:gamepad1" (original behavior).
  std::string device_assignment = "P1:keyboard,P2:gamepad1";
  // The same two players' devices, one per line: "keyboard" or
  // "gamepad1"-"gamepad4". RecompLauncher's settings page shows one row per
  // player and a settings row writes whole values only, so it cannot compose
  // the "P1:x,P2:y" string out of two rows -- these two keys are how it does
  // it. Each replaces that player's half of device_assignment; a config file
  // without the key keeps device_assignment as it wrote it (see Load).
  std::string player1_device = "keyboard";
  std::string player2_device = "gamepad1";
  // Keep in sync with the cvar defaults in fable2_settings.h (mouse_look,
  // mouse_look_scale); the cvar keeps its compiled default as a fallback so
  // an empty/missing config can never wedge input.
  bool mouse_look = true;
  // Shared mouse-look sensitivity slider (1..4096, 256 = 1x): stick units per
  // pixel, and a multiplier on mouse_look_sens_x/_y for the direct mode.
  int32_t mouse_look_scale = 256;  // range 1..4096 (cvar constraint)
  // Even mouse-look turning (src/input/mouse_stick.h): velocity over one camera
  // update, game deadzone and diagonal boost undone. Seeds the cvars of the
  // same names; false = the previous per-poll mapping.
  bool mouse_look_smoothing = true;
  int32_t mouse_look_window_ms = 0;  // 0 = one camera update; range 0..500
  // Mouse-look diagnostics to fable2_mouse.log (src/input/mouse_diag.h).
  // Seeds the mouse_look_diag cvar; `f2 mouse diag on|off` changes it live.
  bool mouse_look_diag = false;
  // Pub games: mouse cursor, hover to choose, wheel bets (src/input/pubgame_cursor.h).
  // Seeds the pubgame_mouse_cursor cvar.
  bool pubgame_mouse_cursor = true;
  // The keys at a table, laid over keyboard_gamepad_map (pubgame::TableKeyMap).
  // Seeds the pubgame_key_map cvar and picks the tables' keycap prompts.
  std::string pubgame_key_map = "LMB:A,RMB:B,E:X,Q:Y,F:LT";
  // Direct mouse camera (src/input/mouse_direct.h). Seed the cvars of the same
  // names; `f2 mouse mode|sens|invert|smooth` change them live.
  std::string mouse_look_mode = "direct";  // "direct" or "stick"
  double mouse_look_sens_x = 0.06;          // degrees per count
  double mouse_look_sens_y = 0.06;
  bool mouse_look_invert_y = false;
  double mouse_look_direct_smoothing = 0.0;  // 0..0.9
  // Mouse aiming (src/input/mouse_aim.h). Seed the cvars of the same names;
  // `f2 mouse aim|aiminput|aimsens|aiminvert|aimscale` change them live.
  std::string mouse_aim_mode = "both";     // "off", "rmb", "detect" or "both"
  std::string mouse_aim_input = "direct";  // "direct" or "stick"
  double mouse_aim_sens = 0.0007;          // direct aim: cursor units per count
  double mouse_aim_y_ratio = 1.0;          // range 0.1..10 (cvar constraint)
  bool mouse_aim_invert_y = false;
  int32_t mouse_aim_scale = 256;  // stick aim; range 1..4096 (cvar constraint)
  // Invert Camera and Invert Aim for player 1 (src/input/look_invert.h): "game" (the hero's own
  // saved Invert Aim), "off", "vertical", "horizontal" or "both".
  std::string invert_camera = "game";
  std::string invert_aim = "game";
  // Enable co-op: when true, player 1 and player 2 each get exactly the device
  // device_assignment picked for them (src/input/device_routing.h), instead of
  // every controller driving player 1. false = the original single-player
  // routing, and the rest of the co-op code is inert.
  bool enable_coop = false;
  // Keep player 2's device disconnected until gameplay is actually running
  // (src/input/coop_gate.h), so a press on player 2's pad can never reach the
  // front end -- which is what turns the main menu black. Player 2 connects
  // within a quarter of a second of the world coming up and disconnects again
  // on the way back to the menu. false = player 2 is connected everywhere,
  // the pre-gate behaviour; only useful if the gate ever mis-detects
  // gameplay, in which case say so in a bug report.
  bool coop_join_in_game_only = true;
  // Report player 2 (guest user 1) to the game as signed in to a profile while
  // a game is running, never in the front end (src/core/coop_signin.h). The
  // runtime hosts one Xbox profile, so the guest
  // otherwise sees nobody behind player 2's controller, and the co-op join
  // screen answers that by waiting for an Xbox sign-in overlay that does not
  // exist here -- the freeze when the joining player picks their own profile.
  // false = the pre-fix behaviour, for telling this apart from another problem
  // in a bug report; the freeze stays fixed either way.
  bool coop_player2_profile = true;
  // Direct mouse-to-camera look (see src/input/mouse_look.h). EXPERIMENTAL.
  // When true, mouse movement bypasses the synthetic pad's right stick and is
  // applied directly to the active camera's orientation by
  // fable2_hook_direct_mouse_look, giving a desktop-FPS "move the mouse that
  // far, turn that far" feel with no rate cap. When false, the legacy
  // right-stick mapping (mouse_look_scale) is used. Defaults to false but is
  // still considered experimental.
  bool direct_mouse_look = false;
  // Fallback for direct_mouse_look. When true (and direct_mouse_look is on) the
  // OLD re-implemented orbit runs: the hook at CECCameraUpdateFrame rotates the
  // world-space eye around a low-passed hero pivot and writes a look-at
  // quaternion (2-axis orbit with independent yaw). This is a working but
  // hand-rolled orbit (not 1:1 with the stick). When false the direct-mouse
  // path offsets the game's target orbit angle (cam+68) and lets the native
  // easing drive the camera -- the intended 1:1 path, but it is still being
  // tuned (see plans/plan-direct-mouse-1to1.md), so the default is the legacy
  // orbit until that path is confirmed to move the eye.
  bool mouse_look_legacy_orbit = true;
  // Camera-look sensitivity: radians of camera rotation per host mouse pixel.
  // Signed so an axis direction can be flipped without a code change.
  float mouse_look_yaw_sens = -0.0022f;   // horizontal mouse -> camera yaw
  float mouse_look_pitch_sens = -0.0022f;  // vertical mouse -> camera pitch
  // Native look-orbit angle limits, in the game's own orbit-angle scale (the
  // target angle at camera+68, which the right-stick look integrates and clamps).
  // A full-range stick test (hero stationary) shows the native orbit clamps this
  // angle to [floor, ceil]: floor = camera low / looking up, ceil = camera high /
  // looking down, with the rest position in between (~2.81 at spawn).
  //
  // The mouse adds its cumulative pitch ON TOP of the native angle, and is
  // clamped so the TOTAL (native orbit + mouse) stays within [floor, ceil]. This
  // makes the mouse and the stick share one orbit and one set of bounds, so the
  // two can't compound past the native limits (the mouse's headroom shrinks as
  // the stick approaches a limit).
  float mouse_look_pitch_floor = 1.458f;  // native floor angle (camera low)
  float mouse_look_pitch_ceil = 4.067f;   // native ceiling angle (camera high)
  // Camera local axis each look direction rotates around (0=X, 1=Y, 2=Z). The
  // camera looks along its local Y, so a correct orbit turns around the local up
  // (Z) and pitches around the local right (X). Negate the matching *_sens to flip
  // a look direction. No rebuild needed to change these.
  int32_t mouse_look_yaw_axis = 2;   // default Z (local up -> orbit)
  int32_t mouse_look_pitch_axis = 0; // default X (local right -> pitch)
  // 1:1 native right-stick injection: RightStickLookProcess_832BB018 (the game's
  // active per-frame right-stick-Y consumer) reads the stick Y u16 and drives the
  // camera orbit. The hotfunc override adds the per-frame mouse Y delta, scaled by
  // this factor, to that u16 so the native orbit/easing/clamp pipeline runs with
  // combined stick + mouse input (identical bounds to the stick). Scale is in
  // stick u16 units per host mouse pixel. The stick is an int16 centered at 0 with
  // full deflection at ~32768, so 512 px of mouse travel = a full deflection at
  // the default 64. Signed: negative flips the direction.
  int32_t mouse_look_stick_scale = 64;
  // 1:1 native right-stick injection mode. When true (and mouse_look +
  // direct_mouse_look are on) the RightStickLookProcess_832BB018 hotfunc override
  // adds the per-frame mouse Y delta (scaled by mouse_look_stick_scale) to the
  // right-stick Y u16, so the game's OWN orbit/easing/clamp pipeline runs with
  // combined stick + mouse input. The mouse shares the stick's exact orbit
  // bounds (no compounding past the native limits) because it feeds the same
  // u16 the stick does. The legacy direct-mouse hook (fable2_hook_direct_mouse_
  // look) resets the mouse delta once per frame but skips its orbit logic in this
  // mode. Off by default (the legacy external orbit remains the default).
  bool mouse_look_native_inject = false;
  // Log the rest (pre-injection) and injected right-stick-Y u16 in the
  // RightStickLookProcess override, capped, to calibrate mouse_look_stick_scale.
  // Off by default.
  bool mouse_look_stick_diag = false;
  // Active-camera (CECCamera) field offsets used by the direct-mouse-look hook
  // (bytes from the camera object). The look-orbit is reproduced by rotating
  // BOTH the orientation quaternions AND the world-space eye position around the
  // hero, exactly like the game's own right-stick look:
  //   * camera_rot_tgt_off (160) / camera_rot_cur_off (176): the rotation-state
  //     orientation quaternions (x,y,z,w, |m|=1) the follow logic eases the view
  //     through. Rotated (pre-multiplied) by the orbit rotation so the camera
  //     keeps facing the hero.
  //   * camera_eye_off (144): the world-space camera EYE position (large values,
  //     e.g. ~204,~93,~55). When the stick orbits the camera (hero stationary)
  //     this sweeps a ~3.1-radius circle around the hero. Rotated around the
  //     hero pivot by the same orbit rotation so the eye physically moves (a
  //     true orbit rather than an in-place turn).
  // The hero pivot is derived as eye + forward * camera_distance, where forward
  // is the camera's local +Y rotated by the target orientation. All of these
  // can be tuned at runtime with no rebuild (see mouse_look_camera_diag).
  int32_t camera_rot_tgt_off = 160;  // rotation-state target (quaternion)
  int32_t camera_rot_cur_off = 176;  // rotation-state current (quaternion)
  int32_t camera_eye_off = 144;      // world-space eye position (x,y,z)
  // "Is this the hero-orbit camera?" flag offset. The direct-mouse-look hook
  // fires for EVERY CECCamera, including cinematic/cutscene cameras that the
  // game scripts on its own (opening movie, cut-in shots, ...). Orbiting those
  // fights the cutscene and makes the camera go wild. The hero (player)
  // camera has a flag of 1.0 at this offset; cutscene/secondary cameras have
  // 0.0. The hook only orbits the camera when this flag is >= 0.5, leaving
  // cinematic cameras untouched so cutscenes play normally.
  int32_t camera_hero_flag_off = 108;
  // Distance from the hero to the camera eye (= the orbit radius). The game's
  // native stick orbit has a horizontal radius of ~3.1 (fit from a live
  // capture); tune this so the mouse orbit radius matches the game's.
  float camera_distance = 3.1f;
  // Log the active camera's orientation fields once, the first frame the mouse
  // moves, to confirm the offset guesses above (and to spot which fields are
  // position vs. angle vs. the transform). Off by default.
  bool mouse_look_camera_diag = false;
  // Dump EVERY 4-byte field of the active camera object (offset 0..260) plus the
  // orientation quaternions, once per frame (capped), to the [ml-dump] log. Used
  // to empirically find which fields the game's own right-stick look changes so
  // the mouse look can drive the same field(s). Off by default.
  bool mouse_look_camera_dump = false;
  // [patches] - toggles for the recomp-level (mid-asm hook) patches. The
  // hook bodies consult these at runtime (src/core/fable2_hooks.cpp), so a patch
  // can be A/B'd with no rebuild. high_tick_rate / higher_hf_tick_rate also
  // drive the guest-image data writes in src/core/fable2_patches.cpp.
  // Unlock the Guild-chest items that were obtainable from the (now-dead)
  // Fable 2 website. Forces both the registration gates and the grant-method
  // result in GuildChest_GetWebsiteItem_8256E368 (hooks
  // fable2_hook_website_g1/g1b/grantnew in src/core/fable2_hooks.cpp).
  bool unlock_website = true;
  // Unlock the Collectors Edition chest content. Forces both the
  // registration gates and the grant-method result in
  // GuildChest_GetCEContent_824B3528 (hooks fable2_hook_ce_g1/g1b/grantavail
  // in src/core/fable2_hooks.cpp).
  bool unlock_ce = true;
  // Skip the Microsoft and Lionhead logo videos at boot (just-harry's "Skip
  // intro videos"; hook fable2_hook_skip_intro_videos in
  // src/core/fable2_hooks.cpp). false = original.
  bool skip_intro_videos = false;
  // [patches] high_tick_rate: LF tick 15 -> 30 Hz (Xenia "High Tick Rate" by
  // Guy; data write in src/core/fable2_patches.cpp + hook
  // fable2_hook_high_tick_rate_skip_store). false = original.
  bool high_tick_rate = false;
  // [patches] higher_hf_tick_rate: HF tick 30 -> 60 Hz (Xenia "Higher HF Tick
  // Rate" by Ultra; data write in src/core/fable2_patches.cpp + hook
  // fable2_hook_high_hf_tick_rate_skip_store). Requires high_tick_rate.
  bool higher_hf_tick_rate = false;
  // [patches] gui_every_hf_tick: update the GUI (subtitles, HUD text) on every HF
  // tick instead of every LF tick (hook fable2_hook_gui_every_tick).
  // false = original.
  bool gui_every_hf_tick = true;
  // [patches] interpolation: blend cloth colliders between the last two
  // animation poses at the render time, and move cloth with the drawn world
  // matrix (hooks fable2_hook_cloth_collider_bone and
  // fable2_hook_cloth_world_transform). false = original.
  bool interpolation = true;
  // [patches] disable_motion_blur: zero the full-screen motion blur amount the
  // camera passes to the renderer (hook fable2_hook_disable_motion_blur in
  // src/core/fable2_hooks.cpp). false = original.
  bool disable_motion_blur = false;
  // [patches] disable_msaa: render without the game's multisample anti-aliasing
  // (override of InitRenderSettings_8238DE58, src/core/hotfunc/render/InitRenderSettings_8238DE58.cpp).
  bool disable_msaa = false;
  // [patches] hud_minimap: the pause menu's region map at the bottom right of the HUD
  // (src/core/hud_minimap.h): "off", "standard" or "zoom".
  std::string hud_minimap = "off";
  // [patches] hud_minimap_zoom_percent: how much larger "zoom" is than "standard", 1 to 200.
  int32_t hud_minimap_zoom_percent = 130;
  // [patches] map_icon_*: which of the icons we add are on the HUD mini-map, the last three on the
  // pause menu's map too (src/core/hotfunc/hud/). Read once, when the game starts.
  bool map_icon_enemies = true;
  bool map_icon_people = true;
  bool map_icon_fighters = true;
  bool map_icon_heroes = true;
  bool map_icon_sellers = true;
  bool map_icon_locked_doors = true;
  bool map_icon_open_doors = true;
  bool map_icon_family = true;
  // [patches] realtime_texture_morphing: build the hero/dog morphed skin
  // textures on the GPU (the game's own RealTimeTextureMorphing mode) instead
  // of CPU-compressing a resolved scratch texture, so they are not black on a
  // split-memory host (hook fable2_hook_realtime_texture_morphing in
  // src/core/fable2_hooks.cpp; plans/hero-dog-realtime-texture-morphing.md).
  // Replaces hero_dog_texture_readback. false = original.
  bool realtime_texture_morphing = true;
  // Force a CPU readback of the render-to-texture resolve that (re)generates
  // the hero/dog face+skin texture, so the character does not render black on
  // a split-memory host (see plans/hero-dog-texture-readback.md). Approach + the
  // guest base 0x12704000 come from just-harry's Unofficial Xenia femtofork for
  // Fable II. This seeds the SDK cvar readback_resolve_force_addresses in
  // Fable2App; readback then happens only for that resolve, not every frame.
  // Superseded by realtime_texture_morphing (only takes effect with that off).
  bool hero_dog_texture_readback = false;
  // Give the dog's shell-fur layers (pixel shader 014F8A02DB7B19CA) a small
  // extra depth bias so they don't Z-fight with the body and with each other.
  // The fur relies on exact depth ties in the Xbox 360's 24-bit float depth
  // buffer (greater-or-equal test); the host's 32-bit depth breaks those ties
  // at random, which shows as flickering patches on the dog. Seeds the SDK
  // cvars depth_bias_shader(_units) in Fable2App. false = no bias.
  bool dog_fur_depth_bias = true;
  // [patches] shadow_near_receiver_uv / shadow_far_receiver_uv: rebuild the
  // camera-forward term of the near / far sun shadow receiver matrix before it
  // is uploaded (fable2_hook_shadow_*_receiver_uv in fable2_hooks.cpp).
  bool shadow_near_receiver_uv = true;
  bool shadow_far_receiver_uv = true;

  // [patches] smooth_light_flicker: ease animated light output in real time.
  bool smooth_light_flicker = false;

  // [patches] shadow_fine_grain / shadow_filter_radius: the sun shadow pass
  // (pixel shader 0F99810F072BF0FC) picks its noise rotation per screen pixel
  // (c47.zw times the resolution scale) and scales its filter radius (c77.x).
  // Seed the SDK cvar pixel_shader_constant_overrides in Fable2App.
  bool shadow_fine_grain = true;
  float shadow_filter_radius = 1.0f;
  // [patches] shadow_{near,far}_{constant,slope}_bias: depth bias of the sun
  // shadow casters, written to the game's two cascade records in .data
  // (fable2::patches::ApplySunShadowBias). The game's values: 0.001, 0.005, 2, 5.
  float shadow_near_constant_bias = 0.0005f;
  float shadow_far_constant_bias = 0.0005f;
  float shadow_near_slope_bias = 1.5f;
  float shadow_far_slope_bias = 4.0f;
  // [patches] terrain_tess_cpu: Terrain tessellation on the CPU (SDK cvar terrain_tess_cpu).
  bool terrain_tess_cpu = true;
  // [patches] skinning_cpu: Memexport skinning on the CPU (SDK cvar skinning_cpu).
  bool skinning_cpu = true;
  // [patches] faster_render_targets: Narrower EDRAM transfers (SDK cvars execute_unclipped_draw_vs_on_cpu, skip_overwritten_depth_transfers).
  bool faster_render_targets = true;
  // [patches] gpu_frame_sync: Keep the GPU at most one frame behind (SDK cvar gpu_sync_at_frame_start).
  bool gpu_frame_sync = true;
  // [patches] hardcore_saving: the New Game Hardcore card's saving switch starts on (save on
  // quit only; src/core/hotfunc/difficulty/Difficulty.cpp). Only new heroes; the choice is
  // kept in the save as game level 5.
  bool hardcore_saving = false;
  // [perf] - hot-function override tuning.
  // hotfunc_yield_every: NtYieldExecution batching factor for the hotfunc
  // overrides (see src/core/hotfunc/hotfunc_yield.h). Every Nth call does
  // the real SwitchToThread; the others take a full memory fence. 1 =
  // original (yield every call), 0 = never yield. Larger = fewer context
  // switches, less frequent CPU rotation to other guest threads.
  int32_t hotfunc_yield_every = 1;
  // Inline world Lua string dispatch on table reads.
  bool native_string_dispatch = false;
  // [perf] refresh_gpu_memory_each_frame: false seeds the SDK cvar
  // clear_memory_page_state off (see the config file).
  bool refresh_gpu_memory_each_frame = false;
  // Batch constant packet writes to the GPU command ring.
  bool native_constant_packets = false;
  // [photo_mode] (src/core/fable2_photo_mode.h): free camera + settings panel.
  bool photo_mode_enabled = true;
  std::string photo_mode_toggle_key = "F6";
  std::string photo_mode_screenshot_key = "F12";
  // Controller shortcut that toggles photo mode: buttons joined by "+"
  // ("Guide", "L3 + R3", "Back + Start"), "Off" for none. true = Guide.
  std::string photo_mode_gamepad_toggle = "Guide";
  float photo_mode_move_speed = 4.0f;     // metres per second
  float photo_mode_mouse_sensitivity = 0.0025f;  // radians per mouse pixel
  float photo_mode_max_distance = 0.0f;   // 0 = no limit
  std::string photo_mode_screenshot_folder = "screenshots";
  // idle_yield_sleep_us: when a guest thread calls NtYieldExecution back to
  // back with no work in between (it is polling for another thread), sleep
  // this many microseconds per yield instead of spinning a core at 100%
  // (see src/core/hotfunc/hotfunc_yield.h). 0 = never sleep (original).
  // -1 = the platform default (see IdleYieldSleepUs() in
  // src/core/hotfunc/hotfunc_idle_sleep.h).
  int32_t idle_yield_sleep_us = -1;
  // [perf] prefer_performance_cores: on a hybrid CPU, restrict the process to
  // the performance cores at start-up (src/core/fable2_cpu_affinity.h).
  bool prefer_performance_cores = false;
  // Pack animation transforms four components at a time.
  bool native_pose_pack = false;
  // [perf] preload_game_data: read the data folder into the OS file cache at
  // start-up (src/core/fable2_data_preload.h; the launcher does it before
  // starting the game).
  bool preload_game_data = false;
  // [perf] menu_layout_cache: the menu layout script in each Gameface menu
  // (src/core/fable2_fit_window_ui.h) replays the moves it recorded instead
  // of searching the element tree on every update, and stops after the first
  // update at 16:9. Also lets fit_window_ui_log alone decide the layout log.
  bool menu_layout_cache = false;
  // [perf] session_log: write the performance session log
  // (src/core/fable2_perf_session.h) and turn on the frame recorder for it.
  bool session_log = true;
  // [perf] session_keep: sessions kept in perf/sessions, the newest first.
  int32_t session_keep = 50;
  // [perf] native_refcount: DestructRefCounted_82214F08 and
  // CopyAssign_RefCounted_821F0108 without the MSR sequence around each update
  // (src/core/hotfunc/refcount/NativeRefcount.cpp). Experimental.
  bool native_refcount = false;
  // [perf] native_overlapping_copy: an overlapping memcpy with dst below src
  // becomes a host memmove (src/core/hotfunc/memory/NativeMemory.cpp).
  // Experimental.
  bool native_overlapping_copy = false;
  // [perf] faster_loading: seeds the SDK cvar of the same name (rexglue-sdk#8),
  // which speeds up the guest clock for short moments during loads
  // (src/core/fable_2_app.h). Experimental.
  bool faster_loading = false;
  // [perf] native_matrix: Matrix_Multiply4x4_8221ACC0 runs as host SSE
  // (src/core/hotfunc/render/Matrix_Multiply4x4_8221ACC0.cpp). Experimental.
  bool native_matrix = false;
  // [audio] output_channels: "auto", "stereo" or "surround" (SDK cvar
  // apu.force_stereo, apu.sdl.force_surround; docs/fix/prologue_dialogue_silent/). Anything else
  // keeps "auto".
  std::string output_channels = "auto";
};

// Load the config from `path`.
//   - File missing  -> writes the default template, then parses it (returns
//                      true).
//   - Parse failure -> logs the error, shows a dialog, falls back to the
//                      in-memory defaults (returns false).
// Unknown top-level sections log a warning; everything is otherwise ignored.
// Safe to call only after the SDK logging is initialized (Fable2App::OnConfigure).
bool Load(const std::filesystem::path& path);

// Parsed values (in-memory defaults until Load() succeeds).
const Values& Get();

// Change [photo_mode] gamepad_toggle in memory and in the file Load() read
// (only that line is rewritten; comments and the rest are kept).
// Rewrite one `key = value` line of fable2_config.toml in place (adding the
// line, or the section, when missing), keeping the rest of the file and its
// line endings. toml_value is written as given (quote strings yourself).
bool SaveSetting(std::string_view section, std::string_view key, std::string_view toml_value);
bool SavePhotoModeGamepadToggle(const std::string& combo);
// [patches] disable_msaa, written back when the F4 settings menu changes it.
bool SaveDisableMsaa(bool disable);
// [patches] hud_minimap, written back when Options > Game or the F4 settings menu changes it.
// Nothing is written for the value the file already has.
bool SaveHudMiniMap(const std::string& mode);
// [patches] hud_minimap_zoom_percent, written back when the F4 settings menu changes it.
bool SaveHudMiniMapZoom(int32_t percent);
// [input] invert_camera / invert_aim, written back when Options > Controls or the F4 settings
// menu changes them. Nothing is written for the value the file already has.
bool SaveInvertCamera(const std::string& axes);
bool SaveInvertAim(const std::string& axes);

// The default template written when the file is missing. Must match
// config/fable2_config.toml in the repo (staged next to the exe by the build).
const char* DefaultTemplate();

}  // namespace fable2::config
