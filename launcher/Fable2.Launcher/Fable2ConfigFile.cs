using System.Globalization;
using System.IO;
using System.Text;
using System.Text.RegularExpressions;

namespace Fable2Launcher;

/// <summary>
/// The data model for fable2_config.toml (the recomp's own user config, separate
/// from the ReXGlue SDK cvar config fable_2.toml). Defaults mirror the C++
/// fable2::config::Values struct in src/core/fable2_config.h.
/// </summary>
public class Fable2ConfigValues
{
    /// <summary>Built-in default keyboard -> guest gamepad map (see the C++ header).</summary>
    public const string DefaultKeyboardGamepadMap =
        "LMB:X,RMB:Y,MMB:B,Shift:A,E:A," +
        "Q:LT,Tab:RB,R:RT,Z:LB,B:B," +
        "W:StickUp,S:StickDown,A:StickLeft,D:StickRight," +
        "Escape:Pause,M:Select," +
        "Up:Up,Down:Down,Left:Left,Right:Right";

    /// <summary>Built-in default pub game table keys, laid over the map above
    /// (pubgame_key_map; see src/input/pubgame_cursor.h).</summary>
    public const string DefaultPubgameKeyMap = "LMB:A,RMB:B,E:X,Q:Y,F:LT";

    /// <summary>
    /// Built-in default keyboard -> guest gamepad map for Player 2 (empty = disabled).
    /// Numpad-only on purpose: player 2 may be sharing one keyboard with player 1, whose
    /// map already uses WASD, the arrows and the letter keys, and a key in both maps would
    /// drive both players at once. NumpadEnter is Start -- how player 2 joins the game.
    /// </summary>
    public const string DefaultKeyboardGamepadMap2 =
        "Numpad8:StickUp,Numpad5:StickDown,Numpad4:StickLeft,Numpad6:StickRight," +
        "Numpad0:A,Numpad1:B,Numpad2:X,Numpad3:Y," +
        "Numpad7:LB,Numpad9:RB,NumpadMinus:LT,NumpadPlus:RT," +
        "NumpadEnter:Pause,NumpadStar:Select";

    // [input]
    public string KeyboardGamepadMap { get; set; } = DefaultKeyboardGamepadMap;
    public string KeyboardGamepadMap2 { get; set; } = DefaultKeyboardGamepadMap2;
    // Device assignment for co-op: "P1:keyboard,P2:gamepad1" etc.
    public string DeviceAssignment { get; set; } = "P1:keyboard,P2:gamepad1";
    // When true, player 1 and player 2 each get the device DeviceAssignment picked
    // for them, instead of every controller mapping to player 1.
    public bool EnableCoop { get; set; } = false;
    // Keep player 2's device disconnected until gameplay is running, so a press on
    // player 2's pad can never reach the front end (the black main menu).
    public bool CoopJoinInGameOnly { get; set; } = true;
    // Report player 2 as signed in to a profile. The runtime hosts one Xbox profile,
    // so without this the game sees nobody behind player 2's controller and freezes
    // on the co-op join screen waiting for an Xbox sign-in overlay that is not there.
    public bool CoopPlayer2Profile { get; set; } = true;
    public bool MouseLook { get; set; } = true;
    // Pub games: the mouse is a cursor while a table is open (src/input/pubgame_cursor.h).
    public bool PubgameMouseCursor { get; set; } = true;
    // The keys at a pub game table, laid over KeyboardGamepadMap (same format).
    public string PubgameKeyMap { get; set; } = DefaultPubgameKeyMap;
    public int MouseLookScale { get; set; } = 256;  // range 1..4096 (cvar constraint)
    // How the mouse turns the camera: "direct" (a fixed angle per count, no top
    // speed) or "stick" (the mouse drives the right stick, like a controller).
    // The older direct_mouse_look key isn't managed; it's left as it is.
    public string MouseLookMode { get; set; } = "direct";
    // When the mouse moves the ranged aim reticle: "both" (aim button held and
    // the game aiming), "rmb" (the button), "detect" (the game aiming) or "off".
    public string MouseAimMode { get; set; } = "both";
    // Direct aim: sideways reticle movement per mouse count (up/down follows
    // the screen shape). The other mouse_aim_* keys aren't managed.
    public double MouseAimSens { get; set; } = 0.0007;
    // Which stick directions are flipped for the camera and for ranged aiming (player 1):
    // one of InvertModes. "game" follows the hero's own Invert Aim.
    public string InvertCamera { get; set; } = "game";
    public string InvertAim { get; set; } = "game";

