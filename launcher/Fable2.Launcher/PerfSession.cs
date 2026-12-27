// PerfSession.cs - reads one performance session the game wrote, and the
// maths behind its numbers.
//
// The game's session log (src/core/fable2_perf_session.h,
// docs/feature/perf_session_log/) writes a folder per play session:
//
//   session.json  the PC, the settings, and (once the game has closed) a summary;
//   frames.csv    one row per game frame;
//   seconds.csv   one row per second.
//
// A session the game finished has its summary in session.json, which is what
// the launcher shows. A session cut short (a crash, a kill) has none, so
// PerfMetrics works it out again from frames.csv. PerfMetrics is a port of
// src/core/fable2_perf_metrics.h and must give the same numbers: the launcher
// tests check it against the same cases as tests/native/test_perf_metrics.cpp.
//
// Platform-neutral (no Avalonia), so tests/Fable2.Launcher.ConfigTests can use it.
using System.Globalization;
using System.IO;
using System.Text.Json;

namespace Fable2Launcher;

/// <summary>Numbers over a set of frames. Null means "not enough frames to say".</summary>
public sealed class PerfStats
{
    public long Frames;
    public double Seconds;
    public double? AvgFps;
    public double? Low1Fps;
    public double? Low01Fps;
    public double? P50Ms;
    public double? P99Ms;
    public double? MaxMs;
    public double? StddevMs;
    public long Stutters;
    public double? StuttersPerMin;
    /// <summary>The share of the time spent in stutter frames.</summary>
    public double? StutterTimeShare;
    /// <summary>The share of the frames on the rhythm the game ran at (null without a frame limit).</summary>
    public double? PacingShare;
}

/// <summary>Mean milliseconds per gameplay frame in the sections that say what the game waited for.</summary>
public sealed class PerfZones
{
    public double FrameMs;
    public double Limiter;
    public double RegWait;
    public double FenceWait;
    public double Idle;
    public double PipelineWait;
}

public sealed class PerfSummary
{
    /// <summary>The frame limit's frame time; null for no limit.</summary>
    public double? TargetMs;
    public long FramesDropped;
    public PerfStats All = new();
    public PerfStats Gameplay = new();
    public PerfZones GameplayZones = new();
    /// <summary>"cap", "gpu", "game", "shaders", "mixed", or "" for no frames.</summary>
    public string LimitedBy = "";
    /// <summary>True when the launcher worked this out from frames.csv (the game never finished the session).</summary>
    public bool FromFrames;
}

public sealed class PerfPc
{
    public string Os = "";
    public string Cpu = "";
    public int LogicalCores;
    public int PerformanceCores;
    public int EfficiencyCores;
    public long RamMb;
}

/// <summary>One session folder as session.json describes it.</summary>
public sealed class PerfSessionInfo
{
    public string Name = "";
    public string Folder = "";
    public DateTime? Start;
    public DateTime? End;
    /// <summary>The game finished the session (closed normally).</summary>
    public bool Complete;
    public string Version = "";
    public string Renderer = "";
    public PerfPc Pc = new();
    /// <summary>The key settings, as the game started with them (sessions from before
    /// "settings_changed" existed have them as they were at the end).</summary>
    public Dictionary<string, string> Settings = new(StringComparer.OrdinalIgnoreCase);
    /// <summary>The key settings that changed while the game ran, with the last other value they had.</summary>
    public Dictionary<string, string> SettingsChanged = new(StringComparer.OrdinalIgnoreCase);
    /// <summary>The raw text of fable2_config.toml and fable_2.toml at the start of the session.</summary>
    public Dictionary<string, string> SettingsFiles = new(StringComparer.OrdinalIgnoreCase);
    public PerfSummary? Summary;
    public bool Pinned;
    public long Bytes;
    /// <summary>Why session.json could not be read; null when it could.</summary>
    public string? Error;

    /// <summary>A key setting as text: "60", "60 → 0" when it changed while the game ran, "?" when unknown.</summary>
    public string SettingText(string key)
    {
        string text = Settings.TryGetValue(key, out string? value) && value.Length > 0 ? value : "?";
        return SettingsChanged.TryGetValue(key, out string? changed) ? $"{text} → {changed}" : text;
    }

