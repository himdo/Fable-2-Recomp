# Performance history screen: overview

**Status:** merged; renderer column and comparison line: open PR · **Commits:** 779aa24 (#318) · **Last checked against:** 3d3e8ef

## What it does

The game records how every play session ran. The launcher now shows those sessions.

**The Performance button** at the top opens the history.

**The overview** comes first: a table with every session the game kept, newest first. Each row shows:

- when you played and **which version of the recomp** it was;
- **which renderer the game used**, D3D12 or Vulkan;
- how long you were in the game world;
- the average FPS, the lows, stutters and pacing;
- what held the game back;
- the render scale, output size and frame limit.

That makes it easy to see whether a new version or a settings change made a difference. Click a row to open that session. **Copy table** copies the whole table, ready to paste into Discord or a GitHub issue. A build you made yourself shows "local build" as its version.

For each session you see:

- **Average FPS, the 1% and 0.1% lows, stutters per minute, and how much of the time the frames came on pace.** These are measured while you were in the game world, and the numbers for every frame are shown underneath. Hover over a number for what it means.
- **What held the game back:**
  - the FPS limit, which means you have room to spare;
  - your graphics card;
  - the game's own work on the CPU;
  - shaders being prepared.

  Each comes with a tip on what helps.
- **A chart of every frame.** Spikes are hitches, and loading screens and menus are shaded.
- **A chart of the slowest frames.**

**Compare two sessions:** pick another session, for example one from before you changed a setting. You see whether it ran faster, slower or about the same, the numbers side by side, and every setting that differed. If one ran on D3D12 and the other on Vulkan, it says so. A change under 3% counts as the same, since two runs of the same thing differ about that much.

**Pin** a session to keep it: the game deletes old sessions, but never a pinned one. **Delete** removes one.

**Sharing:**

- **Copy summary:** a small table to paste into a message or a bug report.
- **Export for a bug report:** a zip with the session and the game's log from that run. Your Windows user name and PC name are taken out.

**The main page** also shows your last session's numbers, with a button to open the history.

## What's different now

- **A new Performance button and a "Last session" card** on the main page. The card appears once the game has recorded a session.
- **If the game crashed,** the session is still shown: the launcher works the numbers out from the frames the game saved before it stopped.

## What you need to do

Nothing. Play, then open Performance in the launcher.

For a fair comparison, play a few minutes in the same place before and after a change.

## Known issues

- The screen is in English only for now.
