using System.Globalization;
using System.IO;
using System.Security.Cryptography;
using System.Text;
using System.Text.Json;

namespace Fable2Launcher;

/// <summary>
/// The windowless setup step RecompLauncher runs before it starts the game (the
/// <c>prepare</c> step of <c>recomplauncher.json</c>, issue #244):
///
/// <code>Fable2Launcher.exe --prepare --game=&lt;the player's copy&gt; --out=&lt;folder&gt;</code>
///
/// The copy is the player's GOTY disc image, or a folder already extracted from
/// one. Either way the step puts the game's files (default.xex, data/ and the
/// rest of the disc) in <c>--out</c> — RecompLauncher's <c>{data}/game</c> — and
/// writes a marker beside them saying what they were made from. The disc path
/// is the same code the "Extract from ISO" button uses (DiscExtraction, the
/// X360Extract library), so its output matches that tool byte for byte, and it
/// is hash-gated the same way: a disc this project does not support costs one
/// 21 MB default.xex, not a 6.3 GB extraction.
///
/// It never opens a window and never asks anything; everything comes from its
/// arguments and the environment (RecompLauncher's guide: no dialogs, no input,
/// UTF-8 output, exit 0 when it worked):
///
/// - <c>progress &lt;0..1&gt; &lt;text&gt;</c> lines go to stdout as it goes;
/// - a copy the project does not support prints <c>wrong-input game &lt;reason&gt;</c>
///   and exits 1, so Easy Setup reopens that row with the reason;
/// - it runs again after every release. With the files in place and a marker
///   from this step version it prints <c>progress 1 …</c> and exits 0. That
///   second run usually has no <c>--game</c> at all (the step keeps its copy),
///   which is handled.
/// </summary>
public static class PrepareStep
{
    /// <summary>
    /// Bump when what the step writes changes, so a folder an older version made
    /// is copied again instead of taken as finished. The release's own version is
    /// not used: a release that changes nothing here must not re-copy 6.3 GB.
    /// </summary>
    public const int Format = 1;

    /// <summary>The marker the step writes in its output folder.</summary>
    public const string MarkerName = ".fable2-content.json";

    private const string XexName = "default.xex";
    private const string DataFolder = "data";

    // The XEX is written under this name first, so a disc the project refuses
    // never clobbers a default.xex that is already in place (the same rule the
    // Extract from ISO button follows).
    private const string TempXexName = "default_new.xex";

    /// <summary>true when these arguments ask for the setup step.</summary>
    public static bool Wanted(IReadOnlyList<string> args) =>
        args.Any(argument => string.Equals(argument, "--prepare", StringComparison.OrdinalIgnoreCase));

    /// <summary>
    /// true when the launcher should still open after the step. RecompLauncher
    /// runs the step with no window at all; "--then-launch" is for trying it by
    /// hand, so a developer can watch the progress and then look at the folder
    /// the step prepared in the launcher's own window.
    /// </summary>
    public static bool WantsWindow(IReadOnlyList<string> args) =>
        args.Any(argument => string.Equals(argument, "--then-launch", StringComparison.OrdinalIgnoreCase));

    // Test seam: the content check the step runs on the folder it is given and
    // the folder it wrote (GameCompatibilityInspector.Inspect by default), so a
    // test does not need a 21 MB default.xex of a known version.
    private static Func<string, GameCompatibility>? _inspector;

    // Test seam for the settings files: where the manifest naming them is.
    private static string? _manifestPath;

    /// <summary>Point the settings-file seeding at another manifest (tests).</summary>
    public static void UseManifestForTest(string? path) => _manifestPath = path;

    public static void UseInspectorForTest(Func<string, GameCompatibility>? inspector) => _inspector = inspector;

    private static GameCompatibility Inspect(string folder) =>
        (_inspector ?? GameCompatibilityInspector.Inspect)(folder);

