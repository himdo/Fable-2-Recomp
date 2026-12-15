# Broken letters in the pub games

**Status:** in progress (branch `fix/pub-game-text-glitch`); not yet confirmed in game · **Commits:** — · **Last checked against:** 3cd2ad3

## What players saw

In Keystone, Spinnerbox and Fortune's Tower, some letters or digits were sometimes missing or looked
like scraps of other pictures. It came and went at random, and moving over the text could fix it.

## What we think happens

The pub games draw each new letter into a shared picture the first time they need it. If the game
added a letter at the exact moment the graphics code was copying that picture, the new letter could
be missed. The graphics code now notices this and copies the picture again.

## What you need to do

Nothing. There is no setting to change.
