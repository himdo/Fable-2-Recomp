# Renderer selector: technical notes

**Status:** merged · **Commits:** 5162170 (#291) · **Last checked against:** c8e993b

## Goal

A dropdown next to the launcher's Play / Save settings buttons that picks the
game's renderer, persisted, on both Windows and Linux (Windows: D3D12 +
Vulkan, D3D12 default; Linux: Vulkan only).

## Design

No game-side code changed. The game already chooses its backend from the
ReXGlue SDK's `gpu_plugin` cvar (`REXCVAR_DEFINE_STRING(gpu_plugin, "", "GPU", ...)`
in the SDK's `src/ui/rex_app.cpp`), which the SDK loads from `fable_2.toml` at
startup and persists itself. `Fable2App::OnPreSetup` (src/core/fable_2_app.h)
maps the value: `xenos-vulkan` loads the dual-backend plugin with its Vulkan
backend forced; anything else goes through `LoadGpuPlugin("xenos", "any")` —
D3D12 on Windows, and on Linux the `xenos` plugin is Vulkan-only (the Linux SDK
build forces D3D12 off). The launcher therefore only has to write the cvar,
which is exactly what its existing managed-keys path does for the other
graphics settings.

- `launcher/Fable2.Launcher/Constants/GraphicsOptions.cs`: `RendererOption` +
  `Renderers` (Windows: `xenos` = "D3D12", `xenos-vulkan` = "Vulkan"; Linux:
  `xenos` = "Vulkan", there being no separate Vulkan plugin file there) and
  `DefaultRenderer = "xenos"`.
- `launcher/Fable2.Launcher/GraphicsSettings.cs`: `ManagedKeys` gains
  `gpu_plugin`, so `SaveConfiguration()` persists it to `fable_2.toml` and
  `launcher-settings.toml` and `ReadLauncherValues()` reloads it like every
  other managed graphics key.
- `launcher/Fable2.Launcher/MainWindow.axaml` / `.axaml.cs`: a labelled
  `RendererCombo` in the footer, left of Save settings. Items are built per OS
  in `SetDefaults()` (the same pattern as the FPS-limit combos), the saved
  value is restored in `LoadConfiguration()` — a value this OS does not offer
  (e.g. a `xenos-vulkan` in a config shared with Linux) falls back to the
  default instead of leaving the combo empty — and `CollectSettings()` writes
  the combo's tag verbatim (the cvar takes no formatting).
- `locales.txt`: `Launcher_Renderer` and `Launcher_TooltipRenderer`. The item
  labels "D3D12"/"Vulkan" are proper nouns and stay English literals.
- `src/core/fable_2_app.h`: only the comments — both plugin files are the same
  dual-backend build now (see the d3d12+Vulkan packaging change), and the
  cvar, not just `--gpu_plugin`, drives the choice.

## Verification

- `dotnet run --project tests/Fable2.Launcher.ConfigTests -c Release`: new
  assertions for the managed key, the per-OS option lists and the cvar
  roundtrip.
- Game run with `gpu_plugin = "xenos-vulkan"` written into the build folder's
  `fable_2.toml` (no command line): the log shows the Vulkan backend, proving
  the config path works without `--gpu_plugin`.
- Launcher UI checked on Windows (dropdown present, defaults to D3D12, save
  writes the cvar). Not checked: the Linux launcher build's combo rendering —
  the Linux machine was not available for this change.
