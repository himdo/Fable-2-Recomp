# Prefer performance cores: technical notes

**Status:** merged · **Commits:** 431d23c (#260) · **Last checked against:** 0c0593a

## Goal

On a hybrid Intel CPU under Windows 10 (no Thread Director), the game's busiest threads were sometimes scheduled on an efficiency core. The goal was an opt-in way to keep the process on the performance cores.

## Design

- `GetSystemCpuSetInformation` lists the logical processors with their `EfficiencyClass`. On hybrid Intel CPUs the performance cores have the highest class (1) and the efficiency cores the lowest (0).
- If processor group 0 has more than one class, the process affinity is set to the logical processors of the highest class (intersected with the current process mask, so a mask set by `start /affinity` or a tool is respected). Otherwise nothing changes.
- It runs at the start of `Fable2App::OnPreSetup`, after the config is loaded (`OnPostInitLogging`) and before the runtime creates its threads, so every thread inherits the mask. A process affinity mask also applies to threads created later.
- Only group 0 is considered: an affinity mask covers one processor group, and the process starts in group 0. Machines with more than 64 logical processors are not hybrid desktop CPUs today.
- Non-Windows builds get an empty function.

## What changed

- `config/fable2_config.toml`, `src/core/fable2_config.cpp` (template and reader), `src/core/fable2_config.h`: `[perf] prefer_performance_cores`, default false.
- `src/core/fable2_cpu_affinity.h` (new): `fable2::ApplyPerformanceCoreAffinity()`.
- `src/core/fable_2_app.h`: the call in `OnPreSetup`.
- No game functions are called, hooked or overridden, so no manifest names.
- Not added to the launcher, like `idle_yield_sleep_us`.

## Verification

- Python tests (`python -m pytest`): 538 passed, 1 skipped, 15 xfailed before and after. The config template, reader and staged config agree.
- Launcher tests (`dotnet run --project tests/Fable2.Launcher.ConfigTests -c Release`): pass before and after.
- `tools/check_manifest_names.py --base upstream/master`: OK (no manifest changes). `tools/generate_game_versions.py --check`: OK.
- In game (Reported by the tester): Windows 10 Pro, i5-13600K (6 P-cores with Hyper-Threading = logical processors 0-11, 8 E-cores = 12-19), GeForce GTX 1650, 32 GB RAM, game data on a USB disk, 1920x1080 at 60 Hz. The log showed `mask FFF` (logical processors 0-11). The tester found the title screen animation smoother with it (the one-off pause before the "Press A" prompt stayed, and has other causes). Bowerstone held 60 FPS, but that build also had frame pacing and GPU changes, so the gain of this setting alone wasn't measured. The same effect was first seen by starting the game with `start /affinity FFF`, which this setting replaces.

## Not tested

- This branch in a Release build on the current master: the code was built and played on the 1.6.1 base, and only the config tests were run here.
- Windows 11, AMD CPUs, and CPUs with more than one processor group.
- The effect of this setting alone: it was measured together with other changes.
