using System.Globalization;
using System.Reflection;
using System.Text;
using System.Text.Json;
using System.Text.RegularExpressions;
using Fable2Launcher.Constants;

namespace Fable2Launcher;

// Recommended settings: the presets that replace Quick presets
// (docs/feature/recommended_settings/). The presets, the GPU tiers and the
// rules live in presets.json (embedded; a presets.json next to the launcher
// replaces it, so testers can tune values without a new build). This file reads
// and checks that file, picks the preset for a HardwareReport, and works out
// what applying one would change. Platform-neutral and unit-tested; the main
// window does the asking and the saving.

/// <summary>Which file a preset key lives in.</summary>
public enum PresetTarget
{
    /// <summary>fable_2.toml, through the main page's controls (GraphicsSettings).</summary>
    Graphics,
    /// <summary>fable2_config.toml (Fable2ConfigFile).</summary>
    Config,
}

/// <summary>A setting a preset may change, and the values it may take.</summary>
public sealed record PresetKey(string Id, PresetTarget Target, string LabelKey, string ImpactKey, IReadOnlyList<string> Values);

public sealed record Preset(
    string Id, bool Tier, bool OnlySteamDeck, string NameKey, string DescriptionKey,
    IReadOnlyDictionary<string, string> Settings);

public sealed record GpuTier(string Preset, uint Vendor, Regex Match);

public sealed record VramTier(double MinGb, string Preset);

public sealed record PresetRule(
    string Id, IReadOnlyDictionary<string, JsonElement> When, string? Fill,
    IReadOnlyDictionary<string, string> Set, string? MaxPreset, string? Recommend, string ReasonKey);

public sealed record PresetCatalog(
    IReadOnlyList<Preset> Presets, IReadOnlyList<GpuTier> GpuTiers, IReadOnlyList<VramTier> VramTiers,
    string UnknownGpuPreset, IReadOnlyList<PresetRule> Rules)
{
    public Preset? Find(string id) => Presets.FirstOrDefault(preset => preset.Id == id);
}

/// <summary>A line of "why": a Launcher_* key and its {0}-style arguments.</summary>
public sealed record Reason(string Key, object[] Args);

public sealed record Recommendation(
    string PresetId,
    IReadOnlyList<Reason> Reasons,
    // The presets this machine is offered (the Steam Deck one only on a Deck), in order.
    IReadOnlyList<Preset> Visible,
    // Each visible preset's settings with the machine's own values filled in.
    IReadOnlyDictionary<string, IReadOnlyDictionary<string, string>> Resolved);

/// <summary>One line of the confirm dialog: <paramref name="From"/> is null when the current value is unknown.</summary>
public sealed record SettingChange(PresetKey Key, string? From, string To);

public static class RecommendedSettings
{
    private const ulong GiB = 1024UL * 1024 * 1024;
    private static readonly string[] Bools = ["true", "false"];

    /// <summary>
    /// Every key a preset may set. Display mode, VSync, the host FPS limit and
    /// the renderer are the player's own choice; correctness fixes, unstable
    /// options, save and input settings are never in a preset
    /// (docs/feature/performance_settings/, "Preset role").
    /// </summary>
    public static readonly IReadOnlyList<PresetKey> Keys =
    [
        new("output_resolution", PresetTarget.Graphics, "Launcher_SettingOutputResolution", "Launcher_ImpactGpu", ["720p", "1080p", "1440p", "4k"]),
        new("resolution_scale", PresetTarget.Graphics, "Launcher_SettingRenderScale", "Launcher_ImpactGpu", ["1", "2", "3", "4"]),
        new("anisotropic_override", PresetTarget.Graphics, "Launcher_SettingTextureFiltering", "Launcher_ImpactGpuSmall", ["-1", "1", "2", "3", "4", "5"]),
        new("swap_post_effect", PresetTarget.Graphics, "Launcher_SettingAntiAliasing", "Launcher_ImpactGpuSmall", ["none", "fxaa", "fxaa_extreme"]),
        new("frame_limit", PresetTarget.Graphics, "Launcher_SettingFrameLimit", "Launcher_ImpactPacing",
            GraphicsOptions.FrameLimits.Select(option => option.Value).ToArray()),
        new("disable_msaa", PresetTarget.Config, "Launcher_SettingDisableMsaa", "Launcher_ImpactGpu", Bools),
        new("prefer_performance_cores", PresetTarget.Config, "Launcher_SettingPerformanceCores", "Launcher_ImpactCpu", Bools),
        new("preload_game_data", PresetTarget.Config, "Launcher_SettingPreloadGameData", "Launcher_ImpactLoading", Bools),
    ];

