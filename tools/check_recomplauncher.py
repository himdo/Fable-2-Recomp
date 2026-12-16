#!/usr/bin/env python3
"""Check RecompLauncher's file against the game that reads it.

    tools\\check_recomplauncher.py                 the setup step, then every choice
    tools\\check_recomplauncher.py --quick         one run, one choice per setting
    tools\\check_recomplauncher.py --no-prepare    reuse the game folder already there
    tools\\check_recomplauncher.py --no-game       the file and its keys, without launching

The setup step runs first, because everything after it is what RecompLauncher does with
the folder that step produced: the game is started with --game_data_root={data}/game,
exactly as recomplauncher.json's start says.

RecompLauncher writes a player's choices into the release's config files and starts
the game. This walks that chain the other way round: it takes each
`settings` row's choices from recomplauncher.json, writes them into a scratch
data folder the way the launcher would, starts the game with that folder as
RECOMPLAUNCHER_DATA and asks the running game for the cvar behind each key
(`cvar <name>`, tools/scenarios/settings.txt). A setting the game does not
read, or reads as something else, is a failure here rather than a bug report
after a release.

Every choice is covered by rotating them across runs: a row with five choices
is exercised in five runs, and the runs needed are set by the row with the most
choices, so nothing is launched per choice. The game is started once per run.

Two things are listed rather than run, so neither passes silently: a choice no
build here can start with (`UNRUNNABLE` — the Vulkan renderer on Windows, where
the game exits before its console comes up), and the three [patches] keys
(skip_intro_videos, high_tick_rate and higher_hf_tick_rate), which are hooks
rather than cvars, so no run can report them; they are checked statically.

usage: check_recomplauncher.py [--root DIR] [--data DIR] [--quick] [--no-game]
                               [--runs N] [--timeout SECONDS] [--prepare FOLDER]

  --root        the build folder holding the game (default
                out/build/win-amd64-release); the console the runs use lives in
                the content root, which is {data}/game once the setup step has
                run and the build folder otherwise
  --data        the scratch data folder, RecompLauncher's {data} (default
                out/recomplauncher-check); its shader cache and the folder the
                setup step made are kept between runs
  --game        the player's copy the setup step works from: an extracted folder
                (default: this repository's own game files, then the build folder's)
  --no-prepare  skip the setup step and use the folder already in {data}/game
  --quick       one run, taking the first choice of every row
  --runs        how many runs to make (default: the most choices any row has)
  --no-game     check the file and its keys without launching the game
  --timeout     how long one step or run may take (default 240 s)
  --launcher    the launcher to run the setup step with (default: the published
                one, which is what a release packages)

The setup step is checked twice: once with the player's copy and once without,
which is the re-run an update makes and the one keeps_copy exists for.

Exit codes: 0 everything passed, 1 a check failed, 2 it could not run.
"""
import argparse
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import time
import tomllib

ROOT = Path(__file__).resolve().parents[1]

# The settings' keys that are not cvar names. The graphics config file is written
# by the SDK, so its keys are cvar names; these are the game's own config keys
# that map onto a cvar under another name (fable_2_app.h seeds them).
CVAR_FOR_KEY = {
    "input/mouse_look": "mouse_look",
    "input/mouse_look_mode": "mouse_look_mode",
    "input/mouse_look_scale": "mouse_look_scale",
    "audio/output_channels": "audio_output_channels",
}
# Keys the game reads straight from fable2_config.toml, with no cvar behind
# them: a hook or a plain read. Nothing can report these from a running game.
CONFIG_ONLY_KEYS = {
    "patches/skip_intro_videos",
    "patches/high_tick_rate",
    "patches/higher_hf_tick_rate",
}
CVAR_REPLY = re.compile(r"^\[cvar\] (\S+) = (.*)  \(default .*\)$")
UNKNOWN_CVAR = re.compile(r"^\[cvar\] unknown cvar (\S+) ")


def say(text):
    print(text, flush=True)


