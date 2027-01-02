# Linux crash after a mercenary quest: overview

**Status:** open PR #367 · **Commits:** 3a51796 (#367) · **Last checked against:** 7a07bdb

## What players saw

On Linux the game closed right after the reward of a mercenary quest (#349). From then on that save crashed at every load. The same save loaded fine in the Windows version.

## What caused it

The recomp watches the calls from the game's scripts, for the F5 menu. Before it reads what a call passes, it checks that the memory can be read. On Windows that check worked, on Linux it always said yes. The end of a mercenary quest makes a call with nothing in it, and reading that closed the game. Loading that save crashed in the same place.

## What's different now

The check works on Linux too. The quest ends normally, and the saves that crashed load again: they were never damaged.

## What players need to do

Nothing. There's no need to open the save in the Windows version first.
