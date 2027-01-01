using System.Globalization;
using Fable2Launcher.Constants;

namespace Fable2Launcher;

public static class GraphicsSettings
{
    public static readonly string[] ManagedKeys =
    [
        "resolution", "window_width", "window_height", "resolution_scale",
        "anisotropic_override", "swap_post_effect", "vsync", "fullscreen", "fullscreen_exclusive",
        "frame_limit", "guest_vblank_pacing", "host_frame_limit",
        // The footer's Renderer picker: the game's gpu_plugin cvar -- "xenos"
        // (D3D12 on Windows, Vulkan on Linux) or "xenos-vulkan" (Vulkan). It
        // is an SDK cvar, not a GraphicsSettings value: CollectSettings()
        // adds it verbatim, there is nothing here to validate or reformat.
        "gpu_plugin"
    ];

    /// <summary>
    /// The scoped names the ReXGlue SDK saves these settings under in fable_2.toml.
    /// The launcher writes the short names above, which the game maps to them
    /// (AddOldNames and BindLegacySettings, src/core/fable2_engine_settings.h).
    /// guest_vblank_pacing has no control of its own, so it isn't read back.
    /// </summary>
    public static readonly IReadOnlyDictionary<string, string> EngineNames = new Dictionary<string, string>
    {
        ["ui.resolution"] = "resolution",
        ["ui.window_width"] = "window_width",
        ["ui.window_height"] = "window_height",
        ["gpu.resolution_scale_x"] = "resolution_scale",
        ["gpu.anisotropic_override"] = "anisotropic_override",
        ["gpu.xenos.swap_post_effect"] = "swap_post_effect",
        ["gpu.vsync"] = "vsync",
        ["ui.fullscreen"] = "fullscreen",
        ["ui.fullscreen_exclusive"] = "fullscreen_exclusive",
        ["gpu.xenos.guest_frame_limit"] = "frame_limit",
        ["gpu.frame_limit"] = "host_frame_limit",
        ["gpu.driver"] = "gpu_plugin"
    };

    /// <summary>A value the SDK saved, as the launcher writes the same setting.</summary>
    public static string FromEngine(string key, string value) => key switch
    {
        // The SDK's limits are floats (60.0), the launcher's whole numbers.
        "frame_limit" or "host_frame_limit" =>
            double.TryParse(value, NumberStyles.Float, CultureInfo.InvariantCulture, out double limit)
                ? limit.ToString(CultureInfo.InvariantCulture) : value,
        "gpu_plugin" => value.Trim('"', '\'') == "vulkan" ? "\"xenos-vulkan\"" : "\"xenos\"",
        _ => value
    };

    public static Dictionary<string, string> Create(string resolution, string scale,
        string anisotropic, string antiAliasing, string displayMode, bool vsync,
        string frameLimit = "0", string hostFrameLimit = "0")
    {
        (int width, int height) = resolution switch
        {
            "720p" => (1280, 720), "1080p" => (1920, 1080),
            "1440p" => (2560, 1440), "4k" => (3840, 2160),
            _ => throw new ArgumentException("Unknown output resolution")
        };
        if (!new[] { "1", "2", "3", "4" }.Contains(scale) ||
            !new[] { "-1", "1", "2", "3", "4", "5" }.Contains(anisotropic) ||
            !new[] { "none", "fxaa", "fxaa_extreme" }.Contains(antiAliasing) ||
            !new[] { "windowed", "borderless", "exclusive" }.Contains(displayMode) ||
            !GraphicsOptions.FrameLimits.Any(option => option.Value == frameLimit) ||
            !GraphicsOptions.HostFrameLimits.Any(option => option.Value == hostFrameLimit))
            throw new ArgumentException("Unsupported graphics setting");

        return new(StringComparer.OrdinalIgnoreCase)
        {
            // Presentation size is independent from the guest's original 720p mode.
            ["resolution"] = "\"\"",
            ["window_width"] = width.ToString(CultureInfo.InvariantCulture),
            ["window_height"] = height.ToString(CultureInfo.InvariantCulture),
            ["resolution_scale"] = scale,
            ["anisotropic_override"] = anisotropic,
            ["swap_post_effect"] = $"\"{antiAliasing}\"",
            ["vsync"] = vsync.ToString().ToLowerInvariant(),
            ["frame_limit"] = frameLimit,
            // Fable waits for two guest vblanks per frame. Legacy 60-Hz
            // guest pacing therefore caps it at 30 even with a 60-FPS limiter.
            // This does not disable the user's host presentation VSync.
            ["guest_vblank_pacing"] = (frameLimit == "30").ToString().ToLowerInvariant(),
            ["host_frame_limit"] = hostFrameLimit,
            ["fullscreen"] = (displayMode != "windowed").ToString().ToLowerInvariant(),
            ["fullscreen_exclusive"] = (displayMode == "exclusive").ToString().ToLowerInvariant()
        };
    }
}