    // [patches]
    public bool UnlockWebsite { get; set; } = true;
    public bool UnlockCe { get; set; } = true;
    public bool SkipIntroVideos { get; set; } = false;
    public bool HardcoreSaving { get; set; } = false;
    public bool HighTickRate { get; set; } = false;       // unstable
    public bool HigherHfTickRate { get; set; } = false;    // unstable
    public bool GuiEveryHfTick { get; set; } = true;
    public bool Interpolation { get; set; } = true;
    public bool DisableMotionBlur { get; set; } = false;
    public bool SmoothLightFlicker { get; set; } = false;
    public bool DisableMsaa { get; set; } = false;
    public bool RealtimeTextureMorphing { get; set; } = true;
    public bool HeroDogTextureReadback { get; set; } = false;

    // [perf]
    public bool NativePosePack { get; set; } = false;
    public int HotFuncYieldEvery { get; set; } = 1;  // 1 = original, 0 = never yield
    public bool NativeConstantPackets { get; set; } = false;
    public bool PreloadGameData { get; set; } = false;
    public bool MenuLayoutCache { get; set; } = false;  // experimental
    public bool SessionLog { get; set; } = true;  // the performance session log
    public int SessionKeep { get; set; } = 50;
    public bool NativeStringDispatch { get; set; } = false;
    public bool PreferPerformanceCores { get; set; } = false;  // hybrid CPUs, Windows only
    // Experimental (docs/feature/native_memory_refcount/).
    public bool NativeRefcount { get; set; } = false;
    public bool NativeOverlappingCopy { get; set; } = false;
    // Experimental: the SDK cvar faster_loading (docs/feature/faster_loading_option/).
    public bool FasterLoading { get; set; } = false;
    // Experimental (docs/feature/native_matrix/).
    public bool NativeMatrix { get; set; } = false;

    // [audio]
    // "auto" (stereo fold only on 2-channel devices), "stereo" (always fold) or
    // "surround" (always 5.1). See docs/fix/prologue_dialogue_silent/.
    public string OutputChannels { get; set; } = "auto";

    // [minimap]
    public bool ShowMinimap { get; set; } = false;
    public bool MinimapArrow { get; set; } = true;
    public bool MinimapTrail { get; set; } = true;
    public bool MinimapShops { get; set; } = true;
    public bool MinimapMerchants { get; set; } = true;
    public bool MinimapVillagers { get; set; } = false;
    public bool MinimapEnemies { get; set; } = true;

    // [photo_mode]
    public bool PhotoModeEnabled { get; set; } = true;
    public string PhotoModeToggleKey { get; set; } = "F6";
    public string PhotoModeScreenshotKey { get; set; } = "F12";
    public string PhotoModeGamepadToggle { get; set; } = "Guide";  // buttons joined by "+", or "Off"
    public double PhotoModeMoveSpeed { get; set; } = 4.0;          // metres per second
    public double PhotoModeMouseSensitivity { get; set; } = 0.0025; // radians per mouse pixel
    public double PhotoModeMaxDistance { get; set; } = 0.0;        // metres, 0 = no limit
    public string PhotoModeScreenshotFolder { get; set; } = "screenshots";
}

/// <summary>One host-key -> guest-input binding (a "Key:Button" pair).</summary>
public class KeybindEntry
{
    public string Key { get; set; } = "";
    public string Button { get; set; } = "";
}

/// <summary>
/// Reads and writes fable2_config.toml non-destructively: it only updates the
/// managed keys (the [input], [patches], [perf], [audio], [minimap] and [photo_mode] values the launcher exposes),
/// preserving every comment, unknown key and unknown section in the file.
/// </summary>
public static class Fable2ConfigFile
{
    /// <summary>
    /// Keys this launcher writes to fable2_config.toml that the game also
    /// seeds into a same-named cvar at startup (the [input] keys in
    /// Fable2App::OnPostInitLogging, [perf] faster_loading in OnPostSetup,
    /// src/core/fable_2_app.h) -- but only while that cvar is still at its
    /// compiled default. The ReXGlue SDK persists any cvar whose value differs
    /// from default into fable_2.toml and reloads it before that seeding runs, so
    /// once one of these was ever set away from default, fable_2.toml silently
    /// outranks this file forever after. Removed from fable_2.toml whenever this
    /// file is saved (see LauncherConfigFile.RemoveKeys), so a choice made here
    /// always takes effect on the next launch.
    /// </summary>
    public static readonly string[] SeededCvarKeys =
    {
        "keyboard_gamepad_map", "keyboard_gamepad_map_p2", "device_assignment",
        "mouse_look", "mouse_look_scale", "mouse_look_mode",
        "mouse_aim_mode", "mouse_aim_sens",
        "faster_loading",
    };