    /// <summary>The frame limit's frame time from the settings: what the game measured pacing against.
    /// 0 when the limit changed while the game ran.</summary>
    public double TargetMs =>
        !SettingsChanged.ContainsKey("frame_limit")
        && Settings.TryGetValue("frame_limit", out string? limit)
        && int.TryParse(limit, NumberStyles.Integer, CultureInfo.InvariantCulture, out int fps) && fps > 0
            ? 1000.0 / fps
            : 0.0;
}

/// <summary>The rows of frames.csv, one array per column.</summary>
public sealed class PerfFrames
{
    public int Count;
    public double[] TMs = [];
    public double[] FrameMs = [];
    public double[] IdleMs = [];
    public double[] RegWaitMs = [];
    public double[] LimiterMs = [];
    public double[] FenceWaitMs = [];
    public double[] PipelineWaitMs = [];
    public int[] Shaders = [];
    public int[] Pipelines = [];
    /// <summary>'G' gameplay, 'M' menu, 'O' front end or loading, 'P' photo mode.</summary>
    public char[] State = [];

    public static PerfFrames Load(string path)
    {
        using var reader = new StreamReader(path);
        return Parse(reader);
    }

    /// <summary>Reads frames.csv by its header's column names. A line that doesn't parse
    /// (the last one, when the game was killed mid-write) is skipped.</summary>
    public static PerfFrames Parse(TextReader reader)
    {
        var frames = new PerfFrames();
        string? header = reader.ReadLine();
        if (header is null) return frames;
        string[] names = header.Split(',');
        int Column(string name) => Array.IndexOf(names, name);
        int t = Column("t_ms"), frame = Column("frame_ms"), idle = Column("idle_ms"),
            regWait = Column("reg_wait_ms"), limiter = Column("limiter_ms"), fence = Column("fence_wait_ms"),
            pipeline = Column("pipeline_wait_ms"), shaders = Column("shaders"), pipelines = Column("pipelines"),
            state = Column("state");
        if (t < 0 || frame < 0) return frames;

        var ts = new List<double>(); var frameMs = new List<double>(); var idleMs = new List<double>();
        var regWaitMs = new List<double>(); var limiterMs = new List<double>(); var fenceMs = new List<double>();
        var pipelineMs = new List<double>(); var shaderCounts = new List<int>(); var pipelineCounts = new List<int>();
        var states = new List<char>();
        string? line;
        while ((line = reader.ReadLine()) is not null)
        {
            string[] cells = line.Split(',');
            if (cells.Length != names.Length) continue;
            if (!TryNumber(cells, t, out double tValue) || !TryNumber(cells, frame, out double frameValue)) continue;
            ts.Add(tValue);
            frameMs.Add(frameValue);
            idleMs.Add(Number(cells, idle));
            regWaitMs.Add(Number(cells, regWait));
            limiterMs.Add(Number(cells, limiter));
            fenceMs.Add(Number(cells, fence));
            pipelineMs.Add(Number(cells, pipeline));
            shaderCounts.Add((int)Number(cells, shaders));
            pipelineCounts.Add((int)Number(cells, pipelines));
            states.Add(state >= 0 && cells[state].Length == 1 ? cells[state][0] : 'O');
        }
        frames.Count = ts.Count;
        frames.TMs = ts.ToArray();
        frames.FrameMs = frameMs.ToArray();
        frames.IdleMs = idleMs.ToArray();
        frames.RegWaitMs = regWaitMs.ToArray();
        frames.LimiterMs = limiterMs.ToArray();
        frames.FenceWaitMs = fenceMs.ToArray();
        frames.PipelineWaitMs = pipelineMs.ToArray();
        frames.Shaders = shaderCounts.ToArray();
        frames.Pipelines = pipelineCounts.ToArray();
        frames.State = states.ToArray();
        return frames;
    }