    /// <summary>
    /// One option's value: <c>--name=value</c>, or <c>--name value</c>. Null when
    /// it isn't there or is empty. RecompLauncher passes the copy as one argument
    /// (<c>--game={input:game}</c>) so it can leave the whole argument out when
    /// the step keeps its copy, so both shapes are accepted.
    /// </summary>
    public static string? Option(IReadOnlyList<string> args, string name)
    {
        for (int index = 0; index < args.Count; index++)
        {
            string argument = args[index];
            if (!argument.StartsWith(name + "=", StringComparison.OrdinalIgnoreCase)) continue;
            string value = argument[(name.Length + 1)..].Trim();
            return value.Length == 0 ? null : value;
        }
        for (int index = 0; index < args.Count - 1; index++)
        {
            if (!string.Equals(args[index], name, StringComparison.OrdinalIgnoreCase)) continue;
            string value = args[index + 1].Trim();
            return value.Length == 0 ? null : value;
        }
        return null;
    }

    /// <summary>The output folder holds the game's files: default.xex and data/.</summary>
    public static bool IsReady(string folder) =>
        File.Exists(Path.Combine(folder, XexName)) && Directory.Exists(Path.Combine(folder, DataFolder));

    /// <summary>What the step made, so a later run can tell whether it must redo it.</summary>
    public sealed class Marker
    {
        public int Format { get; set; }
        public string? Source { get; set; }
        public long SourceBytes { get; set; }
        /// <summary>The copy's newest write time in UTC ticks: its own for a disc
        /// image, the newest file inside it for a folder. Together with the size it
        /// says whether the copy this folder was made from is the one on disk now.</summary>
        public long SourceWriteTime { get; set; }
        public string? XexSha256 { get; set; }
    }

    public static Marker? ReadMarker(string folder)
    {
        string path = Path.Combine(folder, MarkerName);
        if (!File.Exists(path)) return null;
        try
        {
            return JsonSerializer.Deserialize<Marker>(File.ReadAllText(path));
        }
        catch (JsonException)
        {
            return null;
        }
    }

    public static void WriteMarker(string folder, Marker marker) =>
        File.WriteAllText(Path.Combine(folder, MarkerName),
            JsonSerializer.Serialize(marker, new JsonSerializerOptions { WriteIndented = true }) + "\n",
            new UTF8Encoding(encoderShouldEmitUTF8Identifier: false));

    /// <summary>Run the step. Returns the exit code RecompLauncher reads.</summary>
    public static int Run(IReadOnlyList<string> args, TextWriter? output = null)
    {
        TextWriter log = output ?? Console.Out;
        try
        {
            // The launcher reads what the step prints as UTF-8.
            Console.OutputEncoding = new UTF8Encoding(encoderShouldEmitUTF8Identifier: false);
        }
        catch (Exception exception) when (exception is IOException or ArgumentException)
        {
            // A redirected handle with no encoding of its own: the text is UTF-8 anyway.
        }

        var progress = new StepLog(log);
        string? copy = Option(args, "--game");
        string folder = Option(args, "--out") ?? Path.Combine(AppContext.BaseDirectory, "game");

        try
        {
            progress.Write(0.0, Localization.GetText("Launcher_PrepareStep_Checking"));
            return copy is null
                ? WithoutCopy(folder, progress)
                : Directory.Exists(copy)
                    ? FromFolder(copy, folder, progress)
                    : File.Exists(copy)
                        ? FromDisc(copy, folder, progress)
                        : progress.WrongInput(Localization.GetText("Launcher_PrepareStep_WrongCopy"));
        }
        catch (Exception exception) when (exception is IOException or UnauthorizedAccessException
                                              or InvalidDataException or JsonException)
        {
            // The player reads the last lines first, so the reason goes last.
            progress.Write(1.0, exception.Message);
            return 1;
        }
    }

