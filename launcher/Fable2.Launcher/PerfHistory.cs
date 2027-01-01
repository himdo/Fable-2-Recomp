// PerfHistory.cs - the stored performance sessions: listing, pinning,
// deleting, comparing two of them, and packing one up for a bug report.
//
// The game writes the sessions to <data>/perf/sessions/<yyyyMMdd-HHmmss>/ and
// deletes the oldest itself ([perf] session_keep, a 500 MB cap); a session
// with a "pinned" file in its folder is never deleted
// (src/core/fable2_perf_metrics.h, SessionsToDelete). The launcher only reads
// them, pins them and deletes the ones the player asks it to.
//
// Platform-neutral (no Avalonia), so tests/Fable2.Launcher.ConfigTests can use it.
using System.Globalization;
using System.IO;
using System.IO.Compression;
using System.Text;
using System.Text.RegularExpressions;

namespace Fable2Launcher;

/// <summary>One setting that differs between two sessions; null where a session didn't have it.</summary>
public sealed record SettingDifference(string Key, string? A, string? B);

public enum PerfChange { Same, Better, Worse, Unknown }

/// <summary>One number of a comparison. <see cref="DeltaShare"/> is B against A (0.1 = 10% higher).</summary>
public sealed record PerfMetricDelta(string Id, double? A, double? B, double? DeltaShare, PerfChange Change);

public sealed class PerfComparison
{
    /// <summary>The gameplay numbers were compared; false: all frames (too little gameplay).</summary>
    public bool UsesGameplay;
    public List<PerfMetricDelta> Metrics = new();
    /// <summary>How B did against A, by average FPS (by the 1% low when the average is a tie).</summary>
    public PerfChange Overall = PerfChange.Unknown;
    public List<SettingDifference> Differences = new();
    public bool SameSettings => Differences.Count == 0;
    public bool DifferentPc;
    public bool DifferentVersion;
    /// <summary>One ran on D3D12, the other on Vulkan. False when a session doesn't say.</summary>
    public bool DifferentRenderer;
    /// <summary>A session has under <see cref="PerfHistory.ShortSessionSeconds"/> of the frames compared.</summary>
    public bool Short;
}

/// <summary>One line of the overview table: a session and its numbers (null when it has none).</summary>
public sealed record PerfOverviewRow(PerfSessionInfo Session, PerfSummary? Summary)
{
    /// <summary>The gameplay numbers, or every frame's when the session had no gameplay.</summary>
    public PerfStats? Stats => Summary is null ? null : PerfHistory.Headline(Summary);
    /// <summary>The game didn't finish the session, so the numbers were worked out from frames.csv.</summary>
    public bool FromFrames => Summary?.FromFrames == true;
}

public static class PerfHistory
{
    public const string PinnedFile = "pinned";
    /// <summary>A change smaller than this is noise between two runs of the same thing.</summary>
    public const double NoiseShare = 0.03;
    /// <summary>Under this, stutters per minute are the same.</summary>
    public const double StutterNoisePerMin = 0.5;
    /// <summary>Under this many seconds of gameplay a session's numbers say little.</summary>
    public const double ShortSessionSeconds = 60.0;

    private static readonly Regex NamePattern = new(@"^\d{8}-\d{6}(_\d+)?$", RegexOptions.Compiled);

    /// <summary>The folder the game writes sessions to: the data folder (RECOMPLAUNCHER_DATA, or the
    /// game's own folder, as src/core/fable2_data_root.h decides), then perf/sessions.</summary>
    public static string SessionsFolder(string gameDirectory)
    {
        string? data = Environment.GetEnvironmentVariable("RECOMPLAUNCHER_DATA");
        string root = string.IsNullOrEmpty(data) ? gameDirectory : data;
        return Path.Combine(root, "perf", "sessions");
    }

    /// <summary>The game's log folder, next to the sessions.</summary>
    public static string LogsFolder(string gameDirectory)
    {
        string? data = Environment.GetEnvironmentVariable("RECOMPLAUNCHER_DATA");
        string root = string.IsNullOrEmpty(data) ? gameDirectory : data;
        return Path.Combine(root, "logs");
    }

    public static bool IsSessionName(string name) => NamePattern.IsMatch(name);

    /// <summary>The start time in a session folder's name (yyyyMMdd-HHmmss).</summary>
    public static DateTime? TimeFromName(string name) =>
        name.Length >= 15 && DateTime.TryParseExact(name[..15], "yyyyMMdd-HHmmss", CultureInfo.InvariantCulture,
            DateTimeStyles.AssumeLocal, out DateTime time)
            ? time
            : null;