    private static bool TryNumber(string[] cells, int index, out double value) =>
        double.TryParse(cells[index], NumberStyles.Float, CultureInfo.InvariantCulture, out value);

    private static double Number(string[] cells, int index) =>
        index >= 0 && TryNumber(cells, index, out double value) ? value : 0.0;
}

public static class PerfSessionReader
{
    /// <summary>Reads a session folder's session.json. Never throws: a file that can't be
    /// read gives an entry with <see cref="PerfSessionInfo.Error"/> set, so it can still be
    /// listed and deleted.</summary>
    public static PerfSessionInfo Read(string folder)
    {
        var info = new PerfSessionInfo
        {
            Name = Path.GetFileName(folder.TrimEnd(Path.DirectorySeparatorChar, Path.AltDirectorySeparatorChar)),
            Folder = folder,
            Pinned = File.Exists(Path.Combine(folder, PerfHistory.PinnedFile)),
        };
        try
        {
            foreach (string file in Directory.EnumerateFiles(folder))
                info.Bytes += new FileInfo(file).Length;
        }
        catch (Exception exception) when (exception is IOException or UnauthorizedAccessException)
        {
        }
        info.Start = PerfHistory.TimeFromName(info.Name);
        try
        {
            using JsonDocument document = JsonDocument.Parse(File.ReadAllText(Path.Combine(folder, "session.json")));
            Fill(info, document.RootElement);
        }
        catch (Exception exception) when (exception is IOException or UnauthorizedAccessException
                                              or JsonException or InvalidOperationException)
        {
            info.Error = exception.Message;
        }
        return info;
    }

    public static void Fill(PerfSessionInfo info, JsonElement root)
    {
        info.Complete = root.TryGetProperty("complete", out JsonElement complete) && complete.ValueKind == JsonValueKind.True;
        if (Time(root, "start") is DateTime start) info.Start = start;
        info.End = Time(root, "end");
        if (root.TryGetProperty("build", out JsonElement build))
        {
            info.Version = Text(build, "version");
            info.Renderer = Text(build, "renderer");
        }
        if (root.TryGetProperty("pc", out JsonElement pc))
        {
            info.Pc.Os = Text(pc, "os");
            info.Pc.Cpu = Text(pc, "cpu");
            info.Pc.LogicalCores = (int)(Number(pc, "logical_cores") ?? 0);
            info.Pc.PerformanceCores = (int)(Number(pc, "performance_cores") ?? 0);
            info.Pc.EfficiencyCores = (int)(Number(pc, "efficiency_cores") ?? 0);
            info.Pc.RamMb = (long)(Number(pc, "ram_mb") ?? 0);
        }
        ReadStrings(root, "settings", info.Settings);
        ReadStrings(root, "settings_changed", info.SettingsChanged);
        ReadStrings(root, "settings_files", info.SettingsFiles);
        if (root.TryGetProperty("summary", out JsonElement summary) && summary.ValueKind == JsonValueKind.Object)
        {
            var s = new PerfSummary
            {
                TargetMs = Number(summary, "target_ms"),
                FramesDropped = (long)(Number(summary, "frames_dropped") ?? 0),
                LimitedBy = Text(summary, "limited_by"),
            };
            if (summary.TryGetProperty("all", out JsonElement all)) s.All = Stats(all);
            if (summary.TryGetProperty("gameplay", out JsonElement gameplay)) s.Gameplay = Stats(gameplay);
            if (summary.TryGetProperty("gameplay_zones_ms", out JsonElement zones))
            {
                s.GameplayZones.Limiter = Number(zones, "limiter") ?? 0;
                s.GameplayZones.RegWait = Number(zones, "reg_wait") ?? 0;
                s.GameplayZones.FenceWait = Number(zones, "fence_wait") ?? 0;
                s.GameplayZones.Idle = Number(zones, "idle") ?? 0;
                s.GameplayZones.PipelineWait = Number(zones, "pipeline_wait") ?? 0;
                if (s.Gameplay.Frames > 0 && s.Gameplay.Seconds > 0)
                    s.GameplayZones.FrameMs = s.Gameplay.Seconds * 1000.0 / s.Gameplay.Frames;
            }
            info.Summary = s;
        }
    }