    public static PresetKey? Key(string id) => Keys.FirstOrDefault(key => key.Id == id);

    private static readonly string[] Fills = ["outputFromDisplay", "frameLimitFromRefresh"];
    private static readonly string[] Conditions = ["gameGpu", "steamDeck", "hybridCpu", "windowsBefore11", "gameDrive", "minMemoryGb", "os"];
    private static readonly Regex LocaleKey = new(@"^Launcher_[A-Za-z0-9_]+$");

    // ---- Loading and checking presets.json ----

    /// <summary>
    /// Reads presets.json. Everything wrong with it goes into
    /// <paramref name="problems"/>; use the result only when that stays empty.
    /// </summary>
    public static PresetCatalog Parse(string json, List<string> problems)
    {
        var presets = new List<Preset>();
        var gpuTiers = new List<GpuTier>();
        var vramTiers = new List<VramTier>();
        var rules = new List<PresetRule>();
        string unknown = "";
        try
        {
            using JsonDocument document = JsonDocument.Parse(json, new JsonDocumentOptions { CommentHandling = JsonCommentHandling.Skip, AllowTrailingCommas = true });
            JsonElement root = document.RootElement;
            if (Int(root, "version") != 1) problems.Add("version must be 1");

            foreach (JsonElement item in Array(root, "presets"))
            {
                string id = Str(item, "id") ?? "";
                var settings = Settings(item, "settings", $"preset \"{id}\"", problems);
                presets.Add(new Preset(id, Bool(item, "tier"), Bool(item, "onlySteamDeck"),
                    Str(item, "nameKey") ?? "", Str(item, "descriptionKey") ?? "", settings));
            }
            foreach (JsonElement item in Array(root, "gpuTiers"))
            {
                string preset = Str(item, "preset") ?? "", pattern = Str(item, "match") ?? "";
                if (!uint.TryParse(Str(item, "vendor"), NumberStyles.HexNumber, CultureInfo.InvariantCulture, out uint vendor))
                    problems.Add($"GPU tier \"{pattern}\": vendor must be a hex PCI vendor id");
                try { gpuTiers.Add(new GpuTier(preset, vendor, new Regex(pattern, RegexOptions.IgnoreCase | RegexOptions.CultureInvariant))); }
                catch (ArgumentException) { problems.Add($"GPU tier \"{pattern}\": not a valid regular expression"); }
            }
            foreach (JsonElement item in Array(root, "vramTiers"))
                vramTiers.Add(new VramTier(item.TryGetProperty("minGb", out JsonElement gb) && gb.ValueKind == JsonValueKind.Number ? gb.GetDouble() : -1,
                    Str(item, "preset") ?? ""));
            unknown = Str(root, "unknownGpuPreset") ?? "";
            foreach (JsonElement item in Array(root, "rules"))
            {
                string id = Str(item, "id") ?? "";
                var when = new Dictionary<string, JsonElement>();
                if (item.TryGetProperty("when", out JsonElement whenElement) && whenElement.ValueKind == JsonValueKind.Object)
                    foreach (JsonProperty condition in whenElement.EnumerateObject())
                        when[condition.Name] = condition.Value.Clone();
                rules.Add(new PresetRule(id, when, Str(item, "fill"), Settings(item, "set", $"rule \"{id}\"", problems),
                    Str(item, "maxPreset"), Str(item, "recommend"), Str(item, "reasonKey") ?? ""));
            }
        }
        catch (JsonException exception)
        {
            problems.Add("not valid JSON: " + exception.Message);
        }
        var catalog = new PresetCatalog(presets, gpuTiers, vramTiers, unknown, rules);
        Check(catalog, problems);
        return catalog;
    }

    private static IEnumerable<JsonElement> Array(JsonElement element, string name) =>
        element.TryGetProperty(name, out JsonElement array) && array.ValueKind == JsonValueKind.Array ? array.EnumerateArray() : [];

    private static string? Str(JsonElement element, string name) =>
        element.TryGetProperty(name, out JsonElement value) && value.ValueKind == JsonValueKind.String ? value.GetString() : null;

