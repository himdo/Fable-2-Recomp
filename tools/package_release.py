#!/usr/bin/env python3
"""Assemble the release archives and SHA256SUMS from a finished Release build.

Usage: python tools/package_release.py [--platform windows|linux] [--version 1.6.0]
Only the files listed here are packaged, so game content and local saves stay out.

Windows ships one zip (build.cmd package). Linux ships the same folder twice: a
.tar.gz and an AppImage, which is what RecompLauncher asks for on that system
(its "Releases that install cleanly" rule). The AppImage needs appimagetool and
is skipped, with a note, when the machine has no copy of it.
"""
import argparse
from dataclasses import dataclass
import hashlib
import io
import json
from pathlib import Path
import shutil
import subprocess
import tarfile
import zipfile

ROOT = Path(__file__).resolve().parents[1]
BUILD_INFO = "fable2_build.json"


@dataclass(frozen=True)
class Platform:
    """One system's build: where its files are and what its release is called.

    Paths are relative to the repo; the file names are relative to `build`.
    `symbol_files` empty means the system ships no symbols archive (its Release
    build has no separate debug info to ship).
    """

    system: str
    build: str
    launcher: str
    build_files: tuple[str, ...]
    symbol_files: tuple[str, ...]
    archive: str
    appimage: bool


# Windows ships both renderers: rexruntime.dll and rexgpu-xenos.dll are built
# from the SDK with D3D12 and Vulkan enabled (tools/build_runtime_sdk.cmd), and
# rexgpu-xenos-vulkan.dll is that same dual-backend plugin under the name
# --gpu_plugin=xenos-vulkan loads (a plain rexgpu-xenos.dll launch defaults to
# D3D12). Linux ships the Vulkan-only pair, unchanged.
WINDOWS = Platform(
    system="windows",
    build="out/build/win-amd64-release",
    launcher="out/tests/launcher-build/Fable2Launcher.exe",
    build_files=("fable_2.exe", "rexruntime.dll", "rexgpu-xenos.dll",
                 "rexgpu-xenos-vulkan.dll", BUILD_INFO),
    symbol_files=("fable_2.pdb", "rexruntime.pdb", "rexgpu-xenos.pdb"),
    archive=".zip",
    appimage=False,
)
# Linux shared objects are lib<name>.so, and the game finds librexruntime.so
# through its $ORIGIN runpath (CMakeLists.txt stages it next to the exe). No
# symbols archive: CMakeLists.txt adds -g for Windows Release only.
LINUX = Platform(
    system="linux",
    build="out/build/linux-amd64-release",
    launcher="out/tests/launcher-build/Fable2Launcher",
    build_files=("fable_2", "librexruntime.so", "librexgpu-xenos.so", BUILD_INFO),
    symbol_files=(),
    archive=".tar.gz",
    appimage=True,
)
PLATFORMS = {"windows": WINDOWS, "linux": LINUX}
# Licences of third-party code that ships in the release, as <zip name>: <repo path>.
# - XenosTiling: Xenia's tiling code, copied into src/gui/xenos_tiling.h (fable_2.exe).
# - rexglue-sdk: rexruntime.dll and rexgpu-xenos.dll are built from it. It is
#   BSD-3-Clause (with the Xenia-derived code), which asks binary releases to
#   reproduce the notice. It lives in the SDK submodule.
# - toml++: compiled into fable_2.exe (src/core/fable2_config.cpp). MIT.
LICENSES = {
    "licenses/XenosTiling-LICENSE.txt": "thirdparty/XenosTiling/LICENSE.txt",
    "licenses/rexglue-sdk-LICENSE.txt": "thirdparty/rexglue-sdk/LICENSE",
    "licenses/tomlplusplus-LICENSE.txt": "thirdparty/tomlplusplus/LICENSE",
}
# The layout the launcher's in-place upgrade understands. Launchers already installed
# refuse a number they don't know and send the player to the release page instead, so
# bump it whenever an older launcher could no longer install the zip correctly.
UPGRADE_FORMAT = 1
# Files the player edits. An upgrade installs them only when they are missing.
USER_FILES = ("fable2_config.toml",)


def require(path):
    if not path.is_file():
        raise SystemExit(f"package_release: missing {path}")
    return path


