import hashlib
import importlib.util
import json
from pathlib import Path
import re
import shutil
from types import SimpleNamespace
import tarfile
import zipfile

import pytest

ROOT = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location("package_release", ROOT / "tools/package_release.py")
packager = importlib.util.module_from_spec(spec)
spec.loader.exec_module(packager)


# "Runtime Files" in the SDK's reference/cmake.md, written out here on purpose: a
# library that drops out of the packaging list must fail a test.
LINUX_LIBRARIES = ["rexbase", "rexppc", "rexkernel", "rexapp", "rexfilesystem", "rexhid", "rexapu", "rexui",
                   "rexgpu", "rexxam", "rexxbdm", "rexgpu-xenos-null", "rexgpu-xenos-vulkan", "rexapu-sdl3",
                   "rexhid-sdl3", "rexui-sdl3"]
WINDOWS_LIBRARIES = [*LINUX_LIBRARIES, "rexgpu-xenos-d3d12", "rexhid-xinput"]


def write_repo(root):
    """The files packaging reads from the repo, which are the same on both systems."""
    for path, text in {
        root / "README.md": "readme",
        root / "thirdparty/XenosTiling/LICENSE.txt": "xenos tiling licence",
        root / "thirdparty/rexglue-sdk/LICENSE": "sdk licence",
        root / "thirdparty/tomlplusplus/LICENSE": "toml++ licence",
        root / "config/fable2_config.toml": "repo config",
        root / "locales.txt": "repo locales",
        root / "recomplauncher.json": "{\"format\": 1}",
        root / "assets/fonts/Google Sans/GoogleSans.ttf": "keycap font",
        root / "assets/fonts/Google Sans/OFL.txt": "font licence",
        root / "assets/app-icon.png": "icon",
    }.items():
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text)


def write_build(build):
    """What a build folder leaves behind besides the release: the player's own
    config, the disc's code, saves, logs and the game's own data.
    """
    for path, text in {
        build / "fable2_config.toml": "my own keybinds",
        build / "default.xex": "game code",
        build / "saves/slot1.sav": "save",
        build / "logs/fable_2_001.log": "log",
        build / "data/dir.manifest": "manifest",
        build / "data/art.pak": "game data",
        build / "data/scripts/quests/quest.lua": "game script",
        build / "data/scripts/recomp/F5.lua": "recomp script",
        build / "fable2_build.json": '{"profiles": ["goty"]}',
    }.items():
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text)


@pytest.fixture
def inputs(tmp_path):
    """A fake repo, launcher and Windows build folder, with everything packaging
    needs and some it must leave out."""
    folders = SimpleNamespace(base=tmp_path, root=tmp_path / "repo", build=tmp_path / "build",
                              launcher=tmp_path / "launcher/Fable2Launcher.exe", dist=tmp_path / "dist")
    write_repo(folders.root)
    write_build(folders.build)
    for path, text in {
        folders.launcher: "launcher",
        folders.build / "fable_2.exe": "game",
        folders.build / "fable_2.pdb": "symbols",
        folders.build / "SDL3.dll": "sdl",
        **{folders.build / f"{name}.dll": "library" for name in WINDOWS_LIBRARIES},
        **{folders.build / f"{name}.pdb": "symbols" for name in WINDOWS_LIBRARIES},
    }.items():
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text)
    return folders


@pytest.fixture
def linux_inputs(tmp_path):
    """The same, for a Linux build: no extension on the programs and lib<name>.so
    for the libraries, and no symbols (CMakeLists.txt adds -g on Windows only)."""
    folders = SimpleNamespace(base=tmp_path, root=tmp_path / "repo", build=tmp_path / "build",
                              launcher=tmp_path / "launcher/Fable2Launcher", dist=tmp_path / "dist")
    write_repo(folders.root)
    write_build(folders.build)
    for path, text in {
        folders.launcher: "launcher",
        folders.build / "fable_2": "game",
        folders.build / "libSDL3.so.0": "sdl",
        # The SDK's own build leaves these copies of SDL3 beside its soname.
        folders.build / "libSDL3.so": "sdl",
        folders.build / "libSDL3.so.0.4.14": "sdl",
        **{folders.build / f"lib{name}.so": "library" for name in LINUX_LIBRARIES},
    }.items():
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text)
    (folders.build / "fable_2").chmod(0o755)
    (folders.launcher).chmod(0o755)
    return folders


