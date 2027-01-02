# Title bar: renderer + live fps

**Status:** merged · **Commits:** 5162170 (#291), eb53aad (#374) · **Last checked against:** 85ff8f0

## What people saw before

The window title was just the game's name ("Fable 2 Recompiled", localized).
Which renderer was running, and how fast the game actually ran, took the F3
debug overlay or a log line to find out.

## What's different now

The title bar carries the name, the renderer and the live frame rate:

```
Fable 2 Recompiled - Vulkan - FPS: 60
```

- The **renderer** is the one the window actually runs with — the same choice
  the launcher's Renderer dropdown made (D3D12 or Vulkan on Windows, Vulkan on
  Linux).
- **FPS** is how many new frames the game draws per second. It can be lower
  than your monitor's refresh rate, also with VSync on and no frame limit.

Until SDK 0.15 there were two numbers, `FPS/Host: 144/60`. The first also
counted the same picture shown again at every refresh. SDK 0.15 shows only new
frames, so both numbers were always the same.

The number refreshes once a second. The name stays localized like before, and
the fps part only appears once the guest is producing frames, so it never shows
a meaningless `0` at boot.