def font_files(root):
    """Collect the bundled keycap font tree, laid out as CMake stages it next to
    the exe at <exe>/assets/fonts/... (read at runtime by
    src/gui/keycap_render.cpp). The OFL license ships alongside the .ttf, as the
    Open Font License requires.
    """
    fonts = root / "assets/fonts"
    if not fonts.is_dir():
        raise SystemExit("package_release: missing assets/fonts (bundled keycap font)")
    files = {p.relative_to(root).as_posix(): p for p in sorted(fonts.rglob("*")) if p.is_file()}
    if not files:
        raise SystemExit("package_release: assets/fonts is empty (missing bundled keycap font)")
    return files


def golden_files(root):
    """Collect the committed golden shader recording (golden/shaders/* plus its
    golden.json stamp), laid out the way CMake stages it next to the exe. A
    fresh install seeds its empty shader cache from these (see
    src/core/fable2_golden_cache.h), so the startup preload replays every
    recorded shader before the game starts. Missing folder: packaging still
    works, the recording just isn't there yet (tools/golden_shaders.py
    capture creates it).
    """
    golden = root / "golden"
    if not golden.is_dir():
        return {}
    return {p.relative_to(root).as_posix(): p for p in sorted(golden.rglob("*")) if p.is_file()}


def release_files(root, build, launcher, platform=WINDOWS):
    files = {name: require(build / name) for name in platform.build_files}
    files[Path(launcher).name] = require(launcher)
    files["README.md"] = require(root / "README.md")
    for name, source in LICENSES.items():
        files[name] = require(root / source)
    # From the repo: the build folder's copy may hold a developer's own settings.
    files["fable2_config.toml"] = require(root / "config/fable2_config.toml")
    # Same rationale for the string file: the repo copy is the source of truth,
    # and the game build stages its own copy next to fable_2.exe.
    files["locales.txt"] = require(root / "locales.txt")
    # RecompLauncher reads this from the top of the release, next to the program
    # (its "Where the file goes" rule: a file only in the repo never reaches a
    # player). Issue #244.
    files["recomplauncher.json"] = require(root / "recomplauncher.json")
    # dir.manifest stays out: the real one comes from the disc, and the game lists these scripts itself.
    scripts = sorted((build / "data/scripts/recomp").glob("*.lua"))
    if not scripts:
        raise SystemExit("package_release: no Lua scripts in data/scripts/recomp")
    for script in scripts:
        files[f"data/scripts/recomp/{script.name}"] = script
    files.update(font_files(root))
    files.update(golden_files(root))
    return files


def archive_tar_info(info):
    """Keep a file's own mode, so fable_2 and Fable2Launcher stay executable, and
    drop the owner details, which mean nothing to another machine.
    """
    info.uid = info.gid = 0
    info.uname = info.gname = ""
    return info


def write_archive(path, folder, files):
    """Write the release folder into an archive. A tarball keeps the source's
    file modes, so fable_2 and Fable2Launcher stay executable.
    """
    if path.name.endswith(".tar.gz"):
        with tarfile.open(path, "w:gz") as archive:
            for name, source in files.items():
                arcname = f"{folder}/{name}"
                if isinstance(source, str):
                    data = source.encode("utf8")
                    info = tarfile.TarInfo(arcname)
                    info.size, info.mode = len(data), 0o644
                    archive.addfile(info, io.BytesIO(data))
                else:
                    archive.add(source, arcname, filter=archive_tar_info)
        return
    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as archive:
        for name, source in files.items():
            if isinstance(source, str):
                archive.writestr(f"{folder}/{name}", source)
            else:
                archive.write(source, f"{folder}/{name}")


def sha256(path):
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1 << 20), b""):
            digest.update(block)
    return digest.hexdigest()


def stamped_build_info(source, version, files):
    """The build info as it ships: the version, plus what the launcher's in-place upgrade
    needs to check a download and to tell this release's files from the player's own.
    The file can't hold its own hash, so it is the one file left out of the list.
    """
    info = json.loads(source.read_text(encoding="utf8"))
    info["version"] = version
    info["release"] = {
        "format": UPGRADE_FORMAT,
        "user_files": [name for name in USER_FILES if name in files],
        "files": {name: sha256(path) for name, path in sorted(files.items()) if name != BUILD_INFO},
    }
    return json.dumps(info, indent=2) + "\n"


