# Linux Debug and profiler builds: technical

**Status:** open (branch fix/linux-wayland-whitescreen; SDK branch fix/release-white-screen) · **Last checked against:** a6ba107

## Goal

`build.sh` should offer the same build variants as `build.cmd`: a Debug build
and a profiler build (Release + symbols for profilers), all working on Linux.

## What changed

### `build.sh`

- `-debug` / `-d` (pre-existing) builds Debug into `out/build/linux-amd64-debug`.
- New `fable_2_profiler` argument (mirrors `build.cmd -release fable_2_profiler`):
  selects the `linux-amd64-release-profiling` preset directory and adds
  `-DCMAKE_CXX_FLAGS_RELEASE/C_FLAGS_RELEASE="-O3 -DNDEBUG -g"`,
  `-DFABLE2_PROFILER_FRIENDLY=ON`, `-DFABLE2_NO_PE_CLEAN=ON` (the latter is
  Windows-only but passed for parity). Note the two flags combine
  contradictorily (`-debug fable_2_profiler` keeps `CMAKE_BUILD_TYPE=Debug`,
  so the `-O3` overrides never apply) — use one or the other.
- `Linux.md` documents both.

Caveat found while verifying: the existing `linux-amd64-release-profiling`
directory on this machine was configured with `CMAKE_BUILD_TYPE=Debug` (an
early-session leftover), so it is effectively a second Debug build. A fresh
`./build.sh fable_2_profiler` (without `-debug`) configures it as Release +
symbols, which is the Windows-parity behaviour.

### Two Linux compile fixes the Debug build needs

The Debug build defines `FABLE2_REMOTE_CONTROL` (gated on
`CMAKE_BUILD_TYPE STREQUAL "Debug"` in the top-level `CMakeLists.txt`), which
compiles `src/input/remote_control_server.h` and starts the state probe —
both previously Windows-only:

1. **`src/input/remote_control_server.h`** — the POSIX branch needed
   `<netinet/tcp.h>` for `TCP_NODELAY`, and `json_min::Value`'s recursive
   member `std::vector<std::pair<std::string, Value>>` broke libstdc++ 15 /
   clang-20 (eager instantiation of `pair`'s trait checks inside `Value`'s
   definition); it is now `std::map<std::string, Value>` with
   `obj.emplace(std::move(key), Value{})` in the parser.
2. **`src/diagnostics/fable2_state_probe.h`** — `page_ok()`'s POSIX branch was
   a placeholder returning `true`, so the sampler thread (started from
   `Fable2App` under `FABLE2_REMOTE_CONTROL`) read unmapped guest-arena pages
   and segfaulted ~1 s in. It now parses `/proc/self/maps` (cached 100 ms,
   mutex-guarded) and only reports `r`/`w` ranges as present; Windows keeps
   `VirtualQuery`.

## Verification

- `./build.sh -debug` and `./build.sh fable_2_profiler` build and run; the
  Debug build survives past 40 s (previously exit 139 at ~1 s).
- `python -m pytest`: 704 passed. Launcher config tests pass.
- Not tested: a native `perf` profile on Linux (`perf_event_paranoid=4`
  blocks all events on this machine; gdb sampling is the fallback).