    private static bool Bool(JsonElement element, string name) =>
        element.TryGetProperty(name, out JsonElement value) && value.ValueKind == JsonValueKind.True;

    private static int? Int(JsonElement element, string name) =>
        element.TryGetProperty(name, out JsonElement value) && value.TryGetInt32(out int number) ? number : null;

    private static Dictionary<string, string> Settings(JsonElement element, string name, string owner, List<string> problems)
    {
        var settings = new Dictionary<string, string>(StringComparer.Ordinal);
        if (!element.TryGetProperty(name, out JsonElement table)) return settings;
        if (table.ValueKind != JsonValueKind.Object)
        {
            problems.Add($"{owner}: {name} must be an object");
            return settings;
        }
        foreach (JsonProperty setting in table.EnumerateObject())
        {
            if (setting.Value.ValueKind != JsonValueKind.String)
                problems.Add($"{owner}: {setting.Name} must be a string, as the launcher writes it");
            else
                settings[setting.Name] = setting.Value.GetString()!;
        }
        return settings;
    }

    /// <summary>Every reference, key and value in the catalog must be one the launcher knows.</summary>
    private static void Check(PresetCatalog catalog, List<string> problems)
    {
        var ids = new HashSet<string>();
        foreach (Preset preset in catalog.Presets)
        {
            if (preset.Id.Length == 0 || !ids.Add(preset.Id)) problems.Add($"preset id \"{preset.Id}\" is empty or repeated");
            if (!LocaleKey.IsMatch(preset.NameKey) || !LocaleKey.IsMatch(preset.DescriptionKey))
                problems.Add($"preset \"{preset.Id}\": nameKey and descriptionKey must be Launcher_* keys");
            CheckSettings(preset.Settings, $"preset \"{preset.Id}\"", problems);
        }
        if (!catalog.Presets.Any(preset => preset.Tier)) problems.Add("no preset is a tier");

        void TierRef(string id, string owner)
        {
            if (catalog.Find(id) is not { Tier: true }) problems.Add($"{owner}: \"{id}\" is not a tier preset");
        }
        foreach (GpuTier tier in catalog.GpuTiers) TierRef(tier.Preset, $"GPU tier \"{tier.Match}\"");
        foreach (VramTier tier in catalog.VramTiers)
        {
            TierRef(tier.Preset, $"VRAM tier {tier.MinGb}");
            if (tier.MinGb < 0) problems.Add("VRAM tier: minGb must be a number of at least 0");
        }
        TierRef(catalog.UnknownGpuPreset, "unknownGpuPreset");

        var ruleIds = new HashSet<string>();
        foreach (PresetRule rule in catalog.Rules)
        {
            string owner = $"rule \"{rule.Id}\"";
            if (rule.Id.Length == 0 || !ruleIds.Add(rule.Id)) problems.Add($"{owner}: id is empty or repeated");
            if (!LocaleKey.IsMatch(rule.ReasonKey)) problems.Add($"{owner}: reasonKey must be a Launcher_* key");
            if (rule.Fill is null && rule.Set.Count == 0 && rule.MaxPreset is null && rule.Recommend is null)
                problems.Add($"{owner}: does nothing (needs fill, set, maxPreset or recommend)");
            if (rule.Fill is not null && !Fills.Contains(rule.Fill)) problems.Add($"{owner}: unknown fill \"{rule.Fill}\"");
            if (rule.MaxPreset is not null) TierRef(rule.MaxPreset, owner);
            if (rule.Recommend is not null && catalog.Find(rule.Recommend) is null) problems.Add($"{owner}: unknown preset \"{rule.Recommend}\"");
            CheckSettings(rule.Set, owner, problems);
            foreach ((string name, JsonElement value) in rule.When)
            {
                bool ok = name switch
                {
                    "steamDeck" or "hybridCpu" or "windowsBefore11" => value.ValueKind is JsonValueKind.True or JsonValueKind.False,
                    "gameGpu" => value.ValueKind == JsonValueKind.String && value.GetString() is "integrated" or "discrete",
                    "gameDrive" => value.ValueKind == JsonValueKind.String && value.GetString() is "hdd" or "ssd",
                    "os" => value.ValueKind == JsonValueKind.String && value.GetString() is "windows" or "linux",
                    "minMemoryGb" => value.ValueKind == JsonValueKind.Number && value.GetDouble() >= 0,
                    _ => false,
                };
                if (!ok)
                    problems.Add(Conditions.Contains(name) ? $"{owner}: bad value for \"{name}\"" : $"{owner}: unknown condition \"{name}\"");
            }
        }
    }

