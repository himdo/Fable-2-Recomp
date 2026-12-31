# Linux build stopped at the benchmark: technical notes

**Status:** merged · **Commits:** ef3b7c0 (#351) · **Last checked against:** a3e822d

## Symptom

`./build.sh` failed on the two files that include the benchmark, `src/main.cpp` and `src/menu/main_menu.cpp`:

```
type_traits:1543:30: error: incomplete type 'std::pair<std::basic_string<char>, fable2::bench::detail::JsonValue>' used in type trait expression
```

## Root cause

**Verified** (from the compiler's notes): `JsonValue` in `src/core/fable2_bench_metrics.h` holds a `std::vector<std::pair<std::string, JsonValue>>`. To make that pair, libstdc++ asks whether `JsonValue` has a default constructor. With no constructor declared, clang makes the implicit one there, which needs the vector's destructor, which needs the pair that isn't complete yet.

## What changed

`src/core/fable2_bench_metrics.h`: `JsonValue() = default;`. A declared constructor answers the question without making the implicit one. The type behaves as before.

## Verification

- **Linux** (Fedora 44, clang 20.1.8, libstdc++ 16): `./build.sh` on `master` (e6f81a1) stops at the two files, and builds the game with this change.
  - `tests/native/test_bench_metrics.cpp`, which writes and reads results, passes.
  - `python -m pytest`: 816 passed and 1 failed, before and after. The one that fails is `test_should_leave_no_appdir_behside_the_release`, which expects a folder listing in a fixed order.
  - In the game (Vulkan) a save loads, `f2 bench run market` starts and stops with Escape, and the game closes with status 0.
- **Windows 11** (VM, LLVM 23.1.5): `build.cmd package`, `python -m pytest` (816 passed), the launcher tests, the native tests and the manifest checks pass.

## Not tested

- Other versions of clang and libstdc++.
- The game on Windows with this change.
