using System.IO.Compression;
using System.Text.RegularExpressions;
using Fable2Launcher;

/// <summary>
/// The launcher's side of the performance session log (PerfSession.cs,
/// PerfHistory.cs). The maths cases are the same as
/// tests/native/test_perf_metrics.cpp, so the launcher's numbers for a session
/// the game never finished match the ones the game writes.
/// </summary>
internal static class PerfTests
{
    private static void Check(bool condition, string message)
    {
        if (!condition) throw new InvalidOperationException("perf: " + message);
    }

    private static bool Near(double? value, double expected, double margin = 1e-6) =>
        value is double v && Math.Abs(v - expected) <= margin;

    private static PerfStats Stats(IReadOnlyList<double> frames, double targetMs = 0.0)
    {
        var detector = new PerfMetrics.StutterDetector();
        long stutters = 0;
        double stutterMs = 0;
        foreach (double ms in frames)
            if (detector.Add(ms))
            {
                ++stutters;
                stutterMs += ms;
            }
        return PerfMetrics.ComputeStats(frames, stutters, stutterMs, targetMs);
    }

    private static List<double> Repeat(double ms, int count) => Enumerable.Repeat(ms, count).ToList();

    public static void Run(string root)
    {
        Directory.CreateDirectory(root);
        Metrics();
        Frames();
        Sessions(root);
        Settings();
        Comparison();
        Sharing(root);
        Overview(root);
        LocaleKeys();
        Folders(root);
        LimitWords();
        Console.WriteLine("Performance session history passed.");
    }

    /// <summary>Where the game writes: RecompLauncher's data folder, or else beside the game.</summary>
    private static void Folders(string root)
    {
        string? previous = Environment.GetEnvironmentVariable("RECOMPLAUNCHER_DATA");
        try
        {
            Environment.SetEnvironmentVariable("RECOMPLAUNCHER_DATA", null);
            Check(PerfHistory.SessionsFolder("game") == Path.Combine("game", "perf", "sessions"), "sessions beside the game");
            Check(PerfHistory.LogsFolder("game") == Path.Combine("game", "logs"), "logs beside the game");
            Environment.SetEnvironmentVariable("RECOMPLAUNCHER_DATA", "player");
            Check(PerfHistory.SessionsFolder("game") == Path.Combine("player", "perf", "sessions"), "sessions in the data folder");
            Check(PerfHistory.LogsFolder("game") == Path.Combine("player", "logs"), "logs in the data folder");
        }
        finally
        {
            Environment.SetEnvironmentVariable("RECOMPLAUNCHER_DATA", previous);
        }

        string sessions = Path.Combine(root, "newest");
        Check(PerfHistory.Newest(sessions) is null, "no folder, no newest session");
        MakeSession(sessions, "20261220-202508", CompleteJson);
        MakeSession(sessions, "20261221-090000_2", CompleteJson);
        MakeSession(sessions, "20261221-090000", CompleteJson);
        Directory.CreateDirectory(Path.Combine(sessions, "zz-not-a-session"));
        Check(PerfHistory.Newest(sessions)?.Name == "20261221-090000_2", "the newest session");
    }

    /// <summary>Every "limited by" id the game writes has words and advice of its own.</summary>
    private static void LimitWords()
    {
        string[] ids = ["cap", "gpu", "game", "shaders", "mixed"];
        Check(ids.Select(PerfHistory.LimitedByText).Distinct().Count() == ids.Length, "each limit has its own words");
        Check(ids.Select(PerfHistory.LimitedByAdvice).Distinct().Count() == ids.Length, "each limit has its own advice");
        Check(ids.All(id => !PerfHistory.LimitedByText(id).StartsWith("Launcher_", StringComparison.Ordinal)
                            && !PerfHistory.LimitedByAdvice(id).StartsWith("Launcher_", StringComparison.Ordinal)),
            "every limit's words are in locales.txt");
        Check(PerfHistory.LimitedByText("") == "—" && PerfHistory.LimitedByAdvice("") == "", "nothing for an unknown limit");
    }

