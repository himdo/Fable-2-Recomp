# Native memory and refcount: overview

**Status:** open PR #311 (branch feature/native-memory-refcount; not built, not tested in game) · **Commits:** a84352a · **Last checked against:** 86c7d0b

## What it does

The game copies memory and counts references to shared objects thousands of times per frame. The recomp already does most memory copies with the PC's own fast copy instead of the console's byte-by-byte code. This work, taken from a larger contribution by NSA88 ([#301](https://github.com/himdo/Fable-2-Recomp/pull/301)), does three things:

- It makes that fast copy more careful. The console can reach the same memory through more than one address, and the fast copy didn't know that. When a copy's source and destination are two names for the same bytes, the game now uses its original copy code, which handles that case the way the console does. This is always on.
- It adds an experimental setting that also gives a faster path to one kind of copy whose source and destination overlap.
- It adds an experimental setting that makes two of the game's busiest reference-counting functions take one lock where they used to take two.

## What's different now

With the default settings, nothing you can see. Copies that the fast path might have got wrong now go through the original code. All other copies work as before.

The two experimental settings are off. They are meant to make the game a little faster, but they have not been tested in the game yet, and nobody has measured how much they help.

## What players need to do

Nothing. Testers who want to try the experimental settings can open **Advanced Options → Patches → Experimental** in the launcher, turn on **Native reference counting** or **Native overlapping copy**, save and restart the game. (Or set `native_refcount = true` or `native_overlapping_copy = true` in the `[perf]` section of `fable2_config.toml`.) Try them one at a time, and report any crash, freeze or glitch together with the setting you changed.

## Known issues

- Neither setting has been run in the game.
