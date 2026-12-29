# Performance session log: overview

**Status:** no PR yet (branch `feature/performance-tracking`) · **Commits:** 5c5e766 · **Last checked against:** c9b4832

## What it does

While you play, the game now quietly keeps a record of how it ran:

- how long every frame took;
- what the game was waiting for;
- what you were doing: playing, in a menu, loading, or in photo mode;
- the settings you used.

Each play session gets its own folder in `perf\sessions`, next to your saves and logs.

When you quit, the game adds a summary of the session:

- your average FPS;
- the "1% low", how fast the game ran in its slowest moments;
- how many stutters there were;
- whether the frame-rate cap, your graphics card, the game's own work or shader preparation held it back.

Menus and loading screens are left out of the gameplay numbers, and so are the first few seconds after a load.

## What's different now

- The launcher's Performance screen shows these sessions and compares them ([perf_history_screen](../perf_history_screen/overview.md)). The files are also there for anyone curious, and for bug reports.
- **The last 50 sessions are kept.** Older ones are deleted automatically, and the folder never grows past 500 MB.

## Checking performance with F3

On Windows, press F3 to open the debug overlay. Its extra window uses the session log, which is on by default. Press F3 again to hide both. If the log or the SDK frame recorder is off, the window tells you what it needs and leaves your settings alone.

- The top shows average FPS, lows, P99 and the longest frame in the latest 4,096 accepted gameplay frames. The 0.1% low needs 3,000 frames. A counter shows how many you have. The first ten seconds of play after loading are skipped and the latest 2.5 seconds are provisional.
- The middle counts gameplay stutters and likely loading or front-end stutters separately for the session. A return to the title screen can count here too. This is an estimate based on game state.
- The bottom shows the latest roughly one-second interval across all states. CPU time sums work across cores, so it can exceed the time between pictures. The 3D figure covers the entire 3D thread. Named threads appear after two matching samples. Waits are elapsed time, and shader and pipeline counts are totals for that interval.

## What you need to do

Nothing.

If you'd rather the game didn't keep these files, set `session_log = false` under `[perf]` in `fable2_config.toml`. That also switches off the frame timing the log needs.

To keep more or fewer sessions, change `session_keep`.