def package(inputs):
    return packager.package(inputs.root, inputs.build, inputs.launcher, inputs.dist, "1.6.0")


def package_linux(inputs):
    return packager.package(inputs.root, inputs.build, inputs.launcher, inputs.dist, "1.6.0",
                            packager.LINUX)


def fake_appimagetool(calls):
    """A stand-in for appimagetool: records the AppDir it was handed and writes the
    image the way the real tool does."""
    def run(command, **kwargs):
        appdir = Path(command[1])
        calls.append({"appdir": {path.relative_to(appdir).as_posix(): path for path in appdir.rglob("*")},
                      "env": kwargs.get("env"), "output": command[2]})
        Path(command[2]).write_text("an image")
        return SimpleNamespace(returncode=0)
    return run


def fake_package(calls):
    """A stand-in for package() that records what main() passes it instead of building archives."""
    def record(root, build, launcher, output, version, platform=packager.WINDOWS):
        calls.append(SimpleNamespace(root=root, build=build, launcher=launcher, output=output, version=version,
                                     platform=platform))
        return [Path("release.zip")]
    return record


def fake_git(commands, output):
    """A stand-in for subprocess.check_output that records the command and prints `output`."""
    def run(command, **kwargs):
        commands.append(command)
        return output
    return run


def describe_package():
    # --- Happy flow -------------------------------------------------------

    def test_should_put_only_the_listed_files_in_the_release_zip(inputs):
        release, _ = package(inputs)

        with zipfile.ZipFile(release) as archive:
            names = set(archive.namelist())
            config = archive.read("Fable 2 1.6.0/fable2_config.toml").decode()
            build_info = json.loads(archive.read("Fable 2 1.6.0/fable2_build.json"))
            locales = archive.read("Fable 2 1.6.0/locales.txt").decode()
            # RecompLauncher reads the file from the top of the release, beside the program.
            launcher_file = json.loads(archive.read("Fable 2 1.6.0/recomplauncher.json"))

        assert names == {f"Fable 2 1.6.0/{name}" for name in (
            "fable_2.exe", *(f"{name}.dll" for name in WINDOWS_LIBRARIES), "SDL3.dll",
            "fable2_build.json", "Fable2Launcher.exe",
            "README.md", "licenses/XenosTiling-LICENSE.txt", "licenses/rexglue-sdk-LICENSE.txt",
            "licenses/tomlplusplus-LICENSE.txt", "fable2_config.toml", "locales.txt",
            "recomplauncher.json", "data/scripts/recomp/F5.lua",
            "assets/fonts/Google Sans/GoogleSans.ttf", "assets/fonts/Google Sans/OFL.txt")}
        assert config == "repo config"
        assert locales == "repo locales"
        assert launcher_file == {"format": 1}
        assert build_info["profiles"] == ["goty"]
        assert build_info["version"] == "1.6.0"

    def test_should_list_every_file_with_its_checksum_for_the_in_place_upgrade(inputs):
        # The launcher checks a downloaded release against this list before it installs anything,
        # and uses the installed release's list to remove the files a newer release dropped.
        release, _ = package(inputs)

        with zipfile.ZipFile(release) as archive:
            contents = {name.removeprefix("Fable 2 1.6.0/"): hashlib.sha256(archive.read(name)).hexdigest()
                        for name in archive.namelist()}
            listed = json.loads(archive.read("Fable 2 1.6.0/fable2_build.json"))["release"]

        # The build info can't hold its own checksum, so it is the one file not in the list.
        del contents["fable2_build.json"]
        assert listed["files"] == contents

    def test_should_mark_the_settings_file_as_the_players_own(inputs):
        # An upgrade installs these files only when they are missing, so it never resets settings.
        release, _ = package(inputs)

        with zipfile.ZipFile(release) as archive:
            listed = json.loads(archive.read("Fable 2 1.6.0/fable2_build.json"))["release"]

        assert listed["user_files"] == ["fable2_config.toml"]

    def test_should_use_the_package_layout_the_launcher_accepts(inputs):
        # Installed launchers refuse any other number and send the player to the release page.
        launcher = (ROOT / "launcher/Fable2.Launcher/ReleaseUpgrade.cs").read_text(encoding="utf8")
        accepted = int(re.search(r"const int SupportedFormat = (\d+);", launcher).group(1))
        release, _ = package(inputs)

        with zipfile.ZipFile(release) as archive:
            listed = json.loads(archive.read("Fable 2 1.6.0/fable2_build.json"))["release"]

        assert listed["format"] == accepted

    def test_should_put_the_symbols_in_their_own_zip(inputs):
        _, symbols = package(inputs)

        with zipfile.ZipFile(symbols) as archive:
            names = archive.namelist()

        assert set(names) == {f"Fable 2 1.6.0 symbols/{name}.pdb" for name in ("fable_2", *WINDOWS_LIBRARIES)}

    def test_should_write_checksums_that_match_the_zips(inputs):
        archives = package(inputs)

        expected = "".join(f"{hashlib.sha256(path.read_bytes()).hexdigest()}  {path.name}\n" for path in archives)
        assert (inputs.dist / "SHA256SUMS").read_text() == expected

    # --- Bad flow ---------------------------------------------------------

    def test_should_stop_when_a_file_is_missing(inputs):
        (inputs.build / "rexbase.dll").unlink()

        with pytest.raises(SystemExit, match="rexbase.dll"):
            package(inputs)

        assert not inputs.dist.exists()

    def test_should_ship_each_licence_under_its_own_name(inputs):
        release, _ = package(inputs)

        with zipfile.ZipFile(release) as archive:
            licences = {name: archive.read("Fable 2 1.6.0/" + name).decode() for name in packager.LICENSES}

        assert licences == {"licenses/XenosTiling-LICENSE.txt": "xenos tiling licence",
                            "licenses/rexglue-sdk-LICENSE.txt": "sdk licence",
                            "licenses/tomlplusplus-LICENSE.txt": "toml++ licence"}

    @pytest.mark.parametrize("licence", ["thirdparty/rexglue-sdk/LICENSE", "thirdparty/tomlplusplus/LICENSE"])
    def test_should_stop_when_a_licence_is_missing(inputs, licence):
        # The SDK's licence lives in its submodule, so an unfetched submodule stops packaging.
        (inputs.root / licence).unlink()

        with pytest.raises(SystemExit, match="LICENSE"):
            package(inputs)

        assert not inputs.dist.exists()

    def test_should_stop_when_the_recomp_lua_scripts_are_missing(inputs):
        # The game's own scripts under data/scripts/quests don't count: only the recomp's do.
        (inputs.build / "data/scripts/recomp/F5.lua").unlink()

        with pytest.raises(SystemExit, match="no Lua scripts"):
            package(inputs)

        assert not inputs.dist.exists()

    def test_should_stop_when_symbols_are_missing(inputs):
        # A release without its symbols can't be debugged later, so packaging stops.
        (inputs.build / "fable_2.pdb").unlink()

        with pytest.raises(SystemExit, match="fable_2.pdb"):
            package(inputs)

        assert not inputs.dist.exists()

    def test_should_stop_when_the_font_folder_is_missing(inputs):
        # The keycap prompts read the bundled font at runtime, so a release without it is broken.
        shutil.rmtree(inputs.root / "assets/fonts")

        with pytest.raises(SystemExit, match="missing assets/fonts"):
            package(inputs)

        assert not inputs.dist.exists()

    def test_should_stop_when_the_font_folder_is_empty(inputs):
        # Only an empty "Google Sans" subfolder is left: no font file to ship.
        (inputs.root / "assets/fonts/Google Sans/GoogleSans.ttf").unlink()
        (inputs.root / "assets/fonts/Google Sans/OFL.txt").unlink()

        with pytest.raises(SystemExit, match="assets/fonts is empty"):
            package(inputs)

        assert not inputs.dist.exists()

    def test_should_stop_when_the_repo_config_is_missing(inputs):
        # The build folder's copy may hold a developer's own settings, so it must never stand in.
        (inputs.root / "config/fable2_config.toml").unlink()

        with pytest.raises(SystemExit, match="fable2_config.toml"):
            package(inputs)

        assert not inputs.dist.exists()

    def test_should_stop_when_the_translations_are_missing(inputs):
        # locales.txt is the checked-in source of truth; without it neither the
        # launcher nor the game can find its strings.
        (inputs.root / "locales.txt").unlink()

        with pytest.raises(SystemExit, match="locales.txt"):
            package(inputs)

        assert not inputs.dist.exists()

    def test_should_stop_when_the_launcher_is_missing(inputs):
        inputs.launcher.unlink()

        with pytest.raises(SystemExit, match="Fable2Launcher.exe"):
            package(inputs)

        assert not inputs.dist.exists()

    # --- Edge cases -------------------------------------------------------

    def test_should_remove_old_dist_files(inputs):
        # A zip left over from an earlier version must not end up next to the new release.
        old_zip = inputs.dist / "Fable_2_recomp_v1.5.0_windows.zip"
        old_zip.parent.mkdir()
        old_zip.write_text("old release")

        package(inputs)

        assert not old_zip.exists()

    # --- Linux -------------------------------------------------------------

    def test_should_put_the_linux_build_in_a_tarball(linux_inputs):
        # RecompLauncher's Linux rule: a tarball of the release folder. The game
        # and the launcher keep their executable bits.
        release, = package_linux(linux_inputs)

        assert release.name == "Fable_2_recomp_v1.6.0_linux.tar.gz"
        with tarfile.open(release) as archive:
            members = {member.name: member for member in archive.getmembers()}
            game = archive.extractfile("Fable 2 1.6.0/fable_2").read()

        assert set(members) == {f"Fable 2 1.6.0/{name}" for name in (
            "fable_2", *(f"lib{name}.so" for name in LINUX_LIBRARIES), "libSDL3.so.0",
            "fable2_build.json", "Fable2Launcher",
            "README.md", "licenses/XenosTiling-LICENSE.txt", "licenses/rexglue-sdk-LICENSE.txt",
            "licenses/tomlplusplus-LICENSE.txt", "fable2_config.toml", "locales.txt",
            "recomplauncher.json", "data/scripts/recomp/F5.lua",
            "assets/fonts/Google Sans/GoogleSans.ttf", "assets/fonts/Google Sans/OFL.txt")}
        assert game == b"game"
        # The archive carries each file's own mode, so the game and the launcher
        # unpack as programs. (Windows has no executable bit to carry.)
        for name, source in (("fable_2", linux_inputs.build / "fable_2"),
                             ("Fable2Launcher", linux_inputs.launcher)):
            assert members[f"Fable 2 1.6.0/{name}"].mode == source.stat().st_mode & 0o777

    def test_should_ship_tracy_when_the_sdk_was_built_with_it(linux_inputs):
        # The SDK's libraries then don't load without it.
        (linux_inputs.build / "libTracyClient.so").write_text("tracy")

        release, = package_linux(linux_inputs)

        with tarfile.open(release) as archive:
            assert "Fable 2 1.6.0/libTracyClient.so" in archive.getnames()

    def test_should_skip_the_symbols_on_linux(linux_inputs):
        # CMakeLists.txt adds -g for Windows Release only, so there is nothing to ship.
        _, = package_linux(linux_inputs)

        assert not any(path.name.endswith("_symbols.tar.gz") for path in linux_inputs.dist.iterdir())

    def test_should_skip_the_appimage_when_the_tool_is_missing(linux_inputs, capsys):
        # Normal on a machine that only builds the game; the tarball is the same folder.
        package_linux(linux_inputs)

        assert not (linux_inputs.dist / "Fable_2_recomp_v1.6.0_linux.AppImage").exists()
        assert "appimagetool is not installed" in capsys.readouterr().out

    def test_should_pack_the_same_folder_into_an_appimage(linux_inputs, monkeypatch):
        calls = []
        monkeypatch.setattr(packager.shutil, "which", lambda name: "/usr/bin/appimagetool")
        monkeypatch.setattr(packager.subprocess, "run", fake_appimagetool(calls))

        release, appimage = package_linux(linux_inputs)

        assert release.name == "Fable_2_recomp_v1.6.0_linux.tar.gz"
        assert appimage.name == "Fable_2_recomp_v1.6.0_linux.AppImage"
        assert appimage.read_text() == "an image"
        assert calls[0]["env"] == {"ARCH": "x86_64"}
        # AppRun runs the game beside itself, and RecompLauncher reads recomplauncher.json
        # from the image's root, so both are in the AppDir.
        assert set(calls[0]["appdir"]) >= {"AppRun", "fable-2-recomp.desktop", "app-icon.png",
                                           "recomplauncher.json", "fable_2"}

    def test_should_leave_no_appdir_behside_the_release(linux_inputs, monkeypatch):
        monkeypatch.setattr(packager.shutil, "which", lambda name: "/usr/bin/appimagetool")
        monkeypatch.setattr(packager.subprocess, "run", fake_appimagetool([]))

        package_linux(linux_inputs)

        assert [path.name for path in linux_inputs.dist.iterdir()] == [
            "Fable_2_recomp_v1.6.0_linux.AppImage", "Fable_2_recomp_v1.6.0_linux.tar.gz", "SHA256SUMS"]

    def test_should_checksum_every_linux_archive(linux_inputs, monkeypatch):
        # GitHub checks the download against its own digest, so every file listed here
        # has to be one that was written.
        monkeypatch.setattr(packager.shutil, "which", lambda name: "/usr/bin/appimagetool")
        monkeypatch.setattr(packager.subprocess, "run", fake_appimagetool([]))

        archives = package_linux(linux_inputs)

        expected = "".join(f"{hashlib.sha256(path.read_bytes()).hexdigest()}  {path.name}\n" for path in archives)
        assert (linux_inputs.dist / "SHA256SUMS").read_text() == expected

    def test_should_leave_the_build_folder_file_unstamped(inputs):
        # Only the zip's copy of fable2_build.json gets the version. The build folder's copy
        # stays as the build wrote it.
        package(inputs)

        assert (inputs.build / "fable2_build.json").read_text() == '{"profiles": ["goty"]}'


