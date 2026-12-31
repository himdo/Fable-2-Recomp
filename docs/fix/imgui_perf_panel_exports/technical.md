# Export ImGui::GetIO, Text and TextUnformatted from rexruntime.dll

**Status:** merged · **Commits:** e6f81a1 (#350), SDK bd4654f (rexglue-sdk#95) · **Last checked against:** 58bcf8a

## Symptom

`build.cmd -release fable_2` compiled everything and failed at the link of
`fable_2.exe`:

    lld-link: error: undefined symbol: struct ImGuiIO & __cdecl ImGui::GetIO(void)
    lld-link: error: undefined symbol: void __cdecl ImGui::TextUnformatted(char const *, char const *)
    lld-link: error: undefined symbol: void __cdecl ImGui::Text(char const *, ...)

all referenced from `fable2::liveperf::DrawPanel` (`src/core/fable2_perf_panel.h`),
the F3 frame-metrics overlay, included by `src/core/fable_2_app.h`.

## Root cause

The game links against the source-built runtime
(`out/tooling/runtime-sdk/win-amd64/lib/rexruntime.lib`). On Windows that DLL
exports a fixed, hand-maintained list of symbols from
`thirdparty/rexglue-sdk/src/system/rexruntime.def`. The list carried only the
ImGui functions the runtime itself calls (Begin, End, TextWrapped,
TextDisabled, ...). `DrawPanel` had started calling three more —
`ImGui::GetIO()`, `ImGui::Text()` and `ImGui::TextUnformatted()` — and those
were not in the def file, so the import library did not declare them.

## Fix

Added the three missing entries to the SDK fork's def file (submodule
`thirdparty/rexglue-sdk`, branch `fix/export-imgui-text`, commit 5b42d0b):

- `?GetIO@ImGui@@YAAEAUImGuiIO@@XZ`
- `?Text@ImGui@@YAXPEBDZZ`
- `?TextUnformatted@ImGui@@YAXPEBD0@Z`

and bumped the submodule pin. No game-source change was needed; the
mangled names come straight from `llvm-nm -u` on the failing object.
The functions are compiled into the runtime already (ImGui is a static part
of `rexruntime.dll`); only the export was missing.

Linux is unaffected: the def file is Windows-only
(`if(WIN32 AND EXISTS ...)` in the SDK's `src/system/CMakeLists.txt`).

## Verification

- `build.cmd -release fable_2` links `fable_2.exe` after the change.
- `python -m pytest`: 818 passed, 1 skipped, 14 xfailed (same as before).
- Not tested: the running game (no scenario exercises the F3 panel's link;
  the panel itself was already shipping and visible in-game before).