# Crash on the loading screen after New Game: overview

**Status:** no commit yet (research only) · **Commits:** none · **Last checked against:** 57dfcbf (SDK 22ef700)

## What players saw

The game starts, but choosing New Game (or choosing your hero) shows the loading screen and then the game crashes. Two players have reported it:
- one on an Intel i7-3770 processor (from 2012) with a GTX 1650 graphics card and 16 GB of memory, on Windows 10;
- one on an Intel Xeon of the same generation.

**How much it hurts:** blocking. The game can't be played on those PCs.

## What caused it

Very likely a processor feature called FMA3. Since version 1.2.0, one small piece of the game's timing code uses an instruction that only processors from about 2013 onwards understand:
- **Intel:** 4th-generation Core ("Haswell") or newer;
- **AMD:** FX "Piledriver" or newer.

Older processors, such as 2nd and 3rd-generation Intel Core, stop the game the first time that code runs, and that happens just as the world loads. The second player's crash dump shows exactly that instruction.

The first guess, AVX2, was close but not quite right: FMA3 arrived in the same processor generation. Your graphics card and memory aren't the problem.

## What's different now

Nothing yet. A likely fix has been found, and it's small. The game will go back to the slightly slower way of doing that one calculation, which gives exactly the same result and works on any processor. The speed difference is too small to notice.

## What players need to do

- **Workaround:** none in the current versions (1.2.0 to 1.6.1). Version 1.1.1 and older don't use the instruction, but they're missing many later fixes.
- **Check your processor:** if it's an Intel Core i3, i5 or i7 from the 2000 or 3000 series (for example i7-2600 or i7-3770), or an older Pentium, Celeron, Xeon E3/E5 v1 or v2, AMD Phenom or AMD FX-8150, this is probably your crash.
- **If this happens to you on a newer processor, please open a GitHub issue with:**
  - **fable2_crash.log** and the **logs** folder from the game folder;
  - your processor, graphics card, driver version, memory and Windows version;
  - where you got the game build (a release, a build you made, or a fork).
