# RecompLauncher support: technical notes

**Status:** open (branch `feature/recomplauncher`) · **Commits:** — · **Last checked against:** 3cd2ad3

Labels: **Verified** means read in the repo or measured with the tool. **Inference** means reasoned, not tested.

## Goal

[Issue #244](https://github.com/himdo/Fable-2-Recomp/issues/244): players run this game through [RecompLauncher](https://recomplauncher.com), which installs a release as a folder it moves, updates, backs up and uninstalls. Everything it does for the player comes from one file in the release, `recomplauncher.json`: what the player's copy is, the setup step that turns it into game files, the program Play starts, the settings the game's page shows, and where the saves are.

The project had none. The gap was not only the file: the game and the launcher wrote everything next to their executable, and RecompLauncher hands a game **one** data path (`RECOMPLAUNCHER_DATA`, its `{data}` folder) for everything it makes, so that a backup, a cloud save or an update carries exactly the player's own data.

## Design

Four parts, each small:

| Part | What | Where |
| --- | --- | --- |
| The file | `recomplauncher.json` at the repo root, packaged into every release, on every system | `recomplauncher.json`, `tools/package_release.py`, `build.sh package` |
| The setup step | A windowless mode of the launcher: `Fable2Launcher.exe --prepare --game=<copy> --out=<folder>` | `launcher/Fable2.Launcher/PrepareStep.cs`, `Program.cs` |
| One data path | Saves, caches, both config files and the logs follow `RECOMPLAUNCHER_DATA` | `src/core/fable2_data_root.h`, `src/core/fable_2_app.h` |
| No second updater | The launcher's own update check stands down under RecompLauncher | `launcher/Fable2.Launcher/MainWindow.axaml.cs` |

### The file

```json
"inputs": [ { "id": "game", "formats": [{ "type": "file" }, { "type": "folder" }],
              "check": { "file": "default.xex", "xdvdfs": "default.xex" } } ],
"prepare": { "program": ["Fable2Launcher.exe", "Fable2Launcher"],
             "args": ["--prepare", "--game={input:game}", "--out={data}/game"],
             "done": ["{data}/game/default.xex"], "keeps_copy": true },
"start":   { "program": ["fable_2.exe", "fable_2"], "args": ["--game_data_root={data}/game"] },
"saves":   ["{data}/saves"]
```

- **The copy.** A `.iso`, or a folder already extracted from one: the same two the game's own launcher accepts (README, "How to extract"). The check is `default.xex` on the disc image and in a folder, like the FIFA World Cup 2014 example in RecompLauncher's docs. See *Choices* for why there are no `ids` or `dumps`.
- **The setup step** copies the game's files into `{data}/game`. This is the game's own extraction, not a new one: `PrepareStep` calls `DiscExtraction`, the same class the **Extract from ISO** button drives, on the same X360Extract library, so its output matches `x360extract` byte for byte. It is hash-gated the same way too — `default.xex` comes out first, `GameCompatibilityInspector.CheckHash` decides, and a disc the project refuses costs 21 MB instead of a 6.3 GB extraction.
- **`keeps_copy: true` with `done`.** Every new release runs the setup step again. When `{data}/game` is already complete and its marker says this step version made it, the step prints `progress 1 …` and exits 0 without the player's copy, which is exactly the run RecompLauncher makes when it leaves the `--game` argument out. The marker is `.fable2-content.json` (format version, the copy it came from, the SHA-256 of `default.xex`); its format number is the step's own build version, *not* the release's, so a release that changes nothing here never re-copies 6.3 GB.
- **`start`** passes `--game_data_root={data}/game`, a cvar the game already had (README, "Optional command-line overrides"). `OnConfigurePaths` also falls back to `{data}/game` on its own when the executable's folder has no `default.xex`, so a player who skipped Easy Setup — and so starts `fable_2.exe` with no arguments — still gets the game.
- **A program per system.** Both lists name the Linux program after the Windows one, and RecompLauncher runs the first one built for the player's PC. The game and the launcher are the same programs on both systems (the launcher is the same C# project published for `linux-x64`), so nothing else differs; `tests/test_recomplauncher_json.py` checks every name against what packaging actually ships.
- **Settings** are the ones the project's own launcher shows, split the way the game splits them: the SDK's cvar file `fable_2.toml` (config id `graphics`: resolution, internal resolution, window, V-Sync, frame rate, texture filtering, anti-aliasing, renderer) and the recomp's own `fable2_config.toml` (config id `main`: mouse look and its sensitivity, audio output, intro videos, the interface rate). `defaults` are the values the game really starts with, read from the SDK's `REXCVAR_DEFINE`s and `config/fable2_config.toml`; `tests/test_recomplauncher_json.py` checks both.
- **`looks`** names `gpu_plugin`, because the game draws with D3D12 (`xenos`) or Vulkan (`xenos-vulkan`) and the launcher picks its filters from the API it finds.
- **No `system`, no `dumps`, no `ids`, no `retroachievements`, no `games`** — see *Choices*.

### The setup step (`PrepareStep.cs`)

`Program.Main` checks for `--prepare` before Avalonia starts, so the step is a console program with no window, no dialogs and no input, and its exit code is the only thing it returns. It prints `progress <0..1> <text>` lines (throttled to one per whole percent, so a 6.3 GB copy prints a handful) and, for a copy it cannot use, `wrong-input game <reason>` with exit 1 — which is what reopens the copy row in Easy Setup with a reason the player can act on. Reasons come from `locales.txt` (`Launcher_PrepareStep_*`), like every other string this project adds.

A folder copy takes the game's own entries — `default.xex`, `data/` and `$SystemUpdate/`, the three the game reads out of its content root — with the same progress reporting (`ExtractionProgress`). The rest of the player's folder is theirs: this repository, a downloads folder, another game, and a stray file Windows reserves a name for (`nul`, say) would otherwise fail the copy. It overwrites what it copies rather than merging, which is what a re-copy after a changed disc has to do.

It also seeds `{data}/fable2_config.toml` from the release's copy once, so the player's settings file is the commented one the project ships instead of a stub RecompLauncher wrote first.

`--then-launch` runs the step and then opens the launcher anyway, for trying it by hand: the progress goes to the console and the window comes up, so the step and the folder it prepared can both be looked at. RecompLauncher never sends it, so its runs stay windowless (`PrepareStep.WantsWindow`, `Program.Main`).

### One data path (`fable2_data_root.h`)

```cpp
inline std::filesystem::path Resolve(const std::filesystem::path& exe_dir) {
  if (const char* env = std::getenv("RECOMPLAUNCHER_DATA"); env != nullptr) { ... }
  return exe_dir;
}
```

`Fable2App::OnConfigurePaths` uses it for `user_data_root` (`{data}/saves`) and `cache_root` (`{data}/cache`), and for `config_path` (`{data}/fable_2.toml`, the same file name the SDK would have picked); `OnPostInitLogging` for `fable2_config.toml`; and a new `OnConfigureLogging` override for the log folder. Unset, every one of those is what it was before, so a player who runs the game by hand, or through `Fable2Launcher.exe`, sees no change — the self-contained layout in `fable_2_app.h` still holds.

### Checking it before a release (`tools/check_recomplauncher.cmd`)

A settings row is a promise that RecompLauncher's value reaches the game, and nothing in the repository kept that promise honest: the tests check the file against the config template and the cvar lists, but not a running game.

`tools/check_recomplauncher.cmd` runs both halves. **The setup step comes first**: it copies the player's game files into the data folder, and everything after it is what RecompLauncher does with that folder — the game is started with `--game_data_root={data}/game`, exactly as `start` says, rather than from the build folder's own content. Then the offline file checks (`tests/test_recomplauncher_json.py` and the packaging test). `tools/check_recomplauncher.py` writes each row's choices into a scratch data folder the way the launcher would (`Section/Key` into the game's config, a bare name into the SDK's cvar file), starts the game with that folder as `RECOMPLAUNCHER_DATA` and asks it for the cvar behind every key with the console's own `cvar <name>` command — the same mechanism as `tools/scenarios/settings.txt`. Choices rotate across runs, so the number of runs is set by the row with the most choices (six here) rather than by the forty choices, and the data folder's shader cache is kept between them.

Two things are listed rather than run, so neither passes silently:

- Three `[patches]` keys are hooks rather than cvars (`skip_intro_videos`, `high_tick_rate`, `higher_hf_tick_rate`), so no run can report them. They are checked statically.
- The **Vulkan** renderer choice is not run on Windows (`UNRUNNABLE` in the tool). The Windows build draws with D3D12 only: a run that writes `gpu_plugin = "xenos-vulkan"` starts, exits 1 and never brings its console up, which the first run of this tool found the hard way. The choice stays in `recomplauncher.json` for a build that has the renderer; the entry comes out when one does. `--prepare <folder>` also runs the setup step twice, with the player's copy and without it (what an update does), and checks both exit 0 with a `progress 1` line.

It found a real bug on its first run: the writer put every SDK cvar into its own `[section]` instead of writing them flat, because `"window_width".partition("/")` returns the whole string as the *first* part, so a bare key became a section with an empty key and the SDK read none of them. `tests/tools/test_check_recomplauncher.py` now covers the rotation, both file shapes and the three ways a run can disagree.

### No second updater

RecompLauncher's rule: nothing may replace files under it while it runs. The only updater in the project is `Fable2Launcher.exe`'s GitHub check, and RecompLauncher starts `fable_2.exe`, not the launcher. The check now stands down when `RECOMPLAUNCHER=1` is set (it is set for the setup step too), so the update button stays hidden however the launcher gets started.

### Packaging it, on both systems (`package_release.py`, `build.sh package`)

A file that is only in the repository never reaches a player, so the packaging step gained the Linux half it was missing — `./build.sh package` (mirroring `build.cmd package`) builds the game, the launcher and the archives.

`package_release.py` is now driven by a `Platform` record per system, which is the one place that knows a build folder's file names:

| | Windows | Linux |
| --- | --- | --- |
| Build folder | `out/build/win-amd64-release` | `out/build/linux-amd64-release` |
| Programs | `fable_2.exe`, `Fable2Launcher.exe` | `fable_2`, `Fable2Launcher` |
| Libraries | `rexruntime.dll`, `rexgpu-xenos.dll` | `librexruntime.so`, `librexgpu-xenos.so` |
| Archives | `…_windows.zip` + `…_symbols.zip` | `…_linux.tar.gz` + `…_linux.AppImage` |

The file list, the licences, the fonts, `locales.txt`, `fable2_config.toml` and `recomplauncher.json` are shared, and so is the stamped `fable2_build.json`. Linux writes the folder twice, because that is RecompLauncher's rule for the system: a tarball and an AppImage of the same folder. The AppImage is an AppDir with `AppRun` — which runs `fable_2` beside itself, since RecompLauncher unpacks the image and `APPIMAGE` is never set — the `.desktop` file and the icon, and needs `appimagetool`; without it the step prints that it skipped the image, and the tarball is still the whole release. **No symbols archive on Linux**: CMake adds `-g` for Windows Release only, so there is no separate debug info to ship (`CMakeLists.txt`).

**Inference:** the names keep the project's own `Fable_2_recomp_v<version>_<system>` pattern rather than RecompLauncher's `MyRecomp-v1.2.0-Linux-x64.tar.xz` example, which also names the processor. The project ships one x86-64 build per system and the Windows zip has been named this way for eight releases, so the deviation is recorded here instead; adding `_x64` is a one-line change to `Platform` if the launcher's picker ever asks for it.

## Choices worth recording

- **A setup step instead of the launcher's own `extract`.** An input can ask RecompLauncher to unpack an XDVDFS image itself (`"extract": "xdvdfs"`). This project already has a hash-gated extractor with a per-disc content check and a clear reason for a disc it refuses (`GameCompatibilityInspector`), so the step reuses it rather than teaching the launcher a second way to read the disc. **Inference**: it costs a 6.3 GB copy of an already-extracted folder; the launcher's own unpack might not.
- **No `ids`, so no Verified Copies badge yet.** For Xbox 360 the check is the title ID from `default.xex`'s header. Only the USA/Europe one is known here (`4D5307F1`, in the save paths and the docs); the five other accepted discs have no title ID recorded anywhere in the repository, and a list of one would refuse the others. `dumps` needs a Redump CRC32, which is not in the repository either. Both are one-line additions when the numbers are known.
- **No `system`.** Nothing in the repository states an oldest Windows version or a D3D12 feature level, and the guide says not to invent values. The page shows no system requirements until one is written down.
- **No `retroachievements`.** That field is for a game that signs in to RetroAchievements itself; an Xbox 360 recomp on ReXGlue uses the game's own achievements (already working: `saves/achievements/4D5307F1.toml`), which is Recomp Achievements' business, not this file's.
- **No `games`, no editions.** One game, one release.
- **`Fable2Launcher.exe` stays in the release, named as it is.** RecompLauncher is told which program starts the game (`start.program`), so the launcher beside it is never taken for the game; renaming it would break the launcher's own in-place upgrade, which looks for its own name and its `fable2_build.json`.

## What was verified, and what wasn't

- **Verified:**
  - the file validates against RecompLauncher's own `recomplauncher.schema.json` (draft 2020-12, no errors);
  - `build.cmd -release fable_2` builds; `tests\run_native_tests.cmd` passes, including the new `test_data_root.cpp`;
  - the launcher builds and its tests pass (`dotnet run --project tests/Fable2.Launcher.ConfigTests -c Release`, including the new `PrepareStepTests`);
  - `python -m pytest` passes (705 → 750: the new file test, the Linux packaging tests and the packaging test's updated file list);
  - **every choice of every setting, in the running game**: `tools/check_recomplauncher.cmd` wrote all 39 runnable choices (the fortieth, Vulkan, is skipped on Windows) into a scratch data folder over six runs, and the game answered with the value each one asked for (see *Checking it before a release* above);
  - **in the running game, with `RECOMPLAUNCHER_DATA` set to a fresh folder** (a Release build, the GOTY USA/Europe disc's content, `tools/scenarios/smoke.txt`): the game boots, loads a save and reports its Lua state correctly, and the run writes `saves/`, `cache/`, `logs/` and `fable2_config.toml` into that folder and nothing into the build folder's. The first attempt failed for the right reason — the save was still in the build folder, so slot 1 looked empty — and passed once the save was copied in, which is the move the data folder is for.
- **Not verified:** RecompLauncher itself. No copy of it was run here, so the Easy Setup screen, the settings page and the save backups are untested against the real launcher; the settings' `Section/Key` form and the `keeps_copy` rerun are the two most likely to need a fix after a real run. The step's *disc* path was not run either (it needs a disc image), only its folder path and its reporting.
- **Not run:** `./build.sh package`. This checkout is Windows, so the Linux half of the packaging is tested through the tool's own tests (`tests/tools/test_package_release.py` builds a fake Linux build folder and checks the tarball's names, the carried-over file modes, the skipped symbols and the AppDir's contents) but not by running it on a Linux machine. The AppImage step is tested against a stand-in for `appimagetool`, so the image itself has never been produced or unpacked here.
- **Not tested:** the game's behaviour for a player who does not use RecompLauncher (`RECOMPLAUNCHER_DATA` unset) is unchanged by construction: every path resolves to the executable's own folder, which `test_data_root.cpp` covers and the unchanged code paths carry.
