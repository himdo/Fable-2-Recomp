"""Check what tools/run_benchmark.py makes of the console's marks and the FPS meter's lines,
without the game."""
import importlib.util
import os
from pathlib import Path
import re
import sys

import pytest

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))  # it imports run_scenario
spec = importlib.util.spec_from_file_location("run_benchmark", ROOT / "tools/run_benchmark.py")
bench = importlib.util.module_from_spec(spec)
sys.modules["run_benchmark"] = bench  # dataclass looks its module up there
spec.loader.exec_module(bench)
sys.path.pop(0)


def played(fps, low=50.0, worst=20.0, hitches=0):
    return bench.Part("play", "run", 0.0, 25.0, [bench.Window(10.0, fps, low, worst, hitches)])


def describe_parse_window():
    def test_should_read_a_line_of_the_fps_meter():
        line = "18:33:00 t=    35s mainloop rate=65.6/s low1%=15.6 worst=209.3ms hitches>50ms=6 (total 3688)"
        assert bench.parse_window(line, 7.0) == bench.Window(7.0, 65.6, 15.6, 209.3, 6)

    def test_should_skip_any_other_line():
        assert bench.parse_window("hello", 7.0) is None

    def test_should_match_the_format_the_meter_writes():
        source = (ROOT / "src/diagnostics/fps_meter.h").read_text(encoding="utf-8")
        assert "mainloop rate=%.1f/s low1%%=%.1f worst=%.1fms hitches>50ms=%zu" in source
        assert f"(now_us - start) >= {int(bench.WINDOW_SECONDS)}'000'000" in source


def describe_read_marks():
    def test_should_time_the_parts_and_skip_other_replies():
        parts = bench.read_marks([(1.0, "[echo] __bench begin load save"), (2.0, "[lua] level: ok"),
                                  (4.5, "[echo] __bench end"), (5.0, "[echo] __bench begin play run"),
                                  (30.0, "[echo] __bench end")])
        assert [(p.kind, p.name, p.begin, p.end) for p in parts] == [("load", "save", 1.0, 4.5), ("play", "run", 5.0, 30.0)]

    @pytest.mark.parametrize("lines", [
        ["[echo] __bench end"],
        ["[echo] __bench begin play run"],
        ["[echo] __bench begin play run", "[echo] __bench begin play walk", "[echo] __bench end"],
        [],
    ])
    def test_should_reject_marks_that_do_not_pair_up(lines):
        with pytest.raises(ValueError):
            bench.read_marks([(float(i), line) for i, line in enumerate(lines)])


def describe_scenario():
    text = bench.SCENARIO.read_text(encoding="utf-8")

    def test_should_mark_the_same_parts_as_the_game_s_benchmark_has_scenes():
        scenes = set(re.findall(r'(?:Film|Battle)\("([a-z-]+)"', (ROOT / "src/core/fable2_bench_scenes.h").read_text(encoding="utf-8")))
        parts = [part.name for part in bench.read_marks(
            [(0.0, f"[echo] {line.removeprefix('echo ')}") for line in text.splitlines() if line.startswith("echo __bench")])]
        films = {name.removeprefix("film-").replace("slums", "oldtown") for name in parts if name.startswith("film-")}
        battles = {f"{name.removeprefix('battle-')}-battle" for name in parts if name.startswith("battle-")}
        assert len(scenes) == 9 and scenes == films | battles

    def test_should_fly_the_routes_of_the_game_s_benchmark():
        # The scenario's keys are the control points of a uniform cubic B-spline, one per second. The
        # game's routes have where that curve is every second; there yaw 0 looks along +Y.
        source = (ROOT / "src/core/fable2_bench_films.h").read_text(encoding="utf-8")
        routes = [[[float(x) for x in point.split(",")] for point in re.findall(r"\{(-?\d[^{}]*)\}", route)]
                  for route in re.findall(r"= \{\n(.*?)\};", source, re.S)]
        films = [[[float(x) for x in key.split(",")] for key in re.findall(r"\{ (-?\d[^{}]*) \}", keys)]
                 for keys in re.findall(r'^lua __bench\.film\("\w+", (.*)\)$', text, re.M)]
        assert len(films) == 6 and [len(route) for route in routes] == [len(keys) for keys in films]
        for route, keys in zip(routes, films):
            for i, point in enumerate(route):
                around = keys[max(i - 1, 0)], keys[i], keys[min(i + 1, len(keys) - 1)]
                x, y, z, yaw, pitch = [(a + 4 * b + c) / 6 for a, b, c in zip(*around)]
                assert point[:3] + point[4:] == pytest.approx([x, y, z, pitch], abs=0.051)
                assert (point[3] - yaw + 90 + 180) % 360 - 180 == pytest.approx(0, abs=0.051)


    def test_should_have_the_same_scenes_in_the_game_s_script():
        lua = (ROOT / "src/lua/bench_stage.lua").read_text(encoding="utf-8")
        entries = re.findall(r'^  (?:\["([a-z-]+)"\]|([a-z]+)) = \{(.*?)(?=^  \S+ = \{|^\}$)', lua, re.S | re.M)
        living = {bracketed or plain: body for bracketed, plain, body in entries if "living = true" in body}
        source = (ROOT / "src/core/fable2_bench_scenes.h").read_text(encoding="utf-8")
        battles = re.findall(r'Battle\("([a-z-]+)", "\w+", ([\d.]+), ([\d.]+), ([\d.]+), [\d.]+\)', source)
        assert set(living) == set(re.findall(r'(?:Film|Battle)\("([a-z-]+)"', source))
        assert len(battles) == 3
        for name, *centre in battles:
            at = re.search(r"at = \{ ([^}]*) \}", living[name])[1].split(", ")
            assert [float(x) for x in at] == [float(x) for x in centre]


