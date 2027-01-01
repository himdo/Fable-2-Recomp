"""Check the scenario runner (tools/run_scenario.py) against a fake game, and the scenarios in
tools/scenarios against the console's command names, without game files."""
import importlib.util
from pathlib import Path
import re
import threading
import time

import pytest

ROOT = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location("run_scenario", ROOT / "tools/run_scenario.py")
runner = importlib.util.module_from_spec(spec)
spec.loader.exec_module(runner)


class FakeGame:
    """Stands in for the game's console: takes console/in.txt and appends replies to out.txt.

    `replies` are written for each scenario it takes, then (unless finish=False) the echo of the
    end marker, as the real console would when it reaches the scenario's last line.
    """

    def __init__(self, console, replies, finish=True, newline="\n"):
        self.console, self.replies, self.finish, self.newline = console, replies, finish, newline
        self.taken = []
        self.stopping = threading.Event()
        self.thread = threading.Thread(target=self.run, daemon=True)

    def run(self):
        in_file = self.console / "in.txt"
        while not self.stopping.is_set():
            if in_file.exists():
                text = in_file.read_text(encoding="utf-8")
                in_file.unlink()
                self.taken.append(text)
                lines = list(self.replies)
                last = text.splitlines()[-1]
                if self.finish and last.startswith("echo "):
                    lines.append("[echo] " + last.removeprefix("echo "))  # what the console's echo replies
                with (self.console / "out.txt").open("ab") as out:
                    out.write("".join(line + self.newline for line in lines).encode("utf-8"))
            time.sleep(0.005)


@pytest.fixture(autouse=True)
def quick(monkeypatch):
    """Poll fast and give up on in.txt quickly, so the tests take milliseconds."""
    monkeypatch.setattr(runner, "POLL_SECONDS", 0.01)
    monkeypatch.setattr(runner, "TAKE_SECONDS", 0.3)


@pytest.fixture
def game_root(tmp_path):
    """A game root with an empty console folder and a one-line scenario next to it."""
    (tmp_path / "console").mkdir()
    (tmp_path / "scenario.txt").write_text("status\n", encoding="utf-8")
    return tmp_path


@pytest.fixture
def play(game_root):
    """Start a fake game with the given replies; it stops when the test ends."""
    games = []

    def start(replies, **options):
        game = FakeGame(game_root / "console", replies, **options)
        game.thread.start()
        games.append(game)
        return game

    yield start
    for game in games:
        game.stopping.set()
        game.thread.join()


def run(game_root, *options):
    return runner.main([str(game_root / "scenario.txt"), "--root", str(game_root), *options])


def describe_build_input():
    # --- Happy flow -------------------------------------------------------

    def test_should_end_the_scenario_with_the_echo_of_the_marker():
        assert runner.build_input("boot slot 1\nstatus\n", "7-42") == "boot slot 1\nstatus\necho __scenario_done 7-42\n"

    # --- Edge cases -------------------------------------------------------

    def test_should_add_a_missing_last_line_ending():
        assert runner.build_input("status", "7-42") == "status\necho __scenario_done 7-42\n"

    def test_should_send_only_the_marker_for_an_empty_scenario():
        assert runner.build_input("", "7-42") == "echo __scenario_done 7-42\n"


def describe_scenario_lines():
    # --- Happy flow -------------------------------------------------------

    def test_should_return_the_replies_before_the_marker():
        lines = ["[status] ok", "[expect] ok: 82F01234 = 0x00000064", "[echo] __scenario_done 7-42"]
        assert runner.scenario_lines(lines, "7-42") == ["[status] ok", "[expect] ok: 82F01234 = 0x00000064"]

    def test_should_return_none_until_the_marker_arrives():
        assert runner.scenario_lines(["[status] ok"], "7-42") is None

    # --- Edge cases -------------------------------------------------------

    def test_should_ignore_an_earlier_run_s_marker():
        assert runner.scenario_lines(["[echo] __scenario_done 6-41", "[status] ok"], "7-42") is None

    def test_should_ignore_a_marker_that_is_not_complete_yet():
        # The game may be halfway through writing the line.
        assert runner.scenario_lines(["[echo] __scenario_done 7-4"], "7-42") is None

    def test_should_read_windows_line_endings():
        assert runner.scenario_lines(["[status] ok\r", "[echo] __scenario_done 7-42\r"], "7-42") == ["[status] ok"]


