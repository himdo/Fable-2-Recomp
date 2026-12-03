# Hit objects stay visible: overview

**Status:** no commit yet (research only) · **Commits:** none · **Last checked against:** 0c0593a (SDK 22ef700)

## What players saw

- In the Westcliff shooting range, targets you hit stay standing. The game still counts the hit (shooting it again gives no points), but you can't see which targets are left.
- In the *Costume Party* quest, a rock you blow up stays on screen, although you can walk through it.

**How much it hurts:** annoying. The minigame still works, but it's hard to play well. The rock is only cosmetic.

**Not everyone sees it.** On one tester's machine with an AMD graphics card, the targets fall as they should. The report came from a player with an NVIDIA card.

## What caused it

Not known yet. What we do know:

- **The game itself does the right thing.** It tells a target to fall over before it adds the points, so a counted hit means the fall was asked for. The rock is removed from the world, which is why you can walk through it. In both cases the problem is in what gets drawn.
- **The two cases work differently.** The target falls by playing an animation, while the rock is simply removed. So whatever goes wrong isn't specific to animations.
- **Likely explanations,** each of which can be switched off to test it:
  - **Visibility checks on the graphics card.** The game asks the graphics card which objects are visible. The recomp answers with real measurements, and those can differ between graphics card makers. A wrong answer could make the game stop updating an object's picture.
  - **An old copy of the game's data on the graphics card.** To run faster, the recomp only refreshes the data it sees change. If it misses a change, the old picture stays.
  - **A speed-up for moving objects.** It could only explain the targets, not the rock.
- The **High Tick Rate** options and the recomp version make no difference: on the tester's AMD machine the targets fall with the options on or off, on both the latest version and 1.6.1. So it most likely depends on the graphics card or its driver.

## What's different now

Nothing yet. The research found what to test.

## What players need to do

- **Workaround:** none confirmed. In the shooting range, keep track of which targets you've hit.
- **Things to try** (not yet confirmed; please report what happens). Change one thing at a time and restart the game each time:
  - in `fable2_config.toml`, under `[perf]`, set `refresh_gpu_memory_each_frame = true`. This may cost a few frames per second;
  - in `fable_2.toml` (next to the game's exe), add the line `occlusion_query_enable = false`;
  - in `fable2_config.toml`, under `[patches]`, set `skinning_cpu = false`.
- **You can help by:**
  - saying which of the things to try made the targets fall;
  - giving your game version, graphics card and driver, and whether you use the default graphics mode or Vulkan;
  - saying whether you have AMD or NVIDIA, and whether you see the bug.
