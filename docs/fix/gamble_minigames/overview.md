# Gambling minigames on PC: overview

**Status:** no commit yet (research only) · **Commits:** — · **Last checked against:** 431d23c

## What players see

The pub gambling games (such as Keystone) were made for an Xbox controller and a 16:9 TV.
On PC they have three problems:

- **The screen is stretched** on windows wider than 16:9.
- **Choosing things is awkward.** Some games use WASD to choose, the mouse sometimes changes
  the bet instead of selecting, and the games that use a small circle to aim are hard to
  control.
- **The button prompts still show Xbox buttons**, even though the rest of the game shows
  keyboard and mouse keys.

## Why it happens

The gambling games are small Flash movies that run inside the game, separate from its normal
menus. The recomp's fixes for wide screens, keyboard and mouse controls, and key prompts were
built for the normal menus, so they don't reach these movies yet.

## What's planned

Research first, then one fix for each problem:

- Show the games at 16:9 in the middle of wide windows, the way loading screens are.
- Make the mouse and keyboard choose and bet in a clear way.
- Show keyboard and mouse keys in the games' prompts.

## What players need to do

Nothing yet. A controller works as it always has.
