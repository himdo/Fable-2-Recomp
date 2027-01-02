// fable_2 - ReXGlue Recompiled Project
//
// fable2_config.toml: the recomp's own user config (separate from the ReXGlue
// SDK cvar config fable_2.toml). Look for it next to the exe, create it with
// defaults if missing, parse it, and expose the values via Get().
//
// Growth model: add a member to Values (with its default), read it in Load()
// with one of the Read* helpers, and document the key in the template below.
// Missing keys -> built-in default. Wrong type -> warning + default. Unknown
// sections -> warning. A broken file -> error + dialog + defaults (the game
// still runs), so a hand edit can never wedge the launch.

#include "fable2_config.h"
#include "game_locales.h"

#include "../input/device_routing.h"  // ApplyDeviceOverrides (player1/2_device)
#include "../input/look_invert.h"     // the invert_camera / invert_aim values
#include "hud_minimap.h"              // the hud_minimap values

#include <algorithm>
#include <array>
#include <cctype>
#include <format>
#include <fstream>
#include <type_traits>
#include <iterator>
#include <string_view>

#include <rex/logging/log_category.h>
#include <rex/platform/process.h>

#include <toml++/toml.hpp>

namespace fable2::config {
namespace {

Values g_values;
std::filesystem::path g_path;  // file Load() read (for SavePhotoModeGamepadToggle)

// Kept in sync with config/fable2_config.toml (staged next to the exe by the
// build); this copy is what a first launch writes out.
const char kTemplate[] =
R"TOML_EOF(# =============================================================================
# fable2_config.toml - Fable 2 recomp user configuration
# =============================================================================
#
# Loaded by fable_2.exe on every launch: from the directory the exe lives in,
# or from the folder RecompLauncher passes as RECOMPLAUNCHER_DATA when it
# started the game (src/core/fable2_data_root.h). If the file is missing, the
# game recreates it at startup with these defaults (the embedded template in
# src/core/fable2_config.cpp must stay in sync with this file).
#
# - Human-readable TOML: # starts a comment, sections are [bracketed].
# - Missing keys are fine: the game falls back to its built-in defaults.
# - Unknown sections/keys are ignored (a warning is logged for unknown
#   sections), so the file can grow over time without breaking the game.
# - A syntax error does not stop the game: it is logged to logs/, a dialog
#   is shown, and the built-in defaults are used instead.
#
# NOTE: this is the recomp's own config. fable_2.toml (also next to the exe)
# is the ReXGlue SDK cvar config - a different file.
# =============================================================================

[general]
# Bumped when this file's format gains new required structure. The game
# tolerates any version it does not know about.
# Default: 1
config_version = 1

[input]
# Host keyboard/mouse -> guest gamepad map: "Key:Button,Key:Button,..." (one
# line; do not add spaces or newlines inside the string). Key = Windows
# virtual-key name (see README.md, Keyboard controls) or a mouse button
# (LMB/RMB/MMB, or XMB1/XMB2 for the side buttons); Button = A/B/X/Y, LB/RB,
# LT/RT, Up/Down/Left/Right, Pause, Select, L3/R3, StickUp/StickDown/
# StickLeft/StickRight. Empty string disables the keyboard gamepad.
# --keyboard_gamepad_map, REX_* environment variables and fable_2.toml still
# take priority over this value; the F3 console can change it live.
# Default: the built-in layout
#   LMB:X,RMB:Y,MMB:B,Shift:A,E:A,Q:LT,Tab:RB,R:RT,Z:LB,B:B,
#   W:StickUp,S:StickDown,A:StickLeft,D:StickRight,Escape:Pause,M:Select,
#   Up:Up,Down:Down,Left:Left,Right:Right
keyboard_gamepad_map = "LMB:X,RMB:Y,MMB:B,Shift:A,E:A,Q:LT,Tab:RB,R:RT,Z:LB,B:B,W:StickUp,S:StickDown,A:StickLeft,D:StickRight,Escape:Pause,M:Select,Up:Up,Down:Down,Left:Left,Right:Right"

# Player 2 keyboard -> guest gamepad map (co-op only): same format as
# keyboard_gamepad_map. Empty string disables keyboard control for player 2.
# The default is numpad-only on purpose: player 2 may be sharing one keyboard
# with player 1, whose map already uses WASD, the arrows and the letter keys,
# and one key in both maps would drive both players at once. The launcher's
# "Player 2 keyboard" panel flags any key the two maps share.
# NumpadEnter is Start -- the button player 2 presses to join the game.
# Default: the numpad layout below
keyboard_gamepad_map_p2 = "Numpad8:StickUp,Numpad5:StickDown,Numpad4:StickLeft,Numpad6:StickRight,Numpad0:A,Numpad1:B,Numpad2:X,Numpad3:Y,Numpad7:LB,Numpad9:RB,NumpadMinus:LT,NumpadPlus:RT,NumpadEnter:Pause,NumpadStar:Select"

# Device assignment for co-op: which device each player uses. "keyboard" uses
# that player's own map above (keyboard_gamepad_map for player 1,
# keyboard_gamepad_map_p2 for player 2), so "P1:keyboard,P2:keyboard" is a
# valid two-players-one-keyboard setup. "gamepad1"-"gamepad4" pick a physical
# pad by connection order ("gamepad1" = the first pad to connect).
# Example: player 1 on the first pad, player 2 on the keyboard
#   device_assignment = "P1:gamepad1,P2:keyboard"
# Only read when enable_coop is true.
# Default: "P1:keyboard,P2:gamepad1" (player 1 keyboard/mouse, player 2 first gamepad)
device_assignment = "P1:keyboard,P2:gamepad1"

# Each player's device on its own line: "keyboard" or "gamepad1"-"gamepad4".
# Whichever line this file has wins over that player's half of
# device_assignment above; a file without the line keeps device_assignment
# as it wrote it. This is how RecompLauncher sets one player without
# touching the other, since its settings rows write whole values and cannot
# build the "P1:x,P2:y" string.
# Default: "keyboard" and "gamepad1", which is what device_assignment says
player1_device = "keyboard"
player2_device = "gamepad1"

# Map mouse movement to the guest right stick (camera look): sweep to look,
# stop to stop. false disables mouse look entirely.
# Default: true
mouse_look = true

# Mouse-look sensitivity slider (1..4096; 256 = 1x). Shared by BOTH look modes:
# for the right-stick mapping it sets the stick units per pixel; for the direct
# mode it multiplies mouse_look_sens_x / mouse_look_sens_y.
# Larger = more sensitive. Default: 256
mouse_look_scale = 256

# Even mouse look: the stick reports the mouse's speed over one camera update
# (so no movement is lost between input checks), and the game's 30% stick
# deadzone and diagonal boost are undone (so slow movement turns the camera
# slowly instead of not at all, and diagonals aren't faster). The top turn
# speed is unchanged. false = the previous mapping, one input check at a time.
# Default: true
mouse_look_smoothing = true

# Length of that speed window in milliseconds. 0 = one camera update (67 ms,
# or 33 ms with high_tick_rate). Longer is smoother but adds delay.
# Default: 0
mouse_look_window_ms = 0

# Mouse-look diagnostics: write fable2_mouse.log next to the exe (every input
# poll, camera updates from `f2 mouse trace on`, and a per-second summary).
# For measuring mouse stutter; leave off for normal play. `f2 mouse diag on`
# turns it on without a restart.
# Default: false
mouse_look_diag = false

# Pub games (Keystone, Spinnerbox, Fortune's Tower): while a table is open the
# mouse points at the board instead of turning the camera. Hovering a Keystone
# space chooses it, the keys follow pubgame_key_map and the wheel raises or
# lowers the bet. false = the mouse stays the right stick and the keys follow
# keyboard_gamepad_map, as in the rest of the game.
# Default: true
pubgame_mouse_cursor = true

# The keys at a pub game table (with pubgame_mouse_cursor on), in the
# keyboard_gamepad_map format. Each key listed here replaces what that key does
# in keyboard_gamepad_map; every other key keeps its usual job. The default:
# left click places a bet (A), right click lowers it or goes back (B), E moves
# on to the inside bets (X), Q opens the bank (Y) and F shows the odds (LT).
# The prompts at the tables show these keys.
# Default: "LMB:A,RMB:B,E:X,Q:Y,F:LT"
pubgame_key_map = "LMB:A,RMB:B,E:X,Q:Y,F:LT"

# How the mouse turns the camera. "direct": the gameplay camera turns by a
# fixed angle per count of mouse movement, with no top speed and no coasting
# after the mouse stops (target lock, cutscenes and other cameras still get the
# mouse as the right stick). "stick": the mouse always drives the right stick,
# like a controller (see mouse_look_smoothing).
# Default: "direct"
mouse_look_mode = "direct"

# Direct mode: degrees of camera turn per count of mouse movement, sideways (x)
# and up/down (y). Multiplied by mouse_look_scale / 256 and by the in-game
# camera sensitivity. 0.06 is about 96 degrees per inch of hand movement on a
# 1600 DPI mouse; for the same feel, halve it at 3200 DPI and double it at 800.
# Up/down moves the camera height, which the game limits and slowly brings
# back to the middle, as it does with the stick.
# Default: 0.06
mouse_look_sens_x = 0.06
mouse_look_sens_y = 0.06

# Direct mode: true = moving the mouse up makes the camera look down.
# Default: false
mouse_look_invert_y = false

# Direct mode: share of the mouse movement held back at each camera update and
# delivered over the following ones (0 = none, up to 0.9). Smoother, but the
# camera then keeps turning briefly after the mouse stops.
# Default: 0.0
mouse_look_direct_smoothing = 0.0

# When the mouse moves the ranged aim reticle instead of the camera (WASD then
# stops moving it). "both": the aim button (any key bound to pad Y) is held
# and the game is aiming. "rmb": the aim button alone. "detect": the game
# aiming alone. "off": the mouse never moves the reticle. A real controller
# aims as before in every mode.
# Default: "both"
mouse_aim_mode = "both"

# How the mouse moves the reticle. "direct": the movement is added straight to
# the game's aim cursor, so the reticle moves exactly as far as the mouse, with
# no top speed, deadzone or smoothing. "stick": the mouse drives the left stick
# through the game's own stick handling (about a 30% deadzone and a top speed).
# Default: "direct"
mouse_aim_input = "direct"

# Direct aim: sideways reticle movement per count of mouse movement (the aim
# box is about -0.8..0.8). Up/down is this times the game's aspect ratio times
# mouse_aim_y_ratio, so both ways move at the same speed on screen at 1.
# Default: 0.0007 and 1.0
mouse_aim_sens = 0.0007
mouse_aim_y_ratio = 1.0

# Direct aim: true = moving the mouse up moves the reticle down.
# Default: false
mouse_aim_invert_y = false

# Stick aim (mouse_aim_input = "stick"): sensitivity while the mouse drives the
# left stick (1..4096; 256 = 1x, the same units as mouse_look_scale).
# Default: 256
mouse_aim_scale = 256

# Which way the camera and the ranged aim reticle go when the stick is pushed, for
# player 1. The game has one option for both, Invert Aim, and it flips up/down
# only. "game": follow that option as the hero's save has it. "off", "vertical",
# "horizontal" or "both": flip exactly that. Options > Controls in the game changes
# these two as well. Left/right isn't flipped while locked on to a target, where
# it picks the next one. First-person view follows invert_aim. The direct mouse
# modes have their own settings (mouse_look_invert_y, mouse_aim_invert_y).
# Default: "game"
invert_camera = "game"
invert_aim = "game"

# Enable co-op: player 1 and player 2 each get exactly the device
# device_assignment picked for them, instead of every controller driving
# player 1. false = the original single-player routing, and the rest of the
# co-op settings are inert.
# Default: false
enable_coop = false

# Keep player 2's device disconnected until a game is actually running, so a
# press on player 2's pad can never reach the front end -- which is what turns
# the main menu black. Player 2 connects within a quarter of a second of the
# world coming up and stays connected through menus, dialogue, loading screens
# and the co-op join screen, until the game returns to the main menu.
# false = player 2 is connected everywhere (the behaviour before this gate
# existed); only worth trying if the gate ever fails to notice gameplay, in
# which case please say so in a bug report.
# Default: true
coop_join_in_game_only = true

# Report player 2 as signed in to a profile while a game is running. This
# runtime hosts exactly one Xbox profile, so without this the game sees
# "nobody" behind player 2's controller: the co-op join screen can only offer
# to open the Xbox sign-in overlay, which does not exist here, and the game
# freezes waiting for it. true = player 2 shares player 1's profile, which is
# also what the screen's "use player 1's heroes" option does. Never applied in
# the main menu. false = the pre-fix behaviour (no profile for player 2); the
# freeze itself stays fixed either way.
# Default: true
coop_player2_profile = true

# Direct mouse-to-camera look: apply mouse movement straight to the active
# camera's orientation (desktop-FPS style, no stick rate cap) instead of
# writing it into the pad's right stick. false = legacy right-stick mapping.
# EXPERIMENTAL (default false; may feel wrong in some scenes).
direct_mouse_look = false

# Fallback for direct_mouse_look. true (default) = use the OLD re-implemented
# 2-axis external orbit (eye rotated around a low-passed hero pivot + look-at
# quaternion, independent yaw); a working hand-rolled orbit. false = offset the
# game's target orbit angle (cam+68) and let the native easing drive the camera
# (the intended 1:1 path, still being tuned -- see plans/plan-direct-mouse-1to1.md).
mouse_look_legacy_orbit = true

# Camera-look sensitivity: radians of camera rotation per host mouse pixel
# (signed; make it negative to flip the axis direction).
mouse_look_yaw_sens = -0.0022
mouse_look_pitch_sens = -0.0022
# Native look-orbit angle limits, in the game's own orbit-angle scale (the
# target angle at camera+68 that the right-stick look integrates and clamps).
# A full-range stick test shows the native orbit clamps this angle to
# [floor, ceil]: floor = camera low / looking up, ceil = camera high / looking
# down. The mouse adds its pitch on top of the native angle and is clamped so
# the TOTAL (native + mouse) stays within [floor, ceil] — so the mouse and the
# stick share one orbit and one set of bounds (no compounding past the limits).
mouse_look_pitch_floor = 1.458
mouse_look_pitch_ceil = 4.067
# Camera local axis each look direction rotates around (0=X, 1=Y, 2=Z). The
# camera looks along its local Y, so a correct orbit turns around the local up
# (Z) and pitches around the local right (X). Negate the matching *_sens to
# flip a look direction.
mouse_look_yaw_axis = 2
mouse_look_pitch_axis = 0
# 1:1 native right-stick injection: RightStickLookProcess_832BB018 adds the
# per-frame mouse Y delta (scaled by this factor, in stick u16 units per host
# mouse pixel) to the right-stick Y u16 so the native orbit pipeline runs with
# combined stick + mouse input (identical bounds to the stick). The stick is an
# int16 centered at 0 with full deflection ~32768, so 512 px = a full
# deflection at the default 64. Negative flips the direction.
mouse_look_stick_scale = 64
# 1:1 native right-stick injection. true = the RightStickLookProcess_832BB018
# hotfunc override adds the mouse Y delta to the right-stick Y u16 so the game's
# OWN orbit/easing/clamp runs with combined stick + mouse input (identical
# bounds to the stick). The legacy direct-mouse hook then only resets the delta
# (no orbit). false = the legacy direct-mouse hook's orbit runs (external or
# native target offset, per mouse_look_legacy_orbit).
mouse_look_native_inject = false
# Log the rest (pre-injection) and injected right-stick-Y u16 (capped) to
# calibrate mouse_look_stick_scale. Off by default.
mouse_look_stick_diag = false

# Active-camera (CECCamera) field offsets (bytes from the camera object). The
# look-orbit is reproduced by rotating BOTH the orientation quaternions AND the
# world-space eye position around the hero, exactly like the game's own
# right-stick look. The rotation-state quaternions (target +160, current +176,
# x,y,z,w) keep the camera facing the hero; the eye position (+144) is the
# world-space camera position that physically sweeps around the hero. The hero
# pivot is eye + forward * camera_distance (forward = camera local +Y). Verify
# with mouse_look_camera_diag and adjust if a look axis or radius is off (no
# rebuild needed).
camera_rot_tgt_off = 160
camera_rot_cur_off = 176
camera_eye_off = 144
# "Is this the hero-orbit camera?" flag. The hook only orbits the hero (player)
# camera (flag 1.0) and skips cinematic/cutscene cameras (flag 0.0), so
# cutscenes and scripted shots play normally instead of being hijacked.
camera_hero_flag_off = 108
# Distance from the hero to the camera eye (= orbit radius). The native stick
# orbit's horizontal radius is ~3.1; tune so the mouse orbit matches.
camera_distance = 3.1

# Log the active camera's orientation fields once, the first frame the mouse
# moves, to confirm the offsets above. Default: false
mouse_look_camera_diag = false

# Dump EVERY 4-byte field of the active camera object (offset 0..260) plus the
# orientation quaternions, once per frame (capped), to the [ml-dump] log. Used
# to find which fields the game's own right-stick look changes. Default: false
mouse_look_camera_dump = false

[patches]
# Toggles for the recomp-level (mid-asm hook) patches, consulted at runtime
# by the hook bodies (src/core/fable2_hooks.cpp) - no rebuild needed.
# Unlock Website Items (mid-asm hooks fable2_hook_website_g1/g1b/grantnew;
# Xenia "Unlock Website Items" by Guy): forces the website-registration gates
# AND the grant-method result in the Guild-chest item getter so the website
# items are granted at save load. false = locked (original).
# Default: true
unlock_website = true

# Unlock Collectors Edition Content (mid-asm hooks fable2_hook_ce_g1/g1b/
# grantavail; Xenia "Unlock Collectors Edition Content" by Guy): forces the
# CE-registration gates AND the grant-method result in the CE-content getter so
# the CE items are granted at save load. false = locked (original).
# Default: true
unlock_ce = true

# Skip Intro Videos (mid-asm hook fable2_hook_skip_intro_videos; just-harry's
# "Skip intro videos" patch from his Unofficial Xenia femtofork): skips the
# Microsoft and Lionhead logo videos at boot. false = videos play (original).
# Default: false
skip_intro_videos = false

# High Tick Rate (Xenia patch by Guy, plus mid-asm hook
# fable2_hook_high_tick_rate_skip_store): doubles the game's LF tick from
# 15 Hz to 30 Hz. Vastly improves in-game UI framerate and input delay.
# Use together with higher_hf_tick_rate. false = original 15 Hz.
# Default: false
high_tick_rate = false

# Higher HF Tick Rate (Xenia patch by Ultra, plus mid-asm hook
# fable2_hook_high_hf_tick_rate_skip_store): doubles the HF tick from 30 Hz to
# 60 Hz. The game expects HF to run at twice LF; with high_tick_rate alone
# both run at 30 Hz and cloth physics misbehaves. Turn this on whenever
# high_tick_rate is on. Requires high_tick_rate: ignored when that is false.
# false = original 30 Hz.
# Default: false
higher_hf_tick_rate = false

# GUI every HF tick: subtitles and HUD text update on every HF tick instead
# of every LF tick (15 Hz in the original), so at 30 Hz, or 60 Hz with
# higher_hf_tick_rate. Their timers already use real time, so speed is
# unchanged. The log shows "[gui-every-hf-tick]".
# false = text updates on LF ticks only (original).
# Default: true
gui_every_hf_tick = true
# Interpolation (smoothing): cloth follows the body as it is drawn. The bodies
# that push cloth around are blended between the last two animation poses at
# the moment being drawn, the way the game already draws characters, instead
# of jumping on every LF tick. Capes and coats also move with the body as drawn
# instead of being jolted on every tick. The log shows "[interpolation]".
# false = cloth colliders update on LF ticks only, and cloth is jolted on every
# tick (original).
# Default: true
interpolation = true

# Disable Motion Blur (mid-asm hook fable2_hook_disable_motion_blur): the
# camera's full-screen motion blur amount (what scripts set via Camera.SetBlur)
# is zeroed on its way to the renderer each frame. The camera's own value is
# untouched. The log shows "[motion-blur] game requested ..." the first time
# the game asks for blur. false = blur as in the original game.
# Default: false
disable_motion_blur = false

# Disable MSAA (override of InitRenderSettings_8238DE58, the render settings
# setup): the game sets up its main render targets with 2x multisample
# anti-aliasing (mode 2 at +156, next to the 1120x720 render size). This sets
# mode 1, as the Xenia "Disable MSAA" patch for this executable does
# (li r9,2 -> li r9,1 at 0x8238DF3C). Much less GPU work on the emulated EDRAM;
# edges are jaggier. Takes effect at start-up. Also in the F4 settings menu
# (Patches). false = original 2x MSAA.
# Default: false
disable_msaa = false

# HUD Mini-Map: shows the pause menu's round region map at the bottom right of
# the screen while you play, with your hero, your dog and the quest markers.
# Also in the game, under Options > Game.
#   "off"       only in the pause menu, as in the original game
#   "standard"  the whole region
#   "zoom"      enlarged, and it moves with your hero in the middle
# Default: "off"
hud_minimap = "off"

# HUD Mini-Map Zoom: how much larger "zoom" above draws the map than "standard",
# in percent, from 1 to 200. 100 = twice as large, 200 = three times.
# Default: 130
hud_minimap_zoom_percent = 130

# Map Icons: one switch for each icon this project adds to the maps. false = that
# icon isn't shown, and nobody gets another one instead. Restart to apply.
# On the mini-map only:
#   map_icon_enemies       enemies near you (red orb)
#   map_icon_people        friendly people near you (pale orb)
#   map_icon_fighters      friendly fighters near you, such as guards (green orb)
#   map_icon_heroes        Hammer, Garth, Reaver and Theresa (green orb, gold rim)
#   map_icon_sellers       carriage drivers, town criers, travelling traders (coin)
# On the mini-map and the pause menu's map, with its legend:
#   map_icon_locked_doors  a demon door that is still locked (orange-red square)
#   map_icon_open_doors    a demon door that is open (green square)
#   map_icon_family        your spouses and children (yellow arrowhead)
# Default: true for all
map_icon_enemies = true
map_icon_people = true
map_icon_fighters = true
map_icon_heroes = true
map_icon_sellers = true
map_icon_locked_doors = true
map_icon_open_doors = true
map_icon_family = true

# Realtime Texture Morphing (mid-asm hook fable2_hook_realtime_texture_morphing):
# the hero's and dog's morphed skin textures are rendered straight into their
# final texture on the GPU (the game's own RealTimeTextureMorphing mode)
# instead of being read back to the CPU and DXT-compressed. This fixes the
# black hero/dog without hero_dog_texture_readback. The textures are stored
# uncompressed, so they use a few MB more memory. See
# plans/hero-dog-realtime-texture-morphing.md. false = original baked mode.
# Default: true
realtime_texture_morphing = true

# Force a CPU readback of the render-to-texture resolve that regenerates the
# hero/dog face+skin texture, so the character does not render black on a
# split-memory host (see plans/hero-dog-texture-readback.md). Approach + the
# guest base 0x12704000 come from just-harry's Unofficial Xenia femtofork for
# Fable II. Seeds the SDK cvar readback_resolve_force_addresses; readback then
# happens only for that resolve, not every frame. Superseded by
# realtime_texture_morphing; only needed (and only effective) with that off.
# false = original black bug.
# Default: false
hero_dog_texture_readback = false

# Dog Fur Depth Bias: the dog's fur is drawn as 15 thin layers over its body
# that rely on exact depth ties in the Xbox 360's 24-bit depth buffer. The PC's
# 32-bit depth breaks those ties at random, which shows as flickering, blocky
# patches on the dog (worse at higher internal resolutions). This gives the fur
# draws (pixel shader 014F8A02DB7B19CA) a small depth bias so the ties pass as
# on the console. Seeds the SDK cvars depth_bias_shader(_units).
# false = no bias (flickering patches).
# Default: true
dog_fur_depth_bias = true

# Shadow Receiver Stability: sun shadow edges can slide along walls and roofs
# while the camera moves. The game builds the matrix that maps each screen
# pixel to its spot in the shadow map with a slightly inconsistent camera
# forward direction; this rebuilds that one term from the camera's other two
# axes, separately for the near and the far shadow map. No effect on cost.
# Some motion of distant shadow edges remains (the game's coarse far filter).
# false = the game's own matrix.
# Default: true
shadow_near_receiver_uv = true
shadow_far_receiver_uv = true

# Smooth flickering lights using real time. Each light eases between targets
# spaced 2 to 3 seconds apart. Halves brightness and radius variation without
# slowing flame particles. Applies to all lights using this modulation path.
# Default: false
smooth_light_flicker = false

# Shadow Fine Grain: the sun shadow is softened by a 12-sample pattern that a
# small noise texture rotates from pixel to pixel. The game picks the rotation
# per console pixel, so at a resolution_scale above 1 one rotation covers
# several screen pixels (3x3 at scale 3) and shadow edges look blotchy. This
# picks it per screen pixel instead (shadow pass 0F99810F072BF0FC, constants
# c47.zw times the resolution scale), which turns the grain into a smooth soft
# edge; at scale 1 nothing changes. Seeds the SDK cvar
# pixel_shader_constant_overrides. false = grain at console-pixel size.
# Default: true
shadow_fine_grain = true

# Shadow Filter Radius: how far that softening reaches for nearby shadows
# (characters, the ground near the camera), as a factor of the game's own
# radius (c77.x of the same pass). Lower is sharper: 0.75 is sharper but still
# soft; below about 0.5 edges can turn jagged and flat surfaces can show dark
# stripes. Distant shadows use a separate fixed filter and don't change.
# Range: above 0 up to 4. 1.0 = the game's radius.
# Default: 1.0
shadow_filter_radius = 1.0

# Sun Shadow Bias: how far the sun shadow maps push each shadow caster away
# from the surfaces it shades, for the near map (up to about 20 m) and the far
# map (beyond that, to about 45 m). The constant part is a fixed depth distance;
# the slope part adds more on surfaces at an angle to the sun. Less bias keeps
# more contact shadow (under eaves, railings and fence posts), but too little
# shows as shadow acne: speckle that crawls over lit ground. Each value can be
# set on its own. The best values depend on the renderer's depth offset mode:
# these defaults were tuned with the SDK cvar
# depth_float24_absolute_polygon_offset on. With it off (the default host
# render target path), shadow_near_constant_bias = 0.002 with the game's other
# values stops the midday road flicker.
# The game's own values: 0.001, 0.005, 2, 5 (in the order below).
# Default: 0.0005, 0.0005, 1.5, 4.0
shadow_near_constant_bias = 0.0005
shadow_far_constant_bias = 0.0005
shadow_near_slope_bias = 1.5
shadow_far_slope_bias = 4.0

# Terrain Tessellation on CPU (SDK cvar terrain_tess_cpu): compute the terrain's
# tessellation factors on the CPU so the game does not wait every frame for the
# GPU to read them back. The draw still runs on the GPU.
# false = wait for the GPU, as original.
# Default: true
terrain_tess_cpu = true

# Skinning on CPU (SDK cvar skinning_cpu): compute the vertices the game skins
# with memexport shader F6C546D6C2645541 on the CPU, which removes another wait
# for the GPU every frame. The draw still runs on the GPU.
# false = wait for the GPU, as original.
# Default: true
skinning_cpu = true

# Faster Render Targets (SDK cvars execute_unclipped_draw_vs_on_cpu and
# skip_overwritten_depth_transfers): works out how far full-screen draws really reach
# and skips copying depth that a clear is about to overwrite. Most of the gain is
# at higher internal resolutions: 33 to about 57 FPS at 2x in a busy town. Also
# removes the purple bar at the bottom of the screen.
# false = as the SDK defaults.
# Default: true
faster_render_targets = true

# GPU Frame Sync (SDK cvar gpu_sync_at_frame_start): at the start of each frame,
# wait until the GPU has finished the previous one. Fixes flicker (blue distant
# trees, the dog's texture, sun lighting) when the GPU falls behind, mostly at
# higher internal resolutions. Costs a few FPS where the GPU is the limit.
# false = let the GPU run up to three frames behind.
# Default: true
gpu_frame_sync = true

# Hardcore Saving (docs/feature/difficulty_settings/): where the Hardcore card's saving
# switch starts on the New Game difficulty cards (Y changes it there). With it on, a
# Hardcore hero saves on quit only: the pause Save box keeps only Save and Quit, the
# leave-area reload box is gone, and closing the window saves and quits first. It is
# chosen once per hero and kept in the save; this key only changes new heroes.
# false = the switch starts off (Hardcore saves as in the original).
# Default: false
hardcore_saving = false

[perf]
# NtYieldExecution batching for the hot-function overrides (see
# src/core/hotfunc/hotfunc_yield.h): every Nth guest yield does the real
# SwitchToThread; the others take a full memory fence. The work-loop yield
# was the single biggest cost in the 475 render chain; on multi-core hosts
# the yield is only a politeness hint, so batch it. 1 = original (yield
# every call); 0 = never yield; larger = fewer context switches.
# Default: 1
hotfunc_yield_every = 1

# Inline world Lua string dispatch on table reads.
# Experimental. Read at startup. Default is false.
native_string_dispatch = false

# Refresh GPU Memory Each Frame (SDK cvar clear_memory_page_state): at the end of
# every frame the SDK forgets which guest memory it has already copied to the
# GPU, so everything the next frame uses is copied again. It is a safety net for
# CPU writes the page protection cannot see. With it off, 2x went from 34 to 38
# FPS indoors with nothing missing on screen in testing.
# false = trust the write tracking. Default: false
refresh_gpu_memory_each_frame = false

# Batch constant packet writes to the GPU command ring.
# Experimental. Read at startup. Default is false.
native_constant_packets = false

# Idle yield sleep, in microseconds. Some guest threads wait for each other
# by calling NtYieldExecution in a tight loop, which pins a CPU core at 100%
# even when the game is idle (menus, loading, videos). When a thread yields
# back to back with no work in between, it sleeps this long per yield
# instead. The game's frame limiter, which busy-waits for the rest of every
# frame, sleeps the same amount between polls. 0 = never sleep (original
# behaviour). -1 = the platform default: 0 (off) on Windows, 100 elsewhere.
# On Windows (10 version 1803 and later) the sleep uses a high-resolution
# timer whose shortest sleep is about 500 microseconds, so smaller values
# behave like 500 there and the frame limiter can wake up to ~0.5 ms late;
# that is why it is off by default on Windows. On older Windows it has no
# effect.
# Default: -1
idle_yield_sleep_us = -1

# Prefer Performance Cores (Windows): on a CPU with performance and efficiency
# cores (Intel 12th gen and later), run the game only on the performance cores.
# Windows 10 has no Thread Director, so the game's main or render thread can
# land on an efficiency core and miss frames; on an i5-13600K that showed up as
# hitches on the title screen and in busy areas. Read at start-up. Does nothing
# on a CPU whose cores are all of one kind, or on Linux.
# false = let Windows place the threads (original behaviour). Default: false
prefer_performance_cores = false

# Pack animation transforms four components at a time.
# Experimental. Read at startup. Default is false.
native_pose_pack = false

# Preload Game Data: read every file in the game's data folder once at start-up,
# so Windows keeps it in its file cache and later loads (new areas, streaming)
# come from RAM instead of the disk. Helps most when the game is on a hard disk
# or a USB drive, where a slow read shows up as a hitch. Needs enough free RAM
# for the data (about 6.6 GB); when memory is short, Windows simply drops the
# cached files again. Pressing Play in the launcher reads the data first, with
# a progress bar, and then starts the game; starting fable_2.exe directly reads
# it in the background at a very low disk priority instead.
# false = read files only when the game asks for them (original behaviour).
# Default: false
preload_game_data = false

# Menu Layout Cache: on a window that is not 16:9, the menus (main menu, pause
# menu, shops, inventory books) are moved to the window's edges by a small
# script that runs in every menu screen on every update. With this on, that
# script remembers which parts it moves instead of searching each screen's
# element tree again on every update, and at 16:9, where nothing needs to
# move, it stops after the first update. It also stops the UI layout log (the
# [ui-layout] lines in the game log), which is otherwise always on:
# fit_window_ui_log (the console's `ws log on`) still turns that log on, and
# the cache is skipped while the log is on.
# Experimental.
# false = search every update (original behaviour). Default: false
menu_layout_cache = false

# Session Log (docs/feature/performance_settings/): while you play, write how
# the game ran to perf/sessions/<date-time>/ in the data folder: every frame's
# time, what it waited for, and the settings used, so the launcher can show
# your sessions and compare them. Turns on the SDK's frame recorder (cvar
# frame_recorder, level 1) while the game runs, which costs little (measured
# at about 1 to 2 percent while moving). false = no log, recorder left off.
# Default: true
session_log = true

# Sessions to keep: the oldest are deleted when a new one starts (and when the
# log folder passes 500 MB). A session the launcher pinned is always kept.
# Default: 50
session_keep = 50

# Native Refcount (experimental): two of the hottest reference-count functions,
# DestructRefCounted_82214F08 and CopyAssign_RefCounted_821F0108, leave out the
# game's interrupt switching around each atomic update. Same result; it only
# saves a few steps. Not yet tested in game, so it is off by default
# (docs/feature/native_memory_refcount/). Read at start-up.
# false = the recompiled code (original behaviour). Default: false
native_refcount = false

# Native Overlapping Copy (experimental): a memcpy whose source and destination
# overlap, with the destination below the source, is done as one host memmove
# instead of the recompiled byte and word loops. Not yet checked against the
# recompiled copy loop or tested in game, so it is off by default
# (docs/feature/native_memory_refcount/). Read at start-up.
# false = the recompiled code (original behaviour). Default: false
native_overlapping_copy = false

# Faster Loading (experimental; SDK cvar faster_loading, rexglue-sdk#8): while a
# load is running, the guest clock runs faster for short moments (while the
# game only waits on its own timers, or while no frame is presented), so the
# game's timed waits end sooner. The SDK measured about 4-6 s saved on a 22 s
# Continue load. Game time jumps forward a few seconds in total during a load,
# so anything timed in game time can briefly run fast. Off by default
# (docs/feature/faster_loading_option/). Read at start-up; a faster_loading
# line in fable_2.toml or --faster_loading on the command line wins.
# false = normal loads. Default: false
faster_loading = false

# Native Matrix (experimental): Matrix_Multiply4x4_8221ACC0, a 4x4 matrix
# product with 84 callers (effects and other drawing code), runs as a handful
# of host SSE instructions instead of the recompiled dot-product sequence. The
# result and every register it leaves behind are the same; when a result is
# infinite or NaN it runs the recompiled code instead. Not yet compared with
# the recompiled body or tested in game, so it is off by default
# (docs/feature/native_matrix/). Read at start-up.
# false = the recompiled code (original behaviour). Default: false
native_matrix = false

[audio]
# Audio Output (SDK cvars apu.force_stereo and apu.sdl.force_surround): the game always mixes 5.1
# surround. "auto" folds it to stereo when the sound device reports 2 channels
# or fewer, and sends 5.1 otherwise. "stereo" always folds it to stereo, which
# keeps the centre and rear channels in the left and right ears. Use it when
# voices or sounds behind the camera go missing on a device that reports
# surround but only plays front left and right: a "7.1" gaming headset with
# its virtual surround off, or a TV or monitor's own speakers over HDMI (#263,
# docs/fix/prologue_dialogue_silent/). "surround" always sends 5.1. Read at
# start-up.
# Default: "auto"
output_channels = "auto"

[photo_mode]
# Photo mode: freeze the world, fly a free camera and take screenshots, with a
# settings panel for field of view, roll, depth of field, vignette, colour
# grading and time of day. Toggle it in game with toggle_key, or with the
# controller shortcut in gamepad_toggle (the Guide button by default).
# false = photo mode is off and its keys do nothing.
# Default: true
enabled = true

# Keyboard key that turns photo mode on and off (a Windows key name, e.g. F6,
# F7, P). Escape also leaves photo mode.
# Default: "F6"
toggle_key = "F6"

# Keyboard key that saves a screenshot while photo mode is on.
# Default: "F12"
screenshot_key = "F12"

# Controller shortcut that enters and leaves photo mode: button names joined
# with "+" (Guide, A, B, X, Y, LB, RB, Start, Back, L3, R3, Up, Down, Left,
# Right), e.g. "Guide", "L3 + R3" or "Back + Start"; "Off" for none. It can
# also be changed in photo mode (Capture > Controller Shortcut).
# Default: "Guide"
gamepad_toggle = "Guide"

# Free-camera flying speed in metres per second (Shift = 4x, Ctrl = 1/4x).
# The panel can change it live.
# Default: 4.0
move_speed = 4.0

# Look speed for the mouse (hold the right mouse button and drag), in radians
# per mouse pixel.
# Default: 0.0025
mouse_sensitivity = 0.0025

# How far (metres) the free camera may fly from where photo mode started.
# 0 = no limit.
# Default: 0.0
max_distance = 0.0

# Folder for screenshots, relative to fable_2.exe (or an absolute path). Files
# are named Fable2_YYYYMMDD_HHMMSS.png.
# Default: "screenshots"
screenshot_folder = "screenshots"
)TOML_EOF";

std::string_view TypeName(toml::node_type t) {
  return toml::impl::node_type_friendly_names[static_cast<std::size_t>(t)];
}

// Read a typed key from a section. Missing key -> default (silent); the key
// exists but is the wrong kind -> warning + default.
template <typename T>
T Read(const toml::table& section, std::string_view section_name,
       std::string_view key, std::string_view type_name, T default_value) {
  const toml::path key_path{key};
  const auto view = section[key_path];
  if (!view) return default_value;
  if constexpr (std::is_same_v<T, double>) {
    // Accept whole numbers too: camera_distance = 3 is a valid TOML integer.
    if (auto v = view.value<double>()) return *v;
  } else if (auto v = view.value_exact<T>()) {
    return static_cast<T>(*v);
  }
  REXSYS_WARN(
      "[fable2-config] [{}] {}: expected {}, got {}; using built-in default",
      section_name, key, type_name, TypeName(view.type()));
  return default_value;
}

}  // namespace