    private static void Metrics()
    {
        Check(Stats([]).AvgFps is null && Stats([]).Low1Fps is null, "stats from no frames");
        Check(Near(Stats([10.0, 30.0]).AvgFps, 50.0), "average is frames over time");

        List<double> frames = Repeat(20.0, 198);
        frames.Add(40.0);
        frames.Add(60.0);
        Check(Near(Stats(frames).Low1Fps, 20.0), "1% low is the mean of the slowest 1%");

        frames = Repeat(10.0, 9);
        frames.Add(50.0);
        Check(Near(Stats(frames).Low1Fps, 20.0), "a low uses at least one frame");

        Check(Stats(Repeat(16.0, PerfMetrics.MinFramesFor01Low - 1)).Low01Fps is null, "0.1% low before enough frames");
        Check(Near(Stats(Repeat(16.0, PerfMetrics.MinFramesFor01Low)).Low01Fps, 62.5), "0.1% low with enough frames");
        frames = Repeat(20.0, 2997);
        frames.AddRange([100.0, 100.0, 100.0]);
        Check(Near(Stats(frames).Low01Fps, 10.0), "0.1% low from the slowest 0.1%");

        frames = Repeat(20.0, 99);
        frames.Add(80.0);
        PerfStats s = Stats(frames);
        Check(Near(s.P50Ms, 20.0) && Near(s.P99Ms, 20.0) && Near(s.MaxMs, 80.0), "percentiles and longest frame");

        frames = Repeat(33.3, 3);
        frames.Add(40.0);
        Check(Stats(frames).PacingShare is null, "no pacing without a target");
        Check(Near(Stats(frames, 1000.0 / 30.0).PacingShare, 0.75), "pacing against the target");
        frames = Repeat(33.4, 9);
        frames.Add(50.0);
        Check(Near(Stats(frames, 1000.0 / 60.0).PacingShare, 0.9), "pacing at a multiple of the limit");
        Check(Near(PerfMetrics.PacingTarget(1000.0 / 60.0, 16.9), 1000.0 / 60.0), "pacing target keeps the limit");
        Check(Near(PerfMetrics.PacingTarget(1000.0 / 60.0, 5.0), 1000.0 / 60.0), "pacing target is at least the limit");
        Check(Near(PerfMetrics.PacingTarget(1000.0 / 60.0, 49.0), 50.0), "pacing target rounds to a multiple");
        Check(PerfMetrics.PacingTarget(0.0, 33.0) == 0.0, "no pacing target without a limit");
        Check(Near(Stats(Repeat(16.0, 50)).StddevMs, 0.0, 1e-9), "no spread when frames are equal");

        frames = Repeat(33.0, 59);
        frames.Add(120.0);
        s = Stats(frames);
        Check(s.Stutters == 1, "one stutter");
        Check(Near(s.StuttersPerMin, 60.0 / 2.067), "stutters per minute");
        Check(Near(s.StutterTimeShare, 120.0 / 2067.0), "stutter time share");

        var d = new PerfMetrics.StutterDetector();
        Check(!d.Add(500.0), "stutter needs history");
        d = new PerfMetrics.StutterDetector();
        for (int i = 0; i < 10; ++i) d.Add(33.0);
        Check(d.Add(70.0), "flags a stutter");
        d = new PerfMetrics.StutterDetector();
        for (int i = 0; i < 10; ++i) d.Add(30.0);
        Check(!d.Add(40.0), "ordinary jitter is no stutter");
        d = new PerfMetrics.StutterDetector();
        for (int i = 0; i < 10; ++i) d.Add(8.0);
        Check(!d.Add(45.0), "a short frame is no stutter");
        d = new PerfMetrics.StutterDetector();
        for (int i = 0; i < 10; ++i) d.Add(30.0);
        int flagged = 0;
        for (int i = 0; i < 40; ++i) flagged += d.Add(100.0) ? 1 : 0;
        Check(flagged > 0 && flagged < 10, "slow frames become the new normal");

        Check(PerfMetrics.LimitedBy(new PerfZones()) == "", "limited by nothing without frames");
        Check(PerfMetrics.LimitedBy(new PerfZones { FrameMs = 33.3, Limiter = 15.0 }) == "cap", "limited by the cap");
        Check(PerfMetrics.LimitedBy(new PerfZones { FrameMs = 33.3, RegWait = 12.0 }) == "cap", "vblank wait is the cap");
        Check(PerfMetrics.LimitedBy(new PerfZones { FrameMs = 40.0, FenceWait = 20.0, Limiter = 1.0 }) == "gpu", "limited by the GPU");
        Check(PerfMetrics.LimitedBy(new PerfZones { FrameMs = 40.0, Idle = 25.0 }) == "game", "limited by the game");
        Check(PerfMetrics.LimitedBy(new PerfZones { FrameMs = 50.0, PipelineWait = 10.0 }) == "shaders", "limited by shaders");
        Check(PerfMetrics.LimitedBy(new PerfZones { FrameMs = 40.0, Limiter = 10.0, FenceWait = 16.0 }) == "gpu", "furthest over its share wins");
        Check(PerfMetrics.LimitedBy(new PerfZones { FrameMs = 40.0, Limiter = 2.0, FenceWait = 2.0, Idle = 2.0 }) == "mixed", "mixed");

        var f = new PerfMetrics.GameplayFilter();
        Check(!f.Counts('O', 0.0) && !f.Counts('M', 100.0) && !f.Counts('P', 100.0), "only gameplay counts");
        f = new PerfMetrics.GameplayFilter();
        f.Counts('O', 0.0);
        Check(!f.Counts('G', 20.0) && !f.Counts('G', 29.0) && f.Counts('G', 30.0), "settle after a load");
        f = new PerfMetrics.GameplayFilter();
        Check(!f.Counts('G', 5.0) && f.Counts('G', 15.0), "the session start is a load");
        f = new PerfMetrics.GameplayFilter();
        f.Counts('G', 0.0);
        Check(f.Counts('G', 20.0) && !f.Counts('M', 21.0) && f.Counts('G', 22.0), "no wait after a menu");
        f = new PerfMetrics.GameplayFilter();
        f.Counts('G', 0.0);
        f.Counts('G', 20.0);
        f.Counts('O', 21.0);
        Check(!f.Counts('G', 25.0) && f.Counts('G', 35.0), "wait again after the next load");

        // The same cases as "Gameplay totals" in tests/native/test_perf_metrics.cpp.
        PerfSummary counted = PerfMetrics.Summarize(Played(('G', 30), ('g', 0.24), ('G', 1.8), ('O', 5)), 0);
        Check(counted.Gameplay.Stutters == 0 && counted.All.Stutters == 1, "a load's own hitch is no gameplay stutter");
        Check(Near(counted.Gameplay.Frames, 20.0 * 50 - 0.46 * 50, 2), "the seconds before a load are left out: " + counted.Gameplay.Frames);
        counted = PerfMetrics.Summarize(Played(('G', 30), ('g', 0.24), ('G', 3), ('O', 5)), 0);
        Check(counted.Gameplay.Stutters == 1, "an earlier stutter stays");
        counted = PerfMetrics.Summarize(Played(('G', 30), ('g', 0.24), ('G', 1), ('o', 5.3)), 0);
        Check(counted.Gameplay.Stutters == 0, "measured from the start of the load's first frame");
        counted = PerfMetrics.Summarize(Played(('G', 30), ('g', 0.24), ('M', 1), ('g', 0.24)), 0);
        Check(counted.Gameplay.Stutters == 2, "a menu or the end of the session is no load");
        PerfFrames loaded = Played(('G', 30), ('g', 0.24), ('G', 1.8), ('O', 5));
        Check(PerfMetrics.GameplayOrAllFrameTimes(loaded).Count == PerfMetrics.Summarize(loaded, 0).Gameplay.Frames,
            "the curve is over the same frames as the numbers");

        IReadOnlyList<(double share, double ms)> curve = PerfMetrics.PercentileCurve([.. Repeat(20.0, 998), 200.0, 200.0]);
        Check(curve.Count == 60 && Near(curve[0].share, 0.5) && Near(curve[^1].share, 0.001), "curve spans 50% to 0.1%");
        Check(Near(curve[0].ms, 20.0) && Near(curve[^1].ms, 200.0), "curve ends at the slowest frames");
    }

