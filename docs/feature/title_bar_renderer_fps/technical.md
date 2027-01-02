# Title bar renderer + fps: technical notes

**Status:** merged · **Commits:** 5162170 (#291), eb53aad (#374) · **Last checked against:** 85ff8f0

## Goal

The window title shows the game's name, the selected renderer and a live
meter: `Fable 2 Recompiled - Vulkan - FPS: 60`, the guest's frame rate.

## Design

- `src/core/game_branding.h`: the title is composed, not stored —
  `ComposeTitle(locale)` joins the localized `Game_WindowTitle`, the renderer
  name and the `FPS: 60` meter. `RendererName()` (a string set
  once by the app) and the `TitleGuestFps()` atomic (whole
  fps, -1 = not measured) are the shared state. `ApplyTitle` now composes via
  `ComposeTitle`, so the existing locale-swap path (the menu-rebuild hook
  through `TitleRefreshCallback`) picks the meter up for free. The renderer
  names and the fps label are proper nouns / a meter label, not prose, so they
  stay English literals; the name stays localized.
- `src/core/fable2_title_bar.h`: the sampler. A background thread wakes every
  second (`kIntervalMs`) and reads the guest's rate from
  `rex::gpu::FrameStats::frame_time_ms`, the average time between guest frames.
  There was a second number, the host's presents per second
  ([title_bar_fps_overcount](../../fix/title_bar_fps_overcount/technical.md)).
  Since SDK 0.15 the window is only drawn for a new frame, so the two were the
  same and it was removed.
  The pure math (`GuestFpsFromFrameUs`) is separate
  from the thread loop for the native tests. After each sample it calls the
  app's refresh callback, which posts the title rebuild to the UI thread
  (`PostTask`, fire-and-forget — the same pattern as the locale swap).
- `src/core/fable_2_app.h`: `OnPreSetup` names the renderer after the
  driver that runs (`GetGraphics().GetDriverName()`): "D3D12" or "Vulkan".
  `OnPostSetup` starts the ticker (the graphics system as the
  provider, queried per sample so it is null-safe before the renderer exists);
  `OnShutdown` stops and joins it before teardown.
- The meter is left out of the title until the guest has produced a frame
  (`TitleGuestFps > 0`), so boot never shows `0`.

## Verification

- `tests/native/test_title_bar.cpp` (run by `tests\run_native_tests.cmd`):
  the composed title at every stage (name only, + renderer, + meter, meter
  suppressed before the first guest frame, localized name) and the sampler's
  rounding math.
- Game run on Windows (this machine): the title bar shows the renderer and
  the live rates; checked with D3D12 and Vulkan.
- Not checked: the Linux build's title bar (no Linux machine for this change).
