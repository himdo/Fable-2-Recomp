# Fable 2 (ReXGlue) 30 fps cap — investigation log

**Status:** merged · **Commits:** 73d89b0, 62b4db2, d28da25 (#143), e0c69c0 (#135) · **Last checked against:** c2a9d12

Goal: run the recompiled Fable 2 uncapped / at 60 fps instead of the native 30 fps lock.

## ✅ RESOLVED — uncapped (20–100 fps observed)

**Fix:** run with the SDK `vsync` cvar disabled (73d89b0) → env var **`REX_GPU_VSYNC=0`**.

With `vsync=false` the ReXGlue vblank worker fires at ~1000 Hz instead of 60 Hz
(`graphics_system.cpp` vblank worker: `vsync ? vsync_interval : guest_tick/1000`),
so the GPU vblank counter the guest paces on advances ~1000/s. The guest's
per-frame "wait for the counter to advance +2 units" gate (2 × 16.6 ms = 33 ms
= 30 fps) then completes in ~2 ms → the frame cap is gone.

No rebuild required; it's a runtime cvar. Confirmed: vblank callback rate
jumps ~60/s → ~1000–2500/s, and the game runs uncapped (user-verified 20–100 fps
via F3, no timing breakage).

**Permanent launcher:** `tools/fable2-uncapped.cmd` (staged next to the exe by
CMake). It sets `REX_GPU_VSYNC=0` and calls `fable2.cmd`. To run capped (native
30 fps), use `fable2.cmd` directly (leaves `REX_GPU_VSYNC` unset → default true).

### Why not the other candidates
- CPU frame limiter (`FrameLimiterWait_82242628`) — no-op'ing it made the main loop free-spin
  at 18M/s but FPS stayed 30 → it is NOT the gate (secondary CPU wait only).
- GPU `WAIT_REG_MEM` pacing — real, but it's driven by the same vblank counter;
  disabling `vsync` removes the pacing at the source (no SDK patch/rebuild needed).

### Cleanup done
- `src/diagnostics/fps_probe.h` instrumentation disabled (include commented out in
  `fable_2_app.h`); file kept for re-measurement.
- SDK `command_processor.cpp` `[wrm]` instrumentation reverted (git clean).
- Temp SDK build tree + script removed.
- This file (`docs/fix/fps_cap/technical.md`) is kept as the record.

---

## Setup / how to reproduce measurements

- Build: `cmd //c "build.cmd -release fable_2"` (project root)
- Run: `Set-Location out/build/win-amd64-release; cmd //c "fable2.cmd d3d12"` (~110 s timeout to reach title loop)
- Probe: `src/diagnostics/fps_probe.h` (its include in `src/core/fable_2_app.h:43` is commented out; uncomment it to use the probe). Strong `extern "C"`
  overrides of weak recompiled symbols forward to `__imp__<name>` after logging.
  Logs to `fps_probe.log` in CWD.
  - Five of the functions it probed now have permanent strong overrides: `MainRenderLoop_82B9CD68` (`src/diagnostics/fps_meter.h`), `Yield_82CBD098`, `FrameLimiterWait_82242628`, `GpuProgressCheck_82B9BF90` and `MemSet_SdkRuntime_82CA3190` (`src/core/hotfunc/`).
  - Their probes, including the limiter inspection below, only compile with `FPS_PROBE_OVERRIDDEN_FUNCS=1`, and that also needs those overrides taken out of the build.
  - The rest of the probe compiles as is (checked with a Release build on 26 Nov 2026).
- Guest arena host base = `0x100000000` (identity map for guest addrs < 0xE0000000;
  +0x1000 host offset for ≥ 0xE0000000, per `REX_PHYS_HOST_OFFSET` in `fable_2_pch.h`).
  Guest values are **big-endian** on the host (use `__builtin_bswap32`).

## What was ruled out (earlier sessions)

| Candidate | Result |
|---|---|
| `D3DDevice_WaitGpuAndReadDisplayInfo_82BA2568` frame_wait (waits for the GPU, then reads the display mode; not a poller) | Never called (flag at +23968 off) |
| `Yield_82CBD098` yield | ~150 M calls, negligible duration — not the limiter |
| `KeDelayExecutionThreadWrapper_82CC2028` KeDelayExecutionThread wrapper | Not the primary limiter |
| Host vblank worker at 30 Hz | No — guest vblank cb `VblankInterruptCallback_82B9B8D8` max interval ≈ 19 ms → ~60 Hz |
| `WorkerThread_StopAndJoin_82CC2948` (stops a worker thread; first guessed to be a GPU callback), `RenderThreadMain_82B9F598` render thread | Never fire on title screen |

## Key guest functions (recompiled, `generated/default/`)

All names below are in `fable_2_manifest.toml`. The `recomp.N:line` locations are from the
generated code at the time and move with every codegen.

**Corrected on 26 Nov 2026** (read in the generated code on Windows). This doc first named four functions from their kernel calls, and #248 put those names in the manifest. Three of them were wrong:

| First name | What the code does | Manifest name now |
|---|---|---|
| `BeginFrame_82B9BA58` | Ring-buffer setup, run at device create, device shutdown and game init (not per frame). It reaches the limiter only through `sub_82B9B970`, and only when a ring buffer already exists | `D3DDevice_SetRingBufferParameters_82B9BA58` |
| `FrameWaitPoller_82BA2568` | No `KeQuerySystemTime` call. It waits for the GPU (`FrameLimiterWait_82242628` with r5 = 6, then a spin on a fence), reads the display mode and closes handles | `D3DDevice_WaitGpuAndReadDisplayInfo_82BA2568` |
| `GpuInterruptCallback_82CC2948` | Sets a stop flag, signals an event, waits for a thread to exit and dereferences it | `WorkerThread_StopAndJoin_82CC2948` |

`RenderThreadMain_82B9F598` was close and keeps its name. It renders only when its wait times out (30 ms) and does other work when its event is signalled.

| Addr | Role |
|---|---|
| `MainRenderLoop_82B9CD68` (was `sub_82B9CD68`; recomp.246:20628) | Main render loop; ~33 ms period at 30 fps |
| `FrameLimiterWait_82242628` | **Frame limiter / GPU-progress wait** (h4; 30–53 ms per call) |
| `GpuProgressCheck_82B9BF90` (h5) | GPU "has it progressed ≥ 5000 ticks?" check, called in the limiter's spin loop |
| `D3DDevice_SetRingBufferParameters_82B9BA58` (recomp.166:20738) | Ring-buffer setup; sets the deadline field +10908 to its start value (3) and the counter to deadline − 2. `EndFrame_822981F0` is the per-frame writer of +10908 |
| `VblankInterruptCallback_82B9B8D8` (recomp.93:20842) | vblank interrupt cb (~60 Hz); clears flag bits under spinlock, calls user cb |
| `GpuInterruptHandler_82B9C530` | GPU-interrupt handler (timestamp + counter under spinlock) |
| `FastHelper_821E8D20` (h13) | Fast helper (maxdur 0.036 ms) — not a sleep |

## Limiter anatomy (`FrameLimiterWait_82242628`)

Signature: `limiter(limit*, now, r5=flag)`, `r6` mostly 0.

- `limit*+10896` = pointer to a **global counter struct** (live value `0xFFC83000`)
- `limit*+10908` = **deadline** (counter units)
- Wait: spin calling `GpuProgressCheck_82B9BF90` until `*counter >= deadline`
- `GpuProgressCheck_82B9BF90` reads `*counter` and a command-buffer value (+88 of a ptr at
  `r13+256`), and returns ready when progress since last check ≥ **5000** (ticks)
  or the deadline is met; also gates on a flag byte at video-struct +10941 bit 1.

### Live values captured (title loop, probe `limiter` lines)

```
now4=0000018B f10896=FFC83000 gfc=0000018B f10908=0000018F r5=3
now4=0000018D f10896=FFC83000 gfc=0000018D f10908=00000191 r5=3
now4=0000018F ... gfc=0000018F f10908=00000193
```

- `now` (r4 at entry) == `*counter` (gfc) at call time
- `deadline (10908) == gfc + 2` always
- gfc advances **+2 per limiter call**; limiter calls are ~33 ms apart →
  counter ≈ 60 units/s (either +1 per 60 Hz vblank, or +2 per 30 Hz frame —
  both consistent so far; high-frequency sampling added to disambiguate)

### Deadline start value (`D3DDevice_SetRingBufferParameters_82B9BA58`, recomp.166:20738)

This first looked like per-frame "begin frame" code. It is part of the ring-buffer setup, which runs when the device is created or shut down and at game init. So it sets the counter and the deadline once, and `EndFrame_822981F0` moves the deadline on each frame:

```
lwz  r11, 10908(r31)      ; frame field
lwz  r10, 10896(r31)      ; global counter ptr
addi r11, r11, -2
stw  r11, 0(r10)          ; *counter = field10908 - 2   (keeps gfc == now)
```
Plus init: field 10908 = 3 if 0; and `*counter+4 = field48 | (field14920 & 3)`,
`*counter+60 = r29`, `VdSetSystemCommandBufferGpuIdentifierAddress(counter+8)`.

**Interpretation:** the game paces itself by waiting for the GPU progress counter
to advance **2 units past the frame start** — i.e. two 60 Hz vblank ticks =
33 ms → 30 fps.

## Decisive experiment (this session)

`FPS_PROBE_NO_LIMITER=1` makes `FrameLimiterWait_82242628` return 1 immediately (no spin).
Result: **main loop free-spins at 8–18 M calls/s** (`mainloop summary rate=`),
yet the F3 overlay still reads **30 fps**.
→ The CPU limiter is NOT the frame gate. The gate is the **GPU command
processor**: it executes the guest's `WAIT_REG_MEM` packet (polls the vblank
counter, `Sleep(wait/0x100)` ms until advanced) at ~30 Hz. Frames only present
when the GPU finishes a frame's commands, which is paced at 33 ms.

