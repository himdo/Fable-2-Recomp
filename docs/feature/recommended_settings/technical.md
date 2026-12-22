# Recommended settings: technical notes

**Status:** no commit yet (branch `feature/recommended-settings`, stacked on `feature/hardware-probe`) · **Commits:** — · **Last checked against:** 86c7d0b

Phase 2b of the performance project (`docs/feature/performance_settings/`, on branch `feature/performance-research`). It replaces Quick presets with presets picked for the machine, using the hardware probe (`docs/feature/hardware_probe/`).

**The preset values and GPU tiers are placeholders.** There is no tester data yet: the Phase 0 comparison has no results, only reports that 1.7 felt about the same. They are set from the measured gains in the Phase 0 settings inventory and should be retuned once the tracker (Phase 1) and the protocol bring numbers.

## Goal

- Offer Low, Medium, High and Ultra, plus Steam Deck on a Deck, in place of Original, Balanced, Enhanced and Ultra.
- Mark the one recommended for this PC and say why.
- Fill in what depends on the machine:
  - output size and FPS cap from the display;
  - P-cores on a hybrid CPU under Windows 10;
  - preload on a hard disk.
- Before applying, show exactly what changes and how much each change matters. Keep the player's own settings so one click puts them back.
- Ask once on first launch. Never overwrite silently.
- Show "Custom" as soon as a preset-controlled setting is edited.

## Design

### Files

| File | What |
| --- | --- |
| `launcher/Fable2.Launcher/presets.json` | The data: presets, GPU tiers, VRAM tiers, rules. Embedded in the launcher (`EmbeddedResource`, logical name `presets.json`) |
| `launcher/Fable2.Launcher/RecommendedSettings.cs` | `RecommendedSettings`: `Keys`, `Parse` (with every check), `Load`, `Recommend`, `Diff`, `Match`. `PresetState`: the first-launch flag and the Revert snapshot. Platform-neutral, no UI |
| `MainWindow.axaml(.cs)` | The panel that replaces Quick presets; `ApplyPresetAsync`, `RevertPresetClicked`, `AskFirstLaunchAsync`; the Advanced page's new Prefer performance cores checkbox |
| `MsgBox.cs` | `ConfirmAsync`, the same code as on `feature/perf-history-screen` so the two branches merge cleanly |
| `Fable2ConfigFile.cs` | `PreferPerformanceCores` (`[perf] prefer_performance_cores`) read and written |
| `HardwareProbe*.cs` | `HardwareReport.WindowsBuild`, for the Windows 10 rule |

### Which keys a preset may set (`RecommendedSettings.Keys`)

| Key | File | Values | Impact label |
| --- | --- | --- | --- |
| `output_resolution` | `fable_2.toml` (`window_width`/`height` through `GraphicsSettings`) | 720p, 1080p, 1440p, 4k | large GPU |
| `resolution_scale` | `fable_2.toml` | 1–4 | large GPU |
| `anisotropic_override` | `fable_2.toml` | -1, 1–5 | small GPU |
| `swap_post_effect` | `fable_2.toml` | none, fxaa, fxaa_extreme | small GPU |
| `frame_limit` | `fable_2.toml` | `GraphicsOptions.FrameLimits` | smoothness |
| `disable_msaa` | `fable2_config.toml` `[patches]` | true/false | large GPU |
| `prefer_performance_cores` | `fable2_config.toml` `[perf]` | true/false | processor |
| `preload_game_data` | `fable2_config.toml` `[perf]` | true/false | loading |

Display mode, VSync, the host FPS limit and the renderer stay the player's choice. Correctness fixes (texture morphing, `gpu_frame_sync`, the D3D12-only CPU paths), unstable options (`high_tick_rate`), save, content and input settings are never in a preset; this follows the "Preset role" column of the Phase 0 inventory. `rt_pipeline_prewarm` and `frame_limit_vblank_sync` are left out until they are measured on the 1.7 SDK: their branches were only compile-checked.

### presets.json

