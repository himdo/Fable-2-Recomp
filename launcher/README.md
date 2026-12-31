# Fable 2 Launcher

A .NET 8 Avalonia settings launcher for **both** platforms: the Windows
launcher and the Linux port were combined into this one UI. It reads and
writes the same files as the game (`fable2_config.toml`, `fable_2.toml`),
extracts game discs, manages language packs, checks for updates and starts
the game.

## Build

| Command | What |
| --- | --- |
| `build.cmd launcher` | Windows: self-contained `Fable2Launcher.exe` in `out\tests\launcher-build` |
| `build.cmd launcher-dev` | Windows: framework-dependent build (needs the .NET 8 runtime) |
| `./build.sh launcher` | Linux: self-contained `Fable2Launcher` in `out/tests/launcher-build` |
| `./build.sh launcher-dev` | Linux: framework-dependent build |

Both publish into the same output folder and produce a double-clickable
executable. Move it next to the game build (`fable_2.exe` / `fable_2`) and it
manages that folder: like before, the game location defaults to the
executable's own directory.

The project cross-builds: `net8.0-windows10.0.19041.0` with
`EnableWindowsTargeting`, so the Linux build compiles the same sources.
`ConnectedGamepads` uses `Windows.Gaming.Input` only under `WINDOWS_GAMING`
(a win-* RID, or a build on Windows), which keeps the Linux build free of the
WinRT runtime.

## Layout

- `Program.cs`, `App.axaml(.cs)`, `MainWindow.axaml(.cs)`, `MsgBox.cs` — the
  Avalonia UI. `MsgBox` replaces WPF's `MessageBox.Show`.
- `PrepareStep.cs` — the one argument that skips the UI: RecompLauncher runs
  `Fable2Launcher.exe --prepare --game=<copy> --out=<folder>` as a windowless
  setup step, and `Program.Main` runs that and exits before Avalonia starts
  (`recomplauncher.json`, issue #244). It copies the game's files out of the
  player's disc image with `DiscExtraction`, the same code the **Extract from
  ISO** button uses.

  To try it and still get the window, add `--then-launch`:

  ```
  out\tests\launcher-build\Fable2Launcher.exe --prepare --game "<your copy>" --out "<folder>" --then-launch
  ```

  The step prints its progress to the console and then opens the launcher, so
  both the step and the folder it prepared can be looked at. RecompLauncher
  never sends that argument, so its runs stay windowless.
- `PerfWindow.axaml(.cs)` with `PerfHistory.cs`, `PerfSession.cs` and
  `PerfCharts.cs` — the Performance window, which reads the session folders the
  game writes under `perf/sessions/` (`docs/feature/perf_history_screen/`).
- `HardwareProbe.cs` (with `HardwareProbe.Windows.cs` and
  `HardwareProbe.Linux.cs`), `RecommendedSettings.cs` and `presets.json` — the
  "Your PC" panel and the Recommended settings picked for the machine
  (`docs/feature/hardware_probe/`, `docs/feature/recommended_settings/`).
- The Advanced Options → Patches tab ends with an **Experimental** section in
  red: settings that are off by default and still being tried out (`[perf]`
  `menu_layout_cache`, `native_refcount`, `native_overlapping_copy`,
  `native_string_dispatch`, `native_constant_packets`, `native_pose_pack`,
  `native_matrix`, `native_collision_filter`, `faster_loading`, and `[patches] smooth_light_flicker`). A new
  experimental setting goes there (`AddPatchRow(..., experimental: true)` in
  `MainWindow.axaml.cs`) rather than being left out of the launcher.
- The platform-neutral logic (config files, release upgrade, update checker,
  disc extraction, game compatibility, launch plan, localization) lives in
  this same directory and is consumed directly by
  `tests/Fable2.Launcher.ConfigTests` — keep it free of Avalonia and WPF
  references.
- `Texts/Localization.cs` reads `locales.txt` (copied next to the exe);
  every launcher string is a `Launcher_*` key there.
- `assets` and the app icon live in the repo root (`../../assets`).

## History

The Windows UI was WPF until the Linux port proved the Avalonia shell; the
two were combined into this single project (see
`docs/feature/linux-launcher/`). The WPF `MainWindow.xaml`/`App.xaml` are
gone; the Avalonia `MainWindow.axaml` keeps the same control names and
handler names, and its theme keeps the WPF palette and the dropdown contrast
styles the tests assert.