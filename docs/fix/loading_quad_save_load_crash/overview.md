# Loading-screen quad: save-load menu crash overview

**Status:** open PR · **Commits:** — · **Last checked against:** this branch

## What players saw

In the current build: starting the game and changing the language worked. But if you loaded a save, went back to the main menu and changed the language, the game crashed with an internal error about a bad memory read.

## What caused it

A small window decoration layer that keeps the game's own 16:9 screens from stretching on wide windows also read the game's first quad (the small banner quads). In the save-load flow one of those quads was handed a broken pointer, and the layer crashed reading it.

The decoration layer now checks that the quad actually lives in readable game memory before touching it, so a broken pointer is skipped instead of killing the game.

## What's different now

- The language change flow after a save load no longer crashes.
- The visual result of the decorations is unchanged when the quads are valid (the same squeeze is still applied).

## What players need to do

Nothing. Restart the game.