## The vblank counter chain

- SDK `GraphicsSystem::MarkVblank()` (graphics_system.cpp:319) fires at the
  guest video-mode refresh rate (60 Hz, `vsync` cvar default true) and calls
  `command_processor_->increment_counter()`.
- The counter value is written back to guest memory by the GPU packet
  `EVENT_WRITE_SHD` (command_processor.cpp:1209, `data_value = counter_`) at
  the heap address the game set up (observed `0xFFC83000` this session; the
  pointer is stored at `video_struct+10896`).
- The game's CPU limiter (`FrameLimiterWait_82242628`) and its GPU `WAIT_REG_MEM` both wait
  on this counter advancing **+2 units = 2 vblanks = 33 ms** per frame → 30 fps.
- End-of-frame `EndFrame_822981F0` (recomp.33:1934) does `field10908 += 2` (the
  per-frame deadline advance) and rewrites the counter globals. The ring-buffer
  setup `D3DDevice_SetRingBufferParameters_82B9BA58` sets the start values once
  (`*counter = field10908 - 2`). The limiter call with r5=4 is in its callee
  `sub_82B9B970`, which drains the old ring buffer first.

## Uncap plan (GPU-side, in SDK source)

Patch `CommandProcessor::ExecutePacketType3_WAIT_REG_MEM`
(command_processor.cpp:978): when the wait polls the vblank counter and blocks,
exit **1 unit early** (or cap the sleep so the effective wait is 1 vblank).
Rebuild `rexgpu-xenos.dll` (D3D12) from `rexglue-sdk-src` and drop it next to
the exe (the game loads the plugin DLL by name; the prebuilt `.lib` is just an
import stub).

