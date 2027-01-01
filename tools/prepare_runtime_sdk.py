"""Prepare the pinned SDK checkout for building: fetch its submodules. The
runtime fixes are part of the SDK fork itself.

No game content is read.
Use --skip-dependencies to only validate the checkout without network/dependency setup.
"""
import argparse
from pathlib import Path
import shutil
import subprocess
import sys


def fail(message):
    print(f"prepare_runtime_sdk: error: {message}", file=sys.stderr)
    raise SystemExit(1)


def git(source, *args, check=True):
    result = subprocess.run(["git", "-C", str(source), *args],
                            capture_output=True, text=True)
    if check and result.returncode != 0:
        detail = (result.stderr or result.stdout).strip()
        fail(f"git {' '.join(args)} failed (exit {result.returncode}):\n{detail}")
    return result


def libmspack_mode(source):
    """Return the mode of thirdparty/libmspack at HEAD ('160000' submodule
    gitlink, '040000' vendored plain files), or None if absent."""
    result = git(source, "ls-tree", "HEAD", "--", "thirdparty/libmspack", check=False)
    if result.returncode != 0 or not result.stdout.strip():
        return None
    return result.stdout.split()[0]


def remove_old_submodules(source):
    """Remove the submodules an older SDK left in thirdparty.

    Git keeps their folders when another SDK version is checked out, and the
    SDK's configure stops at a folder it doesn't know. One with uncommitted
    changes stays.
    """
    paths = git(source, "config", "-f", ".gitmodules", "--get-regexp", r"\.path$", check=False)
    known = {line.split(" ", 1)[1] for line in paths.stdout.splitlines()}
    for folder in sorted((source / "thirdparty").glob("*")):
        # Compare the exact name: on Windows, git takes the old vulkan-headers
        # for the new Vulkan-Headers, the configure doesn't.
        if f"thirdparty/{folder.name}" in known or not (folder / ".git").is_file():
            continue
        changes = git(folder, "status", "--porcelain", check=False)
        if changes.returncode == 0 and not changes.stdout:
            shutil.rmtree(folder)
            print(f"Removed thirdparty/{folder.name}, left by an older SDK")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("--skip-dependencies", action="store_true")
    args = parser.parse_args()
    source = args.source.resolve()

    if not source.is_dir():
        fail(f"SDK source directory does not exist: {source}")
    if git(source, "rev-parse", "--is-inside-work-tree", check=False).returncode != 0:
        fail(f"{source} is not a git work tree; run "
             "'git submodule update --init thirdparty/rexglue-sdk' from the repo root.")

    head = git(source, "rev-parse", "HEAD", check=False).stdout.strip()
    if not head:
        fail(f"{source} has no commits (empty SDK checkout).")

    if not args.skip_dependencies:
        # libmspack is either a submodule gitlink or plain vendored files.
        mode = libmspack_mode(source)
        if mode not in ("160000", "040000"):
            fail("thirdparty/libmspack is missing from the SDK tree at HEAD "
                 "(expected a submodule gitlink or vendored files).")
        marker = source / "thirdparty" / "libmspack" / ".git"
        if mode == "160000" and marker.is_dir() and not any(marker.iterdir()):
            # Left by a build with the vendored files (below); git refuses it.
            marker.rmdir()
        remove_old_submodules(source)
        result = subprocess.run(["git", "-C", str(source), "submodule", "update",
                                 "--init", "--recursive"])
        if result.returncode != 0:
            fail("SDK submodule update failed; a fresh clone needs network "
                 "access to fetch the SDK submodules.")
        if mode == "160000":
            # After a switch to the vendored files and back, git leaves the
            # submodule without its files. This only writes the missing ones.
            git(source / "thirdparty/libmspack", "checkout-index", "-a", "-q", check=False)
        if mode == "040000":
            # The SDK's thirdparty/CMakeLists.txt treats a dependency as
            # initialized when <dep>/.git exists. Vendored libmspack has no
            # .git, so drop an empty marker directory (invisible to git
            # status) to satisfy that check.
            marker = source / "thirdparty" / "libmspack" / ".git"
            if not marker.exists():
                marker.mkdir(parents=True, exist_ok=True)


if __name__ == "__main__":
    main()