    private static PerfStats Stats(JsonElement e) => new()
    {
        Frames = (long)(Number(e, "frames") ?? 0),
        Seconds = Number(e, "seconds") ?? 0,
        AvgFps = Number(e, "avg_fps"),
        Low1Fps = Number(e, "low1_fps"),
        Low01Fps = Number(e, "low01_fps"),
        P50Ms = Number(e, "p50_ms"),
        P99Ms = Number(e, "p99_ms"),
        MaxMs = Number(e, "max_ms"),
        StddevMs = Number(e, "stddev_ms"),
        Stutters = (long)(Number(e, "stutters") ?? 0),
        StuttersPerMin = Number(e, "stutters_per_min"),
        StutterTimeShare = Number(e, "stutter_time_share"),
        PacingShare = Number(e, "pacing_share"),
    };

    private static void ReadStrings(JsonElement root, string name, Dictionary<string, string> into)
    {
        if (!root.TryGetProperty(name, out JsonElement e) || e.ValueKind != JsonValueKind.Object) return;
        foreach (JsonProperty property in e.EnumerateObject())
            into[property.Name] = property.Value.ValueKind == JsonValueKind.String
                ? property.Value.GetString() ?? ""
                : property.Value.GetRawText();
    }

    private static string Text(JsonElement e, string name) =>
        e.TryGetProperty(name, out JsonElement value) && value.ValueKind == JsonValueKind.String
            ? value.GetString() ?? ""
            : "";

    private static double? Number(JsonElement e, string name) =>
        e.TryGetProperty(name, out JsonElement value) && value.ValueKind == JsonValueKind.Number
            ? value.GetDouble()
            : null;

    private static DateTime? Time(JsonElement e, string name) =>
        DateTime.TryParseExact(Text(e, name), "yyyy-MM-ddTHH:mm:ss", CultureInfo.InvariantCulture,
            DateTimeStyles.AssumeLocal, out DateTime time)
            ? time
            : null;
}

/// <summary>The session maths: a port of src/core/fable2_perf_metrics.h.</summary>
public static class PerfMetrics
{
    public const double StutterRatio = 2.0;
    public const double StutterFloorMs = 50.0;
    public const int StutterWindow = 30;
    public const int StutterMinHistory = 5;
    public const double PacingToleranceMs = 2.0;
    public const int MinFramesFor01Low = 3000;
    public const double GameplaySettleSeconds = 10.0;
    public const double GameplayBeforeLoadSeconds = 2.5;

    /// <summary>Flags a frame as a stutter against the moving average of the frames before it.</summary>
    public sealed class StutterDetector
    {
        private readonly Queue<double> _window = new();
        private double _sum;

        public bool Add(double frameMs)
        {
            bool stutter = false;
            if (_window.Count >= StutterMinHistory)
            {
                double average = _sum / _window.Count;
                stutter = frameMs >= StutterFloorMs && frameMs > StutterRatio * average;
            }
            _window.Enqueue(frameMs);
            _sum += frameMs;
            if (_window.Count > StutterWindow) _sum -= _window.Dequeue();
            return stutter;
        }
    }

    /// <summary>Which frames count towards the gameplay numbers: gameplay frames, except the
    /// first seconds after a load. Coming back from a menu doesn't restart the wait.</summary>
    public sealed class GameplayFilter
    {
        private bool _afterLoad = true;  // a session starts at the front end
        private double _settleUntil;

        public bool Counts(char state, double tSeconds)
        {
            if (state == 'O')
            {
                _afterLoad = true;
                return false;
            }
            if (state != 'G') return false;
            if (_afterLoad)
            {
                _afterLoad = false;
                _settleUntil = tSeconds + GameplaySettleSeconds;
            }
            return tSeconds >= _settleUntil;
        }
    }

