using System.Text.RegularExpressions;
using Fable2Launcher;
using Fable2Launcher.Constants;

/// <summary>
/// Recommended settings (the presets that replace Quick presets): the shipped
/// presets.json is valid and only uses keys and values the launcher accepts,
/// the picks for sample machines, the change list and Custom detection, the
/// checks that refuse a broken presets.json, and the Revert snapshot.
/// </summary>
internal static class RecommendedSettingsTests
{
    private static void Check(bool condition, string message)
    {
        if (!condition) throw new InvalidOperationException("RecommendedSettings: " + message);
    }

    private const ulong GiB = 1024UL * 1024 * 1024;
    private static readonly CpuInfo PlainCpu = new("CPU", 12, 6, null, null, true, true);
    private static readonly CpuInfo HybridCpu = new("i5-13600K", 20, 14, 6, 8, true, true);

    private static HardwareReport Machine(GpuInfo? gpu, DisplayInfo? display = null, CpuInfo? cpu = null,
        ulong? memory = 16 * GiB, DriveKind drive = DriveKind.Ssd, bool steamDeck = false, int? build = 26100, bool windows = true) =>
        new("test", windows, gpu is null ? [] : [gpu], GpuPreference.NotSet, cpu ?? PlainCpu, memory, display, drive, steamDeck)
        {
            WindowsBuild = windows ? build : null,
        };

    private static GpuInfo Gpu(uint vendor, string name, ulong? vram, GpuKind kind) => new(name, vendor, 0x1234, vram, null, kind);

    public static void Run(string directory)
    {
        Directory.CreateDirectory(directory);
        var problems = new List<string>();
        PresetCatalog catalog = RecommendedSettings.Parse(RecommendedSettings.EmbeddedJson(), problems);
        Check(problems.Count == 0, "the shipped presets.json has problems: " + string.Join("; ", problems));

        AcceptedValues();
        LocaleKeys(catalog);
        Picks(catalog);
        Compare(catalog);
        Refusals();
        Snapshot(Path.Combine(directory, "snapshot"));
        Override(Path.Combine(directory, "override"));
        Console.WriteLine("Recommended settings (presets.json, picks, change list, Custom, Revert snapshot) passed.");
    }

    private static string RepoRoot()
    {
        string? root = AppContext.BaseDirectory;
        while (root is not null && !(File.Exists(Path.Combine(root, "locales.txt")) && Directory.Exists(Path.Combine(root, "launcher"))))
            root = Path.GetDirectoryName(root.TrimEnd(Path.DirectorySeparatorChar, Path.AltDirectorySeparatorChar));
        Check(root is not null, "repository root not found");
        return root!;
    }

    /// <summary>Every value a preset key allows is one its control offers and GraphicsSettings or Fable2ConfigFile writes.</summary>
    private static void AcceptedValues()
    {
        string xaml = File.ReadAllText(Path.Combine(RepoRoot(), "launcher", "Fable2.Launcher", "MainWindow.axaml"));
        HashSet<string> ComboTags(string name)
        {
            Match combo = Regex.Match(xaml, $@"<ComboBox x:Name=""{name}""[^>]*>(.*?)</ComboBox>", RegexOptions.Singleline);
            Check(combo.Success, $"{name} not found in MainWindow.axaml");
            return Regex.Matches(combo.Groups[1].Value, @"<ComboBoxItem Tag=""([^""]+)""").Select(m => m.Groups[1].Value).ToHashSet();
        }
        (string Key, HashSet<string> Offered)[] graphics =
        [
            ("output_resolution", ComboTags("ResolutionCombo")),
            ("resolution_scale", ComboTags("RenderScaleCombo")),
            ("anisotropic_override", ComboTags("AnisotropicCombo")),
            ("swap_post_effect", ComboTags("AntiAliasingCombo")),
            ("frame_limit", GraphicsOptions.FrameLimits.Select(option => option.Value).ToHashSet()),
        ];
        foreach (var (key, offered) in graphics)
        {
            PresetKey preset = RecommendedSettings.Key(key)!;
            Check(preset.Target == PresetTarget.Graphics && offered.SetEquals(preset.Values), $"{key}: the values differ from the control's");
        }
        // GraphicsSettings.Create accepts every combination of the preset values.
        foreach (string output in RecommendedSettings.Key("output_resolution")!.Values)
        foreach (string scale in RecommendedSettings.Key("resolution_scale")!.Values)
        foreach (string aniso in RecommendedSettings.Key("anisotropic_override")!.Values)
        foreach (string aa in RecommendedSettings.Key("swap_post_effect")!.Values)
            _ = GraphicsSettings.Create(output, scale, aniso, aa, "borderless", true, "60");
        Check(RecommendedSettings.Keys.Where(key => key.Target == PresetTarget.Config).Select(key => key.Id)
                  .SequenceEqual(["disable_msaa", "prefer_performance_cores", "preload_game_data"]), "config keys");

        // prefer_performance_cores reaches fable2_config.toml and back.
        string path = Path.Combine(Path.GetTempPath(), "fable2-presets-config-" + Guid.NewGuid() + ".toml");
        try
        {
            File.WriteAllText(path, "[perf]\nprefer_performance_cores = false\n");
            var values = Fable2ConfigFile.Read(path);
            values.PreferPerformanceCores = true;
            Fable2ConfigFile.Write(path, values);
            Check(Fable2ConfigFile.Read(path).PreferPerformanceCores, "prefer_performance_cores roundtrip");
            Check(File.ReadAllText(path).Contains("prefer_performance_cores = true"), "prefer_performance_cores written in place");
        }
        finally { File.Delete(path); }
    }