def package(root, build, launcher, output, version, platform=WINDOWS):
    files = release_files(root, build, launcher, platform)
    files[BUILD_INFO] = stamped_build_info(files[BUILD_INFO], version, files)
    # A release without its symbols can't be debugged later, so a missing one
    # stops packaging before anything is written to the output folder.
    symbols = {name: require(build / name) for name in platform.symbol_files}
    shutil.rmtree(output, ignore_errors=True)
    output.mkdir(parents=True)
    stem = f"Fable_2_recomp_v{version}_{platform.system}"
    archives = [output / f"{stem}{platform.archive}"]
    write_archive(archives[0], f"Fable 2 {version}", files)
    if symbols:
        archives.append(output / f"{stem}_symbols{platform.archive}")
        write_archive(archives[1], f"Fable 2 {version} symbols", symbols)
    if platform.appimage:
        appimage = output / f"{stem}.AppImage"
        if write_appimage(appimage, root, files):
            archives.append(appimage)
        else:
            print(f"Skipped {appimage.name}: appimagetool is not installed "
                  "(the tarball is still the same folder).")
    sums = "".join(f"{sha256(path)}  {path.name}\n" for path in archives)
    (output / "SHA256SUMS").write_text(sums, encoding="ascii", newline="\n")
    return archives


# RecompLauncher unpacks the AppImage and runs AppRun from a plain folder, so
# everything is found beside the script: APPIMAGE is not set, and there is no
# mount point to find. The game resolves librexruntime.so through its $ORIGIN
# runpath, so AppRun has nothing to put on LD_LIBRARY_PATH.
APP_RUN = """#!/bin/sh
# Runs the game from wherever this AppImage was unpacked (see RecompLauncher's
# "Your AppImage has to run unpacked").
DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd) || exit 1
cd "$DIR" || exit 1
exec "$DIR/fable_2" "$@"
"""

DESKTOP = """[Desktop Entry]
Type=Application
Name=Fable 2 Recomp
Comment=Fable II, recompiled with ReXGlue
Exec=fable_2
Icon=app-icon
Categories=Game;
"""


def build_appdir(appdir, root, files):
    """Lay out the AppDir: the release folder as it is, plus AppRun, the .desktop
    file and the icon appimagetool reads. recomplauncher.json is already among
    `files`, at the root RecompLauncher looks in.
    """
    shutil.rmtree(appdir, ignore_errors=True)
    appdir.mkdir(parents=True)
    for name, source in files.items():
        target = appdir / name
        target.parent.mkdir(parents=True, exist_ok=True)
        if isinstance(source, str):
            target.write_text(source, encoding="utf8")
        else:
            shutil.copy2(source, target)
    (appdir / "AppRun").write_text(APP_RUN, encoding="utf8", newline="\n")
    (appdir / "AppRun").chmod(0o755)
    (appdir / "fable-2-recomp.desktop").write_text(DESKTOP, encoding="utf8", newline="\n")
    shutil.copy2(require(root / "assets/app-icon.png"), appdir / "app-icon.png")
    return appdir


def write_appimage(path, root, files):
    """Pack the AppDir into an AppImage. Returns False when the machine has no
    appimagetool, which is normal on a Windows checkout and on a machine that
    only builds the game.
    """
    tool = shutil.which("appimagetool")
    if tool is None:
        return False
    appdir = build_appdir(path.parent / ".appimage", root, files)
    try:
        subprocess.run([tool, appdir, path], check=True, env={"ARCH": "x86_64"},
                       stdout=subprocess.DEVNULL)
    finally:
        shutil.rmtree(appdir, ignore_errors=True)
    return True


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--version", help="defaults to git describe --tags")
    parser.add_argument("--platform", choices=sorted(PLATFORMS), default=WINDOWS.system,
                        help="which system's build folder to package (default: %(default)s)")
    args = parser.parse_args()
    platform = PLATFORMS[args.platform]
    version = args.version or subprocess.check_output(
        ["git", "-C", str(ROOT), "describe", "--tags"], text=True).strip()
    archives = package(ROOT, ROOT / platform.build, ROOT / platform.launcher,
                       ROOT / "out/dist", version, platform)
    for path in archives:
        print(f"Packaged {path}")


if __name__ == "__main__":
    main()
