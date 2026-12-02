# Test builds for PRs and features: overview

**Status:** no commit yet (research only) · **Commits:** none · **Last checked against:** 57dfcbf

## What it does

A proposal to make it easier for players to help test new changes before they're released.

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

Nothing yet. If you'd like to test, say so in the Discord, along with your hardware.

When test builds exist, this is how a tester would use one safely (not yet tried):

- unzip the test build into a **new folder**, not over your normal game;
- in its launcher, point the game folder at the game files you already extracted, so you don't need to extract them again;
- **copy** (don't move) your `saves` folder into the new folder, and the `cache` folder too if you're testing stutter;
- expect a warning from Windows or your antivirus, because test builds aren't signed;
- report with the build label, what you tried and what happened.