    // Frames for stretches of a state: 20 ms each, or one long frame for a lower-case state.
    private static PerfFrames Played(params (char state, double seconds)[] stretches)
    {
        var times = new List<double>(); var ms = new List<double>(); var states = new List<char>();
        double t = 0;
        foreach ((char state, double seconds) in stretches)
        {
            bool single = char.IsLower(state);
            int count = single ? 1 : (int)Math.Round(seconds * 50);
            for (int i = 0; i < count; ++i)
            {
                double frame = single ? seconds * 1000 : 20;
                t += frame;
                times.Add(t); ms.Add(frame); states.Add(char.ToUpperInvariant(state));
            }
        }
        double[] none = new double[times.Count];
        return new PerfFrames
        {
            Count = times.Count, TMs = [.. times], FrameMs = [.. ms], State = [.. states],
            IdleMs = none, RegWaitMs = none, LimiterMs = none, FenceWaitMs = none, PipelineWaitMs = none,
        };
    }

    // A session's frames.csv: 2 s of front end, then 30 s of gameplay at 30 FPS with one hitch.
    private static string FramesCsv()
    {
        var text = new System.Text.StringBuilder(
            "t_ms,frame_ms,idle_ms,reg_wait_ms,limiter_ms,draw_ms,fence_wait_ms,pipeline_wait_ms,present_ms,draws,texture_loads,upload_kb,shaders,pipelines,state\n");
        double t = 0;
        for (int i = 0; i < 60; ++i)
        {
            t += 33.3;
            text.Append(FormattableString.Invariant($"{t:0.000},33.300,0,0,0,1,0,0,0,10,0,0,0,0,O\n"));
        }
        for (int i = 0; i < 900; ++i)
        {
            double ms = i == 600 ? 150.0 : 33.3;
            t += ms;
            text.Append(FormattableString.Invariant($"{t:0.000},{ms:0.000},0,0,1,1,20,0,0,10,0,0,{(i == 600 ? 3 : 0)},0,G\n"));
        }
        return text.ToString();
    }

    private static void Frames()
    {
        string csv = FramesCsv();
        PerfFrames frames = PerfFrames.Parse(new StringReader(csv + "123.0,33.3,0"));  // a cut-off last line
        Check(frames.Count == 960, "frames.csv rows, cut-off line skipped");
        Check(frames.State[0] == 'O' && frames.State[^1] == 'G', "frame states");
        Check(frames.Shaders[660] == 3, "shader counts");

        PerfSummary summary = PerfMetrics.Summarize(frames, 1000.0 / 30.0);
        Check(summary.FromFrames, "worked out from frames");
        Check(summary.All.Frames == 960, "all frames counted");
        Check(summary.Gameplay.Frames is > 500 and < 900, "settle seconds left out of gameplay: " + summary.Gameplay.Frames);
        Check(summary.Gameplay.Stutters == 1 && summary.All.Stutters == 1, "the hitch is one stutter");
        Check(summary.LimitedBy == "gpu", "fence wait means the GPU: " + summary.LimitedBy);
        Check(Near(summary.Gameplay.PacingShare, (summary.Gameplay.Frames - 1) / (double)summary.Gameplay.Frames), "pacing of the gameplay");

        // Columns are found by name, not position.
        PerfFrames reordered = PerfFrames.Parse(new StringReader("state,frame_ms,t_ms\nG,20.5,20.5\n"));
        Check(reordered.Count == 1 && Near(reordered.FrameMs[0], 20.5) && reordered.State[0] == 'G', "columns by name");
        Check(PerfFrames.Parse(new StringReader("")).Count == 0, "an empty file");
    }