    /// <summary>
    /// One player's device out of a "P1:keyboard,P2:gamepad1" assignment, and the
    /// game's own default for that player when the assignment does not name them.
    /// The file carries both spellings (device_assignment and these two lines), and
    /// the game lets the per-player lines win, so a save here writes both from the
    /// same pick: whoever saved the file last, the file says one thing.
    /// </summary>
    public static string DeviceOf(string? assignment, int player)
    {
        foreach (string entry in (assignment ?? string.Empty)
                                     .Split(',', StringSplitOptions.RemoveEmptyEntries))
        {
            int colon = entry.IndexOf(':');
            if (colon < 0) continue;
            if (entry[..colon].Trim().Equals($"p{player}", StringComparison.OrdinalIgnoreCase))
                return entry[(colon + 1)..].Trim();
        }
        return player == 1 ? "keyboard" : "gamepad1";
    }

    /// <summary>mouse_look_mode is "direct" or "stick"; anything else is "direct".</summary>
    public static string NormalizeMouseLookMode(string? mode) =>
        mode == "stick" ? "stick" : "direct";

    /// <summary>The mouse_aim_mode values, in the order the launcher lists them.</summary>
    public static readonly string[] MouseAimModes = { "both", "rmb", "detect", "off" };

    public static readonly string[] InvertModes = { "game", "off", "vertical", "horizontal", "both" };

    /// <summary>invert_camera and invert_aim are one of InvertModes, in any case, like the game
    /// reads them; anything else means "game", like an unknown value in the game.</summary>
    public static string NormalizeInvertMode(string? mode)
    {
        string lower = (mode ?? "").ToLowerInvariant();
        return InvertModes.Contains(lower) ? lower : "game";
    }

    /// <summary>mouse_aim_mode is one of MouseAimModes, in any case, like the game reads it;
    /// anything else is "both".</summary>
    public static string NormalizeMouseAimMode(string? mode)
    {
        string lower = (mode ?? "").Trim().ToLowerInvariant();
        return MouseAimModes.Contains(lower) ? lower : "both";
    }

    /// <summary>The [audio] output_channels values, in the order the launcher lists them.</summary>
    public static readonly string[] OutputChannelModes = { "auto", "stereo", "surround" };

    /// <summary>output_channels is one of OutputChannelModes, in any case, like the game reads it;
    /// anything else is "auto".</summary>
    public static string NormalizeOutputChannels(string? mode)
    {
        string lower = (mode ?? "").Trim().ToLowerInvariant();
        return OutputChannelModes.Contains(lower) ? lower : "auto";
    }

    /// <summary>The range the game's mouse_aim_sens cvar accepts.</summary>
    public const double MouseAimSensMin = 0.000001, MouseAimSensMax = 1.0;

    // Host key names understood by rex::ui::ParseVirtualKey (see
    // src/ui/keybinds.cpp) plus the mouse-button aliases from
    // src/input/keyboard_gamepad.h. Used to populate the key dropdowns.
    public static readonly string[] KeyNames =
    {
        "A","B","C","D","E","F","G","H","I","J","K","L","M",
        "N","O","P","Q","R","S","T","U","V","W","X","Y","Z",
        "0","1","2","3","4","5","6","7","8","9",
        "F1","F2","F3","F4","F5","F6","F7","F8","F9","F10","F11","F12","F13","F14",
        "F15","F16","F17","F18","F19","F20","F21","F22","F23","F24",
        "Backtick","Minus","Plus","Comma","Period","Semicolon","Slash","Backslash",
        "LBracket","RBracket","Quote",
        "Escape","Return","Space","Tab","Backspace","Delete","Insert","Home","End",
        "PageUp","PageDown","Left","Right","Up","Down","Shift","Control","Alt",
        "PrintScreen","Pause","CapsLock","NumLock","ScrollLock",
        "Numpad0","Numpad1","Numpad2","Numpad3","Numpad4","Numpad5","Numpad6",
        "Numpad7","Numpad8","Numpad9","NumpadEnter","NumpadPlus","NumpadMinus",
        "NumpadStar","NumpadSlash",
        "LMB","RMB","MMB","XMB1","XMB2",
    };