    private static void CheckSettings(IReadOnlyDictionary<string, string> settings, string owner, List<string> problems)
    {
        foreach ((string id, string value) in settings)
        {
            if (Key(id) is not PresetKey key) problems.Add($"{owner}: \"{id}\" is not a setting presets may change");
            else if (!key.Values.Contains(value)) problems.Add($"{owner}: \"{value}\" is not a value {id} accepts");
        }
    }

    /// <summary>The presets.json built into the launcher.</summary>
    public static string EmbeddedJson()
    {
        using Stream? stream = Assembly.GetExecutingAssembly().GetManifestResourceStream("presets.json");
        if (stream is null) throw new InvalidOperationException("presets.json is not embedded in the launcher");
        using var reader = new StreamReader(stream, Encoding.UTF8);
        return reader.ReadToEnd();
    }

    /// <summary>
    /// The catalog to use: a valid presets.json next to the launcher, else the
    /// built-in one. <paramref name="overrideProblem"/> says why a file that is
    /// there was not used.
    /// </summary>
    public static PresetCatalog Load(string? directory, out string? overrideProblem)
    {
        overrideProblem = null;
        string? path = directory is null ? null : Path.Combine(directory, "presets.json");
        if (path is not null && File.Exists(path))
        {
            var problems = new List<string>();
            try
            {
                PresetCatalog local = Parse(File.ReadAllText(path), problems);
                if (problems.Count == 0) return local;
            }
            catch (IOException exception) { problems.Add(exception.Message); }
            overrideProblem = problems[0];
        }
        var builtInProblems = new List<string>();
        PresetCatalog builtIn = Parse(EmbeddedJson(), builtInProblems);
        if (builtInProblems.Count > 0) throw new InvalidOperationException("The built-in presets.json is invalid: " + builtInProblems[0]);
        return builtIn;
    }

    // ---- Picking ----

    public static Recommendation Recommend(PresetCatalog catalog, HardwareReport report)
    {
        var reasons = new List<Reason>();
        List<Preset> visible = catalog.Presets.Where(preset => !preset.OnlySteamDeck || report.SteamDeck).ToList();
        List<string> tiers = visible.Where(preset => preset.Tier).Select(preset => preset.Id).ToList();

        // The GPU decides the tier: in a recomp the CPU work is the same at every
        // tier, and the tiers differ in GPU cost (render scale, MSAA).
        string recommended = catalog.UnknownGpuPreset;
        GpuInfo? gpu = report.GameGpu;
        if (gpu is null)
            reasons.Add(new Reason("Launcher_ReasonGpuUnknown", []));
        else if (catalog.GpuTiers.FirstOrDefault(tier => tier.Vendor == gpu.VendorId && tier.Match.IsMatch(gpu.Name)) is GpuTier match)
        {
            recommended = match.Preset;
            reasons.Add(new Reason("Launcher_ReasonGpuTier", [gpu.Name]));
        }
        else if (gpu.Kind == GpuKind.Integrated)
        {
            recommended = tiers[0];
            reasons.Add(new Reason("Launcher_ReasonGpuTier", [gpu.Name]));
        }
        else if (gpu.DedicatedMemoryBytes is ulong vram &&
                 catalog.VramTiers.FirstOrDefault(tier => vram >= tier.MinGb * GiB * 0.9) is VramTier byMemory)
        {
            recommended = byMemory.Preset;
            reasons.Add(new Reason("Launcher_ReasonGpuMemory", [gpu.Name, HardwareProbe.FormatMemory(vram)]));
        }
        else
            reasons.Add(new Reason("Launcher_ReasonGpuUnknown", []));

        // Machine values the presets leave out (output size, FPS cap, CPU and disk options).
        var fills = new Dictionary<string, string>(StringComparer.Ordinal);
        foreach (PresetRule rule in catalog.Rules)
        {
            if (!rule.When.All(condition => Holds(condition.Key, condition.Value, report))) continue;
            bool explained = false;
            if (rule.Fill is not null && Fill(rule.Fill, report) is { } filled)
            {
                foreach ((string key, string value) in filled.Values) fills.TryAdd(key, value);
                if (filled.Args is not null)
                {
                    reasons.Add(new Reason(rule.ReasonKey, filled.Args));
                    explained = true;
                }
            }
            foreach ((string key, string value) in rule.Set) fills.TryAdd(key, value);
            if (rule.MaxPreset is not null && tiers.IndexOf(recommended) > tiers.IndexOf(rule.MaxPreset))
                recommended = rule.MaxPreset;
            if (rule.Recommend is not null && visible.Any(preset => preset.Id == rule.Recommend))
                recommended = rule.Recommend;
            if (!explained && (rule.Set.Count > 0 || rule.MaxPreset is not null || rule.Recommend is not null))
                reasons.Add(new Reason(rule.ReasonKey, []));
        }

        var resolved = new Dictionary<string, IReadOnlyDictionary<string, string>>();
        foreach (Preset preset in visible)
        {
            var settings = new Dictionary<string, string>(preset.Settings, StringComparer.Ordinal);
            foreach ((string key, string value) in fills) settings.TryAdd(key, value);
            resolved[preset.Id] = settings;
        }
        if (!resolved.ContainsKey(recommended)) recommended = tiers[0];
        return new Recommendation(recommended, reasons, visible, resolved);
    }

