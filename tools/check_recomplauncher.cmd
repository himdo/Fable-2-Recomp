@echo off
rem Check RecompLauncher support before a release, in one command.
rem
rem   tools\check_recomplauncher.cmd                     every choice, in the game
rem   tools\check_recomplauncher.cmd --quick             one run, one choice per setting
rem   tools\check_recomplauncher.cmd --no-game           the file and its keys only
rem   tools\check_recomplauncher.cmd --prepare "D:\games\Fable II"
rem       ^| also runs the setup step on that game folder, with the copy and
rem         without it (what an update does), and checks both
rem
rem Anything else is passed to tools\check_recomplauncher.py; run it alone with
rem --help. Needs a build (build.cmd -release fable_2) unless --no-game.
setlocal
cd /d "%~dp0.."

echo === The file's own rules =========================================
python -m pytest tests/test_recomplauncher_json.py tests/tools/test_package_release.py -q
if errorlevel 1 (
    echo.
    echo FAILED: recomplauncher.json or the release's file list.
    exit /b 1
)

echo.
echo === What the settings write, in the game =========================
python tools\check_recomplauncher.py %*
set "CODE=%ERRORLEVEL%"
if not "%CODE%"=="0" (
    echo.
    if "%CODE%"=="2" (
        echo FAILED: the check could not run ^(see above^).
    ) else (
        echo FAILED: a setting does not write what the game reads ^(see above^).
    )
)

exit /b %CODE%