def describe_failures():
    # --- Happy flow -------------------------------------------------------

    def test_should_find_console_errors_from_any_command():
        lines = ["[expect] ERR 82F01234 = 0x00000063, expected 0x00000064", "[boot] ERR gave up: title",
                 "[status] ok"]
        assert runner.failures(lines) == lines[:2]

    def test_should_find_lua_errors():
        assert runner.failures(["[lua] error: attempt to call a nil value", "[lua] = 120"]) == [
            "[lua] error: attempt to call a nil value"]

    @pytest.mark.parametrize("line", [
        "[lua] money failed: attempt to call a nil value",       # try / try_shapes
        "[lua] failed: attempt to index a nil value",            # target, ent
        "[lua] warp failed: bad argument #1",
        "[lua] give ObjectX failed at 3: no such item",
        "[lua] gametime: not available in this game build",      # a missing engine function
        "[lua] Timing table not available",
        "[lua] landscape height not available here",
        "[lua] entity not found: Bob",
        "[lua] not found: Debug.Nothing",
        "[lua] not found",
        "[lua] no hero (load a save first)",
        "[lua] usage: time <hour>",
        "[lua] cannot compile (or loadstring unavailable): x(",
    ])
    def test_should_find_a_lua_command_that_says_its_call_did_not_work(line):
        assert runner.failures([line]) == [line]

    def test_should_find_a_line_that_is_neither_a_command_nor_lua():
        # What console_cmds.lua replies to a typo such as "mony".
        typo = "[lua] unknown command (and not valid Lua): mony  -- try help"
        assert runner.failures([typo, "[lua] = 120"]) == [typo]

    # --- Edge cases -------------------------------------------------------

    def test_should_not_count_an_ok_reply():
        assert runner.failures(["[expect] ok: 82F01234 = 0x00000064"]) == []

    def test_should_not_count_a_reply_that_only_mentions_err():
        assert runner.failures(["[lua] = ERROR_NONE", "[echo] ERRANDS done", "[lua] the error count is 0"]) == []

    @pytest.mark.parametrize("line", [
        '[lua] = "Quest failed"',                                # a Lua value, not a failure
        '[lua] title: ok -> "not found yet"',
        "[lua] target: ok -> Entity: UID = 1 | Name = \"Guard failed\"",
        "[lua] money: ok -> 5599996",
        "[lua] morality: n/a",                                   # stats: neither shape fitted
        "[lua] no target",
        "[lua] pose ExpressionFlexLoop: made available for now",
        "[lua] places: (none)",
    ])
    def test_should_not_count_values_and_harmless_replies(line):
        assert runner.failures([line]) == []


def describe_dropped_lines():
    # --- Happy flow -------------------------------------------------------

    def test_should_return_the_replies_up_to_the_dropped_queue():
        lines = ["[boot] waiting", "[waitui] ERR timed out waiting for LOAD_CARD_ACTIVE; queued commands dropped",
                 "[status] from someone else"]
        assert runner.dropped_lines(lines) == lines[:2]

    # --- Edge cases -------------------------------------------------------

    def test_should_return_none_without_a_dropped_queue():
        assert runner.dropped_lines(["[waitui] fired: END_LEGAL", "[boot] ERR gave up: title"]) is None

    def test_should_read_windows_line_endings():
        assert runner.dropped_lines(["[waitui] ERR timed out waiting for X; queued commands dropped\r"]) == [
            "[waitui] ERR timed out waiting for X; queued commands dropped"]


def describe_screenshots():
    # --- Happy flow -------------------------------------------------------

    def test_should_list_the_saved_files_in_order():
        lines = [r"[shot] saved C:\game\console\shots\a.png 1920x1080", "[status] ok",
                 r"[shot] saved C:\game\console\shots\b.png 960x540"]
        assert runner.screenshots(lines) == [r"C:\game\console\shots\a.png", r"C:\game\console\shots\b.png"]

    # --- Edge cases -------------------------------------------------------

    def test_should_keep_spaces_in_a_path():
        assert runner.screenshots([r"[shot] saved C:\My Games\shot 1.png 1920x1080"]) == [r"C:\My Games\shot 1.png"]

    def test_should_skip_a_failed_screenshot():
        assert runner.screenshots(["[shot] ERR capture failed: no presenter"]) == []


