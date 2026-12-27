# The Linux launcher: technical

**Status:** branch fix/linux-keyboard-controls (launcher commits), not merged · **Last checked against:** d67618c

> **Update — combined into one launcher.** The two frontends were merged:
> the WPF UI was retired and `launcher/Fable2.Launcher` is now a single
> Avalonia project for Windows and Linux (`net8.0-windows10.0.19041.0` with
> `EnableWindowsTargeting`; `build.cmd launcher` and `./build.sh launcher`
> publish it). What the rest of this document describes as "the Avalonia
> port, WPF stays the Windows UI" is now the one UI. The WPF-only gaps were
> closed first:
>
> - **Gamepad dropdown relabelling**: Avalonia 11.3 *does* have
>   `ComboBox.DropDownOpened`/`DropDownClosed` (capital "Down" — an earlier
>   search missed it), so `GamepadComboDropDownOpened` ports over unchanged.
> - **Free-text controller shortcut**: Avalonia has no editable ComboBox, so
>   the WPF editable combo becomes a free-text `TextBox` plus a picker
>   `ComboBox` of the known shortcuts; picking fills the box, the box keeps
>   typed or hand-edited values, and a custom value is added to the picker's
>   list (the same path WPF used for unknown keys).
> - **`Windows.Gaming.Input`**: the `-windows` TFM defines `WINDOWS` for
>   every RID, which made the Linux build load the WinRT API-set DLLs at run
>   time. `ConnectedGamepads` now gates on `WINDOWS_GAMING`, defined only for
>   a win-* RID or a build on Windows.
> - The ConfigTests theme assertion reads `App.axaml` (Selector-based styles)
>   instead of the WPF `App.xaml` (TargetType styles).

## Goal

The settings launcher (`launcher/Fable2.Launcher`, .NET 8 WPF) was Windows
exclusive. Linux had no launcher at all: extraction and settings were done by
hand (`Linux.md`). The ask: the launcher works on Linux, built by
`build.sh launcher` following the same logic as `build.cmd launcher`, and
published as a double-clickable executable that is moved next to the
`fable_2` build by hand or by a package command — the same arrangement as
Windows.

## Design

**Avalonia, second UI over the shared logic.** The launcher was already
half-portable: twelve of its files are platform-neutral and consumed by
`tests/Fable2.Launcher.ConfigTests` through `Compile Include` links. Only
`App.xaml(.cs)` and `MainWindow.xaml(.cs)` (~2,950 lines) were WPF. The new
project `launcher/Fable2.Launcher.Avalonia` links the same logic files and
ports the UI to Avalonia 11:

- `MainWindow.axaml` / `MainWindow.axaml.cs`: a control-for-control port of
  the WPF window (graphics settings, presets, game location, ISO extraction
  with the overlay and the unrecognized-XEX prompt, Advanced Options with
  co-op, the three keybind editors, mouse, patches, performance, audio,
  photo mode, the update overlay, the locale selector and the PT-BR menu).
  The structure and handler names follow the WPF version so the two stay
  diffable.
- WPF → Avalonia translations (listed at the top of `MainWindow.axaml.cs`):
  `MessageBox.Show` → `MsgBox.Show` (a small modal, `MsgBox.cs`);
  `OpenFileDialog`/`OpenFolderDialog` → `StorageProvider` pickers (async);
  `Dispatcher.BeginInvoke/Invoke` → `Dispatcher.UIThread.Post/Invoke`;
  `PreviewKeyDown` → a tunneling `KeyDown` handler; `Border.MouseDown` +
  `e.ChangedButton` → `PointerPressed` + `PointerUpdateKind`; the
  `OnClosing` override → the `Closing` event; `Visibility.Collapsed` →
  `IsVisible = false`.
- Avalonia differences with no one-to-one equivalent:
  - **Keyed styles → classes.** Avalonia's XAML here does not apply a keyed
    `Style` through `Styles="{StaticResource ...}"`, and `BasedOn` does not
    survive compilation, so the WPF `PrimaryButton`/`SecondaryButton`/
    `PresetButton` styles and the window's `SectionTitle`/`FieldLabel`/`Panel`
    styles became class selectors (`Button.primary`, `Button.secondary`,
    `Button.preset`, `TextBlock.section-title`, …) in `App.axaml` /
    `Window.Styles`. `.preset` repeats the secondary setters (no `BasedOn`).
  - **No editable ComboBox in 11.3**: the controller-shortcut combo became a
    plain one; its value list is fixed and small, and a hand-edited value is
    added to the list (the same path WPF uses for unknown keys).
  - **No `DropdownOpened`**: the device dropdowns no longer relabel on open;
    on Linux the connected-pad count is unknown anyway (below), so the labels
    never change.
  - **`ComboBox.Text`** does not exist; the gamepad toggle reads/writes
    `SelectedItem`.
