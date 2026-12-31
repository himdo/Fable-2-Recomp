# Performance history screen: technical notes

**Status:** merged; renderer column and comparison line: open PR · **Commits:** 779aa24 (#318) · **Last checked against:** 3d3e8ef

Part of the performance project (`docs/feature/performance_settings/`): Phase 1c. It reads the files the game's session log writes (`docs/feature/perf_session_log/`, Phase 1b), so it lands after that branch.

## Goal

Show players the performance sessions the game records, so they can see how a play session ran and what held it back. They can also compare two sessions, for example before and after changing a setting. Developers get a one-click export for bug reports.

Only Fable2Launcher gets this, not RecompLauncher (a decision made for the project).

## Design

### Where the sessions are

`PerfHistory.SessionsFolder(gameExeFolder)` is `<data>/perf/sessions`, where `<data>` is `RECOMPLAUNCHER_DATA` if it is set, otherwise the folder with `fable_2.exe`. This is the same rule as `src/core/fable2_data_root.h`. The game's logs are in `<data>/logs`.

### Reading a session (`launcher/Fable2.Launcher/PerfSession.cs`)

- **`session.json`** is read with System.Text.Json into `PerfSessionInfo`:
  - start and end times, `complete`;
  - the build;
  - the PC;
  - the key settings and the raw text of both TOML files;
  - the summary (`PerfSummary`, with the all-frames and gameplay `PerfStats`, the gameplay zones and `limited_by`).

  The JSON `null`s ("not enough frames") become C# `null`. A file that doesn't parse gives an entry with `Error` set: it is still listed and can be deleted.
- **A finished session** uses the game's own summary.
- **A session the game never finished** (a crash, a kill) has `"summary": null`. `PerfHistory.Summary` then works it out from `frames.csv` with `PerfMetrics.Summarize`, using the frame limit from the settings as the pacing target, as the game does. That summary is marked `FromFrames`.
- **`frames.csv`** is read by column name (`PerfFrames.Parse`), so new columns don't break it. A short or unparsable row, such as the last one of a killed game, is skipped.
- **`PerfMetrics`** is a port of `src/core/fable2_perf_metrics.h`: the stutter detector, the gameplay filter, the percentiles, the lows, the pacing target, `LimitedBy`, and `ComputeStats`. The two must give the same numbers:
  - the launcher tests run the same cases as `tests/native/test_perf_metrics.cpp`;
  - on the session from the Phase 1b test, the port reproduced every number in the game's summary (see Verification).

### The list and its actions (`launcher/Fable2.Launcher/PerfHistory.cs`)

- **`List`:** the session folders (names `yyyyMMdd-HHmmss`, optionally with `_n`), newest first. **`Newest`** reads only the newest, for the main window's card.
- **`SetPinned`:** creates or removes the `pinned` file. The game's retention never deletes a pinned session (`SessionsToDelete`).
- **`Delete`:** deletes a folder only if it is directly inside the sessions folder and has a session name; anything else throws.
- **`DiffSettings`:**
  - a setting that changed while the game ran (`settings_changed` in `session.json`) shows both values, such as `60 → 0`, here and in the settings lines. Pacing isn't worked out for a session whose frame limit changed;
  - the settings are flattened into one list of keys: `fable_2.toml`'s keys, overlaid with the values the game reported (which include defaults the file leaves out), plus `fable2_config.toml`'s keys as `section.key`;
  - comments are removed, but a `#` inside quotes is kept;
  - `"3"` and `3` count as the same value.
- **`Compare(a, sa, b, sb)`:** B against A.
  - It uses the gameplay numbers when both sessions have at least 30 s of gameplay, and every frame otherwise.
  - **Average FPS and the lows:** a change under 3% (`NoiseShare`) is "same".
  - **Stutters:** a change under 0.5 per minute is "same".
  - **Pacing:** a change under 3 percentage points is "same".
  - **Overall:** the average FPS decides. When the average is a tie, the 1% low decides.
  - **Warnings:** the same settings in both; a different PC (CPU, RAM or OS); a different game version; different renderers; under a minute of the frames compared.
  - **Different renderers** (`DifferentRenderer`) compares `build.renderer`, not the `gpu_plugin` setting: `xenos` is D3D12 on Windows and Vulkan on Linux, so the settings can match when the renderers don't. The "same settings" line, which puts any difference down to chance, is left out then. A session that doesn't name its renderer isn't counted as different.
- **`Export`:**
  - a zip with the session's files (not `pinned`) and the game log from that run. The log is the first `logs/*.log` last written after the session started (the game writes its log until it exits).
  - Text files (`.json`, `.log`, `.txt`, `.toml`) go through `Scrub`, which replaces the Windows user name and the PC name with `<user>`. Only whole words are replaced, in any case, so `C:\Users\<name>` and the JSON-escaped form both become `<user>`.
  - The zip is written to a `.tmp` file and then moved into place.
- **`SummaryMarkdown`:** a table of gameplay and all-frames numbers, plus the limit, the PC and the settings line, for pasting into an issue.
- **The overview:**
  - `Overview(sessions, loadFrames)` gives a `PerfOverviewRow` per readable session, in the order given. Only a session the game didn't finish has its `frames.csv` read, through `loadFrames`, to work out its numbers. A session with neither gets a row of dashes.
  - `OverviewCells(row, when)` gives the row's cells in `OverviewColumns` order: date (with ` *` when worked out from frames), version, renderer (`build.renderer`: D3D12 or Vulkan, a dash when the session doesn't say), game-world time, the five headline numbers (as `Headline`: gameplay, or every frame when there was none), what held it back, and `ShortSettings` (render scale, output size, frame limit).
  - `VersionText` is the `build.version` the game wrote. That is the version `tools/package_release.py` stamps into `fable2_build.json`, so a release has it and a local build shows "local build".
  - `OverviewMarkdown` makes the same cells into a Markdown table, with the number columns right-aligned and `|` escaped, plus a footnote when a row was worked out from frames.