    private const string CompleteJson = """
        {
          "format": 1,
          "complete": true,
          "start": "2026-12-20T20:25:08",
          "end": "2026-12-20T20:27:08",
          "build": {"version": "1.8.0", "renderer": "D3D12"},
          "pc": {"os": "Windows build 26300", "cpu": "Test CPU", "logical_cores": 6, "performance_cores": 6, "efficiency_cores": 0, "ram_mb": 32725},
          "settings": {"resolution_scale": "3", "vsync": "true", "frame_limit": "60", "window_width": "1920", "window_height": "1080"},
          "settings_files": {"fable2_config.toml": "[patches]\ndisable_msaa = false # note\n", "fable_2.toml": "resolution_scale = 3\n"},
          "summary": {
            "target_ms": 16.667,
            "frames_dropped": 0,
            "all": {"frames":4750,"seconds":119.677,"avg_fps":39.690,"low1_fps":13.608,"low01_fps":3.682,"p50_ms":16.972,"p99_ms":39.764,"max_ms":332.746,"stddev_ms":12.430,"stutters":12,"stutters_per_min":6.016,"stutter_time_share":0.017,"pacing_share":0.524},
            "gameplay": {"frames":1624,"seconds":55.142,"avg_fps":29.451,"low1_fps":25.041,"low01_fps":null,"p50_ms":33.725,"p99_ms":39.331,"max_ms":42.664,"stddev_ms":2.090,"stutters":0,"stutters_per_min":0.000,"stutter_time_share":0.000,"pacing_share":0.650},
            "gameplay_zones_ms": {"limiter": 0.001, "reg_wait": 0.000, "fence_wait": 17.102, "idle": 0.018, "pipeline_wait": 0.000},
            "limited_by": "gpu"
          }
        }
        """;

    private static string MakeSession(string sessions, string name, string json, string? frames = null)
    {
        string folder = Path.Combine(sessions, name);
        Directory.CreateDirectory(folder);
        File.WriteAllText(Path.Combine(folder, "session.json"), json);
        if (frames is not null) File.WriteAllText(Path.Combine(folder, "frames.csv"), frames);
        return folder;
    }

    private static void Sessions(string root)
    {
        string sessions = Path.Combine(root, "perf", "sessions");
        MakeSession(sessions, "20261220-202508", CompleteJson);
        string incompleteJson = CompleteJson.Replace("\"complete\": true", "\"complete\": false");
        incompleteJson = incompleteJson[..incompleteJson.IndexOf("\"summary\"", StringComparison.Ordinal)] + "\"summary\": null\n}";
        MakeSession(sessions, "20261221-090000", incompleteJson, FramesCsv());
        MakeSession(sessions, "20261219-080000", "{ not json");
        Directory.CreateDirectory(Path.Combine(sessions, "not-a-session"));

        List<PerfSessionInfo> list = PerfHistory.List(sessions);
        Check(list.Count == 3, "only session folders are listed");
        Check(list[0].Name == "20261221-090000" && list[2].Name == "20261219-080000", "newest first");

        PerfSessionInfo complete = list[1];
        Check(complete.Complete && complete.Error is null, "complete session read");
        Check(complete.Start == new DateTime(2026, 12, 20, 20, 25, 8), "start time");
        Check(complete.Renderer == "D3D12" && complete.Version == "1.8.0", "build");
        Check(complete.Pc.Cpu == "Test CPU" && complete.Pc.RamMb == 32725 && complete.Pc.LogicalCores == 6, "PC");
        Check(complete.Settings["resolution_scale"] == "3", "settings");
        Check(Near(complete.TargetMs, 1000.0 / 60.0), "target from the frame limit");
        Check(complete.SettingsChanged.Count == 0 && complete.SettingText("frame_limit") == "60"
              && complete.SettingText("nonsense") == "?", "settings that never changed");
        string changedFolder = MakeSession(Path.Combine(root, "changed"), "20261222-100000", CompleteJson.Replace(
            "\"settings_files\"", "\"settings_changed\": {\"frame_limit\": \"0\"},\n  \"settings_files\""));
        PerfSessionInfo changed = PerfSessionReader.Read(changedFolder);
        Check(changed.Settings["frame_limit"] == "60" && changed.SettingText("frame_limit") == "60 → 0", "a changed setting shows both values");
        Check(changed.TargetMs == 0.0, "no pacing target once the limit changed");
        Check(PerfHistory.ShortSettings(changed).Contains("60 → 0", StringComparison.Ordinal), "the overview shows the change");
        Check(PerfHistory.DiffSettings(complete, changed) is [{ Key: "frame_limit" }], "a comparison shows the change");
        PerfSummary? summary = PerfHistory.Summary(complete, null);
        Check(summary is not null && !summary.FromFrames, "the game's own summary is used");
        Check(Near(summary!.Gameplay.AvgFps, 29.451) && summary.Gameplay.Low01Fps is null, "gameplay numbers, null kept");
        Check(Near(summary.All.Low1Fps, 13.608) && summary.LimitedBy == "gpu", "all-frames numbers and limit");
        Check(Near(summary.GameplayZones.FenceWait, 17.102), "zones");
        Check(Near(summary.GameplayZones.FrameMs, 55142.0 / 1624, 1e-3), "mean gameplay frame from the summary");

        PerfSessionInfo incomplete = list[0];
        Check(!incomplete.Complete && incomplete.Summary is null, "unfinished session has no summary");
        PerfSummary? worked = PerfHistory.Summary(incomplete, PerfFrames.Load(Path.Combine(incomplete.Folder, "frames.csv")));
        Check(worked is not null && worked.FromFrames && worked.All.Frames == 960, "unfinished session worked out from frames");
        Check(PerfHistory.Summary(incomplete, null) is null, "no summary without frames");

        Check(list[2].Error is not null, "unreadable session.json is reported, not thrown");
        Check(list[2].Start == new DateTime(2026, 12, 19, 8, 0, 0), "start from the folder name");

        PerfHistory.SetPinned(complete, true);
        Check(File.Exists(Path.Combine(complete.Folder, "pinned")) && PerfSessionReader.Read(complete.Folder).Pinned, "pinned");
        PerfHistory.SetPinned(complete, false);
        Check(!File.Exists(Path.Combine(complete.Folder, "pinned")) && !complete.Pinned, "unpinned");

        bool refused = false;
        try { PerfHistory.Delete(sessions, new PerfSessionInfo { Folder = Path.Combine(root, "perf") }); }
        catch (InvalidOperationException) { refused = true; }
        Check(refused && Directory.Exists(Path.Combine(root, "perf")), "won't delete a folder that isn't a session");
        refused = false;
        try { PerfHistory.Delete(sessions, new PerfSessionInfo { Folder = Path.Combine(sessions, "not-a-session") }); }
        catch (InvalidOperationException) { refused = true; }
        Check(refused, "won't delete a folder without a session name");
        PerfHistory.Delete(sessions, list[2]);
        Check(!Directory.Exists(list[2].Folder) && PerfHistory.List(sessions).Count == 2, "deletes a session");
        Check(PerfHistory.List(Path.Combine(root, "missing")).Count == 0, "no folder, no sessions");
        Check(PerfHistory.IsSessionName("20261220-202508_2") && !PerfHistory.IsSessionName("2026-12-20"), "session names");
    }

