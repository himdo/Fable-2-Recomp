# Player 2 disconnected on the join screen: overview

**Status:** open PR #370 · **Commits:** 1b2afcc (#370) · **Last checked against:** 7a07bdb

## What players saw

In co-op, player 2 pressed Start and the join screen opened. If it stayed open for more than a minute, player 2's controller stopped working there.

## What caused it

Player 2's controller is kept off in the main menu. To know where it is, the game watched whether the world was moving, and after a minute of standing still it took that for the main menu. The world also stands still on the join screen.

## What's different now

As long as player 1's hero is there, player 2 stays connected, however long the join screen or the pause menu is open. In the main menu player 2's controller is still off.

## What players need to do

Nothing.