    // RecompLauncher runs the step again with the copy left out (it keeps one).
    private static int WithoutCopy(string folder, StepLog progress)
    {
        Marker? marker = ReadMarker(folder);
        if (!IsReady(folder))
            return progress.WrongInput(Localization.GetText("Launcher_PrepareStep_MissingFiles"));
        if (marker is null || marker.Format != Format)
            return progress.WrongInput(Localization.GetText("Launcher_PrepareStep_OlderFiles"));
        progress.Write(1.0, Localization.GetText("Launcher_PrepareStep_AlreadySetUp"));
        return 0;
    }

    // A folder the player already extracted: checked, then copied in.
    private static int FromFolder(string source, string folder, StepLog progress)
    {
        GameCompatibility compatibility = Inspect(source);
        if (!compatibility.Supported) return progress.WrongInput(compatibility.Message);

        Marker? marker = ReadMarker(folder);
        if (IsReady(folder) && marker is not null && marker.Format == Format &&
            SameSource(marker, source))
        {
            progress.Write(1.0, Localization.GetText("Launcher_PrepareStep_AlreadySetUp"));
            return 0;
        }

        progress.Write(0.05, Localization.GetText("Launcher_PrepareStep_Copying"));
        CopyContents(source, folder, progress);
        return Finish(source, folder, progress);
    }

    // A disc image: default.xex first, so an unsupported disc costs 21 MB.
    private static int FromDisc(string image, string folder, StepLog progress)
    {
        // The same copy as the last run's: nothing to extract again.
        Marker? marker = ReadMarker(folder);
        if (IsReady(folder) && marker is not null && marker.Format == Format &&
            SameSource(marker, image))
        {
            progress.Write(1.0, Localization.GetText("Launcher_PrepareStep_AlreadySetUp"));
            return 0;
        }

        using DiscExtraction disc = DiscExtraction.Open(image, _ => { });
        Directory.CreateDirectory(folder);
        var tracked = new ExtractionProgress(disc.Plan.ToList());
        tracked.Changed += _ => progress.Track(tracked);
        string tempXex = Path.Combine(folder, TempXexName);
        string hash = disc.ExtractXex(folder, _ => { }, tracked, TempXexName);
        progress.Write(0.02, Localization.GetText("Launcher_PrepareStep_CheckingDisc"));
        (bool ok, string message) = GameCompatibilityInspector.CheckHash(hash);
        if (!ok)
        {
            try { File.Delete(tempXex); } catch (IOException) { /* best effort */ }
            return progress.WrongInput(message);
        }

        File.Move(tempXex, Path.Combine(folder, XexName), overwrite: true);
        progress.Write(0.05, Localization.GetText("Launcher_PrepareStep_Copying"));
        (int files, long bytes) = disc.ExtractRemaining(folder, _ => { }, tracked);
        progress.Write(0.9, Localization.GetText("Launcher_PrepareStep_CopiedFiles", files,
            DiscExtraction.FormatSize(bytes)));
        return Finish(image, folder, progress);
    }

    // Both roads end here: check what was written, seed the player's settings
    // files and record what the folder was made from.
    private static int Finish(string source, string folder, StepLog progress)
    {
        GameCompatibility compatibility = Inspect(folder);
        if (!compatibility.Supported) return progress.WrongInput(compatibility.Message);

        SeedConfigFiles();
        (long bytes, long writeTime) = SourceIdentity(source);
        WriteMarker(folder, new Marker
        {
            Format = Format,
            Source = Path.GetFullPath(source),
            SourceBytes = bytes,
            SourceWriteTime = writeTime,
            XexSha256 = Sha256Of(Path.Combine(folder, XexName)),
        });
        progress.Write(1.0, Localization.GetText("Launcher_PrepareStep_Ready"));
        return 0;
    }