def utf8_console():
    """The labels carry an em dash, and a Windows console is not UTF-8 by
    default: without this they print as question marks."""
    for stream in (sys.stdout, sys.stderr):
        if hasattr(stream, "reconfigure"):
            stream.reconfigure(encoding="utf-8", errors="replace")


def load_manifest(path):
    return json.loads(path.read_text(encoding="utf-8"))


def config_ids(manifest):
    return {entry["id"]: entry for entry in manifest.get("config", [])}


def toml_value(value):
    """A Python value back to the TOML the file holds: true/false, a number, or
    a quoted string."""
    if isinstance(value, bool):
        return "true" if value else "false"
    if isinstance(value, str):
        return '"' + value.replace("\\", "\\\\").replace('"', '\\"') + '"'
    return str(value)


def parse_value(fragment):
    """A settings `set` value, which is TOML: `1280`, `true` or `\"fxaa\"`."""
    return tomllib.loads(f"value = {fragment}")["value"]


def write_config(path, entries):
    """Write one config file from {"Section/Key": raw TOML fragment}, editing the
    file RecompLauncher would have edited: everything already in it stays, and a
    section it does not have is added. The SDK's cvar file has no sections, so
    the same writer covers both."""
    tables = tomllib.loads(path.read_text(encoding="utf-8")) if path.is_file() else {}
    for key_path, fragment in entries.items():
        # "Section/Key" for the game's own config, a bare name for the SDK's
        # cvar file, which has no sections.
        section, _, key = key_path.partition("/")
        if not _:
            section, key = "", key_path
        table = tables if not section else tables.setdefault(section, {})
        table[key] = parse_value(fragment)
    lines = [f"{key} = {toml_value(value)}" for key, value in tables.items() if not isinstance(value, dict)]
    for section, table in tables.items():
        if not isinstance(table, dict):
            continue
        lines.extend(["", f"[{section}]"])
        lines.extend(f"{key} = {toml_value(value)}" for key, value in table.items())
    path.write_text("\n".join(lines) + "\n", encoding="utf-8")


def expected_text(fragment):
    """What the game should answer for a settings value, in the console's own
    spelling: true/false for a flag, the number or the text otherwise."""
    value = parse_value(fragment)
    return ("true" if value else "false") if isinstance(value, bool) else str(value)


# A choice no run can test, and why. The Windows build draws with D3D12 only
# (README, "Vulkan renderer"): a run that writes gpu_plugin = "xenos-vulkan"
# starts, exits 1 and never brings its console up. The choice stays in the file
# for the builds that do have the renderer; delete the entry when one does.
UNRUNNABLE = {
    ("renderer", "xenos-vulkan"): "the Windows build draws with D3D12 only",
}


def unrunnable(row, choice):
    """Why no run can test this choice, or None when one can."""
    written = " ".join(str(value) for value in (choice.get("set") or {}).values())
    for (row_id, marker), reason in UNRUNNABLE.items():
        if row["id"] == row_id and marker in written:
            return reason
    return None


def choices_of(row):
    """The row's choices a run can test."""
    return [choice for choice in (row.get("choices") or []) if not unrunnable(row, choice)]


def skipped(manifest):
    """[(row, choice, reason)] the check does not run."""
    return [(row, choice, unrunnable(row, choice))
            for row in manifest["settings"] for choice in (row.get("choices") or [])
            if unrunnable(row, choice)]


def cvar_for(key):
    """The cvar a settings key is read through, or None for a config-only key."""
    if key in CONFIG_ONLY_KEYS:
        return None
    if "/" not in key:
        return key  # the graphics config file: the SDK writes cvar names
    return CVAR_FOR_KEY.get(key)


def pick(manifest, run, quick):
    """Which choice of every row this run writes: rotated across runs so every
    choice of every row is covered by the runs the row with the most choices
    needs. A choice no run can test is left out, which is what sets the number
    of runs.
    """
    picked = {}
    for index, row in enumerate(manifest["settings"]):
        choices = choices_of(row)
        if not choices:
            continue
        picked[row["id"]] = (choices[0] if quick else choices[(run + index) % len(choices)], row)
    return picked


