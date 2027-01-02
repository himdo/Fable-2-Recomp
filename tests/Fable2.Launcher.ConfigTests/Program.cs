using Fable2Launcher;
using Fable2Launcher.Constants;
using System.Security.Cryptography;
using System.Text;
using System.Xml.Linq;

string testDirectory = Path.Combine(Path.GetTempPath(), "fable2-launcher-config-test-" + Guid.NewGuid());
Directory.CreateDirectory(testDirectory);

try
{
    PortuguesePackTests.Run(Path.Combine(testDirectory, "pack"));
    LocalizationTests.Run(Path.Combine(testDirectory, "localization"));
    PrepareStepTests.Run(Path.Combine(testDirectory, "prepare"));
    PerfTests.Run(Path.Combine(testDirectory, "perf"));
    HardwareProbeTests.Run();
    RecommendedSettingsTests.Run(Path.Combine(testDirectory, "presets"));
    string configPath = Path.Combine(testDirectory, "fable_2.toml");
    const string original = "# existing config\nresolution = \"720p\" # keep this note\ncustom_mod = true\n";
    File.WriteAllText(configPath, original);

    var settings = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase)
    {
        ["resolution"] = "\"4k\"",
        ["window_width"] = "3840",
        ["resolution_scale"] = "3",
        ["vsync"] = "true"
    };
    string[] order = ["resolution", "window_width", "resolution_scale", "vsync"];

    LauncherConfigFile.WriteValues(configPath, settings, order);
    string updated = File.ReadAllText(configPath);
    Require(updated.Contains("resolution = \"4k\" # keep this note"), "managed value was not updated");
    Require(updated.Contains("custom_mod = true"), "unknown setting was not preserved");
    Require(updated.Contains("resolution_scale = 3"), "missing setting was not appended");
    Require(updated.Contains("window_width = 3840"), "output width was not appended");
    Require(File.ReadAllText(configPath + ".launcher-backup") == original, "backup differs from original");

    settings["resolution"] = "\"1080p\"";
    LauncherConfigFile.WriteValues(configPath, settings, order);
    Require(File.ReadAllText(configPath + ".launcher-backup") == original, "first backup was overwritten");

    Dictionary<string, string> roundTrip = LauncherConfigFile.ReadValues(configPath);
    Require(roundTrip["resolution"] == "\"1080p\"", "roundtrip resolution failed");
    Require(roundTrip["custom_mod"] == "true", "roundtrip unknown setting failed");
    Console.WriteLine("Launcher configuration roundtrip passed.");

    foreach (string aa in new[] { "none", "fxaa", "fxaa_extreme" })
    {
        var graphics = GraphicsSettings.Create("4k", "3", "5", aa, "borderless", true);
        Require(graphics["resolution"] == "\"\"", "guest resolution must remain native");
        Require(graphics["window_width"] == "3840" && graphics["window_height"] == "2160", "output dimensions failed");
        Require(graphics["resolution_scale"] == "3", "render scale failed");
        Require(graphics["anisotropic_override"] == "5", "16x filtering enum failed");
        Require(graphics["swap_post_effect"] == $"\"{aa}\"", "AA option failed");
        LauncherConfigFile.WriteValues(configPath, graphics, GraphicsSettings.ManagedKeys);
        Require(LauncherConfigFile.ReadValues(configPath)["swap_post_effect"] == $"\"{aa}\"", "AA roundtrip failed");
    }
    var windowed = GraphicsSettings.Create("720p", "1", "-1", "none", "windowed", false);
    Require(windowed["fullscreen"] == "false" && windowed["vsync"] == "false", "windowed/vsync failed");
    Require(GraphicsSettings.Create("1440p", "2", "4", "fxaa", "exclusive", true)["fullscreen_exclusive"] == "true", "exclusive fullscreen failed");
    RequireThrows(() => GraphicsSettings.Create("8k", "3", "5", "none", "windowed", true), "unsupported resolution accepted");
    RequireThrows(() => GraphicsSettings.Create("4k", "3", "5", "unknown", "windowed", true), "unsupported AA accepted");
    foreach (string cap in GraphicsOptions.FrameLimits.Select(option => option.Value))
    {
        var capped = GraphicsSettings.Create("1080p", "2", "4", "none", "windowed", false, cap);
        Require(capped["frame_limit"] == cap, "FPS limit mapping failed");
        Require(capped["guest_vblank_pacing"] == (cap == "30" ? "true" : "false"), "legacy guest 30-FPS gate was not handled");
        Require(capped["vsync"] == "false", "guest pacing changed host VSync");
        LauncherConfigFile.WriteValues(configPath, capped, GraphicsSettings.ManagedKeys);
        Require(LauncherConfigFile.ReadValues(configPath)["frame_limit"] == cap, "FPS limit roundtrip failed");
        Require(!capped.ContainsKey("video_mode_refresh_rate"), "FPS cap changed guest refresh mode");
    }
    foreach (string invalid in new[] { "-1", "241", "143", "144.5", "unknown" })
        RequireThrows(() => GraphicsSettings.Create("1080p", "2", "4", "none", "windowed", true, invalid), "unsupported FPS preset accepted");
    Require(GraphicsOptions.FrameLimits.Any(option => option.Value == "144"), "144 FPS preset missing");
    Console.WriteLine("30/60/120/144/165/240/unlimited mapping, validation and persistence passed.");
    Require(GraphicsSettings.Create("1080p", "2", "4", "none", "windowed", true)["host_frame_limit"] == "0", "host FPS limit is not off by default");
    foreach (string cap in GraphicsOptions.HostFrameLimits.Select(option => option.Value))
    {
        var hostCapped = GraphicsSettings.Create("1080p", "2", "4", "none", "windowed", true, "60", cap);
        Require(hostCapped["host_frame_limit"] == cap && hostCapped["frame_limit"] == "60", "host FPS limit mapping failed");
        LauncherConfigFile.WriteValues(configPath, hostCapped, GraphicsSettings.ManagedKeys);
        Require(LauncherConfigFile.ReadValues(configPath)["host_frame_limit"] == cap, "host FPS limit roundtrip failed");
    }
    foreach (string invalid in new[] { "-1", "241", "61", "unknown" })
        RequireThrows(() => GraphicsSettings.Create("1080p", "2", "4", "none", "windowed", true, "0", invalid), "unsupported host FPS preset accepted");
    Console.WriteLine("Host FPS limit mapping, validation and persistence passed.");

    // The footer's Renderer picker: the gpu_plugin cvar is a managed key, the
    // per-OS option lists are right, and the value roundtrips through the
    // managed write path the launcher saves with.
    Require(GraphicsSettings.ManagedKeys.Contains("gpu_plugin"), "gpu_plugin is not a managed key");
    Require(GraphicsOptions.Renderers.Any(option => option.Value == GraphicsOptions.DefaultRenderer),
            "the default renderer is not offered");
    if (OperatingSystem.IsWindows())
        Require(GraphicsOptions.Renderers.Length == 2 &&
                    GraphicsOptions.Renderers.Any(option => option.Value == "xenos-vulkan"),
                "Windows must offer D3D12 and Vulkan");
    else
        Require(GraphicsOptions.Renderers.Length == 1 && GraphicsOptions.Renderers[0].Value == "xenos",
                "Linux must offer Vulkan only");
    var rendererChoice = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase)
    {
        ["gpu_plugin"] = "xenos-vulkan"
    };
    LauncherConfigFile.WriteValues(configPath, rendererChoice, GraphicsSettings.ManagedKeys);
    Require(LauncherConfigFile.ReadValues(configPath)["gpu_plugin"] == "xenos-vulkan",
            "gpu_plugin roundtrip failed");
    Console.WriteLine("Renderer selection persistence passed.");

    var preferred = GraphicsSettings.Create("4k", "3", "4", "fxaa", "windowed", false, "60");
    string preferencesPath = Path.Combine(testDirectory, "launcher-settings.toml");
    LauncherConfigFile.WriteValues(preferencesPath, preferred, GraphicsSettings.ManagedKeys);
    // Simulate runtime serialization/replacement, then reopen the launcher.
    File.WriteAllText(configPath, "window_width = 1280\nwindow_height = 720\nresolution_scale = 1\ncustom_mod = true\n");
    var restored = LauncherConfigFile.ReadLauncherValues(testDirectory);
    foreach ((string key, string value) in preferred)
        Require(restored[key] == value, "saved launcher choice was lost: " + key);
    Require(restored["custom_mod"] == "true", "runtime-only option was lost");
    LauncherConfigFile.WriteValues(configPath, restored, GraphicsSettings.ManagedKeys);
    Require(LauncherConfigFile.ReadValues(configPath)["resolution_scale"] == "3", "launch writeback lost scale");
    File.Delete(preferencesPath);
    Require(LauncherConfigFile.ReadLauncherValues(testDirectory)["window_width"] == "3840", "legacy config import failed");
    Console.WriteLine("Launcher preferences survive runtime rewrites; legacy config import passed.");

    string tablePath = Path.Combine(testDirectory, "tables.toml");
    File.WriteAllText(tablePath, "custom = \"keep # literal\"\n[other]\nvsync = false\n");
    LauncherConfigFile.WriteValues(tablePath, windowed, GraphicsSettings.ManagedKeys);
    string tableContent = File.ReadAllText(tablePath);
    Require(tableContent.Contains("[other]\nvsync = false") || tableContent.Contains("[other]\r\nvsync = false"), "unrelated table was modified");
    Require(tableContent.Contains("custom = \"keep # literal\""), "unknown string was changed");
    Require(tableContent.IndexOf("window_width", StringComparison.Ordinal) < tableContent.IndexOf("[other]", StringComparison.Ordinal), "root key appended inside table");
    Require(LauncherConfigFile.ReadValues(tablePath)["vsync"] == "false", "root value not loaded");
    Console.WriteLine("Graphics options, anti-aliasing and table preservation passed.");

    // fable_2.toml as the game's F4 menu saves it: the SDK's scoped names in tables
    // (toml++ indents nested ones), limits as floats. A root key still wins.
    string scopedPath = Path.Combine(testDirectory, "scoped.toml");
    File.WriteAllText(scopedPath,
        "custom_mod = true\nvsync = true\n\n" +
        "[fable2]\nresolution_scale = 4\n\n" +
        "[gpu]\ndriver = 'vulkan'\nframe_limit = 144.0\nresolution_scale_x = 3\nvsync = false\n\n" +
        "    [gpu.xenos]\n    guest_frame_limit = 120.0 # mine\n    swap_post_effect = 'fxaa'\n\n" +
        "[ui]\nwindow_width = 1280\n");
    var savedByGame = LauncherConfigFile.ReadGameValues(scopedPath);
    Require(savedByGame["frame_limit"] == "120" && savedByGame["host_frame_limit"] == "144", "the SDK's frame limits were not read");
    Require(savedByGame["gpu_plugin"] == "\"xenos-vulkan\"", "gpu.driver was not read as the renderer");
    Require(savedByGame["resolution_scale"] == "3" && savedByGame["window_width"] == "1280", "a scoped setting was not read");
    Require(savedByGame["swap_post_effect"] == "'fxaa'", "a nested table was not read");
    Require(savedByGame["vsync"] == "true" && savedByGame["custom_mod"] == "true", "a root key did not win");
    Require(GraphicsSettings.EngineNames.Values.Append("guest_vblank_pacing").ToHashSet().SetEquals(GraphicsSettings.ManagedKeys),
        "a managed key has no scoped name");
    Console.WriteLine("fable_2.toml in the SDK's tables passed.");

    // The launcher's theme (App.axaml): the dropdown contrast styles must
    // stay, and no global TextBlock style may force a foreground (that would
    // override the dropdowns' own colours, the regression the WPF test caught).
    string appXaml = Path.Combine(AppContext.BaseDirectory, "TestData", "App.axaml");
    XNamespace axaml = "https://github.com/avaloniaui";
    var styles = XDocument.Load(appXaml).Descendants(axaml + "Style").ToList();
    Require(!styles.Any(style => ((string?)style.Attribute("Selector"))?.Contains("TextBlock") == true &&
                                 style.Elements(axaml + "Setter").Any(setter => (string?)setter.Attribute("Property") == "Foreground")),
        "a global TextBlock style would override the dropdown text colours");
    foreach (string selector in new[] { "ComboBox", "ComboBoxItem" })
    {
        var style = styles.Single(style => (string?)style.Attribute("Selector") == selector);
        Require(style.Elements(axaml + "Setter").Any(setter => (string?)setter.Attribute("Property") == "Foreground" && (string?)setter.Attribute("Value") == "#FF172020"), "dropdown foreground regression");
        Require(style.Elements(axaml + "Setter").Any(setter => (string?)setter.Attribute("Property") == "Background" && (string?)setter.Attribute("Value") == "#FFF3EEE4"), "dropdown background regression");
    }
    Console.WriteLine("Dropdown text inheritance and contrast styles passed.");

    var supported = GameVersions.All.Where(v => v.Compatible && v.CodeGroup == GameVersions.CodeGroup).ToArray();
    foreach (GameVersion version in GameVersions.All)
    {
        var files = version.RequiredFiles.ToHashSet(StringComparer.Ordinal);
        var directories = new HashSet<string>(StringComparer.Ordinal);
        var result = GameCompatibilityInspector.Classify(version.Hash, files.Contains, directories.Contains);
        Require(result.Supported == supported.Contains(version), "catalogue compatibility differs: " + version.Id);
        Require(result.Message == version.Reason, "catalogue reason differs: " + version.Id);
        if (!result.Supported) continue;
        Require(result.Profile == version.Id && result.Label == version.Name + " detected", "catalogue identity differs");
        Require(GameCompatibilityInspector.Classify(version.Hash.ToUpperInvariant(), files.Contains, directories.Contains).Supported,
            "case-insensitive SHA-256 recognition failed");
        foreach (string marker in version.RequiredFiles)
        {
            files.Remove(marker);
            Require(!GameCompatibilityInspector.Classify(version.Hash, files.Contains, directories.Contains).Supported,
                "missing marker accepted: " + marker);
            files.Add(marker);
        }
        if (version.RejectFiles.Length + version.RejectDirectories.Length > 0)
        {
            files.UnionWith(version.RejectFiles);
            directories.UnionWith(version.RejectDirectories);
            Require(!GameCompatibilityInspector.Classify(version.Hash, files.Contains, directories.Contains).Supported,
                "mixed content accepted: " + version.Id);
            foreach (string marker in version.RejectFiles)
            {
                files.Remove(marker);
                Require(GameCompatibilityInspector.Classify(version.Hash, files.Contains, directories.Contains).Supported,
                    "partial rejection rule rejected a matching dump");
                files.Add(marker);
            }
        }
    }
    Require(!GameCompatibilityInspector.Classify("unknown", _ => true, _ => true).Supported, "unknown hash accepted");

    // Extraction hash gate: the only signal available before any content exists.
    foreach (GameVersion version in GameVersions.All)
    {
        (bool gateOk, string gateMessage) = GameCompatibilityInspector.CheckHash(version.Hash);
        Require(gateOk == supported.Contains(version), "extraction hash gate differs: " + version.Id);
        if (gateOk) Require(gateMessage == version.Name, "extraction hash gate identity differs: " + version.Id);
        Require(GameCompatibilityInspector.CheckHash(version.Hash.ToUpperInvariant()).Ok == gateOk,
            "case-insensitive SHA-256 gate failed: " + version.Id);
    }
    (bool unknownGateOk, string unknownGateMessage) = GameCompatibilityInspector.CheckHash(new string('f', 64));
    Require(!unknownGateOk && unknownGateMessage.Contains(new string('f', 64)),
        "unknown hash gate accepted or hid the hash");
    Console.WriteLine("Extraction hash gate (known-good default.xex hashes) passed.");

    // Synthetic GDFX disc image: proves the two-phase, hash-gated extraction
    // path without needing a 6.3 GB retail dump.
    byte[] xexBytes = Encoding.UTF8.GetBytes("SYNTHETIC-DEFAULT-XEX-" + new string('x', 4096));
    byte[] nestedBytes = Encoding.UTF8.GetBytes("hello from data/nested.txt");
    byte[] artBytes = new byte[3000];
    Random.Shared.NextBytes(artBytes);
    // GDFX layout, one region per sector group (no overlaps):
    //   sector 0: root directory, sector 1: data/ directory,
    //   sectors 2-4: default.xex, sectors 5-6: nxeart, sector 7: data/nested.txt
    const long gdfxBase = 0x10000; // headerOffset 0x20000 - 0x10000
    string imagePath = Path.Combine(testDirectory, "synthetic.iso");
    string gdfxOut = Path.Combine(testDirectory, "gdfx-out");
    using (FileStream image = new(imagePath, FileMode.Create))
    {
        image.SetLength(0x20000 + 0x24); // must extend past the GDFX header
        image.Seek(gdfxBase + 0 * 2048, SeekOrigin.Begin);          // root directory (sector 0)
        WriteGdfxEntry(image, 2, (uint)xexBytes.Length, 0x80, "default.xex");
        WriteGdfxEntry(image, 1, 0x800, 0x10, "data");
        WriteGdfxEntry(image, 5, (uint)artBytes.Length, 0x80, "nxeart");
        image.Write(BitConverter.GetBytes(uint.MaxValue));
        image.Seek(gdfxBase + 1 * 2048, SeekOrigin.Begin);          // data/ directory (sector 1)
        WriteGdfxEntry(image, 7, (uint)nestedBytes.Length, 0x80, "nested.txt");
        image.Write(BitConverter.GetBytes(uint.MaxValue));
        image.Seek(gdfxBase + 2 * 2048, SeekOrigin.Begin); image.Write(xexBytes);
        image.Seek(gdfxBase + 5 * 2048, SeekOrigin.Begin); image.Write(artBytes);
        image.Seek(gdfxBase + 7 * 2048, SeekOrigin.Begin); image.Write(nestedBytes);
        image.Seek(0x20000, SeekOrigin.Begin);                      // GDFX header
        image.Write("MICROSOFT*XBOX*MEDIA"u8.ToArray());
        image.Write(BitConverter.GetBytes(0u));                     // rootSector
        image.Write(BitConverter.GetBytes(0x800u));                 // rootSize
        image.Write(BitConverter.GetBytes(0L));                     // creation time
    }
    using (DiscExtraction disc = DiscExtraction.Open(imagePath, _ => { }))
    {
        Require(disc.DefaultXex is not null, "synthetic default.xex was not found");
        var progress = new ExtractionProgress(disc.Plan);
        var rootsDone = new List<string>();
        progress.RootCompleted += name => rootsDone.Add(name);
        string xexHash = disc.ExtractXex(gdfxOut, _ => { }, progress);
        string expectedHash = Convert.ToHexString(SHA256.HashData(xexBytes)).ToLowerInvariant();
        Require(xexHash == expectedHash, "extracted default.xex hash does not match source bytes");
        Require(File.ReadAllBytes(Path.Combine(gdfxOut, "default.xex")).SequenceEqual(xexBytes),
            "extracted default.xex bytes differ");
        (bool syntheticGateOk, string syntheticGateMessage) = GameCompatibilityInspector.CheckHash(xexHash);
        Require(!syntheticGateOk && syntheticGateMessage.Contains(xexHash),
            "synthetic (unsupported) XEX passed the extraction gate");
        (int remainingFiles, long remainingBytes) = disc.ExtractRemaining(gdfxOut, _ => { }, progress);
        Require(remainingFiles == 2 && remainingBytes == nestedBytes.Length + artBytes.Length,
            "remaining extraction counts differ");
        Require(File.ReadAllBytes(Path.Combine(gdfxOut, "data/nested.txt")).SequenceEqual(nestedBytes),
            "nested extracted file bytes differ");
        Require(File.ReadAllBytes(Path.Combine(gdfxOut, "nxeart")).SequenceEqual(artBytes),
            "root extracted file bytes differ");
        // Structured progress: the whole disc is accounted for and every top-level
        // item is reported complete by the time both phases finish.
        Require(progress.TotalBytes == (long)xexBytes.Length + artBytes.Length + nestedBytes.Length,
            "progress total bytes differ");
        Require(progress.CompletedBytes == progress.TotalBytes, "completed bytes do not reach the total");
        Require(progress.Percent == 100.0, "progress did not reach 100%");
        Require(rootsDone.Count == 3, "expected 3 top-level items reported complete");
        foreach (string root in new[] { "default.xex", "data", "nxeart" })
            Require(rootsDone.Contains(root), "root item not reported complete: " + root);

        // Cancellation: flipping the stop flag mid-extraction aborts with a clean
        // stop (ExtractionCancelledException), not a generic error.
        bool stop = false;
        var cancelProgress = new ExtractionProgress(disc.Plan, () => stop);
        string _ = disc.ExtractXex(gdfxOut, _ => { }, cancelProgress);  // completes (not yet stopped)
        stop = true;
        Exception? cancelEx = null;
        try { disc.ExtractRemaining(gdfxOut, _ => { }, cancelProgress); }
        catch (Exception ex) { cancelEx = ex; }
        Require(cancelEx is ExtractionCancelledException,
            "cancellation did not abort with ExtractionCancelledException: "
            + (cancelEx?.GetType().Name ?? "no exception"));
    }
    Console.WriteLine("Synthetic GDFX two-phase extraction (hash-gated) passed.");

    PrepareStepTests.RunFromDisc(Path.Combine(testDirectory, "prepare-disc"), imagePath);

    string extractRoot = Path.Combine(testDirectory, "extract");
    Require(X360Extract.X360Disc.ResolveInside(extractRoot, "a/b.bin") == Path.Combine(extractRoot, "a", "b.bin"),
        "A normal disc path must resolve inside the output folder");
    foreach (string unsafePath in new[] { "../evil.bin", "a/../../evil.bin", "..\\evil.bin", Path.Combine(testDirectory, "evil.bin"), "../extract-sibling/evil.bin" })
    {
        RequireThrows(() => X360Extract.X360Disc.ResolveInside(extractRoot, unsafePath),
            "Disc path escaped the output folder: " + unsafePath);
    }
    Console.WriteLine("Disc paths cannot escape the output folder passed.");

    // A file that is not an Xbox 360 disc must be refused, not scanned forever.
    // Each case runs with a time limit so a scan that never ends fails the test.
    foreach (int size in new[] { 0, 10, 20, 21, 4096 })
    {
        string notADisc = Path.Combine(testDirectory, "not-a-disc-" + size + ".iso");
        File.WriteAllBytes(notADisc, new byte[size]);
        Exception? scanError = null;
        var scan = Task.Run(() =>
        {
            try { X360Extract.X360Disc.Open(notADisc).Dispose(); }
            catch (Exception ex) { scanError = ex; }
        });
        Require(scan.Wait(TimeSpan.FromSeconds(60)), "scanning a " + size + "-byte file without a disc header did not finish");
        Require(scanError is InvalidDataException,
            "a " + size + "-byte file without a disc header was not refused: " + (scanError?.GetType().Name ?? "no exception"));
    }
    Console.WriteLine("Files without a disc header are refused passed.");
    // A synthetic extra locale proves that no classifier branch needs adding.
    GameVersion extra = supported[0] with { Id = "synthetic-locale", Hash = new string('a', 64),
        Name = "Synthetic locale", Language = 6 };
    Require(GameCompatibilityInspector.Classify(extra.Hash, _ => true, _ => false, [extra]).Supported,
        "extensible catalogue classification failed");
    Require(!GameCompatibilityInspector.Classify(extra.Hash, _ => true, _ => false,
        [extra with { Compatible = false }]).Supported, "explicitly denied extra locale accepted");
    Require(!GameCompatibilityInspector.Classify(extra.Hash, _ => true, _ => false,
        [extra with { CodeGroup = "unverified" }]).Supported, "unvalidated guest-code group accepted");

    File.WriteAllText(Path.Combine(testDirectory, UpgradePaths.Game), "synthetic fixture, not an executable");
    string descriptorPath = Path.Combine(testDirectory, "fable2_build.json");
    // Marker predicates: every required file present, but never the version's
    // own reject markers, so classification cannot fall into "mixed content".
    bool HasFile(GameVersion version, string path) => !version.RejectFiles.Contains(path, StringComparer.Ordinal);
    bool HasDirectory(GameVersion version, string path) => !version.RejectDirectories.Contains(path, StringComparer.Ordinal);
    foreach (GameVersion version in supported)
    {
        var result = GameCompatibilityInspector.Classify(version.Hash, p => HasFile(version, p), p => HasDirectory(version, p));
        Require(result.Supported, "launch-planner fixture classified unsupported: " + version.Id);
        if (version.Id == GameVersions.DefaultProfile)
            GameLaunchPlanner.Create(testDirectory, testDirectory, result);
        else
            RequireThrows(() => GameLaunchPlanner.Create(testDirectory, testDirectory, result), "legacy executable accepted another profile");
    }
    foreach (GameVersion selected in supported)
    {
        File.WriteAllText(descriptorPath, System.Text.Json.JsonSerializer.Serialize(new { profiles = new[] { selected.Id } }));
        foreach (GameVersion version in supported)
        {
            var result = GameCompatibilityInspector.Classify(version.Hash, p => HasFile(version, p), p => HasDirectory(version, p));
            if (version == selected) GameLaunchPlanner.Create(testDirectory, testDirectory, result);
            else RequireThrows(() => GameLaunchPlanner.Create(testDirectory, testDirectory, result), "wrong single-edition descriptor accepted");
        }
    }
    File.WriteAllText(descriptorPath, System.Text.Json.JsonSerializer.Serialize(new { profiles = supported.Select(v => v.Id) }));
    foreach (GameVersion version in supported)
    {
        var result = GameCompatibilityInspector.Classify(version.Hash, p => HasFile(version, p), p => HasDirectory(version, p));
        var plan = GameLaunchPlanner.Create(testDirectory, testDirectory, result);
        Require(plan.GameRoot == Path.GetFullPath(testDirectory), "game root was not preserved");
    }
    GameVersion malformedProbe = supported[0];
    File.WriteAllText(descriptorPath, "{malformed");
    RequireThrows(() => GameLaunchPlanner.Create(testDirectory, testDirectory,
        GameCompatibilityInspector.Classify(malformedProbe.Hash, p => HasFile(malformedProbe, p), p => HasDirectory(malformedProbe, p))), "malformed descriptor accepted");
    Console.WriteLine("Catalogue-driven allow/deny, marker, extra-locale and native-profile tests passed.");

    // Launch plan: separate build and game folders, so a swapped path can't pass.
    string planRoot = Path.Combine(testDirectory, "launch-plan");
    string buildFolder = Path.Combine(planRoot, "build");
    string gameFolder = Path.Combine(planRoot, "game");
    string emptyBuildFolder = Path.Combine(planRoot, "empty-build");
    Directory.CreateDirectory(buildFolder);
    Directory.CreateDirectory(gameFolder);
    Directory.CreateDirectory(emptyBuildFolder);
    File.WriteAllText(Path.Combine(buildFolder, UpgradePaths.Game), "synthetic fixture, not an executable");
    var defaultEdition = new GameCompatibility("Default edition detected", "Supported.", true, GameVersions.DefaultProfile);

    GameLaunchPlan launchPlan = GameLaunchPlanner.Create(buildFolder, gameFolder, defaultEdition);
    Require(launchPlan.Executable == Path.Combine(Path.GetFullPath(buildFolder), UpgradePaths.Game), "launch plan does not run the build folder's game executable");
    Require(launchPlan.WorkingDirectory == Path.GetFullPath(buildFolder), "launch plan does not start in the build folder");
    Require(launchPlan.GameRoot == Path.GetFullPath(gameFolder), "launch plan does not point at the game folder");
    Require(launchPlan.Arguments.SequenceEqual(new[] { "--game_data_root=" + Path.GetFullPath(gameFolder) }),
        "launch plan does not tell the game where a separate game folder is");
    Require((launchPlan with { Benchmark = true }).Arguments.SequenceEqual(
            new[] { "--game_data_root=" + Path.GetFullPath(gameFolder), "--benchmark=true" }),
        "launch plan does not start the benchmark");
    Require(GameLaunchPlanner.Create(buildFolder, buildFolder, defaultEdition).Arguments.Count == 0,
        "launch plan passes a game folder although the game files are next to fable_2.exe");
    Require(GameLaunchPlanner.Create(buildFolder, buildFolder + Path.DirectorySeparatorChar, defaultEdition).Arguments.Count == 0,
        "a trailing separator made the launch plan treat the build folder as a separate game folder");

    // It has a profile, so only the Supported flag can stop it.
    var unsupportedGame = new GameCompatibility("Title update detected", "This title update is not supported.", false, GameVersions.DefaultProfile);
    RequireThrowsMessage(() => GameLaunchPlanner.Create(buildFolder, gameFolder, unsupportedGame),
        "This title update is not supported.", "unsupported game was launched, or its reason was not shown");
    var supportedWithoutProfile = new GameCompatibility("Odd build detected", "No profile for this build.", true);
    RequireThrowsMessage(() => GameLaunchPlanner.Create(buildFolder, gameFolder, supportedWithoutProfile),
        "No profile for this build.", "game without a profile was launched, or its reason was not shown");
    RequireThrowsMessage(() => GameLaunchPlanner.Create(emptyBuildFolder, gameFolder, defaultEdition),
        "was not found", "missing game executable was not reported");

    // Inspect: the check the launcher runs on the selected game folder.
    GameCompatibility emptyFolder = GameCompatibilityInspector.Inspect(gameFolder);
    Require(emptyFolder.Label == "Content missing" && !emptyFolder.Supported, "game folder without default.xex was not reported");
    byte[] fakeXex = Encoding.UTF8.GetBytes("not a real default.xex");
    File.WriteAllBytes(Path.Combine(gameFolder, "default.xex"), fakeXex);
    string fakeXexHash = Convert.ToHexString(SHA256.HashData(fakeXex)).ToLowerInvariant();
    GameCompatibility unknownXex = GameCompatibilityInspector.Inspect(gameFolder);
    Require(unknownXex.Label == "Unknown XEX build" && !unknownXex.Supported, "unknown default.xex was not reported");
    Require(unknownXex.Message.Contains(fakeXexHash, StringComparison.Ordinal), "unknown default.xex message does not show its SHA-256");
    Console.WriteLine("Launch plan paths and refusals, and the game folder check passed.");

    // UpdateChecker: only a newer release from this repo counts as an update.
    static string ReleaseJson(string tag, string page = "https://github.com/himdo/Fable-2-Recomp/releases/tag/x") =>
        System.Text.Json.JsonSerializer.Serialize(new { tag_name = tag, html_url = page });
    Require(UpdateChecker.FindUpdate("1.5.0", ReleaseJson("1.6.0"))?.Version == "1.6.0", "newer release was missed");
    Require(UpdateChecker.FindUpdate("1.5.0", ReleaseJson("v1.10.0")) is not null, "versions were compared as text");
    Require(UpdateChecker.FindUpdate("1.5.0", ReleaseJson("1.5.0")) is null, "same release counted as an update");
    Require(UpdateChecker.FindUpdate("1.5", ReleaseJson("1.5.0")) is null, "1.5 and 1.5.0 were treated as different");
    Require(UpdateChecker.FindUpdate("1.6.0", ReleaseJson("1.5.0")) is null, "older release counted as an update");
    Require(UpdateChecker.FindUpdate("1.5.0-16-g55e38c4", ReleaseJson("1.5.0")) is null, "git describe version was misread");
    Require(UpdateChecker.FindUpdate("1.5.0-16-g55e38c4", ReleaseJson("1.5.1")) is not null, "git describe version missed an update");
    Require(UpdateChecker.FindUpdate("unknown", ReleaseJson("1.6.0")) is null, "unreadable version counted as outdated");
    Require(UpdateChecker.FindUpdate("1.5.0", ReleaseJson("1.6.0", "https://example.com/releases/")) is null, "link outside the repo was accepted");
    string versionFolder = Path.Combine(testDirectory, "version");
    Directory.CreateDirectory(versionFolder);
    Require(UpdateChecker.ReadInstalledVersion(versionFolder) is null, "missing build file gave a version");
    File.WriteAllText(Path.Combine(versionFolder, "fable2_build.json"), "{\"profiles\":[]}");
    Require(UpdateChecker.ReadInstalledVersion(versionFolder) is null, "local build gave a version");
    File.WriteAllText(Path.Combine(versionFolder, "fable2_build.json"), "{\"version\":\"1.5.0\"}");
    Require(UpdateChecker.ReadInstalledVersion(versionFolder) == "1.5.0", "packaged version was not read");
    File.WriteAllText(Path.Combine(versionFolder, "fable2_build.json"), "{bad");
    Require(UpdateChecker.ReadInstalledVersion(versionFolder) is null, "malformed build file gave a version");
    // The upgrade downloads from this repo's releases only; nothing else gets a request.
    foreach (string elsewhere in new[]
             {
                 "https://example.com/Fable_2_recomp_v9.0.0_windows.zip",
                 "http://github.com/himdo/Fable-2-Recomp/releases/download/v9.0.0/a.zip",
                 "https://github.com/someone/Fable-2-Recomp/releases/download/v9.0.0/a.zip",
                 "https://github.com/himdo/Fable-2-Recomp/releases/downloads.example.com/a.zip",
             })
    {
        string refusal = "";
        try { (await UpdateChecker.OpenDownloadAsync(elsewhere, CancellationToken.None)).Dispose(); }
        catch (HttpRequestException exception) { refusal = exception.Message; }
        Require(refusal.Contains("does not belong to this project"), "a download from elsewhere was not refused: " + elsewhere);
    }
    Console.WriteLine("Update check tests passed.");

    await ReleaseUpgradeTests.RunAsync(testDirectory);

    // Native GPU constant packets is opt-in. Read a manual edit, turn it off and re-enable it.
    string nativeConstantPacketsPath = Path.Combine(testDirectory, "native_constant_packets.toml");
    Require(!Fable2ConfigFile.Read(nativeConstantPacketsPath).NativeConstantPackets, "native_constant_packets must default to off");
    File.WriteAllText(nativeConstantPacketsPath, "[perf]\nnative_constant_packets = true\nother_option = 42\n");
    var nativeConstantPacketsValues = Fable2ConfigFile.Read(nativeConstantPacketsPath);
    Require(nativeConstantPacketsValues.NativeConstantPackets, "native_constant_packets was not loaded");
    nativeConstantPacketsValues.NativeConstantPackets = false;
    Fable2ConfigFile.Write(nativeConstantPacketsPath, nativeConstantPacketsValues);
    Require(!Fable2ConfigFile.Read(nativeConstantPacketsPath).NativeConstantPackets, "native_constant_packets stayed enabled");
    Require(File.ReadAllText(nativeConstantPacketsPath).Contains("other_option = 42"), "unrelated perf setting lost");
    nativeConstantPacketsValues.NativeConstantPackets = true;
    Fable2ConfigFile.Write(nativeConstantPacketsPath, nativeConstantPacketsValues);
    Require(Fable2ConfigFile.Read(nativeConstantPacketsPath).NativeConstantPackets, "native_constant_packets was not saved");

    // Fable2ConfigFile (the Advanced Options page config, fable2_config.toml).
    string advPath = Path.Combine(testDirectory, "fable2_config.toml");
    var advanced = new Fable2ConfigValues
    {
        KeyboardGamepadMap = "LMB:X,RMB:Y,Shift:A,E:A",
        MouseLook = true,
        PubgameMouseCursor = false,
        PubgameKeyMap = "Space:A,Backspace:B,XMB1:Y",
        MouseLookScale = 512,
        MouseLookMode = "stick",
        MouseAimMode = "detect",
        MouseAimSens = 0.00125,
        InvertCamera = "Both",
        InvertAim = "horizontal",
        UnlockWebsite = true,
        UnlockCe = false,
        SkipIntroVideos = true,
        HardcoreSaving = true,
        HighTickRate = true,
        HigherHfTickRate = false,
        GuiEveryHfTick = false,
        Interpolation = false,
        DisableMotionBlur = true,
        DisableMsaa = true,
        RealtimeTextureMorphing = true,
        HeroDogTextureReadback = false,
        NativeStringDispatch = true,
        HudMiniMapZoomPercent = 75,
        HotFuncYieldEvery = 4,
        NativeConstantPackets = true,
        PreloadGameData = true,
        MenuLayoutCache = true,
        SessionLog = false,
        SessionKeep = 12,
        NativeRefcount = true,
        NativeOverlappingCopy = true,
        FasterLoading = true,
        NativeMatrix = true,
        OutputChannels = "stereo",
        PhotoModeEnabled = false,
        PhotoModeToggleKey = "F7",
        PhotoModeScreenshotKey = "P",
        PhotoModeGamepadToggle = "Back + Start",
        PhotoModeMoveSpeed = 8.0,
        PhotoModeMouseSensitivity = 0.005,
        PhotoModeMaxDistance = 25.0,
        PhotoModeScreenshotFolder = @"D:\Photos\Fable 2",
    };
    Fable2ConfigFile.Write(advPath, advanced);
    string writtenAdv = File.ReadAllText(advPath);
    Require(writtenAdv.Contains("config_version = 1"), "config_version was not written");
    var readBack = Fable2ConfigFile.Read(advPath);
    Require(readBack.MouseLook, "mouse look roundtrip failed");
    Require(readBack.MouseLookScale == 512, "mouse scale roundtrip failed");
    Require(readBack.MouseLookMode == "stick", "mouse look mode roundtrip failed");
    Require(writtenAdv.Contains("mouse_look_mode = \"stick\""), "mouse_look_mode is not a TOML string");
    Require(!writtenAdv.Contains("direct_mouse_look"), "the old direct_mouse_look key was written");
    Require(readBack.MouseAimMode == "detect", "mouse aim mode roundtrip failed");
    Require(writtenAdv.Contains("mouse_aim_mode = \"detect\""), "mouse_aim_mode is not a TOML string");
    Require(readBack.MouseAimSens == 0.00125, "mouse aim sensitivity roundtrip failed");
    Require(writtenAdv.Contains("mouse_aim_sens = 0.00125"), "mouse_aim_sens is not a TOML float");
    Require(readBack.InvertCamera == "both", "invert camera roundtrip failed");
    Require(readBack.InvertAim == "horizontal", "invert aim roundtrip failed");
    Require(writtenAdv.Contains("invert_camera = \"both\""), "invert_camera is not a lower-case TOML string");
    Require(Fable2ConfigFile.NormalizeInvertMode("sideways") == "game", "an unknown invert mode isn't \"game\"");
    Require(!readBack.UnlockCe, "unlock_ce roundtrip failed");
    Require(readBack.SkipIntroVideos, "skip_intro_videos roundtrip failed");
    Require(readBack.HardcoreSaving, "hardcore_saving roundtrip failed");
    Require(readBack.DisableMotionBlur, "disable_motion_blur roundtrip failed");
    Require(readBack.DisableMsaa, "disable_msaa roundtrip failed");
    Require(readBack.HighTickRate, "high_tick_rate roundtrip failed");
    Require(!readBack.HigherHfTickRate, "higher_hf_tick_rate roundtrip failed");
    Require(!readBack.GuiEveryHfTick, "gui_every_hf_tick roundtrip failed");
    Require(!readBack.Interpolation, "interpolation roundtrip failed");
    Require(readBack.NativeStringDispatch, "native_string_dispatch roundtrip failed");
    Require(readBack.HotFuncYieldEvery == 4, "hotfunc_yield_every roundtrip failed");
    Require(readBack.HudMiniMapZoomPercent == 75, "hud_minimap_zoom_percent roundtrip failed");
    Require(writtenAdv.Contains("hud_minimap_zoom_percent = 75"), "hud_minimap_zoom_percent is not a TOML integer");
    string zoomPath = Path.Combine(testDirectory, "mini-map-zoom.toml");
    foreach ((string text, int percent) in new[] { ("0", 1), ("1", 1), ("200", 200), ("5000", 200), ("\"x\"", 130) })
    {
        File.WriteAllText(zoomPath, $"[patches]\nhud_minimap = \"zoom\"\nhud_minimap_zoom_percent = {text}\n");
        Require(Fable2ConfigFile.Read(zoomPath).HudMiniMapZoomPercent == percent,
            $"hud_minimap_zoom_percent = {text} should be read as {percent}");
    }
    File.AppendAllText(zoomPath, "map_icon_people = false\n");
    Fable2ConfigFile.Write(zoomPath, new Fable2ConfigValues { HudMiniMapZoomPercent = 90 });
    Require(File.ReadAllText(zoomPath).Contains("map_icon_people = false"), "saving changed a map icon's switch");
    Require(File.ReadAllText(zoomPath).Contains("hud_minimap = \"zoom\""), "saving changed the mini-map's mode");
    Require(readBack.NativeConstantPackets, "native_constant_packets roundtrip failed");
    Require(readBack.PreloadGameData, "preload_game_data roundtrip failed");
    Require(readBack.MenuLayoutCache, "menu_layout_cache roundtrip failed");
    Require(!readBack.SessionLog, "session_log roundtrip failed");
    Require(readBack.SessionKeep == 12, "session_keep roundtrip failed");
    Require(readBack.NativeRefcount, "native_refcount roundtrip failed");
    Require(readBack.NativeOverlappingCopy, "native_overlapping_copy roundtrip failed");
    Require(!new Fable2ConfigValues().NativeRefcount && !new Fable2ConfigValues().NativeOverlappingCopy,
        "the experimental [perf] native_* settings must default to off");
    Require(readBack.FasterLoading, "faster_loading roundtrip failed");
    Require(!new Fable2ConfigValues().FasterLoading, "the experimental [perf] faster_loading setting must default to off");
    Require(readBack.NativeMatrix, "native_matrix roundtrip failed");
    Require(!new Fable2ConfigValues().NativeMatrix, "the experimental [perf] native_matrix setting must default to off");
    Require(!readBack.PubgameMouseCursor, "pubgame_mouse_cursor roundtrip failed");
    Require(readBack.PubgameKeyMap == "Space:A,Backspace:B,XMB1:Y", "pubgame_key_map roundtrip failed");
    Require(new Fable2ConfigValues().PubgameKeyMap == Fable2ConfigValues.DefaultPubgameKeyMap,
        "pubgame_key_map default is not DefaultPubgameKeyMap");
    Require(writtenAdv.Contains("[perf]"), "[perf] section was not written");
    Require(readBack.OutputChannels == "stereo", "audio.output_channels roundtrip failed");
    Require(writtenAdv.Contains("[audio]") && writtenAdv.Contains("output_channels = \"stereo\""),
        "[audio] output_channels was not written as a TOML string");
    Require(writtenAdv.Contains("[photo_mode]"), "[photo_mode] section was not written");
    Require(!readBack.PhotoModeEnabled, "photo_mode.enabled roundtrip failed");
    Require(readBack.PhotoModeToggleKey == "F7", "photo_mode.toggle_key roundtrip failed");
    Require(readBack.PhotoModeScreenshotKey == "P", "photo_mode.screenshot_key roundtrip failed");
    Require(readBack.PhotoModeGamepadToggle == "Back + Start", "photo_mode.gamepad_toggle roundtrip failed");
    Require(readBack.PhotoModeMoveSpeed == 8.0, "photo_mode.move_speed roundtrip failed");
    Require(readBack.PhotoModeMouseSensitivity == 0.005, "photo_mode.mouse_sensitivity roundtrip failed");
    Require(readBack.PhotoModeMaxDistance == 25.0, "photo_mode.max_distance roundtrip failed");
    Require(readBack.PhotoModeScreenshotFolder == @"D:\Photos\Fable 2", "photo_mode.screenshot_folder roundtrip failed");
    Require(writtenAdv.Contains("move_speed = 8.0"), "photo_mode.move_speed must stay a TOML float");
    // The native matrix product is opt-in. Read a manual edit, turn it off and re-enable it.
    string nativeMatrixPath = Path.Combine(testDirectory, "native_matrix.toml");
    Require(!Fable2ConfigFile.Read(nativeMatrixPath).NativeMatrix, "native_matrix must default to off");
    File.WriteAllText(nativeMatrixPath, "[perf]\nnative_matrix = true\nother_option = 42\n");
    var nativeMatrixValues = Fable2ConfigFile.Read(nativeMatrixPath);
    Require(nativeMatrixValues.NativeMatrix, "native_matrix was not loaded");
    nativeMatrixValues.NativeMatrix = false;
    Fable2ConfigFile.Write(nativeMatrixPath, nativeMatrixValues);
    Require(!Fable2ConfigFile.Read(nativeMatrixPath).NativeMatrix, "native_matrix stayed enabled");
    Require(File.ReadAllText(nativeMatrixPath).Contains("other_option = 42"), "unrelated perf setting lost");
    nativeMatrixValues.NativeMatrix = true;
    Fable2ConfigFile.Write(nativeMatrixPath, nativeMatrixValues);
    Require(Fable2ConfigFile.Read(nativeMatrixPath).NativeMatrix, "native_matrix was not saved");
    // Older files have gamepad_toggle as a boolean (true = Guide, false = off).
    string legacyPath = Path.Combine(testDirectory, "legacy_photo.toml");
    File.WriteAllText(legacyPath, "[photo_mode]\ngamepad_toggle = true\n");
    Require(Fable2ConfigFile.Read(legacyPath).PhotoModeGamepadToggle == "Guide", "legacy gamepad_toggle = true");
    File.WriteAllText(legacyPath, "[photo_mode]\ngamepad_toggle = false\n");
    Require(Fable2ConfigFile.Read(legacyPath).PhotoModeGamepadToggle == "Off", "legacy gamepad_toggle = false");
    // Native reference counting is opt-in. Read a manual edit, turn it off and re-enable it.
    string nativeRefcountPath = Path.Combine(testDirectory, "native_refcount.toml");
    Require(!Fable2ConfigFile.Read(nativeRefcountPath).NativeRefcount, "native_refcount must default to off");
    File.WriteAllText(nativeRefcountPath, "[perf]\nnative_refcount = true\nother_option = 42\n");
    var nativeRefcountValues = Fable2ConfigFile.Read(nativeRefcountPath);
    Require(nativeRefcountValues.NativeRefcount, "native_refcount was not loaded");
    nativeRefcountValues.NativeRefcount = false;
    Fable2ConfigFile.Write(nativeRefcountPath, nativeRefcountValues);
    Require(!Fable2ConfigFile.Read(nativeRefcountPath).NativeRefcount, "native_refcount stayed enabled");
    Require(File.ReadAllText(nativeRefcountPath).Contains("other_option = 42"), "unrelated perf setting lost");
    nativeRefcountValues.NativeRefcount = true;
    Fable2ConfigFile.Write(nativeRefcountPath, nativeRefcountValues);
    Require(Fable2ConfigFile.Read(nativeRefcountPath).NativeRefcount, "native_refcount was not saved");
    // Native overlapping copy is opt-in. Read a manual edit, turn it off and re-enable it.
    string nativeOverlappingCopyPath = Path.Combine(testDirectory, "native_overlapping_copy.toml");
    Require(!Fable2ConfigFile.Read(nativeOverlappingCopyPath).NativeOverlappingCopy, "native_overlapping_copy must default to off");
    File.WriteAllText(nativeOverlappingCopyPath, "[perf]\nnative_overlapping_copy = true\nother_option = 42\n");
    var nativeOverlappingCopyValues = Fable2ConfigFile.Read(nativeOverlappingCopyPath);
    Require(nativeOverlappingCopyValues.NativeOverlappingCopy, "native_overlapping_copy was not loaded");
    nativeOverlappingCopyValues.NativeOverlappingCopy = false;
    Fable2ConfigFile.Write(nativeOverlappingCopyPath, nativeOverlappingCopyValues);
    Require(!Fable2ConfigFile.Read(nativeOverlappingCopyPath).NativeOverlappingCopy, "native_overlapping_copy stayed enabled");
    Require(File.ReadAllText(nativeOverlappingCopyPath).Contains("other_option = 42"), "unrelated perf setting lost");
    nativeOverlappingCopyValues.NativeOverlappingCopy = true;
    Fable2ConfigFile.Write(nativeOverlappingCopyPath, nativeOverlappingCopyValues);
    Require(Fable2ConfigFile.Read(nativeOverlappingCopyPath).NativeOverlappingCopy, "native_overlapping_copy was not saved");
    List<KeybindEntry> parsed = Fable2ConfigFile.ParseKeybinds(readBack.KeyboardGamepadMap);
    Require(parsed.Count == 4, "keybind parse count failed");
    Require(parsed[0].Key == "LMB" && parsed[0].Button == "X" && parsed[3].Key == "E" && parsed[3].Button == "A",
        "keybind parse failed");
    Require(string.Equals(Fable2ConfigFile.BuildKeybinds(Fable2ConfigFile.ParseKeybinds("LMB:X,E:A")), "LMB:X,E:A"),
        "keybind build roundtrip failed");
    Require(string.IsNullOrEmpty(Fable2ConfigFile.BuildKeybinds(Fable2ConfigFile.ParseKeybinds(""))),
        "empty map should build to empty");
    // Native pose packing is opt-in. Read a manual edit, turn it off and re-enable it.
    string nativePosePackPath = Path.Combine(testDirectory, "native_pose_pack.toml");
    Require(!Fable2ConfigFile.Read(nativePosePackPath).NativePosePack, "native_pose_pack must default to off");
    File.WriteAllText(nativePosePackPath, "[perf]\nnative_pose_pack = true\nother_option = 42\n");
    var nativePosePackValues = Fable2ConfigFile.Read(nativePosePackPath);
    Require(nativePosePackValues.NativePosePack, "native_pose_pack was not loaded");
    nativePosePackValues.NativePosePack = false;
    Fable2ConfigFile.Write(nativePosePackPath, nativePosePackValues);
    Require(!Fable2ConfigFile.Read(nativePosePackPath).NativePosePack, "native_pose_pack stayed enabled");
    Require(File.ReadAllText(nativePosePackPath).Contains("other_option = 42"), "unrelated perf setting lost");
    nativePosePackValues.NativePosePack = true;
    Fable2ConfigFile.Write(nativePosePackPath, nativePosePackValues);
    Require(Fable2ConfigFile.Read(nativePosePackPath).NativePosePack, "native_pose_pack was not saved");

    // Second write: update a value and preserve unknown sections/keys.
    File.AppendAllText(advPath, "\n[custom_section]\nsome_key = \"keep me\"\n");
    advanced.MouseLookScale = 1024;
    Fable2ConfigFile.Write(advPath, advanced);
    string advContent = File.ReadAllText(advPath);
    Require(advContent.Contains("mouse_look_scale = 1024"), "mouse scale update failed");
    Require(advContent.Contains("[custom_section]") && advContent.Contains("some_key = \"keep me\""),
        "unknown section/keys not preserved");
    Require(Fable2ConfigFile.Read(advPath).MouseLookScale == 1024, "mouse scale re-read failed");
    Require(File.Exists(advPath + ".launcher-backup"), "fable2_config backup missing");
    // Native Lua string dispatch is opt-in. Read a manual edit, turn it off and re-enable it.
    string nativeStringDispatchPath = Path.Combine(testDirectory, "native_string_dispatch.toml");
    Require(!Fable2ConfigFile.Read(nativeStringDispatchPath).NativeStringDispatch, "native_string_dispatch must default to off");
    File.WriteAllText(nativeStringDispatchPath, "[perf]\nnative_string_dispatch = true\nother_option = 42\n");
    var nativeStringDispatchValues = Fable2ConfigFile.Read(nativeStringDispatchPath);
    Require(nativeStringDispatchValues.NativeStringDispatch, "native_string_dispatch was not loaded");
    nativeStringDispatchValues.NativeStringDispatch = false;
    Fable2ConfigFile.Write(nativeStringDispatchPath, nativeStringDispatchValues);
    Require(!Fable2ConfigFile.Read(nativeStringDispatchPath).NativeStringDispatch, "native_string_dispatch stayed enabled");
    Require(File.ReadAllText(nativeStringDispatchPath).Contains("other_option = 42"), "unrelated perf setting lost");
    nativeStringDispatchValues.NativeStringDispatch = true;
    Fable2ConfigFile.Write(nativeStringDispatchPath, nativeStringDispatchValues);
    Require(Fable2ConfigFile.Read(nativeStringDispatchPath).NativeStringDispatch, "native_string_dispatch was not saved");

    // mouse_look_mode: unknown values fall back to "direct"; the old
    // direct_mouse_look key isn't managed, so a save leaves its line alone.
    string modePath = Path.Combine(testDirectory, "fable2_config_mode.toml");
    File.WriteAllText(modePath, "config_version = 1\n[input]\nmouse_look_mode = 'fps'\ndirect_mouse_look = true\n");
    var modeValues = Fable2ConfigFile.Read(modePath);
    Require(modeValues.MouseLookMode == "direct", "unknown mouse_look_mode did not fall back to direct");
    Fable2ConfigFile.Write(modePath, modeValues);
    string modeContent = File.ReadAllText(modePath);
    Require(modeContent.Contains("mouse_look_mode = \"direct\""), "mouse_look_mode was not rewritten");
    Require(modeContent.Contains("direct_mouse_look = true"), "the old direct_mouse_look line was changed");
    // Smooth light flicker is opt-in. Read a manual edit, turn it off and re-enable it.
    string smoothLightFlickerPath = Path.Combine(testDirectory, "smooth_light_flicker.toml");
    Require(!Fable2ConfigFile.Read(smoothLightFlickerPath).SmoothLightFlicker, "smooth_light_flicker must default to off");
    File.WriteAllText(smoothLightFlickerPath, "[patches]\nsmooth_light_flicker = true\nother_option = 42\n");
    var smoothLightFlickerValues = Fable2ConfigFile.Read(smoothLightFlickerPath);
    Require(smoothLightFlickerValues.SmoothLightFlicker, "smooth_light_flicker was not loaded");
    smoothLightFlickerValues.SmoothLightFlicker = false;
    Fable2ConfigFile.Write(smoothLightFlickerPath, smoothLightFlickerValues);
    Require(!Fable2ConfigFile.Read(smoothLightFlickerPath).SmoothLightFlicker, "smooth_light_flicker stayed enabled");
    Require(File.ReadAllText(smoothLightFlickerPath).Contains("other_option = 42"), "unrelated patches setting lost");
    smoothLightFlickerValues.SmoothLightFlicker = true;
    Fable2ConfigFile.Write(smoothLightFlickerPath, smoothLightFlickerValues);
    Require(Fable2ConfigFile.Read(smoothLightFlickerPath).SmoothLightFlicker, "smooth_light_flicker was not saved");

    // mouse_aim_mode: read in any case, like the game; unknown values fall back
    // to "both". The aim keys the launcher doesn't show are left alone.
    string aimPath = Path.Combine(testDirectory, "fable2_config_aim.toml");
    File.WriteAllText(aimPath, "config_version = 1\n[input]\nmouse_aim_mode = \"RMB\"\nmouse_aim_invert_y = true\n");
    var aimValues = Fable2ConfigFile.Read(aimPath);
    Require(aimValues.MouseAimMode == "rmb", "mouse_aim_mode was not read in any case");
    Require(aimValues.MouseAimSens == 0.0007, "a missing mouse_aim_sens did not keep its default");
    Fable2ConfigFile.Write(aimPath, aimValues);
    string aimContent = File.ReadAllText(aimPath);
    Require(aimContent.Contains("mouse_aim_mode = \"rmb\""), "mouse_aim_mode was not rewritten");
    Require(aimContent.Contains("mouse_aim_sens = 0.0007"), "a missing mouse_aim_sens was not added");
    Require(aimContent.Contains("mouse_aim_invert_y = true"), "the unmanaged mouse_aim_invert_y line was changed");
    File.WriteAllText(aimPath, "config_version = 1\n[input]\nmouse_aim_mode = \"always\"\n");
    Require(Fable2ConfigFile.Read(aimPath).MouseAimMode == "both", "unknown mouse_aim_mode did not fall back to both");
    // [audio] output_channels: read in any case, like the game; unknown values
    // and a missing key fall back to "auto".
    string audioPath = Path.Combine(testDirectory, "fable2_config_audio.toml");
    File.WriteAllText(audioPath, "config_version = 1\n[audio]\noutput_channels = \"Stereo\"\n");
    Require(Fable2ConfigFile.Read(audioPath).OutputChannels == "stereo", "output_channels was not read in any case");
    File.WriteAllText(audioPath, "config_version = 1\n[audio]\noutput_channels = \"quad\"\n");
    Require(Fable2ConfigFile.Read(audioPath).OutputChannels == "auto", "unknown output_channels did not fall back to auto");
    File.WriteAllText(audioPath, "config_version = 1\n");
    Require(Fable2ConfigFile.Read(audioPath).OutputChannels == "auto", "a missing output_channels did not default to auto");
    // The menu layout cache is opt-in. Read a manual edit, turn it off and re-enable it.
    string menuLayoutCachePath = Path.Combine(testDirectory, "menu_layout_cache.toml");
    Require(!Fable2ConfigFile.Read(menuLayoutCachePath).MenuLayoutCache, "menu_layout_cache must default to off");
    File.WriteAllText(menuLayoutCachePath, "[perf]\nmenu_layout_cache = true\nother_option = 42\n");
    var menuLayoutCacheValues = Fable2ConfigFile.Read(menuLayoutCachePath);
    Require(menuLayoutCacheValues.MenuLayoutCache, "menu_layout_cache was not loaded");
    menuLayoutCacheValues.MenuLayoutCache = false;
    Fable2ConfigFile.Write(menuLayoutCachePath, menuLayoutCacheValues);
    Require(!Fable2ConfigFile.Read(menuLayoutCachePath).MenuLayoutCache, "menu_layout_cache stayed enabled");
    Require(File.ReadAllText(menuLayoutCachePath).Contains("other_option = 42"), "unrelated perf setting lost");
    menuLayoutCacheValues.MenuLayoutCache = true;
    Fable2ConfigFile.Write(menuLayoutCachePath, menuLayoutCacheValues);
    Require(Fable2ConfigFile.Read(menuLayoutCachePath).MenuLayoutCache, "menu_layout_cache was not saved");
    Console.WriteLine("Advanced options (fable2_config.toml) roundtrip and preservation passed.");

    // Co-op keys: enable_coop, coop_join_in_game_only, coop_player2_profile,
    // device_assignment and player 2's own keyboard map all have to survive a read/write
    // round trip, and a file that predates them has to keep the defaults the game itself
    // would use (coop_join_in_game_only = true, which keeps player 2 off the front end,
    // and coop_player2_profile = true, without which the co-op join screen freezes).
    string coopPath = Path.Combine(testDirectory, "fable2_config_coop.toml");
    File.WriteAllText(coopPath, "config_version = 1\n[input]\nmouse_look = true\n");
    var coopDefaults = Fable2ConfigFile.Read(coopPath);
    Require(!coopDefaults.EnableCoop, "enable_coop did not default to false");
    Require(coopDefaults.CoopJoinInGameOnly, "coop_join_in_game_only did not default to true");
    Require(coopDefaults.CoopPlayer2Profile, "coop_player2_profile did not default to true");
    Require(coopDefaults.DeviceAssignment == "P1:keyboard,P2:gamepad1",
        "device_assignment did not keep its default");
    Require(coopDefaults.KeyboardGamepadMap2 == Fable2ConfigValues.DefaultKeyboardGamepadMap2,
        "keyboard_gamepad_map_p2 did not keep its default");

    coopDefaults.EnableCoop = true;
    coopDefaults.CoopJoinInGameOnly = false;
    coopDefaults.CoopPlayer2Profile = false;
    coopDefaults.DeviceAssignment = "P1:gamepad1,P2:keyboard";
    coopDefaults.KeyboardGamepadMap2 = "Numpad0:A,Numpad8:RStickUp";
    Fable2ConfigFile.Write(coopPath, coopDefaults);
    var coopReread = Fable2ConfigFile.Read(coopPath);
    Require(coopReread.EnableCoop, "enable_coop did not round-trip");
    Require(!coopReread.CoopJoinInGameOnly, "coop_join_in_game_only did not round-trip");
    Require(!coopReread.CoopPlayer2Profile, "coop_player2_profile did not round-trip");
    Require(coopReread.DeviceAssignment == "P1:gamepad1,P2:keyboard",
        "device_assignment did not round-trip");
    Require(coopReread.KeyboardGamepadMap2 == "Numpad0:A,Numpad8:RStickUp",
        "keyboard_gamepad_map_p2 did not round-trip");

    // The file carries each player's device twice -- once inside device_assignment and
    // once as its own line, which the game lets win -- so a save here writes both from
    // the same pick. RecompLauncher's settings page shows one row per player and writes
    // those two lines, and a launcher save must not leave them saying something else.
    Require(Fable2ConfigFile.DeviceOf("P1:gamepad2,P2:keyboard", 1) == "gamepad2"
            && Fable2ConfigFile.DeviceOf("P2:keyboard", 2) == "keyboard",
        "DeviceOf did not read one player's device out of an assignment");
    Require(Fable2ConfigFile.DeviceOf("P1:keyboard", 2) == "gamepad1"
            && Fable2ConfigFile.DeviceOf(null, 1) == "keyboard"
            && Fable2ConfigFile.DeviceOf("  p1 : GAMEPAD3 ", 1) == "GAMEPAD3",
        "DeviceOf did not fall back to the game's own defaults");
    coopDefaults.DeviceAssignment = "P1:gamepad2,P2:keyboard";
    Fable2ConfigFile.Write(coopPath, coopDefaults);
    string coopText = File.ReadAllText(coopPath);
    Require(coopText.Contains("player1_device = \"gamepad2\"")
            && coopText.Contains("player2_device = \"keyboard\""),
        "a save did not write each player's device line: " + coopText);

    // An empty player 2 map is meaningful (it turns the keyboard off for player 2), so it
    // must survive as an empty string rather than being refilled with the default.
    coopReread.KeyboardGamepadMap2 = "";
    Fable2ConfigFile.Write(coopPath, coopReread);
    Require(Fable2ConfigFile.Read(coopPath).KeyboardGamepadMap2.Length == 0,
        "an emptied keyboard_gamepad_map_p2 was not preserved");

    // The right-stick targets player 2 needs for a camera (they have no mouse) must be
    // offered in the dropdown and survive the keybind parse/build round trip.
    foreach (string name in new[] { "RStickUp", "RStickDown", "RStickLeft", "RStickRight" })
        Require(Fable2ConfigFile.ButtonNames.Contains(name), $"{name} is not offered as a guest input");
    Require(Fable2ConfigFile.BuildKeybinds(Fable2ConfigFile.ParseKeybinds("Numpad8:RStickUp"))
            == "Numpad8:RStickUp", "a right-stick binding did not round-trip");

    // The shipped player 2 default must not collide with player 1's: both maps are polled
    // with GetAsyncKeyState, so a shared key would move both heroes at once.
    var p1Keys = Fable2ConfigFile.ParseKeybinds(Fable2ConfigValues.DefaultKeyboardGamepadMap)
        .Select(entry => entry.Key).ToHashSet(StringComparer.OrdinalIgnoreCase);
    var sharedKeys = Fable2ConfigFile.ParseKeybinds(Fable2ConfigValues.DefaultKeyboardGamepadMap2)
        .Select(entry => entry.Key).Where(p1Keys.Contains).ToList();
    Require(sharedKeys.Count == 0,
        $"the default player 2 map shares keys with player 1's: {string.Join(", ", sharedKeys)}");
    // Player 2 joins the game by pressing Start, so the default map has to bind it.
    Require(Fable2ConfigFile.ParseKeybinds(Fable2ConfigValues.DefaultKeyboardGamepadMap2)
            .Any(entry => entry.Button == "Pause"),
        "the default player 2 map has no Start binding, so player 2 could not join");
    Console.WriteLine("Co-op settings (device assignment, player 2 map, gameplay gate) passed.");

    // LauncherConfigFile.RemoveKeys: clears a cvar the ReXGlue SDK pinned into
    // fable_2.toml (any cvar changed in the F4 menu gets persisted there, and
    // outranks the default fable2_config.toml is seeded into for the same
    // cvar -- see Fable2ConfigFile.SeededCvarKeys), so a
    // launcher save of fable2_config.toml always wins on the next launch.
    string rexPath = Path.Combine(testDirectory, "fable_2.toml");
    File.WriteAllText(rexPath,
        "# Auto-generated cvar configuration\n" +
        "device_assignment = 'P1:gamepad1,P2:keyboard'\n" +
        "mouse_look_scale = 512\n" +
        "faster_loading = true\n" +  // [perf] faster_loading seeds this SDK cvar
        "resolution_scale = 2\n" +  // not a seeded cvar: must survive
        "[some_table]\n" +
        "device_assignment = \"unrelated, inside a table\"\n");
    LauncherConfigFile.RemoveKeys(rexPath, Fable2ConfigFile.SeededCvarKeys);
    string rexContent = File.ReadAllText(rexPath);
    string rexRoot = rexContent.Substring(0, rexContent.IndexOf("[some_table]", StringComparison.Ordinal));
    Require(!rexRoot.Contains("device_assignment ="), "seeded cvar device_assignment was not removed");
    Require(!rexRoot.Contains("mouse_look_scale ="), "seeded cvar mouse_look_scale was not removed");
    Require(!rexRoot.Contains("faster_loading ="), "seeded cvar faster_loading was not removed");
    Require(rexRoot.Contains("resolution_scale = 2"), "an unrelated cvar was removed");
    Require(rexContent.Contains("[some_table]") && rexContent.Contains("unrelated, inside a table"),
        "a same-named key inside a later table was touched");
    Require(File.Exists(rexPath + ".launcher-backup"), "fable_2.toml backup missing");
    string beforeNoOp = File.ReadAllText(rexPath);
    LauncherConfigFile.RemoveKeys(rexPath, Fable2ConfigFile.SeededCvarKeys);
    Require(File.ReadAllText(rexPath) == beforeNoOp, "a no-op removal rewrote the file");
    LauncherConfigFile.RemoveKeys(Path.Combine(testDirectory, "no_such_file.toml"), Fable2ConfigFile.SeededCvarKeys);
    Console.WriteLine("LauncherConfigFile.RemoveKeys (fable_2.toml cvar pin cleanup) passed.");

    if (args.Length > 0)
    {
        GameCompatibility compatibility = GameCompatibilityInspector.Inspect(args[0]);
        Console.WriteLine($"Compatibility probe: {compatibility.Label} — {compatibility.Message}");
        if (args.Contains("--expect-german-goty", StringComparer.OrdinalIgnoreCase))
            Require(compatibility.Label == "German GOTY detected", "German GOTY profile was not recognized");
    }
}
finally
{
    Directory.Delete(testDirectory, recursive: true);
}

