# RecompLauncher support: overview

**Status:** open (branch `feature/recomplauncher`) · **Commits:** — · **Last checked against:** 3cd2ad3

## What it does

[RecompLauncher](https://recomplauncher.com/game/fable-2-recomp) installs a game as a folder of its own: it downloads the release, keeps it up to date, backs up your saves and puts the game back if you reinstall. It works out what to do from a small file in the release, and this project didn't have one — so it knew the game existed but not how to set it up.

Now every release carries `recomplauncher.json`, and the game fits its rules:

- **Your copy.** You pick your Fable II GOTY disc image, or a folder you already extracted. RecompLauncher checks it, and the game's own setup step copies the game files out of it once (about 6.3 GB) — the same extraction the **Extract from ISO** button has always run, with the same check that refuses a disc this project doesn't support and says why.
- **Play.** RecompLauncher starts the game for you, with the game's files where it put them.
- **Your settings.** The game's page shows the settings this project already has: resolution, internal resolution, window mode, V-Sync, frame rate, texture filtering, anti-aliasing, mouse look and its sensitivity, audio output, the intro videos and the interface rate. Changing one there is the same as changing it in `Fable2Launcher.exe`.
- **Your saves.** Saved in the game's data folder, where RecompLauncher backs them up and syncs them, and one button on the game's page opens that folder. The logs go there too, and the newest one travels with a crash report.
- **Updates.** RecompLauncher brings every new release; the game's own "Update to x.y.z" button stays out of the way when it does.
- **Both systems.** The release's file names a program for Windows *and* for Linux, and `./build.sh package` now writes the Linux release the way RecompLauncher expects it: the game folder as a `.tar.gz`, and an AppImage of that same folder for the players who want a single file (`build.sh` skips the image with a note when `appimagetool` isn't installed).

## What's different now

If you use RecompLauncher: the game installs, sets up, plays and backs up from its own screen, and you never open a config file or this project's launcher.

If you don't: **nothing changes.** The game still writes next to its executable, `Fable2Launcher.exe` still extracts and still offers its own update, and the new files and settings only take effect when RecompLauncher starts the game.

## What players need to do

Nothing to start with. If you move your saves by hand, note that under RecompLauncher they live in the game's `recompdata\saves` folder rather than next to `fable_2.exe`.