    /// <summary>
    /// RecompLauncher's <c>{data}</c> is where the game reads and writes its
    /// settings from now on (src/core/fable2_data_root.h), so every config file
    /// it names is created there before the game starts: the release's copy when
    /// there is one (fable2_config.toml, commented), and otherwise the defaults
    /// recomplauncher.json declares for the settings rows that write to it.
    /// Once, and only when the launcher set the variable.
    ///
    /// fable_2.toml needs this: the SDK writes it only from its own settings
    /// overlay, so without a step here the file the settings page edits — and the
    /// game reads — would not exist until a player opened the overlay and saved.
    /// The manifest is the source of the defaults and the tests hold them to the
    /// SDK's cvars, so there is nothing to keep in step by hand.
    /// </summary>
    private static void SeedConfigFiles()
    {
        string? data = Environment.GetEnvironmentVariable("RECOMPLAUNCHER_DATA");
        if (string.IsNullOrWhiteSpace(data)) return;
        Directory.CreateDirectory(data!);

        // The release's own copy, when the launcher's folder has one and the
        // data folder does not: for fable2_config.toml that is the commented
        // file the player reads.
        SeedShippedFile(data!, "fable2_config.toml");

        // Everything else comes from the manifest naming the settings files. A
        // launcher without one is not a failure: RecompLauncher may install the
        // file later, and the step must not stop over it.
        string? manifestPath = _manifestPath ?? FindManifest();
        if (manifestPath is null || !File.Exists(manifestPath)) return;

        using JsonDocument manifest = JsonDocument.Parse(File.ReadAllText(manifestPath));
        Dictionary<string, List<(string Section, string Key, string Value)>> defaults =
            ManifestDefaults(manifest.RootElement);

        foreach (JsonElement entry in manifest.RootElement.GetProperty("config").EnumerateArray())
        {
            string id = entry.TryGetProperty("id", out JsonElement named) ? named.GetString() ?? "main" : "main";
            string path = entry.GetProperty("file")[0].GetProperty("path").GetString() ?? "";
            // Only the files under {data}: one under {install} is the release's
            // own file, which an update replaces and the player does not edit.
            if (!path.StartsWith("{data}", StringComparison.Ordinal)) continue;
            string name = Path.GetFileName(path);
            string target = Path.Combine(data!, name);
            if (File.Exists(target)) continue;
            // The release's copy first; the defaults the settings rows declare
            // are what is left. fable_2.toml needs that second road: no release
            // ships it and the SDK writes it only from its own settings overlay,
            // so without this the file the settings page edits would not exist
            // until a player opened the overlay and saved.
            string shipped = Path.Combine(AppContext.BaseDirectory, name);
            if (File.Exists(shipped)) File.Copy(shipped, target);
            else if (defaults.TryGetValue(id, out var rows) && rows.Count > 0)
                File.WriteAllText(target, WriteToml(rows), new UTF8Encoding(encoderShouldEmitUTF8Identifier: false));
        }
    }

    /// <summary>The settings rows' defaults, by the config id they write.</summary>
    private static Dictionary<string, List<(string Section, string Key, string Value)>> ManifestDefaults(
        JsonElement manifest)
    {
        var defaults = new Dictionary<string, List<(string Section, string Key, string Value)>>();
        foreach (JsonElement row in manifest.GetProperty("settings").EnumerateArray())
        {
            string config = row.TryGetProperty("in", out JsonElement where) ? where.GetString() ?? "main" : "main";
            if (!row.TryGetProperty("defaults", out JsonElement table)) continue;
            if (!defaults.TryGetValue(config, out List<(string, string, string)>? rows))
                defaults[config] = rows = new List<(string, string, string)>();
            foreach (JsonProperty key in table.EnumerateObject())
            {
                // "Section/Key" is a key in its section; a bare name is a cvar.
                string[] parts = key.Name.Split('/', 2);
                rows.Add((parts.Length > 1 ? parts[0] : "", parts.Length > 1 ? parts[1] : parts[0],
                          key.Value.GetString() ?? ""));
            }
        }
        return defaults;
    }

