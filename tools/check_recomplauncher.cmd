@echo off
rem Check RecompLauncher support before a release, in one command.
rem
rem The setup step comes first: it copies the player's game files into the data
rem folder, and everything after it is what RecompLauncher does with the folder
rem that produced -- the game runs with --game_data_root={data}/game, exactly as
rem recomplauncher.json's start says.
rem
rem   tools\check_recomplauncher.cmd                     setup step, then every choice
rem   tools\check_recomplauncher.cmd --quick             one run, one choice per setting
rem   tools\check_recomplauncher.cmd --no-prepare        use the game folder already there
rem   tools\check_recomplauncher.cmd --no-game           the file and its keys only
rem   tools\check_recomplauncher.cmd --game "D:\games\Fable II"
rem       ^| the player's copy the setup step works from (default: this repository's
rem         own game files, then the build folder's)
rem
rem Anything else is passed to tools\check_recomplauncher.py; run it alone with
rem --help. Needs a build (build.cmd -release fable_2) and the launcher
rem (build.cmd launcher) unless --no-game.
rem
rem To watch the setup step in the launcher's own window rather than at a console:
rem   out\tests\launcher-build\Fable2Launcher.exe --prepare --game "<copy>" --out "<folder>" --then-launch
setlocal
cd /d "%~dp0.."

echo === Setup step, then what the settings write ===========
python tools\check_recomplauncher.py %*
set "CODE=%ERRORLEVEL%"
if not "%CODE%"=="0" (
    echo.
    if "%CODE%"=="2" (
        echo FAILED: the check could not run ^(see above^).
    ) else (
        echo FAILED: the setup step or a setting does not match the game ^(see above^).
    )
    exit /b %CODE%
)

echo.
echo === The file's own rules ===============================
python -m pytest tests/test_recomplauncher_json.py tests/tools/test_package_release.py -q
if errorlevel 1 (
    echo.
    echo FAILED: recomplauncher.json or the release's file list.
    exit /b 1
)

exit /b 0