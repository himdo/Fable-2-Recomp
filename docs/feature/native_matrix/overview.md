# Native matrix product: overview

**Status:** open PR #312 (branch feature/native-matrix; not built, not tested in game) · **Commits:** 6f09676 · **Last checked against:** 819fd85

## What it does

The game multiplies 4x4 matrices all the time, for example to place effects and other things it draws. One small function does most of these multiplications. In the recomp it runs as a translation of the console's vector instructions. This work, taken from a larger contribution by NSA88 ([#301](https://github.com/himdo/Fable-2-Recomp/pull/301)), adds an experimental setting that lets the PC do the same multiplication with its own vector instructions instead.

The PC version gives exactly the same numbers, down to the last bit. When a result is not an ordinary number (infinite, or "not a number"), it hands the work back to the original code, so that case also stays as it was.

NSA88's version only worked on builds made for newer processors (AVX2), which this project doesn't make, so it never ran here. This version works on every 64-bit PC build, on Windows and Linux.

## What's different now

With the default settings, nothing: the setting is off. When it is on, the game should look exactly the same and may run slightly faster, but nobody has measured that yet, and it has not been tried in the game.

## What players need to do

Nothing. Testers who want to try it can open **Advanced Options → Patches → Experimental** in the launcher, turn on **Native matrix product**, save and restart the game. (Or set `native_matrix = true` in the `[perf]` section of `fable2_config.toml`.) Report any crash, freeze or graphical glitch (effects, characters, anything that moves or looks wrong), and any change in frame rate.

## Known issues

- Not run in the game yet.
- Not yet compared with the recompiled function on a Windows build.
