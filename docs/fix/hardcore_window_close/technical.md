# Closing the window on a Hardcore+ hero: technical notes

**Status:** open PR #372 · **Commits:** 82d6e03 (#372) · **Last checked against:** 7a07bdb

## Symptom

Close the window with a Hardcore+ hero on Linux. The log shows the save and the quit to the front end, and then only `second close after 15000 ms, closing while quitting`, the forced way out. Without a second close, `PollClose` closes the window 30 s after the quit.

## Root cause

**Verified:** `NewestMainSave` (`src/core/hotfunc/difficulty/Difficulty.cpp`) starts its search from `file_time_type{}`. In libstdc++ that is the year 2174, because its file clock counts from there, so no `mainsave.bin` was ever newer and `PollClose` never saw the save. In a test program on Linux the file's time compares as older than `file_time_type{}` and newer than `file_time_type::min()`.

## What changed

`src/core/hotfunc/difficulty/Difficulty.cpp`: the search starts from `file_time_type::min()`. No function was named.

## Verification

On Linux, in the game (Vulkan), on an earlier build with SDK 0.15 where this function was the same, a hero was set to level 5 (Hardcore+) and the window asked to close. Before, it closed only at a second request, 15 s after the first. After, the log says `saved and at the front end 1946 ms after the quit, closing the window`, 5.2 s after the request, with a new `mainsave.bin` on disk. On this `master`, with the change, the window closes 5.8 s after the request, with a new save too.

On Windows (clang 23, MSVC's library) the test program finds the file newer than both values, so the old start value worked there. In the game on Windows 11 with the change, the window closes 6.4 s after the request with Direct3D 12 and 6.2 s with Vulkan, with a new save each time.