    private static bool Holds(string name, JsonElement value, HardwareReport report) => name switch
    {
        "gameGpu" => report.GameGpu?.Kind == (value.GetString() == "integrated" ? GpuKind.Integrated : GpuKind.Discrete),
        "steamDeck" => report.SteamDeck == value.GetBoolean(),
        "hybridCpu" => report.Cpu.Hybrid == value.GetBoolean(),
        // Windows 10 has no Thread Director (src/core/fable2_cpu_affinity.h).
        "windowsBefore11" => (report.WindowsBuild is int build && build < 22000) == value.GetBoolean(),
        "gameDrive" => report.GameDrive == (value.GetString() == "hdd" ? DriveKind.Hdd : DriveKind.Ssd),
        // Installed 16 GB can read as 15.5 on Linux, so allow 10%.
        "minMemoryGb" => report.MemoryBytes is ulong memory && memory >= value.GetDouble() * GiB * 0.9,
        "os" => report.IsWindows == (value.GetString() == "windows"),
        _ => false,
    };

    private static readonly (string Tag, int Width, int Height)[] Outputs =
        [("4k", 3840, 2160), ("1440p", 2560, 1440), ("1080p", 1920, 1080), ("720p", 1280, 720)];

    /// <summary>A fill's values, and the arguments of its reason (null: nothing worth saying).</summary>
    private static (Dictionary<string, string> Values, object[]? Args)? Fill(string fill, HardwareReport report)
    {
        DisplayInfo? display = report.Display;
        switch (fill)
        {
            case "outputFromDisplay":
                if (display is null) return null;
                // The largest output that fits the screen: 3440 × 1440 gets 1440p, a Steam Deck's 1280 × 800 gets 720p.
                var output = Outputs.FirstOrDefault(o => o.Width <= display.Width && o.Height <= display.Height);
                if (output.Tag is null) output = Outputs[^1];
                return (new() { ["output_resolution"] = output.Tag },
                    [$"{output.Width} × {output.Height}", display.Width, display.Height]);
            case "frameLimitFromRefresh":
                // Never Unlimited (experimental): 60, or 30 on a display that cannot show 60.
                if (display is null) return (new() { ["frame_limit"] = "60" }, null);
                string limit = display.RefreshHz >= 59 ? "60" : "30";
                return (new() { ["frame_limit"] = limit }, [limit, display.RefreshHz]);
            default:
                return null;
        }
    }

    // ---- Comparing ----

    /// <summary>What applying <paramref name="target"/> changes, in the order of Keys.</summary>
    public static IReadOnlyList<SettingChange> Diff(IReadOnlyDictionary<string, string> current, IReadOnlyDictionary<string, string> target)
    {
        var changes = new List<SettingChange>();
        foreach (PresetKey key in Keys)
        {
            if (!target.TryGetValue(key.Id, out string? to)) continue;
            string? from = current.TryGetValue(key.Id, out string? value) ? value : null;
            if (!string.Equals(from, to, StringComparison.OrdinalIgnoreCase)) changes.Add(new SettingChange(key, from, to));
        }
        return changes;
    }

