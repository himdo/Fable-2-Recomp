# ReGPU plugin (Direct3D 12 renderer): technical notes

**Status:** open PR · **Commits:** — · **Last checked against:** 50778ec

## Goal

Build the game's Xbox 360 GPU (Xenos) on ReGPU — the small, modern Direct3D 12 renderer that
FH1/Forza ports use — instead of ReXGlue's own Xenia-derived renderer. Fable 2 keeps its
REXGLUE CPU side and codegen unchanged; only the GPU is swapped.

## What ReGPU and Glue2GPU are

[ReGPU](https://github.com/zer0ducksgiven/ReGPU) is the Xbox 360 GPU on Direct3D 12, written for
XenonRecomp ports. For ReXGlue ports,
[Glue2GPU](https://github.com/zer0ducksgiven/Glue2GPU) wraps the same engine behind ReXGlue's GPU
plugin interface (`rex_gpu_abi_version` / `rex_gpu_create` → `IGraphicsSystem`, ABI 1). ReGPU's
`rexglue-driver` branch builds the core without its own `Vd*` exports (`REGPU_GUEST_ABI=rexglue`)
and against ReXGlue's `PPCContext`, and the plugin is expected to provide everything a port
needs: the mmpr register file, the ring buffer, the interrupt callback, the threads, and the
events.

## What changed

- **`thirdparty/ReGPU`** — ReGPU at `rexglue-driver` (pinned `9171c2f`, needed the
  rexglue-driver branch, not `main`).
- **`thirdparty/fidelityfx/`** — the two FidelityFX header trees ReGPU's FSR 1 shader embedding
  needs, vendored (not cloned, ~370 KB), from the FidelityFX-SDK (MIT-style header). `fxc`
  (Windows SDK) compiles the FSR 1 shaders at build time; see `build.cmd`.
- **`gpu_plugin/`** — Fable II's plugin (`rexgpu-regpu.dll`), derived from Glue2GPU's plugin
  skeleton but with the FH1-specific parts removed:
  - Kept: the plugin interface (`rex_gpu_create`), the `Host` plumbing (guest memory base,
    guest threads, the MMIO register file at `0x7FC80000`, the guest-call dispatcher), the
    `stack_dump` diagnostics.
  - Removed: FH1's shader scanning of effect files, the FH1 boot screen, FH1's shadow-pass
    HLSL rewrites and `onDraw`/`clearBeforeDraw` hooks, FH1's graphics-menu hooks, pipeline
    seed, and the window title FPS thread. Fable II starts on ReGPU's console-accurate defaults.
  - Added/kept: `Vsync = launcher's vsync`, `anisotropic_override` (launcher) → `SetAnisotropy`,
    `window_width`/`window_height` (launcher, read as cvars — the launcher writes them to
    `fable_2.toml`, not the command line) → the scene's output size (a `--window_width` flag and
    `REGPU_RES` still override, and a `resolution_scale` above 1 renders at the scale's size —
    `1280*s x 720*s`, at least the window size), `msaa = 4` (the setup guide's example; the renderer
    falls back to the highest level the device supports), `frame_limit`/`host_frame_limit` → the
    frame cap (60 default), `cache_root` → ReGPU's cache root at `<cache_root>/regpu`, and a
    `RefreshRateLoop` that reads the guest video mode and drives vblank.
  - Allocation: the plugin calls the SDK's own exported PPC wrappers to allocate scratch,
    exactly what the guest does: `ExAllocatePoolTypeWithTag` for virtual memory and
    `MmAllocatePhysicalMemoryEx` for the physical heap — this fork does not export
    `SystemHeapAlloc`/`LookupHeapByType` (the Glue2GPU plugin was built against ReIGlue, whose
    export table differs). The physical 4 KB self-test and the 0xA0000000 view are handled by
    ReGPU's renderer directly.
- **`CMakeLists.txt`** — `FABLE2_REGPU` (default auto: on when `fxc` is found) builds the plugin
  and stages it next to the exe (`rexgpu-regpu[d].dll`), plus Microsoft's
  `d3dcompiler_47.dll` beside the exe (ReGPU loads it from the exe's directory).
- **`build.cmd`** — `fxc` from the Windows SDK is put on PATH so the plugin builds (skip with
  `-DFABLE2_REGPU=OFF`).
- **`src/core/fable_2_app.h`** — doc comment naming the three staged plugins.
- Default renderer stays xenos; opt in with `--gpu_plugin=regpu`. (No config setting: the
  plugin is a build-time artifact + launch-time switch.)

## What was tested

- **Release build (win-amd64-release)**: fable_2 links; `rexgpu-regpu.dll` +
  `d3dcompiler_47.dll` are staged next to the exe with the rest of the plugins.
- **Runs**: the game starts on ReGPU and renders frames (`gpu: swap #N` and `renderer: frame`
  lines in `regpu.log`). The scene renders at the launcher's output size (`window_width`/
  `window_height` cvars from `fable_2.toml`) with the guest's draw-resolution scale on top, and
  4x MSAA (`renderer: anti-aliasing 4x (setting 4)` in `regpu.log`); the effective size and scale
  are logged (`regpu: size 0x...`). `REGPU_RES` and `--window_width` override the size.
- **Tests**: `python -m pytest` (538 passed, unchanged) and
  `dotnet run --project tests/Fable2.Launcher.ConfigTests -c Release` (all pass).
- Unit-ish checks for the plugin: it links against the pinned SDK's exported symbols (no
  module-level overrides or defines).