    /// <summary>Every Launcher_* key the presets, the rules and the main window use has its English line.</summary>
    private static void LocaleKeys(PresetCatalog catalog)
    {
        string root = RepoRoot();
        string locales = File.ReadAllText(Path.Combine(root, "locales.txt"));
        string launcher = Path.Combine(root, "launcher", "Fable2.Launcher");
        var used = new HashSet<string>();
        foreach (Preset preset in catalog.Presets) { used.Add(preset.NameKey); used.Add(preset.DescriptionKey); }
        foreach (PresetRule rule in catalog.Rules) used.Add(rule.ReasonKey);
        foreach (PresetKey key in RecommendedSettings.Keys) { used.Add(key.LabelKey); used.Add(key.ImpactKey); }
        foreach (string file in new[] { "RecommendedSettings.cs", "MainWindow.axaml.cs" })
            foreach (Match match in Regex.Matches(File.ReadAllText(Path.Combine(launcher, file)), @"""(Launcher_\w+)"""))
                used.Add(match.Groups[1].Value);
        foreach (string key in used)
            Check(Regex.IsMatch(locales, @"^\[" + key + @"\]\r?\n\s+en = \S", RegexOptions.Multiline), $"{key} has no en line in locales.txt");
        foreach (string gone in new[] { "Launcher_QuickPresets", "Launcher_PresetOriginal", "Launcher_PresetDescriptionDefault" })
            Check(!locales.Contains("[" + gone + "]"), $"{gone} is no longer used");
    }