    // The manifest naming the settings files: the release's own copy, which is
    // beside the launcher in an installed game, or — the way Localization finds
    // locales.txt — the repository's copy when the launcher is run from a build
    // folder. The exe's own folder is always tried first, so a release never
    // reads a manifest from above it.
    private static string? FindManifest()
    {
        string? directory = AppContext.BaseDirectory;
        for (int depth = 0; depth < 8 && !string.IsNullOrEmpty(directory); depth++)
        {
            string candidate = Path.Combine(directory!, "recomplauncher.json");
            if (File.Exists(candidate)) return candidate;
            directory = Path.GetDirectoryName(directory);
        }
        return null;
    }

    // The copy the release ships, when the launcher's own folder has one.
    private static void SeedShippedFile(string data, string name)
    {
        string target = Path.Combine(data, name);
        if (File.Exists(target)) return;
        string source = Path.Combine(AppContext.BaseDirectory, name);
        if (File.Exists(source)) File.Copy(source, target);
    }

    // TOML from the manifest's own values, which are already TOML: a bare name
    // is a top-level cvar and "Section/Key" a key in its section.
    private static string WriteToml(List<(string Section, string Key, string Value)> rows)
    {
        var lines = new List<string>();
        foreach (var (section, key, value) in rows.Where(row => row.Section.Length == 0))
            lines.Add($"{key} = {value}");
        foreach (string section in rows.Select(row => row.Section).Where(section => section.Length > 0)
                                      .Distinct(StringComparer.Ordinal))
        {
            lines.Add("");
            lines.Add($"[{section}]");
            lines.AddRange(rows.Where(row => row.Section == section)
                               .Select(row => $"{row.Key} = {row.Value}"));
        }
        return string.Join(Environment.NewLine, lines) + Environment.NewLine;
    }

    // Is the copy on disk now the one this folder was made from? Its path, its
    // size and its newest write time: a disc image is one file, a folder is
    // judged by the newest file inside it.
    private static bool SameSource(Marker marker, string source)
    {
        if (!string.Equals(marker.Source, Path.GetFullPath(source), PathComparison())) return false;
        (long bytes, long writeTime) = SourceIdentity(source);
        return marker.SourceBytes == bytes && marker.SourceWriteTime == writeTime;
    }

    private static StringComparison PathComparison() =>
        OperatingSystem.IsWindows() ? StringComparison.OrdinalIgnoreCase : StringComparison.Ordinal;

    // The identity of a folder is the game's own files: their size and the
    // newest last-write time among them, over the same entries CopyContents
    // takes. The rest of the player's folder says nothing about whether
    // {data}/game is up to date, and walking all of it would let an unrelated
    // file decide — a name Windows reserves for a device (nul, say) stops the
    // step with "The parameter is incorrect" on a file it never copies.
    private static (long Bytes, long WriteTime) SourceIdentity(string source)
    {
        if (File.Exists(source))
        {
            FileInfo file = new(source);
            return (file.Length, file.LastWriteTimeUtc.Ticks);
        }
        long bytes = 0;
        long newest = 0;
        foreach (string entry in GamePaths(source))
        {
            string[] files = File.Exists(entry)
                ? [entry]
                : Directory.EnumerateFiles(entry, "*", SearchOption.AllDirectories).ToArray();
            foreach (string file in files)
            {
                FileInfo info = new(file);
                bytes += info.Length;
                newest = Math.Max(newest, info.LastWriteTimeUtc.Ticks);
            }
        }
        return (bytes, newest);
    }

    private static string Sha256Of(string path)
    {
        using FileStream input = File.OpenRead(path);
        return Convert.ToHexString(SHA256.HashData(input)).ToLowerInvariant();
    }

    // ---- copying a folder -------------------------------------------------