- **`presets`:** `id`, `tier` (for Low to Ultra), `onlySteamDeck`, `nameKey`, `descriptionKey` and `settings` (keys from the table above, values as strings).
- **`gpuTiers`:** tried in order. Each has a `preset`, a hex PCI `vendor` and a `match` regex (case-insensitive) on the GPU name. The first match decides.
- **`vramTiers`:** used when no GPU tier matches a dedicated card. The first entry whose `minGb` the card has decides, allowing 10% for rounding.
- **`unknownGpuPreset`:** used when no GPU is found.
- **`rules`:** tried in order. Each has `when` (conditions, all must hold) and a `reasonKey`, plus one or more actions:
  - `fill`: computed values. `outputFromDisplay` picks the largest 720p/1080p/1440p/4k output that fits the display. `frameLimitFromRefresh` gives 60, or 30 below 59 Hz, and never Unlimited.
  - `set`: fixed values.
  - `maxPreset`: a tier cap.
  - `recommend`: a preset to pick.
  - The conditions are `gameGpu`, `steamDeck`, `hybridCpu`, `windowsBefore11` (build < 22000), `gameDrive`, `minMemoryGb` (with the same 10% allowance) and `os`.

**Fills and sets only fill keys the preset leaves out.** A preset's own value wins, which is how the Steam Deck preset keeps its 30 FPS cap. The fills apply to every preset, because they describe the machine rather than the quality level.

**Checks (`Parse`):** a problem in any of the following makes the file unusable:

- any key or value outside `Keys`;
- an unknown preset or a non-tier preset where a tier is needed;
- a bad regex or vendor;
- an unknown condition or a bad condition value;
- an unknown fill;
- a rule that does nothing;
- a name or reason that is not a `Launcher_*` key;
- a version other than 1.

**Override:** a `presets.json` next to the launcher replaces the built-in one when it passes the checks. Otherwise the built-in one is used, and the panel names the first problem. Testers can tune values this way without a build.

### The placeholder values

| Preset | Render scale | Anisotropic | Post AA | Disable MSAA | Other |
| --- | --- | --- | --- | --- | --- |
| Low | 1 | 8× | none | on | |
| Medium | 2 | 16× | none | on | |
| High | 2 | 16× | none | off | |
| Ultra | 3 | 16× | none | off | |
| Steam Deck | 1 | 8× | none | on | 720p output, 30 FPS |

The GPU tiers are listed by name in `presets.json`. Roughly:

- **Ultra:** RTX 4070 and up, RX 7900, RX 9070.
- **High:** RTX 2070/2080, RTX 3060 and up, RTX 4060, RX 6700 and up, Arc A770/B580.
- **Medium:** GTX 1070/1080, GTX 1660 Ti/Super, RTX 2060/3050, RX 5600/5700/6600, other Arc A cards.
- **Low:** older GeForce and MX.
- Otherwise by video memory: 12 GB is High, 8 GB Medium, less Low.

**The reasoning:**

- In a recomp the CPU work does not change with these settings, so the GPU decides the tier.
- Render scale is the biggest GPU cost.
- Disable MSAA measured +14.5% (Phase 0).
- Anisotropic filtering is cheap.
- Post AA blurs, so it stays off.
- Scale 4 is left to manual choice.

### Applying (`ApplyPresetAsync`)

1. Read the current values: the main page's controls and the saved `fable2_config.toml`.
2. Work out `Diff` against the preset's resolved settings. With no changes, the status line says so.
3. Show the confirm dialog: one line per change with old value, new value and impact label, plus a note that Revert puts the old settings back. On first launch, the reasons are listed first.
4. Snapshot `fable_2.toml`, `launcher-settings.toml` and `fable2_config.toml` as `*.preset.bak`, unless the current settings are already a preset and a snapshot exists. Going from Low to High therefore still reverts to the player's own settings.
5. Write the `fable2_config.toml` keys (`Fable2ConfigFile.Write`, comments kept). Set the main page's controls, then `SaveConfiguration()`.

`PresetState.Revert` copies the snapshots back byte for byte and removes any settings file that did not exist when the snapshot was taken. It then deletes the snapshots, and the launcher reloads. Root `*.toml` and `*.bak` files are the player's own to the in-place upgrader (`UpgradePaths.IsUserOwned`), so neither the state file nor the snapshots are touched by an update.

### First launch (`AskFirstLaunchAsync`)

The question runs after the window opens, once both the update check and the hardware probe have finished. It is asked only when:

- `fable_2.exe` is present;
- no update is showing;
- `launcher-presets.toml` does not say `prompted = true`;
- the current settings are not already the recommended preset.

The flag is written before the question, so closing the dialog, or a crash, counts as an answer and the question never repeats. A folder the launcher cannot write is never asked about.

The plan's three answers (Apply / Customize / Keep) became two: Use recommended and Keep my settings. Customizing is applying and then editing, with Revert available.

### Custom

`RecommendedSettings.Match` returns the preset whose resolved settings the current values equal, trying the recommended one first. `RefreshSummary` re-renders the panel on every main-page change, so editing a preset-controlled control turns the line to "Your settings: Custom". Saving the Advanced page re-renders it too.