    private static void Picks(PresetCatalog catalog)
    {
        var desk = new DisplayInfo(3440, 1440, 60);
        Recommendation r = RecommendedSettings.Recommend(catalog,
            Machine(Gpu(0x10DE, "NVIDIA GeForce GTX 1080 Ti", 11 * GiB, GpuKind.Discrete), desk));
        Check(r.PresetId == "medium", "GTX 1080 Ti should be Medium, got " + r.PresetId);
        Check(r.Visible.Select(preset => preset.Id).SequenceEqual(["low", "medium", "high", "ultra"]), "no Steam Deck preset off a Deck");
        Check(r.Resolved["medium"]["output_resolution"] == "1440p" && r.Resolved["ultra"]["frame_limit"] == "60", "display fills reach every preset");
        Check(!r.Resolved["medium"].ContainsKey("prefer_performance_cores") && !r.Resolved["medium"].ContainsKey("preload_game_data"),
            "rules that do not apply set nothing");
        Check(r.Reasons.Select(reason => reason.Key).SequenceEqual(
            ["Launcher_ReasonGpuTier", "Launcher_ReasonOutputResolution", "Launcher_ReasonFrameLimit"]), "reasons for a desktop");
        Check((string)r.Reasons[1].Args[0] == "2560 × 1440" && (int)r.Reasons[1].Args[1] == 3440, "output reason arguments");

        string Pick(string name, uint vendor = 0x10DE, ulong? vram = 8 * GiB, GpuKind kind = GpuKind.Discrete) =>
            RecommendedSettings.Recommend(catalog, Machine(Gpu(vendor, name, vram, kind), desk)).PresetId;
        Check(Pick("NVIDIA GeForce RTX 4090") == "ultra", "RTX 4090");
        Check(Pick("NVIDIA GeForce RTX 3060") == "high", "RTX 3060");
        Check(Pick("NVIDIA GeForce GTX 1650") == "low", "GTX 1650");
        Check(Pick("AMD Radeon RX 7900 XTX", 0x1002, 24 * GiB) == "ultra", "RX 7900 XTX");
        Check(Pick("Navi 23", 0x1002, 8 * GiB) == "medium", "unknown card by its 8 GB");
        Check(Pick("Some Future GPU", 0x10DE, 16 * GiB) == "high", "unknown card by its 16 GB");
        Check(Pick("Intel(R) Iris(R) Xe Graphics", 0x8086, 128UL << 20, GpuKind.Integrated) == "low", "Iris Xe");
        Check(Pick("NVIDIA GeForce RTX 4090", 0x1002, 4 * GiB) == "low", "a tier only matches its own vendor");

        Recommendation none = RecommendedSettings.Recommend(catalog, Machine(null));
        Check(none.PresetId == "medium" && none.Reasons[0].Key == "Launcher_ReasonGpuUnknown", "no GPU found: the middle choice");
        Check(none.Resolved["medium"]["frame_limit"] == "60" && !none.Resolved["medium"].ContainsKey("output_resolution"),
            "unknown display: 60 FPS, output untouched");
        Check(none.Reasons.All(reason => reason.Key != "Launcher_ReasonFrameLimit"), "no FPS reason without a display");

        Recommendation integrated = RecommendedSettings.Recommend(catalog,
            Machine(Gpu(0x1002, "AMD Radeon 780M Graphics", 4 * GiB, GpuKind.Integrated), desk));
        Check(integrated.PresetId == "low" && integrated.Reasons.Any(reason => reason.Key == "Launcher_ReasonIntegratedGpu"),
            "built-in graphics are capped at Low");
        Recommendation powerSaving = RecommendedSettings.Recommend(catalog,
            new HardwareReport("test", true,
                [Gpu(0x10DE, "NVIDIA GeForce RTX 4070 Laptop GPU", 8 * GiB, GpuKind.Discrete), Gpu(0x8086, "Intel(R) UHD Graphics", null, GpuKind.Integrated)],
                GpuPreference.PowerSaving, PlainCpu, 16 * GiB, desk, DriveKind.Ssd, false));
        Check(powerSaving.PresetId == "low", "a laptop set to power saving runs on the iGPU: Low");

        var deckDisplay = new DisplayInfo(1280, 800, 60);
        Recommendation deck = RecommendedSettings.Recommend(catalog,
            Machine(new GpuInfo("AMD Custom GPU 0405", 0x1002, 0x163F, 1 * GiB, null, GpuKind.Integrated), deckDisplay,
                memory: 16 * GiB, steamDeck: true, windows: false));
        Check(deck.PresetId == "steam_deck" && deck.Visible.Any(preset => preset.Id == "steam_deck"), "the Steam Deck preset on a Deck");
        Check(deck.Resolved["steam_deck"]["frame_limit"] == "30" && deck.Resolved["steam_deck"]["output_resolution"] == "720p",
            "the preset's own values win over the rules' fills");
        Check(deck.Resolved["low"]["output_resolution"] == "720p", "800p display: 720p output");

        Recommendation win10 = RecommendedSettings.Recommend(catalog,
            Machine(Gpu(0x10DE, "NVIDIA GeForce RTX 3060", 12 * GiB, GpuKind.Discrete), desk, HybridCpu, build: 19045));
        Check(win10.Resolved.Values.All(settings => settings["prefer_performance_cores"] == "true") &&
              win10.Reasons.Any(reason => reason.Key == "Launcher_ReasonPerformanceCores"), "hybrid CPU on Windows 10");
        Recommendation win11 = RecommendedSettings.Recommend(catalog,
            Machine(Gpu(0x10DE, "NVIDIA GeForce RTX 3060", 12 * GiB, GpuKind.Discrete), desk, HybridCpu, build: 22631));
        Check(!win11.Resolved["high"].ContainsKey("prefer_performance_cores"), "Windows 11 has Thread Director");

        GpuInfo card = Gpu(0x10DE, "NVIDIA GeForce RTX 3060", 12 * GiB, GpuKind.Discrete);
        Check(RecommendedSettings.Recommend(catalog, Machine(card, desk, drive: DriveKind.Hdd))
                  .Resolved["high"]["preload_game_data"] == "true", "HDD with 16 GB: preload");
        Check(RecommendedSettings.Recommend(catalog, Machine(card, desk, drive: DriveKind.Hdd, memory: 15_600_000_000, windows: false))
                  .Resolved["high"]["preload_game_data"] == "true", "Linux reads 16 GB as about 15.5");
        Check(!RecommendedSettings.Recommend(catalog, Machine(card, desk, drive: DriveKind.Hdd, memory: 8 * GiB))
                  .Resolved["high"].ContainsKey("preload_game_data"), "HDD with 8 GB: no preload");
        Check(!RecommendedSettings.Recommend(catalog, Machine(card, desk, drive: DriveKind.Unknown))
                  .Resolved["high"].ContainsKey("preload_game_data"), "unknown drive: no preload");
        Check(RecommendedSettings.Recommend(catalog, Machine(card, new DisplayInfo(1920, 1080, 50)))
                  .Resolved["high"]["frame_limit"] == "30", "50 Hz display: 30 FPS");
        Check(RecommendedSettings.Recommend(catalog, Machine(card, new DisplayInfo(3840, 2160, 144)))
                  .Resolved["high"]["output_resolution"] == "4k", "4K display");
    }