    // Guest-input names understood by FillGuestTarget (see
    // src/input/keyboard_gamepad.h). The canonical names are used when writing.
    public static readonly string[] ButtonNames =
    {
        "A","B","X","Y","LB","RB","LT","RT",
        "Up","Down","Left","Right","Pause","Select","L3","R3",
        "StickUp","StickDown","StickLeft","StickRight",
        // Right stick (camera). Player 1 normally gets this from the mouse; player 2 in
        // co-op has no mouse, so keys are the only camera they can have.
        "RStickUp","RStickDown","RStickLeft","RStickRight",
    };

    // Controller shortcuts offered for photo mode (any "A + B" combination of
    // the names in src/input/photo_mode_state.h also works when typed in).
    public static readonly string[] PhotoModeGamepadToggles =
    {
        "Guide", "L3 + R3", "Back + Start", "LB + RB", "Off",
    };

    /// <summary>Read the fable2_config.toml values. Missing file -> built-in defaults.</summary>
    public static Fable2ConfigValues Read(string path)
    {
        var values = new Fable2ConfigValues();
        if (!File.Exists(path)) return values;

        string? section = null;
        foreach (string rawLine in File.ReadLines(path))
        {
            string line = rawLine.TrimStart();
            if (line.StartsWith('#')) continue;
            if (line.StartsWith('['))
            {
                section = line.TrimStart('[').TrimEnd(']').Trim();
                continue;
            }
            int eq = line.IndexOf('=');
            if (eq < 0) continue;
            string key = line.Substring(0, eq).Trim();
            string rawValue = line.Substring(eq + 1).Trim();
            int comment = rawValue.IndexOf('#');
            if (comment >= 0) rawValue = rawValue.Substring(0, comment).Trim();

            switch (section)
            {
                case "input":
                    if (key == "keyboard_gamepad_map") values.KeyboardGamepadMap = Unquote(rawValue);
                    else if (key == "keyboard_gamepad_map_p2") values.KeyboardGamepadMap2 = Unquote(rawValue);
                    else if (key == "device_assignment") values.DeviceAssignment = Unquote(rawValue);
                    else if (key == "enable_coop") values.EnableCoop = ParseBool(rawValue, values.EnableCoop);
                    else if (key == "coop_join_in_game_only") values.CoopJoinInGameOnly = ParseBool(rawValue, values.CoopJoinInGameOnly);
                    else if (key == "coop_player2_profile") values.CoopPlayer2Profile = ParseBool(rawValue, values.CoopPlayer2Profile);
                    else if (key == "mouse_look") values.MouseLook = ParseBool(rawValue, values.MouseLook);
                    else if (key == "pubgame_mouse_cursor") values.PubgameMouseCursor = ParseBool(rawValue, values.PubgameMouseCursor);
                    else if (key == "pubgame_key_map") values.PubgameKeyMap = Unquote(rawValue);
                    else if (key == "mouse_look_scale") values.MouseLookScale = ParseInt(rawValue, values.MouseLookScale);
                    else if (key == "mouse_look_mode") values.MouseLookMode = NormalizeMouseLookMode(Unquote(rawValue));
                    else if (key == "mouse_aim_mode") values.MouseAimMode = NormalizeMouseAimMode(Unquote(rawValue));
                    else if (key == "invert_camera") values.InvertCamera = NormalizeInvertMode(Unquote(rawValue));
                    else if (key == "invert_aim") values.InvertAim = NormalizeInvertMode(Unquote(rawValue));
                    else if (key == "mouse_aim_sens") values.MouseAimSens = ParseDouble(rawValue, values.MouseAimSens);
                    break;
                case "patches":
                    if (key == "unlock_website") values.UnlockWebsite = ParseBool(rawValue, values.UnlockWebsite);
                    else if (key == "unlock_ce") values.UnlockCe = ParseBool(rawValue, values.UnlockCe);
                    else if (key == "skip_intro_videos") values.SkipIntroVideos = ParseBool(rawValue, values.SkipIntroVideos);
                    else if (key == "hardcore_saving") values.HardcoreSaving = ParseBool(rawValue, values.HardcoreSaving);
                    else if (key == "high_tick_rate") values.HighTickRate = ParseBool(rawValue, values.HighTickRate);
                    else if (key == "higher_hf_tick_rate") values.HigherHfTickRate = ParseBool(rawValue, values.HigherHfTickRate);
                    else if (key == "gui_every_hf_tick") values.GuiEveryHfTick = ParseBool(rawValue, values.GuiEveryHfTick);
                    else if (key == "interpolation") values.Interpolation = ParseBool(rawValue, values.Interpolation);
                    else if (key == "disable_motion_blur") values.DisableMotionBlur = ParseBool(rawValue, values.DisableMotionBlur);
                    else if (key == "smooth_light_flicker") values.SmoothLightFlicker = ParseBool(rawValue, values.SmoothLightFlicker);
                    else if (key == "disable_msaa") values.DisableMsaa = ParseBool(rawValue, values.DisableMsaa);
                    else if (key == "realtime_texture_morphing") values.RealtimeTextureMorphing = ParseBool(rawValue, values.RealtimeTextureMorphing);
                    else if (key == "hero_dog_texture_readback") values.HeroDogTextureReadback = ParseBool(rawValue, values.HeroDogTextureReadback);
                    break;
                case "perf":
                    if (key == "native_pose_pack") values.NativePosePack = ParseBool(rawValue, values.NativePosePack);
                    if (key == "hotfunc_yield_every") values.HotFuncYieldEvery = ParseInt(rawValue, values.HotFuncYieldEvery);
                    else if (key == "native_constant_packets") values.NativeConstantPackets = ParseBool(rawValue, values.NativeConstantPackets);
                    else if (key == "preload_game_data") values.PreloadGameData = ParseBool(rawValue, values.PreloadGameData);
                    else if (key == "menu_layout_cache") values.MenuLayoutCache = ParseBool(rawValue, values.MenuLayoutCache);
                    else if (key == "session_log") values.SessionLog = ParseBool(rawValue, values.SessionLog);
                    else if (key == "session_keep") values.SessionKeep = ParseInt(rawValue, values.SessionKeep);
                    else if (key == "native_string_dispatch") values.NativeStringDispatch = ParseBool(rawValue, values.NativeStringDispatch);
                    else if (key == "prefer_performance_cores") values.PreferPerformanceCores = ParseBool(rawValue, values.PreferPerformanceCores);
                    else if (key == "native_refcount") values.NativeRefcount = ParseBool(rawValue, values.NativeRefcount);
                    else if (key == "native_overlapping_copy") values.NativeOverlappingCopy = ParseBool(rawValue, values.NativeOverlappingCopy);
                    else if (key == "faster_loading") values.FasterLoading = ParseBool(rawValue, values.FasterLoading);
                    else if (key == "native_matrix") values.NativeMatrix = ParseBool(rawValue, values.NativeMatrix);
                    break;
                case "audio":
                    if (key == "output_channels") values.OutputChannels = NormalizeOutputChannels(Unquote(rawValue));
                    break;
                case "minimap":
                    if (key == "show_minimap") values.ShowMinimap = ParseBool(rawValue, values.ShowMinimap);
                    else if (key == "minimap_arrow") values.MinimapArrow = ParseBool(rawValue, values.MinimapArrow);
                    else if (key == "minimap_trail") values.MinimapTrail = ParseBool(rawValue, values.MinimapTrail);
                    else if (key == "minimap_shops") values.MinimapShops = ParseBool(rawValue, values.MinimapShops);
                    else if (key == "minimap_merchants") values.MinimapMerchants = ParseBool(rawValue, values.MinimapMerchants);
                    else if (key == "minimap_villagers") values.MinimapVillagers = ParseBool(rawValue, values.MinimapVillagers);
                    else if (key == "minimap_enemies") values.MinimapEnemies = ParseBool(rawValue, values.MinimapEnemies);
                    break;
                case "photo_mode":
                    if (key == "enabled") values.PhotoModeEnabled = ParseBool(rawValue, values.PhotoModeEnabled);
                    else if (key == "toggle_key") values.PhotoModeToggleKey = Unquote(rawValue);
                    else if (key == "screenshot_key") values.PhotoModeScreenshotKey = Unquote(rawValue);
                    else if (key == "gamepad_toggle") values.PhotoModeGamepadToggle = ParseGamepadToggle(rawValue, values.PhotoModeGamepadToggle);
                    else if (key == "move_speed") values.PhotoModeMoveSpeed = ParseDouble(rawValue, values.PhotoModeMoveSpeed);
                    else if (key == "mouse_sensitivity") values.PhotoModeMouseSensitivity = ParseDouble(rawValue, values.PhotoModeMouseSensitivity);
                    else if (key == "max_distance") values.PhotoModeMaxDistance = ParseDouble(rawValue, values.PhotoModeMaxDistance);
                    else if (key == "screenshot_folder") values.PhotoModeScreenshotFolder = Unquote(rawValue);
                    break;
            }
        }
        return values;
    }

