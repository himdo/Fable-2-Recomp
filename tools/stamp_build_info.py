"""Write the commit a build was made from into its fable2_build.json.

    python tools/stamp_build_info.py SOURCE TARGET

CMake runs this each time it has linked the game: SOURCE is the file CMake
configured, TARGET the copy next to the exe. TARGET gets a "commit" key: the
short commit id, with "-dirty" behind it when tracked files (or the SDK
submodule) had changes that weren't committed. The performance session log and
the in-game benchmark write it into their results, so two results can be tied
to the code they measured.

Without git, or outside a git checkout, there is no "commit" key: a build must
never fail over this. It isn't called "version", because that key marks a
packaged release (tools/package_release.py) and the launcher acts on it.
"""

import argparse
import json
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]


def git(root, *arguments):
    # Without optional locks, git status can't get in the way of a git command
    # that someone runs during the build.
    result = subprocess.run(["git", "--no-optional-locks", "-C", str(root), *arguments],
                            capture_output=True, text=True, encoding="utf8", check=True)
    return result.stdout.strip()


def commit(root):
    """The commit id of the checkout at root, or None when git can't tell."""
    try:
        # A source archive unpacked inside some other repository has no commit of its own.
        if Path(git(root, "rev-parse", "--show-toplevel")).resolve() != Path(root).resolve():
            return None
        name = git(root, "rev-parse", "--short=10", "HEAD")
        # Not git status: it lists a file whose line endings alone changed, and
        # codegen rewrites two tracked files that way on every build.
        changed = git(root, "diff", "--numstat", "HEAD")
    except (OSError, subprocess.CalledProcessError):
        return None
    return name + ("-dirty" if changed else "")


def stamp(source, target, name):
    info = json.loads(source.read_text(encoding="utf8"))
    if name:
        info["commit"] = name
    target.write_text(json.dumps(info, indent=2) + "\n", encoding="utf8")


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("source", type=Path)
    parser.add_argument("target", type=Path)
    arguments = parser.parse_args()
    stamp(arguments.source, arguments.target, commit(ROOT))


if __name__ == "__main__":
    main()