    private static PerfSessionInfo SessionWith(string recompToml, string sdkToml, params (string key, string value)[] settings)
    {
        var session = new PerfSessionInfo();
        session.SettingsFiles["fable2_config.toml"] = recompToml;
        session.SettingsFiles["fable_2.toml"] = sdkToml;
        foreach ((string key, string value) in settings) session.Settings[key] = value;
        return session;
    }

    private static void Settings()
    {
        Dictionary<string, string> flat = PerfHistory.FlattenToml(
            "# top\nroot_key = 1\n[patches]\ndisable_msaa = true # a note\n\n[input]\nmap = \"A:B,#:C\" # keeps the # in quotes\n");
        Check(flat["root_key"] == "1" && flat["patches.disable_msaa"] == "true", "flattened keys, comments removed");
        Check(flat["input.map"] == "\"A:B,#:C\"", "a # inside quotes is not a comment");

        PerfSessionInfo a = SessionWith("[patches]\ndisable_msaa = false\n", "resolution_scale = 2\n", ("resolution_scale", "2"), ("vsync", "true"));
        PerfSessionInfo b = SessionWith("[patches]\ndisable_msaa = true\n", "resolution_scale = 3\n", ("resolution_scale", "3"), ("vsync", "true"));
        List<SettingDifference> differences = PerfHistory.DiffSettings(a, b);
        Check(differences.Count == 2, "two differences: " + string.Join(", ", differences));
        Check(differences.Any(d => d.Key == "patches.disable_msaa" && d.A == "false" && d.B == "true"), "patch difference");
        Check(differences.Any(d => d.Key == "resolution_scale" && d.A == "2" && d.B == "3"), "scale difference");
        Check(PerfHistory.DiffSettings(a, a).Count == 0, "no differences with itself");

        // A value the game reported as "3" and a file's 3 are the same.
        PerfSessionInfo c = SessionWith("", "resolution_scale = \"3\"\n", ("resolution_scale", "3"));
        PerfSessionInfo d = SessionWith("", "resolution_scale = 3\n", ("resolution_scale", "3"));
        Check(PerfHistory.DiffSettings(c, d).Count == 0, "quoted and bare values are the same");
        PerfSessionInfo e = SessionWith("[perf]\nsession_log = true\n", "");
        PerfSessionInfo f = SessionWith("", "");
        Check(PerfHistory.DiffSettings(e, f).Single() is { Key: "perf.session_log", A: "true", B: null }, "a key only one has");
    }

    private static PerfSummary SummaryOf(double fps, double low1, double seconds = 120, double stuttersPerMin = 1, double pacing = 0.8) => new()
    {
        Gameplay = new PerfStats
        {
            Frames = (long)(fps * seconds), Seconds = seconds, AvgFps = fps, Low1Fps = low1,
            StuttersPerMin = stuttersPerMin, PacingShare = pacing,
        },
        All = new PerfStats { Frames = (long)(fps * seconds), Seconds = seconds, AvgFps = fps, Low1Fps = low1 },
    };