    /// <summary>The stored sessions, newest first. Folders that aren't sessions are left out.</summary>
    public static List<PerfSessionInfo> List(string sessionsFolder)
    {
        var sessions = new List<PerfSessionInfo>();
        if (!Directory.Exists(sessionsFolder)) return sessions;
        foreach (string folder in Directory.EnumerateDirectories(sessionsFolder))
            if (IsSessionName(Path.GetFileName(folder))) sessions.Add(PerfSessionReader.Read(folder));
        sessions.Sort((a, b) => string.CompareOrdinal(b.Name, a.Name));
        return sessions;
    }

    /// <summary>The newest stored session, or null; reads only that one.</summary>
    public static PerfSessionInfo? Newest(string sessionsFolder)
    {
        if (!Directory.Exists(sessionsFolder)) return null;
        string? newest = Directory.EnumerateDirectories(sessionsFolder)
            .Where(folder => IsSessionName(Path.GetFileName(folder)))
            .MaxBy(folder => Path.GetFileName(folder), StringComparer.Ordinal);
        return newest is null ? null : PerfSessionReader.Read(newest);
    }

    /// <summary>A pinned session is kept when the game deletes old ones.</summary>
    public static void SetPinned(PerfSessionInfo session, bool pinned)
    {
        string file = Path.Combine(session.Folder, PinnedFile);
        if (pinned) File.WriteAllText(file, "");
        else if (File.Exists(file)) File.Delete(file);
        session.Pinned = pinned;
    }

    /// <summary>Deletes a session folder, and only one: it must be a session-named folder
    /// directly inside <paramref name="sessionsFolder"/>.</summary>
    public static void Delete(string sessionsFolder, PerfSessionInfo session)
    {
        string folder = Path.GetFullPath(session.Folder);
        string? parent = Path.GetDirectoryName(folder.TrimEnd(Path.DirectorySeparatorChar, Path.AltDirectorySeparatorChar));
        string expected = Path.GetFullPath(sessionsFolder).TrimEnd(Path.DirectorySeparatorChar, Path.AltDirectorySeparatorChar);
        if (parent is null || !string.Equals(parent, expected, StringComparison.OrdinalIgnoreCase)
            || !IsSessionName(Path.GetFileName(folder)))
            throw new InvalidOperationException($"Not a session folder: {session.Folder}");
        Directory.Delete(folder, recursive: true);
    }

    /// <summary>The session's summary: the game's own, or worked out from frames.csv when the
    /// game never finished the session. Null when there is neither.</summary>
    public static PerfSummary? Summary(PerfSessionInfo session, PerfFrames? frames)
    {
        if (session.Summary is not null) return session.Summary;
        if (frames is null || frames.Count == 0) return null;
        return PerfMetrics.Summarize(frames, session.TargetMs);
    }

    /// <summary>The headline numbers of a summary: its gameplay ones, or every frame's when it had no gameplay.</summary>
    public static PerfStats Headline(PerfSummary summary) =>
        summary.Gameplay.Frames > 0 ? summary.Gameplay : summary.All;

    // ---- The overview: every session in one table ----

    /// <summary>The overview's columns, as locale keys, in order.</summary>
    public static readonly IReadOnlyList<string> OverviewColumns =
    [
        "Launcher_PerfColumnSession",
        "Launcher_PerfColumnVersion",
        "Launcher_PerfColumnRenderer",
        "Launcher_PerfColumnGameWorld",
        "Launcher_PerfAverageFps",
        "Launcher_PerfLow1",
        "Launcher_PerfLow01",
        "Launcher_PerfStuttersPerMin",
        "Launcher_PerfPacing",
        "Launcher_PerfColumnLimitedBy",
        "Launcher_PerfColumnSettings",
    ];

    /// <summary>The first column of numbers (right-aligned) and the one after the last.</summary>
    public const int OverviewFirstNumberColumn = 3, OverviewEndNumberColumn = 9;

    /// <summary>Every readable session in the order given, with its numbers. A session the game didn't
    /// finish has no summary of its own, so <paramref name="loadFrames"/> reads its frames.csv; it is
    /// called for those sessions only, and null from it means the row has no numbers.</summary>
    public static List<PerfOverviewRow> Overview(IEnumerable<PerfSessionInfo> sessions, Func<PerfSessionInfo, PerfFrames?> loadFrames) =>
        sessions.Where(session => session.Error is null)
            .Select(session => new PerfOverviewRow(session, session.Summary ?? Summary(session, loadFrames(session))))
            .ToList();