    private static void Compare(PresetCatalog catalog)
    {
        Recommendation r = RecommendedSettings.Recommend(catalog,
            Machine(Gpu(0x10DE, "NVIDIA GeForce RTX 3060", 12 * GiB, GpuKind.Discrete), new DisplayInfo(1920, 1080, 144)));
        var current = new Dictionary<string, string>(r.Resolved["high"]);
        Check(RecommendedSettings.Match(r, current) == "high", "settings equal to High read as High");
        Check(RecommendedSettings.Diff(current, r.Resolved["high"]).Count == 0, "no change to apply");
        current["resolution_scale"] = "4";
        Check(RecommendedSettings.Match(r, current) is null, "a changed preset key reads as Custom");
        current["resolution_scale"] = "2";
        current["vsync"] = "false";
        Check(RecommendedSettings.Match(r, current) == "high", "keys presets do not touch do not matter");

        var mine = new Dictionary<string, string> { ["resolution_scale"] = "2", ["frame_limit"] = "0", ["disable_msaa"] = "false" };
        IReadOnlyList<SettingChange> changes = RecommendedSettings.Diff(mine, r.Resolved["low"]);
        Check(changes.Select(change => change.Key.Id).SequenceEqual(
            ["output_resolution", "resolution_scale", "anisotropic_override", "swap_post_effect", "frame_limit", "disable_msaa"]),
            "change list in the order of Keys: " + string.Join(",", changes.Select(change => change.Key.Id)));
        Check(changes[0].From is null && changes[1] is { From: "2", To: "1" } && changes[4] is { From: "0", To: "60" }, "change values");
    }

