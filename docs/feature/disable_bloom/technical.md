# Disable Bloom: technical notes

**Status:** open PR · **Commits:** — · **Last checked against:** 1940984

## Goal

Issue #295 asks for a switch in the launcher's Advanced Options that turns the game's bloom off.

## Design

- **Verified** (generated code): the game keeps its colour grading, fog and light effects in themes. `Theme_Update_8218EB30` (r3 = the theme manager) blends the active themes on every world update. All its paths end at 0x8218ECAC, where `Theme_WriteBlended_82197B50` writes the result to the output theme, `*(manager + 12)`.
- Parameter `i` of a theme is the float at `+16 + 16 * i`. Slot 35 is the bloom strength and slot 34 the bloom threshold (`ThemeSlot` in `src/input/photo_mode_state.h`). Photo mode's Bloom slider already scales slot 35 in the same output.
- The mid-asm hook `fable2_hook_disable_bloom` runs at 0x8218ECB8, right after that call and before the epilogue restores r29 (the manager). With `[patches] disable_bloom` on, it sets slot 35 of the output to 0.
- Only the output changes. The game rebuilds it on every update, so the source themes, theme blends and saves aren't touched.
- Photo mode multiplies the value it finds, so with the option on its Bloom slider stays at 0. This also holds when photo mode rebuilds the theme for another time of day, because it calls the same function.
- The hook logs `[bloom] off (the game's strength here is ...)` once.

## What changed

- `fable_2_manifest.toml`: the hook, and one new name: `82197B50  Theme_WriteBlended_82197B50  (was sub_82197B50)`.
- `src/core/fable2_hooks.cpp`: the hook body.
- The setting: `config/fable2_config.toml`, `src/core/fable2_config.{h,cpp}`, `launcher/Fable2.Launcher/Fable2ConfigFile.cs`, `launcher/Fable2.Launcher/MainWindow.axaml.cs`, `recomplauncher.json`, `locales.txt` (English, and machine-translated Brazilian Portuguese).
- `tests/Fable2.Launcher.ConfigTests/Program.cs`: the setting survives a write and a read.

## Verification

- Before and after the change: the Python tests (982 passed, 3 skipped before; 984 passed, 1 skipped after, with the SDK checked out and built; 9 xfailed both times), the launcher tests, the version check and the manifest naming check all pass. The native tests pass with the change; they weren't run before it.
- Release build on Windows, checked in the game on D3D12 (save in a pub, resolution scale 2):
  - Option off: the output theme's bloom strength reads 1.3, the game's own value.
  - Option on: it reads 0, and the log shows the `[bloom]` line.
  - With the world frozen by photo mode and only slot 35 changed from the console: at 1.3 the fireplace glows, at 0 the glow is gone and the flames are sharp, and at 10 the fire and lamps are large white blobs. So slot 35 is the bloom, and 0 removes it.

No scenario was added: the option is read at start-up and the theme's address differs per session, which a scenario file can't follow.

## Not tested

- Vulkan and Linux (the hook doesn't depend on the renderer).
- Outdoor areas, cutscenes and spells in play.
- The launcher's checkbox by hand; its read and write are covered by the launcher tests.
- Any effect on performance. The game still runs its bloom passes, so don't expect a gain.
