# Player 2's photo mode button in co-op: overview

**Status:** open PR #371 · **Commits:** 107f08f (#371) · **Last checked against:** 7a07bdb

## What players saw

In co-op on Windows, player 2 pressed the photo mode button and often nothing happened. With the default button, Guide, this needs `hid.guide_button` on, and it is off by default. Player 1's button worked.

## What caused it

The game saw player 2's controller twice, once with player 1's and once on its own. One press counted as two, so photo mode was switched on and straight off again.

## What's different now

One press counts once, whichever controller it comes from.

## What players need to do

Nothing.