## Known limitations

- **Not pixel-verified**: the game runs and renders with swaps continuing at ~60 fps, but the
  game was not played end-to-end (consoles/console screenshots not compared). Shader
  mismatches, EDRAM issues or visual bugs would need a closer look at `regpu.log` (or `REGPU_RES`/`REGPU_OWN_WINDOW` to isolate presentation).
- **`--gpu_plugin=regpu` has no default**; xenos stays the default renderer. The launcher does
  not manage the GPU plugin (advanced flag).
- **No game-specific shader fixes**: shader issues found on Fable 2 need a `rewriteShader`/
  `onDraw` hook in `gpu_plugin/src/fable2_graphics_system.cpp` (the FH1-specific ones were
  removed). Note that the `resolution_scale` cvar is `kRequiresRestart` and reads back as empty in
  the plugin today (it is not applied in this path) — the scale is therefore applied from
  the command line/`REGPU_RES` only. The scene still renders at the launcher's output size
  (`window_width`/`window_height`), which is what the launcher sets.
- **Frame capture and console overlays are not available** with the plugin: ReGPU presents into
  ReXGlue's window and leaves the SDK's presenter/ImGui null (the Glue2GPU design). The SDK's
  F12 capture and console overlay stay out. The **F3 debug overlay works**: pressing F3 toggles
  "Guest: X FPS (Y ms)" drawn over the presented frame (ReGPU's overlay path, GDI text into a
  520x140 texture copied over the top-left). The plugin records per-swap guest frame timing into
  the shared `rex::perf` registry (same counters the xenos overlay reads) and exposes it through
  a new `Host::overlayLines` hook (`thirdparty/ReGPU/include/regpu/regpu.h`, consumed in
  `renderer.cpp`'s `OverlayWanted`).
- **No launcher support**: the launcher doesn't know `regpu`; set `--gpu_plugin=regpu` by hand.
- **Crash noise**: an access violation in the host executable (`fable_2.exe+0x639d01e`) occurs
  during a run in some sessions on this machine and is logged by `fable2_crash_log`. It happens
  with the default xenos plugin too (checked), so it is pre-existing and not ReGPU's.
- ReGPU is untested on Linux (Direct3D 12 only; Vulkan remains xenos-vulkan).

## Related

- Glue2GPU (reference): https://github.com/zer0ducksgiven/Glue2GPU
- ReGPU (engine): https://github.com/zer0ducksgiven/ReGPU (branch `rexglue-driver`)