    /// <summary>The preset the current settings equal, the recommended one first; null is Custom.</summary>
    public static string? Match(Recommendation recommendation, IReadOnlyDictionary<string, string> current)
    {
        IEnumerable<string> order = new[] { recommendation.PresetId }
            .Concat(recommendation.Visible.Select(preset => preset.Id).Where(id => id != recommendation.PresetId));
        return order.FirstOrDefault(id => Diff(current, recommendation.Resolved[id]).Count == 0);
    }
}

/// <summary>
/// What the launcher remembers about presets, next to the game's settings:
/// whether the first-launch question was asked (launcher-presets.toml), and the
/// player's own settings from before a preset was applied, as exact copies
/// (*.preset.bak). Root *.toml and *.bak files are the player's own, so an
/// in-place upgrade never touches them (ReleaseUpgrade.IsUserOwned).
/// </summary>
public static class PresetState
{
    public const string StateFile = "launcher-presets.toml";
    public const string BackupSuffix = ".preset.bak";
    public static readonly string[] SettingsFiles = ["fable_2.toml", "launcher-settings.toml", "fable2_config.toml"];

    /// <summary><paramref name="Snapshot"/>: the settings files that existed when it was taken; null when there is none.</summary>
    public sealed record State(bool Prompted, IReadOnlyList<string>? Snapshot);

    public static State Read(string directory)
    {
        bool prompted = false;
        IReadOnlyList<string>? snapshot = null;
        string path = Path.Combine(directory, StateFile);
        if (!File.Exists(path)) return new State(false, null);
        foreach (string raw in File.ReadAllLines(path))
        {
            string line = raw.Trim();
            int eq = line.IndexOf('=');
            if (line.StartsWith('#') || eq < 0) continue;
            string key = line[..eq].Trim(), value = line[(eq + 1)..].Trim().Trim('"');
            if (key == "prompted") prompted = value == "true";
            else if (key == "snapshot")
                snapshot = value.Split(',', StringSplitOptions.RemoveEmptyEntries | StringSplitOptions.TrimEntries)
                    .Where(name => SettingsFiles.Contains(name)).ToList();
        }
        return new State(prompted, snapshot);
    }

    public static void Write(string directory, State state)
    {
        var sb = new StringBuilder();
        sb.AppendLine("# Recommended settings, written by the launcher.");
        sb.AppendLine("# prompted: the first-launch question was answered.");
        sb.AppendLine("# snapshot: settings files saved as *" + BackupSuffix + " before a preset was applied (Revert).");
        sb.AppendLine("prompted = " + (state.Prompted ? "true" : "false"));
        if (state.Snapshot is not null) sb.AppendLine($"snapshot = \"{string.Join(',', state.Snapshot)}\"");
        File.WriteAllText(Path.Combine(directory, StateFile), sb.ToString());
    }

    public static void MarkPrompted(string directory) => Write(directory, Read(directory) with { Prompted = true });

    /// <summary>Copies the settings files as they are now, replacing any earlier snapshot.</summary>
    public static void TakeSnapshot(string directory)
    {
        var existing = new List<string>();
        foreach (string name in SettingsFiles)
        {
            string file = Path.Combine(directory, name), backup = file + BackupSuffix;
            if (File.Exists(file))
            {
                File.Copy(file, backup, overwrite: true);
                existing.Add(name);
            }
            else if (File.Exists(backup)) File.Delete(backup);
        }
        Write(directory, Read(directory) with { Snapshot = existing });
    }

    public static bool HasSnapshot(string directory) => Read(directory).Snapshot is not null;

    /// <summary>
    /// Puts the settings files back exactly as the snapshot found them (one
    /// that did not exist then is removed) and forgets the snapshot. False when
    /// there is none.
    /// </summary>
    public static bool Revert(string directory)
    {
        State state = Read(directory);
        if (state.Snapshot is null) return false;
        foreach (string name in SettingsFiles)
        {
            string file = Path.Combine(directory, name), backup = file + BackupSuffix;
            if (state.Snapshot.Contains(name))
            {
                if (File.Exists(backup)) File.Copy(backup, file, overwrite: true);
            }
            else if (File.Exists(file)) File.Delete(file);
            if (File.Exists(backup)) File.Delete(backup);
        }
        Write(directory, state with { Snapshot = null });
        return true;
    }
}
