# Loading-screen quad: save-load menu crash overview

**Status:** merged, not yet confirmed in game · **Commits:** 57dfcbf (#273) · **Last checked against:** this branch

## What players saw

In the current build: starting the game and changing the language worked. But if you loaded a save, went back to the main menu and changed the language, the game crashed with an internal error about a bad memory read (a read of guest address `0x21`). The same crash happened on launch too — it was not specific to the save-load path.

## What caused it

The game re-initialises the language records on any locale change. Its language record search (`Language_FindMatchingRecord_822F5BC8`) walks a linked list of per-locale records. When the per-locale language files (`lang.ini`) are missing — as they are in the data folder — the list is broken (the child record's offset 4 is NULL), and the record search crashes reading the broken link.

The language record search is now guarded: it follows the same normal path, but a broken/NULL record link returns the language object instead of crashing. The language setup is skipped and the game continues — the locale change has no visible effect instead of killing the game.

The decoration-layer quad hook (the fit-window 16:9 squeeze) was also hardened in the same PR: it now checks that the rect and verts pointers it receives actually live in readable game memory before touching them.

## What's different now

- Changing the language after a save load no longer crashes the game (it is skipped instead — the game continues with the previous language).
- The visual result of the decorations is unchanged when the quads are valid (the same squeeze is still applied).

## What players need to do

Nothing. Restart the game. Note the locale change has no visible effect until the missing language data files are supplied — see the technical doc for details.
