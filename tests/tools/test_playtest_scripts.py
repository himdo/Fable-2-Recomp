"""The playtest scripts in tools/playtest still match the repo they build.

They run on testers' PCs, never in CI, so these checks read them as text: the
wrappers start the right script, the tools they install cover the README's
prerequisites, and every path, build target and file name they rely on still
exists. On Windows each script is also parsed by PowerShell itself.
"""
import re
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parents[2]
PLAYTEST = ROOT / "tools/playtest"
STEPS = ["1_install_prerequisites", "2_build_and_install_the_game"]
SCRIPTS = [PLAYTEST / f"{step}.ps1" for step in STEPS]
WRAPPERS = [PLAYTEST / f"{step}.cmd" for step in STEPS]


def read(path):
    return path.read_text(encoding="utf-8")


def winget_ids():
    text = read(PLAYTEST / "1_install_prerequisites.ps1")
    return set(re.findall(r"@\('([A-Za-z0-9.-]+)',", text))


@pytest.mark.parametrize("wrapper", WRAPPERS, ids=lambda p: p.name)
def test_each_cmd_starts_the_ps1_with_its_own_name(wrapper):
    text = read(wrapper)
    started = re.findall(r'-File "%~dp0([^"]+\.ps1)"', text)
    assert started == [wrapper.with_suffix(".ps1").name]
    assert (PLAYTEST / started[0]).is_file()
    assert "-ExecutionPolicy Bypass" in text


@pytest.mark.parametrize("path", SCRIPTS + WRAPPERS + [PLAYTEST / "README.md"],
                         ids=lambda p: p.name)
def test_should_exist(path):
    assert path.is_file()


@pytest.mark.parametrize("path", SCRIPTS + WRAPPERS, ids=lambda p: p.name)
def test_should_be_plain_ascii(path):
    # Windows PowerShell 5.1 reads a .ps1 without a BOM in the ANSI code page, so any
    # non-ASCII character (a dash, a quote) would be garbled or break the script.
    data = path.read_bytes()
    bad = sorted({chr(b) for b in data if b > 0x7F})
    assert not bad, f"non-ASCII bytes in {path.name}"


def test_should_clone_this_repo():
    assert re.search(r"\$RepoUrl\s*=\s*'https://github\.com/himdo/Fable-2-Recomp\.git'",
                     read(PLAYTEST / "2_build_and_install_the_game.ps1"))


@pytest.mark.parametrize("prefix", [
    "Git.Git", "Kitware.CMake", "Ninja-build.Ninja", "LLVM.LLVM", "Python.Python.3.",
    "Microsoft.DotNet.SDK.8", "Microsoft.VisualStudio.",
])
def test_should_install_every_build_prerequisite(prefix):
    # The README's Building section: CMake, LLVM, Ninja, Python, Git, VS Build Tools,
    # and .NET 8 for the launcher (CLAUDE.md, "Build and test").
    assert any(i.startswith(prefix) for i in winget_ids()), sorted(winget_ids())


def test_should_install_the_build_tools_with_their_cpp_part():
    text = read(PLAYTEST / "1_install_prerequisites.ps1")
    assert "Microsoft.VisualStudio.Workload.VCTools" in text
    assert "Microsoft.VisualStudio.Component.VC.Tools.x86.x64" in text


def test_should_need_the_same_llvm_as_the_readme():
    readme = re.search(r"\*\*LLVM\*\* (\d+) or newer", read(ROOT / "README.md"))
    assert readme, "README.md no longer says which LLVM the build needs"
    for script in SCRIPTS:
        minimum = re.findall(r"\$MinLlvm = (\d+)", read(script))
        assert minimum == [readme.group(1)], script.name


def test_should_install_pefile():
    # The build's post-build PE cleaning needs pefile (README, Building).
    for script in SCRIPTS:
        assert "pefile" in read(script)


class TestWhatStep2RelyOn:
    def test_build_cmd_has_a_package_target(self):
        assert "build.cmd package" in read(PLAYTEST / "2_build_and_install_the_game.ps1")
        assert re.search(r'if /i "%~1"=="package"', read(ROOT / "build.cmd"))

    def test_the_package_is_a_windows_zip_in_out_dist(self):
        step2 = read(PLAYTEST / "2_build_and_install_the_game.ps1")
        assert "'out\\dist'" in step2 and "'*_windows.zip'" in step2
        package = read(ROOT / "tools/package_release.py")
        # The Windows record is what step 2's release is: its build folder, its
        # archive extension and the folder the archives land in.
        assert 'system="windows"' in package and '"out/build/win-amd64-release"' in package
        assert 'archive=".zip"' in package and '"out/dist"' in package

    def test_the_package_has_the_launcher_the_shortcut_opens(self):
        assert "'Fable2Launcher.exe'" in read(PLAYTEST / "2_build_and_install_the_game.ps1")
        assert '"out/tests/launcher-build/Fable2Launcher.exe"' in read(ROOT / "tools/package_release.py")
        # release_files() names it in the archive by its own file name.
        assert 'files[Path(launcher).name] = require(launcher)' in read(ROOT / "tools/package_release.py")

    def test_the_disc_reader_builds_with_dev(self):
        step2 = read(PLAYTEST / "2_build_and_install_the_game.ps1")
        assert "'tools\\x360extract\\build.cmd') dev" in step2
        assert re.search(r'if /i "%~1"=="dev"', read(ROOT / "tools/x360extract/build.cmd"))

    def test_the_disc_reader_takes_files_and_an_output_folder(self):
        step2 = read(PLAYTEST / "2_build_and_install_the_game.ps1")
        assert "--files default.xex -o $Source" in step2
        program = read(ROOT / "tools/x360extract/Program.cs")
        assert 'case "--files":' in program and 'case "-o":' in program

    def test_the_game_files_it_checks_for_are_the_disc_layout(self):
        # Step 2 copies the whole disc once, when default.xex or data\levels.bnk is missing.
        step2 = read(PLAYTEST / "2_build_and_install_the_game.ps1")
        assert "'data\\levels.bnk'" in step2 and "'default.xex'" in step2


POWERSHELL = shutil.which("powershell.exe") or shutil.which("pwsh")


@pytest.mark.skipif(POWERSHELL is None, reason="needs PowerShell (CI runs on Windows)")
@pytest.mark.parametrize("script", SCRIPTS, ids=lambda p: p.name)
def test_should_parse_in_powershell(script):
    quoted = "'" + str(script).replace("'", "''") + "'"
    command = ("$t = $null; $e = $null; "
               "[void][System.Management.Automation.Language.Parser]::ParseFile("
               f"{quoted}, [ref]$t, [ref]$e); "
               "$e | ForEach-Object { $_.Message + ' (line ' + $_.Extent.StartLineNumber + ')' }")
    result = subprocess.run([POWERSHELL, "-NoProfile", "-NonInteractive", "-Command", command],
                            capture_output=True, text=True, timeout=120, check=False)
    assert result.returncode == 0, result.stderr
    assert result.stdout.strip() == "", result.stdout
