# Input lag: technical notes

**Status:** no commit yet (research only) · **Commits:** none · **Last checked against:** 57dfcbf (SDK 22ef700)

Claims are labelled **Verified** (checked in this repo, in the SDK at the pinned commit, or in the named upstream source), **Reported** (a source says so, not checked here) or **Inference** (reasoned, not tested). SDK paths are relative to `thirdparty/rexglue-sdk/`. SDL paths are in SDL3 at the commit the SDK pins (`thirdparty/sdl3` at 147a8ee), read from the upstream repository. The xenia-canary comparison is `canary_experimental`, fetched on 2 Dec 2026. Symptom source: the project's Discord (21 Nov to 2 Dec 2026), as summarised on 2 Dec 2026.

The code was read on a Mac without game files, so nothing was built, run or measured.

## Symptom

- **Reported (two players on Discord):** a very noticeable delay between a button press and the action on screen. One played at 2× internal resolution with no frame generation; the other is rexed02, whose fork claims to reduce it ([community_60fps_fork](../community_60fps_fork/technical.md)).
- **Reported (himdo):** some players report a lot of input lag, but himdo doesn't see it, so can't debug it. PRs welcome.

## Summary

- **The biggest delays are the game's own and the same on every PC.** Gameplay runs on the 15 Hz LF tick, the game reads the pad about every 33 ms, and characters and the camera are drawn blended between the last two LF poses. Together that's up to roughly 130 ms before the hero visibly finishes reacting, at the default tick rate. High Tick Rate halves those stages, so it's the largest single setting difference.
- **On top of that, several PC-dependent stages add up to a few frames each:** Vulkan (no frame-start GPU sync, so up to 3 frames queued when the GPU is the limit), windowed mode (desktop composition), the vsync checkbox (presents held until the next refresh), a controller (its state is refreshed only once per UI-thread pass, about once per refresh) and the display itself. These explain "some players feel it, others don't" better than any single bug.
- **Nothing measures it yet.** Existing logs give the guest's poll rate and frame times, but not press-to-present. A Windows-only probe that logs press-to-sample and swap-to-present is proposed below.

## The latency chain

### Worst case per stage, at 60 Hz and about 60 FPS, launcher defaults

Launcher defaults (Verified): default graphics mode (D3D12), borderless (`launcher/Fable2.Launcher/MainWindow.xaml.cs:467`), vsync on (`:476`, `:590`), guest frame limit "Unlimited" and host frame limit "Unlimited" (`:471`, `:475`), High Tick Rate off (`config/fable2_config.toml:239`), GPU Frame Sync on (`:365`).

| # | Stage | Where | Worst case | Label |
|---|---|---|---|---|
| 1 | Controller to PC | USB or Bluetooth polling | about 1–8 ms (USB), more over Bluetooth | Reported (typical values) |
| 2 | Host copy of the pad state | SDL pad state is refreshed on the UI thread, roughly once per UI loop pass | 0–17 ms for a controller; 0 for keyboard and mouse | Verified code, Inference timing |
| 3 | Guest reads the pad | about every 33 ms | 0–33 ms | Reported (measured, see below) |
| 4 | Gameplay reacts on the next LF tick | 15 Hz (30 Hz with High Tick Rate) | 0–67 ms (0–33); overlaps with 3 | Verified (docs), Inference overlap |
| 5 | Drawing blends between the last two LF poses | `Pose_BlendForDraw_8222E300` | the new pose is fully shown one LF tick later: up to 67 ms (33) | Verified (docs), Inference effect |
| 6 | Guest CPU to GPU command buffering | the guest's ring buffer | unknown | Not measured |
| 7 | Rendering the frame | one frame time | about 17 ms | Inference |
| 8 | GPU frames in flight | D3D12 with GPU Frame Sync: at most 1; Vulkan, or D3D12 with it off: up to 3 when the GPU is the limit | 0–17 ms / 0–50 ms | Verified code, Inference timing |
| 9 | Guest output to present | always through the UI thread in fable_2 | under 1 ms normally | Verified code, Inference timing |
| 10 | Vsync present gate | only with vsync on | 0–17 ms | Verified code, Inference timing |
| 11 | Present to screen | borderless/exclusive with tearing: immediate; windowed: desktop composition | 0 / about +17 ms | Reported (Microsoft docs) |
| 12 | The display | monitor or TV processing | 0 to 100+ ms (a TV without game mode) | Reported (general) |

