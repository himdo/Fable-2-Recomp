# Scenario runner: overview

**Status:** merged · **Commits:** 75b4475 (#264) · **Last checked against:** 0c0593a

## What it does

The game has a developer console that can load a save, press buttons, read values such as the hero's gold, and check a value in the game's memory. It can also take its commands from a file.

This adds a tool that writes a short list of such commands (a "scenario") into that file, waits while the running game works through it, and then reports whether every step went well. For example: load the first save, give the hero some gold, and show the gold before and after.

Scenarios are meant for two things:

- **Checking features:** a contributor can rerun the same scenario after a change and see straight away if something broke.
- **Letting an AI assistant see the game:** running on the same computer as the game, it can try something, read the results and look at any screenshots, without anyone at the controller.

## What's different now

The tool works with the real game. Started at the title screen, it loaded the first save, read and changed the hero's gold and reported a pass, all in about a minute without anyone touching the controls. A misspelt command now makes the run fail instead of slipping through.

Nine ready-made scenarios come with it, and all passed in the game. They run one after another in a single game session:

- **A quick check after building:** does the game still load a save, with its scripts working?
- **Widescreen:** does the widescreen option set the camera to the right shape, including very narrow and very wide windows? This checks the game's memory directly, so a wrong value fails the run.
- **Settings:** does the build still know every setting the configuration file passes to it?
- **Gold, warp and time of day:** does giving gold change it by exactly that much, does moving the hero up and back put it where it should be, and does setting the time of day work and get put back? These compare real values from the game.
- **Script stress:** a hundred quick commands in a row, on the same path as a crash fixed earlier.
- **Console commands:** do the console's commands still answer? This catches a command that stopped working on another game version or language.
- **Screenshots:** take pictures at the window's shape and at three fixed shapes, so someone (or an AI assistant) can open them and see that nothing looks squeezed.

The test notes now suggest considering a scenario for every new feature or fix.

A photo-mode scenario is planned. Trying it showed that photo mode's poses wait while a scenario is running, so the console first needs a small change to give them priority. Screenshots come from the console's `shot` command, added separately.

## What players need to do

Nothing. This only affects people who contribute to the project.