    /// <summary>
    /// Write the managed values to fable2_config.toml non-destructively: each
    /// managed key is updated in place (keeping its line's indentation, spacing
    /// and any inline comment); managed keys missing from the file are appended
    /// to their section (creating the section if it does not exist). Every other
    /// line (comments, unknown keys, unknown sections) is left untouched. A
    /// one-time .launcher-backup copy is made before the first write.
    /// </summary>
    public static void Write(string path, Fable2ConfigValues values)
    {
        string? directory = Path.GetDirectoryName(path);
        if (!string.IsNullOrEmpty(directory)) Directory.CreateDirectory(directory);

        string backupPath = path + ".launcher-backup";
        if (File.Exists(path) && !File.Exists(backupPath)) File.Copy(path, backupPath);

        List<string> lines = File.Exists(path)
            ? File.ReadAllLines(path).ToList()
            : new List<string> { "# fable2_config.toml - Fable 2 recomp user configuration" };

        var managed = new (string section, string key, string value)[]
        {
            // config_version is the format marker the game requires to load the file.
            ("general", "config_version", "1"),
            ("input", "keyboard_gamepad_map", Quote(values.KeyboardGamepadMap)),
            ("input", "keyboard_gamepad_map_p2", Quote(values.KeyboardGamepadMap2)),
            ("input", "device_assignment", Quote(values.DeviceAssignment)),
            ("input", "player1_device", Quote(DeviceOf(values.DeviceAssignment, 1))),
            ("input", "player2_device", Quote(DeviceOf(values.DeviceAssignment, 2))),
            ("input", "enable_coop", values.EnableCoop ? "true" : "false"),
            ("input", "coop_join_in_game_only", values.CoopJoinInGameOnly ? "true" : "false"),
            ("input", "coop_player2_profile", values.CoopPlayer2Profile ? "true" : "false"),
            ("input", "mouse_look", values.MouseLook ? "true" : "false"),
            ("input", "pubgame_mouse_cursor", values.PubgameMouseCursor ? "true" : "false"),
            ("input", "pubgame_key_map", Quote(values.PubgameKeyMap)),
            ("input", "mouse_look_scale", values.MouseLookScale.ToString(CultureInfo.InvariantCulture)),
            ("input", "mouse_look_mode", Quote(NormalizeMouseLookMode(values.MouseLookMode))),
            ("input", "mouse_aim_mode", Quote(NormalizeMouseAimMode(values.MouseAimMode))),
            ("input", "mouse_aim_sens", FormatDouble(values.MouseAimSens)),
            ("input", "invert_camera", Quote(NormalizeInvertMode(values.InvertCamera))),
            ("input", "invert_aim", Quote(NormalizeInvertMode(values.InvertAim))),
            ("patches", "unlock_website", values.UnlockWebsite ? "true" : "false"),
            ("patches", "unlock_ce", values.UnlockCe ? "true" : "false"),
            ("patches", "skip_intro_videos", values.SkipIntroVideos ? "true" : "false"),
            ("patches", "hardcore_saving", values.HardcoreSaving ? "true" : "false"),
            ("patches", "high_tick_rate", values.HighTickRate ? "true" : "false"),
            ("patches", "higher_hf_tick_rate", values.HigherHfTickRate ? "true" : "false"),
            ("patches", "gui_every_hf_tick", values.GuiEveryHfTick ? "true" : "false"),
            ("patches", "interpolation", values.Interpolation ? "true" : "false"),
            ("patches", "disable_motion_blur", values.DisableMotionBlur ? "true" : "false"),
            ("patches", "smooth_light_flicker", values.SmoothLightFlicker ? "true" : "false"),
            ("patches", "disable_msaa", values.DisableMsaa ? "true" : "false"),
            ("patches", "realtime_texture_morphing", values.RealtimeTextureMorphing ? "true" : "false"),
            ("patches", "hero_dog_texture_readback", values.HeroDogTextureReadback ? "true" : "false"),
            ("perf", "native_pose_pack", values.NativePosePack ? "true" : "false"),
            ("perf", "hotfunc_yield_every", values.HotFuncYieldEvery.ToString(CultureInfo.InvariantCulture)),
            ("perf", "native_constant_packets", values.NativeConstantPackets ? "true" : "false"),
            ("perf", "preload_game_data", values.PreloadGameData ? "true" : "false"),
            ("perf", "menu_layout_cache", values.MenuLayoutCache ? "true" : "false"),
            ("perf", "session_log", values.SessionLog ? "true" : "false"),
            ("perf", "session_keep", values.SessionKeep.ToString(CultureInfo.InvariantCulture)),
            ("perf", "native_string_dispatch", values.NativeStringDispatch ? "true" : "false"),
            ("perf", "prefer_performance_cores", values.PreferPerformanceCores ? "true" : "false"),
            ("perf", "native_refcount", values.NativeRefcount ? "true" : "false"),
            ("perf", "native_overlapping_copy", values.NativeOverlappingCopy ? "true" : "false"),
            ("perf", "faster_loading", values.FasterLoading ? "true" : "false"),
            ("perf", "native_matrix", values.NativeMatrix ? "true" : "false"),
            ("audio", "output_channels", Quote(NormalizeOutputChannels(values.OutputChannels))),
            ("minimap", "show_minimap", values.ShowMinimap ? "true" : "false"),
            ("minimap", "minimap_arrow", values.MinimapArrow ? "true" : "false"),
            ("minimap", "minimap_trail", values.MinimapTrail ? "true" : "false"),
            ("minimap", "minimap_shops", values.MinimapShops ? "true" : "false"),
            ("minimap", "minimap_merchants", values.MinimapMerchants ? "true" : "false"),
            ("minimap", "minimap_villagers", values.MinimapVillagers ? "true" : "false"),
            ("minimap", "minimap_enemies", values.MinimapEnemies ? "true" : "false"),
            ("photo_mode", "enabled", values.PhotoModeEnabled ? "true" : "false"),
            ("photo_mode", "toggle_key", Quote(values.PhotoModeToggleKey)),
            ("photo_mode", "screenshot_key", Quote(values.PhotoModeScreenshotKey)),
            ("photo_mode", "gamepad_toggle", Quote(values.PhotoModeGamepadToggle)),
            ("photo_mode", "move_speed", FormatDouble(values.PhotoModeMoveSpeed)),
            ("photo_mode", "mouse_sensitivity", FormatDouble(values.PhotoModeMouseSensitivity)),
            ("photo_mode", "max_distance", FormatDouble(values.PhotoModeMaxDistance)),
            ("photo_mode", "screenshot_folder", Quote(values.PhotoModeScreenshotFolder)),
        };

        var updated = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        foreach (var (section, key, value) in managed)
            if (UpdateKeyInSection(lines, section, key, value)) updated.Add(key);
        foreach (var (section, key, value) in managed)
            if (!updated.Contains(key)) AddKeyToSection(lines, section, key, value);

        string tempPath = path + "." + Guid.NewGuid().ToString("N") + ".tmp";
        try
        {
            File.WriteAllText(tempPath, string.Join(Environment.NewLine, lines) + Environment.NewLine,
                new UTF8Encoding(encoderShouldEmitUTF8Identifier: false));
            File.Move(tempPath, path, overwrite: true);
        }
        finally
        {
            if (File.Exists(tempPath)) File.Delete(tempPath);
        }
    }