At 30 FPS every frame-based stage (7, 8) doubles; at 144 Hz every refresh-based stage (2, 10, 11) shrinks to about 7 ms.

### 1–2. From the controller to the host's copy

- **Verified:** the default input backend is SDL (`REXCVAR_DEFINE_STRING(input_backend, "sdl", ...)`, `src/input/input_system.cpp:27`). fable_2 builds on the default input system and adds its keyboard/mouse pad and the console pad (`src/core/fable_2_app.h:146-155`).
- **Verified:** the SDL driver never reads the controller itself when the guest asks. `SDLInputDriver::GetDeviceState` (`src/input/sdl/sdl_input_driver.cpp:194`) calls `QueueControllerUpdate()`, which only *posts* an `SDL_PumpEvents` call to the UI thread (`:671-681`), then returns the state built from events that have already arrived (`DrainAndLock`, `:410-421`). So the guest always gets the state as of the UI thread's last pump.
- **Verified (SDL3 at 147a8ee):** on the UI thread, `SDL_WaitEvent` pumps (and so updates joysticks, `SDL_PumpEventMaintenance` → `SDL_UpdateJoysticks`) on entry and at least every 1 ms while a joystick is open (`src/events/SDL_events.c:1557-1570`, `:1594-1648`).
- **Verified:** but in fable_2 the UI thread spends most of its time outside `SDL_WaitEvent`. The SDK's ImGui drawer is always registered (the photo mode dialog lives for the whole session, `src/core/fable_2_app.h:835-837`; `ImGuiDialog` registers itself, SDK `src/ui/imgui_dialog.cpp:20-22`), and while any dialog exists the drawer asks for a repaint after every frame (SDK `src/ui/imgui_drawer.cpp:439-445`). Each repaint waits in `WaitForUITickFromUIThread` (SDK `src/ui/presenter.cpp:500`, `:1600-1627`), a condition-variable wait for the next monitor vblank or a new guest frame, during which SDL isn't pumped.
- **Inference:** so the controller state the guest reads is refreshed about once per UI loop pass, roughly once per monitor refresh or guest frame, whichever comes first: up to about 17 ms stale at 60 Hz, 7 ms at 144 Hz.
- **Verified:** keyboard and mouse don't have this delay. `KeyboardGamepadDriver` reads keys with `GetAsyncKeyState` and the cursor with `GetCursorPos` at the moment the guest polls (`src/input/keyboard_gamepad.h:346`, `:412`).
- **Verified:** the alternative Windows backend `input_backend = "xinput"` calls `XInputGetState` at the moment the guest polls (SDK `src/input/xinput/xinput_input_driver.cpp:189-210`). Nothing in fable_2 or the launcher sets it.
- **Verified (canary_experimental):** xenia-canary's SDL driver has the same `QueueControllerUpdate` design (`src/xenia/hid/sdl/sdl_input_driver.cc:890-896`).

### 3–5. The game's own timing

