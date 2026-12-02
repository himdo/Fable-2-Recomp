# Shader-compile stutter in the first minutes: overview

**Status:** no commit yet (research only) · **Commits:** none · **Last checked against:** 57dfcbf

## What players saw

For the first 5 to 10 minutes after starting the game, it stutters every so often, even on fast PCs. After that it smooths out.

**How much it hurts:** annoying, and the most-reported issue in the community.

## What caused it

The game's graphics effects have to be converted for your graphics card the first time each one is used. While that happens, the frame waits, so you get a short hitch. Once most effects have been seen, the hitches stop. The recomp saves the converted effects to disk, so later sessions should stutter less. It isn't confirmed yet whether that's working for everyone.

## What's different now

Nothing yet. Version 1.5 already reduced it.

## What players need to do

- **Workaround:** play through the first few minutes; it gets better. Keep your graphics driver up to date.
- **You can help by saying:** whether the stutter comes back every time you start the game, or only the first time, and which version you're on.