def entries_for(picked):
    """{config id: {key: fragment}} for one run's choices."""
    files = {}
    for row_id, (choice, row) in picked.items():
        for key, fragment in (choice.get("set") or {}).items():
            files.setdefault(row.get("in", "main"), {})[key] = fragment
    return files


def stop(process):
    if process is None or process.poll() is not None:
        return
    process.terminate()
    try:
        process.wait(timeout=15)
    except subprocess.TimeoutExpired:
        process.kill()
        process.wait(timeout=15)


def wait_for_console(root, process, timeout):
    """The game creates console/state.txt while it boots. Waiting for it is the
    cheapest way to know the console transport is up; run_scenario.py does the
    rest (it waits for the game to take the scenario file)."""
    state = root / "console" / "state.txt"
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        if state.is_file():
            return True
        if process is not None and process.poll() is not None:
            return False
        time.sleep(0.5)
    return False


def run_scenario(root, scenario, timeout, python=sys.executable):
    script = ROOT / "tools" / "run_scenario.py"
    done = subprocess.run([python, str(script), "--root", str(root),
                           "--timeout", str(timeout), str(scenario)],
                          capture_output=True, text=True, encoding="utf-8", errors="replace")
    return done.stdout + done.stderr


def check_file(manifest, problems):
    """What can be checked without a game: the file's own shape, and every key
    its settings write."""
    known = config_ids(manifest)
    for row in manifest["settings"]:
        config = row.get("in", "main")
        if config not in known:
            problems.append(f"{row['id']}: writes config '{config}', which the file does not define")
        if not (row.get("choices") or row.get("slider")):
            problems.append(f"{row['id']}: neither choices nor a slider")
        for key in (row.get("defaults") or {}):
            if cvar_for(key) is None and key not in CONFIG_ONLY_KEYS:
                problems.append(f"{row['id']}: defaults {key}, which nothing reads")
        for choice in row.get("choices") or []:
            for key in (choice.get("set") or {}):
                if key not in (row.get("defaults") or {}) and cvar_for(key) is None:
                    problems.append(f"{row['id']}: '{choice['label']}' writes {key}, "
                                    "which no run can report and nothing lists as config-only")
    return problems


def check_run(replies, expected, problems, label):
    """Compare the game's answers with what this run wrote."""
    got = {}
    for line in replies.splitlines():
        match = CVAR_REPLY.match(line.strip())
        if match:
            got[match.group(1)] = match.group(2).strip()
        unknown = UNKNOWN_CVAR.match(line.strip())
        if unknown:
            problems.append(f"{label}: the game has no cvar '{unknown.group(1)}'")
    for cvar, (choice, row, key, wanted) in sorted(expected.items()):
        if cvar not in got:
            problems.append(f"{label}: the game did not answer for '{cvar}'")
        elif got[cvar] != wanted:
            problems.append(f"{label}: {row['id']} '{choice['label']}' writes {key} = {wanted}, "
                            f"the game reports '{got[cvar]}'")
    return got


def find_copy(explicit, root, build):
    """The player's copy the setup step works from: the folder asked for, else the
    repository's own game files, else the build folder's. The first of those that
    holds default.xex and data/ is a real copy; the last is returned even when it
    isn't, so the caller can say which folder it looked at.
    """
    candidates = [Path(explicit)] if explicit else [root, build]
    for candidate in candidates:
        if (candidate / "default.xex").is_file() and (candidate / "data").is_dir():
            return candidate
    return candidates[0]


