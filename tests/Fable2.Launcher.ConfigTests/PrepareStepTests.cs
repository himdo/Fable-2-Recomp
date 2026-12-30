using Fable2Launcher;

/// <summary>
/// The windowless setup step RecompLauncher runs (recomplauncher.json's
/// "prepare"): its arguments, the folder it copies a game into, the marker it
/// leaves so a later run can skip the work, and the reasons it reports for a
/// copy it cannot use.
///
/// The disc path itself needs a real ISO and the 21 MB default.xex of a known
/// version, so these tests use a folder as the copy and a stand-in for the
/// content check (PrepareStep.UseInspectorForTest). Everything else is the real
/// code path, writing into a temporary folder.
/// </summary>
internal static class PrepareStepTests
{
    private static void Check(bool condition, string message)
    {
        if (!condition) throw new InvalidOperationException(message);
    }

    private static void Require(int code, string message)
    {
        if (code != 0) throw new InvalidOperationException(message + $" (exit code {code})");
    }

    /// <summary>A folder that looks like an extracted disc: default.xex and data/.</summary>
    private static string MakeCopy(string root)
    {
        string source = Path.Combine(root, "copy");
        Directory.CreateDirectory(Path.Combine(source, "data", "language"));
        Directory.CreateDirectory(Path.Combine(source, "$SystemUpdate"));
        File.WriteAllText(Path.Combine(source, "$SystemUpdate", "content.bin"), "dashboard");
        File.WriteAllText(Path.Combine(source, "default.xex"), "the game's code");
        File.WriteAllText(Path.Combine(source, "data", "gold_version.txt"), "gold");
        File.WriteAllText(Path.Combine(source, "data", "language", "en.babel"), "text");
        // The player's own files beside the game: the copy takes the game's and
        // leaves these, which is the whole point of naming them.
        File.WriteAllText(Path.Combine(source, "notes.txt"), "mine");
        Directory.CreateDirectory(Path.Combine(source, "screenshots"));
        File.WriteAllText(Path.Combine(source, "screenshots", "one.png"), "picture");
        return source;
    }

    private static GameCompatibility AlwaysSupported(string folder) =>
        new("Test disc", "A disc this test says is supported.", true, "goty-us-eu");

    private static GameCompatibility Unsupported(string folder) =>
        new("Unknown XEX build", "Unknown default.xex SHA-256: 0000. This project only accepts validated builds.", false);

    public static void Run(string root)
    {
        Directory.CreateDirectory(root);
        PrepareStep.UseInspectorForTest(AlwaysSupported);
        try
        {
            Arguments();
            CopiesTheGameIn(root);
            RunsAgainWithoutTheCopy(root);
            ReportsAWrongCopy(root);
            Markers(root);
            SeedsTheSettingsFiles(root);
        }
        finally
        {
            PrepareStep.UseInspectorForTest(null);
        }
        Console.WriteLine("RecompLauncher setup step passed.");
    }

    // ---- a disc image as the player's copy ----

    /// <summary>The setup step on a disc image. The image is a small made-up one, so
    /// its default.xex is never a version the project accepts: this covers the
    /// refusal, and the re-run that has nothing left to extract.</summary>
    public static void RunFromDisc(string root, string image)
    {
        string folder = Path.Combine(root, "refused");
        var output = new StringWriter();
        Check(PrepareStep.Run(["--prepare", $"--game={image}", $"--out={folder}"], output) == 1,
            "an unsupported disc image should fail");
        Check(output.ToString().Contains("wrong-input game "), "an unsupported disc image should reopen the copy row");
        Check(!Directory.EnumerateFileSystemEntries(folder).Any(),
            "an unsupported disc image left files behind: " + string.Join(", ", Directory.EnumerateFileSystemEntries(folder)));

        // A game that is already there survives a wrong disc picked later.
        string ready = Path.Combine(root, "ready");
        Directory.CreateDirectory(Path.Combine(ready, "data"));
        File.WriteAllText(Path.Combine(ready, "default.xex"), "the game's code");
        Check(PrepareStep.Run(["--prepare", $"--game={image}", $"--out={ready}"], new StringWriter()) == 1,
            "an unsupported disc image over a set-up game should fail");
        Check(File.ReadAllText(Path.Combine(ready, "default.xex")) == "the game's code",
            "an unsupported disc image replaced the game's default.xex");

        // The image the folder was made from: nothing is extracted, so this one passes.
        var file = new FileInfo(image);
        var marker = new PrepareStep.Marker
        {
            Format = PrepareStep.Format,
            Source = file.FullName,
            SourceBytes = file.Length,
            SourceWriteTime = file.LastWriteTimeUtc.Ticks,
        };
        PrepareStep.WriteMarker(ready, marker);
        var again = new StringWriter();
        Require(PrepareStep.Run(["--prepare", $"--game={image}", $"--out={ready}"], again),
            "setting up the same disc image twice failed");
        Check(again.ToString().Contains(Localization.GetText("Launcher_PrepareStep_AlreadySetUp")),
            "the same disc image was extracted a second time");

        // Another image under the same name is read again.
        marker.SourceBytes += 1;
        PrepareStep.WriteMarker(ready, marker);
        Check(PrepareStep.Run(["--prepare", $"--game={image}", $"--out={ready}"], new StringWriter()) == 1,
            "a changed disc image was taken for the one already set up");

        string notADisc = Path.Combine(root, "notes.iso");
        File.WriteAllText(notADisc, "not a disc");
        var refused = new StringWriter();
        Check(PrepareStep.Run(["--prepare", $"--game={notADisc}", $"--out={folder}"], refused) == 1,
            "a file that is no disc image should fail");
        Check(refused.ToString().TrimEnd().Split('\n')[^1].Contains("GDFX header"),
            "the reason should be the last line: " + refused);
        Console.WriteLine("RecompLauncher setup step with a disc image passed.");
    }

