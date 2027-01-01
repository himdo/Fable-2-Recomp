# Vulkan presentation recovery after an invalid swapchain: technical notes

**Status:** merged, not tested in game: [rexglue-sdk#61](https://github.com/himdo/rexglue-sdk/pull/61), in `master` since #318 moved the submodule to e85f09f · **Commits:** SDK e4d97b4 (rexglue-sdk#61), pin in 779aa24 (#318) · **Last checked against:** 779aa24

Ported from PR [#301](https://github.com/himdo/Fable-2-Recomp/pull/301) by
NSA88, where it was one part of a single `rexglue-sdk.patch` file. This port
takes only the presentation-recovery part, as a real commit on a
`himdo/rexglue-sdk` branch.

Paths are those of SDK 0.10. In 0.15 the change is in `src/gpu/xenos/host/presenter.cpp`.

## Symptom

When the Vulkan swapchain or window surface becomes invalid, the present is
dropped. This happens on minimize and restore, on alt-tab out of exclusive
fullscreen, on a resolution or monitor change, and when a display sleeps or
is unplugged. The window is then meant to reconnect on the next paint. If
that one follow-up paint does not get through, the window keeps its last
image (or stays black) until something resizes or restores it.

- **Reported:** PR #301 says only that its Vulkan changes "handle
  presentation recovery". Its patch adds a log line that suggests the case
  it saw: "not drawable yet, awaiting window state change". No exact steps
  to reproduce were given.
- **Not reproduced** here. The work was done on a Mac, which can't build the
  game.

## Root cause

Everything here is in the SDK's shared presenter (`src/ui/presenter.cpp`,
class `rex::ui::Presenter`).

- **Verified (code):** `VulkanPresenter::PaintAndPresentImpl` returns
  `PaintResult::kNotPresentedConnectionOutdated` in these cases:
  - `vkAcquireNextImageKHR` or `vkQueuePresentKHR` returns
    `VK_ERROR_OUT_OF_DATE_KHR`, `VK_ERROR_SURFACE_LOST_KHR` or
    `VK_ERROR_FULL_SCREEN_EXCLUSIVE_MODE_LOST_EXT`;
  - any other present error, which leaves an image acquired;
  - a failed submission.

  `Presenter::PaintAndPresent` then sets the connection state to
  `kConnectedOutdated`.
- **Verified (code):** `D3D12Presenter` never returns that result, so the
  path below is Vulkan-only in practice, even though the code is shared.
  `VK_ERROR_DEVICE_LOST` is a different result (`kGpuLostResponsible`) and is
  not part of this fix.
- **Verified (code):** on the UI thread, `Presenter::PaintFromUIThread` does
  not reconnect straight after a dropped present. It:
  1. sets the paint mode to `kNone`;
  2. asks for one more paint through
     `RequestPaintOrConnectionRecoveryViaWindow`;
  3. reconnects only when that next `PaintFromUIThread` runs.

  In `kNone` the guest output thread (`Presenter::RefreshGuestOutput`)
  neither paints nor asks for paints. So until that one paint arrives,
  nothing else starts a recovery. Only a window event can, such as a resize,
  a restore, or `SDL_EVENT_WINDOW_EXPOSED`.
- **Verified (code):** `RequestPaintOrConnectionRecoveryViaWindow` does
  nothing if `ui_thread_paint_requested_` is already set.
  `WindowSDL::RequestPaintImpl` also merges requests, using `paint_pending_`.
  `PaintFromUIThread` clears `ui_thread_paint_requested_` only after its
  `InSurfaceOnMonitorFromUIThread` check. On Windows that check fails while
  the window is on no monitor.
- **Inference:** the hang in #301 is a follow-up request lost to one of those
  merges or early returns. The exact sequence of events was not traced.

## What changed

SDK only (`thirdparty/rexglue-sdk`, branch `fix/vulkan-present-recovery`).
In the game repo only the submodule pointer changed, in #318 (779aa24).

`src/ui/presenter.cpp`:

- **`Presenter::PaintFromUIThread`:** after a UI-thread `PaintAndPresent`
  returns `kNotPresentedConnectionOutdated`, the presenter reconnects at once
  with `UpdateSurfacePaintConnectionFromUIThread`, while the UI thread still
  owns painting.
  - If it reconnects, the paint mode goes back to the one it should be (the
    guest output thread can present the next frame by itself). The presenter
    also asks for one more paint, so the frame that was dropped gets shown.
  - If it can't reconnect (the window has no area while minimized, or the
    swapchain can't be created), the state becomes
    `kUnconnectedRetryAtStateChange`. The next resize or restore then
    reconnects, as after any other failed connection. One info line is
    logged.
  - A suboptimal present (whose image was shown) still uses the old
    "reconnect on the next paint" path.
- **`Presenter::UpdateSurfacePaintConnectionFromUIThread`:** the function
  could write through a null `repaint_needed_out` on a first connection. It
  now checks for null there too, as it already did everywhere else. No
  current caller passes null on a first connection, so this guards against
  future callers.

Left out of #301's patch on purpose:

- The `FABLE2_TEST_RECONNECT` environment-variable switch, which faked one
  dropped present for testing. Environment-variable switches don't meet the
  project's standards, and a crash or hang fix doesn't need a switch.
- The `#if REX_PLATFORM_WIN32` around the change. The fix is not
  Windows-specific (Linux and Mac also use Vulkan), so it now applies on
  every platform.
- The `vulkan_presenter.cpp` and `include/rex/ui/vulkan/presenter.h` hunks.
  They hold the `fable_fresh_present` pacing cvar, not recovery: the
  `presented_guest_submission` and `guest_presented_at_ms` fields, and their
  reset in `PrepareForSwapchainRetirement`. They belong with the frame-pacing
  part of the #301 split. This fix does not depend on them.

No game functions are called, hooked or named. The change is host-side SDK
code only.

## Verification

- `clang++ -std=c++23 -fsyntax-only` on `src/ui/presenter.cpp`, with the
  SDK's include folders and the fmt, spdlog and toml++ submodules, on macOS
  (Apple clang 21). It passes. This checks only that the code compiles: the
  Windows-only (`REX_PLATFORM_WIN32`) parts of the file were not compiled.
- The game was built with this change in #318 (Windows Release, SDK e85f09f).
  The fix itself was not tested in the game.

## Not tested

The whole fix is untested in the game. It needs a Windows build and a Linux
build with the Vulkan renderer, checking each of these:

- minimize and restore (taskbar, Win+D);
- alt-tab out of exclusive fullscreen and back;
- switching between windowed, borderless and fullscreen;
- changing the desktop resolution while the game runs;
- display sleep and wake;
- unplugging a monitor, or moving the window to another one;
- with the F3 overlay or a menu open, so the UI thread does the painting;
- with nothing open, so the guest output thread presents.

In each case the game should keep updating after the event without a manual
resize. The log should show "Presentation to the swapchain image has been
dropped" followed by normal output, and no repeating reconnect lines.

## Follow-ups

- The guest output thread path (`RefreshGuestOutput` in
  `kGuestOutputThreadImmediately`) still waits for a UI paint after a dropped
  present. It hangs the same way if that request is lost. #301 did not change
  it.
