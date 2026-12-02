# Input lag: overview

**Status:** no commit yet (research only) · **Commits:** none · **Last checked against:** 57dfcbf (SDK 22ef700)

## What players saw

Some players feel a clear delay between pressing a button and seeing the hero react. Others, including the maintainer, don't notice it.

**How much it hurts:** annoying, and worse in combat.

## What caused it

Not measured yet, but the code shows where the delay comes from. It's not one bug; it's many small waits that add up, and several of them depend on your PC and settings.

- **The game itself.** Fable II thinks 15 times a second: that's when it decides what the hero does. It also draws the hero and the camera smoothly between its last two decisions, which means the picture runs a little behind. Together that can be well over a tenth of a second, and it's the same on every PC. The original Xbox 360 game most likely worked the same way. The High Tick Rate option makes the game think twice as often and roughly halves this part, but it's marked unstable because of its side effects.
- **Your settings and PC** can add a few more frames each:
  - **Vulkan** can let more frames pile up when your graphics card is working hard (for example at a high render scale). The default graphics mode keeps that queue short.
  - **Windowed mode** adds one screen refresh, because Windows composes the desktop first.
  - **Vsync** holds each new picture until the screen's next refresh. It doesn't stop tearing yet either (see the vsync report).
  - **A controller** is read slightly less often than the keyboard and mouse, up to one screen refresh later.
  - **The 30 FPS cap** and low frame rates in busy areas make every frame-based wait twice as long or more.
  - **A 60 Hz screen** waits longer than a 144 Hz one, and a **TV without game mode** can add a lot on its own.

So two players can be more than a tenth of a second apart without anything being broken, which may be why some feel it and others don't.

## What's different now

Nothing yet. The research found a way to measure each of these waits so they can be compared between PCs, and some possible fixes (for example keeping Vulkan's frame queue as short as the default mode's, and reading controllers more often). None has been made or agreed yet.

## What players need to do

- **Things to try** (not yet tested for lag on this game; say which helped):
  - play in borderless or fullscreen rather than windowed;
  - use the default graphics mode rather than Vulkan, especially at a high render scale;
  - untick vsync, if you don't mind some tearing;
  - turn on High Tick Rate, knowing it can cause the side effects listed for it;
  - on a TV, turn on its game mode.
- **You can help by saying:**
  - your display mode, refresh rate, vsync and frame-limit settings, render scale, and whether High Tick Rate is on;
  - whether you use the default graphics mode or Vulkan;
  - whether you use a controller (which one, wired or wireless) or keyboard and mouse;
  - whether you play on a monitor or a TV, and whether game mode is on;
  - whether it's worse in busy areas.