    // ---- the arguments ----

    private static void Arguments()
    {
        Check(PrepareStep.Wanted(["--prepare"]), "--prepare was not seen");
        Check(!PrepareStep.Wanted([]), "no arguments should not ask for the step");
        Check(!PrepareStep.Wanted(["--game=x"]), "a copy alone should not ask for the step");
        Check(PrepareStep.Wanted(["fable_2.exe", "--prepare"]), "--prepare was not seen after another argument");
        // --then-launch keeps the window for trying the step by hand; RecompLauncher
        // never sends it, so its runs stay windowless.
        Check(PrepareStep.WantsWindow(["--prepare", "--then-launch"]), "--then-launch was not seen");
        Check(PrepareStep.WantsWindow(["--THEN-LAUNCH"]), "--then-launch is not case sensitive");
        Check(!PrepareStep.WantsWindow(["--prepare", "--game=x"]), "the window must stay closed without --then-launch");

        string[] arguments = ["--prepare", "--game=C:\\games\\fable.iso", "--out=D:\\data\\game"];
        Check(PrepareStep.Option(arguments, "--game") == "C:\\games\\fable.iso", "--game=value was not read");
        Check(PrepareStep.Option(arguments, "--out") == "D:\\data\\game", "--out=value was not read");
        Check(PrepareStep.Option(["--game", "a.iso"], "--game") == "a.iso", "--game value was not read");
        Check(PrepareStep.Option(["--out=D:\\"], "--game") is null, "a missing option should be null");
        Check(PrepareStep.Option(["--game="], "--game") is null, "an empty value should be null");
    }

    // ---- a folder as the player's copy ----

    // ---- the settings files it seeds ----

