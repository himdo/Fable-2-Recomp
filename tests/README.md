# Tests

These tests check the launcher, the build tools and some runtime code. None of
them need game files, a GPU or an audio device. Checks in the running game
are scenarios, described in
[Testing in the running game](#testing-in-the-running-game-scenarios).

The known bugs behind the strict xfails, the coverage gaps and the quirks of
each suite are written up in
[docs/feature/test_suite/technical.md](../docs/feature/test_suite/technical.md).

## Quick start

From the repository root, with Python 3.11 or later. The first time, set up a
virtual environment with the test tools:

```sh
python -m venv .venv
.venv/bin/pip install -r tests/requirements.txt
```

On Windows, use `.venv\Scripts\pip` instead. Then run:

```sh
python tools/generate_game_versions.py --check
.venv/bin/python -m pytest
```

If `python` isn't found, use `python3`. The Python tests run with
[pytest](https://docs.pytest.org/). `pytest.ini` in the repository root sets
them up to print one line per test.

## The test suites

| Suite | Command | Needs | In CI? |
|---|---|---|---|
| Version check | `python tools/generate_game_versions.py --check` | Python | Yes |
| Manifest naming check | `python tools/check_manifest_names.py --base origin/master` | Python, git | Yes |
| Python tests | `python -m pytest` | Python 3.11+ and `tests/requirements.txt` | Yes |
| Launcher tests | `dotnet run --project tests/Fable2.Launcher.ConfigTests -c Release` | .NET 8 SDK | Yes |
| Native tests | `tests\run_native_tests.cmd` | Windows, Clang with the Visual Studio C++ tools installed, and the SDK submodule | Yes |

CI runs on Windows.

## What each suite checks

### Version check

Checks that the generated files in `constants/` match
`constants/game_versions.json`. If it reports stale constants, run it without
`--check` to regenerate them, then commit the result.

### Manifest naming check

Checks that the entries a branch adds to `fable_2_manifest.toml` or renames
have a real name shaped like `Subsystem_WhatItDoes_ADDRESS`, with a comment
above them, and that no name is used twice or ends in another entry's
address. CI compares with master (`--base HEAD~1` on GitHub's merge commit).
Without `--base` it checks the whole manifest and counts the older entries
that don't follow the rules yet. See
[docs/feature/manifest_naming_check/technical.md](../docs/feature/manifest_naming_check/technical.md).

### Python tests

| File | What it checks |
|---|---|
| `config/test_config_template.py` | The template in `src/core/fable2_config.cpp`, the launcher's default settings, and the game's own config reader and defaults all match `config/fable2_config.toml`. Each staged value is the kind the game accepts, and each setting is stored under its own name. Each cvar the game seeds from the config is seeded from the setting of the same name, and its default in `src/main.cpp` matches the staged value |
| `core/test_fit_window_ui.py` | The menu layout cache (`[perf] menu_layout_cache`, `src/core/fable2_fit_window_ui.h`). Host side: with the cache off the layout log stays forced on, with it on only `fit_window_ui_log` decides, the setting reaches the script, there is no environment switch, menu video and UI events are handled before the logging gate, and the script fits its guest buffer. Script side: runs the real Lua chunk with [lupa](https://pypi.org/project/lupa/) on a small stand-in for a main menu or book screen. With the cache off it walks and searches the tree on every update as before. With it on, a menu at 16:9 stops after one pass but still reports itself and calls the game's own update; at other aspects it replays the recorded moves without searching, follows resizes, slide resets and live tuning like the uncached script, leaves an animated page alone until it settles, picks up swapped pages and new map tokens, and leaves the title screen alone. Skipped without lupa |
| `core/test_gui_lua_queue.py` | The GUI Lua queue (`src/core/fable2_gui_lua.h`) is only touched under its lock: the three GameFace hooks read `has_work`, never the queue itself, every change to the queue sets `has_work` in the same block, and every use of the queue sits in a block that holds the lock. Reads the C++ source |
| `core/test_recomp_scripts_startup.py` | The recomp Lua scripts are copied into a separate game folder (`--game_data_root`) from `OnPostInitLogging` and nowhere later. The SDK lists the game folder once, when it mounts it right after that hook, so a script copied later can't be opened by the game until the next start. Reads the C++ source |
| `config/test_manifest_codegen_flags.py` | Codegen can see the eight register flags in `fable_2_manifest.toml`: they are keys of `[entrypoint]`, written above the first `[[entrypoint.midasm_hook]]`. Below a hook header they become keys of that hook and read as false without a warning. No hook or invalid-instruction entry carries a key codegen does not read |
| `core/test_world_thread_runscript.py` | Every host RunScript (`f5lua::run_external`) is reached only from `console::service_world_thread`, which runs at the start of a world update on the world's own thread. That function is wired only to photo mode's world-update hook, inside the scope the runtime gate checks, and the MainRenderLoop hook `console::poll` starts no script. RunScript from any other thread corrupts the game's script engine (the 1.6 alt-tab crash, #189). Reads the C++ source and prints the call chain that breaks the rule |
| `lua/test_recomp_scripts.py` | No recomp Lua script registers itself with the game's GeneralScriptManager, which writes its running scripts into save games, except the F5 menu, which ends itself when the menu closes. Only the F5 menu and the console's save cleanup touch the GeneralScriptManager |
| `test_recomplauncher_json.py` | `recomplauncher.json`, the file RecompLauncher reads from the top of every release, names things that exist: the program it starts and the program its setup step runs are files the release ships, every key a setting writes is one `config/fable2_config.toml` or the launcher's cvar list has (with the game's own default behind it), every path is under `{install}` or `{data}`, every button opens a folder the file names, and every string the setup step prints is in `locales.txt` |
| `test_recomp_json.py` | `.recomp.json`, the file lists of recomps read from the root of the repository (recomp.board), says what the project claims about itself: no field the schema doesn't allow, a `status` that isn't `unknown`, `https`-only links, a valid Wikidata id, and one line per disc profile `constants/game_versions.json` accepts and none for a profile it rejects. It checks the SHA-1 of the USA/Europe `default.xex` against the file when the game files are in the checkout, and that git tracks the file |
| `test_tracked_files.py` | Git tracks no game files: nothing in the disc rip's folders at the root (`data/`, `nxeart`, `$SystemUpdate/`, `Gamefiles/`) and no file of a game-only type anywhere, in any letter case: `.xex`, `.bnk`, `.bik` and the ten other types only the disc uses (`.adb`, `.bft`, `.babel`, `.gdb`, `.sbk`, `.animation_data`, `.animation_toc`, `.loco`, `.amp`, `.vfsconfig`), and the `.bnk.orig` backups the keyboard-prompt swap keeps of the GUI banks. Other `data` folders, similar-looking names and common types the disc also holds (`.lua`, `.xml`, `.txt` and others) pass. A guard checks that the tracked-file list isn't empty |
| `tools/repro/test_add_version_resource.py` | The release step that adds version info to a DLL writes the given company, product and version, keeps the existing manifest, moves the sections after `.rsrc` without changing them, and names the version after the file. It leaves a DLL alone when it has no resources, already has version info, or has no room to grow. Two known issues are marked as expected failures |
| `tools/repro/test_clean_pe.py` | The release build's post-build step trims `rexruntime.dll` to what the game and the GPU plugin import plus the `rex::` API, keeps each name pointing at its own function, and pins every timestamp. It reports a broken DLL and carries on, skips a runtime without exports, leaves other DLLs' exports alone, and changes nothing on a second run |
| `tools/repro/test_gen_def.py` | The `.def` generator keeps what every consumer imports from the runtime plus the `rex::` API, in sorted order. It drops imports the runtime doesn't export, skips missing consumers, and honors `--tag` |
| `tools/repro/test_normalize_pe.py` | The stable-hash step pins timestamps and the PDB GUID, so two builds come out identical. It leaves files that aren't a PE alone, skips missing files, and exits with 2 on a broken PE. Three known bugs are marked as expected failures |
| `tools/repro/test_trim_exports.py` | The standalone export trimmer keeps only the names in a `.def`, keeps each pointing at its own function, and leaves a file alone when it isn't a PE, has no exports or matches nothing in the `.def` |
| `tools/test_apply_recomp_patches.py` | The patch step applies each patch once, fails on a missing anchor and honors its on/off switch. One known issue is marked as an expected failure |
| `tools/test_fable2_control.py` | Each command sends the request the server expects, `state` strips spaces from button names and keeps values of 0, a token login goes first and stops on a bad token, and connection errors and timeouts are reported as JSON. `console` sends the commands from the argument or a file with their timeout (1 ms at least), waits for the reply that long plus a grace while every other command keeps the 10 s socket timeout, and rejects neither or both sources and a missing file. A reply that isn't valid UTF-8, isn't JSON or isn't an object is reported as JSON too, and a login reply that isn't an object stops before the command is sent |
| `tools/test_fill_test_locales.py` | The tool that numbers every translation, to make a missing one stand out: each game locale gets its own number in every key, English and other languages stay, the source file is left alone, and a comment in `[game-locales]` is no locale |
| `tools/test_game_versions.py` | Generated version files match the catalogue, invalid or duplicate entries are rejected, the default profile must be compatible and in the validated code group, only those versions get a CMake profile, and `--check` reports stale or missing files. Without `--check` it writes them, with LF line endings even on Windows. One known issue is marked as an expected failure |
| `tools/test_locale_coverage.py` | The report on `locales.txt`: credits and the human flag are split from the text, each kind of malformed line is reported, up to 60 missing keys are listed and the rest counted, and a key without English fails. The real file has no malformed lines |
| `tools/test_lua_callshapes.py` | The Lua call-shapes generator prints string literals only when they look like a key, an ID or a path (at most 64 characters of letters, digits and `_ . : \ / -`, no `..`). Anything else, such as on-screen text, prompts or debug messages, is printed as `"…"`, and the output never contains it. Numbers, booleans and nil print as before. The walk through the bytecode is tested on small scripts built in the test: argument counts, where each value came from, methods, parameter names of defined functions, and text used as a table key, which is hidden too |
| `tools/test_make_hotfunc_overrides.py` | The override generator extracts and transforms functions correctly and never overwrites a hand-tuned file. Four known issues are marked as expected failures |
| `tools/test_manifest_collisions.py` | The check for manifest names that clash with DLL exports reports every clash, ignores commented-out names, rejects a missing, unreadable or empty DLL, and the real manifest avoids the kernel wait names that once broke audio. One known issue is marked as an expected failure |
| `tools/test_manifest_names.py` | The manifest naming check reads each entry's address, name and comment, and ignores hook tables. It fails on a name that ends in another address or is used twice, and on a new or renamed entry with a placeholder name, the wrong shape or no comment. It skips entries without a name and unchanged ones, and the real manifest passes the every-entry rules. Uses small throwaway git repos |
| `tools/test_merge_dir_manifest.py` | Content staging's `dir.manifest` merge copies the disc manifest when none is staged, and otherwise keeps every disc line in disc order (repeats included) followed by the lines only the staged manifest has, each written once. Every line is written with CRLF, whatever the input used and even without a final line ending; blank lines are dropped and names in any encoding pass through. An empty disc manifest keeps the staged lines, a second run changes nothing, and no temporary file is left behind, even one from an earlier run. A missing disc manifest or the wrong arguments fail |
| `tools/test_mouse_log_format.py` | The lines the game writes to `fable2_mouse.log` (poll lines from `src/input/mouse_diag.h`, camera updates from `mouse_diag.lua` with the direct mouse camera's turn, and the `f2 mouse inject` and `f2 mouse mode` notes) are read the way `mouse_stats.py` expects. Reads the format strings from the source, so a renamed field fails here |
| `tools/test_mouse_stats.py` | The `fable2_mouse.log` summariser splits the log into one run per `f2 mouse inject`, counts polls and camera updates, works out how much movement the camera saw with and without smoothing, scores the steady yaw per update while leaving out the ends of a run, adds up the total turn (stick and direct mouse camera) with the share that coasted on after the input stopped and how fast the turn got going, labels each run with its speed profile and mouse mode, ends a run early at its `f2 mouse stop` note, and prints the text and JSON reports |
| `tools/test_make_upgrade_test_zip.py` | The tool that turns a published release zip into a test release for the in-place upgrade keeps the files, stamps the new version, adds the file list with checksums, swaps in or leaves out the files it is told to, and stops on a file that isn't there or a zip that isn't a release |
| `tools/test_package_release.py` | The release archive holds only the listed files, its build info is stamped with the version while the build folder's copy stays unstamped, and lists every other file with its checksum, the settings file as the player's own and the package layout the launcher accepts. Symbols stay separate, checksums match, files from an earlier package are removed, the XenosTiling, SDK and toml++ licences ship under `licenses/`, and a missing file, symbol file, launcher, repo config, licence, recomp Lua script or keycap font stops packaging before anything is written (the build folder's own config never stands in). The same for the Linux build: its `.tar.gz` of `fable_2`, `librexruntime.so`, `librexgpu-xenos.so` and `Fable2Launcher` with their modes carried over, no symbols archive, and an AppImage of that folder (with `AppRun`, the `.desktop` file and the icon) only when `appimagetool` is installed, checksummed like the rest. `main()` passes the given version and platform, the version from `git describe --tags` by default, and each platform's own build, launcher and output folders |
| `tools/test_playtest_scripts.py` | The playtest scripts in `tools/playtest` still match the repo: each `.cmd` starts its own `.ps1`, the files are ASCII (Windows PowerShell 5.1 reads a `.ps1` without a BOM as ANSI), the winget list covers the README's prerequisites and the LLVM minimum matches it, and what step 2 relies on still exists (`build.cmd package`, the disc reader's `dev` build and `--files`/`-o`, the `*_windows.zip` in `out/dist` with the launcher). On Windows each script also parses in PowerShell |
| `tools/test_prepare_renderer_mspack.py` | The libmspack fallback replaces symlinks that Windows checked out as text files with their targets' contents, and reports how many it replaced. It leaves ordinary files and real symlinks alone, and also works on a second run, a deleted file or a trailing newline. It stops when the checkout isn't at the public pin, a target is missing or outside the checkout, or a file has local edits. Uses small throwaway git repos |
| `tools/test_prepare_runtime_sdk.py` | The SDK prepare step rejects a missing or non-git folder and a checkout without libmspack, skips setup with `--skip-dependencies`, marks libmspack stored as plain files as set up (also on a second run), repins libmspack stored as a submodule, and says a failed submodule update needs network access. Uses small throwaway git repos. Two known issues are marked as expected failures |
| `tools/test_run_benchmark.py` | The arithmetic of `tools/run_benchmark.py`, without the game: which FPS meter windows count for a part, unpaired marks and a part without a window are errors, the averages and the spread in the table, half-written lines, and one save left in the copy, the newest. The scenario plays the same films and battles as the game's benchmark, whose scenes all have a name and a description A fake game covers the reasons a run stops. Every run starts from a copy of the newest save and the player's own files stay as they were |
| `tools/test_run_scenario.py` | The scenario runner, against a fake game: it sends the scenario with an end marker through `console\in.txt` (written to a temporary file and renamed, none left behind), waits for an earlier `in.txt` to be taken, counts only the `out.txt` replies after it started (from the start if the file got shorter, with Windows line endings and bytes that aren't UTF-8), ignores an earlier run's marker or one only half written, drops a byte order mark from the scenario, and reports PASS, or FAIL with the `ERR`, Lua error, unknown-command and failed-call lines (`… failed`, `… not available`, `… not found`, `no hero`, `usage:`; not values that only contain those words, nor replies that just mention ERR), listing any screenshots. It fails at once when a `waitui` timeout drops the rest of the console's queue, end marker included. The scenarios in `tools/scenarios` use only command names found in `fable2_console.h` and `console_cmds.lua`, keep comments on their own lines (raw `lua` lines may use `#`), give `expect`/`poke`/`freeze` values `strtoll(..., 0)` can read (hex with `0x`), keep `;` out of `gui` lines, and have a header comment and no byte order mark. Only `smoke.txt` boots, and `settings.txt` lists exactly the `seed_cvar` names in `src/core/fable_2_app.h`. It exits 2 without a console folder or scenario, when `in.txt` isn't taken (taking back its own, leaving anyone else's), when the scenario doesn't finish in time (showing the replies so far), and for a timeout that isn't positive |
| `tools/test_stamp_build_info.py` | The commit in a build's `fable2_build.json`: the short id, `-dirty` with uncommitted changes to tracked files (untracked files and changed line endings don't count), and no key without git or outside a checkout, so the build never fails over it. The other keys stay, an earlier build's commit doesn't, and CMake configures the file apart from the exe's copy, so a reconfigure can't drop the commit |
| `tools/test_runtime_staging.py` | Debug and Release builds stage the SDK files, and staging fails before copying if an input is missing |
| `tools/test_swf_as2_dump.py` | The ActionScript 2 disassembler for the pub games' movies, on small movies built in the test: compressed files, tag headers, each kind of pushed value, branch targets, function parameters with their registers, and picking classes by name |

To run one file:

```sh
python -m pytest tests/config/test_config_template.py
```

To see how much of `tools/` the tests cover, as CI does:

```sh
python -m pytest --cov=tools --cov-report=term
```

These tests use fake files in temporary folders, and their folders mirror the
code they cover. A new `test_*.py` file is picked up automatically. A new
subfolder needs an empty `__init__.py`, so its test files don't clash with
same-named ones in other folders.

The tests are written as specs with
[pytest-describe](https://github.com/pytest-dev/pytest-describe):

```python
def describe_trim():
    def test_should_keep_only_the_names_in_the_def(dll, def_file):
        ...
```

- Each `describe_<function>()` block holds the tests for one function of the
  tool, and pytest-spec prints them as sentences under that heading.
- Each test is named `test_should_<behavior>`, and its body stays flat:
  arrange, act, assert, with no loops or branches.
- Temporary files come from pytest's `tmp_path` fixture, and swapped module
  values from `monkeypatch`, so both are undone after each test.
- A confirmed bug gets a test for the correct behavior, marked
  `@pytest.mark.xfail(strict=True, reason="...")`. With `strict`, the test
  fails once the bug is fixed, as a reminder to remove the marker.

### Launcher tests

`Fable2.Launcher.ConfigTests/Program.cs` covers the launcher's settings files,
graphics and FPS options, dropdown styling, game version checks, the game
folder check, the executable and folders a launch uses, update checks and ISO
extraction from a synthetic disc image. It prints a line for each group
that passes. The project targets plain .NET 8, but CI only runs it on Windows.

`Fable2.Launcher.ConfigTests/PrepareStepTests.cs` covers RecompLauncher's
windowless setup step: its arguments (`--prepare`, `--game=`, `--out=`, and
`--then-launch`, which runs the step and opens the launcher anyway), the copy
of a player's folder taking the game's own entries and leaving the player's
files alone, the marker (format, source, the SHA-256 of `default.xex`) and what
makes the step copy again — a changed game, and not a file the player added
beside it — a copy the project refuses, the re-run with no copy at all, and the
settings files it creates in `{data}`: the SDK's `fable_2.toml` from the
manifest's defaults, a `Section/Key` default landing in its section, a file
under `{install}` left alone, a player's own file never replaced, and a launcher
with no manifest beside it still succeeding. With a disc image as the copy it
covers a refused disc, which leaves no files behind and a game that is already
set up alone, and the re-run that extracts nothing. Setting up from an accepted
disc isn't covered: that needs a real `default.xex`.

`Fable2.Launcher.ConfigTests/PerfTests.cs` covers the Performance window's side
of the session log (`PerfSession.cs`, `PerfHistory.cs`): the same maths cases as
`native/test_perf_metrics.cpp`, reading frames and session folders, the settings
of a session and the comparison of two. `HardwareProbeTests.cs` covers the rules
and the Windows and Linux parsers behind the "Your PC" panel, and
`RecommendedSettingsTests.cs` the shipped `presets.json`, the picks for sample
machines, the change list, Custom detection and the Revert snapshot.
`LocalizationTests.cs` and `PortuguesePackTests.cs` cover `locales.txt` lookups
and installing the PT-BR pack, with conflict detection, recovery and removal.

`Fable2.Launcher.ConfigTests/ReleaseUpgradeTests.cs` covers the in-place
upgrade with small made-up releases served from memory:

- The update check only offers an upgrade for a single release zip from this
  repo with a size and SHA-256.
- An upgrade replaces, adds and removes the release's files, and leaves
  saves, settings, the extracted game and the player's own files as they
  were. Edited release files are copied to `launcher-update-backup` first.
- A download that is cut short, has another checksum, does not match its own
  file list, has no list or an unknown layout, is another version than
  announced, or holds unsafe paths is refused.
- A full disk, a running game, a second upgrade at the same time, a folder in
  the way and a cancelled or stalled download are refused.
- A switch that fails half-way is undone, and one that is interrupted is
  undone on the next start.

After each refusal or failure the test compares the whole folder with how it
was before. These tests can't cover what only Windows does: replacing the exe
of the running launcher, and noticing a running game. See
[trying the in-place upgrade by hand](#optional-trying-the-in-place-upgrade-by-hand).

To see how much of the launcher's code they run, use Microsoft's
[dotnet-coverage](https://learn.microsoft.com/dotnet/core/additional-tools/dotnet-coverage).
CI doesn't. `--tool-path` keeps the tool in `out/`:

```cmd
dotnet tool install dotnet-coverage --tool-path out\tools
dotnet build tests\Fable2.Launcher.ConfigTests -c Release
out\tools\dotnet-coverage collect -f cobertura -o out\tests\launcher-coverage.xml "dotnet tests\Fable2.Launcher.ConfigTests\bin\Release\net8.0\Fable2.Launcher.ConfigTests.dll"
```

### Native tests

`native/` holds C++ tests for audio pacing, FPS limiting, FPS metering,
keyboard and mouse map parsing, mouse look (stick mapping, the velocity window
and the diagnostics' inject and summary maths), the direct mouse camera (turn
per count, when the mouse goes to the camera or the stick, the retries that
start `mouse_direct.lua`, the numbers it returns to Lua, the fallback for a
NaN or infinite setting, and the inject speed profiles), the RunScript gate
(scripts only run inside the world-update service, per thread; see
`src/core/world_thread.h`), the GUI bank file writes (a bank is replaced in
full or left as it was; see `src/gui/bank_file.h`), which f2 console replies
fail a remote `console` request (`src/core/fable2_console_replies.h`), the
shape of screenshots (the size a captured frame shows at with fit-to-window,
and the one-axis area-average shrink to it; see
`src/diagnostics/fable2_frame_aspect.h`), the one data folder the game writes to
(RecompLauncher's `RECOMPLAUNCHER_DATA`, or the executable's own folder; see
`src/core/fable2_data_root.h`), the co-op device routing (what `device_assignment`
parses to, and how one player's own line — `player1_device` or
`player2_device`, which is how RecompLauncher shows it — replaces that player's
half of the string while a file without the line keeps it; see
`src/input/device_routing.h`), the guest memory views the native memcpy,
memmove and memset check (which ranges are one contiguous host block, and when
two views name the same bytes; see `src/core/hotfunc/memory/guest_memory_views.h`),
the native 4x4 matrix product behind `[perf] native_matrix` (bit for bit against
the DPPS the recompiled code runs, under each rounding and flush mode, the
registers it leaves behind, when it hands over to the recompiled code, and the
address check; see `src/core/hotfunc/render/matrix_multiply.h`), and the version
catalogue in each build profile. Test executables go under `out/tests`.

`test_look_invert.cpp` covers Invert Camera and Invert Aim
(`src/input/look_invert.h`): the setting names, which directions each one flips
with the hero's own option on and off (also after the game's own flip),
left/right left alone while locked on, and what the Options > Controls rows
show and Accept stores.

`test_gui_auto_chunk.cpp` covers the queue of GUI Lua chunks that features post
(`src/core/gui_auto_chunk.h`): two features waiting at once both get their turn,
and one whose screen isn't up doesn't hold up the other.

`test_recomp_scripts.cpp` covers the copy of the recomp Lua scripts into a
separate game folder (`src/core/recomp_scripts.h`), including the console's
`console_run.lua` and the benchmark's `bench_run.lua`, which are only copied when
the game folder has none.

The `test_bench_*.cpp` files cover the benchmark (`src/core/fable2_bench_*.h`):
the laps, stutters and verdicts of a run and its comparison with the previous one
(`metrics`), the steps of a run, with and without a crowd, and what makes it stop
or measure again (`run`), the fly-through camera route (`path`), marking, saving
and previewing a route (`route`), and the menu's buttons and results screens
(`menu`).

`test_bench_state.cpp` covers what a running benchmark shares between threads
(`src/core/fable2_bench_state.h`): the camera's lap, the window size, the
script's numbered answers and the text on screen.

`test_perf_metrics.cpp` covers the numbers behind the session log and the F3
panel (`src/core/fable2_perf_metrics.h`, `src/core/fable2_live_perf.h`): average
FPS, the 1% and 0.1% lows, percentiles, pacing against the target and the
stutter detector.

`test_photo_mode_dof.cpp` covers photo mode giving back each camera's depth of
field (`src/core/photo_mode_dof.h`): which words each lens mode releases, and
that changes the game made meanwhile are kept, per camera.

`test_photo_mode_state.cpp` covers photo mode's controller shortcut and the
repeat of a held key (`src/input/photo_mode_state.h`): the names a shortcut can
be written with, refusing an unknown one, and saving it by a name that reads back.

`test_guest_language.cpp` covers reading the game's selected language
(`src/menu/guest_language.h`): it is English while the table is empty or being
rewritten, and never reads past a record.

`test_xex_verify.cpp` covers the version check, once per build profile: the
hash, the catalogue, and the marker that saves hashing the same file twice,
which doesn't count for a file of another size, time or place.

`test_lua_string_lookup.cpp` covers the one-pass world Lua string lookup
(`src/core/hotfunc/lua/string_lookup.h`): a bucket chain is walked once, a
non-string node is skipped, and a miss returns the nil object.

`test_swf_patch.cpp` covers the pub-game movie patch (`src/gui/pubgame_swf.h`,
`src/gui/pubgame_movies.h`): a movie reads and writes back byte for byte, the
keycaps and the cursor script go in, and a window position maps to the stage,
with and without the 16:9 fit.

`test_entity_visibility.cpp` covers the native entity visibility checks
(`src/core/hotfunc/entity/entity_visibility.h`): a check is used up once while
the refresh timestamp stays, the phase picks exactly one frame in four, and the
recent and stale render-time limits stay strict.

`test_native_string_dispatch.cpp` covers `[perf] native_string_dispatch`
(`src/core/hotfunc/lua/string_dispatch.h`): only plain table reads with a
string key take the short path, nil leaves the null metatable in r3, and a
result that overlaps sees the word stored before it.

`test_native_constant_packets.cpp` covers `[perf] native_constant_packets`
(`src/core/hotfunc/render/constant_packets.h`): runs of constants are read from
the mask high bit first, the full width included, a packet that would need a
refill, overlap the state or cross a mapping change is refused, and
overlapping packets read each block before their own stores.

`test_native_pose_pack.cpp` covers `[perf] native_pose_pack`
(`src/core/hotfunc/render/pose_pack.h`): packing truncates and keeps the sign on
zeros and overflows, and the packed rows match the one-at-a-time packing across
exponent and mantissa boundaries.

`test_light_flicker.cpp` covers the smoother light flicker (`src/core/light_flicker.h`):
both swings around the authored value are halved, and each light's targets
follow a steady clock and join without jumps.

`test_family_protection.cpp` covers the scripts' half of `[patches] family_protection`
(`src/core/family_protection.h`): the clean-up loops, the monk quest's filter and
the check on Alex's health are found and get the question whether the villager is
family in front of them, jumps still land where they did, and other loops stay as
they are.

`test_quest_romance.cpp` covers `[patches] quest_romance_gender_swap`
(`src/core/quest_romance.h`): the quest's gender check is found wherever it is,
only when it is whole and there once, turning it round changes nothing else, and
only Alex's preference is changed, only when it is needed.

`test_same_sex_children.cpp` covers `[patches] same_sex_children`
(`src/core/same_sex_children.h`): the same for the gender check before a child
and for the bed menu's protection, and the two aren't mixed up.

They use [Catch2](https://github.com/catchorg/Catch2) v3, from the SDK's own
`thirdparty/catch2`, and read like the Python specs:

```cpp
TEST_CASE("DirectState", "[mouse][direct]") {
  mdir::DirectState st;  // runs again, fresh, for each SECTION

  SECTION("drops kept movement on Clear") {
    ...
    CHECK(dx == 0);
  }
}
```

- Each `TEST_CASE` covers one function or type, and each `SECTION` in it is
  one behaviour, named as a sentence. Catch2 runs the test case once per
  section, so the setup above the sections is fresh each time.
- The run prints each test case with its sections marked `ok` or `FAIL`, like
  pytest-spec (`native/catch_spec.cpp`). Catch2 then prints each failed check
  with its values, such as `dx == 0` with expansion `3.0 == 0`, and a summary.
- Write one comparison per `CHECK`: Catch2 can't show the values of `a && b`.
  Use `CHECK_THAT(x, WithinAbs(want, tolerance))` for floating point.
- A confirmed bug gets a `TEST_CASE` tagged `[!shouldfail]` that checks the
  correct behaviour, the native form of pytest's strict xfail. It's marked
  `known bug` while it fails, and the run fails once the bug is fixed, as a
  reminder to remove the tag.
- To run one test case or section, pass its name or tag to the executable, for
  example `out\tests\runtime-unit-tests\mouse-direct.exe "DirectState"` or
  `mouse.exe "[stick]"`. `-?` lists the options.

The runner uses `thirdparty/rexglue-sdk` by default, and an optional first
argument selects a different SDK source folder. The tests need the SDK's source
and headers, unpatched, plus four of its own submodules (fmt, simde, spdlog and
Catch2). If they're missing, fetch only those, as CI does:

```sh
git submodule update --init --depth 1 thirdparty/rexglue-sdk
git -C thirdparty/rexglue-sdk submodule update --init --depth 1 thirdparty/fmt thirdparty/simde thirdparty/spdlog thirdparty/catch2
```

Clang 22 or newer must be on `PATH` (for example `C:\Program Files\LLVM\bin`):
the STL of MSVC 14.52 and later refuses older Clang with error STL1000. CI
installs a pinned LLVM for this (see `.github/workflows/tests.yml`). A Visual
Studio developer shell isn't needed.

To see how much of the project's own code (`src/`, `constants/`) the native
tests run, as CI does, set `FABLE2_COVERAGE=1`:

```cmd
set FABLE2_COVERAGE=1
tests\run_native_tests.cmd
```

The tests are then built with clang's source coverage into
`out\tests\runtime-unit-tests-coverage`, and the script prints line, function
and branch coverage per file. It also writes an HTML report with each line's
count to `coverage-html\index.html` in that folder; CI shows the printed report
only. A file shows up only when a test includes it, so a header no test touches
isn't listed at 0%.

## Testing in the running game: scenarios

The suites above never start the game. To check a change in the game itself,
`tools/run_scenario.py` plays a **scenario** (a text file of developer-console
commands) in the running game and reports PASS or FAIL. It needs a build, the
game files and the console's file transport (on by default), so it runs on
your own machine, never in CI.

```sh
python tools/run_scenario.py --root <game root> tools/scenarios/smoke.txt
```

`<game root>` is the folder with `default.xex`. Exit code 0 is a pass, 1 a
failure, 2 a scenario that couldn't run or didn't finish (for example the game
isn't running, or it crashed). How it works and what counts as a failure:
[docs/feature/scenario_runner](../docs/feature/scenario_runner/technical.md).

**Consider a scenario for every new feature or fix.** If the change can be
seen in the running game (a value in memory, something a console command can
read, a crash that a sequence of commands can bring on), add a scenario to
`tools/scenarios` that fails without the change and passes with it, run it,
and say in the PR whether it passed. If a scenario can't check it, say why in
the PR. Two ways to check a result:

- `expect <addr> <value> [size]` compares guest memory (hex values need `0x`).
- `lua assert(<condition>, "<message>")` checks anything the game's Lua can
  read. A failed assert fails the run. Compare changes rather than exact
  amounts when the game can change a value by itself (gold, time).

The ready-made scenarios. Start the game, leave it on the start-up screens,
and run them in this order in one session (`boot` only works from the
start-up screens, so only `smoke.txt` uses it; `benchmark.txt` is played by its
own tool, in a session of its own):

| Scenario | Needs | Checks |
|---|---|---|
| `widescreen.txt` | game running | `ws aspect` writes the right camera floats, including clamping and the 16:9 snap |
| `settings.txt` | game running | every setting `fable2_config.toml` hands to a cvar is registered in the build |
| `audio.txt` | game running | the SDK has the `audio_output_channels` cvar that `[audio] output_channels` sets |
| `smoke.txt` | start-up screens | `boot slot 1` gets into the save and Lua answers |
| `gold.txt` | a loaded save | `gold 100` and `gold -100` change the hero's gold by exactly 100 (`lua assert`) |
| `invert.txt` | a loaded save, outdoors | each `invert_camera` value turns the camera the right way on both axes (`lua assert`; leaves the setting on `game`) |
| `lua_round_trips.txt` | a loaded save | 100 Lua commands in a row each answer in time (the world-thread script path of #189) |
| `console_bindings.txt` | a loaded save, outdoors | the console's read-only commands and reversible toggles (including hiding and showing the minimap) all reach the game |
| `warp.txt` | a loaded save, outdoors | `warp rel` lifts the hero and `warp <place>` brings it back (`lua assert`) |
| `time.txt` | a loaded save | `time 12` sets the time of day to 0.5, and the old time is put back (`lua assert`) |
| `shot.txt` | game running (a loaded save gives a better picture) | `shot` saves a picture at the window's shape, 16:9, 4:3 and 21:9; the replies give the sizes, and the pictures are listed to open |
| `benchmark.txt` | start-up screens, a single save | how fast loads, camera films through six regions and three battles between creatures are, the same each time; `tools/run_benchmark.py` starts the game, plays it and prints the numbers |
| `benchmark_stage.txt` | a loaded save with everything saved; run it last | the benchmark's scene sets up the same way: Memory Lane loads, 20 guards appear and stay put, frozen and running (`lua assert`). It blocks saving and ends by quitting to the title without saving |

`tests/tools/test_run_scenario.py` checks every file in `tools/scenarios`
without the game: known command names, comments on their own lines, readable
`expect` values, no `;` in `gui` lines, and `settings.txt` matching the
`seed_cvar` calls in `src/core/fable_2_app.h`.

## Optional: checking your own game files

You can point these tests at your own files for local checks. Never commit
these files.

```cmd
dotnet run --project tests/Fable2.Launcher.ConfigTests -c Release -- <game folder>
out\tests\runtime-unit-tests\xex-goty-compatible.exe --xex <path to default.xex>
```

Run `tests\run_native_tests.cmd` first to build the second one.

## Optional: trying the in-place upgrade by hand

The launcher's upgrade can be tried on Windows without publishing a release.
A Debug build of the launcher offers a local zip as the update when
`FABLE2_TEST_UPDATE_ZIP` points at one; Release builds don't have this.
`tools/make_upgrade_test_zip.py` makes such a zip from a release zip
downloaded from GitHub.

```cmd
rem Two launchers that differ, so the upgrade has to replace the one that is running.
dotnet publish launcher\Fable2.Launcher\Fable2.Launcher.csproj -c Debug -r win-x64 --self-contained true -p:PublishSingleFile=true -p:IncludeNativeLibrariesForSelfExtract=true -o out\tests\launcher-debug
build.cmd launcher

rem The release to start from (9.0.0, with the Debug launcher) and the one to upgrade to (9.0.1).
python tools\make_upgrade_test_zip.py Fable_2_recomp_v1.6.1_windows.zip --version 9.0.0 --replace Fable2Launcher.exe=out\tests\launcher-debug\Fable2Launcher.exe
python tools\make_upgrade_test_zip.py Fable_2_recomp_v1.6.1_windows.zip --version 9.0.1 --replace Fable2Launcher.exe=out\tests\launcher-build\Fable2Launcher.exe --drop data/scripts/recomp/stress_noop.lua
```

Unzip `out\upgrade-test\Fable_2_recomp_v9.0.0_windows.zip` somewhere, extract
your disc into it or copy a `saves` folder in, and change a setting so that
`fable2_config.toml` differs from the default. Then start its launcher with
the variable set and click **Update to 9.0.1**:

```cmd
set FABLE2_TEST_UPDATE_ZIP=%CD%\out\upgrade-test\Fable_2_recomp_v9.0.1_windows.zip
"C:\path\to\Fable 2 9.0.0\Fable2Launcher.exe"
```

What to check:

- The launcher restarts by itself, and `fable2_build.json` says 9.0.1.
- Saves, `fable2_config.toml`, `fable_2.toml` and the extracted game are
  unchanged, and the game starts and loads a save.
- `data\scripts\recomp\stress_noop.lua` is gone, and the `launcher-update`
  folder is gone a few seconds after the new launcher opened.
- With the game running, the update is refused and says `fable_2.exe` is in
  use. Nothing in the folder changes.
- With an edited `data\scripts\recomp\F5.lua`, your version ends up in
  `launcher-update-backup\9.0.0`.
- From a folder Windows protects (under `C:\Program Files`), the update is
  refused with a message about the folder, not a crash.
- Closing the window during the download cancels the update and leaves no
  `launcher-update` folder after the next start.
- Windows Defender or SmartScreen does not block the new files.

Unzip 9.0.0 again for each run: after an upgrade the folder is 9.0.1.
