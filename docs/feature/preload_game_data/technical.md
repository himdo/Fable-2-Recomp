# Preload game data: technical notes

**Status:** merged · **Commits:** 190f47f (#261) · **Last checked against:** 50778ec

## Goal

With the game on a USB disk, zone loads and streaming showed up as hitches, and the first visit to an area was slower than later ones. Reading all of `data\` once makes Windows keep it in the standby list (file cache), so later reads by the game are memory copies. The goal was to do that read from the launcher and the game instead of a separate script.

## Design

- **Launcher** (`GameDataPreloader`, called from `MainWindow.LaunchGame`): when `[perf] preload_game_data` is true in the saved `fable2_config.toml`, Play reads every file under `data\` plus `default.xex` on a worker task, 8 MB at a time with `FileOptions.SequentialScan`, showing the progress in the status bar, and then starts the game. Files that can't be read are skipped. The Play and Extract buttons are disabled while it runs.
- **Game** (`fable2::StartDataPreload`, `src/core/fable2_data_preload.h`): when the setting is true, `Fable2App::OnPreSetup` starts one detached thread that reads every file under `<game data root>/data` once. On Windows it runs in `THREAD_MODE_BACKGROUND_BEGIN`, so its I/O and CPU priority are very low and the game's own reads go first. It logs one line when done. When the launcher already preloaded, this pass reads from the cache and takes a few seconds of a background thread.
- Plain sequential reads, no `VirtualLock` or memory mapping: Windows decides what stays cached, so the option can't starve the game or other programs of memory.

## What changed

- `config/fable2_config.toml`, `src/core/fable2_config.cpp` (template and reader), `src/core/fable2_config.h`: `[perf] preload_game_data`, default false.
- `src/core/fable2_data_preload.h` (new) and the call in `src/core/fable_2_app.h`.
- `launcher/Fable2.Launcher/GameDataPreloader.cs` (new); `Fable2ConfigFile.cs` (read and write the key); `MainWindow.xaml` and `MainWindow.xaml.cs` (checkbox in Advanced > Performance, preload before Play).
- `tests/Fable2.Launcher.ConfigTests/Program.cs`: the key in the advanced options roundtrip.
- No game functions are called, hooked or overridden, so no manifest names.

## Verification

- Python tests (`python -m pytest`): 538 passed, 1 skipped, 15 xfailed before and after.
- Launcher tests (`dotnet run --project tests/Fable2.Launcher.ConfigTests -c Release`): pass before and after, with the new roundtrip check. The launcher builds without warnings.
- `tools/check_manifest_names.py --base upstream/master`: OK. `tools/generate_game_versions.py --check`: OK.
- In game (Reported by the tester): Windows 10 Pro, i5-13600K, GeForce GTX 1650, 32 GB RAM, game data on a USB disk (JMicron bridge), 1920x1080 at 60 Hz. The same preload, first as a PowerShell script and then in the launcher, made the game noticeably smoother than starting it without; the tester noticed the difference when one start skipped the preload. The launcher found 444 files (about 6.6 GB).

## Not tested

- This branch in a Release build on the current master: the code was written and played on the 1.6.1 base; only the tests above were run here.
- The in-game background pass on its own (the tester always started through the launcher or the script).
- Hard disks and SSDs; machines with 8 or 16 GB of RAM.
- Linux (the game-side code is portable C++; the background priority is Windows-only).
