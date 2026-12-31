"""Prepare the pinned SDK checkout for building: fetch its submodules and fix
the libmspack pin. The runtime fixes are part of the SDK fork itself.

No game content is read.
Use --skip-dependencies to only validate the checkout without network/dependency setup.
"""
import argparse
from pathlib import Path
import subprocess
import sys

# Public libmspack commit the SDK's broken pin is repointed at.
MSPACK_PIN = "305907723a4e7ab2018e58040059ffb5e77db837"


def fail(message):
    print(f"prepare_runtime_sdk: error: {message}", file=sys.stderr)
    raise SystemExit(1)


def git(source, *args, check=True):
    result = subprocess.run(["git", "-C", str(source), *args],
                            capture_output=True, encoding="utf-8", errors="replace")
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


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("--skip-dependencies", action="store_true")
    args = parser.parse_args()
    source = args.source.resolve()

    if not source.is_dir():
        fail(f"SDK source directory does not exist: {source}")
    # Git walks up to a parent repository in an uninitialised submodule, so the
    # folder must also be the top of its work tree, where the prefix is empty.
    # Comparing paths instead would depend on how git spells and encodes them.
    where = git(source, "rev-parse", "--is-inside-work-tree", "--show-prefix", check=False)
    if where.returncode != 0 or where.stdout.strip() != "true":
        fail(f"{source} is not a git work tree; run "
             "'git submodule update --init thirdparty/rexglue-sdk' from the repo root.")

    if git(source, "rev-parse", "--verify", "HEAD^{commit}", check=False).returncode != 0:
        fail(f"{source} has no commits (empty SDK checkout).")

    if not args.skip_dependencies:
        # libmspack is either a submodule gitlink (base pin and older fork
        # commits) or plain vendored files (newer fork commits). Only the
        # gitlink form needs the index repin + submodule fetch + Windows
        # symlink materialization; the original SDK pin for it is unavailable
        # on its public remote.
        mode = libmspack_mode(source)
        if mode == "160000":
            # git submodule update reads the index, not the patched worktree gitlink.
            git(source, "update-index", "--cacheinfo",
                f"160000,{MSPACK_PIN},thirdparty/libmspack")
        elif mode != "040000":
            fail("thirdparty/libmspack is missing from the SDK tree at HEAD "
                 "(expected a submodule gitlink or vendored files).")
        result = subprocess.run(["git", "-C", str(source), "submodule", "update",
                                 "--init", "--recursive"])
        if result.returncode != 0:
            fail("SDK submodule update failed; a fresh clone needs network "
                 "access to fetch the SDK submodules.")
        if mode == "160000":
            result = subprocess.run([sys.executable,
                                     str(Path(__file__).with_name("prepare_renderer_mspack.py")),
                                     str(source / "thirdparty" / "libmspack")])
            if result.returncode != 0:
                fail("prepare_renderer_mspack.py failed.")
        else:
            # The SDK's thirdparty/CMakeLists.txt treats a dependency as
            # initialized when <dep>/.git exists. Vendored libmspack has no
            # .git, so drop an empty marker directory (invisible to git
            # status) to satisfy that check.
            marker = source / "thirdparty" / "libmspack" / ".git"
            if not marker.exists():
                marker.mkdir(parents=True, exist_ok=True)


if __name__ == "__main__":
    main()