    /// <summary>The release the session was played on; a build made on the player's own PC has none.</summary>
    public static string VersionText(PerfSessionInfo session) =>
        session.Version.Length > 0 ? session.Version : Text("Launcher_PerfLocalBuild");

    /// <summary>Render scale, output size and frame limit: the settings that move the frame rate most.</summary>
    public static string ShortSettings(PerfSessionInfo session)
    {
        string Get(string key) => session.SettingText(key);
        string limit = Get("frame_limit") == "0" ? Text("Launcher_PerfNoLimit") : Get("frame_limit");
        return Text("Launcher_PerfOverviewSettings", Get("resolution_scale"), Get("window_width"), Get("window_height"), limit);
    }

    /// <summary>One row's cells, in <see cref="OverviewColumns"/> order. <paramref name="when"/> is the
    /// session's date as the caller writes it; a session worked out from its frames gets a " *".</summary>
    public static string[] OverviewCells(PerfOverviewRow row, string when)
    {
        PerfStats? stats = row.Stats;
        return
        [
            row.FromFrames ? when + " *" : when,
            VersionText(row.Session),
            row.Session.Renderer.Length > 0 ? row.Session.Renderer : "—",
            stats is null ? "—" : Duration(stats.Seconds),
            Number(stats?.AvgFps),
            Number(stats?.Low1Fps),
            Number(stats?.Low01Fps),
            Number(stats?.StuttersPerMin),
            Percent(stats?.PacingShare),
            row.Summary is null ? "—" : LimitedByText(row.Summary.LimitedBy),
            ShortSettings(row.Session),
        ];
    }

    /// <summary>The overview as a Markdown table, to paste into a message or an issue.</summary>
    public static string OverviewMarkdown(IReadOnlyList<PerfOverviewRow> rows)
    {
        static string Escape(string cell) => cell.Replace("|", "\\|", StringComparison.Ordinal);
        var text = new StringBuilder();
        text.Append("### ").Append(Text("Launcher_PerfOverviewMarkdownTitle")).Append("\n\n");
        text.Append("| ").Append(string.Join(" | ", OverviewColumns.Select(key => Escape(Text(key))))).Append(" |\n");
        text.Append('|');
        for (int column = 0; column < OverviewColumns.Count; ++column)
            text.Append(column >= OverviewFirstNumberColumn && column < OverviewEndNumberColumn ? "---:|" : "---|");
        text.Append('\n');
        foreach (PerfOverviewRow row in rows)
        {
            string when = row.Session.Start?.ToString("yyyy-MM-dd HH:mm", CultureInfo.InvariantCulture) ?? row.Session.Name;
            text.Append("| ").Append(string.Join(" | ", OverviewCells(row, when).Select(Escape))).Append(" |\n");
        }
        text.Append('\n').Append(Text("Launcher_PerfOverviewNote")).Append('\n');
        if (rows.Any(row => row.FromFrames)) text.Append('\n').Append(Text("Launcher_PerfOverviewFromFrames")).Append('\n');
        return text.ToString();
    }

    // ---- Settings ----

    /// <summary>A TOML file's values as "section.key" (root keys bare), comments removed.</summary>
    public static Dictionary<string, string> FlattenToml(string text)
    {
        var values = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        string section = "";
        foreach (string raw in text.Split('\n'))
        {
            string line = StripComment(raw).Trim();
            if (line.Length == 0) continue;
            if (line.StartsWith('['))
            {
                section = line.Trim('[', ']', ' ');
                continue;
            }
            int equals = line.IndexOf('=');
            if (equals <= 0) continue;
            string key = line[..equals].Trim();
            values[section.Length > 0 ? section + "." + key : key] = line[(equals + 1)..].Trim();
        }
        return values;
    }

    private static string StripComment(string line)
    {
        char quote = '\0';
        for (int i = 0; i < line.Length; ++i)
        {
            char c = line[i];
            if (quote != '\0')
            {
                if (c == '\\' && quote == '"') ++i;
                else if (c == quote) quote = '\0';
            }
            else if (c is '"' or '\'') quote = c;
            else if (c == '#') return line[..i];
        }
        return line;
    }