Instrumentation added (temporary): logs every memory `WAIT_REG_MEM` with
`wait_info/addr/ref/mask/wait` (first 40) plus total block ms when ≥ 3 ms.

## If revisiting

- To re-measure frame pacing: uncomment the `#include "fps_probe.h"` in
  `src/core/fable_2_app.h` and rebuild. The limiter, main-loop, yield, GPU
  progress and memset probes also need `FPS_PROBE_OVERRIDDEN_FUNCS=1` and
  their permanent overrides taken out (see "Setup").
- If a *capped-but-smoother* 60 fps is ever wanted instead of fully uncapped,
  the surgical option is a source patch making the vblank worker run at exactly
  2× (120 Hz) so the guest's "+2 units" = 16.6 ms; that needs a plugin/runtime
  rebuild from `rexglue-sdk-src`.
- `REX_GPU_VSYNC=0` is the shipped solution (fully uncapped).
- `FrameLimiterWait_82242628` has a hand-tuned hot-function override at
  `src/core/hotfunc/vblank/FrameLimiterWait_82242628.cpp` (see
  docs/reference/hotfunc_overrides.md) — a behavior-identical goto-free rewrite; it no
  longer implements the vblank fast gate. Its loads stay volatile
  (`REX_LOAD_*`) because the counter it spins on is written by the GPU
  thread.