## What changed

- New:
  - `launcher/Fable2.Launcher/presets.json`;
  - `launcher/Fable2.Launcher/RecommendedSettings.cs`;
  - `tests/Fable2.Launcher.ConfigTests/RecommendedSettingsTests.cs`.
- `Fable2.Launcher.csproj` embeds `presets.json`, and the test project embeds the same file and links `RecommendedSettings.cs`.
- `MainWindow.axaml`:
  - the Quick presets panel becomes Recommended settings;
  - styles for `Button.preset.recommended` and `.current`;
  - the Prefer performance cores checkbox in Advanced → Performance.
- `MainWindow.axaml.cs`: the old `PresetClicked` and the hard-coded presets are removed, replaced by the section described above.
- `MsgBox.cs`: `ConfirmAsync`.
- `Fable2ConfigFile.cs`: `PreferPerformanceCores`.
- `HardwareProbe.cs` / `.Windows.cs`: `WindowsBuild`.
- `locales.txt`:
  - 55 new keys, English only;
  - the 10 Quick-preset keys removed (`Launcher_QuickPresets`, `Launcher_Preset{Original,Balanced,Enhanced,Ultra}`, `Launcher_PresetDescription{Default,Original,Balanced,Enhanced,Ultra}`).
- `recomplauncher.json` is unchanged: RecompLauncher's screens are out of scope, and no new game setting was added.
- Functions named in the manifest: none, since no game code is touched.

## Verification

- **Baseline** (from the hardware-probe branch, same master): launcher tests all pass; pytest 750 passed, 1 skipped, 15 xfailed; native tests all pass.
- **After the change:**
  - Launcher tests all pass, including `RecommendedSettingsTests`, which covers:
    - the shipped `presets.json` passing every check;
    - every key's values equalling its control's `ComboBoxItem` tags in `MainWindow.axaml` (or `GraphicsOptions.FrameLimits`), with `GraphicsSettings.Create` accepting every combination;
    - a `prefer_performance_cores` round trip;
    - every `Launcher_*` key used having an English line, and the removed keys being gone;
    - picks for a GTX 1080 Ti, RTX 4090/3060, GTX 1650, RX 7900 XTX, unknown cards by VRAM, no GPU, a 780M, a hybrid laptop set to power saving, a Steam Deck, hybrid CPUs on Windows 10 and 11, HDD with 16/8 GB and Linux's 15.5 GB, and 50 Hz, 144 Hz and 4K displays;
    - `Diff` order and values, and `Match`/Custom;
    - ten broken `presets.json` variants, each refused with the right message;
    - snapshot and revert byte for byte, including a file that did not exist before;
    - the override file, valid and broken.
  - pytest and native tests unchanged.
- **The real launcher window driven off-screen** (Avalonia.Headless with a desktop lifetime) in a scratch folder with a dummy `fable_2.exe` and the staged `fable2_config.toml`, on the dev PC (GTX 1080 Ti, 3440×1440 at 60 Hz):
  - The first-launch question appeared with the three reasons and three changes: output 1920×1080 → 2560×1440, FPS Unlimited → 60, Disable MSAA off → on.
  - Use recommended wrote `fable_2.toml` and `disable_msaa = true` and took the snapshot. The panel then showed Medium as recommended and current, with Revert.
  - Revert restored `fable2_config.toml` byte for byte, removed the `fable_2.toml` that had not existed, and cleared the snapshots.
- `dotnet build -r linux-x64` of the launcher succeeds.

## Not tested

- Any FPS effect: the preset values are placeholders without measurements.
- Clicking through by hand in the real launcher; the dialog flow was driven programmatically.
- Linux, the Steam Deck and a hybrid CPU on Windows 10. Only the rules are tested, on sample reports.
- The game reading the new `prefer_performance_cores` line written by the launcher. The game already reads this key, so only the launcher side is new.

## Follow-ups

- Retune `presets.json` (values and tiers) from the tracker's sessions and the Phase 0 protocol. Record the numbers in `docs/feature/performance_settings/technical.md`.
- Decide on the launcher defaults (`resolution_scale = 2`, `frame_limit = 0`). The first-launch question now fixes them for new installs that accept it, so they were left alone here.
- Measure `rt_pipeline_prewarm` and `frame_limit_vblank_sync` on 1.7, and add them to presets if they hold up.
- Translations for the new keys.
- Phase 2+ ideas from the plan: suggestions from session history, an opt-in results report, and `presets.json` updates from releases (the override file is the first step).
