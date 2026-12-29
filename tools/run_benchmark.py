#!/usr/bin/env python3
"""Play the benchmark scenario in a build and print how fast each part ran.

Starts the game, plays tools/scenarios/benchmark.txt through the f2 console, closes
the game, and does it again for each run. It needs nothing in the build but the
console and the FPS meter (FABLE2_FPS_METER=1), so it also measures an official
release, unmodified, and two builds can be compared.

The scenario marks its parts with `__bench begin <kind> <name>` and `__bench end`,
which the console prints. A `load` part is timed. A `play` part gets the numbers of the
five-second windows of fps_meter.log that lie wholly inside it:

  fps       frames over time
  1% low    mean of the windows' 1% lows
  worst     longest frame, ms
  hitches   frames longer than 50 ms

The game plays on a copy of the saves, settings and caches (RECOMPLAUNCHER_DATA), so the
player's own are only read. Their frame limits stay on: turn VSync and the limits off
first, or two builds can both show the limit. A release before 1.7.0 doesn't know that
variable and would play on the player's saves, so it is refused. Every run starts from
the same save, the newest. The first run compiles shaders and reads the game files from
disk: it is printed, but only the later runs count in the averages. The spread is the
largest difference between the fps of two of those runs, in percent; a smaller
difference between two builds says nothing. Loads are printed as fastest to slowest,
because the game can stand still in one for 5, 10 or 15 seconds, on a timer of its own.

usage: run_benchmark.py --game <folder of fable_2> [--root <game root>]
                        [--data <folder>] [--runs N] [-- <game arguments>]

  --game      the build: the folder that holds fable_2 (fable_2.exe on Windows)
  --root      the folder with default.xex, data/ and console/ (default: --game)
  --data      where the saves and settings to copy are (default: --game)
  --runs      counted runs after the first one (default 2)

It stops at the first reply that is a failure (tools/run_scenario.py lists them).
Exit codes: 0 all runs passed, 1 one didn't.
"""
import argparse
from dataclasses import dataclass, field
import os
from pathlib import Path
import re
import shutil
import statistics
import subprocess
import sys
import tempfile
import time

import run_scenario

SCENARIO = Path(__file__).resolve().parent / "scenarios" / "benchmark.txt"
POLL_SECONDS = 0.02
RUN_TIMEOUT = 1200.0
WINDOW_SECONDS = 5.0  # src/diagnostics/fps_meter.h closes a window every 5 s
PLAYER_FILES = ("saves", "cache", "fable_2.toml", "fable2_config.toml")
MARK = re.compile(r"^\[echo\] __bench (?:begin (load|play) (\S+)|end)$")
WINDOW = re.compile(r"mainloop rate=([\d.]+)/s low1%=([\d.]+) worst=([\d.]+)ms hitches>50ms=(\d+)")


@dataclass
class Window:
    end: float
    fps: float
    low: float
    worst: float
    hitches: int


@dataclass
class Part:
    kind: str
    name: str
    begin: float
    end: float = 0.0
    windows: list[Window] = field(default_factory=list)

    def numbers(self) -> list[float]:
        """Seconds for a load; fps, 1% low, worst frame and hitches for a part that is played."""
        if self.kind == "load":
            return [self.end - self.begin]
        return [statistics.mean(w.fps for w in self.windows), statistics.mean(w.low for w in self.windows),
                max(w.worst for w in self.windows), sum(w.hitches for w in self.windows)]


def parse_window(line: str, now: float) -> Window | None:
    match = WINDOW.search(line)
    if not match:
        return None
    return Window(now, float(match[1]), float(match[2]), float(match[3]), int(match[4]))