- **`PerfHistory.Text`:** every new string with values goes through this helper. `Localization.GetText(id, "a", "b")` binds to the `GetText(id, locale, args)` overload and leaves `{0}` unfilled. The off-screen render showed that on the chart labels before the fix, and a test now covers it.

### The window (`PerfWindow.axaml`, `PerfWindow.axaml.cs`, `PerfCharts.cs`)

- **Left:** "Overview" first, then the session list, with each session's gameplay FPS, 1% low and length, or "Didn't finish" / "Can't be read", plus "pinned". Under it: Pin/Unpin, Delete (asks first, through the new `MsgBox.ConfirmAsync`) and Open folder (`Launcher.LaunchDirectoryInfoAsync`). Pin and Delete are hidden on the overview.
- **Overview:** the window opens on it (the Performance button and the card both pass no session).
  - It shows a table of every session, as `OverviewCells` gives them: a header row and a `Grid` with auto-sized columns, which scrolls sideways when the window is narrow.
  - Each row has a background `Border` (class `overview-row`) that lights up under the pointer; clicking it selects that session in the list.
  - The rows are worked out on a worker thread the first time the overview is shown after a (re)load, with "Working out the numbers…" meanwhile, and kept until the list is reloaded (after a delete).
  - **Copy table** puts `OverviewMarkdown` on the clipboard.
- **Summary:**
  - five tiles: average FPS, 1% low, 0.1% low, stutters per minute and on pace. Each shows the gameplay value large, the all-frames value small, and an explanation in its tooltip;
  - "Held back by" with advice for each limit;
  - Copy summary (the clipboard) and Export (a save dialog).
- **Frame times** (`FrameTimeChart`):
  - Each pixel column draws a stroke from its shortest to its longest frame, so a one-frame hitch stays visible in an hour-long session.
  - Front end and loading (`O`) are shaded grey; menus and photo mode (`M`, `P`) are shaded blue.
  - The axis is scaled to the 99th percentile × 1.5 (40–250 ms), with gridlines at 60/30/20/10/5 FPS. Load hitches are cut at the top instead of flattening the rest.
- **Slowest frames** (`PercentileChart`): the frame time at each "slowest x%" from 50% to 0.1%, log-spaced (60 points). It uses the gameplay frames when there are at least 300, every frame otherwise. When comparing, the other session is drawn over it in blue.
- **Compare:**
  - pick another session: the verdict, the warnings, and a table (this session, the other, the change, in green or red);
  - then the settings that differ, as `key: other → this`, showing up to 40.
- **PC and settings:** CPU, threads (performance and efficiency cores), RAM and OS, then the settings line.
- **Loading:** `frames.csv` is read on a worker thread, and at most 4 sessions' frames are cached. A load that finishes after another session was picked is dropped (a version counter).

### The main window

- **Header:** a Performance button, next to Advanced Options.
- **Last session card:** under "Effective quality", with the newest session's FPS, 1% low and stutters per minute and what held it back. If that session didn't finish, the card says so. It has its own button to open the history. The card is hidden when there are no sessions and refreshed after the history window closes.

### Strings

There are 116 new `Launcher_Perf*` keys in `locales.txt`, in English only (20 of them for the overview). A test checks that every `Launcher_Perf*` key the code uses, and every overview column, has its English line. The window and the card reuse `Launcher_Performance` and `Launcher_Cancel`. Numbers use the invariant culture (`29.5`), so the tiles, charts and the Markdown agree. Dates use the user's culture.

## What changed

- **New:**
  - `launcher/Fable2.Launcher/PerfSession.cs`, `PerfHistory.cs`, `PerfCharts.cs`;
  - `PerfWindow.axaml` and `PerfWindow.axaml.cs` in the same folder;
  - `tests/Fable2.Launcher.ConfigTests/PerfTests.cs`.