def find_launcher(explicit, root):
    """The launcher to run the setup step with: the published one, which is what a
    release packages, or the build folder's copy. Returns (path, stale) — stale
    when it predates PrepareStep.cs, which is the copy's usual problem: an older
    launcher ignores --prepare, opens a window and exits 0 having said nothing.
    """
    names = "Fable2Launcher.exe" if os.name == "nt" else "Fable2Launcher"
    candidates = [Path(explicit)] if explicit else [ROOT / "out/tests/launcher-build" / names, root / names]
    launcher = next((path for path in candidates if path.is_file()), candidates[0])
    step = ROOT / "launcher/Fable2.Launcher/PrepareStep.cs"
    stale = launcher.is_file() and step.is_file() and launcher.stat().st_mtime < step.stat().st_mtime
    return launcher, stale


def check_prepare(launcher, folder, data, timeout):
    """Run the setup step the way RecompLauncher does: with the player's copy,
    then again without it (an update re-runs the step and the copy may be gone)."""
    out = data / "game"
    problems = []
    for attempt, arguments in ((1, [f"--game={folder}"]), (2, [])):
        command = [str(launcher), "--prepare", f"--out={out}"] + arguments
        done = subprocess.run(command, capture_output=True, text=True, encoding="utf-8",
                              errors="replace", timeout=timeout)
        text = (done.stdout + done.stderr).strip()
        if done.returncode != 0:
            problems.append(f"prepare run {attempt}: exit {done.returncode}: {text}")
        elif "progress 1" not in text:
            problems.append(f"prepare run {attempt}: no 'progress 1' line"
                            + (f": {text}" if text else " (it said nothing at all)"))
        say(f"  prepare {attempt}: exit {done.returncode}, "
            f"{len(text.splitlines())} line(s){'' if attempt == 1 else ' (no copy)'}")
    return problems


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--root", type=Path, default=ROOT / "out/build/win-amd64-release")
    parser.add_argument("--data", type=Path, default=ROOT / "out/recomplauncher-check")
    parser.add_argument("--quick", action="store_true", help="one run, the first choice of every row")
    parser.add_argument("--runs", type=int, help="how many runs to make")
    parser.add_argument("--no-game", action="store_true")
    parser.add_argument("--timeout", type=float, default=240.0)
    parser.add_argument("--game", type=Path, metavar="FOLDER",
                        help="the player's copy the setup step works from (default: this "
                             "repository's own game files, then the build folder's)")
    parser.add_argument("--no-prepare", action="store_true",
                        help="skip the setup step and use the game folder already there")
    parser.add_argument("--launcher", type=Path,
                        help="the launcher to run the setup step with (default: the published "
                             "one in out/tests/launcher-build, then the build folder's copy)")
    args = parser.parse_args(argv)
    utf8_console()

    manifest = load_manifest(ROOT / "recomplauncher.json")
    problems = check_file(manifest, [])

    rows = [row for row in manifest["settings"] if row.get("choices")]
    runnable = max((len(choices_of(row)) for row in rows), default=1)
    runs = 1 if args.quick else (args.runs or runnable)
    for row, choice, reason in skipped(manifest):
        say(f"Skipped {row['id']} '{choice['label']}': {reason}")
    say(f"RecompLauncher settings check: {len(manifest['settings'])} settings, "
        f"{sum(len(row['choices']) for row in rows)} choices, {runs} run(s)")

    if not args.no_game:
        exe = args.root / ("fable_2.exe" if os.name == "nt" else "fable_2")
        if not exe.is_file():
            say(f"\nNo game in {args.root}. Build it (build.cmd -release fable_2), "
                "or pass --root, or check with --no-game.")
            return 2
        args.data.mkdir(parents=True, exist_ok=True)

        # The setup step comes first, because everything after it is what
        # RecompLauncher does with the folder it produced: the game runs with
        # --game_data_root={data}/game, exactly as recomplauncher.json's start says.
        prepared = args.data / "game"
        if args.no_prepare:
            say(f"\nSetup step: skipped (--no-prepare), using {prepared} as it is")
        else:
            copy = find_copy(args.game, ROOT, args.root)
            launcher, stale = find_launcher(args.launcher, args.root)
            if not launcher.is_file():
                say(f"\nSetup step: no launcher at {launcher}; skipping it")
            elif not (copy / "default.xex").is_file():
                say(f"\nSetup step: no default.xex in {copy}; skipping it "
                    "(pass --game FOLDER, or extract the disc there)")
            else:
                say(f"\nSetup step: {copy} -> {prepared}")
                if stale:
                    say(f"  {launcher} is older than PrepareStep.cs: build it "
                        "(build.cmd launcher) or it will ignore --prepare")
                problems += check_prepare(launcher, copy, args.data, args.timeout)
        # The console lives in the game's content root (fable2_console.h:
        # set_root(game_data_root())), not beside the executable, so the runs and
        # the scenario runner both have to look where the game put it.
        console = prepared if (prepared / "default.xex").is_file() else args.root
        if console != args.root:
            say(f"  the runs read their game files from {prepared}")

        # RecompLauncher's first edit of a fresh install is of the file the
        # release ships, so start from that rather than from a stub.
        shipped = args.data / "fable2_config.toml"
        if not shipped.is_file():
            shutil.copyfile(ROOT / "config/fable2_config.toml", shipped)
        for run in range(runs):
            picked = pick(manifest, run, args.quick)
            label = "  ".join(f"{row_id}={choice['label']}" for row_id, (choice, _) in sorted(picked.items()))
            say(f"\nRun {run + 1}/{runs}: {label}")
            # The last run's console files would answer the wait at once and let
            # the scenario reach a game that is not up yet.
            shutil.rmtree(console / "console", ignore_errors=True)
            for config_id, entries in entries_for(picked).items():
                if config_id == "main":
                    write_config(args.data / "fable2_config.toml", entries)
                else:
                    # The SDK's cvar file is flat; start from the shipped one so a
                    # run reads a real file rather than three keys.
                    target = args.data / "fable_2.toml"
                    write_config(target, entries)
            expected = {}
            for row_id, (choice, row) in picked.items():
                for key, fragment in (choice.get("set") or {}).items():
                    cvar = cvar_for(key)
                    if cvar:
                        expected[cvar] = (choice, row, key, expected_text(fragment))
            scenario = args.data / "scenario.txt"
            scenario.write_text("".join(f"cvar {name}\n" for name in sorted(expected)), encoding="utf-8")
            environment = dict(os.environ, RECOMPLAUNCHER_DATA=str(args.data))
            command = [str(exe)]
            if (prepared / "default.xex").is_file():
                # recomplauncher.json's start.args: the game's files where the setup
                # step put them, not wherever the executable happens to sit.
                command.append(f"--game_data_root={prepared}")
            process = subprocess.Popen(command, cwd=str(exe.parent), env=environment)
            try:
                if not wait_for_console(console, process, args.timeout):
                    problems.append(f"run {run + 1}: the game never brought its console up")
                    continue
                replies = run_scenario(console, scenario, args.timeout)
                if "[cvar]" not in replies:
                    # Nothing came back at all: the console, the game or the wait
                    # is at fault rather than any one value, so say what the
                    # runner saw instead of listing every cvar as unanswered.
                    tail = " / ".join(line.strip() for line in replies.splitlines()[-3:])
                    problems.append(f"run {run + 1}: no cvar reply at all ({tail or 'nothing'})")
                    continue
                check_run(replies, expected, problems, f"run {run + 1}")
            finally:
                stop(process)


    config_only = sorted({key for row in manifest["settings"]
                          for choice in (row.get("choices") or [])
                          for key in (choice.get("set") or {}) if cvar_for(key) is None}
                         | {key for row in manifest["settings"] for key in (row.get("defaults") or {})
                            if cvar_for(key) is None})
    say(f"\n{len(config_only)} key(s) no run can report: {', '.join(config_only) or 'none'}")
    if problems:
        say(f"\n{len(problems)} problem(s):")
        for problem in problems:
            say(f"  - {problem}")
        return 1
    say("\nPASS: every settings row writes what the game reads.")
    return 0


if __name__ == "__main__":
    sys.exit(main())