def read_marks(lines: list[tuple[float, str]]) -> list[Part]:
    """The parts between the scenario's marks. Raises ValueError when the marks don't pair up."""
    parts: list[Part] = []
    is_open = False
    for now, line in lines:
        match = MARK.match(line)
        if not match:
            continue
        if bool(match[1]) == is_open:
            raise ValueError(f"unpaired mark: {line}")
        if match[1]:
            parts.append(Part(match[1], match[2], now))
        else:
            parts[-1].end = now
        is_open = bool(match[1])
    if is_open or not parts:
        raise ValueError("the scenario ended inside a part" if is_open else "the scenario marked no part")
    return parts


def assign_windows(parts: list[Part], windows: list[Window]) -> None:
    """Give each played part the windows wholly inside it. Raises ValueError for a part without one."""
    for part in parts:
        if part.kind == "play":
            part.windows = [w for w in windows if w.end - WINDOW_SECONDS >= part.begin and w.end <= part.end]
            if not part.windows:
                raise ValueError(f"no FPS meter window inside {part.name}")


def table(runs: list[list[Part]]) -> str:
    """The averages over `runs` in Markdown: the range of a load, the spread of the fps of a played part."""
    lines = ["| Part | Seconds | fps | 1% low | Worst ms | Hitches | Spread |", "|---|---|---|---|---|---|---|"]
    for same in zip(*runs):
        numbers = [part.numbers() for part in same]
        mean = [statistics.mean(column) for column in zip(*numbers)]
        low, high = min(row[0] for row in numbers), max(row[0] for row in numbers)
        if same[0].kind == "load":
            seconds = f"{low:.1f}" if len(runs) == 1 else f"{low:.1f} to {high:.1f}"
            cells = [f"load {same[0].name}", seconds, "", "", "", "", ""]
        else:
            spread = f"{(high - low) / mean[0] * 100:.1f}%" if len(runs) > 1 else ""
            cells = [same[0].name, "", f"{mean[0]:.1f}", f"{mean[1]:.1f}", f"{mean[2]:.0f}", f"{mean[3]:.1f}", spread]
        lines.append("| " + " | ".join(cells) + " |")
    return "\n".join(lines)


class Tail:
    """The whole lines a file gains, each with the time it was seen."""

    def __init__(self, path: Path, offset: int = 0):
        self.path, self.offset, self.rest = path, offset, b""

    def read(self) -> list[tuple[float, str]]:
        if not self.path.is_file():
            return []
        with self.path.open("rb") as file:
            file.seek(self.offset)
            data = file.read()
        self.offset += len(data)
        *lines, self.rest = (self.rest + data).split(b"\n")
        now = time.monotonic()
        return [(now, line.decode("utf-8", errors="replace").rstrip("\r")) for line in lines]


def play(game: subprocess.Popen, console: Path, meter: Path, text: str) -> list[Part]:
    """Play the scenario once and measure its parts. Raises ValueError when a step fails or it can't be finished."""
    marker = run_scenario.new_marker()
    text = run_scenario.build_input(text, marker)
    offset = None
    deadline = time.monotonic() + 60
    while offset is None:  # the console answers once the game's main loop runs
        if game.poll() is not None or time.monotonic() > deadline:
            raise ValueError("the game didn't start, or its console is off")
        offset = run_scenario.hand_over(console, text)
    replies, meter_tail = Tail(console / "out.txt", offset), Tail(meter)
    lines: list[tuple[float, str]] = []
    windows: list[Window] = []
    deadline = time.monotonic() + RUN_TIMEOUT
    while run_scenario.scenario_lines([line for _, line in lines], marker) is None:
        if game.poll() is not None:
            raise ValueError(f"the game ended with status {game.returncode}")
        if time.monotonic() > deadline:
            raise ValueError("the scenario didn't finish; last reply: " + (lines[-1][1] if lines else "none"))
        time.sleep(POLL_SECONDS)
        new = replies.read()
        if failed := run_scenario.failures([line for _, line in new]):
            raise ValueError(f"the scenario failed: {failed[0]}")
        lines += new
        windows += [w for now, line in meter_tail.read() if (w := parse_window(line, now))]
    parts = read_marks(lines)
    assign_windows(parts, windows)
    return parts