    // RecompLauncher's {data} holds the settings the game reads (src/core/
    // fable2_data_root.h). The SDK writes fable_2.toml only from its own overlay,
    // so the step creates it from the defaults recomplauncher.json declares.
    private static void SeedsTheSettingsFiles(string root)
    {
        string folder = Path.Combine(root, "seeds");
        string data = Path.Combine(folder, "data");
        string manifest = Path.Combine(folder, "recomplauncher.json");
        Directory.CreateDirectory(folder);
        File.WriteAllText(manifest, """
            {
              "config": [
                { "id": "main", "format": "toml", "file": [ { "path": "{data}/fable2_config.toml" } ] },
                { "id": "graphics", "format": "toml", "file": [ { "path": "{data}/fable_2.toml" } ] },
                { "id": "release", "format": "toml", "file": [ { "path": "{install}/launcher-settings.toml" } ] }
              ],
              "settings": [
                { "id": "vsync", "in": "graphics", "defaults": { "vsync": "true", "frame_limit": "60" } },
                { "id": "mouse", "in": "main", "defaults": { "input/mouse_look": "true" } }
              ]
            }
            """);

        string? previous = Environment.GetEnvironmentVariable("RECOMPLAUNCHER_DATA");
        Environment.SetEnvironmentVariable("RECOMPLAUNCHER_DATA", data);
        PrepareStep.UseManifestForTest(manifest);
        try
        {
            string output = new StringWriter().ToString();
            Require(PrepareStep.Run(["--prepare", $"--game={MakeCopy(Path.Combine(folder, "copies"))}",
                                     $"--out={Path.Combine(data, "game")}"]),
                "setting up with the settings files failed");

            string graphics = File.ReadAllText(Path.Combine(data, "fable_2.toml"));
            Check(graphics.Contains("vsync = true") && graphics.Contains("frame_limit = 60"),
                "fable_2.toml was not written from the manifest's defaults: " + graphics);
            Check(File.ReadAllText(Path.Combine(data, "fable2_config.toml")).Contains("mouse_look = true"),
                "a Section/Key default was not written into its section");
            Check(!File.Exists(Path.Combine(data, "launcher-settings.toml")),
                "a file under {install} was written into {data}");

            // The player's own file is never replaced, by a re-run or by an update.
            File.WriteAllText(Path.Combine(data, "fable_2.toml"), "vsync = false\n");
            Require(PrepareStep.Run(["--prepare", $"--out={Path.Combine(data, "game")}"]),
                "the re-run failed");
            Check(File.ReadAllText(Path.Combine(data, "fable_2.toml")) == "vsync = false\n",
                "the step replaced the player's settings");
        }
        finally
        {
            Environment.SetEnvironmentVariable("RECOMPLAUNCHER_DATA", previous);
            PrepareStep.UseManifestForTest(null);
        }

        // A launcher with no manifest beside it still seeds what it can, and the
        // step still succeeds: RecompLauncher may install the file later.
        string bare = Path.Combine(root, "no-manifest");
        Directory.CreateDirectory(bare);
        Environment.SetEnvironmentVariable("RECOMPLAUNCHER_DATA", bare);
        PrepareStep.UseManifestForTest(Path.Combine(bare, "nowhere.json"));
        try
        {
            Require(PrepareStep.Run(["--prepare", $"--game={MakeCopy(Path.Combine(root, "bare"))}",
                                     $"--out={Path.Combine(bare, "game")}"]),
                "a missing manifest broke the setup step");
        }
        finally
        {
            Environment.SetEnvironmentVariable("RECOMPLAUNCHER_DATA", previous);
            PrepareStep.UseInspectorForTest(null);
        }
    }

    private static void CopiesTheGameIn(string root)
    {
        string source = MakeCopy(Path.Combine(root, "copies"));
        string folder = Path.Combine(root, "data", "game");
        var output = new StringWriter();

        int code = PrepareStep.Run(["--prepare", $"--game={source}", $"--out={folder}"], output);
        Require(code, "copying an extracted folder failed");
        Check(File.ReadAllText(Path.Combine(folder, "default.xex")) == "the game's code", "default.xex was not copied");
        Check(File.ReadAllText(Path.Combine(folder, "data", "language", "en.babel")) == "text",
            "the data folder was not copied");
        Check(PrepareStep.IsReady(folder), "the output folder is not ready");
        Check(File.ReadAllText(Path.Combine(folder, "$SystemUpdate", "content.bin")) == "dashboard",
            "the dashboard update was not copied");
        Check(!File.Exists(Path.Combine(folder, "notes.txt")), "the player's own file was copied in");
        Check(!Directory.Exists(Path.Combine(folder, "screenshots")), "the player's own folder was copied in");

        PrepareStep.Marker? marker = PrepareStep.ReadMarker(folder);
        Check(marker is not null, "no marker was written");
        Check(marker!.Format == PrepareStep.Format, "the marker's format is not this step's");
        Check(Path.GetFullPath(marker.Source!) == Path.GetFullPath(source), "the marker does not name the copy");
        Check(marker.XexSha256!.Length == 64, "the marker has no SHA-256 of default.xex");

        string text = output.ToString();
        Check(text.Contains("progress 0."), "no progress line was printed");
        Check(text.Contains("progress 1.00"), "the step did not finish on progress 1");
        Check(!text.Contains("wrong-input"), "a good copy was reported as wrong");

        // The same copy again: nothing to copy a second time.
        var again = new StringWriter();
        Require(PrepareStep.Run(["--prepare", $"--game={source}", $"--out={folder}"], again),
            "setting up the same copy twice failed");
        // The step's strings come from locales.txt, so the test reads the same file.
        Check(again.ToString().Contains(Localization.GetText("Launcher_PrepareStep_AlreadySetUp")),
            "the same copy was copied a second time");

        // A file the player adds beside the game is not the game's: the folder
        // is still up to date, and the step must not copy 6 GB over it.
        File.WriteAllText(Path.Combine(source, "notes.txt"), "another note");
        var added = new StringWriter();
        Require(PrepareStep.Run(["--prepare", $"--game={source}", $"--out={folder}"], added),
            "a file of the player's broke the re-run");
        Check(added.ToString().Contains(Localization.GetText("Launcher_PrepareStep_AlreadySetUp")),
            "the player's own file made the step copy again");

        // A changed copy is copied again, over what is there.
        File.WriteAllText(Path.Combine(source, "data", "gold_version.txt"), "gold, later");
        var changed = new StringWriter();
        Require(PrepareStep.Run(["--prepare", $"--game={source}", $"--out={folder}"], changed),
            "setting up a changed copy failed");
        Check(changed.ToString().Contains(Localization.GetText("Launcher_PrepareStep_Copying")),
            "a changed copy was skipped");
        Check(File.ReadAllText(Path.Combine(folder, "data", "gold_version.txt")) == "gold, later",
            "the changed file was not copied");
    }

