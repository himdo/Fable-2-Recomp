# Preload game data: overview

**Status:** merged · **Commits:** 190f47f (#261) · **Last checked against:** 50778ec

## What it does

When the game reaches a new area or streams in objects, it reads them from the disk. On a hard disk or a USB drive a slow read shows up as a hitch. This adds an option that reads all the game data into RAM before you play, so those loads come from memory.

## What's different now

With **Preload game data** ticked in the launcher's advanced options (or `preload_game_data = true` in the `[perf]` section of `fable2_config.toml`):

- Pressing **Play Fable II** first shows "Loading game data into RAM…" with the amount read, then starts the game. The first time it takes as long as the disk needs to read about 6.6 GB; if Windows still has the data in memory from earlier, it is much faster.
- Starting `fable_2.exe` directly reads the data in the background while you play, at a very low disk priority.

Windows keeps the data in its file cache, which it frees again whenever another program needs the memory.

## What players need to do

It is off by default. Tick it if the game is on a hard disk or USB drive and you have RAM to spare (16 GB or more).

## Known issues

- On a fast SSD it mostly just adds a wait before the game starts.
- With little RAM, Windows drops the cached data again and the preload does nothing.