def copy_player_files(source: Path, target: Path, names: tuple[str, ...]) -> None:
    for name in names:
        if (source / name).is_dir():
            shutil.rmtree(target / name, ignore_errors=True)
            shutil.copytree(source / name, target / name)
        elif (source / name).is_file():
            shutil.copy2(source / name, target / name)


def keep_newest_save(saves: Path) -> None:
    """Leave one hero in a copy of the saves: with a single save, Load Game loads it without a list."""
    heroes = sorted(saves.glob("*/4D5307F1/00000001/*/mainsave.bin"), key=lambda path: path.stat().st_mtime)
    for save in heroes[:-1]:
        hero = save.parent
        shutil.rmtree(hero)
        (hero.parents[1] / "Headers" / hero.parent.name / f"{hero.name}.header").unlink(missing_ok=True)


def plays_on_a_copy(program: Path) -> bool:
    """Whether the build knows RECOMPLAUNCHER_DATA. Without it, it would play on the player's own saves."""
    return b"RECOMPLAUNCHER_DATA" in program.read_bytes()


def run_once(program: Path, root: Path, data: Path, game_args: list[str], text: str) -> list[Part]:
    # fps_meter.log goes to the game's working directory.
    (data / "fps_meter.log").unlink(missing_ok=True)
    env = os.environ | {"FABLE2_FPS_METER": "1", "RECOMPLAUNCHER_DATA": str(data)}
    with (data / "game.log").open("wb") as log:
        # Folders set in the player's fable_2.toml would win over RECOMPLAUNCHER_DATA.
        game = subprocess.Popen([str(program), f"--game_data_root={root}", *game_args,
                                 f"--user_data_root={data / 'saves'}", f"--cache_root={data / 'cache'}"], cwd=data, env=env,
                                stdout=log, stderr=subprocess.STDOUT)
        try:
            return play(game, root / "console", data / "fps_meter.log", text)
        finally:
            game.terminate()
            try:
                game.wait(20)
            except subprocess.TimeoutExpired:
                game.kill()
                game.wait()


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--game", type=Path, required=True, help="the folder that holds fable_2")
    parser.add_argument("--root", type=Path, help="the folder with default.xex, data/ and console/ (default: --game)")
    parser.add_argument("--data", type=Path, help="where the saves and settings to copy are (default: --game)")
    parser.add_argument("--runs", type=int, default=2, help="counted runs after the first one (default 2)")
    parser.add_argument("game_args", nargs="*", help="arguments for the game, after --")
    args = parser.parse_args(argv)
    if args.runs < 1:
        parser.error("--runs must be 1 or more")
    game = args.game.resolve()
    root = (args.root or game).resolve()
    source = (args.data or game).resolve()
    program = game / ("fable_2.exe" if os.name == "nt" else "fable_2")
    for needed in (program, root / "default.xex", source / "saves"):
        if not needed.exists():
            print(f"run_benchmark: {needed} not found", file=sys.stderr)
            return 1
    if not plays_on_a_copy(program):
        print(f"run_benchmark: {program} is older than 1.7.0 and would play on your own saves", file=sys.stderr)
        return 1
    (root / "console").mkdir(exist_ok=True)

    text = SCENARIO.read_text(encoding="utf-8")
    runs: list[list[Part]] = []
    with tempfile.TemporaryDirectory(prefix="fable2-benchmark-") as folder:
        data = Path(folder)
        copy_player_files(source, data, PLAYER_FILES)
        for number in range(args.runs + 1):
            copy_player_files(source, data, ("saves",))
            keep_newest_save(data / "saves")
            try:
                parts = run_once(program, root, data, args.game_args, text)
            except ValueError as error:
                print(f"run_benchmark: {error}", file=sys.stderr)
                return 1
            print(f"\nRun {number + 1}{' (first, not counted)' if number == 0 else ''}\n\n{table([parts])}", flush=True)
            runs.append(parts)
    print(f"\nAverage of {args.runs}\n\n{table(runs[1:])}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