    /// <summary>Every setting the game had: fable_2.toml's keys, the values the game reported
    /// (which include defaults the file leaves out), and fable2_config.toml's as "section.key".</summary>
    public static Dictionary<string, string> AllSettings(PerfSessionInfo session)
    {
        var all = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        if (session.SettingsFiles.TryGetValue("fable_2.toml", out string? sdk))
            foreach ((string key, string value) in FlattenToml(sdk))
                // Those the report already has under the launcher's names.
                if (!GraphicsSettings.EngineNames.ContainsKey(key)) all[key] = value;
        foreach ((string key, string value) in session.Settings)
            all[key] = Unquote(value);
        if (session.SettingsFiles.TryGetValue("fable2_config.toml", out string? recomp))
            foreach ((string key, string value) in FlattenToml(recomp)) all[key] = value;
        // The same value written two ways ("3" in the report, 3 in a file) is the same.
        foreach (string key in all.Keys.ToList()) all[key] = Unquote(all[key]);
        foreach (string key in session.SettingsChanged.Keys) all[key] = session.SettingText(key);
        return all;
    }

    private static string Unquote(string value) =>
        value.Length >= 2 && value[0] == '"' && value[^1] == '"' ? value[1..^1] : value;

    /// <summary>The settings that differ between two sessions, sorted by key.</summary>
    public static List<SettingDifference> DiffSettings(PerfSessionInfo a, PerfSessionInfo b)
    {
        Dictionary<string, string> left = AllSettings(a), right = AllSettings(b);
        var differences = new List<SettingDifference>();
        foreach (string key in left.Keys.Union(right.Keys, StringComparer.OrdinalIgnoreCase)
                     .OrderBy(k => k, StringComparer.OrdinalIgnoreCase))
        {
            left.TryGetValue(key, out string? l);
            right.TryGetValue(key, out string? r);
            if (!string.Equals(l, r, StringComparison.Ordinal)) differences.Add(new SettingDifference(key, l, r));
        }
        return differences;
    }

    // ---- Comparing two sessions ----

    /// <summary>Session B against session A.</summary>
    public static PerfComparison Compare(PerfSessionInfo a, PerfSummary sa, PerfSessionInfo b, PerfSummary sb)
    {
        var comparison = new PerfComparison
        {
            UsesGameplay = sa.Gameplay.Seconds >= ShortSessionSeconds / 2 && sb.Gameplay.Seconds >= ShortSessionSeconds / 2,
            Differences = DiffSettings(a, b),
            DifferentPc = !string.Equals(a.Pc.Cpu, b.Pc.Cpu, StringComparison.Ordinal) || a.Pc.RamMb != b.Pc.RamMb
                          || !string.Equals(a.Pc.Os, b.Pc.Os, StringComparison.Ordinal),
            DifferentVersion = !string.Equals(a.Version, b.Version, StringComparison.Ordinal),
            DifferentRenderer = a.Renderer.Length > 0 && b.Renderer.Length > 0
                                && !string.Equals(a.Renderer, b.Renderer, StringComparison.Ordinal),
        };
        PerfStats left = comparison.UsesGameplay ? sa.Gameplay : sa.All;
        PerfStats right = comparison.UsesGameplay ? sb.Gameplay : sb.All;
        comparison.Short = left.Seconds < ShortSessionSeconds || right.Seconds < ShortSessionSeconds;

        PerfMetricDelta fps = Relative("avg_fps", left.AvgFps, right.AvgFps);
        PerfMetricDelta low1 = Relative("low1_fps", left.Low1Fps, right.Low1Fps);
        comparison.Metrics.Add(fps);
        comparison.Metrics.Add(low1);
        comparison.Metrics.Add(Relative("low01_fps", left.Low01Fps, right.Low01Fps));
        comparison.Metrics.Add(Absolute("stutters_per_min", left.StuttersPerMin, right.StuttersPerMin,
            StutterNoisePerMin, higherIsBetter: false));
        comparison.Metrics.Add(Absolute("pacing_share", left.PacingShare, right.PacingShare, NoiseShare,
            higherIsBetter: true));
        comparison.Overall = fps.Change == PerfChange.Same && low1.Change != PerfChange.Unknown ? low1.Change : fps.Change;
        return comparison;
    }

    // Higher is better; a change under NoiseShare of A is the same.
    private static PerfMetricDelta Relative(string id, double? a, double? b)
    {
        if (a is not double left || b is not double right || left <= 0)
            return new PerfMetricDelta(id, a, b, null, PerfChange.Unknown);
        double delta = (right - left) / left;
        PerfChange change = Math.Abs(delta) < NoiseShare ? PerfChange.Same
            : delta > 0 ? PerfChange.Better : PerfChange.Worse;
        return new PerfMetricDelta(id, a, b, delta, change);
    }