def describe_read_from():
    # --- Happy flow -------------------------------------------------------

    def test_should_read_only_what_comes_after_the_offset(tmp_path):
        out = tmp_path / "out.txt"
        out.write_bytes(b"old\nnew\n")
        assert runner.read_from(out, len(b"old\n")) == ["new"]

    # --- Edge cases -------------------------------------------------------

    def test_should_read_nothing_from_a_missing_file(tmp_path):
        assert runner.read_from(tmp_path / "out.txt", 0) == []

    def test_should_read_a_file_that_got_shorter_from_the_start(tmp_path):
        # Someone cleared out.txt while the scenario ran.
        out = tmp_path / "out.txt"
        out.write_bytes(b"new\n")
        assert runner.read_from(out, 100) == ["new"]

    def test_should_read_bytes_that_are_not_utf_8(tmp_path):
        out = tmp_path / "out.txt"
        out.write_bytes(b"[lua] = \xff\n")
        assert runner.read_from(out, 0) == ["[lua] = \ufffd"]


def describe_main():
    # --- Happy flow -------------------------------------------------------

    def test_should_pass_when_no_reply_is_an_error(game_root, play, capsys):
        play(["[status] frames 200, queue 0, frozen 0, trace off, errors 0"])
        assert run(game_root) == 0
        assert capsys.readouterr().out == ("[status] frames 200, queue 0, frozen 0, trace off, errors 0\n"
                                           "PASS (1 line)\n")

    def test_should_fail_and_list_the_failing_lines(game_root, play, capsys):
        play(["[boot] ERR gave up: title", "[status] ok"])
        assert run(game_root) == 1
        assert capsys.readouterr().out == ("[boot] ERR gave up: title\n[status] ok\n"
                                           "FAIL: 1 failing line\n  [boot] ERR gave up: title\n")

    def test_should_list_the_screenshots(game_root, play, capsys):
        play([r"[shot] saved C:\game\console\shots\a.png 1920x1080"])
        assert run(game_root) == 0
        assert "Screenshots:\n  C:\\game\\console\\shots\\a.png\nPASS" in capsys.readouterr().out

    def test_should_send_the_scenario_with_the_marker(game_root, play):
        game = play([])
        run(game_root)
        assert game.taken[0].startswith("status\necho __scenario_done ")

    def test_should_only_count_replies_written_after_it_started(game_root, play, capsys):
        (game_root / "console" / "out.txt").write_text("[boot] ERR gave up: title\n", encoding="utf-8")
        play(["[status] ok"])
        assert run(game_root) == 0
        assert "gave up" not in capsys.readouterr().out

    def test_should_wait_for_an_earlier_in_txt_to_be_taken(game_root, play):
        (game_root / "console" / "in.txt").write_text("status\n", encoding="utf-8")
        game = play([])
        assert run(game_root) == 0
        assert len(game.taken) == 2

    # --- Bad flow ---------------------------------------------------------

    def test_should_fail_at_once_when_a_waitui_timeout_drops_the_end_marker(game_root, play, capsys):
        # The real console clears its queue on a waitui timeout, so the marker's echo never comes.
        drop = "[waitui] ERR timed out waiting for LOAD_CARD_ACTIVE; queued commands dropped"
        play(["[boot] waiting", drop], finish=False)
        started = time.monotonic()
        assert run(game_root, "--timeout", "30") == 1
        assert time.monotonic() - started < 5
        captured = capsys.readouterr()
        assert captured.out == f"[boot] waiting\n{drop}\nFAIL: 1 failing line\n  {drop}\n"
        assert "dropped the rest of the scenario" in captured.err

    def test_should_exit_2_without_a_console_folder(tmp_path, capsys):
        (tmp_path / "scenario.txt").write_text("status\n", encoding="utf-8")
        assert runner.main([str(tmp_path / "scenario.txt"), "--root", str(tmp_path)]) == 2
        assert "no console folder" in capsys.readouterr().err

    def test_should_exit_2_when_the_scenario_file_is_missing(game_root, capsys):
        assert runner.main([str(game_root / "missing.txt"), "--root", str(game_root)]) == 2
        assert "missing.txt" in capsys.readouterr().err

    def test_should_exit_2_and_take_back_in_txt_when_the_game_does_not_read_it(game_root, capsys):
        # No fake game: nothing ever takes in.txt.
        assert run(game_root) == 2
        assert "didn't read console/in.txt" in capsys.readouterr().err
        assert not (game_root / "console" / "in.txt").exists()

    def test_should_take_back_in_txt_when_it_is_interrupted(game_root, monkeypatch):
        in_file = game_root / "console" / "in.txt"

        def interrupt(path, seconds):
            if in_file.exists():  # not while it waits for an earlier one
                raise KeyboardInterrupt
            return True

        monkeypatch.setattr(runner, "wait_until_gone", interrupt)
        with pytest.raises(KeyboardInterrupt):
            run(game_root)
        assert not in_file.exists()

    def test_should_exit_2_when_an_earlier_in_txt_is_never_taken(game_root, capsys):
        (game_root / "console" / "in.txt").write_text("someone else's commands\n", encoding="utf-8")
        assert run(game_root) == 2
        assert "didn't read console/in.txt" in capsys.readouterr().err
        # Not ours, so it stays.
        assert (game_root / "console" / "in.txt").read_text(encoding="utf-8") == "someone else's commands\n"

    def test_should_exit_2_and_show_the_replies_so_far_when_it_does_not_finish(game_root, play, capsys):
        play(["[boot] waiting for the title"], finish=False)
        assert run(game_root, "--timeout", "0.2") == 2
        captured = capsys.readouterr()
        assert captured.out == "[boot] waiting for the title\n"
        assert "didn't finish within 0.2 s" in captured.err

    @pytest.mark.parametrize("timeout", ["0", "-5"])
    def test_should_give_a_usage_error_for_a_timeout_that_is_not_positive(game_root, capsys, timeout):
        with pytest.raises(SystemExit) as stopped:
            run(game_root, "--timeout", timeout)
        assert stopped.value.code == 2
        assert "--timeout" in capsys.readouterr().err

    # --- Edge cases -------------------------------------------------------

    def test_should_drop_a_byte_order_mark_from_the_scenario(game_root, play):
        # PowerShell 5.1's Out-File writes one; the console would read it as part of the first command.
        (game_root / "scenario.txt").write_bytes(b"\xef\xbb\xbfstatus\n")
        game = play([])
        assert run(game_root) == 0
        assert game.taken[0].startswith("status\necho __scenario_done ")

    def test_should_leave_no_temporary_file_behind(game_root, play):
        play([])
        run(game_root)
        assert sorted(path.name for path in (game_root / "console").iterdir()) == ["out.txt"]

    def test_should_read_windows_line_endings_from_out_txt(game_root, play, capsys):
        play(["[status] ok"], newline="\r\n")
        assert run(game_root) == 0
        assert capsys.readouterr().out == "[status] ok\nPASS (1 line)\n"

    def test_should_pass_a_scenario_with_no_replies(game_root, play, capsys):
        play([])
        assert run(game_root) == 0
        assert capsys.readouterr().out == "PASS (0 lines)\n"