    /// <summary>Parse "Key:Button,Key:Button,..." into a list of bindings.</summary>
    public static List<KeybindEntry> ParseKeybinds(string map)
    {
        var entries = new List<KeybindEntry>();
        if (string.IsNullOrWhiteSpace(map)) return entries;
        foreach (string part in map.Split(','))
        {
            string trimmed = part.Trim();
            if (trimmed.Length == 0) continue;
            int colon = trimmed.IndexOf(':');
            if (colon < 0) continue;
            entries.Add(new KeybindEntry
            {
                Key = trimmed.Substring(0, colon).Trim(),
                Button = trimmed.Substring(colon + 1).Trim(),
            });
        }
        return entries;
    }

    /// <summary>Build "Key:Button,Key:Button,..." from a list of bindings.</summary>
    public static string BuildKeybinds(IEnumerable<KeybindEntry> entries)
    {
        var parts = new List<string>();
        foreach (KeybindEntry entry in entries)
        {
            if (string.IsNullOrWhiteSpace(entry.Key) && string.IsNullOrWhiteSpace(entry.Button)) continue;
            parts.Add($"{entry.Key.Trim()}:{entry.Button.Trim()}");
        }
        return string.Join(",", parts);
    }

    // ---- non-destructive write helpers ----

    private static (int start, int end) FindSectionRange(List<string> lines, string section)
    {
        int start = -1, end = lines.Count;
        for (int i = 0; i < lines.Count; i++)
        {
            string trimmed = lines[i].TrimStart();
            if (!trimmed.StartsWith('[') || trimmed.StartsWith("[#")) continue;
            string name = trimmed.TrimStart('[').TrimEnd(']').Trim();
            if (start < 0)
            {
                if (string.Equals(name, section, StringComparison.OrdinalIgnoreCase)) start = i;
            }
            else
            {
                end = i;
                break;
            }
        }
        return (start, end);
    }