bool Load(const std::filesystem::path& path) {
  if (!std::filesystem::exists(path)) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) {
      REXSYS_ERROR("[fable2-config] could not create {}", path.string());
      return false;
    }
    out << kTemplate;
    REXSYS_INFO("[fable2-config] {} not found; created with defaults",
                path.string());
  }

  // toml++ (v3, exceptions on) returns the table directly and throws a
  // toml::parse_error on a broken file.
  toml::table root;
  try {
    root = toml::parse_file(path.native());
  } catch (const toml::parse_error& err) {
    REXSYS_ERROR("[fable2-config] {} failed to parse at line {}, column {}: {}",
                 path.string(), err.source().begin.line, err.source().begin.column,
                 err.description());
    const std::string msg = fable2::menu::ResolveGameTextF(
        "Game_ErrorDialog_ConfigParseFailed", fable2::menu::LastGuestLocale(),
        {err.description(), path.string()});
    rex::ShowMessageBox(rex::MessageType::kError, msg);
    return false;
  }

  // Warn about unknown top-level sections (usually a typo or a file written
  // for a newer build).
  static constexpr std::array<std::string_view, 6> kKnownSections = {
      "general", "input", "patches", "perf", "audio", "photo_mode"};
  for (const auto& [key, value] : root) {
    const bool known =
        std::ranges::find(kKnownSections, key.str()) != kKnownSections.end();
    if (!known && value.is_table())
      REXSYS_WARN("[fable2-config] unknown section [{}] ignored", key.str());
  }

  Values values;
  const toml::path general_path{"general"};
  const auto general = root[general_path];
  if (general.is_table()) {
    values.config_version = static_cast<int32_t>(
        Read<int64_t>(*general.as_table(), "general", "config_version",
                      "integer", 1));
  }
  const toml::path input_path{"input"};
  const auto input = root[input_path];
  if (input.is_table()) {
    const toml::table& input_table = *input.as_table();
    values.keyboard_gamepad_map = Read<std::string>(
        input_table, "input", "keyboard_gamepad_map", "string",
        std::string{kDefaultKeyboardGamepadMap});
    values.keyboard_gamepad_map_p2 = Read<std::string>(
        input_table, "input", "keyboard_gamepad_map_p2", "string",
        values.keyboard_gamepad_map_p2);
    values.device_assignment = Read<std::string>(
        input_table, "input", "device_assignment", "string",
        values.device_assignment);
    // Each player's device on its own line, which RecompLauncher's settings
    // page writes (one row per player). A line the file has replaces that
    // player's half of device_assignment above; a file without the lines keeps
    // device_assignment as it wrote it, so a hand edit made before these keys
    // existed still means what it says.
    std::string player1_device = Read<std::string>(
        input_table, "input", "player1_device", "string", values.player1_device);
    std::string player2_device = Read<std::string>(
        input_table, "input", "player2_device", "string", values.player2_device);
    values.player1_device = input_table.contains("player1_device") ? player1_device : std::string{};
    values.player2_device = input_table.contains("player2_device") ? player2_device : std::string{};
    values.device_assignment = fable2::ApplyDeviceOverrides(
        values.device_assignment, values.player1_device, values.player2_device);
    // Defaults come from Values itself (single source of truth).
    values.mouse_look =
        Read<bool>(input_table, "input", "mouse_look", "boolean",
                   values.mouse_look);
    values.mouse_look_scale = static_cast<int32_t>(Read<int64_t>(
        input_table, "input", "mouse_look_scale", "integer",
        values.mouse_look_scale));
    values.mouse_look_smoothing =
        Read<bool>(input_table, "input", "mouse_look_smoothing", "boolean",
                   values.mouse_look_smoothing);
    values.mouse_look_window_ms = static_cast<int32_t>(Read<int64_t>(
        input_table, "input", "mouse_look_window_ms", "integer",
        values.mouse_look_window_ms));
    values.mouse_look_diag =
        Read<bool>(input_table, "input", "mouse_look_diag", "boolean",
                   values.mouse_look_diag);
    values.pubgame_mouse_cursor =
        Read<bool>(input_table, "input", "pubgame_mouse_cursor", "boolean",
                   values.pubgame_mouse_cursor);
    values.pubgame_key_map = Read<std::string>(input_table, "input", "pubgame_key_map", "string",
                                               values.pubgame_key_map);
    {
      std::string mode = Read<std::string>(input_table, "input", "mouse_look_mode", "string",
                                           values.mouse_look_mode);
      for (auto& c : mode) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
      if (mode == "direct" || mode == "stick") values.mouse_look_mode = mode;
    }
    values.mouse_look_sens_x = Read<double>(input_table, "input", "mouse_look_sens_x", "number",
                                            values.mouse_look_sens_x);
    values.mouse_look_sens_y = Read<double>(input_table, "input", "mouse_look_sens_y", "number",
                                            values.mouse_look_sens_y);
    values.mouse_look_invert_y = Read<bool>(input_table, "input", "mouse_look_invert_y", "boolean",
                                            values.mouse_look_invert_y);
    values.mouse_look_direct_smoothing =
        Read<double>(input_table, "input", "mouse_look_direct_smoothing", "number",
                     values.mouse_look_direct_smoothing);
    {
      std::string mode = Read<std::string>(input_table, "input", "mouse_aim_mode", "string",
                                           values.mouse_aim_mode);
      for (auto& c : mode) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
      if (mode == "off" || mode == "rmb" || mode == "detect" || mode == "both") {
        values.mouse_aim_mode = mode;
      }
    }
    {
      std::string input = Read<std::string>(input_table, "input", "mouse_aim_input", "string",
                                            values.mouse_aim_input);
      for (auto& c : input) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
      if (input == "direct" || input == "stick") values.mouse_aim_input = input;
    }
    values.mouse_aim_sens = Read<double>(input_table, "input", "mouse_aim_sens", "number",
                                         values.mouse_aim_sens);
    values.mouse_aim_y_ratio = Read<double>(input_table, "input", "mouse_aim_y_ratio", "number",
                                            values.mouse_aim_y_ratio);
    values.mouse_aim_invert_y = Read<bool>(input_table, "input", "mouse_aim_invert_y", "boolean",
                                           values.mouse_aim_invert_y);
    values.mouse_aim_scale = static_cast<int32_t>(Read<int64_t>(
        input_table, "input", "mouse_aim_scale", "integer", values.mouse_aim_scale));
    {
      std::string axes = Read<std::string>(input_table, "input", "invert_camera", "string",
                                           values.invert_camera);
      if (const auto parsed = lookinvert::Parse(axes)) values.invert_camera = lookinvert::Name(*parsed);
    }
    {
      std::string axes = Read<std::string>(input_table, "input", "invert_aim", "string",
                                           values.invert_aim);
      if (const auto parsed = lookinvert::Parse(axes)) values.invert_aim = lookinvert::Name(*parsed);
    }
    values.enable_coop = Read<bool>(input_table, "input", "enable_coop", "boolean",
                                    values.enable_coop);
    values.coop_join_in_game_only =
        Read<bool>(input_table, "input", "coop_join_in_game_only", "boolean",
                   values.coop_join_in_game_only);
    values.coop_player2_profile =
        Read<bool>(input_table, "input", "coop_player2_profile", "boolean",
                   values.coop_player2_profile);
    values.direct_mouse_look =
        Read<bool>(input_table, "input", "direct_mouse_look", "boolean",
                   values.direct_mouse_look);
    values.mouse_look_legacy_orbit =
        Read<bool>(input_table, "input", "mouse_look_legacy_orbit", "boolean",
                   values.mouse_look_legacy_orbit);
    values.mouse_look_yaw_sens = static_cast<float>(
        Read<double>(input_table, "input", "mouse_look_yaw_sens", "number",
                     values.mouse_look_yaw_sens));
    values.mouse_look_pitch_sens = static_cast<float>(
        Read<double>(input_table, "input", "mouse_look_pitch_sens", "number",
                     values.mouse_look_pitch_sens));
    values.mouse_look_pitch_floor = static_cast<float>(
        Read<double>(input_table, "input", "mouse_look_pitch_floor", "number",
                     values.mouse_look_pitch_floor));
    values.mouse_look_pitch_ceil = static_cast<float>(
        Read<double>(input_table, "input", "mouse_look_pitch_ceil", "number",
                     values.mouse_look_pitch_ceil));
    values.mouse_look_yaw_axis = static_cast<int32_t>(Read<int64_t>(
        input_table, "input", "mouse_look_yaw_axis", "integer",
        values.mouse_look_yaw_axis));
    values.mouse_look_pitch_axis = static_cast<int32_t>(Read<int64_t>(
        input_table, "input", "mouse_look_pitch_axis", "integer",
        values.mouse_look_pitch_axis));
    values.mouse_look_stick_scale = static_cast<int32_t>(Read<int64_t>(
        input_table, "input", "mouse_look_stick_scale", "integer",
        values.mouse_look_stick_scale));
    values.mouse_look_stick_diag = static_cast<bool>(
        Read<bool>(input_table, "input", "mouse_look_stick_diag", "boolean",
                   values.mouse_look_stick_diag));
    values.mouse_look_native_inject = static_cast<bool>(
        Read<bool>(input_table, "input", "mouse_look_native_inject", "boolean",
                   values.mouse_look_native_inject));
    values.camera_rot_tgt_off = static_cast<int32_t>(Read<int64_t>(
        input_table, "input", "camera_rot_tgt_off", "integer",
        values.camera_rot_tgt_off));
    values.camera_rot_cur_off = static_cast<int32_t>(Read<int64_t>(
        input_table, "input", "camera_rot_cur_off", "integer",
        values.camera_rot_cur_off));
    values.camera_eye_off = static_cast<int32_t>(Read<int64_t>(
        input_table, "input", "camera_eye_off", "integer",
        values.camera_eye_off));
    values.camera_hero_flag_off = static_cast<int32_t>(Read<int64_t>(
        input_table, "input", "camera_hero_flag_off", "integer",
        values.camera_hero_flag_off));
    values.camera_distance = static_cast<float>(Read<double>(
        input_table, "input", "camera_distance", "number",
        values.camera_distance));
    values.mouse_look_camera_diag =
        Read<bool>(input_table, "input", "mouse_look_camera_diag", "boolean",
                   values.mouse_look_camera_diag);
    values.mouse_look_camera_dump =
        Read<bool>(input_table, "input", "mouse_look_camera_dump", "boolean",
                   values.mouse_look_camera_dump);
  }
  const toml::path patches_path{"patches"};
  const auto patches = root[patches_path];
  if (patches.is_table()) {
    const toml::table& patches_table = *patches.as_table();
    values.unlock_website = Read<bool>(patches_table, "patches",
                                       "unlock_website", "boolean",
                                       values.unlock_website);
    values.unlock_ce = Read<bool>(patches_table, "patches", "unlock_ce",
                                  "boolean", values.unlock_ce);
    values.skip_intro_videos =
        Read<bool>(patches_table, "patches", "skip_intro_videos", "boolean",
                   values.skip_intro_videos);
    values.high_tick_rate =
        Read<bool>(patches_table, "patches", "high_tick_rate", "boolean",
                   values.high_tick_rate);
    values.higher_hf_tick_rate =
        Read<bool>(patches_table, "patches", "higher_hf_tick_rate", "boolean",
                   values.higher_hf_tick_rate);
    values.gui_every_hf_tick =
        Read<bool>(patches_table, "patches", "gui_every_hf_tick", "boolean",
                   values.gui_every_hf_tick);
    values.interpolation =
        Read<bool>(patches_table, "patches", "interpolation", "boolean",
                   values.interpolation);
    values.disable_motion_blur =
        Read<bool>(patches_table, "patches", "disable_motion_blur", "boolean",
                   values.disable_motion_blur);
    values.disable_msaa =
        Read<bool>(patches_table, "patches", "disable_msaa", "boolean", values.disable_msaa);
    {
      const std::string mode =
          Read<std::string>(patches_table, "patches", "hud_minimap", "string", values.hud_minimap);
      if (const auto parsed = hudminimap::Parse(mode)) values.hud_minimap = hudminimap::Name(*parsed);
    }
    values.hud_minimap_zoom_percent = static_cast<int32_t>(std::clamp<int64_t>(
        Read<int64_t>(patches_table, "patches", "hud_minimap_zoom_percent", "integer",
                      values.hud_minimap_zoom_percent),
        hudminimap::kMinZoomPercent, hudminimap::kMaxZoomPercent));
    values.map_icon_enemies =
        Read<bool>(patches_table, "patches", "map_icon_enemies", "boolean", values.map_icon_enemies);
    values.map_icon_people =
        Read<bool>(patches_table, "patches", "map_icon_people", "boolean", values.map_icon_people);
    values.map_icon_fighters =
        Read<bool>(patches_table, "patches", "map_icon_fighters", "boolean", values.map_icon_fighters);
    values.map_icon_heroes =
        Read<bool>(patches_table, "patches", "map_icon_heroes", "boolean", values.map_icon_heroes);
    values.map_icon_sellers =
        Read<bool>(patches_table, "patches", "map_icon_sellers", "boolean", values.map_icon_sellers);
    values.map_icon_locked_doors =
        Read<bool>(patches_table, "patches", "map_icon_locked_doors", "boolean", values.map_icon_locked_doors);
    values.map_icon_open_doors =
        Read<bool>(patches_table, "patches", "map_icon_open_doors", "boolean", values.map_icon_open_doors);
    values.map_icon_family =
        Read<bool>(patches_table, "patches", "map_icon_family", "boolean", values.map_icon_family);
    values.realtime_texture_morphing =
        Read<bool>(patches_table, "patches", "realtime_texture_morphing", "boolean",
                   values.realtime_texture_morphing);
    values.hero_dog_texture_readback =
        Read<bool>(patches_table, "patches", "hero_dog_texture_readback", "boolean",
                   values.hero_dog_texture_readback);
    values.dog_fur_depth_bias =
        Read<bool>(patches_table, "patches", "dog_fur_depth_bias", "boolean",
                   values.dog_fur_depth_bias);
    values.shadow_near_receiver_uv =
        Read<bool>(patches_table, "patches", "shadow_near_receiver_uv", "boolean",
                   values.shadow_near_receiver_uv);
    values.shadow_far_receiver_uv =
        Read<bool>(patches_table, "patches", "shadow_far_receiver_uv", "boolean",
                   values.shadow_far_receiver_uv);
    values.smooth_light_flicker =
        Read<bool>(patches_table, "patches", "smooth_light_flicker", "boolean",
                   values.smooth_light_flicker);
    values.shadow_fine_grain =
        Read<bool>(patches_table, "patches", "shadow_fine_grain", "boolean",
                   values.shadow_fine_grain);
    values.shadow_filter_radius = static_cast<float>(
        Read<double>(patches_table, "patches", "shadow_filter_radius", "number",
                     values.shadow_filter_radius));
    if (!(values.shadow_filter_radius > 0.0f && values.shadow_filter_radius <= 4.0f)) {
      REXSYS_WARN("[fable2-config] patches.shadow_filter_radius {} is outside (0, 4]; using 1.0",
                  values.shadow_filter_radius);
      values.shadow_filter_radius = 1.0f;
    }
    values.shadow_near_constant_bias = static_cast<float>(
        Read<double>(patches_table, "patches", "shadow_near_constant_bias", "number",
                     values.shadow_near_constant_bias));
    values.shadow_far_constant_bias = static_cast<float>(
        Read<double>(patches_table, "patches", "shadow_far_constant_bias", "number",
                     values.shadow_far_constant_bias));
    values.shadow_near_slope_bias = static_cast<float>(
        Read<double>(patches_table, "patches", "shadow_near_slope_bias", "number",
                     values.shadow_near_slope_bias));
    values.shadow_far_slope_bias = static_cast<float>(
        Read<double>(patches_table, "patches", "shadow_far_slope_bias", "number",
                     values.shadow_far_slope_bias));
    values.terrain_tess_cpu =
        Read<bool>(patches_table, "patches", "terrain_tess_cpu", "boolean",
                   values.terrain_tess_cpu);
    values.skinning_cpu =
        Read<bool>(patches_table, "patches", "skinning_cpu", "boolean",
                   values.skinning_cpu);
    values.gpu_frame_sync =
        Read<bool>(patches_table, "patches", "gpu_frame_sync", "boolean",
                   values.gpu_frame_sync);
    values.hardcore_saving =
        Read<bool>(patches_table, "patches", "hardcore_saving", "boolean",
                   values.hardcore_saving);
    values.faster_render_targets =
        Read<bool>(patches_table, "patches", "faster_render_targets", "boolean",
                   values.faster_render_targets);
  }
  const toml::path perf_path{"perf"};
  const auto perf = root[perf_path];
  if (perf.is_table()) {
    const toml::table& perf_table = *perf.as_table();
    values.hotfunc_yield_every = static_cast<int32_t>(Read<int64_t>(
        perf_table, "perf", "hotfunc_yield_every", "integer",
        values.hotfunc_yield_every));
    values.native_string_dispatch = Read<bool>(
        perf_table, "perf", "native_string_dispatch", "boolean",
        values.native_string_dispatch);
    values.refresh_gpu_memory_each_frame = Read<bool>(
        perf_table, "perf", "refresh_gpu_memory_each_frame", "boolean",
        values.refresh_gpu_memory_each_frame);
    values.native_constant_packets = Read<bool>(
        perf_table, "perf", "native_constant_packets", "boolean",
        values.native_constant_packets);
    values.idle_yield_sleep_us = static_cast<int32_t>(Read<int64_t>(
        perf_table, "perf", "idle_yield_sleep_us", "integer",
        values.idle_yield_sleep_us));
    values.prefer_performance_cores = Read<bool>(
        perf_table, "perf", "prefer_performance_cores", "boolean",
        values.prefer_performance_cores);
    values.native_pose_pack = Read<bool>(
        perf_table, "perf", "native_pose_pack", "boolean",
        values.native_pose_pack);
    values.preload_game_data = Read<bool>(
        perf_table, "perf", "preload_game_data", "boolean",
        values.preload_game_data);
    values.menu_layout_cache = Read<bool>(
        perf_table, "perf", "menu_layout_cache", "boolean",
        values.menu_layout_cache);
    values.session_log = Read<bool>(
        perf_table, "perf", "session_log", "boolean",
        values.session_log);
    values.session_keep = static_cast<int32_t>(std::clamp<int64_t>(Read<int64_t>(
        perf_table, "perf", "session_keep", "integer",
        values.session_keep), 1, 1000));
    values.native_refcount = Read<bool>(
        perf_table, "perf", "native_refcount", "boolean",
        values.native_refcount);
    values.native_overlapping_copy = Read<bool>(
        perf_table, "perf", "native_overlapping_copy", "boolean",
        values.native_overlapping_copy);
    values.faster_loading = Read<bool>(
        perf_table, "perf", "faster_loading", "boolean",
        values.faster_loading);
    values.native_matrix = Read<bool>(
        perf_table, "perf", "native_matrix", "boolean",
        values.native_matrix);
  }
  const toml::path audio_path{"audio"};
  const auto audio = root[audio_path];
  if (audio.is_table()) {
    std::string mode = Read<std::string>(*audio.as_table(), "audio", "output_channels", "string",
                                         values.output_channels);
    for (auto& c : mode) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (mode == "auto" || mode == "stereo" || mode == "surround") {
      values.output_channels = mode;
    } else {
      REXSYS_WARN("[fable2-config] [audio] output_channels = \"{}\" is not auto, stereo or "
                  "surround; using auto",
                  mode);
    }
  }
  const toml::path photo_path{"photo_mode"};
  const auto photo = root[photo_path];
  if (photo.is_table()) {
    const toml::table& photo_table = *photo.as_table();
    values.photo_mode_enabled = Read<bool>(photo_table, "photo_mode", "enabled",
                                           "boolean", values.photo_mode_enabled);
    values.photo_mode_toggle_key =
        Read<std::string>(photo_table, "photo_mode", "toggle_key", "string",
                          values.photo_mode_toggle_key);
    values.photo_mode_screenshot_key =
        Read<std::string>(photo_table, "photo_mode", "screenshot_key", "string",
                          values.photo_mode_screenshot_key);
    // gamepad_toggle: a button combo string; older files have a boolean
    // (true = the default shortcut, false = off).
    if (const auto node = photo_table.get("gamepad_toggle")) {
      if (const auto b = node->value<bool>()) {
        values.photo_mode_gamepad_toggle = *b ? "Guide" : "Off";
      } else if (const auto str = node->value<std::string>()) {
        values.photo_mode_gamepad_toggle = *str;
      } else {
        REXSYS_WARN("[fable2-config] photo_mode.gamepad_toggle should be a string like \"Guide\"; using {}",
                    values.photo_mode_gamepad_toggle);
      }
    }
    // The launcher's range: at 0 the camera stands still, below 0 its controls are reversed.
    values.photo_mode_move_speed = static_cast<float>(std::clamp<double>(
        Read<double>(photo_table, "photo_mode", "move_speed", "number",
                     values.photo_mode_move_speed), 0.1, 1000.0));
    values.photo_mode_mouse_sensitivity = static_cast<float>(
        Read<double>(photo_table, "photo_mode", "mouse_sensitivity", "number",
                     values.photo_mode_mouse_sensitivity));
    values.photo_mode_max_distance = static_cast<float>(
        Read<double>(photo_table, "photo_mode", "max_distance", "number",
                     values.photo_mode_max_distance));
    values.photo_mode_screenshot_folder =
        Read<std::string>(photo_table, "photo_mode", "screenshot_folder", "string",
                          values.photo_mode_screenshot_folder);
  }

  g_values = values;
  g_path = path;
  REXSYS_INFO("[fable2-config] loaded {} (config_version={})", path.string(),
              values.config_version);
  return true;
}

