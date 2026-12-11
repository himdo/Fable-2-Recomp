# Linux startup message boxes: technical

**Status:** branch fix/linux-keyboard-controls (message-box commit on the SDK
branch linux-message-box), not merged · **Last checked against:** d67618c

## Symptom

Several startup dialogs appeared only on Windows: the game shows a native
message box when the content is missing or wrong ("game not extracted" —
no `default.xex` next to the executable, no `data/` folder, a hash mismatch,
"incomplete or mixed GOTY content", a broken `fable2_config.toml`, and the
SDK's own "Entrypoint XEX not found" / GPU-plugin errors). On Linux every
one of them printed a line to stderr and exited — from a desktop shortcut,
with no terminal, the player saw nothing at all (only run.sh's generic
"the game exited" fallback, when a notification daemon was available).

## Root cause

`rex::ShowSimpleMessageBox` (declared in `rex/system.h`, called by the game
in `src/core/fable_2_app.h` and `src/core/fable2_config.cpp`, and by the SDK
in `src/ui/rex_app.cpp`) had two implementations:

- `src/core/system_win.cpp`: `MessageBoxW` — a real modal dialog.
- `src/core/system_posix.cpp`: a `fprintf` to stderr, under the SDK's own
  `TODO(tomc): add linux support for showing a native message box`.

## Design

Implemented the POSIX stub in the SDK (the fork, `himdo/rexglue-sdk`), so
every call site — game and SDK — gets the dialog:

- `system_posix.cpp`: on Linux, `SDL_ShowSimpleMessageBox` with the matching
  `SDL_MESSAGEBOX_*` flag, title "ReXGlue" (the Windows title), no parent
  window (the dialog centres itself; the callers run at the earliest startup
  hooks, before or without a game window). SDL3 is the SDK's windowing layer
  already, and `SDL_ShowSimpleMessageBox` initialises the video driver
  itself, so it works before the game window exists. The stderr line stays as
  the fallback: it still records the message when no display can be reached
  (the box returns false), and it remains the whole implementation on the
  other POSIX platforms, which have no box yet.
- `src/core/CMakeLists.txt`: `rexcore` gains a Linux-only `SDL3::SDL3` link
  (the SDL3 target is defined by `thirdparty/`, which the top-level
  CMakeLists adds before `src/core`).

The contract in `rex/system.h` — "expected to block the caller until the
message box is closed" — matches: the SDL box is modal and blocks, like
`MessageBoxW`. Windows is untouched (different translation unit).

**Exit race fixed with it.** Every game-side dialog ends in `std::exit(1)`,
and the three `OnLoadXexImage` errors run *after* the runtime is fully set
up — window, GPU plugin and the "GPU Commands" worker all alive. A bare
`std::exit` then ran the static destructors while that worker was still
running, and it SIGSEGVed during exit (the game closed the dialog and died
with status 139). `src/core/fable_2_app.h` now ends those paths through
`FatalExitAfterDialog()`, which calls `rex::Runtime::Shutdown()` (it joins
the worker) before exiting. The `OnConfigurePaths` errors run before the
runtime exists; the helper's null check makes those plain exits, as before.

## Verified

- Linux Release build (clang 20 + lld + Ninja) compiles and links.
- On the test machine (Nobara, Wayland), the content-gate error now blocks on
  a modal dialog instead of exiting instantly (verified: the process stays
  alive until killed, where it used to exit with status 139 within seconds),
  and the missing-data-folder case (`--game_data_root` at an empty directory)
  does the same. The dialog itself is on screen at that point; the player
  closes it with the button or the window close.
- Closing the content-gate dialog now exits cleanly (status 1, no SIGSEGV):
  the worker join in `FatalExitAfterDialog()` removes the shutdown race.
- Not verified: a headless run with no display (the fallback path), and the
  SDK's own dialogs ("Entrypoint XEX not found"), which go through the same
  function.

## Related, pre-existing, not fixed here

- The machine's game content is "incomplete or mixed GOTY content", which is
  what triggers the dialog in the first place; with `--skipHash` past the
  gate, the guest then faults on a NULL read in the tree system
  (`ProcessAndFindTreeLeafLocked_821F5B90`). Both are content problems.

## Files

- `thirdparty/rexglue-sdk/src/core/system_posix.cpp` (SDK branch
  linux-message-box)
- `thirdparty/rexglue-sdk/src/core/CMakeLists.txt` (same)
- `Linux.md`