    // ---- the run after an update, with the copy left out ----

    private static void RunsAgainWithoutTheCopy(string root)
    {
        string source = MakeCopy(Path.Combine(root, "copies"));
        string folder = Path.Combine(root, "data", "game");
        Require(PrepareStep.Run(["--prepare", $"--game={source}", $"--out={folder}"], new StringWriter()),
            "the first setup failed");

        var output = new StringWriter();
        int code = PrepareStep.Run(["--prepare", $"--out={folder}"], output);
        Require(code, "the second setup failed without the copy");
        Check(output.ToString().Contains("progress 1.00"), "a set-up game should report progress 1");

        // A folder with no game in it, and one this step's version never made.
        string empty = Path.Combine(root, "data", "empty");
        Directory.CreateDirectory(empty);
        var wrong = new StringWriter();
        Check(PrepareStep.Run(["--prepare", $"--out={empty}"], wrong) == 1, "an empty folder should fail");
        Check(wrong.ToString().Contains("wrong-input game "), "an empty folder should reopen the copy row");

        File.WriteAllText(Path.Combine(folder, PrepareStep.MarkerName), "{\"format\": 0}\n");
        Check(PrepareStep.Run(["--prepare", $"--out={folder}"], new StringWriter()) == 1,
            "files an older step made should be copied again");
    }

    // ---- a copy the project does not accept ----

    private static void ReportsAWrongCopy(string root)
    {
        PrepareStep.UseInspectorForTest(Unsupported);
        try
        {
            string source = MakeCopy(Path.Combine(root, "copies"));
            string bad = Path.Combine(root, "bad");
            string nowhere = Path.Combine(root, "nope");
            var output = new StringWriter();

            Check(PrepareStep.Run(["--prepare", $"--game={source}", $"--out={bad}"], output) == 1,
                "an unsupported disc should fail");
            Check(output.ToString().Contains("wrong-input game "), "the reason was not reported as wrong-input");

            var missing = new StringWriter();
            Check(PrepareStep.Run(["--prepare", $"--game={nowhere}", $"--out={bad}"], missing) == 1,
                "a path that isn't there should fail");
        }
        finally
        {
            PrepareStep.UseInspectorForTest(AlwaysSupported);
        }
    }

    // ---- the marker ----

    private static void Markers(string root)
    {
        string folder = Path.Combine(root, "markers");
        Directory.CreateDirectory(folder);
        Check(PrepareStep.ReadMarker(folder) is null, "a missing marker should read as null");

        PrepareStep.WriteMarker(folder, new PrepareStep.Marker
        {
            Format = PrepareStep.Format,
            Source = "some/where",
            SourceBytes = 12,
            SourceWriteTime = 637000000000000000,
            XexSha256 = "ab",
        });
        PrepareStep.Marker? read = PrepareStep.ReadMarker(folder);
        Check(read is { Format: 1, Source: "some/where", SourceBytes: 12, SourceWriteTime: 637000000000000000,
                      XexSha256: "ab" }, "the marker did not survive a round trip");

        File.WriteAllText(Path.Combine(folder, PrepareStep.MarkerName), "not json\n");
        Check(PrepareStep.ReadMarker(folder) is null, "a broken marker should read as null");
        Check(!File.ReadAllText(Path.Combine(folder, PrepareStep.MarkerName)).Contains('\ufeff'),
            "the marker should carry no byte order mark");
    }
}
