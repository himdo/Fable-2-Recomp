# Scenario runner: overview

**Status:** no commit yet · **Commits:** none · **Last checked against:** a1ebb93

## What it does

The game has a developer console that can load a save, press buttons, read values such as the hero's gold, and check a value in the game's memory. It can also take its commands from a file.

This adds a tool that writes a short list of such commands (a "scenario") into that file, waits while the running game works through it, and then reports whether every step went well. For example: load the first save, give the hero some gold, and show the gold before and after.

Scenarios are meant for two things:

- **Checking features:** a contributor can rerun the same scenario after a change and see straight away if something broke.
- **Letting an AI assistant see the game:** running on the same computer as the game, it can try something, read the results and look at any screenshots, without anyone at the controller.

## What's different now

The tool works with the real game. Started at the title screen, it loaded the first save, read and changed the hero's gold and reported a pass, all in about a minute without anyone touching the controls. A misspelt command now makes the run fail instead of slipping through.

Two ready-made scenarios come with it, and both passed in the game:

- **A quick check after building:** does the game still load a save, with its scripts working?
- **Widescreen:** does the widescreen option set the camera to the right shape? This one checks the game's memory directly, so a wrong value fails the run.
A third one, for photo mode, is planned. Trying it showed that photo mode's poses wait while a scenario is running, so the console first needs a small change to give them priority. Screenshots from the console and comparing values such as gold are planned as separate steps.

## What players need to do

Nothing. This only affects people who contribute to the project.