- `MsgBox.cs`: the modal message box the WPF `MessageBox.Show` calls become.

**Platform-awareness in the shared logic** (all tested):

- `UpgradePaths.Launcher` / `.Game`: `const` → platform-aware static
  properties (`Fable2Launcher.exe`/`fable_2.exe` on Windows, without `.exe`
  on Linux). `GameLaunchPlanner.Create` uses `UpgradePaths.Game`; the
  "not found" message names it too.
- `GameLaunchPlan.SameFolder`: case-insensitive comparison on Windows only
  (Linux paths are case-sensitive).
- `UpdateChecker`: the release-zip regex picks `_windows.zip` or `_linux.zip`
  for the running OS (its own TODO said exactly this). A release without a
  zip for the OS simply has no package: the update button opens the release
  page.
- `ConnectedGamepads`: `#if WINDOWS` around `Windows.Gaming.Input`;
  elsewhere `GetConnectedCount()` returns null (the plain "Gamepad N"
  labels, no "not connected" claim) and `TrySubscribe` returns false.
- `tests/Fable2.Launcher.ConfigTests`: the fixtures and assertions that
  named `fable_2.exe`/`Fable2Launcher.exe`/`_windows.zip` use the platform
  names, so the same tests pass on both OSes.

**Build.** `launcher/build-launcher.sh` mirrors `launcher/build-launcher.cmd`:
`./build.sh launcher` self-contained single-file publish (bundles the .NET 8
runtime, `IncludeNativeLibrariesForSelfExtract` for Avalonia's native libs),
`./build.sh launcher-dev` framework-dependent. Output:
`out/tests/launcher-build/Fable2Launcher` — the same output folder the
Windows launcher publishes to. The executable is double-clickable; move it
next to the `fable_2` build and it manages that folder (its game location
defaults to its own directory, as on Windows). `dotnet` is found on PATH or
at `~/.dotnet/dotnet` (the user-level dotnet-install script; Linux.md
documents the install).

`Fable2.Launcher.csproj` gained `EnableWindowsTargeting` so the WPF project
cross-compiles on Linux (verification only; the published exe is unchanged).

## Verified

- `./build.sh launcher` publishes; the executable runs (window opens, no
  errors) on the test machine (Ubuntu 26.04, Wayland).
- The WPF launcher still compiles (cross-target on Linux) and
  `tests/Fable2.Launcher.ConfigTests` passes with the platform-aware names.
- Not verified in depth: the in-place upgrade on Linux (no `_linux.zip`
  exists in the releases yet — the update button opens the release page),
  the file/folder pickers' look on every desktop (XDG portal vs fallback),
  and HiDPI scaling. The PT-BR pack flow uses the same shared code as
  Windows.

## Known gaps

- **No Linux package command yet**: `build.cmd package` zips game + launcher
  for Windows; the Linux equivalent (and a `_linux.zip` release asset) is
  future work. Until then the executable is moved by hand, as the user asked.
- The controller-shortcut combo is not free-text (fixed list + hand-edited
  values, above).
- No connected-gamepad labels (the count is unknown on Linux).

## Files

- `launcher/Fable2.Launcher.Avalonia/` (new: csproj, Program.cs, App.axaml,
  MainWindow.axaml, MainWindow.axaml.cs, MsgBox.cs)
- `launcher/build-launcher.sh` (new), `build.sh` (launcher / launcher-dev)
- `launcher/Fable2.Launcher/ReleaseUpgrade.cs`, `GameLaunchPlan.cs`,
  `UpdateChecker.cs`, `ConnectedGamepads.cs` (platform-aware)
- `launcher/Fable2.Launcher/Fable2.Launcher.csproj` (EnableWindowsTargeting)
- `tests/Fable2.Launcher.ConfigTests/Program.cs`, `ReleaseUpgradeTests.cs`
- `Linux.md`, `docs/README.md`