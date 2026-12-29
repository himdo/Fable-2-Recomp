# Folder in place of a recomp script: technical notes

**Status:** merged · **Commits:** c79ae63 (#352) · **Last checked against:** a3e822d

## Symptom

`tests/native/test_recomp_scripts.cpp`, section "reports a script it could not write, and keeps going", ends with an uncaught exception on Linux. The CI runs the native tests on Windows only.

## Root cause

**Verified:** `ReadFile` in `src/core/recomp_scripts.h` opened the path with `std::ifstream` and read it with `istreambuf_iterator`. On Windows a folder does not open. On Linux it does, and libstdc++ throws at the first read. `Sync` runs from `Fable2App::SyncRecompScripts`, which catches nothing, so the game ends at startup (**Verified** in the game, on SDK 0.10).

## What changed

`ReadFile` returns false for anything that is not a regular file. `Sync` then tries to replace the folder, fails, and lists the script in `SyncResult::failed`, which goes to the log.

## Verification

- The native test (clang 20, Linux): 29 of 30 assertions and an uncaught exception before, all 34 pass after. It passes on Windows 11 too.
- In the game (Linux, SDK 0.10, Vulkan), with a folder in place of `toggleFreecam.lua`: before the change it ends at startup with `basic_filebuf::underflow error reading the file: Is a directory`. After it the log names the script that could not be copied, and a save loads.
- On Windows 11 (SDK 0.10, Direct3D 12), with the change and such a folder: the log names the script too, a save loads, and the game closes with status 0.