def describe_main():
    # --- Happy flow -------------------------------------------------------

    def test_should_package_the_version_given(monkeypatch, capsys):
        calls = []
        monkeypatch.setattr(packager, "package", fake_package(calls))
        monkeypatch.setattr("sys.argv", ["package_release.py", "--version", "1.7.0"])

        packager.main()

        assert calls[0].version == "1.7.0"
        assert calls[0].build == packager.ROOT / "out/build/win-amd64-release"
        assert calls[0].launcher == packager.ROOT / "out/tests/launcher-build/Fable2Launcher.exe"
        assert calls[0].output == packager.ROOT / "out/dist"
        assert calls[0].platform is packager.WINDOWS
        assert "Packaged release.zip" in capsys.readouterr().out

    def test_should_default_to_the_git_tag(monkeypatch):
        # build.cmd package runs the tool without --version, so this is how real releases get theirs.
        calls, commands = [], []
        monkeypatch.setattr(packager, "package", fake_package(calls))
        monkeypatch.setattr(packager.subprocess, "check_output", fake_git(commands, "v1.6.1-3-gabc1234\n"))
        monkeypatch.setattr("sys.argv", ["package_release.py"])

        packager.main()

        assert commands[0] == ["git", "-C", str(packager.ROOT), "describe", "--tags"]
        assert calls[0].version == "v1.6.1-3-gabc1234"

    def test_should_package_the_platform_asked_for(monkeypatch):
        # build.sh package passes --platform linux; the Windows names stay the default.
        calls = []
        monkeypatch.setattr(packager, "package", fake_package(calls))
        monkeypatch.setattr("sys.argv", ["package_release.py", "--platform", "linux", "--version", "1.7.0"])

        packager.main()

        assert calls[0].platform is packager.LINUX
        assert calls[0].build == packager.ROOT / "out/build/linux-amd64-release"
        assert calls[0].launcher == packager.ROOT / "out/tests/launcher-build/Fable2Launcher"