    // What the game reads out of its content folder (game_data_root): the XEX,
    // the disc's data/, and the dashboard update the game mounts as update:\.
    // Everything else in the player's folder is theirs — this repository, a
    // downloads folder, another game — and copying it in would fill the one
    // folder RecompLauncher backs up with files the game never opens. It also
    // keeps a stray file out: a folder holding a Windows-reserved name (nul,
    // say) would otherwise fail the copy on a name the game has no use for.
    private static readonly string[] GameEntries = ["default.xex", "data", "$SystemUpdate"];

    /// <summary>The game's entries in the player's folder, the ones that exist.</summary>
    private static string[] GamePaths(string source) => GameEntries
        .Select(name => Path.Combine(source, name))
        .Where(name => File.Exists(name) || Directory.Exists(name))
        .ToArray();

    private static void CopyContents(string source, string folder, StepLog progress)
    {
        Directory.CreateDirectory(folder);
        string[] entries = GamePaths(source);
        var plan = entries
            .Select(entry => new RootItem(Path.GetFileName(entry), Directory.Exists(entry),
                SubtreeBytes(entry)))
            .ToList();
        var tracked = new ExtractionProgress(plan);
        tracked.Changed += _ => progress.Track(tracked);
        foreach (string entry in entries)
            CopyEntry(source, entry, folder, tracked);
    }

    private static void CopyEntry(string source, string from, string to, ExtractionProgress tracked)
    {
        string relative = Path.GetRelativePath(source, from).Replace('\\', '/');
        string target = Path.Combine(to, Path.GetFileName(from));
        if (Directory.Exists(from))
        {
            Directory.CreateDirectory(target);
            tracked.SetPhase("Copying " + Path.GetFileName(from));
            foreach (string child in Directory.EnumerateFileSystemEntries(from))
                CopyEntry(source, child, target, tracked);
            return;
        }

        long size = new FileInfo(from).Length;
        using (FileStream input = File.OpenRead(from))
        using (FileStream output = File.Create(target))
        {
            byte[] buffer = new byte[1 << 20];
            long written = 0;
            int read;
            while ((read = input.Read(buffer)) > 0)
            {
                output.Write(buffer, 0, read);
                written += read;
                tracked.OnFileChunk(relative, written, size);
            }
        }
        tracked.OnFileCompleted(relative, size);
    }

    private static long SubtreeBytes(string entry)
    {
        if (!Directory.Exists(entry)) return new FileInfo(entry).Length;
        return Directory.EnumerateFiles(entry, "*", SearchOption.AllDirectories)
            .Sum(file => new FileInfo(file).Length);
    }

    /// <summary>
    /// Turns ExtractionProgress into <c>progress</c> lines, one per whole
    /// percent, so a 6.3 GB copy prints a handful of lines instead of one per
    /// chunk.
    /// </summary>
    private sealed class StepLog
    {
        private readonly TextWriter _output;
        private readonly TextWriter _errors;
        private int _lastPercent = -1;

        public StepLog(TextWriter output, TextWriter? errors = null)
        {
            _output = output;
            _errors = errors ?? output;
        }

        /// <summary>One line per whole percent of an extraction or a copy.</summary>
        public void Track(ExtractionProgress progress)
        {
            int percent = (int)Math.Floor(progress.Percent);
            if (percent == _lastPercent) return;
            _lastPercent = percent;
            Write(progress.Percent / 100.0, progress.Phase);
        }

        public void Write(double fraction, string text)
        {
            fraction = Math.Clamp(fraction, 0.0, 1.0);
            _output.WriteLine("progress " +
                fraction.ToString("0.00", CultureInfo.InvariantCulture) + " " + text);
            _output.Flush();
        }

        /// <summary>The row Easy Setup reopens, with the reason the copy is wrong.</summary>
        public int WrongInput(string reason)
        {
            _errors.WriteLine("wrong-input game " + reason);
            Write(1.0, reason);
            return 1;
        }
    }
}