static void Require(bool condition, string message)
{
    if (!condition) throw new InvalidOperationException(message);
}

static void RequireThrows(Action action, string message)
{
    try { action(); }
    catch { return; }
    throw new InvalidOperationException(message);
}

// Like RequireThrows, but the error must also say `expected`, so a different
// failure (a crash, say) can't pass in its place.
static void RequireThrowsMessage(Action action, string expected, string message)
{
    try { action(); }
    catch (InvalidOperationException ex)
    {
        if (ex.Message.Contains(expected, StringComparison.Ordinal)) return;
        throw new InvalidOperationException(message + " (got: " + ex.Message + ")");
    }
    throw new InvalidOperationException(message);
}

// GDFX directory entry: u32 unknown, u32 sector, u32 size, u8 attributes,
// u8 nameLen, name bytes (little-endian, per tools/x360extract/Gdfx.cs).
static void WriteGdfxEntry(Stream stream, uint sector, uint size, byte attributes, string name)
{
    byte[] nameBytes = Encoding.ASCII.GetBytes(name);
    stream.Write(BitConverter.GetBytes(0u));
    stream.Write(BitConverter.GetBytes(sector));
    stream.Write(BitConverter.GetBytes(size));
    stream.WriteByte(attributes);
    stream.WriteByte((byte)nameBytes.Length);
    stream.Write(nameBytes);
    // Entries are 4-byte aligned in GDFX directories.
    int padding = (4 - (14 + nameBytes.Length) % 4) % 4;
    for (int i = 0; i < padding; i++) stream.WriteByte(0);
}