const Values& Get() { return g_values; }

bool SaveSetting(std::string_view section, std::string_view key, std::string_view toml_value) {
  if (g_path.empty()) return false;
  std::string text;
  {
    std::ifstream in(g_path, std::ios::binary);
    if (!in) return false;
    text.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
  }
  const std::string header = "[" + std::string(section) + "]";
  const std::string line = std::string(key) + " = " + std::string(toml_value);
  const std::string eol = text.find("\r\n") != std::string::npos ? "\r\n" : "\n";
  // Find the section and, inside it, the key's line.
  size_t sec = text.find("\n" + header);
  if (sec == std::string::npos && text.rfind(header, 0) == 0) sec = 0;
  if (sec == std::string::npos) {
    if (!text.empty() && text.back() != '\n') text += eol;
    text += eol + header + eol + line + eol;
  } else {
    const size_t body = text.find('\n', sec + 1);
    size_t end = body == std::string::npos ? text.size() : text.find("\n[", body);
    if (end == std::string::npos) end = text.size();
    size_t pos = body == std::string::npos ? std::string::npos : body + 1;
    bool replaced = false;
    while (pos != std::string::npos && pos < end) {
      size_t le = text.find('\n', pos);
      if (le == std::string::npos) le = text.size();
      const std::string_view l(text.data() + pos, le - pos);
      const size_t k = l.find_first_not_of(" \t");
      if (k != std::string_view::npos) {
        // The key itself, not a longer key that starts with it.
        const std::string_view rest = l.substr(k);
        const size_t after = rest.find_first_not_of(" \t", key.size());
        if (rest.rfind(key, 0) == 0 && after != std::string_view::npos && rest[after] == '=') {
          const size_t cut = (le > pos && text[le - 1] == '\r') ? le - 1 : le;
          text.replace(pos, cut - pos, line);
          replaced = true;
          break;
        }
      }
      pos = le + 1;
    }
    if (!replaced) {
      const size_t at = body == std::string::npos ? text.size() : body + 1;
      text.insert(at, line + eol);
    }
  }
  std::ofstream out(g_path, std::ios::binary | std::ios::trunc);
  if (!out) return false;
  out << text;
  REXSYS_INFO("[fable2-config] {}.{} = {} saved to {}", section, key, toml_value, g_path.string());
  return bool(out);
}