    private static bool UpdateKeyInSection(List<string> lines, string section, string key, string value)
    {
        var (start, end) = FindSectionRange(lines, section);
        if (start < 0) return false;
        var pattern = new Regex(
            @"^(\s*)" + Regex.Escape(key) + @"(\s*=\s*)(.*?)(\s+#.*)?$",
            RegexOptions.Compiled);
        for (int i = start + 1; i < end; i++)
        {
            Match match = pattern.Match(lines[i]);
            if (match.Success)
            {
                // Keep indentation, spacing and any existing inline comment.
                lines[i] = match.Groups[1].Value + key + match.Groups[2].Value + value + match.Groups[4].Value;
                return true;
            }
        }
        return false;
    }

    private static void AddKeyToSection(List<string> lines, string section, string key, string value)
    {
        var (start, end) = FindSectionRange(lines, section);
        if (start < 0)
        {
            // Section does not exist: create it at the end of the file.
            if (lines.Count > 0 && !string.IsNullOrWhiteSpace(lines[^1])) lines.Add(string.Empty);
            lines.Add($"[{section}]");
            lines.Add($"{key} = {value}");
            return;
        }
        // Append at the end of the section, after the last non-blank line.
        int insertAt = end;
        while (insertAt > start + 1 && string.IsNullOrWhiteSpace(lines[insertAt - 1]))
            insertAt--;
        lines.Insert(insertAt, $"{key} = {value}");
    }

