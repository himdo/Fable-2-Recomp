# Prefer performance cores: overview

**Status:** merged · **Commits:** 431d23c (#260) · **Last checked against:** 0c0593a

## What it does

Recent Intel processors (12th generation and later) mix fast performance cores with slower efficiency cores. Windows 10 doesn't know which game threads are busy, so it sometimes runs the game's main or render thread on an efficiency core. When that happens a frame takes longer and the picture hitches, most visibly on the title screen and in busy places such as Bowerstone.

This adds a setting that keeps the game on the performance cores only.

## What's different now

With `prefer_performance_cores = true`, the game runs only on the performance cores from the moment it starts. On a processor whose cores are all the same kind (most AMD processors, older Intel ones) it does nothing. It also does nothing on Linux.

## What players need to do

It is off by default. To try it, set `prefer_performance_cores = true` in the `[perf]` section of `fable2_config.toml` and restart the game.

Since the recommended settings (`docs/feature/recommended_settings/`), the launcher has a **Prefer performance cores** switch under Advanced Options → Performance. Its recommended settings also turn it on for a hybrid CPU on Windows 10.

## Known issues

- It was tested on one machine (Windows 10, i5-13600K). Windows 11 schedules hybrid processors better on its own, so the gain there may be smaller.
- The efficiency cores stay free for other programs, so a heavy program running next to the game can slow down.