- **Reported (measured on 2026-11-11, in a code comment):** the guest polls the keyboard/mouse pad about every 33 ms, with jitter (`src/input/mouse_stick.h:98-99`). The guest reads all four pad slots through `InputGetPadState_822B2D60` ([two_controller_black_menu](../two_controller_black_menu/technical.md)). **Inference:** 33 ms matches the 30 Hz HF tick, so with Higher HF Tick Rate it would be about 17 ms. Not measured.
- **Verified (docs):** the game updates gameplay, AI, scripts and the GUI only on LF ticks, every other HF tick ([guest_patches](../../feature/guest_patches/technical.md)). The LF tick is 15 Hz, or 30 Hz with `high_tick_rate` ([high_tick_rate_side_effects](../high_tick_rate_side_effects/technical.md)). The camera script also runs once per LF tick ([mouse_camera](../../feature/mouse_camera/technical.md)).
- **Verified (docs):** character drawing and the camera are blended between the last two LF poses with the LF fraction (`Pose_BlendForDraw_8222E300`, [high_tick_rate_side_effects](../high_tick_rate_side_effects/technical.md)). **Inference:** drawing between the last two poses means the screen reaches a newly computed pose only at the end of the next LF tick, so it trails the simulation by up to one LF tick (67 ms, or 33 ms with High Tick Rate).
- **Inference:** stages 3 and 4 overlap, because the poll and the LF tick are both driven by the same tick scheduler; combined they're up to about 67 ms. With stage 5, the game's own share is up to about 130 ms at the default rate and about 65 ms with High Tick Rate. The original console version ran the same 15 Hz tick, so this part isn't new to the recomp.
- **Reported:** `config/fable2_config.toml:235-237` says High Tick Rate "vastly improves in-game UI framerate and input delay". It's marked unstable in the launcher because of its side effects.
- **Verified:** the keyboard/mouse pad samples key state (bit `0x8000`, "held now", `keyboard_gamepad.h:346`), so **Inference:** a key tap shorter than the guest's poll interval (about 33 ms) can be missed entirely. A controller press between two polls is also lost, as on a console, because XInput-style state is level-based.

### 7–8. Rendering and frames in flight

