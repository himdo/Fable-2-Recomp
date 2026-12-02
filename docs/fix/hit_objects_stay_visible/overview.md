# Hit objects stay visible: overview

**Status:** no commit yet (research only) · **Commits:** none · **Last checked against:** 57dfcbf (SDK 22ef700)

## What players saw

- In the Westcliff shooting range, targets you hit stay standing. The game still counts the hit (shooting it again gives no points), but you can't see which targets are left.
- In the *Costume Party* quest, a rock you blow up stays on screen, although you can walk through it.

**How much it hurts:** annoying. The minigame still works, but it's hard to play well. The rock is only cosmetic.

## What caused it

Not known yet. In both cases the game knows the object was hit or destroyed, but the picture doesn't change. So the game itself is probably right, and the problem is in what gets drawn.

There are two likely explanations, and a quick test can tell them apart:

- **The graphics card keeps an old copy of something.** The recomp keeps a copy of the game's data on your graphics card and only updates the parts it sees change. To run faster, it no longer refreshes everything every frame. If it misses a change, the graphics card keeps drawing the object as it was. This kind of problem has happened once before (a flashing logo at start-up), and players of the Xbox 360 emulator the recomp's graphics code comes from have long turned this refresh back on for Fable II.
- **A speed-up for moving objects.** The recomp works out how some objects bend and move on the processor instead of the graphics card. A target falling over or a rock breaking apart might go through that path. This seems less likely, because that code was checked carefully, but it's easy to rule out.

A mistake in the recomp's version of the game's own code is the third possibility.

## What's different now

Nothing yet. The research found which settings to test. Nothing has been changed or agreed.

## What players need to do

- **Workaround:** none confirmed. In the shooting range, keep track of which targets you've hit.
- **Things to try** (not yet tested; please report what happens). Open `fable2_config.toml` in the game folder, change one line, and restart the game:
  - under `[perf]`, set `refresh_gpu_memory_each_frame = true`. This may cost a few frames per second;
  - or, under `[patches]`, set `skinning_cpu = false`;
  - or switch to the Vulkan graphics mode in the launcher.
- **You can help by:**
  - sharing a save close to the shooting range or the *Costume Party* quest;
  - saying which of the things to try made the targets fall;
  - saying whether other things that should break or fall (doors, barrels, crates) also stay put;
  - giving your game version, graphics card, driver, and whether you use the default graphics mode or Vulkan.