- `launcher/Fable2.Launcher/MainWindow.axaml(.cs)`: the Performance button and the last-session card.
- `launcher/Fable2.Launcher/MsgBox.cs`: `ConfirmAsync`.
- `locales.txt`: the new keys.
- `tests/Fable2.Launcher.ConfigTests/Fable2.Launcher.ConfigTests.csproj` and `Program.cs`: link the two logic files and run `PerfTests`.
- `docs/feature/perf_session_log/technical.md`: corrects the gameplay pacing of the first test session to 70% (it said 65%; the launcher's port and a separate Python check both give 69.9%).

No game code changed, so no functions were named.

## Verification

Before the change (`feature/perf-session-log` at 5c5e766):

| Suite | Result |
| --- | --- |
| `python -m pytest` | 750 passed, 1 skipped, 15 xfailed |
| Launcher ConfigTests | pass |
| `tests\run_native_tests.cmd` | 22 of 22 programs pass |

After: see Results. Also checked:

- **The port against the game.** A scratch program ran `PerfMetrics.Summarize` on `frames.csv` of the Phase 1b test session (`20261220-202508`, 4750 frames). For all frames and for gameplay, these all matched the game's `session.json`: frames, average, 1% and 0.1% lows, p99, stutters, the fence-wait mean and `limited_by`. The only exception is the gameplay pacing: the game wrote 0% because that build came before the pacing fix; the port gives 69.9%, the same as a separate Python check.
- **Off-screen rendering.** The window was rendered with Avalonia.Headless and Skia in a scratch project, on that session and an earlier unfinished one (`20261220-201857`). Checked in the images:
  - the tiles and the limit advice;
  - both charts;
  - the unfinished banner, with numbers worked out from its frames;
  - the curve overlay, the verdict, the warnings and the compare table;
  - the main window's card and button.

  This is how the unfilled `{0}` chart labels were found, and why the frame chart's axis was moved from the 99.9th to the 99th percentile.
- **Release build:** `dotnet build launcher/Fable2.Launcher -c Release` gives no warnings in the new files.
- **By hand (later):** the session view was opened in the real launcher on the dev PC (GTX 1080 Ti) with three real sessions, two of them unfinished, built together with `feature/recommended-settings`. The tiles, both charts and the unfinished banner looked right.
- **The overview (added later):**
  - It was rendered off-screen on copies of those three sessions, at the default width (1120, where the table scrolls sideways) and at 1700.
  - Its numbers match the session views in the by-hand screenshots: 40.9 / 5.3 / 17.1 / 15%, 29.5 / 25.0 / 0.0 / 0%, and 30.0 / 25.1 / 0.0 / 63%.
  - A simulated click on the second row opened that session, and picking Overview again brought the table back.
  - The copied Markdown table was checked by eye.
- **The renderer column and comparison line (added later):**
  - The window was rendered off-screen at 1120 and 1700 wide, on copies of four real D3D12 sessions, one of them edited to say Vulkan. The column showed both names, and the comparison said "They used different renderers: D3D12 → Vulkan."
  - Before and after: `python -m pytest` 893 passed, 3 skipped, 9 xfailed; Launcher ConfigTests pass. After: `tests\run_native_tests.cmd` passes, all 38 programs (not run before the change; no native code changed).

## Results

| Suite | Result |
| --- | --- |
| `python -m pytest` | 750 passed, 1 skipped, 15 xfailed (unchanged) |
| Launcher ConfigTests | pass, including the new "Performance session history passed." |
| `tests\run_native_tests.cmd` | 22 of 22 programs pass (unchanged; no native code changed) |

## Not tested

- **A session really played on Vulkan.** Every real session so far is D3D12; the Vulkan name comes from the tests and an edited copy.
- **Clicking through the real launcher window.** Apart from opening sessions by hand (see Verification), the checks were the off-screen render, which calls the same code, and the tests. Pin, Delete, Open folder, Copy summary and Export were not clicked by hand. Export's zip and scrubbing are covered by the tests.
- **Linux.** It should build the same: no Windows-only API, a monospace font list with Linux fallbacks, and `LaunchDirectoryInfoAsync` for Open folder. It hasn't been built or run there.
- **Long sessions.** An hour at 30 FPS is about 108,000 rows, or about 10 MB of `frames.csv`. It is read off the UI thread, but the time it takes hasn't been measured. The overview reads `frames.csv` of every unfinished session, so many long crashed sessions would make "Working out the numbers…" stay up longer.
- **The overview with a release version.** Every real session so far is from a local build, so the version column has only shown "local build"; a version string is covered by the tests only.
- **The overview, clicked by hand.** Its row click and Copy table were checked off-screen only.
- **Translations:** English only.

## Follow-ups

- **"Keep the launcher open while playing"**, which would open the report when the game exits. The plan had this as optional; it is left out here to keep the PR small.
- **Presets (Phase 2)** can use `PerfHistory` for suggestions ("your last sessions averaged …").
- **An existing bug, not this PR's:** `MainWindow.LaunchGame` calls `Localization.GetText("Launcher_PreloadingGameData", "<done>", "<total>")`, which binds to the locale overload. The first value is then taken as the locale, so the preloading progress text probably shows `{1}` unfilled.