# --- The scenarios in tools/scenarios ------------------------------------------

SCENARIOS = sorted((ROOT / "tools/scenarios").glob("*.txt"))
# Host commands are matched by name in src/core/fable2_console.h, Lua commands are
# registered with add("<name>", ...) in src/lua/console_cmds.lua.
HOST_COMMANDS = set(re.findall(r'name == "([a-z0-9]+)"',
                               (ROOT / "src/core/fable2_console.h").read_text(encoding="utf-8")))
LUA_COMMANDS = set(re.findall(r'^add\("([a-z0-9_]+)"',
                              (ROOT / "src/lua/console_cmds.lua").read_text(encoding="utf-8"), re.MULTILINE))
# Commands whose second word is a value the console reads with strtoll(..., 0).
VALUE_COMMANDS = {"expect", "poke", "freeze"}


SEEDED_CVARS = set(re.findall(r'seed_cvar\("([a-z0-9_]+)"',
                              (ROOT / "src/core/fable_2_app.h").read_text(encoding="utf-8")))


def is_raw_lua(command):
    """`lua ...` and `!...` lines keep their ';' and may hold '#' (enqueue_text in fable2_console.h)."""
    return command[:4].lower() == "lua " or command.startswith("!")


def commands(path):
    """The commands of a scenario as the console queues them: no blank or # lines, split on ';'
    except raw Lua lines."""
    for line in path.read_text(encoding="utf-8").splitlines():
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        if is_raw_lua(line):
            yield line
        else:
            yield from (part.strip() for part in line.split(";") if part.strip())


