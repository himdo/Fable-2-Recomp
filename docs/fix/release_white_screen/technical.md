# Release white-screen startup delay: technical

**Status:** merged · **Commits:** 3cd2ad3 (#287), SDK 62d4f25 (rexglue-sdk#57) · **Last checked against:** a6ba107

## Symptom

On Linux the plain Release build opens a white window for 10-40+ seconds at
startup before the first video/logo, while the Debug and the release-profiling
builds show real content after 2-5 seconds. The user-visible complaint: "the
release has a delay of the white screen, the debug and the release profiler
both start up correctly".

## What the white is

The pre-video boot phase. Timed `shot` captures through the console file
transport (`<game root>/console/in.txt`, see `src/core/fable2_console.h`) show
the guest output is a single solid (255,255,255) frame — one distinct colour —
from 2 s until the first Bink video starts, which happens at +10-40 s in the
Release build and at +3-5 s in the Debug build (measured from the
`video started` letterbox events in `logs/fable_2_NNN.log`).

It is not a late present: startup marks (below) show the first host paint at
~0.9 s and presents flowing from ~1 s in both builds, the GPU is genuinely
busy, and the guest runs at the same frame rate (24-36 fps) in both. The guest
is doing its boot work the whole time (a function trace of the white phase
shows a ToLower/ctype storm plus the 0x82294/0x822A8 process cluster) — only
the video trigger fires late.

## Ruling things out

- **Host init / XEX load / present path**: identical timelines up to ~1 s in
  both builds (first paint ~0.9 s release vs ~2.8 s debug — release is *earlier*
  here, not later).
- **Build-directory config and caches**: the Debug binary + Debug runtime
  inside the *release* directory (release `fable_2.toml`, 256-pipeline cache,
  fullscreen 4K) starts in +4-5 s, 3/3; the Release binary inside the *debug*
  directory stays white. The directory is not the cause.
- **The runtime .so is the differentiator**: same Release game binary +
  Debug-directory runtime = 10/10 fast (+2-4 s); same game binary + the
  release-built runtime = white. (The game links `librexruntime.so` by name,
  so a swapped runtime must be copied under that name; the runtime's baked
  `REXGLUE_BUILD_CONFIG` then selects the GPU plugin file.)
- **Asserts / NDEBUG**: not it. A `-O3` build with asserts on (`-UNDEBUG`) is
  still white; `-O0` with asserts off is fast.
- **`REXGLUE_ENABLE_PERF_COUNTERS`, log level, `clock_no_scaling`,
  fullscreen/4K, `resolution_scale`, `faster_loading`, the pipeline cache**:
  each ruled out with a dedicated A/B.
- **The GPU plugin**: swapping it is neutral; the runtime .so decides.

## Root cause: inlining in the runtime

The flip is the runtime's optimisation level, and specifically **inlining**:

| runtime build | video start |
| --- | --- |
| `-O0` (Debug) | 10/10 fast (+2-4 s) |
| `-O1` / `-O2` / `-O3` | 1-2/10 fast (+10-40 s, high variance) |
| `-O1 -fno-inline` | 10/10 fast |
| `-O3 -fno-inline` | 10/10 fast |

A per-target bisect (with the gotcha that `-fno-inline` zeroes the inline
threshold, so a later `-finline-functions` does nothing — the first bisect
round was invalid because of it) narrows it to **rexcore + rexruntime**:
inlining both together reproduces the delay (1/10 fast), inlining core alone
does not (10/10 fast), system alone is borderline (3/10). Excluding the
UBSan-flagged files (`xex_module.cpp`, `util/xdbf_utils.cpp`,
`mmio_handler.cpp`), the clock implementation or its callers, or any single
target, does not recover the fast start — it is a broad inlining sensitivity
spread over those two libraries, not one function.

Supporting probes: UBSan (14 sites, all real but none sufficient alone), TSan
(0 races in 25 s of the white phase — the runtime's own threading is clean),
and log comparison (runtime logs identical to ~1 s in both builds). The exact
mechanism by which inlining slows the guest's video trigger is still not
pinned to one function; the empirical rule above is what the fix relies on.

## The fix

`target_compile_options(rexcore/rexruntime PRIVATE -fno-inline)` (non-MSVC)
in the SDK fork (`thirdparty/rexglue-sdk/src/core/CMakeLists.txt`,
`src/system/CMakeLists.txt`): every `-O3` pass stays on, only inlining is
disabled in those two libraries. MSVC is untouched — the delay was only ever
observed with clang.

SDK 0.15 starts as fast without the flag, so it is not carried over there (see
[engine_0_15](../../feature/engine_0_15/technical.md)).

Result: 10/10 runs start the first video at +1-6 s (mostly +2-4 s, matching
the Debug build), with real content in the 4 s captures in most runs.

## The remaining white: blank guest-output frames

After the `-fno-inline` fix a short white phase remained between the first
present and the first content frame. Mechanism: while the guest boots it posts
blank (never-rendered) mailbox frames; those images have undefined contents
and read back white on NVIDIA/Vulkan, so the host presented white over the
swapchain's black clear. The present path even carries
`assert_true(ever_successfully_refreshed)` for exactly this, but NDEBUG
compiled it out. Measured: the first content frame always lands ~230-250 ms
after the first present (10/10 runs, independent of when video #1 starts), so
this flash was short but real.

Fix: the Vulkan presenter now skips drawing a never-refreshed guest-output
image on both the present and the capture path, showing the swapchain's black
clear until the guest has drawn at least once. The flash is black instead of
white. D3D12 (Windows) needs no change — its resources zero-init to black and
the flash was only ever seen on the Vulkan path.

What is still white at startup, by measurement:

- The guest's own first refreshed frame is white, with the scene revealing
  over a diagonal wipe (~0.5 s). Both builds do this; it is guest content.
- Video #2 of the boot queue is `lionhead_logo.bik`, a near-white video
  (~5 s). Game content; `[patches] skip_intro_videos` skips the whole boot
  video queue (microsoft_logo.bik + lionhead_logo.bik) if a player wants.
- Video #1's start varies from +1.3 s to +5.0 s across runs (guest boot work
  after the first content frame); the first content frame itself is stable.

## Shortening the host init: the async GUI-bank build

The pre-content phase also includes ~950 ms of host init before the first
present. Measured with startup marks: ~294 ms of that was synchronous GUI work
at the end of `OnPreSetup` — `BuildPromptTextures` (47 keycap prompt textures:
font rasterisation + BC3 re-encode, 225 ms, of which one texture alone is
46 ms) and `BuildMovies` (three pub-game SWFs, 69 ms). Their first consumers
are much later: `OnConfigureFonts` (the photo-mode button icons come from
`gui_textures.bnk`, ~500 ms in) and the `OnLoadXexImage` manifest heal (~860 ms).

Both now run on a `std::async` thread started in `OnPreSetup` and are joined
(`gui_build_.wait()`) at the first consumer, so an early exit still waits for
them. Measured over 3 runs: first present 900 -> ~700 ms, first guest content
frame 1131 -> ~950 ms, first guest Yield 1208 -> ~1020 ms. The remaining
pre-content time is runtime/Vulkan init, the XEX load, and the guest's own
white first frame plus its reveal wipe (~470 ms of guest content).

## Verification

- 10-run harness per configuration: launch with `console/in.txt` shot commands
  (new paths each run — the console tracks `in.txt` by position), `video
  started` time from the newest `logs/fable_2_NNN.log`, colour counts from the
  captures. System clean (no stray `fable_2` processes, fixed harness:
  `(cd $dir && exec ./fable_2 ...) &` so `kill $!` hits the game, and
  `pkill -x fable_2`).
- `python -m pytest`: 704 passed, 2 skipped, 15 xfailed. Launcher config
  tests pass. Native tests and the running game on Windows: not run here.

## Not tested / known limits

- Windows (MSVC) is unchanged by the fix; whether the delay ever occurred
  there is unknown (it was only reported on Linux).
- The Debug build is unaffected (`-O0` barely inlines); it now also gets
  `-fno-inline` on those two libraries, which is a no-op in practice.
- Per-frame runtime cost with `-fno-inline` was not measured; the two libraries
  are system glue, and startup (the visible metric) is clearly faster.

## Instrumentation kept

The investigation added a header-only startup timing log
(`src/core/fable2_startup_log.h`, `fable2::startup::Mark`/`MarkAbs`) with
one-shot marks in `Fable2App` hooks, the first-guest-Yield and
ProcessGameFrame hot overrides, and the SDK presenter
(`Presenter::PaintFromUIThread`, the first ACTIVE guest frame, present #1/#60/
#300 in `vulkan_presenter.cpp`). ~8 stderr lines per run; kept for future
startup work.
