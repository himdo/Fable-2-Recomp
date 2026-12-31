# Terrain tessellation, four vertices at a time: overview

**Status:** merged, not measured in game · **Commits:** SDK 8727bd7 (rexglue-sdk#70), pin in e6f81a1 (#350) · **Last checked against:** 819fd85

## What it does

The game works out how finely to draw each piece of ground. The recompilation already does that work on the main processor instead of waiting for the graphics card, which made it much faster. This change, written by darokk and adapted by NSA88, does that sum for four pieces of ground at once instead of one at a time, which should make it about twice as fast on ordinary PCs and the Steam Deck.

## What's different now

The ground looks exactly the same: a test with millions of random inputs found no differences at all in the result. Only the time it takes changes. On ARM computers the old way measured faster, so they keep using it.

## What players need to do

Nothing. Nothing changes in the launcher or the settings file.

## Known issues

Merged and in the game since #350, but not yet played with on purpose. It still needs a check in the game: the ground in several regions, and whether frame times actually improve.
