# Terrain tessellation, four vertices at a time: overview

**Status:** open [rexglue-sdk PR #70](https://github.com/himdo/rexglue-sdk/pull/70), not built; the game-side submodule bump follows its merge · **Commits:** SDK 8ec3776 · **Last checked against:** 819fd85

## What it does

The game works out how finely to draw each piece of ground. The recompilation already does that work on the main processor instead of waiting for the graphics card, which made it much faster. This change, written by darokk and adapted by NSA88, does that sum for four pieces of ground at once instead of one at a time, which should make it about twice as fast on ordinary PCs and the Steam Deck.

## What's different now

The ground looks exactly the same: a test with millions of random inputs found no differences at all in the result. Only the time it takes changes. On ARM computers the old way measured faster, so they keep using it.

## What players need to do

Nothing. Nothing changes in the launcher or the settings file.

## Known issues

Not built or played yet. It still needs a check in the game: the ground in several regions, and whether frame times actually improve.