    private static void Comparison()
    {
        var a = new PerfSessionInfo { Version = "1.8.0" };
        a.Pc.Cpu = "CPU";
        var b = new PerfSessionInfo { Version = "1.8.0" };
        b.Pc.Cpu = "CPU";

        PerfComparison faster = PerfHistory.Compare(a, SummaryOf(30, 25), b, SummaryOf(33, 27));
        Check(faster.UsesGameplay && faster.Overall == PerfChange.Better, "10% more FPS is better");
        PerfMetricDelta fps = faster.Metrics.First(m => m.Id == "avg_fps");
        Check(Near(fps.DeltaShare, 0.1) && fps.Change == PerfChange.Better, "FPS delta");
        Check(!faster.DifferentPc && !faster.DifferentVersion && faster.SameSettings && !faster.Short, "same PC, settings and length");

        PerfComparison noise = PerfHistory.Compare(a, SummaryOf(30, 25), b, SummaryOf(30.5, 25.2));
        Check(noise.Overall == PerfChange.Same, "under 3% is the same");
        PerfComparison lows = PerfHistory.Compare(a, SummaryOf(30, 25), b, SummaryOf(30.2, 20));
        Check(lows.Overall == PerfChange.Worse, "same average, worse lows is worse");

        PerfComparison stutter = PerfHistory.Compare(a, SummaryOf(30, 25, stuttersPerMin: 1), b, SummaryOf(30, 25, stuttersPerMin: 4));
        Check(stutter.Metrics.First(m => m.Id == "stutters_per_min").Change == PerfChange.Worse, "more stutters is worse");
        Check(stutter.Metrics.First(m => m.Id == "pacing_share").Change == PerfChange.Same, "same pacing");

        var other = new PerfSessionInfo { Version = "1.7.0" };
        other.Pc.Cpu = "Another CPU";
        PerfComparison differs = PerfHistory.Compare(a, SummaryOf(30, 25, seconds: 40), other, SummaryOf(28, 25, seconds: 40));
        Check(differs.DifferentPc && differs.DifferentVersion && differs.Short, "different PC, version, short");
        Check(differs.Overall == PerfChange.Worse, "slower is worse");

        // The renderer comes from the build, not the settings: the same settings give D3D12 on Windows and Vulkan on Linux.
        var d3d12 = new PerfSessionInfo { Version = "1.8.0", Renderer = "D3D12" };
        var vulkan = new PerfSessionInfo { Version = "1.8.0", Renderer = "Vulkan" };
        PerfComparison renderers = PerfHistory.Compare(d3d12, SummaryOf(30, 25), vulkan, SummaryOf(30, 25));
        Check(renderers.DifferentRenderer && renderers.SameSettings, "different renderers with the same settings");
        Check(!PerfHistory.Compare(vulkan, SummaryOf(30, 25), vulkan, SummaryOf(30, 25)).DifferentRenderer, "the same renderer");
        Check(!PerfHistory.Compare(a, SummaryOf(30, 25), vulkan, SummaryOf(30, 25)).DifferentRenderer, "an unknown renderer isn't a different one");

        PerfSummary tooLittle = SummaryOf(30, 25);
        tooLittle.Gameplay = new PerfStats { Seconds = 5 };
        Check(!PerfHistory.Compare(a, tooLittle, b, SummaryOf(30, 25)).UsesGameplay, "all frames when there is little gameplay");
    }

