# Title bar renderer + fps: technical notes

**Status:** merged · **Commits:** 5162170 (#291) · **Last checked against:** c8e993b

## Goal

The window title shows the game's name, the selected renderer and a live
meter: `Fable 2 Recompiled - Vulkan - FPS/Host: 60/30`, where the first number
is the real system's frame rate and the second the guest's internal one.

## Design

- `src/core/game_branding.h`: the title is composed, not stored —
  `ComposeTitle(locale)` joins the localized `Game_WindowTitle`, the renderer
  name and the `FPS/Host: real/internal` meter. `RendererName()` (a string set
  once by the app) and the `TitleRealFps()`/`TitleGuestFps()` atomics (whole
  fps, -1 = not measured) are the shared state. `ApplyTitle` now composes via
  `ComposeTitle`, so the existing locale-swap path (the menu-rebuild hook
  through `TitleRefreshCallback`) picks the meter up for free. The renderer
  names and the fps label are proper nouns / a meter label, not prose, so they
  stay English literals; the name stays localized.
- `src/core/fable2_title_bar.h`: the sampler. A background thread wakes every
  second (`kIntervalMs`) and reads:
  - the **real system's rate** from the presenter's host present count
    (`rex::ui::Presenter::present_count()` — "guest output and UI repaints"),
    as a delta over the sample window. A paint a present gate skipped
    (`PaintResult::kPresentSkipped`) is not counted, so with vsync on this is the
    monitor refresh rate, not refresh + guest frames —
    [title_bar_fps_overcount](../../fix/title_bar_fps_overcount/technical.md) is
    what fixed that;
  - the **guest's rate** from `rex::perf::GetSnapshotCounter(kFrameTimeUs)`,
    the GPU plugin's per-guest-swap frame time — the same source the F3
    overlay's "Guest: X FPS" line reads via `SetGuestFrameStats`.
  The pure math (`HostFpsFromPresents`, `GuestFpsFromFrameUs`) is separate
  from the thread loop for the native tests. After each sample it calls the
  app's refresh callback, which posts the title rebuild to the UI thread
  (`CallInUIThread`, fire-and-forget — the same pattern as the locale swap).
- `src/core/fable_2_app.h`: `OnPreSetup` names the renderer with the same
  mapping as the launcher's dropdown (`xenos-vulkan` -> "Vulkan"; `xenos` ->
  "D3D12" on Windows, "Vulkan" on Linux, whose SDK build has no D3D12).
  `OnPostSetup` starts the ticker (`GetWindowPresenter(window())` as the
  provider, queried per sample so it is null-safe before the renderer exists);
  `OnShutdown` stops and joins it before teardown.
- The meter is left out of the title until the guest has produced a frame
  (`TitleGuestFps > 0`), so boot never shows `0/0`.

## Verification

- `tests/native/test_title_bar.cpp` (run by `tests\run_native_tests.cmd`):
  the composed title at every stage (name only, + renderer, + meter, meter
  suppressed before the first guest frame, localized name) and the sampler's
  rounding math.
- Game run on Windows (this machine): the title bar shows the renderer and
  the live rates; checked with D3D12 and Vulkan.
- Not checked: the Linux build's title bar (no Linux machine for this change).
