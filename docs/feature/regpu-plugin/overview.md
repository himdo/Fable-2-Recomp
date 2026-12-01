# ReGPU plugin (Direct3D 12 renderer): overview

**Status:** open PR · **Commits:** — · **Last checked against:** 50778ec

## What it does

Fable 2 keeps its CPU side unchanged: the recompiled guest still runs through ReXGlue. The graphics
are moved to **ReGPU**, a small, modern Direct3D 12 renderer of the Xbox 360 GPU (Xenos), instead
of the usual D3D12 Xenia-based renderer. The game still runs on the same build and launch.

## What's different now

- A third GPU plugin ships next to the exe: `rexgpu-regpu.dll` (plus Microsoft's
  `d3dcompiler_47.dll`, which ReGPU loads to compile shaders).
- The game can be started with `--gpu_plugin=regpu` to use it. The default renderer (xenos) is
  unchanged; you opt in at launch.

## What players need to do

Nothing — the plugin is optional. To try it: start the game with `--gpu_plugin=regpu` (e.g.
`fable2.exe --gpu_plugin=regpu`). The usual launcher and config are unchanged.

## Known issues

- **Not pixel-verified**: the game starts and renders, but it has not been played end-to-end.
  shader or rendering bugs would need a closer look.
- **Resolution scale doesn't reach the plugin yet**: the launcher writes `resolution_scale` to
  `fable_2.toml`, but the cvar reads back as empty in the plugin (it is `kRequiresRestart`), so
  the scene renders at the launcher's output size (`window_width`/`window_height`) with 4x MSAA
  rather than at the scale's size. A `--window_width` flag or `REGPU_RES` sets the size directly.
- **The game may crash** (access violation logged in `fable2_crash.log`) — that crash also happens
  with the default renderer and is not caused by the plugin.
- **Frame capture and console overlays don't work on the plugin** (ReGPU presents into ReXGlue's
  window and doesn't provide the SDK's presenter/ImGui, so the F12 capture and the console
  overlay stay unavailable). The **F3 debug overlay works**: pressing F3 toggles a readout of
  the guest frame rate ("Guest: X FPS (Y ms)") drawn over the frame.
- **The launcher doesn't know the plugin**; `--gpu_plugin=regpu` must be passed by hand.