    /// <summary>Which rows of frames.csv the gameplay numbers are over: what GameplayFilter
    /// says, less the last seconds before a load or a quit, whose hitches are the load's own
    /// (GameplayTotals in fable2_perf_metrics.h).</summary>
    public static bool[] GameplayFrames(PerfFrames frames)
    {
        var filter = new GameplayFilter();
        var counts = new bool[frames.Count];
        for (int i = 0; i < frames.Count; ++i)
        {
            counts[i] = filter.Counts(frames.State[i], frames.TMs[i] / 1000.0);
            if (frames.State[i] != 'O' || i == 0 || frames.State[i - 1] == 'O') continue;
            double from = (frames.TMs[i] - frames.FrameMs[i]) / 1000.0 - GameplayBeforeLoadSeconds;
            for (int j = i - 1; j >= 0 && frames.TMs[j] / 1000.0 > from; --j) counts[j] = false;
        }
        return counts;
    }

    /// <summary>Nearest-rank percentile of an ascending, non-empty list.</summary>
    public static double PercentileSorted(IReadOnlyList<double> sorted, double p)
    {
        long rank = (long)Math.Ceiling(p * sorted.Count);
        rank = Math.Clamp(rank, 1, sorted.Count);
        return sorted[(int)rank - 1];
    }

    /// <summary>Mean of the slowest share of an ascending list, at least one frame.</summary>
    public static double SlowestMeanSorted(IReadOnlyList<double> sorted, double share)
    {
        long count = (long)Math.Ceiling(share * sorted.Count);
        count = Math.Clamp(count, 1, sorted.Count);
        double sum = 0.0;
        for (int i = sorted.Count - (int)count; i < sorted.Count; ++i) sum += sorted[i];
        return sum / count;
    }

    /// <summary>The multiple of the frame limit's frame time nearest the median frame, at least the limit's own.</summary>
    public static double PacingTarget(double targetMs, double medianMs)
    {
        if (targetMs <= 0.0) return 0.0;
        double multiple = Math.Max(1.0, Math.Round(medianMs / targetMs, MidpointRounding.AwayFromZero));
        return targetMs * multiple;
    }

    public static PerfStats ComputeStats(IReadOnlyList<double> frameMs, long stutters, double stutterMs, double targetMs)
    {
        var stats = new PerfStats { Frames = frameMs.Count };
        if (frameMs.Count == 0) return stats;
        double total = 0.0;
        foreach (double ms in frameMs) total += ms;
        stats.Seconds = total / 1000.0;
        double mean = total / frameMs.Count;
        double squares = 0.0;
        foreach (double ms in frameMs) squares += (ms - mean) * (ms - mean);
        stats.StddevMs = Math.Sqrt(squares / frameMs.Count);
        if (total > 0.0) stats.AvgFps = 1000.0 * frameMs.Count / total;

        double[] sorted = frameMs.ToArray();
        Array.Sort(sorted);
        stats.P50Ms = PercentileSorted(sorted, 0.50);
        if (targetMs > 0.0)
        {
            double rhythm = PacingTarget(targetMs, stats.P50Ms.Value);
            int paced = 0;
            foreach (double ms in sorted)
                if (Math.Abs(ms - rhythm) <= PacingToleranceMs) ++paced;
            stats.PacingShare = (double)paced / sorted.Length;
        }
        stats.P99Ms = PercentileSorted(sorted, 0.99);
        stats.MaxMs = sorted[^1];
        double low1 = SlowestMeanSorted(sorted, 0.01);
        if (low1 > 0.0) stats.Low1Fps = 1000.0 / low1;
        if (sorted.Length >= MinFramesFor01Low)
        {
            double low01 = SlowestMeanSorted(sorted, 0.001);
            if (low01 > 0.0) stats.Low01Fps = 1000.0 / low01;
        }
        stats.Stutters = stutters;
        if (stats.Seconds > 0.0)
        {
            stats.StuttersPerMin = stutters * 60.0 / stats.Seconds;
            stats.StutterTimeShare = Math.Min(1.0, stutterMs / total);
        }
        return stats;
    }

