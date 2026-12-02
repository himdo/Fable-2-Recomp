# Vsync option has no effect: technical notes

**Status:** no commit yet (research only) · **Commits:** none · **Last checked against:** 57dfcbf

Claims are labelled **Verified** (checked in this repo), **Reported** (a source says so, not checked here) or **Inference** (reasoned, not tested). Source: issue #262, as summarised on 2 Dec 2026. The issue wasn't re-read from this machine (`gh` wasn't signed in).

**Blocked on the reporter:** delta4o asked for the OS, PC specs and GPU driver, with no reply yet.

## Symptom

- **Reported (#262, hroedrich-alt):** ticking the Vsync option doesn't work. No other detail.
- Not known: how they checked (tearing still visible? FPS above the refresh rate?), the display's refresh rate, the display mode, and the frame-limit settings.

## Root cause

Unknown. What the setting does today:

- **Verified:** the launcher's "Vertical synchronization" checkbox (`VsyncCheck` in `launcher/Fable2.Launcher/MainWindow.xaml`) is written as `vsync = true|false` into `fable_2.toml` next to the exe, the SDK's cvar file, not `fable2_config.toml` (`GraphicsSettings.Create` in `launcher/Fable2.Launcher/GraphicsSettings.cs`, saved from `MainWindow.xaml.cs`). The same call writes `frame_limit`, `host_frame_limit` and `guest_vblank_pacing` (true only for the 30 FPS limit).
- **Verified (SDK at 22ef700):** in the D3D12 presenter, `vsync` only gates *how many* presents happen. `VsyncPresentGateAllows()` in `src/ui/d3d12/d3d12_presenter.cpp` skips a present if one already happened on this host vblank. The present itself still uses sync interval 0 and allows tearing where DXGI supports it. The SDK comment says this is deliberate, so a 144 Hz monitor never paces a 30 or 60 Hz guest. Background in [fps_cap](../fps_cap/technical.md#vsync-on---host-runs-at-monitor-refresh--30-fps--root-cause--fix).
- **Verified:** the `vsync` cvar also paces the SDK's guest vblank worker ([fps_cap](../fps_cap/technical.md)).

Hypotheses, all **Inference**:

1. **Most likely:** "vsync on" caps the present rate at the refresh rate, but presents aren't aligned to the scanout, so the picture can still tear. A player who looks for tearing would conclude the option does nothing.
2. The FPS counter the player uses may count something other than presents (guest frames, for example), so it can read above the refresh rate with vsync on.
3. Backend or OS differences: the Vulkan presenter, Linux, Proton, or a display mode where tearing isn't supported may behave differently.

## Proposed fixes

1. Get the missing info below.
2. Reproduce on Windows with D3D12 in windowed, borderless and exclusive fullscreen, and on Vulkan. Check for tearing (a fast horizontal camera pan) and measure the present rate.
3. If hypothesis 1 holds, decide what "vsync on" should mean. One option: present with sync interval 1 and no tearing flag when `vsync` is on, and keep today's behaviour when it's off. Check the effect on frame pacing at refresh rates that aren't a multiple of 30, and on input lag ([input_lag](../input_lag/technical.md)).
4. Make the launcher description match what the option actually does.

## What changed

Nothing yet.

## Verification

How to test a fix: with vsync on, no tearing during a fast pan and the present rate at or below the refresh rate, at 60 Hz and at a high refresh rate, on D3D12 and Vulkan, in each display mode. With vsync off, behaviour unchanged.

## Not tested

- Not reproduced. The Vulkan presenter wasn't read.

## Missing info to request

- OS, GPU, driver version, display refresh rate, and whether variable refresh (G-Sync/FreeSync) is on.
- Display mode (windowed, borderless, exclusive fullscreen) and backend (default or Vulkan).
- The frame limit and host frame limit set in the launcher, and whether High Tick Rate is on.
- How they saw that vsync was off: tearing, or an FPS reading above the refresh rate (and which counter).
