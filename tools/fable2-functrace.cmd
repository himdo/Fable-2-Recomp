@echo off
rem ===========================================================================
rem Fable 2 - GUEST FUNCTION TRACING launcher.
rem
rem Thin wrapper around fable2.cmd that enables the guest function-call
rem tracer before launching (see README "Guest function-call tracing").
rem Every guest function entry is logged by name to fable2_func_trace.log
rem next to the exe; consecutive calls of the same function collapse into
rem one "name x N" line. Call counts are also accumulated and written to
rem fable2_func_summary.log (one "N x name" line per function, sorted by
rem count, refreshed every 5 s while tracing) - check it at a glance to see
rem what's being called.
rem
rem Arguments are keywords in any order:
rem   fable2-functrace.cmd                  D3D12, trace every call
rem   fable2-functrace.cmd vulkan           Vulkan, trace every call
rem   fable2-functrace.cmd subs             only sub_* functions - naming mode
rem   fable2-functrace.cmd subs LoadingScreen   naming mode + substring filter
rem   fable2-functrace.cmd d3d12 82B9 subs  D3D12, address-range naming mode
rem   fable2-functrace.cmd summary          summary file only, no trace log
rem   fable2-functrace.cmd trace            trace log only, no summary file
rem   fable2-functrace.cmd probe            probing: summary + first-seen +
rem                                         minutes logs, no trace log
rem
rem   <backend>  d3d12 (default) | vulkan | prebuilt  (passed to fable2.cmd)
rem   <filter>   any other argument: sets FABLE2_FUNC_TRACE_FILTER (substring
rem              match; e.g. Story_, SwitchDispatch, or 82B9 with subs)
rem   subs       keyword: sets FABLE2_FUNC_TRACE_SUBS_ONLY=1, dropping
rem              everything that isn't a sub_<hex> name (named functions,
rem              __savegprlr_*/__restgprlr_* helpers, xstart)
rem   trace      keyword: write only fable2_func_trace.log
rem   summary    keyword: write only fable2_func_summary.log
rem              (no keyword = both, the default)
rem   probe      keyword: for tools/probe_timeline.py. Also writes
rem              fable2_func_firstseen.log (each function, the first time
rem              it ran) and fable2_func_minutes.log (calls per function in
rem              each minute), and no trace log, which isn't needed for
rem              probing. Type notes in the console as you play
rem              (f2 echo first fight), then run the tool on the game log
rem              and these two files.
rem
rem A previous session's logs are renamed to fable2_func_*_prev.log first,
rem so each launch starts fresh (the old ones are kept for reference).
rem
rem WARNING: unfiltered tracing writes FAST (several GB per minute of
rem gameplay). Use a <filter> for anything longer than a quick check, and
rem watch fable2_func_trace.log's size.
rem ===========================================================================
setlocal
cd /d "%~dp0"

rem --- Parse keyword arguments in any order -------------------------------
set "BACKEND="
set "FILTER="
set "SUBSONLY=0"
set "WANTLOG=0"
set "WANTSUMMARY=0"
set "PROBE=0"
for %%A in (%*) do (
    if /i "%%A"=="subs" (
        set "SUBSONLY=1"
    ) else if /i "%%A"=="probe" (
        set "PROBE=1"
    ) else if /i "%%A"=="trace" (
        set "WANTLOG=1"
    ) else if /i "%%A"=="summary" (
        set "WANTSUMMARY=1"
    ) else if /i "%%A"=="d3d12" (
        if not defined BACKEND set "BACKEND=d3d12"
    ) else if /i "%%A"=="vulkan" (
        if not defined BACKEND set "BACKEND=vulkan"
    ) else if /i "%%A"=="prebuilt" (
        if not defined BACKEND set "BACKEND=prebuilt"
    ) else if not defined FILTER (
        set "FILTER=%%A"
    )
)

rem trace/summary output selection: no keyword = both, one keyword = just
rem that output, both keywords = both.
set "FABLE2_FUNC_TRACE=1"
set "FABLE2_FUNC_TRACE_LOG=1"
set "FABLE2_FUNC_TRACE_SUMMARY=1"
set "OUTMODE=trace + summary"
if "%WANTLOG%"=="1" if not "%WANTSUMMARY%"=="1" (
    set "FABLE2_FUNC_TRACE_SUMMARY=0"
    set "OUTMODE=trace only"
)
if "%WANTSUMMARY%"=="1" if not "%WANTLOG%"=="1" (
    set "FABLE2_FUNC_TRACE_LOG=0"
    set "OUTMODE=summary only"
)
rem probe: summary + first-seen + minutes, never the trace log.
if "%PROBE%"=="1" (
    set "FABLE2_FUNC_TRACE_PROBE=1"
    set "FABLE2_FUNC_TRACE_LOG=0"
    set "FABLE2_FUNC_TRACE_SUMMARY=1"
    set "OUTMODE=probe: summary, first-seen and minutes logs"
)
if defined FILTER set "FABLE2_FUNC_TRACE_FILTER=%FILTER%"
if "%SUBSONLY%"=="1" set "FABLE2_FUNC_TRACE_SUBS_ONLY=1"

rem Keep the previous session's logs, start fresh.
for %%L in (trace summary firstseen minutes) do (
    if exist "fable2_func_%%L.log" (
        del /f /q "fable2_func_%%L_prev.log" >nul 2>&1
        move /y "fable2_func_%%L.log" "fable2_func_%%L_prev.log" >nul
    )
)

rem NOTE: no literal parens in these echo strings - a ")" inside a
rem parenthesized if block makes cmd close the block early.
if "%PROBE%"=="1" (
    echo fable2-functrace: %OUTMODE% 1>&2
) else if "%SUBSONLY%"=="1" (
    if defined FILTER (
        echo fable2-functrace: tracing sub_* functions only, filter %FILTER%, %OUTMODE% 1>&2
    ) else (
        echo fable2-functrace: tracing sub_* functions only - naming mode, %OUTMODE% 1>&2
    )
) else if defined FILTER (
    echo fable2-functrace: tracing all functions, filter %FILTER%, %OUTMODE% 1>&2
) else (
    echo fable2-functrace: tracing all functions - log grows by GBs per minute, %OUTMODE% 1>&2
)

if exist "fable2.cmd" goto full_launcher

rem Debug builds: no fable2.cmd staged; the prebuilt D3D12 runtime/plugin
rem pair is already next to the exe - launch it directly.
if not defined BACKEND goto launch_debug
if /i "%BACKEND%"=="d3d12" goto launch_debug
if /i "%BACKEND%"=="prebuilt" goto launch_debug
echo Note: no fable2.cmd here %BACKEND% backend ignored. 1>&2
:launch_debug
"fable_2.exe" --gpu_plugin=xenos
goto done

rem Full launcher present (Release builds): stage the right runtime/plugin
rem pair and forward the backend selection.
:full_launcher
if not defined BACKEND (
    call fable2.cmd
    goto done
)
call fable2.cmd %BACKEND%
:done
endlocal