bool SavePhotoModeGamepadToggle(const std::string& combo) {
  g_values.photo_mode_gamepad_toggle = combo;
  return SaveSetting("photo_mode", "gamepad_toggle", "\"" + combo + "\"");
}

bool SaveDisableMsaa(bool disable) {
  g_values.disable_msaa = disable;
  return SaveSetting("patches", "disable_msaa", disable ? "true" : "false");
}

bool SaveHudMiniMap(const std::string& mode) {
  if (g_values.hud_minimap == mode) return true;
  g_values.hud_minimap = mode;
  return SaveSetting("patches", "hud_minimap", "\"" + mode + "\"");
}

bool SaveHudMiniMapZoom(int32_t percent) {
  if (g_values.hud_minimap_zoom_percent == percent) return true;
  g_values.hud_minimap_zoom_percent = percent;
  return SaveSetting("patches", "hud_minimap_zoom_percent", std::to_string(percent));
}

bool SaveInvertCamera(const std::string& axes) {
  if (g_values.invert_camera == axes) return true;
  g_values.invert_camera = axes;
  return SaveSetting("input", "invert_camera", "\"" + axes + "\"");
}

bool SaveInvertAim(const std::string& axes) {
  if (g_values.invert_aim == axes) return true;
  g_values.invert_aim = axes;
  return SaveSetting("input", "invert_aim", "\"" + axes + "\"");
}

const char* DefaultTemplate() { return kTemplate; }

}  // namespace fable2::config
