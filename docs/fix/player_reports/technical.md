# Open player reports: technical notes

**Status:** no commit yet (research only) · **Commits:** none · **Last checked against:** 57dfcbf

Claims are labelled **Verified** (checked in this repo or a primary source), **Reported** (a source says so, not checked here) or **Inference** (reasoned, not tested). This came out of the [November 2026 research](../../reference/research/README.md).

Code was read at master 7863041. SDK code was read at the commit master pins (`thirdparty/rexglue-sdk` at 22ef700) with `git show 22ef700:<path>`, because the local submodule checkout on the Mac this was first written on was at a different commit (c26d8b6). On the Windows machine used to check it on 26 Nov 2026, the submodule is at the pinned 22ef700. The GitHub issues couldn't be opened from this machine (`gh` wasn't signed in), so their wording comes from the research, not from the issues themselves.

## Symptom

Problems players reported against the recomp at the time of the research. None is fixed yet. Three of them now have their own folder, which holds their research (moved there on 2 Dec 2026, when newer reports came in).

| Report | Source | Research |
|---|---|---|
| Crash on the loading screen with an Intel i7-3770 | Reported by a player | [new_game_loading_crash](../new_game_loading_crash/technical.md) |
| Slow inventory menus | Reported by players | [slow_inventory_menus](../slow_inventory_menus/technical.md) |
| Texture issues on Android | Reported by players | Below |
| Crash with an outdated AMD driver | Reported; issue #221\[1\] | Below |
| Black screen when a title-unlock notification appears | Reported; issue #237\[1\] | [title_unlock_black_screen](../title_unlock_black_screen/technical.md) |

## What every report can use: the logs a Windows build already writes

**Verified:** these are compiled into every Windows build, Release included (`#ifdef _WIN32` only):

| File (next to the exe) | Written by | What it holds |
|---|---|---|
| `logs/` | the SDK logger, started before `OnPostInitLogging` in `src/core/fable_2_app.h` | The game log. Near the start it has `[native-build] configuration=… linked_sdk=…`, `[build-profile] detected …` and the `[xex-verify]` hash lines, then the GPU adapter line (see the AMD section). |
| `fable2_crash.log` | `src/diagnostics/fable2_crash_log.h` | Host crashes: unhandled exception (code and address), `abort()`, `std::terminate`, invalid CRT parameter, pure virtual call. The call stack is written as module+offset; `llvm-symbolizer --obj=fable_2.exe 0x<offset>` turns it into names. |
| `fable2_av_probe.log` | `src/diagnostics/fable2_av_probe.h` (included from `src/main.cpp`) | Guest-code access violations with the guest state. Rate-limited: the first 10 events per (fault, rip) pair, then every 2048th, at most 20,000 lines. |
| `fable2_stall_dump.log` | `src/diagnostics/fable2_stall_dump.h` (included from `src/main.cpp`) | When the render thread goes silent for more than 4 s: the RIP and first stack words of every thread, at most once per 5 s, up to 40 dumps. |

Opt-in tools, all off by default:

- `FABLE2_FPS_METER=1`: `src/diagnostics/fps_meter.h` overrides `MainRenderLoop_82B9CD68` and writes `fps_meter.log`, one line per 5 s with the rate, the slowest 1 %, the worst frame and the number of frames over 50 ms.
- `FABLE2_FUNC_TRACE=1` (or `tools/fable2-functrace.cmd`): `src/core/fable2_func_trace.h`, force-included into every recompiled function through the precompiled header (`CMakeLists.txt`). Logs each guest function entry to `fable2_func_trace.log` and call counts to `fable2_func_summary.log`. `FABLE2_TRACE_WINDOW=1` with `FABLE2_TRACE_DELAY`, `FABLE2_TRACE_DUR` and `FABLE2_TRACE_FILTER` traces only a time window (`src/diagnostics/fps_meter.h`).
- `tools/run_profiler.cmd`: launches a `win-amd64-release-profiling` build (`CMakePresets.json`) paced to the guest vblank, for an external profiler.

## Root cause

### Android textures

- **Verified:** this repo has no Android build. The only traces are `.gitignore` (`thirdparty/android-ndk/`), a comment in `src/core/fable_2_app.h` and notes in `plans/ai-remote-input-control.md`. In the SDK there is the Xenia-era Vulkan code: an Android-only swapchain format (`R8G8B8A8`) in the Vulkan presenter (visible in `thirdparty/rexglue-sdk-local.patch`), and a static assert in `include/rex/graphics/pipeline/shader/spirv_translator.h` that keeps shaders within 4 descriptor sets, the limit on Mali, PowerVR and Adreno 6xx and older.
- **Inference:** Android builds come from elsewhere (FableDroid) and use the Vulkan backend. Texture problems there are most likely in the Vulkan backend or the mobile GPU driver, not in code this repo controls.
- **Reported (the project's Discord, late Nov 2026):** the Android port runs on an AYN Odin 2 Portal and well on a Xiaomi 17 Ultra, with minor graphics glitches that the Turnip (open-source Adreno) driver keeps manageable.

### Crash with an outdated AMD driver

- **Verified:** on D3D12 (the default backend), `src/ui/d3d12/d3d12_provider.cpp` in the SDK logs `DXGI adapter: <name> (vendor 0x…, device 0x…)`, with **no driver version**. On Vulkan, `src/ui/vulkan/vulkan_device.cpp` logs the device name, API version, vendor, device and `driver version 0x…`, but only as the raw packed number.
- **Verified:** the repo has no issue templates (`.github/` holds only `workflows/tests.yml`), so nothing asks reporters for their driver version.
- **Verified:** the RX 7000/9000 hang in Wraithmarsh was a different bug and is fixed in the SDK ([amd_gpu_hang](../amd_gpu_hang/technical.md)).

## Proposed fixes

- **Android textures:** send reporters to FableDroid. This repo can't reproduce it.
- **AMD driver:**
  1. Log the D3D12 driver version next to the adapter line. `IDXGIAdapter::CheckInterfaceSupport` returns the user-mode driver version. That needs a change to the SDK fork (`src/ui/d3d12/d3d12_provider.cpp`), or a host-side DXGI query in `OnPostInitLogging` behind `#ifdef _WIN32`.
  2. Decode the Vulkan `driverVersion` the way the vendor packs it.
  3. Add `.github/ISSUE_TEMPLATE/` with fields for the GPU, driver version, CPU and backend, and a request to attach `logs/` and `fable2_crash.log` (#221).

## What changed

Nothing yet.

## Not tested

- No report was reproduced, and no build was run.
- For the three moved reports, see their own folders.

## Sources

1. [Issues · himdo/Fable-2-Recomp · GitHub](https://github.com/himdo/Fable-2-Recomp/issues)