    private static PerfMetricDelta Absolute(string id, double? a, double? b, double noise, bool higherIsBetter)
    {
        if (a is not double left || b is not double right)
            return new PerfMetricDelta(id, a, b, null, PerfChange.Unknown);
        double delta = right - left;
        PerfChange change = Math.Abs(delta) < noise ? PerfChange.Same
            : (delta > 0) == higherIsBetter ? PerfChange.Better : PerfChange.Worse;
        return new PerfMetricDelta(id, a, b, left > 0 ? delta / left : null, change);
    }

    // ---- Sharing ----

    /// <summary>The game log written during the session: the first one last written after it
    /// started (the game writes its log until it exits). Null when there is none.</summary>
    public static string? FindLog(string logsFolder, PerfSessionInfo session)
    {
        if (session.Start is not DateTime start || !Directory.Exists(logsFolder)) return null;
        return new DirectoryInfo(logsFolder).EnumerateFiles("*.log")
            .Where(file => file.LastWriteTime >= start.AddSeconds(-5))
            .OrderBy(file => file.LastWriteTime)
            .Select(file => file.FullName)
            .FirstOrDefault();
    }

    /// <summary><paramref name="text"/> with every given name (a user name, a PC name, a
    /// profile folder) replaced by &lt;user&gt;. Names are matched whole and in any case.</summary>
    public static string Scrub(string text, IEnumerable<string?> names)
    {
        foreach (string name in names.Where(n => !string.IsNullOrWhiteSpace(n) && n!.Length >= 2)
                     .Select(n => n!).Distinct(StringComparer.OrdinalIgnoreCase).OrderByDescending(n => n.Length))
        {
            text = Regex.Replace(text, @"(?<![A-Za-z0-9])" + Regex.Escape(name) + @"(?![A-Za-z0-9])", "<user>",
                RegexOptions.IgnoreCase | RegexOptions.CultureInvariant);
        }
        return text;
    }

    /// <summary>The names <see cref="Scrub"/> takes out on this PC: the user and the PC's name.</summary>
    public static IReadOnlyList<string?> LocalNames() =>
        [Environment.UserName, Environment.MachineName];

    /// <summary>Packs a session and its game log into a zip, with the given names taken out of
    /// the text files. Returns the names of the files it holds.</summary>
    public static List<string> Export(PerfSessionInfo session, string? logPath, string zipPath, IEnumerable<string?> names)
    {
        List<string?> scrub = names.ToList();
        var entries = new List<string>();
        string temporary = zipPath + ".tmp";
        using (var zip = new ZipArchive(File.Create(temporary), ZipArchiveMode.Create))
        {
            foreach (string file in Directory.EnumerateFiles(session.Folder).OrderBy(f => f, StringComparer.Ordinal))
            {
                string name = Path.GetFileName(file);
                if (name == PinnedFile) continue;
                Add(zip, session.Name + "/" + name, file, scrub);
                entries.Add(session.Name + "/" + name);
            }
            if (logPath is not null && File.Exists(logPath))
            {
                string name = session.Name + "/logs/" + Path.GetFileName(logPath);
                Add(zip, name, logPath, scrub);
                entries.Add(name);
            }
        }
        File.Move(temporary, zipPath, overwrite: true);
        return entries;
    }

