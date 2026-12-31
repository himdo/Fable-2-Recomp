using System.IO;
using System.Text.Json;
using Fable2Launcher.Constants;

namespace Fable2Launcher;

public sealed record GameLaunchPlan(string Executable, string WorkingDirectory, string GameRoot, bool Benchmark = false)
{
    /// <summary>
    /// Arguments for fable_2.exe. The game only looks for its content next to
    /// itself, so a game folder anywhere else has to be passed to it.
    /// With <see cref="Benchmark"/> it goes straight into the benchmark.
    /// </summary>
    public IReadOnlyList<string> Arguments =>
    [
        .. SameFolder(WorkingDirectory, GameRoot) ? Array.Empty<string>() : ["--game_data_root=" + GameRoot],
        .. Benchmark ? ["--benchmark=true"] : Array.Empty<string>()
    ];

    // Windows paths are case-insensitive; Linux ones are not, so comparing them
    // case-insensitively there could call two different folders one folder.
    private static bool SameFolder(string a, string b) =>
        string.Equals(Path.TrimEndingDirectorySeparator(Path.GetFullPath(a)),
            Path.TrimEndingDirectorySeparator(Path.GetFullPath(b)),
            OperatingSystem.IsWindows() ? StringComparison.OrdinalIgnoreCase : StringComparison.Ordinal);
}

public static class GameLaunchPlanner
{
    public static GameLaunchPlan Create(string executableDirectory, string gameRoot, GameCompatibility compatibility)
    {
        if (!compatibility.Supported || compatibility.Profile is null)
            throw new InvalidOperationException(compatibility.Message);
        string executable = Path.Combine(executableDirectory, UpgradePaths.Game);
        if (!File.Exists(executable))
            throw new InvalidOperationException($"{UpgradePaths.Game} was not found next to the launcher or in the selected folder.");

        // Legacy executables only support USA/EU. A generated descriptor permits
        // the German or dual-GOTY executable; never silently try an old US build.
        string descriptor = Path.Combine(executableDirectory, "fable2_build.json");
        string[] profiles = [GameVersions.DefaultProfile];
        if (File.Exists(descriptor))
        {
            using JsonDocument document = JsonDocument.Parse(File.ReadAllText(descriptor));
            profiles = document.RootElement.GetProperty("profiles").EnumerateArray()
                .Select(value => value.GetString() ?? "").ToArray();
        }
        if (!profiles.Contains(compatibility.Profile, StringComparer.Ordinal))
            throw new InvalidOperationException($"This fable_2.exe does not support {compatibility.Profile}. Install the dual-GOTY Recomp build.");
        return new(Path.GetFullPath(executable), Path.GetFullPath(executableDirectory), Path.GetFullPath(gameRoot));
    }
}
