# Crash on the loading screen after New Game: overview

**Status:** no commit yet (research only) · **Commits:** none · **Last checked against:** 57dfcbf

## What players saw

The game starts, but choosing New Game shows the loading screen and then the game crashes. Reported on an older PC: an Intel i7-3770 processor (from 2012), a GTX 1650 graphics card and 16 GB of memory, on Windows 10.

**How much it hurts:** blocking. The game can't be played on that PC.

## What caused it

Not known yet. The first guess was that the game needs a processor feature this chip doesn't have, because other PC ports crashed on the same processor for that reason. But the current version of the game isn't built to need that feature, so the cause is open again. The crash report the game writes would show what really went wrong.

There's no official minimum spec yet. A slow processor usually makes the game run slowly rather than crash.

## What's different now

Nothing yet. Planned next steps:

- Read the crash report, and show a clear message instead of a crash if the PC really is too old.
- Write down what processor and graphics features the game needs.

## What players need to do

- **Workaround:** none yet.
- **If this happens to you, please open a GitHub issue with:**
  - **fable2_crash.log** and the **logs** folder from the game folder;
  - your processor, graphics card, driver version, memory and Windows version;
  - where you got the game build (a release, a build you made, or a fork).