    private static void Add(ZipArchive zip, string entryName, string path, IReadOnlyList<string?> names)
    {
        ZipArchiveEntry entry = zip.CreateEntry(entryName, CompressionLevel.Optimal);
        using Stream output = entry.Open();
        string extension = Path.GetExtension(path).ToLowerInvariant();
        if (extension is ".json" or ".log" or ".txt" or ".toml")
        {
            // The game may still be writing its log; share the read.
            using var stream = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite);
            using var reader = new StreamReader(stream, Encoding.UTF8);
            byte[] bytes = new UTF8Encoding(false).GetBytes(Scrub(reader.ReadToEnd(), names));
            output.Write(bytes);
        }
        else
        {
            using var input = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite);
            input.CopyTo(output);
        }
    }

    // ---- Text ----

    /// <summary>A localized string with its {0}-style values filled in. Always use this
    /// rather than Localization.GetText with string values: GetText(id, "a", "b") picks
    /// the overload whose second parameter is the locale.</summary>
    public static string Text(string id, params object[] args) =>
        Localization.GetText(id, Localization.CurrentLocale, args);

    public static string Number(double? value, string format = "0.0") =>
        value is double v ? v.ToString(format, CultureInfo.InvariantCulture) : "—";

    public static string Percent(double? share) =>
        share is double v ? (v * 100).ToString("0", CultureInfo.InvariantCulture) + "%" : "—";

    /// <summary>The localized words for a "limited by" id.</summary>
    public static string LimitedByText(string id) => id switch
    {
        "cap" => Text("Launcher_PerfLimitedByCap"),
        "gpu" => Text("Launcher_PerfLimitedByGpu"),
        "game" => Text("Launcher_PerfLimitedByGame"),
        "shaders" => Text("Launcher_PerfLimitedByShaders"),
        "mixed" => Text("Launcher_PerfLimitedByMixed"),
        _ => "—",
    };

    /// <summary>The advice that goes with a "limited by" id.</summary>
    public static string LimitedByAdvice(string id) => id switch
    {
        "cap" => Text("Launcher_PerfAdviceCap"),
        "gpu" => Text("Launcher_PerfAdviceGpu"),
        "game" => Text("Launcher_PerfAdviceGame"),
        "shaders" => Text("Launcher_PerfAdviceShaders"),
        "mixed" => Text("Launcher_PerfAdviceMixed"),
        _ => "",
    };

    public static string Duration(double seconds)
    {
        var span = TimeSpan.FromSeconds(Math.Max(0, seconds));
        return span.TotalHours >= 1
            ? $"{(int)span.TotalHours}:{span.Minutes:00}:{span.Seconds:00}"
            : $"{span.Minutes}:{span.Seconds:00}";
    }

    /// <summary>The session as a Markdown table, for a bug report or a message.</summary>
    public static string SummaryMarkdown(PerfSessionInfo session, PerfSummary summary)
    {
        string when = session.Start?.ToString("yyyy-MM-dd HH:mm", CultureInfo.InvariantCulture) ?? session.Name;
        var text = new StringBuilder();
        text.Append("### ").Append(Text("Launcher_PerfMarkdownTitle", when,
            Duration(summary.All.Seconds))).Append('\n');
        if (!session.Complete) text.Append('\n').Append(Text("Launcher_PerfUnfinished")).Append('\n');
        text.Append('\n');
        text.Append("| | ").Append(Text("Launcher_PerfGameplay")).Append(" | ")
            .Append(Text("Launcher_PerfAllFrames")).Append(" |\n|---|---|---|\n");
        void Row(string key, Func<PerfStats, string> value) =>
            text.Append("| ").Append(Text(key)).Append(" | ").Append(value(summary.Gameplay))
                .Append(" | ").Append(value(summary.All)).Append(" |\n");
        Row("Launcher_PerfAverageFps", s => Number(s.AvgFps));
        Row("Launcher_PerfLow1", s => Number(s.Low1Fps));
        Row("Launcher_PerfLow01", s => Number(s.Low01Fps));
        Row("Launcher_PerfStuttersPerMin", s => Number(s.StuttersPerMin));
        Row("Launcher_PerfPacing", s => Percent(s.PacingShare));
        Row("Launcher_PerfTime", s => Duration(s.Seconds));
        text.Append('\n').Append(Text("Launcher_PerfLimitedByLine", LimitedByText(summary.LimitedBy)))
            .Append("  \n");
        text.Append(Text("Launcher_PerfPcLine", session.Pc.Cpu,
            session.Pc.LogicalCores.ToString(CultureInfo.InvariantCulture),
            (session.Pc.RamMb / 1024.0).ToString("0", CultureInfo.InvariantCulture), session.Pc.Os)).Append("  \n");
        text.Append(Text("Launcher_PerfSettingsLine", SettingsLine(session))).Append('\n');
        return text.ToString();
    }

    /// <summary>The settings that matter most for speed, in one line.</summary>
    public static string SettingsLine(PerfSessionInfo session)
    {
        string Get(string key) => session.SettingText(key);
        var parts = new List<string>
        {
            session.Renderer.Length > 0 ? session.Renderer : "?",
            Get("resolution_scale") + "×",
            Get("window_width") + "×" + Get("window_height"),
            "vsync " + Get("vsync"),
            "frame_limit " + Get("frame_limit"),
        };
        if (session.Version.Length > 0) parts.Add(session.Version);
        return string.Join(" · ", parts);
    }
}
