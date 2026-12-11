# The Linux launcher: overview

**Status:** branch fix/linux-keyboard-controls (launcher commits), not merged · **Last checked against:** d67618c

> **Update — one launcher for both platforms.** The WPF launcher and the
> Avalonia port were combined into a single `launcher/Fable2.Launcher`
> Avalonia project that builds for Windows (`build.cmd launcher`) and Linux
> (`./build.sh launcher`). Everything the WPF launcher did is in it, including
> the connected-gamepad labels and the free-text controller-shortcut field
> (a text box plus a shortcut picker, since Avalonia has no editable combo).
> The WPF files are gone; the settings, extraction, co-op, keybind, patch,
> photo-mode, language-pack and update behaviour is unchanged.

## What players saw

On Windows, Fable II ships a launcher: a settings window for graphics,
presets, co-op, keyboard and mouse controls, patches, photo mode and audio,
an ISO extractor, language-pack merging, updates — and a Play button. On
Linux there was no launcher at all; settings and extraction were done by
hand from the terminal.

## What's different now

Linux gets the same launcher. `./build.sh launcher` builds it (the same
command shape as the Windows `build.cmd launcher`), producing a
double-clickable `Fable2Launcher` executable. Move it next to the game build
and it works on that folder exactly like the Windows one: it reads and writes
the same settings files (`fable2_config.toml`, `fable_2.toml`), offers the
same ISO extraction with the same progress screen and unrecognized-disc
prompt, the same co-op device assignment and keybind editors, the same
language selector and Brazilian Portuguese pack menu, and the same in-place
update flow (which opens the release page until a Linux release zip exists).

Everything the Windows launcher shows is there: graphics and presets, game
location, effective quality, co-op, the three keyboard maps, mouse look and
aim, patches, performance, audio output and photo mode. The launcher's texts
come from the same `locales.txt`, so every launcher translation works.

Small differences from Windows, all documented:

- The controller-shortcut field is a dropdown of the known shortcuts instead
  of free text (hand-edited values are still kept).
- The player-device dropdowns do not show connected/not-connected labels
  (Linux has no wired-up pad count yet).
- There is no Linux release package yet; the executable is moved next to the
  game by hand.

## What players need to do

Install the .NET 8 SDK once (`dnf install dotnet-sdk-8.0` on Fedora,
`apt install dotnet-sdk-8.0` on Ubuntu/Debian, or the
[dotnet-install script](https://dot.net/v1/dotnet-install.sh)), run
`./build.sh launcher`, and move `out/tests/launcher-build/Fable2Launcher`
next to the `fable_2` build. Double-click it.