    private static void Sharing(string root)
    {
        Check(PerfHistory.Scrub(@"C:\Users\Jane\AppData and jane's PC janeway", ["Jane"]) == @"C:\Users\<user>\AppData and <user>'s PC janeway",
            "names are scrubbed whole, in any case");
        Check(PerfHistory.Scrub("C:\\\\Users\\\\Jane\\\\x", ["jane", "DESKTOP-1", null, ""]) == "C:\\\\Users\\\\<user>\\\\x", "JSON-escaped paths");

        string sessions = Path.Combine(root, "share", "perf", "sessions");
        string folder = MakeSession(sessions, "20261220-202508", CompleteJson.Replace("Test CPU", "Jane's CPU"), FramesCsv());
        File.WriteAllText(Path.Combine(folder, "pinned"), "");
        PerfSessionInfo session = PerfSessionReader.Read(folder);

        string logs = Path.Combine(root, "share", "logs");
        Directory.CreateDirectory(logs);
        string before = Path.Combine(logs, "fable_2_001.log");
        string during = Path.Combine(logs, "fable_2_002.log");
        string after = Path.Combine(logs, "fable_2_003.log");
        File.WriteAllText(before, "old");
        File.WriteAllText(during, @"loaded C:\Users\Jane\Games\fable_2.exe");
        File.WriteAllText(after, "newer");
        File.SetLastWriteTime(before, session.Start!.Value.AddHours(-1));
        File.SetLastWriteTime(during, session.End!.Value);
        File.SetLastWriteTime(after, session.End!.Value.AddHours(1));
        string? log = PerfHistory.FindLog(logs, session);
        Check(log == during, "the session's log is the first written after it started: " + log);

        string zipPath = Path.Combine(root, "share", "export.zip");
        List<string> entries = PerfHistory.Export(session, log, zipPath, ["Jane"]);
        Check(entries.Contains("20261220-202508/session.json") && entries.Contains("20261220-202508/frames.csv"), "session files exported");
        Check(entries.Contains("20261220-202508/logs/fable_2_002.log"), "log exported");
        Check(!entries.Any(e => e.EndsWith("/pinned", StringComparison.Ordinal)), "pin marker not exported");
        using (ZipArchive zip = ZipFile.OpenRead(zipPath))
        {
            string json = new StreamReader(zip.GetEntry("20261220-202508/session.json")!.Open()).ReadToEnd();
            string logText = new StreamReader(zip.GetEntry("20261220-202508/logs/fable_2_002.log")!.Open()).ReadToEnd();
            Check(json.Contains("<user>'s CPU") && !json.Contains("Jane"), "session.json scrubbed");
            Check(logText == @"loaded C:\Users\<user>\Games\fable_2.exe", "log scrubbed");
        }
        Check(!File.Exists(zipPath + ".tmp"), "no temporary file left");

        PerfSummary summary = PerfHistory.Summary(session, null)!;
        string markdown = PerfHistory.SummaryMarkdown(session, summary);
        Check(markdown.StartsWith("### ", StringComparison.Ordinal) && markdown.Contains("| 29.5 | 39.7 |"), "Markdown table: " + markdown);
        Check(markdown.Contains("| 65% | 52% |"), "Markdown pacing: " + markdown);
        Check(PerfHistory.SettingsLine(session) == "D3D12 · 3× · 1920×1080 · vsync true · frame_limit 60 · 1.8.0",
            "settings line: " + PerfHistory.SettingsLine(session));
        Check(PerfHistory.Duration(119.6) == "1:59" && PerfHistory.Duration(3725) == "1:02:05", "durations");

        // Strings with values: Localization.GetText(id, "a", "b") would take "a" as the
        // locale and leave {0} unfilled; PerfHistory.Text fills every value.
        string locales = Path.Combine(root, "share", "locales.txt");
        File.WriteAllText(locales,
            "[Launcher_PerfMarkdownTitle]\n  en = Performance: {0} ({1})\n" +
            "[Launcher_PerfLimitedByLine]\n  en = Held back by: {0}\n" +
            "[Launcher_PerfLimitedByGpu]\n  en = the graphics card\n" +
            "[Launcher_PerfChartFps]\n  en = {0} FPS · {1} ms\n");
        Localization.UseLocaleFileForTest(locales);
        try
        {
            Check(PerfHistory.Text("Launcher_PerfChartFps", "30", "33") == "30 FPS · 33 ms", "two string values filled");
            markdown = PerfHistory.SummaryMarkdown(session, summary);
            Check(markdown.StartsWith("### Performance: 2026-12-20 20:25 (1:59)", StringComparison.Ordinal), "Markdown title: " + markdown);
            Check(markdown.Contains("Held back by: the graphics card"), "Markdown limit: " + markdown);
        }
        finally
        {
            Localization.UseLocaleFileForTest(null);
        }
    }