    // ---- value (de)serialization helpers ----

    private static bool ParseBool(string value, bool fallback)
    {
        value = value.Trim();
        return value.Equals("true", StringComparison.OrdinalIgnoreCase) ? true
             : value.Equals("false", StringComparison.OrdinalIgnoreCase) ? false
             : fallback;
    }

    private static int ParseInt(string value, int fallback)
    {
        return int.TryParse(value.Trim(), NumberStyles.Integer, CultureInfo.InvariantCulture,
            out int parsed) ? parsed : fallback;
    }

    private static double ParseDouble(string value, double fallback)
    {
        return double.TryParse(value.Trim(), NumberStyles.Float, CultureInfo.InvariantCulture,
            out double parsed) && double.IsFinite(parsed) ? parsed : fallback;
    }

    // TOML floats need a decimal point or exponent ("4" would read back as an integer).
    public static string FormatDouble(double value)
    {
        string text = value.ToString("R", CultureInfo.InvariantCulture);
        return text.Contains('.') || text.Contains('E') || text.Contains('e') ? text : text + ".0";
    }

    // gamepad_toggle is a button combination; older files have a boolean
    // (true = the default shortcut, false = off), as the game reads it.
    private static string ParseGamepadToggle(string value, string fallback)
    {
        string trimmed = value.Trim();
        if (trimmed.Equals("true", StringComparison.OrdinalIgnoreCase)) return "Guide";
        if (trimmed.Equals("false", StringComparison.OrdinalIgnoreCase)) return "Off";
        string text = Unquote(trimmed);
        return string.IsNullOrWhiteSpace(text) ? fallback : text;
    }

    private static string Quote(string value)
    {
        return "\"" + value.Replace("\\", "\\\\").Replace("\"", "\\\"") + "\"";
    }

    private static string Unquote(string value)
    {
        value = value.Trim();
        if (value.Length >= 2 && value[0] == '"' && value[^1] == '"')
            return value.Substring(1, value.Length - 2).Replace("\\\"", "\"").Replace("\\\\", "\\");
        if (value.Length >= 2 && value[0] == '\'' && value[^1] == '\'')
            return value.Substring(1, value.Length - 2);  // TOML literal string (no escapes)
        return value;
    }
}