    /// <summary>The likeliest limit: the section furthest over its share of the frame.</summary>
    public static string LimitedBy(PerfZones z)
    {
        if (z.FrameMs <= 0.0) return "";
        (string id, double ms, double minShare)[] candidates =
        [
            ("cap", z.Limiter + z.RegWait, 0.25),
            ("gpu", z.FenceWait, 0.20),
            ("game", z.Idle, 0.30),
            ("shaders", z.PipelineWait, 0.10),
        ];
        string best = "mixed";
        double bestRatio = 1.0;
        foreach ((string id, double ms, double minShare) in candidates)
        {
            double ratio = ms / z.FrameMs / minShare;
            if (ratio >= bestRatio)
            {
                bestRatio = ratio;
                best = id;
            }
        }
        return best;
    }

    /// <summary>The summary the game would have written, from frames.csv.</summary>
    public static PerfSummary Summarize(PerfFrames frames, double targetMs)
    {
        var detector = new StutterDetector();
        bool[] counts = GameplayFrames(frames);
        var all = new List<double>(frames.Count);
        var gameplay = new List<double>(frames.Count);
        long allStutters = 0, gameplayStutters = 0;
        double allStutterMs = 0, gameplayStutterMs = 0;
        var z = new PerfZones();
        for (int i = 0; i < frames.Count; ++i)
        {
            double ms = frames.FrameMs[i];
            bool stutter = detector.Add(ms);
            all.Add(ms);
            if (stutter)
            {
                ++allStutters;
                allStutterMs += ms;
            }
            if (!counts[i]) continue;
            gameplay.Add(ms);
            if (stutter)
            {
                ++gameplayStutters;
                gameplayStutterMs += ms;
            }
            z.FrameMs += ms;
            z.Limiter += frames.LimiterMs[i];
            z.RegWait += frames.RegWaitMs[i];
            z.FenceWait += frames.FenceWaitMs[i];
            z.Idle += frames.IdleMs[i];
            z.PipelineWait += frames.PipelineWaitMs[i];
        }
        double n = Math.Max(gameplay.Count, 1);
        z.FrameMs /= n;
        z.Limiter /= n;
        z.RegWait /= n;
        z.FenceWait /= n;
        z.Idle /= n;
        z.PipelineWait /= n;
        return new PerfSummary
        {
            TargetMs = targetMs > 0 ? targetMs : null,
            All = ComputeStats(all, allStutters, allStutterMs, targetMs),
            Gameplay = ComputeStats(gameplay, gameplayStutters, gameplayStutterMs, targetMs),
            GameplayZones = z,
            LimitedBy = LimitedBy(z),
            FromFrames = true,
        };
    }

    /// <summary>The frame times that count as gameplay (the same frames as the summary's
    /// gameplay numbers), or every frame when there are fewer than <paramref name="minimum"/>.</summary>
    public static List<double> GameplayOrAllFrameTimes(PerfFrames frames, int minimum = 300)
    {
        bool[] counts = GameplayFrames(frames);
        var gameplay = new List<double>(frames.Count);
        for (int i = 0; i < frames.Count; ++i)
            if (counts[i]) gameplay.Add(frames.FrameMs[i]);
        return gameplay.Count >= minimum ? gameplay : frames.FrameMs.ToList();
    }

    /// <summary>The frame-time curve: for each share of the frames, from half of them down to
    /// the slowest 0.1%, the time those frames took or longer. Log-spaced, so the slow tail,
    /// where stutter shows, gets as much room as the rest.</summary>
    public static IReadOnlyList<(double slowerShare, double ms)> PercentileCurve(IReadOnlyList<double> frameMs, int points = 60)
    {
        var curve = new List<(double, double)>();
        if (frameMs.Count == 0 || points < 2) return curve;
        double[] sorted = frameMs.ToArray();
        Array.Sort(sorted);
        double from = Math.Log10(0.5), to = Math.Log10(0.001);
        for (int i = 0; i < points; ++i)
        {
            double share = Math.Pow(10, from + (to - from) * i / (points - 1));
            curve.Add((share, PercentileSorted(sorted, 1.0 - share)));
        }
        return curve;
    }
}
