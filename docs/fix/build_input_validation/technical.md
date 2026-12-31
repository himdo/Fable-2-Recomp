# Validate SDK checkouts, runtime paths and game profiles before building

**Status** · Open as #346.

## Implementation

Require `git rev-parse --is-inside-work-tree --show-prefix` to report a work tree and an empty prefix, which is only the case in its top folder. An unfetched submodule folder gets a prefix, because git answers for the parent repository. Comparing the folder with `--show-toplevel` is not safe on Windows: git prints that path as UTF-8 and Python reads it in the local code page, so a checkout below a folder such as `Zoë` was refused and one below `Ángel` ended in a traceback. The tool now reads all git output as UTF-8.

Then require `git rev-parse --verify HEAD^{commit}` to succeed. Detached checkouts remain valid.

Check the default profile before inspecting its compatibility and guest-code group.

An explicit runtime DLL has priority. Otherwise inspect the release and debug builds under `out/tooling/runtime-sdk*/win-amd64/bin`. Probe older layouts only when no staged runtime exists. This keeps old exports from generating a false collision for the current build.

## Reproduction

Run from the repository root with the dependencies in tests/requirements.txt.

    python -m pytest -q tests/tools/test_prepare_runtime_sdk.py tests/tools/test_manifest_collisions.py tests/tools/test_game_versions.py

The original 4 cases now run as ordinary regression tests. Three folder names (accented and Cyrillic) check that a valid checkout is accepted and an unfetched folder is refused. I used temporary Git repositories, synthetic export tables and the checked-in catalogue. I did not fetch a full dependency tree or package a game build.
