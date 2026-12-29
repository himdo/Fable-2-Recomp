# Faster loading option: technical notes

**Status:** merged · **Commits:** cee7637 (#356) · **Last checked against:** dbdd03b (SDK bd4654f)

Labels: **Verified** means read in this repo or the SDK. **Reported** means someone measured it, not checked here. **Inference** means reasoned, not tested.

## Goal

The SDK has had an experimental `faster_loading` cvar since [rexglue-sdk#8](https://github.com/himdo/rexglue-sdk/pull/8) (6b93af5), off by default. Neither `fable2_config.toml` nor the launcher offered it, so only people who knew to put `faster_loading = true` in `fable_2.toml` could use it. On [#310](https://github.com/himdo/Fable-2-Recomp/pull/310) himdo said it helps in his testing and asked that experimental settings go in the launcher's red Experimental section instead of being left out. This adds `[perf] faster_loading` and a row in that section.

## What the SDK cvar does

On SDK 0.10, all in `thirdparty/rexglue-sdk/src/kernel/xboxkrnl/xboxkrnl_load_profile.cpp` (**Verified** by reading). Since 0.15 it is in `src/kernel/load_boost.cpp`, where the thread wakes as soon as the setting changes:

- A load is a stretch of heavy disk reading: `load_timer_start_mb` (20) MB in one second starts it, `load_timer_quiet_s` (5) seconds without reads ends it.
- While a load runs, the guest clock runs faster for short moments, so the game's own timed waits end sooner:
  - `idle_boost` (×16): within `idle_boost_window_s` (30) of the start of a load, while the GameThread mostly sleeps and almost nothing is read.
  - `stall_boost` (×8): while no frame has been presented for `diag_stall_ms` (250 ms), for example the guest-time timeout of about 5 s near the end of the Continue load.
  - A boost gives up after `stall_boost_max_s` (15) seconds.
- A background monitor thread checks the cvar about once a second, so the cvar can be set any time before the first load, and it is hot-reloadable.
- The cvar's own description warns that game time jumps forward a few seconds in total during a load, so anything timed in game time can briefly run fast. With the cvar on, the SDK also keeps per-read and per-sleep bookkeeping and logs `[idle-boost]` and `[stall-boost]` lines.
- **Reported** (sdk#8's description): about 4–6 s saved on a 22.5 s Continue load, measured over several runs against a control run with the boosts off.

## Design

- `[perf] faster_loading` (default `false`) sets the SDK setting `runtime.faster_loading` at startup, in `ConfigureEngine` (`src/core/fable2_engine_settings.h`). Like the other SDK settings set there, it goes in at the title layer, so `faster_loading` in `fable_2.toml`, a `REX_*` variable and `--faster_loading` on the command line still win.
- The F4 menu's save writes a setting changed there into `fable_2.toml`, which outranks `fable2_config.toml` on the next start. On SDK 0.10 every setting that differed from its default was written, so the first run with the option on would pin `faster_loading = true` there, and turning the option off in the launcher would do nothing. `faster_loading` is therefore added to `Fable2ConfigFile.SeededCvarKeys`: on every Advanced Options save the launcher removes it from `fable_2.toml`, as it already does for the seeded `[input]` cvars.
- The launcher row is in Advanced Options → Patches → Experimental (`experimental: true`), in red like `menu_layout_cache`, `native_refcount` and `native_overlapping_copy`.
- It is not in `recomplauncher.json`, like the other experimental `[perf]` keys.

## What changed

- `config/fable2_config.toml` and `kTemplate`, `Values` and `Load()` in `src/core/fable2_config.{h,cpp}`: the key and its comment.
- `src/core/fable2_engine_settings.h` (`src/core/fable_2_app.h` up to SDK 0.10): the cvar seeding.
- `launcher/Fable2.Launcher/Fable2ConfigFile.cs`: `FasterLoading`, its read and write, and `faster_loading` in `SeededCvarKeys`.
- `launcher/Fable2.Launcher/MainWindow.axaml.cs`: the Experimental row and its save.
- `locales.txt`: `Launcher_PatchFasterLoading` and `Launcher_DescriptionPatchFasterLoading` (English only).
- `tests/Fable2.Launcher.ConfigTests/Program.cs`: the key's round trip, its default, and its removal from `fable_2.toml`.

No game functions are involved, so nothing was named in the manifest.

## Verification

On a Mac:

- `python -m pytest` (830 passed, 28 skipped, 14 xfailed, the same as before the change). `tests/config/test_config_template.py` checks that the staged config and `kTemplate` agree and that every key is read in `Load()`.
- The launcher tests (`dotnet run --project tests/Fable2.Launcher.ConfigTests -c Release`).
- `tools/check_manifest_names.py` and `tools/generate_game_versions.py --check`.

## Not tested

- The C++ was not compiled: the SDK's own submodules are not checked out on the Mac, and CI does not build the game. The seeding copies the `audio_output_channels` block next to it.
- Nothing was run in the game, and the launcher row was not seen on screen.
- How much it saves on other loads (area changes, travel, loading a save from the menu), and whether anything timed in game time misbehaves right after a load.

## Follow-ups

- Measure loads with `load_timer = true` (logs `[load-timer]` lines), with the option off and on.
- If it holds up, consider turning it on by default and taking it out of the Experimental section.
