---
name: run-tests
description: Run the local test suites that work on this machine, save the result as a baseline before a change, and compare after the change to catch regressions. Use before starting a fix or feature, after finishing it, and before opening a PR. Triggered by /run-tests [before|after].
context: fork
model: haiku
---

# Run the tests before and after a change

Run the suites before a change (the baseline) and again after, so a new failure is never mistaken for an old one. You run in a fork: the caller sees only your final message, and the baseline lives in a file. Don't fix anything; report.

## Run (one command, from the repository root, in Git Bash)

```bash
mkdir -p out/tests
export PYTHONIOENCODING=utf-8 PATH="/c/Program Files/LLVM/bin:$PATH"
{
  echo "## versions"; python tools/generate_game_versions.py --check 2>&1 | tail -n 3
  echo "## names";    python tools/check_manifest_names.py --base origin/master 2>&1 | tail -n 3
  echo "## pytest";   python -m pytest -q 2>&1 | tail -n 20
  echo "## launcher"; dotnet run --project tests/Fable2.Launcher.ConfigTests -c Release 2>&1 | tail -n 5
  echo "## native";   cmd //c "tests\\run_native_tests.cmd" 2>&1 | tail -n 15
} > out/tests/run-tests-$ARG.txt 2>&1; cat out/tests/run-tests-$ARG.txt
```

`$ARG` is `before` or `after`. Leave out the native line on non-Windows machines. A missing tool shows up as an error in its section: list that suite as not run.

## After

Compare with `out/tests/run-tests-before.txt` (if it's missing, say so and report only "after"):

- **New failures:** list their names as regressions.
- **Fewer xfails:** a strict xfail now passes (XPASS); say its marker must be removed.
- **More tests:** expected when the change adds tests.
- If `src/`, `CMakeLists.txt` or the manifest changed (`git status`), say a Release build (`build.cmd -release fable_2`) is still needed. Don't start it.

## Report

A table: suite, before, after, verdict (same / regression / fixed / not run). Under it, copy each suite's summary lines exactly as printed, and the names of any failing tests. End with: "First pass by Haiku: confirm against out/tests/run-tests-before.txt and run-tests-after.txt before acting on it."