def describe_the_game_s_scenes():
    keys = re.findall(r'"(Game_Benchmark_Scene_\w+)"', (ROOT / "src/core/fable2_bench_scenes.h").read_text(encoding="utf-8"))
    names = [line for line in (ROOT / "locales.txt").read_text(encoding="utf-8").splitlines() if line.startswith("[")]

    def test_should_have_a_name_and_a_description():
        assert len(keys) == 11
        assert [key for key in keys if f"[{key}]" not in names or f"[{key}_About]" not in names] == []

    def test_should_have_every_text_only_once():
        # The game takes the last one of two with the same name.
        assert [name for name in names if names.count(name) > 1] == []


def describe_assign_windows():
    def test_should_count_only_windows_wholly_inside_a_part():
        part = bench.Part("play", "run", 10.0, 25.0)
        windows = [bench.Window(end, 60.0, 50.0, 20.0, 0) for end in (14.9, 15.0, 20.0, 25.0, 25.1)]
        bench.assign_windows([part], windows)
        assert [w.end for w in part.windows] == [15.0, 20.0, 25.0]

    def test_should_reject_a_played_part_without_a_window():
        with pytest.raises(ValueError, match="run"):
            bench.assign_windows([bench.Part("play", "run", 10.0, 14.0)], [bench.Window(12.0, 60.0, 50.0, 20.0, 0)])


def describe_table():
    def test_should_average_the_windows_of_a_part():
        part = bench.Part("play", "run", 0.0, 25.0, [bench.Window(5.0, 60.0, 40.0, 30.0, 1), bench.Window(10.0, 80.0, 50.0, 90.0, 2)])
        assert part.numbers() == [70.0, 45.0, 90.0, 3]

    def test_should_average_the_runs_and_give_the_range_of_a_load_and_the_spread_of_the_fps():
        lines = bench.table([[bench.Part("load", "save", 0.0, 3.0), played(90.0)],
                             [bench.Part("load", "save", 0.0, 5.0), played(110.0, hitches=1)]]).splitlines()
        assert lines[2] == "| load save | 3.0 to 5.0 |  |  |  |  |  |"
        assert lines[3] == "| run |  | 100.0 | 50.0 | 20 | 0.5 | 20.0% |"


def describe_tail():
    def test_should_hold_a_half_written_line_back(tmp_path):
        path = tmp_path / "out.txt"
        path.write_bytes(b"old\n")
        tail = bench.Tail(path, 4)
        with path.open("ab") as file:
            file.write(b"one\r\ntw")
        assert [line for _, line in tail.read()] == ["one"]
        with path.open("ab") as file:
            file.write(b"o\n")
        assert [line for _, line in tail.read()] == ["two"]

    def test_should_read_nothing_from_a_missing_file(tmp_path):
        assert bench.Tail(tmp_path / "none").read() == []


def describe_keep_newest_save():
    def test_should_leave_only_the_newest_hero(tmp_path):
        title = tmp_path / "B13EBABEBABEBABE" / "4D5307F1"
        (title / "Headers" / "00000001").mkdir(parents=True)
        for age, name in enumerate(["Hero001", "Hero000", "Hero002"]):
            save = title / "00000001" / name / "mainsave.bin"
            save.parent.mkdir(parents=True)
            save.write_bytes(b"")
            os.utime(save, (1000 - age, 1000 - age))
            (title / "Headers" / "00000001" / f"{name}.header").write_bytes(b"")
        bench.keep_newest_save(tmp_path)
        assert [p.name for p in (title / "00000001").iterdir()] == ["Hero001"]
        assert [p.name for p in (title / "Headers" / "00000001").iterdir()] == ["Hero001.header"]


def describe_plays_on_a_copy():
    def test_should_refuse_a_build_that_ignores_the_variable(tmp_path):
        game = tmp_path / "fable_2"
        game.write_bytes(b"\0FABLE2_FPS_METER\0")
        assert not bench.plays_on_a_copy(game)
        game.write_bytes(b"\0FABLE2_FPS_METER\0RECOMPLAUNCHER_DATA\0")
        assert bench.plays_on_a_copy(game)

    def test_should_match_the_variable_the_game_reads():
        assert 'RECOMPLAUNCHER_DATA' in (ROOT / "src/core/fable2_data_root.h").read_text(encoding="utf-8")