    /// <summary>The overview: one row per readable session, worked out from frames.csv only for the
    /// sessions the game didn't finish, and the same cells as Markdown.</summary>
    private static void Overview(string root)
    {
        string sessions = Path.Combine(root, "overview", "perf", "sessions");
        string incompleteJson = CompleteJson.Replace("\"complete\": true", "\"complete\": false");
        incompleteJson = incompleteJson[..incompleteJson.IndexOf("\"summary\"", StringComparison.Ordinal)] + "\"summary\": null\n}";
        MakeSession(sessions, "20261222-100000", incompleteJson.Replace("1.8.0", "").Replace("D3D12", "Vulkan").Replace("2026-12-20T20:25:08", "2026-12-22T10:00:00"), FramesCsv());
        MakeSession(sessions, "20261221-100000", incompleteJson.Replace("\"frame_limit\": \"60\"", "\"frame_limit\": \"0\"").Replace("D3D12", "")
            .Replace("2026-12-20T20:25:08", "2026-12-21T10:00:00"));
        MakeSession(sessions, "20261220-202508", CompleteJson.Replace("1.8.0", "1.8|beta"));
        MakeSession(sessions, "20261219-080000", "{ not json");
        List<PerfSessionInfo> list = PerfHistory.List(sessions);

        var read = new List<string>();
        List<PerfOverviewRow> rows = PerfHistory.Overview(list, session =>
        {
            read.Add(session.Name);
            string path = Path.Combine(session.Folder, "frames.csv");
            return File.Exists(path) ? PerfFrames.Load(path) : null;
        });
        Check(rows.Count == 3 && rows[0].Session.Name == "20261222-100000" && rows[2].Session.Name == "20261220-202508",
            "one row per readable session, in the order given");
        Check(read.SequenceEqual(["20261222-100000", "20261221-100000"]), "frames read only for unfinished sessions: " + string.Join(",", read));
        Check(rows[0].FromFrames && rows[0].Stats is { Frames: > 0 } && rows[0].Stats == PerfHistory.Headline(rows[0].Summary!), "an unfinished session's gameplay worked out from its frames");
        Check(rows[1].Summary is null && rows[1].Stats is null && !rows[1].FromFrames, "no frames, no numbers");
        Check(!rows[2].FromFrames && Near(rows[2].Stats!.AvgFps, 29.451), "the game's own summary, gameplay numbers");

        string[] finished = PerfHistory.OverviewCells(rows[2], "when");
        Check(finished.Length == PerfHistory.OverviewColumns.Count, "a cell per column");
        Check(finished[0] == "when" && finished[1] == "1.8|beta" && finished[2] == "D3D12" && finished[3] == "0:55", "date, version, renderer, game world time: " + string.Join(" / ", finished));
        Check(finished[4] == "29.5" && finished[5] == "25.0" && finished[6] == "—" && finished[7] == "0.0" && finished[8] == "65%",
            "numbers: " + string.Join(" / ", finished));
        Check(finished[9] == PerfHistory.LimitedByText("gpu"), "held back by");
        Check(PerfHistory.OverviewCells(rows[0], "when")[0] == "when *", "worked-out rows are marked");
        Check(PerfHistory.OverviewCells(rows[0], "when")[1] == PerfHistory.VersionText(rows[0].Session)
              && PerfHistory.VersionText(rows[0].Session) == PerfHistory.Text("Launcher_PerfLocalBuild"), "a local build has no version");
        string[] empty = PerfHistory.OverviewCells(rows[1], "when");
        Check(empty[2] == "—" && empty[3] == "—" && empty[4] == "—" && empty[9] == "—", "an empty row, and a session without a renderer, show dashes");

        string locales = Path.Combine(root, "overview", "locales.txt");
        File.WriteAllText(locales,
            "[Launcher_PerfOverviewSettings]\n  en = {0}× · {1}×{2} · {3}\n" +
            "[Launcher_PerfNoLimit]\n  en = none\n" +
            "[Launcher_PerfLocalBuild]\n  en = local build\n" +
            "[Launcher_PerfColumnVersion]\n  en = Version\n" +
            "[Launcher_PerfColumnRenderer]\n  en = Renderer\n" +
            "[Launcher_PerfOverviewFromFrames]\n  en = Marked with *: worked out.\n");
        Localization.UseLocaleFileForTest(locales);
        try
        {
            Check(PerfHistory.ShortSettings(rows[2].Session) == "3× · 1920×1080 · 60", "short settings: " + PerfHistory.ShortSettings(rows[2].Session));
            Check(PerfHistory.ShortSettings(rows[1].Session).EndsWith("· none", StringComparison.Ordinal), "no frame limit");
            Check(PerfHistory.VersionText(rows[0].Session) == "local build", "local build text");

            string markdown = PerfHistory.OverviewMarkdown(rows);
            string[] lines = markdown.Split('\n');
            string header = lines.First(line => line.StartsWith("| ", StringComparison.Ordinal));
            Check(header.Split(" | ").Length == PerfHistory.OverviewColumns.Count && header.Contains("| Version | Renderer |"), "Markdown header: " + header);
            string align = lines[Array.IndexOf(lines, header) + 1];
            Check(align == "|---|---|---|---:|---:|---:|---:|---:|---:|---|---|", "numbers right-aligned: " + align);
            Check(lines.Count(line => line.StartsWith("| 2026-", StringComparison.Ordinal)) == 3, "a Markdown row per session");
            Check(markdown.Contains("| 2026-12-22 10:00 * | local build | Vulkan |") && markdown.Contains("| 2026-12-20 20:25 | 1.8\\|beta | D3D12 | 0:55 | 29.5 |"),
                "Markdown rows, pipes escaped: " + markdown);
            Check(markdown.Contains("Marked with *: worked out."), "footnote when a row was worked out");
            Check(!PerfHistory.OverviewMarkdown([rows[2]]).Contains("Marked with *"), "no footnote otherwise");
        }
        finally
        {
            Localization.UseLocaleFileForTest(null);
        }
    }

    /// <summary>Every Launcher_Perf* key the history uses, and every overview column, has its English line.</summary>
    private static void LocaleKeys()
    {
        string? root = AppContext.BaseDirectory;
        while (root is not null && !(File.Exists(Path.Combine(root, "locales.txt")) && Directory.Exists(Path.Combine(root, "launcher"))))
            root = Path.GetDirectoryName(root.TrimEnd(Path.DirectorySeparatorChar, Path.AltDirectorySeparatorChar));
        Check(root is not null, "repository root not found");
        string locales = File.ReadAllText(Path.Combine(root!, "locales.txt"));
        string launcher = Path.Combine(root!, "launcher", "Fable2.Launcher");
        var used = new[] { "PerfHistory.cs", "PerfWindow.axaml.cs", "PerfCharts.cs", "MainWindow.axaml.cs" }
            .SelectMany(file => Regex.Matches(File.ReadAllText(Path.Combine(launcher, file)), @"""(Launcher_Perf\w+)""").Select(m => m.Groups[1].Value))
            .Concat(PerfHistory.OverviewColumns)
            .ToHashSet();
        Check(used.Count >= 90, "expected the Launcher_Perf keys in the code: " + used.Count);
        foreach (string key in used)
            Check(Regex.IsMatch(locales, @"^\[" + key + @"\]\r?\n\s+en = \S", RegexOptions.Multiline), $"{key} has no en line in locales.txt");
    }
}
