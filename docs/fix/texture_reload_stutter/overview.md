# Texture-load stutter, also in visited areas: overview

**Status:** no commit yet (research only) · **Commits:** none · **Last checked against:** 57dfcbf

## What players saw

The game stutters when textures load, even in places you've just been. Reported on a graphics card with 4 GB of memory.

**How much it hurts:** annoying.

## What caused it

Not confirmed. The recomp keeps a limited amount of textures in memory and throws out ones it hasn't used for a while. If it throws them out too quickly, walking back into an area means loading them all again.

## What's different now

Nothing yet. A community version of the game says it fixes this. The team will look at what it changed.

## What players need to do

- **Workaround:** none confirmed. Lowering the internal render scale may help on cards with little memory.
- **You can help by saying:** your graphics card and how much memory it has, and whether the stutter happens when you go back to a place you just left.
