# Title bar FPS over-counts with VSync on: technical notes

**Status:** merged · **Commits:** 5162170 (#291) · **Last checked against:** 36d2191 (SDK 2118541)

## Symptom

With the launcher's **Vertical Synchronization** on (its default, `vsync = true`
in `fable_2.toml`), the title bar's first number reads monitor refresh + guest
frames: on a 60 Hz screen, ~90 while the game loads (guest 30) and 120 at the
main menu (guest 60). Reported by the maintainer while testing the
[title bar renderer + fps](../../feature/title_bar_renderer_fps/overview.md)
branch (36d2191), on Windows with `gpu_plugin = "xenos-vulkan"`, windowed
1920x1080, `frame_limit = 0`.

## Root cause: a gate-suppressed paint counted as a present

The title bar's FPS is `presenter->present_count()` sampled once a second
(`src/core/fable2_title_bar.h`). Two per-second producers feed the presenter:

1. every guest frame → `Presenter::RefreshGuestOutput` → a (forced) UI paint;
2. the continuous UI repaint, once per host vblank while any UI drawer is
   registered — which is always, the photo-mode dialog and the SDK's
   achievement toast keep one alive.

The [vsync present gate](../fps_cap/technical.md#vsync-on---host-runs-at-monitor-refresh--30-fps--root-cause--fix)
(the SDK's `Presenter::VsyncPresentGateAllows`) lets at most one of those reach
`Present`/`vkQueuePresentKHR` per host vblank, so the *display* is capped at the
refresh rate. The bug is only in the count:

- `Presenter::PaintAndPresent` (`thirdparty/rexglue-sdk/src/ui/presenter.cpp`)
  increments `present_count_` for `PaintResult::kPresented` /
  `kPresentedSuboptimal`;
- both backends returned **`kPresented`** when a gate skipped the present
  (`d3d12_presenter.cpp`, the vsync/host-limit/guest-pacer paths;
  `vulkan_presenter.cpp:1541`, before it even acquires a swapchain image).

So `present_count()` counted paints, not presents: (refresh + guest) per second
instead of the refresh rate. The gate itself was working — the run log shows it:
`vsync present gate: suppressed 30 host presents since the last second`
(`out/build/win-amd64-release/logs/fable_2_011.log`, loading screen, guest 30 →
90 attempted - 30 suppressed = 60 presented, exactly the 60 Hz monitor).

## Fix

New `PaintResult::kPresentSkipped` for "a gate kept this paint off the screen",
returned instead of `kPresented` by all four gate-skip paths. It is a success as
far as the callers are concerned (nothing failed; the continuous UI repaint
presents the fresh content on the next allowed paint) and falls into the same
`default:` branches they already had, but `PaintAndPresent` does not count it.

| File | Change |
| --- | --- |
| `thirdparty/rexglue-sdk/include/rex/ui/presenter.h` | `PaintResult::kPresentSkipped` + the `present_count()` comment |
| `thirdparty/rexglue-sdk/src/ui/presenter.cpp` | comment on why the counter skips it (the `if` is unchanged) |
| `thirdparty/rexglue-sdk/src/ui/d3d12/d3d12_presenter.cpp` | the three gate-skip returns |
| `thirdparty/rexglue-sdk/src/ui/vulkan/vulkan_presenter.cpp` | the gate-skip return |

The `host_frame_limit` and `pace_to_guest_vblank` gates returned `kPresented`
for the same reason and get the same value: both keep the surface showing the
last presented frame, so neither is a present.

No game-side code changed: `present_count()`'s only consumer here is
`src/core/fable2_title_bar.h`, which now gets the rate it documents. With
`vsync = false` nothing is gated, so the numbers are unchanged (every paint is a
real present).

## Names

None. Everything is SDK/runtime code; no guest function is called, hooked or
overridden.

## Verification

Windows, 60 Hz display, windowed 1920x1080, `vsync = true`, `frame_limit = 0`,
`build.cmd -release fable_2` (rebuilds the dual-backend SDK first). The window
title was sampled every 3 s while the game booted to the main menu:

| Renderer | loading | main menu |
| --- | --- | --- |
| Vulkan (`gpu_plugin = "xenos-vulkan"`) | `FPS/Host: 60/30` (once `60/25` while streaming) | `FPS/Host: 60/60` |
| D3D12 (`gpu_plugin = "xenos"`) | `FPS/Host: 60/30` (once `60/25`) | `FPS/Host: 60/60` |

Before the fix the same screen read refresh + guest (`90/30`, then `120/60`).
The gate's own log line agrees: at the main menu it reports
`vsync present gate: suppressed 60 host presents since the last second`
(`out/build/win-amd64-release/logs/fable_2_013.log`) — 120 paints attempted,
60 dropped by the gate, **60 presented**, which is what the title now shows.
Both runs ended through the normal "Window closing, shutting down..." path (no
crash). `python -m pytest`, `dotnet run --project tests/Fable2.Launcher.ConfigTests -c
Release` and `tests\run_native_tests.cmd` pass unchanged (750 passed / launcher
roundtrips / all native assertions), before and after the change.

## Not tested

- Linux: the present gate is Win32-only (`VsyncPresentGateAllows` returns true
  elsewhere, see
  [vsync_option_no_effect](../../fix/vsync_option_no_effect/technical.md)), so on
  native Linux the counter was already counting real presents. No Linux machine
  was used for this change.
- VRR (G-Sync/FreeSync) and borderless/exclusive fullscreen: the counting fix is
  display-mode independent, but those modes were not re-checked.
- A refresh rate that is not a multiple of 30 (for example 144 Hz): the gate
  caps at the refresh rate either way, the exact number was not measured here.
