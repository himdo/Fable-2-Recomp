# Stream read cache: overview

**Status:** draft [rexglue-sdk PR #67](https://github.com/himdo/rexglue-sdk/pull/67), not built; the game-side settings and submodule bump follow its merge · **Commits:** SDK 3a8d9a2 · **Last checked against:** 819fd85

## What it does

While you play, the game keeps reading small pieces of a few large files on the disc copy (its animations, and the sound and level archives), often the same pieces again and again. Each of those reads goes to your disk. This adds an optional memory cache inside the engine: a piece the game reads a second time is kept in RAM, and later reads of it come from memory instead of the disk.

It is based on work by NSA88, who first built it for this project.

## What's different now

Nothing yet, for players: the cache is off by default and the game does not switch it on yet. When it is on:

- it uses at most a fixed amount of memory (64 MB unless set otherwise), dropping the pieces that have gone unused the longest when it is full;
- it only keeps pieces the game reads more than once, so a single long read through an archive does not push out what is actually reused;
- it only covers game files that can't change (never your saves), and it notices when a game file was replaced on disk.

There is also an alternative mode that lets the operating system serve the files straight from its own file cache instead of keeping a private copy.

## What players need to do

Nothing. A later change will add a setting for it in the game's config and launcher.

## Known issues

- It has not been tried in the game yet, so it is not known how much it helps load times or hitching. It is most likely to help on a hard disk or a USB drive.
- If a game file is edited while the game is running and keeps the same size, the cache may still serve the old bytes until the game opens the file again.
