@echo off
rem Standalone synthetic tests: no game files, GPU, SDL or audio device needed.
rem They use Catch2 (the SDK's thirdparty\catch2), and print each TEST_CASE with
rem its SECTIONs marked ok or FAIL, like pytest-spec (tests\native\catch_spec.cpp).
rem Set FABLE2_COVERAGE=1 to build them with clang's source coverage and print a
rem report of the src/ code they run (plus an HTML report), like pytest --cov.
setlocal
set "ROOT=%~dp0.."
set "SDK=%~1"
if not defined SDK set "SDK=%ROOT%\thirdparty\rexglue-sdk"
set "OUT=%ROOT%\out\tests\runtime-unit-tests"
set "COV="
if "%FABLE2_COVERAGE%"=="1" (
  rem Separate folder, so no uninstrumented executable from a plain run is reported.
  set "OUT=%ROOT%\out\tests\runtime-unit-tests-coverage"
  set "COV=-fprofile-instr-generate -fcoverage-mapping"
)
if not exist "%OUT%" mkdir "%OUT%"
if defined COV (
  if exist "%OUT%\cov" rmdir /s /q "%OUT%\cov"
  mkdir "%OUT%\cov"
  rem One raw profile per test process. Not by its ID (%%p) alone: Windows uses an
  rem ID again, and the later test would replace the profile of the earlier one,
  rem whose code then shows at 0%%. %%m is the signature of the executable.
  set "LLVM_PROFILE_FILE=%OUT%\cov\%%p-%%m.profraw"
)
python "%ROOT%\tools\generate_game_versions.py" --check || exit /b 1

rem Catch2, its spec-style listener and the default main, built once per run
rem (Catch2 without coverage: it's not the project's code).
set "CATCH=%SDK%\thirdparty\catch2\extras"
if not exist "%CATCH%\catch_amalgamated.cpp" (
  echo Catch2 is missing: run git -C thirdparty/rexglue-sdk submodule update --init --depth 1 thirdparty/catch2
  exit /b 1
)
if not exist "%OUT%\catch2" mkdir "%OUT%\catch2"
clang++ -std=c++23 -O1 -DCATCH_AMALGAMATED_CUSTOM_MAIN -c "%CATCH%\catch_amalgamated.cpp" -o "%OUT%\catch2\catch2.o" || exit /b 1
clang++ -std=c++23 -I"%CATCH%" -c "%~dp0native\catch_spec.cpp" -o "%OUT%\catch2\spec.o" || exit /b 1
clang++ -std=c++23 -I"%CATCH%" -c "%~dp0native\catch_main.cpp" -o "%OUT%\catch2\main.o" || exit /b 1
set "CXX=clang++ -std=c++23 %COV% -I"%CATCH%""
set CATCH_OBJS="%OUT%\catch2\catch2.o" "%OUT%\catch2\spec.o"
set CATCH_MAIN=%CATCH_OBJS% "%OUT%\catch2\main.o"
rem Declaration order, not Catch2's default random order, so the output reads
rem like the source.
set "RUN=--order decl"
rem Some tests include the SDK's generated rex/version.h or link its rexbase, from
rem the SDK that tools\build_runtime_sdk.cmd stages (second argument).
set "REXSDK=%~2"
if not defined REXSDK set "REXSDK=%ROOT%\out\tooling\runtime-sdk\win-amd64"
set "SDK_SOURCES_ONLY="
if not exist "%REXSDK%\include\rex\version.h" call :sdk_sources_only || exit /b 1
set "PATH=%REXSDK%\bin;%PATH%"
rem The staged headers, then the SDK's own thirdparty headers, pulled in by its
rem settings and ppc/context includes.
set SDK_DEPS=-DREX_PHYSICAL_OFFSET_IN_CODE=0 -DNOMINMAX -DWIN32_LEAN_AND_MEAN -I"%REXSDK%\include" -I"%SDK%\thirdparty\simde" -I"%SDK%\thirdparty\spdlog\include"
rem The stub shares the SDK's operator new and delete, as in the game: strings cross the DLL.
set SDK_LIB="%REXSDK%\lib\cmake\rexglue\rexglue_host_alloc_stub.cpp" -L"%REXSDK%\lib" -lrexbase

%CXX% -I"%ROOT%\src" -I"%SDK%\include" %SDK_DEPS% "%~dp0native\test_native_string_dispatch.cpp" %CATCH_MAIN% -o "%OUT%\native-string-dispatch.exe" || exit /b 1
"%OUT%\native-string-dispatch.exe" %RUN% || exit /b 1
%CXX% -I"%ROOT%\src" -I"%SDK%\include" %SDK_DEPS% "%~dp0native\test_native_constant_packets.cpp" %CATCH_MAIN% -o "%OUT%\native-constant-packets.exe" || exit /b 1
"%OUT%\native-constant-packets.exe" %RUN% || exit /b 1
rem Visibility schedule, frame counter wraparound and history cutoffs.
%CXX% -I"%ROOT%\src" "%~dp0native\test_entity_visibility.cpp" %CATCH_MAIN% -o "%OUT%\entity-visibility.exe" || exit /b 1
"%OUT%\entity-visibility.exe" %RUN% || exit /b 1
%CXX% -I"%ROOT%\src" -I"%SDK%\include" %SDK_DEPS% "%~dp0native\test_native_pose_pack.cpp" %CATCH_MAIN% -o "%OUT%\native-pose-pack.exe" || exit /b 1
"%OUT%\native-pose-pack.exe" %RUN% || exit /b 1
rem Lua string lookup (synthetic word loads with the real PPC context).
%CXX% -I"%ROOT%\src" -I"%SDK%\include" %SDK_DEPS% "%~dp0native\test_lua_string_lookup.cpp" %CATCH_MAIN% -o "%OUT%\lua-string-lookup.exe" || exit /b 1
"%OUT%\lua-string-lookup.exe" %RUN% || exit /b 1
rem The native 4x4 matrix product behind [perf] native_matrix, against the
rem recompiled DPPS. -msse4.1 like the game build, for _mm_dp_ps.
%CXX% -msse4.1 -I"%ROOT%\src" "%~dp0native\test_matrix_multiply.cpp" %CATCH_MAIN% -o "%OUT%\matrix-multiply.exe" || exit /b 1
"%OUT%\matrix-multiply.exe" %RUN% || exit /b 1
if defined SDK_SOURCES_ONLY goto :linked_tests_done
rem Keyboard/mouse -> gamepad map parsing (links the SDK's real key names).
%CXX% -I"%SDK%\include" %SDK_DEPS% -I"%ROOT%" -I"%ROOT%\src\core" -I"%ROOT%\src\input" "%~dp0native\test_keyboard_gamepad_map.cpp" %CATCH_MAIN% %SDK_LIB% -o "%OUT%\map.exe" || exit /b 1
"%OUT%\map.exe" %RUN% || exit /b 1
rem Co-op device routing (device_assignment parsing, CoopDeviceAssignment) and the
rem gameplay gate that keeps player 2 off the front end.
%CXX% -I"%SDK%\include" %SDK_DEPS% -I"%ROOT%" -I"%ROOT%\src\core" -I"%ROOT%\src\input" "%~dp0native\test_coop_routing.cpp" %CATCH_MAIN% %SDK_LIB% -o "%OUT%\coop.exe" || exit /b 1
"%OUT%\coop.exe" %RUN% || exit /b 1
:linked_tests_done
rem Mouse-look helpers (stick mapping, inject plan, diagnostics summary).
%CXX% -I"%SDK%\include" %SDK_DEPS% -I"%ROOT%" -I"%ROOT%\src\core" -I"%ROOT%\src\input" "%~dp0native\test_mouse_look.cpp" %CATCH_MAIN% -o "%OUT%\mouse.exe" || exit /b 1
"%OUT%\mouse.exe" %RUN% || exit /b 1
rem Direct mouse camera (accumulator, route, Lua return values) and inject profiles.
%CXX% -I"%SDK%\include" %SDK_DEPS% -I"%ROOT%" -I"%ROOT%\src\core" -I"%ROOT%\src\input" "%~dp0native\test_mouse_direct.cpp" %CATCH_MAIN% -o "%OUT%\mouse-direct.exe" || exit /b 1
"%OUT%\mouse-direct.exe" %RUN% || exit /b 1
rem Invert Camera / Invert Aim (names, what to flip, what Accept stores).
%CXX% -I"%ROOT%" "%~dp0native\test_look_invert.cpp" %CATCH_MAIN% -o "%OUT%\look-invert.exe" || exit /b 1
"%OUT%\look-invert.exe" %RUN% || exit /b 1
rem Family Protection: the villager clean-ups and the quest's check on Alex.
%CXX% -I"%ROOT%" "%~dp0native\test_family_protection.cpp" %CATCH_MAIN% -o "%OUT%\family-protection.exe" || exit /b 1
"%OUT%\family-protection.exe" %RUN% || exit /b 1
rem Quest Romance Gender Swap: the quest's gender check and Alex's preference.
%CXX% -I"%ROOT%" "%~dp0native\test_quest_romance.cpp" %CATCH_MAIN% -o "%OUT%\quest-romance.exe" || exit /b 1
"%OUT%\quest-romance.exe" %RUN% || exit /b 1
rem Same Sex Children: the birth's gender check and the bed menu's protection.
%CXX% -I"%ROOT%" "%~dp0native\test_same_sex_children.cpp" %CATCH_MAIN% -o "%OUT%\same-sex-children.exe" || exit /b 1
"%OUT%\same-sex-children.exe" %RUN% || exit /b 1
rem GUI Lua chunks posted by features (the queue, not the Lua).
%CXX% -I"%SDK%\include" %SDK_DEPS% -I"%ROOT%" "%~dp0native\test_gui_auto_chunk.cpp" %CATCH_MAIN% -o "%OUT%\gui-auto-chunk.exe" || exit /b 1
"%OUT%\gui-auto-chunk.exe" %RUN% || exit /b 1
rem Aim stick swap (mode signal, aim detection timeout, inverse aim curve).
rem Not Catch2 yet: it has its own main and CHECK, so no Catch2 objects or %RUN%.
%CXX% -I"%ROOT%" "%~dp0native\test_mouse_aim.cpp" -o "%OUT%\mouse-aim.exe" || exit /b 1
"%OUT%\mouse-aim.exe" || exit /b 1
rem Keycap prompt textures (memory scan, raw BC3 path, labels).
%CXX% -I"%ROOT%\src" "%~dp0native\test_keycap_textures.cpp" %CATCH_MAIN% -o "%OUT%\keycap-textures.exe" || exit /b 1
"%OUT%\keycap-textures.exe" %RUN% || exit /b 1
rem GUI bank files on disk: a write replaces a file in full or leaves it alone.
%CXX% -I"%ROOT%\src" "%~dp0native\test_bank_file.cpp" %CATCH_MAIN% -o "%OUT%\bank-file.exe" || exit /b 1
"%OUT%\bank-file.exe" %RUN% || exit /b 1
rem f2 console replies: which ones fail a remote `console` request, and the dropped queue.
%CXX% -I"%ROOT%\src\core" "%~dp0native\test_console_replies.cpp" %CATCH_MAIN% -o "%OUT%\console-replies.exe" || exit /b 1
"%OUT%\console-replies.exe" %RUN% || exit /b 1
rem Screenshot shape: the size a captured frame shows at, and the shrink to it.
%CXX% -I"%ROOT%\src\diagnostics" "%~dp0native\test_frame_aspect.cpp" %CATCH_MAIN% -o "%OUT%\frame-aspect.exe" || exit /b 1
"%OUT%\frame-aspect.exe" %RUN% || exit /b 1
rem The one data path the game writes to (RECOMPLAUNCHER_DATA, or the exe's folder).
%CXX% -I"%ROOT%\src\core" "%~dp0native\test_data_root.cpp" %CATCH_MAIN% -o "%OUT%\data-root.exe" || exit /b 1
"%OUT%\data-root.exe" %RUN% || exit /b 1
rem The performance session log's maths: lows, stutters, pacing, retention.
%CXX% -I"%ROOT%\src\core" "%~dp0native\test_perf_metrics.cpp" %CATCH_MAIN% -o "%OUT%\perf-metrics.exe" || exit /b 1
"%OUT%\perf-metrics.exe" %RUN% || exit /b 1
rem The in-game benchmark's results: laps, verdicts, and finding the previous run.
%CXX% -I"%ROOT%\src\core" "%~dp0native\test_bench_metrics.cpp" %CATCH_MAIN% -o "%OUT%\bench-metrics.exe" || exit /b 1
"%OUT%\bench-metrics.exe" %RUN% || exit /b 1
%CXX% -I"%ROOT%\src\core" "%~dp0native\test_bench_path.cpp" %CATCH_MAIN% -o "%OUT%\bench-path.exe" || exit /b 1
"%OUT%\bench-path.exe" %RUN% || exit /b 1
%CXX% -I"%ROOT%\src\core" "%~dp0native\test_bench_route.cpp" %CATCH_MAIN% -o "%OUT%\bench-route.exe" || exit /b 1
"%OUT%\bench-route.exe" %RUN% || exit /b 1
%CXX% -I"%ROOT%\src\core" "%~dp0native\test_bench_run.cpp" %CATCH_MAIN% -o "%OUT%\bench-run.exe" || exit /b 1
"%OUT%\bench-run.exe" %RUN% || exit /b 1
%CXX% -I"%ROOT%\src\core" "%~dp0native\test_bench_menu.cpp" %CATCH_MAIN% -o "%OUT%\bench-menu.exe" || exit /b 1
"%OUT%\bench-menu.exe" %RUN% || exit /b 1
%CXX% -I"%ROOT%\src\core" "%~dp0native\test_bench_state.cpp" %CATCH_MAIN% -o "%OUT%\bench-state.exe" || exit /b 1
"%OUT%\bench-state.exe" %RUN% || exit /b 1
rem The RunScript gate: host scripts only run inside the world-update service.
%CXX% -I"%ROOT%" "%~dp0native\test_world_thread.cpp" %CATCH_MAIN% -o "%OUT%\world-thread.exe" || exit /b 1
"%OUT%\world-thread.exe" %RUN% || exit /b 1
rem Recomp Lua scripts copied into a separate game folder.
%CXX% -I"%ROOT%\src" "%~dp0native\test_recomp_scripts.cpp" %CATCH_MAIN% -o "%OUT%\recomp-scripts.exe" || exit /b 1
"%OUT%\recomp-scripts.exe" %RUN% || exit /b 1
rem Camera-local depth-of-field override and restoration.
%CXX% -I"%ROOT%\src\core" -I"%ROOT%\src\input" "%~dp0native\test_photo_mode_dof.cpp" %CATCH_MAIN% -o "%OUT%\photo-dof.exe" || exit /b 1
"%OUT%\photo-dof.exe" %RUN% || exit /b 1
rem Photo mode's controller shortcut and key repeat.
%CXX% -I"%ROOT%\src\input" "%~dp0native\test_photo_mode_state.cpp" %CATCH_MAIN% -o "%OUT%\photo-mode-state.exe" || exit /b 1
"%OUT%\photo-mode-state.exe" %RUN% || exit /b 1
rem The game's selected language, from a language table made in the test.
%CXX% -I"%ROOT%\src" "%~dp0native\test_guest_language.cpp" %CATCH_MAIN% -o "%OUT%\guest-language.exe" || exit /b 1
"%OUT%\guest-language.exe" %RUN% || exit /b 1
rem The game-side locales loader (src/menu/game_locales.h).
%CXX% -I"%ROOT%\src" "%~dp0native\test_game_locales.cpp" %CATCH_MAIN% -o "%OUT%\game-locales.exe" || exit /b 1
"%OUT%\game-locales.exe" %RUN% || exit /b 1
rem Real-time variation for animated lights.
%CXX% -I"%ROOT%\src\core" "%~dp0native\test_light_flicker.cpp" %CATCH_MAIN% -o "%OUT%\light-flicker.exe" || exit /b 1
"%OUT%\light-flicker.exe" %RUN% || exit /b 1
rem Title bar: the composed title (name + renderer + live fps meter) and the
rem fps sampler's pure math. game_branding.h pulls the SDK window headers, so
rem it gets the SDK includes like the other header tests.
%CXX% -I"%SDK%\include" %SDK_DEPS% -I"%SDK%\thirdparty\sdl3\include" -I"%ROOT%\src" -I"%ROOT%\generated\default" -I"%ROOT%\src\core" -I"%ROOT%\src\menu" "%~dp0native\test_title_bar.cpp" %CATCH_MAIN% -o "%OUT%\title-bar.exe" || exit /b 1
"%OUT%\title-bar.exe" %RUN% || exit /b 1
rem The pub games' movie patcher (keycaps, cursor script, 16:9 fit) and cursor state.
%CXX% -I"%ROOT%\src" -I"%ROOT%\src\gui" -I"%ROOT%\src\input" "%~dp0native\test_swf_patch.cpp" %CATCH_MAIN% -o "%OUT%\swf-patch.exe" || exit /b 1
"%OUT%\swf-patch.exe" %RUN% || exit /b 1
rem Guest memory views: which ranges the native memcpy/memmove/memset touch as
rem one host block, and when two views name the same bytes.
%CXX% -I"%ROOT%\src\core\hotfunc\memory" "%~dp0native\test_guest_memory_views.cpp" %CATCH_MAIN% -o "%OUT%\guest-memory-views.exe" || exit /b 1
"%OUT%\guest-memory-views.exe" %RUN% || exit /b 1
rem The version check, once per build profile. It has its own main (--xex).
for %%P in (goty-compatible goty-us-eu goty-german) do (
  %CXX% -DFABLE2_BUILD_PROFILE=\"%%P\" "%~dp0native\test_xex_verify.cpp" %CATCH_OBJS% -o "%OUT%\xex-%%P.exe" || exit /b 1
  "%OUT%\xex-%%P.exe" %RUN% || exit /b 1
)
if defined COV call :coverage_report || exit /b 1
exit /b 0

rem Without the staged SDK, as in CI: its headers with a made-up version, and no rexbase.
:sdk_sources_only
echo SKIPPED: keyboard_gamepad_map and coop_routing need the staged SDK: run tools\build_runtime_sdk.cmd
set "SDK_SOURCES_ONLY=1"
set "REXSDK=%OUT%\sdk"
if not exist "%REXSDK%\include\rex" mkdir "%REXSDK%\include\rex"
python -c "import re, sys; open(sys.argv[2], 'w').write(re.sub(r'@\w+@', '0', open(sys.argv[1]).read()))" "%SDK%\include\rex\version.h.in" "%REXSDK%\include\rex\version.h"
exit /b %ERRORLEVEL%

rem Merges the raw profiles and reports the project's own code: the SDK and its
rem thirdparty headers, and the tests themselves, are left out.
rem llvm-cov warns that some functions "have mismatched data": each test's main
rem and Catch2's generated test functions (same names, different bodies), and
rem some inline header functions built into several test executables, get a
rem different profile hash in each. Such a function is reported from the
rem executable whose build matches, so runs in the others aren't added.
:coverage_report
dir /b /s "%OUT%\cov\*.profraw" > "%OUT%\cov\inputs.txt"
llvm-profdata merge -sparse -f "%OUT%\cov\inputs.txt" -o "%OUT%\cov\native.profdata" || exit /b 1
setlocal EnableDelayedExpansion
set "BINS="
for %%E in ("%OUT%\*.exe") do (
  if defined BINS (set BINS=!BINS! -object "%%~fE") else (set BINS="%%~fE")
)
echo.
echo Native test coverage of the project's own code:
llvm-cov report !BINS! -instr-profile="%OUT%\cov\native.profdata" "-ignore-filename-regex=(thirdparty|tests)[\\/]" || exit /b 1
llvm-cov show !BINS! -instr-profile="%OUT%\cov\native.profdata" "-ignore-filename-regex=(thirdparty|tests)[\\/]" -format=html -output-dir="%OUT%\coverage-html" || exit /b 1
echo HTML report: %OUT%\coverage-html\index.html
exit /b 0
