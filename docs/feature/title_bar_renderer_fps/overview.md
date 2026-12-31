# Title bar: renderer + live fps

**Status:** merged · **Commits:** 5162170 (#291) · **Last checked against:** c8e993b

## What people saw before

The window title was just the game's name ("Fable 2 Recompiled", localized).
Which renderer was running, and how fast the game actually ran, took the F3
debug overlay or a log line to find out.

## What's different now

The title bar carries the name, the renderer and a live rate pair:

```
Fable 2 Recompiled - Vulkan - FPS/Host: 60/30
```

- The **renderer** is the one the window actually runs with — the same choice
  the launcher's Renderer dropdown made (D3D12 or Vulkan on Windows, Vulkan on
  Linux).
- The first number (**FPS**) is the real system's rate: frames presented to
  your display per second.
- The second (**Host**) is the guest's internal rate: how fast the emulated
  Xbox 360 actually renders. A 30 FPS game on a 60 Hz display reads `60/30`.

The numbers refresh once a second. The name stays localized like before, and
the fps part only appears once the guest is producing frames, so it never shows
a meaningless `0/0` at boot.
