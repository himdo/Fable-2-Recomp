# Broken letters in the pub games

**Status:** fixed, confirmed in game; open PR #290 (branch `fix/pub-game-text-glitch`); SDK part merged as rexglue-sdk#58 · **Commits:** — · **Last checked against:** 86c7d0b

## What players saw

In Keystone, Spinnerbox and Fortune's Tower, some letters or digits were sometimes missing or looked
like scraps of other pictures. It came and went at random, and moving over the text could fix it.

## What happens

The pub games draw each new letter into a shared picture the first time they need it. If the game
added a letter at the exact moment the graphics code was copying that picture, the new letter could
be missed. The graphics code now notices this and copies the picture again.

In a playtest, letters broke right after this happened with the fix turned off, and stayed right
when it happened four times with the fix on.

## What you need to do

Nothing. There is no setting to change.
