namespace Fable2Launcher.Constants;

public sealed record FrameLimitOption(string Value, string Label);
public sealed record RendererOption(string Value, string Label);
public static class GraphicsOptions
{
    // The renderer picker: the game's gpu_plugin cvar (fable_2.toml), which the
    // game reads at startup and the SDK persists itself. "xenos" is the D3D12
    // plugin on Windows and, on Linux, the only plugin the build ships -- a
    // Vulkan-only one -- so it is labelled "Vulkan" there. "xenos-vulkan" is
    // Windows-only: the dual-backend plugin staged as rexgpu-xenos-vulkan.dll,
    // loaded with its Vulkan backend forced (Fable2App::OnPreSetup).
    public static readonly RendererOption[] Renderers = OperatingSystem.IsWindows()
        ? [new("xenos", "D3D12"), new("xenos-vulkan", "Vulkan")]
        : [new("xenos", "Vulkan")];

    // What the game itself picks when the key is missing or empty: "xenos",
    // D3D12 on Windows, Vulkan on Linux.
    public const string DefaultRenderer = "xenos";

    // Host caps, not claims that every scene is timing-safe above 60 FPS.
    public static readonly FrameLimitOption[] FrameLimits =
    [
        new("30", "30 FPS cap"), new("60", "60 FPS cap"),
        new("120", "120 FPS cap — experimental"), new("144", "144 FPS cap — experimental"),
        new("165", "165 FPS cap — experimental"), new("240", "240 FPS cap — experimental"),
        new("0", "Unlimited — experimental")
    ];

    // Display-side caps; the game keeps its own rate, so none are experimental.
    public static readonly FrameLimitOption[] HostFrameLimits =
    [
        new("30", "30 FPS cap"), new("60", "60 FPS cap"), new("120", "120 FPS cap"),
        new("144", "144 FPS cap"), new("165", "165 FPS cap"), new("240", "240 FPS cap"),
        new("0", "Unlimited")
    ];
}
