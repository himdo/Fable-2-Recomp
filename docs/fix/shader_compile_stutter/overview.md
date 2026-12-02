# Shader-compile stutter in the first minutes: overview

**Status:** no commit yet (research only) · **Commits:** none · **Last checked against:** 57dfcbf (SDK 22ef700)

## What players saw

For the first 5 to 10 minutes after starting the game, it stutters every so often, even on fast PCs. After that it smooths out.

**How much it hurts:** annoying, and the most-reported issue in the community.

## What caused it

The game's graphics effects have to be converted for your graphics card the first time each one is used. With the default graphics mode, the game waits for that to finish before it shows the frame, so you get a short hitch. With Vulkan, it doesn't wait; it skips showing that frame instead, which also looks like a hitch.

The recomp saves every effect it has converted in the `cache` folder next to the game. The next time you start the game, it prepares all of them before the title screen. So the stutter should mostly happen the first time you see something, and much less in later sessions. That's why the start of the game might take a few seconds longer once the cache has grown.

A few things make the hitches worse than they need to be. When several new effects appear at once, the game converts them one after another instead of side by side, and the wait can include effects the current frame doesn't need yet. These are fixable in the code.

The cache starts empty again if you delete the `cache` folder, or if you unzip a new version into a new folder instead of updating with the launcher.

## What's different now

Nothing yet. Version 1.5 already reduced it. Possible fixes to the waiting and converting have been found, but none has been made yet.

## What players need to do

- **Workaround:**
  - Play through the first few minutes; it gets better.
  - Update with the launcher, or unzip a new version over the old one, so the `cache` folder is kept. A fresh folder starts with an empty cache.
  - Keep your graphics driver up to date, and leave its shader cache on.
- **You can help by saying:**
  - whether the stutter comes back every time you start the game, or only the first time, and which version you're on;
  - how you install new versions: with the launcher, over the old folder, or into a new folder;
  - whether you use the default graphics mode or Vulkan, and your graphics card and driver;
  - and by attaching the **logs** folder from the game folder. Its lines about "shader storage" show whether the cache was used.
