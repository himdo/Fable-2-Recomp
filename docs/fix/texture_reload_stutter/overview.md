# Texture-load stutter, also in visited areas: overview

**Status:** no commit yet (research only) · **Commits:** none · **Last checked against:** 57dfcbf (SDK 22ef700)

## What players saw

The game stutters when textures load, even in places you've just been. Reported on a graphics card with 4 GB of memory.

**How much it hurts:** annoying.

## What caused it

Not confirmed yet, but there's a likely explanation.

The recomp keeps a copy of the game's textures on your graphics card. When the game changes memory close to a texture, the recomp can't tell exactly what changed, so to be safe it rebuilds every texture nearby, even ones that didn't change. Each rebuild costs a little time in the frame that needs it, which shows up as a hitch.

The Vulkan graphics mode in the recomp's newest engine code already skips rebuilding textures that didn't change, but the current release doesn't include it yet. The community version of the game does the same for the default graphics mode, which is most likely why it stutters less.

Two other things can add to it:

- **Memory limits.** The recomp throws out textures you haven't seen for 30 seconds once it holds a lot of them. That can cause reloads after a longer trip, but not when you turn straight back.
- **Disk reads.** The game loads areas from disk as you walk, and a slow disk can cause hitches of its own.

## What's different now

Nothing yet. The likely fix has been found and already exists in two places. It still needs testing and adding to the recomp for the default graphics mode.

## What players need to do

- **Workaround:** none confirmed. If you want to experiment, these might help but haven't been tested:
  - keep the game on an SSD;
  - try the Vulkan graphics mode once a release with the newer engine code is out.
- **You can help by saying:**
  - your graphics card, how much memory it has, and how much of it the game uses while you play (Task Manager, Performance, GPU, "Dedicated GPU memory");
  - your render scale, and whether you use the default graphics mode or Vulkan;
  - whether the game is on an SSD or a hard drive;
  - whether it stutters when you turn around on the spot, or only after walking away and coming back.
