# Tiny photo mode text on discs without English: overview

**Status:** open PR #368 · **Commits:** 01955af (#368) · **Last checked against:** 7a07bdb

## What players saw

On a disc without English, such as the Italian GOTY, the text of photo mode, the difficulty cards and the benchmark was tiny and in a plain font.

## What caused it

The recomp looked for the game's menu font only in the English folders of the disc.

## What's different now

It looks in every language folder of the disc, English first.

## What players need to do

Nothing.