- **Verified:** the D3D12 command processor keeps up to 3 guest frames in flight (`kQueueFrames = 3`, SDK `include/rex/graphics/d3d12/command_processor.h:223`). With `gpu_sync_at_frame_start` on, each new frame first waits for the previous submission (SDK `src/graphics/d3d12/command_processor.cpp:3477-3479`), so the GPU is at most one frame behind. fable_2 turns it on through `[patches] gpu_frame_sync = true` (default; `src/core/fable_2_app.h:286-290`, `config/fable2_config.toml:359-365`). The setting isn't in the launcher.
- **Verified:** the Vulkan command processor has the same 3-frame limit (`kMaxFramesInFlight = 3`, SDK `include/rex/graphics/vulkan/command_processor.h:551`; the wait at `src/graphics/vulkan/command_processor.cpp:5174-5175`) and no equivalent of `gpu_sync_at_frame_start` (no use of it in the Vulkan code).
- **Inference:** when the GPU is the limit (for example 2× or higher internal resolution on a mid-range card), Vulkan can hold up to two more frames than D3D12: about +33 ms at 60 FPS. On D3D12 the same happens to anyone who turned GPU Frame Sync off. When the CPU is the limit, the queue stays short on both.
- **Verified (canary_experimental):** xenia-canary keeps 3 frames in flight on D3D12 with no frame-start sync (`src/xenia/gpu/d3d12/d3d12_command_processor.cc:3776-3789`). The SDK's sync is this project's addition (SDK commit e0c7207, #30).

### 9–10. From the guest frame to the present

- **Verified:** each guest frame goes into a 3-image mailbox that replaces the waiting image instead of queueing behind it (SDK `src/ui/presenter.cpp:565-640`). Then, depending on the paint mode, either the guest output thread presents at once or the UI thread is asked to paint (`:641-660`).
- **Verified:** the direct path (`kGuestOutputThreadImmediately`, commented "for a lower latency") is only used when no UI drawer is registered (`GetDesiredPaintModeFromUIThread`, `:1327-1349`). In fable_2 one always is (see stage 2), so every guest frame is presented from the UI thread after an SDL event round trip. **Inference:** that's normally well under a millisecond, but it shares the UI thread with ImGui drawing and SDL event handling.
- **Verified:** with vsync on, `VsyncPresentGateAllows()` lets through at most one present per monitor refresh (SDK `src/ui/presenter.cpp:1636-1671`; D3D12 `d3d12_presenter.cpp:1150-1158`, Vulkan `vulkan_presenter.cpp:1532-1541`). The continuous UI repaint (stage 2) paints once at every vblank.
- **Inference:** so at each vblank the UI repaint presents first and uses up that refresh's slot; a guest frame that finishes later in the same refresh is held until the next vblank's repaint. With vsync on, each new frame waits 0–1 refresh (on average half). With vsync off it's presented when it arrives. The [vsync_option_no_effect](../vsync_option_no_effect/technical.md) research shows the option doesn't stop tearing either, so today it costs latency for no visible gain.

### 11. Present to screen

- **Verified:** the D3D12 swap chain is flip-discard with 3 buffers, and presents use sync interval 0 with `ALLOW_TEARING` when supported; "exclusive" fullscreen is an SDL display-mode switch, not DXGI fullscreen ([vsync_option_no_effect](../vsync_option_no_effect/technical.md)).
- **Reported (Microsoft's DXGI flip-model documentation):** a window the desktop compositor composes is shown at the next composition, which adds about one refresh; borderless or exclusive fullscreen covering the monitor can use independent flip, which shows the frame immediately (and tears).

### Frame limiters

- **Verified:** `frame_limit` (the launcher's guest cap) sleeps in the GPU command processor at the guest's swap packet (`ExecutePacketType3_XE_SWAP`, SDK `src/graphics/command_processor.cpp:1079`; `FrameLimiter::Pace`, `include/rex/graphics/frame_limiter.h:17-39`), after the guest has already built the frame.
- **Inference:** a limiter that holds a finished frame adds up to one frame period of delay compared with one that waits before the game reads input. It only matters when the limiter, not the GPU or CPU, sets the frame rate.
- **Verified:** `host_frame_limit` drops presents rather than sleeping (`HostFrameLimitAllows`, SDK `src/ui/presenter.cpp:1683-1691`). **Inference:** it adds up to one present interval for frames that arrive inside a dropped slot.
- **Verified:** the launcher's 30 FPS cap also sets `guest_vblank_pacing = true` (`launcher/Fable2.Launcher/GraphicsSettings.cs:47`), so the game paces on a 60 Hz guest vblank and waits two per frame ([fps_cap](../fps_cap/technical.md)). Every frame-based stage is then 33 ms.

## Which settings add the most, and why some players feel it

Ranked by worst-case delay added (Inference from the table, not measured):

1. **High Tick Rate off** (default): stages 3–5 at 15 Hz instead of 30 Hz, up to about 65 ms more. Same on every PC with the same setting.
2. **A TV without game mode:** often 30–100 ms of processing.
3. **The 30 FPS cap:** every frame-based stage doubles (about +33–50 ms).
4. **Vulkan (or D3D12 with GPU Frame Sync off) while the GPU is the limit:** up to 2 extra frames (+33 ms at 60 FPS). Fits the report at 2× internal resolution, if that player was on Vulkan or GPU-bound.
5. **Low FPS** in busy areas ([busy_area_fps](../busy_area_fps/technical.md)): every frame-based stage grows.
6. **Windowed mode:** about +1 refresh.
7. **Vsync on** (launcher default): 0–1 refresh.
8. **A controller rather than keyboard and mouse:** 0–1 refresh (stage 2).
9. **A 60 Hz monitor rather than 144 Hz:** the refresh-based stages (2, 10, 11) are 2.4 times longer.

**Inference:** a player at 144 Hz, keyboard and mouse, borderless, D3D12, CPU-limited, with High Tick Rate on can be 100 ms or more quicker than a player at 60 Hz on a TV, with a controller, windowed, on Vulkan at a high render scale with the 30 FPS cap, with no bug involved. The maintainer's own settings aren't known, so this doesn't show which side they're on.

## What exists to measure it

- **Verified:** `fable2_mouse.log` (`[input] mouse_look_diag` or `f2 mouse diag on`, `src/input/mouse_diag.h`) logs every keyboard/mouse pad poll with a microsecond timestamp, and a per-second summary with `polls_s`, the mean and largest gap between polls. That gives the guest's real poll rate (stage 3) on any machine today.
- **Verified:** `FABLE2_FPS_METER=1` (`src/diagnostics/fps_meter.h`) logs frame rate, slowest 1 % and frames over 50 ms every 5 s, which sizes the frame-based stages.
- **Verified:** the SDK logs "vsync present gate: suppressed N host presents" once a second while the gate drops presents (SDK `src/ui/presenter.cpp:1651-1665`), which shows whether stage 10 is active.
- **Verified:** with the XAM trace on, `XamInputGetState` logs a line whenever a pad's buttons or triggers change (SDK `src/kernel/xam/xam_input.cpp:221-231`). Log lines are timestamped, but nothing links them to a present.
- **Inference:** PresentMon works with flip-model swap chains without changes. Its "PresentMode" column shows whether a player gets "Hardware: Independent Flip" or "Composed: Flip" (stage 11), and it reports display latency per frame.
- The func trace (`FABLE2_FUNC_TRACE`) and the debug remote-control server (`FABLE2_REMOTE_CONTROL`) aren't suitable: the trace slows the game far too much, and the remote server only exists in Debug builds, whose timing isn't representative.

## Proposed measurement: a latency probe

Windows-only (`#ifdef _WIN32`), off by default, turned on with an environment variable such as `FABLE2_LATENCY_PROBE=1`, writing `fable2_latency.log` from a background thread like `mouse_diag.h` does (no file I/O on guest threads):

1. **Press to sample (stages 1–3).** For a controller, keep SDL's event timestamp (`SDL_Event` `timestamp`, nanoseconds on `SDL_GetTicksNS`) with the pad state (SDK fork, `sdl_input_driver.cpp`), and when `XamInputGetState` first returns the new button, log now minus that timestamp. For the keyboard, the sample is immediate, so log only the time since the previous poll.
2. **Swap to present (stages 7–10).** Stamp the time and the guest frame number at `ExecutePacketType3_XE_SWAP`, and at the `Present` that first shows that frame (the mailbox already carries which image is presented). Log per second the median and 95th percentile, plus how many frames the vsync gate held.
3. **Present mode (stage 11):** log whether the swap chain allows tearing and the window mode at start, and ask testers to run PresentMon for the composed/independent-flip answer.
4. **Whole chain, once per setup:** an optional on-screen marker. When a press is sampled, the overlay draws a small white square in the next present. Filming the screen and the controller with a phone at 240 FPS then gives press-to-marker (host path only) and press-to-hero-reaction (game included), and the difference is the game's own delay (stages 4–5).

These give a number per stage that can be compared between the maintainer's PC and a reporter's, even if the maintainer can't feel it.

## Proposed fixes (ranked by value for effort)

1. **Measure first** (repo plus a small SDK fork change for the SDL timestamp; low risk). The probe above, or as a first step the existing mouse diag log, the fps meter and PresentMon on a reporter's PC with their settings.
2. **Point players at the settings that already exist** (no code): borderless, D3D12 with GPU Frame Sync on, and vsync off if they don't mind tearing; High Tick Rate if they accept its known side effects; game mode on TVs. None of this has been tested for latency on this game.
3. **Test `input_backend = "xinput"` for Xbox controllers** (no code, Windows only). It reads the pad when the guest asks instead of using the UI thread's last pump. Check the primary-slot remap and PR #272's device assignment with it first; non-XInput pads (PlayStation, Switch) would stop working with it.
4. **Refresh the SDL pad state without waiting for a paint** (SDK fork, medium). For example let `WaitForUITickFromUIThread` wake every 1–2 ms to pump while it waits, or have `GetDeviceState` wait briefly for its queued pump. `SDL_PumpEvents` must stay on the UI thread.
5. **Frame-start sync for Vulkan** (SDK fork, small, low–medium risk). Port `gpu_sync_at_frame_start` to the Vulkan command processor, the same change as SDK #30. It also brings the flicker fix that motivated #30 to Vulkan.
6. **Let new guest frames win the vsync gate** (SDK fork, small–medium). Don't let a UI-only repaint (no new guest frame) use up the refresh's present slot, or drop the gate entirely if the vsync fix in [vsync_option_no_effect](../vsync_option_no_effect/technical.md) turns tearing off instead. Coordinate the two.
7. **Make High Tick Rate safe to recommend** (long term, the biggest win). The side effects are tracked in [high_tick_rate_side_effects](../high_tick_rate_side_effects/technical.md).
8. **Move the guest frame limiter before the input read** (repo, medium risk). For example pace in the guest frame loop (`FrameLimiterWait_82242628` or `MainRenderLoop_82B9CD68`) instead of at the swap packet. Only worth it if measurement shows the limiter setting the frame rate.
9. **A low-latency swap chain** (SDK fork, larger). A waitable swap chain with `SetMaximumFrameLatency(1)`, only if measurement shows presents queueing.

**Verified (canary_experimental):** xenia-canary has no low-latency option beyond its vsync and frame-rate cvars, and shares the designs above (the SDL pump, 3 frames in flight, sync interval 0 with tearing), so there's nothing ready to port.

## Names needed

None for this research. Every function it mentions is already named (`InputGetPadState_822B2D60`, `Pose_BlendForDraw_8222E300`, `FrameLimiterWait_82242628`, `MainRenderLoop_82B9CD68`); the rest is SDK or host code. If fix 8 hooks the guest's HF-tick input poller (the caller of `InputGetPadState_822B2D60`), that function needs a name first.

## Corrections to the first version of this doc

- It didn't know about GPU Frame Sync: on D3D12 the GPU is kept at most one frame behind by default. The 3-frame queue only applies to Vulkan, or D3D12 with the option off.
- "The Vulkan presenter wasn't read": it has been now (through [vsync_option_no_effect](../vsync_option_no_effect/technical.md)). It prefers immediate mode, and the Vulkan command processor has no frame-start sync.
- "When input is polled": the guest polls about every 33 ms (measured), and the controller state it gets is the UI thread's last copy, refreshed about once per refresh. The keyboard and mouse are read directly.
- "A cap that queues frames adds latency; one that sleeps before polling input removes it": `frame_limit` sleeps at the swap packet, after the frame was built.
- New: character and camera drawing blends between LF poses, which adds up to one more LF tick of visible delay.
- New: in fable_2 every frame is presented from the UI thread, because the photo mode dialog keeps an ImGui drawer registered, and with vsync on the per-refresh present gate holds new frames until the next refresh.

## What changed

Nothing yet.

## Verification

Windows test plan, at 60 Hz and a high refresh rate, D3D12 and Vulkan:

- **Baseline:** with `f2 mouse diag on`, read `polls_s` and `gapmax` in `fable2_mouse.log` (stage 3); with `FABLE2_FPS_METER=1`, the frame rate; with PresentMon, the present mode in borderless and windowed.
- **Per stage (with the probe):** press-to-sample for a controller with vsync on and off; swap-to-present median and 95th percentile with vsync on and off, windowed and borderless; Vulkan versus D3D12 at 1× and at a render scale where the GPU is the limit.
- **Whole chain:** the phone video at 240 FPS, with the marker, for the launcher defaults, then High Tick Rate on, then `input_backend = "xinput"`.
- **For a fix:** the same numbers before and after, median and worst case in milliseconds, on the reporters' settings.

## Not tested

- Nothing was built, run or measured. Every timing in the table is reasoned from code and documentation.
- The 33 ms poll interval comes from a code comment about a measurement on 11 Nov 2026, not from a new run, and it was measured for the keyboard/mouse pad.
- Whether the pose blending really delays the hero's reaction as described, and how much guest CPU-to-GPU buffering there is (stage 6), weren't checked: there's no guest code on this machine.
- How the UI thread's pump timing behaves on Linux and under Proton, where `WaitForUITickFromUIThread` returns at once.
- Whether `input_backend = "xinput"` works with the primary-slot remap and PR #272.

## Missing info to request

- Display mode, refresh rate, vsync, frame limit and host frame limit, render scale, High Tick Rate on or off, and the graphics mode (default or Vulkan).
- Controller or keyboard and mouse; wired or wireless; which controller.
- Monitor or TV, and whether the TV's game mode is on.
- Whether it's worse in busy areas.

## Sources

1. [For best performance, use DXGI flip model (Microsoft Learn)](https://learn.microsoft.com/en-us/windows/win32/direct3ddxgi/for-best-performance--use-dxgi-flip-model)
2. [SDL (libsdl-org/SDL), src/events/SDL_events.c at 147a8ee](https://github.com/libsdl-org/SDL/blob/147a8ee32dbf9ac02f3794964490687b6bbda1bc/src/events/SDL_events.c)
3. [xenia-canary (canary_experimental)](https://github.com/xenia-canary/xenia-canary/tree/canary_experimental)
4. [PresentMon (GameTechDev)](https://github.com/GameTechDev/PresentMon)
