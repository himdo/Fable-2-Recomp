# Vsync option has no effect: technical notes

**Status:** no commit yet (research only) · **Commits:** none · **Last checked against:** 57dfcbf (SDK 22ef700)

Claims are labelled **Verified** (checked in this repo, in the SDK at the pinned commit, or in the named upstream source), **Reported** (a source says so, not checked here) or **Inference** (reasoned, not tested). SDK paths are relative to `thirdparty/rexglue-sdk/`. The upstream comparison is xenia-canary `canary_experimental`, fetched on 2 Dec 2026.

The code was read on a Mac without game files, so nothing was built or run.

## Symptom

- **Reported (#262, hroedrich-alt, 29 Nov 2026):** "Checking the option isn't working." No other detail.
- **Reported (#262, delta4o, 2 Dec 2026):** asked for the OS, PC specs and GPU driver version. No reply yet (checked 2 Dec 2026 through the public GitHub API).
- Not known: how they judged it (tearing still visible, or an FPS reading above the refresh rate), the refresh rate, the display mode, the backend and the frame-limit settings.

## Summary

- **The checkbox never makes presentation tear-free.** With `vsync = true`, the D3D12 presenter still calls `Present(0, DXGI_PRESENT_ALLOW_TEARING)`, and the Vulkan presenter still prefers `IMMEDIATE` mode. Nothing in the present path ever uses sync interval 1 or FIFO because of `vsync`. That's the bug, by design inherited from xenia.
- **What `vsync = true` does change:** at most one host present per monitor refresh (Windows only), the guest vblank rate when the 30 FPS cap is chosen, and whether the GPU command processor sleeps or spins while the guest waits. None of these is visible as "vsync" to a player.
- **Why the player sees no difference either way:** in windowed mode the desktop compositor stops tearing whether vsync is on or off; in borderless or exclusive fullscreen the game tears whether vsync is on or off. The in-game F3 counter shows *guest* frames, so it doesn't move either.
- **Smallest fix, launcher-only:** when the checkbox is ticked, also write `d3d12_allow_variable_refresh_rate_and_tearing = false` and `vulkan_allow_present_mode_immediate = false`. Both cvars already exist in the SDK. Proper fix: make the presenters read `vsync` themselves (SDK fork).

## Root cause

### Where the checkbox goes

- **Verified:** the checkbox is `VsyncCheck` (`launcher/Fable2.Launcher/MainWindow.xaml:213`), on by default (`MainWindow.xaml.cs:590`, and every preset sets it on at `:758`). Its description is `Launcher_DescriptionVerticalSync` in `locales.txt:160-161`: "Synchronizes display pacing; may limit FPS below the selected cap."
- **Verified:** `GraphicsSettings.Create` (`launcher/Fable2.Launcher/GraphicsSettings.cs:42`) writes it as `vsync = true|false`, a root key of `fable_2.toml` next to the exe (the SDK's cvar file, not `fable2_config.toml`). The same call writes `frame_limit`, `host_frame_limit`, `fullscreen`, `fullscreen_exclusive` and `guest_vblank_pacing`, which is true only for the 30 FPS cap (`:47`). `LauncherConfigFile.WriteValues` only rewrites the keys it manages and keeps every other root line, so hand-added cvars survive a launcher save (`LauncherConfigFile.cs:44-80`).
- **Verified:** fable_2 itself never reads or sets `vsync` (no use in `src/`). It's the SDK cvar `REXCVAR_DEFINE_BOOL(vsync, true, "GPU", "Enable vertical sync")` (`src/graphics/command_processor.cpp:41`).

### Everything `vsync` touches (SDK 22ef700)

| Where | With `vsync = true` | With `vsync = false` |
|---|---|---|
| Host present gate, `Presenter::VsyncPresentGateAllows()` (`src/ui/presenter.cpp:1636-1671`) | At most one `Present` per host vblank tick; later paints in the same refresh are skipped (`d3d12_presenter.cpp:1150`, `vulkan_presenter.cpp:1541-1542`) | No cap: guest frames and UI repaints each present |
| Guest vblank worker (`src/graphics/graphics_system.cpp:164-173`) | Guest vblank at the guest video mode's refresh (60 Hz) **only if** `guest_vblank_pacing` is also true | Guest vblank every 1 ms |
| `WAIT_REG_MEM` long waits (`src/graphics/command_processor.cpp:1206-1210`) | Sleeps `wait / 0x100` ms | Yields and spins |
| The `Present` call itself (`d3d12_presenter.cpp:1171-1181`) | **Unchanged:** sync interval 0, `DXGI_PRESENT_RESTART`, plus `DXGI_PRESENT_ALLOW_TEARING` when the swap chain allows it | Same |
| Vulkan present mode (`vulkan_presenter.cpp:1384-1404`) | **Unchanged:** `IMMEDIATE` if available, else `MAILBOX`, else `FIFO_RELAXED`, else `FIFO` | Same |

- **Verified:** the gate is Win32-only. On other platforms `VsyncPresentGateAllows()` returns true (`presenter.cpp:1668-1669`), so on native Linux `vsync` doesn't touch presentation at all.
- **Verified:** on Windows the gate needs host vblank ticks, which `DXGIUITickThread` produces with `IDXGIOutput::WaitForVBlank` (`presenter.cpp:1782-1810`), and only while a UI drawer is registered (`AreUITicksNeededFromUIThread`, `include/rex/ui/presenter.h:862-871`). In fable_2 one always is: an `ImGuiDialog` registers itself in its constructor (`src/ui/imgui_dialog.cpp:20-22`), and both the photo mode dialog (created in `OnCreateDialogs`, `src/core/fable_2_app.h:835-837`) and the SDK's achievement toast (`src/ui/rex_app.cpp:461-465`) live for the whole session. So on Windows the gate is always live. This matches the analysis in [fps_cap](../fps_cap/technical.md#vsync-on---host-runs-at-monitor-refresh--30-fps--root-cause--fix), which added the gate.
- **Verified:** the tearing flag comes from a separate cvar. `d3d12_allow_variable_refresh_rate_and_tearing` (default true, `d3d12_presenter.cpp:33`) adds `DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING` when DXGI supports it (`:411-415`), and the present passes `DXGI_PRESENT_ALLOW_TEARING` whenever the swap chain has that flag (`:1181`). The swap chain is flip-discard with 3 buffers (`:398`, `:408`; `include/rex/ui/d3d12/d3d12_presenter.h:175`), and DXGI fullscreen is never used: Alt+Enter is disabled (`:428-431`) and "exclusive" fullscreen is an SDL display-mode switch (`src/ui/window_sdl.cpp:324`), so the tearing flag stays valid in every display mode.
- **Verified:** on Vulkan, the present mode is picked only from the three `vulkan_allow_present_mode_*` cvars (`vulkan_presenter.cpp:52-59`, default all true). `vsync` isn't consulted.

### Why the player can't see a difference

- **Reported (Microsoft's DXGI flip-model documentation):** a windowed flip-model swap chain that the desktop compositor (DWM) composes never tears; tearing with `ALLOW_TEARING` needs independent flip, which in practice means borderless or exclusive fullscreen covering the monitor.
- **Inference:** so in **windowed** mode the picture is tear-free with vsync on or off, and in **borderless/exclusive** (the launcher presets pick borderless, `MainWindow.xaml.cs:756`) it tears with vsync on or off. The present gate keeps presents at or below the refresh rate, but each one still lands mid-scanout.
- **Verified:** the F3 overlay shows "Guest: N FPS" (`src/ui/overlay/debug_overlay.cpp:39`), fed by the guest frame counter, not by presents. With a guest frame limit above the refresh rate (the launcher offers 120–240 and Unlimited), F3 keeps reading above the refresh rate with vsync on. External overlays that count presents (RTSS, Steam) would show the cap.
- **Inference:** at the 60 FPS cap on a 60 Hz monitor, the only visible effect of the gate is none at all: the guest already presents about once per refresh.

### Interactions

- **30 FPS cap:** the launcher sets `guest_vblank_pacing = true` only for this cap (`GraphicsSettings.cs:47`). With vsync off, the guest vblank runs at 1 kHz anyway (`graphics_system.cpp:172-173`), so the 30 FPS cap then rests only on `frame_limit`. **Inference:** unticking vsync at the 30 FPS cap changes the game's pacing source, not just presentation.
- **Host frame limit:** `host_frame_limit` is its own gate after the vsync gate (`d3d12_presenter.cpp:1159`); it caps presents but doesn't align them either.
- **High Tick Rate:** not touched by `vsync` (no reference in the presenter or vblank code).
- **G-Sync/FreeSync (VRR):** **Inference:** today's sync-interval-0 + `ALLOW_TEARING` is exactly what VRR needs in borderless, which is why xenia chose it. With VRR on and the frame rate under the refresh rate, there's no tearing to see, so vsync "does nothing" there too. A fix that drops the tearing flag must stay off when vsync is off, so VRR players keep today's behaviour.
- **Vulkan present modes:** `IMMEDIATE` tears; `MAILBOX` never tears and drops stale frames (lowest-latency tear-free); `FIFO` waits for the refresh (true vsync, most latency). The SDK marks the swap chain as implicitly vsynced only for FIFO (`vulkan_presenter.cpp:1039`).
- **Input latency:** see [input_lag](../input_lag/technical.md). **Inference:** dropping only the tearing flag (D3D12) or `IMMEDIATE` (Vulkan → `MAILBOX`) adds at most about one refresh of delay, because flip-discard and mailbox replace queued frames instead of queuing them. True sync interval 1 / `FIFO` with 3 buffers can queue up to two more frames, which is the classic vsync input lag.

### xenia-canary

- **Verified (canary_experimental):** the same design. `d3d12_presenter.cc:1112-1122` presents with sync interval 0 and `ALLOW_TEARING`, `vulkan_presenter.cc:1229-1250` prefers `IMMEDIATE`, and the `vsync` cvar is a guest frame-rate limiter (`gpu/graphics_system.cc:158-171`: with vsync on and no `framerate_limit`, it limits to 60). So canary has no host vsync either; its users get tear-free output by turning off the tearing or immediate-mode cvars, or with the driver's vsync override. Nothing more to port.

## Corrections to the first version of this doc

- "Caps the present rate at the refresh rate" is right, but only on Windows; on native Linux the gate does nothing. On Windows it's always active in fable_2 because the photo mode dialog and the achievement toast keep a UI drawer registered.
- Hypothesis 2 (the FPS counter counts something else) is now **Verified** for the in-game F3 counter: it counts guest frames.
- "The Vulkan presenter wasn't read": it has now been read. It ignores `vsync` for its present mode and prefers `IMMEDIATE`.
- New: the checkbox also changes the 30 FPS cap's pacing source and the command processor's sleep/spin behaviour.
- New: in windowed mode there's no tearing to remove, so the option can't show an effect there.

## Proposed fixes (ranked by value for effort)

1. **Launcher: make the checkbox mean tear-free (repo only, small, low risk).** In `GraphicsSettings.Create`, also write `d3d12_allow_variable_refresh_rate_and_tearing = !vsync` and `vulkan_allow_present_mode_immediate = !vsync`, and add both to `ManagedKeys`. Extend `tests/Fable2.Launcher.ConfigTests/Program.cs` (it already checks `vsync`). Result with vsync on: D3D12 presents without tearing (flip-discard replaces queued frames), Vulkan picks `MAILBOX` (or `FIFO_RELAXED`/`FIFO` if that's missing). With vsync off: unchanged, VRR included. Downside: someone who sets `vsync` by hand or through `REX_VSYNC` doesn't get it.
2. **Update the description** `Launcher_DescriptionVerticalSync` in `locales.txt` to say what the option does after fix 1 (for example "Prevents tearing; turn off for G-Sync/FreeSync or the lowest latency"), and the other locales' lines with it.
3. **SDK fork: presenters read `vsync` (medium, low–medium risk).** D3D12: leave out `DXGI_PRESENT_ALLOW_TEARING` at present time when `vsync` is on (the swap chain can keep the flag; that's allowed). Vulkan: include `vsync` in the present-mode choice and recreate the swap chain when it changes. This covers hand-edited configs, env vars and any future in-game toggle, and makes fix 1's extra keys unnecessary.
4. **Optional strict vsync (SDK fork, larger, higher risk).** A mode with sync interval 1 / `FIFO`, paired with `SetMaximumFrameLatency(1)` or a waitable swap chain to limit queued frames. Check frame pacing at refresh rates that aren't a multiple of 30 (the reason xenia avoided it) and input lag before offering it.
5. **Decouple the side effects (later).** The 30 FPS pacing (`guest_vblank_pacing`) and the `WAIT_REG_MEM` sleep shouldn't depend on a display option. The launcher already decouples half of the first one; doing the rest is an SDK change and needs a check of the 30 FPS mode.

## Names needed

None. Everything involved is launcher or SDK code; no guest function is called, hooked or overridden.

## What changed

Nothing yet.

## Verification

Windows test plan for fix 1 (or 3), D3D12 and Vulkan, at 60 Hz and at a high refresh rate:

- In borderless and exclusive fullscreen, a fast horizontal camera pan: tearing with vsync off, none with vsync on.
- In windowed mode: no tearing either way (expected), and the log's "vsync present gate" line still appears with vsync on.
- The log's `VulkanPresenter: Created ... presentation mode` line shows `MAILBOX` (or FIFO) with vsync on and `IMMEDIATE` with it off.
- With VRR on and vsync off: VRR still engages (monitor OSD refresh tracks the frame rate).
- At the 30 FPS cap, the game still runs at 30 with vsync on and off.
- Latency: with the probe or phone-video method from [input_lag](../input_lag/technical.md), vsync on should add no more than about one refresh.

## Not tested

- Nothing was built or run, and #262 wasn't reproduced.
- The DXGI and Vulkan behaviour in "Why the player can't see a difference" comes from the APIs' documented behaviour, not from a test on this game.
- Whether a driver-panel vsync override takes effect on this flip-model swap chain.
- Proton: whether Wine's `WaitForVBlank` produces steady ticks for the present gate.

## Missing info to request

- OS, GPU, driver version, display refresh rate, and whether variable refresh (G-Sync/FreeSync) is on.
- Display mode (windowed, borderless, exclusive fullscreen) and backend (default or Vulkan).
- The frame limit and host frame limit set in the launcher, and whether High Tick Rate is on.
- How they saw that vsync was off: tearing, or an FPS reading above the refresh rate (and which counter: F3 or an external one).

## Sources

1. [Vsync not working · Issue #262 · himdo/Fable-2-Recomp](https://github.com/himdo/Fable-2-Recomp/issues/262)
2. [For best performance, use DXGI flip model (Microsoft Learn)](https://learn.microsoft.com/en-us/windows/win32/direct3ddxgi/for-best-performance--use-dxgi-flip-model)
3. [Variable refresh rate displays (Microsoft Learn)](https://learn.microsoft.com/en-us/windows/win32/direct3ddxgi/variable-refresh-rate-displays)
4. [xenia-canary (canary_experimental)](https://github.com/xenia-canary/xenia-canary/tree/canary_experimental)