def lines_of(path):
    """The non-blank, non-comment lines of a scenario, as written."""
    return [line.strip() for line in path.read_text(encoding="utf-8").splitlines()
            if line.strip() and not line.strip().startswith("#")]


def describe_the_scenarios_in_tools_scenarios():
    # --- Happy flow -------------------------------------------------------

    def test_should_ship_the_scenarios_described_in_tests_readme():
        assert [path.name for path in SCENARIOS] == [
            "audio.txt", "benchmark.txt", "benchmark_stage.txt", "console_bindings.txt", "gold.txt", "invert.txt",
            "lua_round_trips.txt", "minimap_data_probe.txt", "minimap_probe.txt", "settings.txt", "shot.txt",
            "smoke.txt", "time.txt", "warp.txt", "widescreen.txt"]

    def test_should_find_the_console_s_command_names():
        # A guard for the patterns above: if they stop matching, every scenario would fail.
        assert {"boot", "wait", "expect", "ws", "photo", "status", "cvar", "repeat", "gui", "shot"} <= HOST_COMMANDS
        assert {"money", "info", "level", "pos", "lua", "warp", "ui"} <= LUA_COMMANDS
        assert {"mouse_look", "user_language"} <= SEEDED_CVARS

    def test_should_check_every_setting_seeded_into_a_cvar():
        # settings.txt must follow src/core/fable_2_app.h: add a line there when you add a seed_cvar.
        names = [command.split()[1] for command in commands(ROOT / "tools/scenarios/settings.txt")]
        assert sorted(names) == sorted(SEEDED_CVARS)

    def test_should_boot_only_in_the_smoke_scenario():
        # boot only works from the start-up screens, so the other scenarios run in a loaded save.
        booting = [path.name for path in SCENARIOS
                   if any(command.split()[0].lower() == "boot" for command in commands(path))]
        assert booting == ["smoke.txt"]

    @pytest.mark.parametrize("path", SCENARIOS, ids=lambda path: path.name)
    def test_should_use_only_commands_the_console_knows(path):
        known = HOST_COMMANDS | LUA_COMMANDS
        assert [command for command in commands(path) if command.split()[0].lower() not in known] == []

    @pytest.mark.parametrize("path", SCENARIOS, ids=lambda path: path.name)
    def test_should_start_with_a_comment_saying_what_it_checks(path):
        assert path.read_text(encoding="utf-8").startswith("# ")

    # --- Edge cases -------------------------------------------------------

    @pytest.mark.parametrize("path", SCENARIOS, ids=lambda path: path.name)
    def test_should_keep_comments_on_their_own_lines(path):
        # The console only skips lines that start with '#'; a '#' after a command becomes arguments.
        # Raw Lua may use '#', Lua's length operator.
        assert [command for command in commands(path) if "#" in command and not is_raw_lua(command)] == []

    @pytest.mark.parametrize("path", SCENARIOS, ids=lambda path: path.name)
    def test_should_keep_gui_lua_free_of_semicolons(path):
        # enqueue_text splits a `gui <lua>` line at ';' (only `lua` and `!` lines keep theirs).
        assert [line for line in lines_of(path) if line.lower().startswith("gui ") and ";" in line] == []

    @pytest.mark.parametrize("path", SCENARIOS, ids=lambda path: path.name)
    def test_should_give_values_the_console_can_read(path):
        # strtoll(..., 0) needs 0x for hex: "3FE00000" alone is a usage error in the game.
        for command in commands(path):
            words = command.split()
            if words[0].lower() in VALUE_COMMANDS:
                int(words[2], 0)

    @pytest.mark.parametrize("path", SCENARIOS, ids=lambda path: path.name)
    def test_should_have_no_byte_order_mark(path):
        # The runner drops one, but `f2 exec` reads the file as it is.
        assert not path.read_bytes().startswith(b"\xef\xbb\xbf")