## Vsync on -> host runs at (monitor refresh + 30) fps — root cause + fix

**Symptom:** with the `vsync` cvar enabled (the default; `REX_GPU_VSYNC` unset), the
window's host present rate was monitor-refresh + 30 fps (60 Hz -> ~90 fps,
144 Hz -> ~174 fps), i.e. consistently 30 fps over the refresh rate.

**Root cause (three interacting pieces, all in the SDK UI presenter):**

1. The Fable 2 app always has an ImGui dialog registered (the achievement
   toast, created in `ReXApp::LaunchModule`), so the ImGui drawer is always
   attached as a UI drawer. That forces paint mode `kUIThreadOnRequest` and the
   *continuous UI repaint* loop (`ImGuiDrawer::Draw` requests a new UI paint
   after every draw), which presents once per host vblank -> **R presents/s**.
2. Every guest frame swap (30/s) calls `RefreshGuestOutput`, which requests a
   *forced* UI paint (`RequestPaintOrConnectionRecoveryViaWindow(true)` ->
   `ForceUIThreadPaintTick`). The force flag makes `WaitForUITickFromUIThread`
   return without waiting for a vblank -> **30 extra presents/s** on top of the
   vblank-paced repaints.
3. The D3D12/Vulkan presenters present with **sync interval 0 + tearing**
   (deliberately, so the host refresh rate never paces the guest), so nothing
   caps the total: present rate = R + 30/s. The guest-side `vsync` cvar only
   paces the *guest vblank worker*; it never touched the host present rate.

**Fix (SDK source, `thirdparty/rexglue-sdk-src`):** a vsync present gate in
the base `Presenter` (presenter.h/.cpp) — `VsyncPresentGateAllows()` /
`VsyncPresentGateNotePresent()`. When the `vsync` cvar is enabled (queried by
name via `rex::cvar::Query<bool>("vsync")` so the UI layer doesn't link the
GPU plugin) and the host vblank ticks are being produced, at most one present
per host vblank tick is allowed; later paints in the same vblank skip the
`Present`/`vkQueuePresentKHR` call (the D3D12 and Vulkan presenters both gate
their present call; the Vulkan path consumes its present semaphore with an
empty submit so it is not left signaled-but-unconsumed). The skipped frame's
content is not lost: the continuous UI repaint presents the latest guest output
on the next vblank. A rate-limited log line reports suppressions per second.

Result: vsync on caps the host present rate at the monitor refresh rate
(exactly R while any UI drawer is active; the guest's own rate when only guest
output is painted). Vsync off (`REX_GPU_VSYNC=0`) is unchanged (uncapped).

Up to SDK 0.10 the fix required a source SDK rebuild (`tools\build_sdk_vulkan.cmd`) and was
staged next to the exe for Release builds by CMake (the source dual-backend
plugin is dual D3D12+Vulkan, so a plain launch stays D3D12).

## Files

As of SDK 0.10; `tools/setup_sdk_src.cmd` is gone since 0.15.

- `src/diagnostics/fps_probe.h` — all probes + limiter experiment (temporary)
- `src/core/fable_2_app.h` — the probe include, commented out (no-limiter define reverted)
- `thirdparty/rexglue-sdk-src/src/graphics/command_processor.cpp` (fetched by `tools/setup_sdk_src.cmd`)
  — `[wrm]` instrumentation in `ExecutePacketType3_WAIT_REG_MEM` (temporary)
- `thirdparty/rexglue-sdk-src/out/build/d3d12-fps/` — fresh
  D3D12 build tree (Ninja Multi-Config, Release), building `rexgpu-xenos`
- `out/build/win-amd64-release/fps_probe.log` — latest probe output
- `generated/default/` — recompiled guest code (read-only; regenerated by build)
- SDK source: `thirdparty/rexglue-sdk-src` (v0.10.0, fetched by `tools/setup_sdk_src.cmd`)
  - `src/graphics/graphics_system.cpp:149-180` — host vblank worker (uses guest
    `VdQueryVideoMode().refresh_rate`, `vsync` cvar default **true**)
  - `src/graphics/command_processor.cpp:38` — `vsync` cvar
  - `src/system/xmemory.cpp:134+` — guest arena mapping (4 GB, identity at 0x100000000)