    private static void Refusals()
    {
        string good = RecommendedSettings.EmbeddedJson();
        (string Broken, string Expect)[] cases =
        [
            (good.Replace("\"resolution_scale\": \"3\"", "\"resolution_scale\": \"5\""), "is not a value resolution_scale accepts"),
            (good.Replace("\"swap_post_effect\": \"none\", \"disable_msaa\": \"false\"", "\"vsync\": \"false\", \"disable_msaa\": \"false\""), "is not a setting presets may change"),
            (good.Replace("\"preset\": \"ultra\", \"vendor\": \"10de\"", "\"preset\": \"insane\", \"vendor\": \"10de\""), "is not a tier preset"),
            (good.Replace("RTX\\\\s*(40[789]0|50[789]0)", "RTX(("), "not a valid regular expression"),
            (good.Replace("\"hybridCpu\": true", "\"fastCpu\": true"), "unknown condition"),
            (good.Replace("\"minMemoryGb\": 16", "\"minMemoryGb\": \"lots\""), "bad value for \"minMemoryGb\""),
            (good.Replace("\"fill\": \"outputFromDisplay\"", "\"fill\": \"outputFromMagic\""), "unknown fill"),
            (good.Replace("\"reasonKey\": \"Launcher_ReasonPreload\"", "\"reasonKey\": \"preload\""), "reasonKey must be a Launcher_* key"),
            (good.Replace("\"version\": 1", "\"version\": 2"), "version must be 1"),
            (good[..200], "not valid JSON"),
        ];
        foreach (var (broken, expect) in cases)
        {
            Check(broken != good, $"test case for \"{expect}\" did not change the file");
            var problems = new List<string>();
            RecommendedSettings.Parse(broken, problems);
            Check(problems.Any(problem => problem.Contains(expect)), $"expected a problem containing \"{expect}\", got: {string.Join("; ", problems)}");
        }
    }

    private static void Snapshot(string directory)
    {
        Directory.CreateDirectory(directory);
        string toml = Path.Combine(directory, "fable_2.toml"), config = Path.Combine(directory, "fable2_config.toml");
        string launcher = Path.Combine(directory, "launcher-settings.toml");
        File.WriteAllText(toml, "resolution_scale = 2 # mine\r\n");
        File.WriteAllText(config, "[patches]\ndisable_msaa = false\n");
        Check(!PresetState.HasSnapshot(directory) && !PresetState.Read(directory).Prompted, "fresh folder");

        PresetState.TakeSnapshot(directory);
        Check(PresetState.HasSnapshot(directory), "snapshot taken");
        File.WriteAllText(toml, "resolution_scale = 1\n");
        File.WriteAllText(config, "[patches]\ndisable_msaa = true\n");
        File.WriteAllText(launcher, "resolution_scale = 1\n"); // did not exist at the snapshot
        PresetState.MarkPrompted(directory);
        Check(PresetState.HasSnapshot(directory) && PresetState.Read(directory).Prompted, "marking prompted keeps the snapshot");

        Check(PresetState.Revert(directory), "revert");
        Check(File.ReadAllText(toml) == "resolution_scale = 2 # mine\r\n", "fable_2.toml restored byte for byte");
        Check(File.ReadAllText(config) == "[patches]\ndisable_msaa = false\n", "fable2_config.toml restored");
        Check(!File.Exists(launcher), "a file that did not exist before is removed");
        Check(!Directory.GetFiles(directory, "*" + PresetState.BackupSuffix).Any(), "backups removed after revert");
        Check(!PresetState.HasSnapshot(directory) && PresetState.Read(directory).Prompted, "snapshot forgotten, prompt remembered");
        Check(!PresetState.Revert(directory), "nothing to revert twice");
        Check(UpgradePaths.IsUserOwned(PresetState.StateFile) && UpgradePaths.IsUserOwned("fable_2.toml" + PresetState.BackupSuffix),
            "upgrades never touch the preset state or the snapshot");
    }

    private static void Override(string directory)
    {
        Directory.CreateDirectory(directory);
        PresetCatalog builtIn = RecommendedSettings.Load(directory, out string? problem);
        Check(problem is null && builtIn.Presets.Count >= 4, "no override: the built-in presets");
        File.WriteAllText(Path.Combine(directory, "presets.json"), "{ \"version\": 1, \"presets\": [] }");
        RecommendedSettings.Load(directory, out problem);
        Check(problem is not null, "a broken override is refused and named");
        string tuned = RecommendedSettings.EmbeddedJson().Replace("\"resolution_scale\": \"3\"", "\"resolution_scale\": \"4\"");
        File.WriteAllText(Path.Combine(directory, "presets.json"), tuned);
        PresetCatalog local = RecommendedSettings.Load(directory, out problem);
        Check(problem is null && local.Find("ultra")!.Settings["resolution_scale"] == "4", "a valid override is used");
    }
}
