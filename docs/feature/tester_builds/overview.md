# Test builds for PRs and features: overview

**Status:** open PR #275 (the playtest scripts; the rest is a proposal) · **Commits:** 2a5723a, 6801b58, c01d29b (#275) · **Last checked against:** 0c0593a

## What it does

Makes it easier for players to help test new changes before they're released.

- **Available now:** two playtest scripts that install the build tools and build any work-in-progress version of the game on your own PC, from your own disc image. You double-click them and answer two questions; no programming needed.
- **Still a proposal:** ready-made test builds you can download, so you don't have to build at all.

## Why

Several changes are waiting to be tested, and the next release is held up until they are. Community members have offered to help, but today testing a change means installing the full set of build tools and building the game yourself.

Building the game needs one file from your own disc, `default.xex`. That's why GitHub can't simply build test versions on its own: the project has never uploaded game files anywhere. Some other recomp projects keep their game files in a private GitHub folder so GitHub can build every change, but that puts the game on GitHub, which this project has avoided so far.

## The proposal

Nothing has been agreed yet; these are the options the maintainer will choose from.

1. **Test builds posted by hand.** Someone who has the game and the tools builds a change and posts it on GitHub as a "pre-release". The launcher you already have never installs pre-releases on its own, so normal players aren't affected. Each test build would carry a label, so a report always says exactly which build it came from.
2. **Launcher test builds made by GitHub.** Changes that only touch the launcher don't need the game files, so GitHub could build them for every change automatically.
3. **A short test checklist for each change**, saying what to try and what to look for.
4. **A standard test report**, with the build label, your hardware and settings, so results from different PCs can be compared.

Automating game builds fully (on a maintainer's PC, or with the game files kept privately on GitHub) is possible later, but both have security or legal downsides, so they would only be considered if testing becomes frequent.

## What players need to do

If you'd like to test, say so in the Discord, along with your hardware.

**To test a version today**, use the playtest scripts. Their guide, [tools/playtest/README.md](../../../tools/playtest/README.md), says what you need (your own `.iso`, about 25 GB of free space, 1 to 2 hours for the first build), which four files to download, how to run them, and what to send back. In short:

1. Download the four files into one folder.
2. Double-click `1_install_prerequisites.cmd`, then restart the PC.
3. Double-click `2_build_and_install_the_game.cmd`, pick the version (branch) you were asked to test, and pick your `.iso` the first time.
4. Play from the **Fable 2 playtest** shortcut on your Desktop. It's a separate copy of the game with its own saves, so your normal game isn't touched.

When downloadable test builds exist, this is how a tester would use one safely (not yet tried):

- unzip the test build into a **new folder**, not over your normal game;
- in its launcher, point the game folder at the game files you already extracted, so you don't need to extract them again;
- **copy** (don't move) your `saves` folder into the new folder, and the `cache` folder too if you're testing stutter;
- expect a warning from Windows or your antivirus, because test builds aren't signed;
- report with the build label, what you tried and what happened.
