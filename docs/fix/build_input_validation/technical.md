# Validate SDK checkouts, runtime paths and game profiles before building

**Status** · Prepared for review against 9233b84.

## Implementation

Compare the resolved SDK path with `git rev-parse --show-toplevel`, then require `git rev-parse --verify HEAD^{commit}` to succeed. Detached checkouts remain valid. Check the default profile before inspecting its compatibility and guest-code group.

An explicit runtime DLL has priority. Otherwise inspect the release and debug builds under `out/tooling/runtime-sdk*/win-amd64/bin`. Probe older layouts only when no staged runtime exists. This keeps old exports from generating a false collision for the current build.

## Reproduction

Run from the repository root with the dependencies in tests/requirements.txt.

    python -m pytest -q tests/tools/test_prepare_runtime_sdk.py tests/tools/test_manifest_collisions.py tests/tools/test_game_versions.py

The original 4 cases now run as ordinary regression tests. I used temporary Git repositories, synthetic export tables and the checked-in catalogue. I did not fetch a full dependency tree or package a game build.
