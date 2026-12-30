"""tools/lua_callshapes.py, which writes docs/reference/lua_call_shapes.md from the script banks.

The bytecode is put together here, so no test needs the game's banks.
"""
import importlib.util
import json
from pathlib import Path
import struct
import zlib

import pytest

ROOT = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location("lua_callshapes", ROOT / "tools/lua_callshapes.py")
shapes = importlib.util.module_from_spec(spec)
spec.loader.exec_module(shapes)


def integer(value):
    return struct.pack("<i", value)


def string(text):
    data = text.encode("latin-1") + b"\0"
    return integer(len(data)) + data


def constant(value):
    if value is None:
        return b"\0"
    if isinstance(value, bool):
        return b"\1" + bytes([value])
    return b"\4" + string(value) if isinstance(value, str) else b"\3" + struct.pack("<f", value)


def op(name, a=0, b=0, c=0, bx=None):
    """One instruction. A constant operand is 256 + its index."""
    return shapes.OPS.index(name) | a << 6 | (c << 14 | b << 23 if bx is None else bx << 14)


def function(code, constants=(), protos=(), parameters=()):
    return b"".join([
        string("@test.lua"), integer(0), integer(0), bytes([0, len(parameters), 0, 10]),
        integer(len(code)), *(struct.pack("<I", instruction) for instruction in code),
        integer(len(constants)), *map(constant, constants),
        integer(len(protos)), *protos,
        integer(len(code)), integer(1) * len(code),
        integer(len(parameters)), *(string(name) + integer(0) + integer(1) for name in parameters),
        integer(1), string("an upvalue")])


def script(*arguments, **more):
    return b"\x1bLuaQ" + bytes(7) + function(*arguments, **more)


def analyse(data):
    analysis = shapes.Analysis()
    assert analysis.add(data, "test.lua")
    return analysis


def seen(analysis, name):
    """How often a function is called, with how many arguments, and with which ones."""
    call = analysis.calls[name]
    return call["n"], dict(call["argc"]), call["lits"]


def bank(name, data):
    """A script bank with one file."""
    packed = zlib.compress(data)
    title = name.encode() + b"\0"
    toc = struct.pack(">II", 1, len(title)) + title
    toc += struct.pack(">III", 0, len(data), len(packed)) + b"\0\0\0\1" + struct.pack(">I", len(data))
    table = zlib.compress(toc)
    return struct.pack(">IIBII", 0x8000, 3, 1, len(table), len(toc)).ljust(17) + table.ljust(0x8000 - 17, b"\0") + packed


def describe_kdesc():
    @pytest.mark.parametrize("key", [
        "GUI_BED_COST",
        "TEXT_QUEST_QC010_GOLD_10",
        "RoundTimer",
        "Intro.bik",
        "Art\\GUI\\WorldMap\\Bowerstone\\firstXX.tex",
        "Debug.",
        "-1",
        "",
    ])
    def test_should_print_keys_ids_and_paths(key):
        assert shapes.kdesc(("str", key)) == '"%s"' % key

    @pytest.mark.parametrize("text", [
        "Find the key.",
        "Hello there",
        " ",
        "Wait...",
        "Ready?",
        "It's done",
        "Ünïcode",
        "x" * 65,
    ])
    def test_should_hide_anything_that_reads_like_text(text):
        assert shapes.kdesc(("str", text)) == shapes.REDACTED

    def test_should_print_numbers_bools_and_nil():
        assert shapes.kdesc(("num", 3.0)) == "3"
        assert shapes.kdesc(("num", 0.75)) == "0.75"
        assert shapes.kdesc(("bool", True)) == "true"
        assert shapes.kdesc(("nil", None)) == "nil"


def describe_write_md():
    def test_should_explain_the_hidden_strings(tmp_path):
        out = tmp_path / "shapes.md"

        shapes.write_md(shapes.Analysis(), out, ["`gamescripts.bnk`"])

        assert '`"…"` a string' in out.read_text(encoding="utf-8")

    def test_should_never_write_a_hidden_string(tmp_path):
        analysis = shapes.Analysis()
        call = analysis.calls["GUI.DisplayInfoBox"]
        call["n"] = 1
        call["argc"]["1"] = 1
        call["lits"].add(shapes.kdesc(("str", "A line of on-screen text")))
        out = tmp_path / "shapes.md"

        shapes.write_md(analysis, out, ["`gamescripts.bnk`"])

        text = out.read_text(encoding="utf-8")
        assert "on-screen text" not in text
        assert '`("…")`' in text


def describe_analysis():
    def test_should_count_the_arguments_of_a_call_and_print_their_values():
        analysis = analyse(script(
            [op("GETGLOBAL", 0, bx=0), op("GETTABLE", 0, 0, 256 + 1), op("LOADK", 1, bx=2), op("LOADBOOL", 2, 1),
             op("LOADNIL", 3, 3), op("CALL", 0, 4, 1)],
            ["Debug", "SetHeroLevel", 5.0]))
        assert seen(analysis, "Debug.SetHeroLevel") == (1, {"3": 1}, {"5, true, nil"})

    def test_should_not_count_self_as_an_argument_of_a_method():
        analysis = analyse(script(
            [op("GETGLOBAL", 0, bx=0), op("SELF", 0, 0, 256 + 1), op("LOADK", 2, bx=2), op("CALL", 0, 3, 1)],
            ["Hero", "GiveGold", 10.0]))
        assert seen(analysis, ":GiveGold") == (1, {"1": 1}, {"10"})

    def test_should_name_the_call_a_value_came_from():
        analysis = analyse(script(
            [op("GETGLOBAL", 0, bx=0), op("GETGLOBAL", 1, bx=1), op("CALL", 1, 1, 2), op("CALL", 0, 2, 1)],
            ["Follow", "GetHero"]))
        assert seen(analysis, "Follow") == (1, {"1": 1}, {"ret:GetHero"})

    def test_should_mark_a_call_with_an_open_argument_list():
        analysis = analyse(script([op("GETGLOBAL", 0, bx=0), op("CALL", 0, 0, 1)], ["Print"]))
        assert seen(analysis, "Print") == (1, {"var": 1}, set())

    def test_should_follow_copies_and_mark_what_it_cannot_name():
        analysis = analyse(script(
            [op("GETGLOBAL", 5, bx=0), op("MOVE", 0, 5), op("ADD", 1, 2, 3), op("NEWTABLE", 2), op("GETUPVAL", 3),
             op("FORPREP", 6), op("MOVE", 4, 7), op("TAILCALL", 0, 5, 0)],
            ["Set"]))
        assert seen(analysis, "Set") == (1, {"4": 1}, {"expr, {}, upvalue, loopvar"})

    def test_should_read_the_parameter_names_of_defined_functions():
        inner = function([], parameters=["level", "quiet"])
        analysis = analyse(script(
            [op("GETGLOBAL", 0, bx=0), op("CLOSURE", 1, bx=0), op("SETTABLE", 0, 256 + 1, 1), op("SETGLOBAL", 1, bx=2)],
            ["Debug", "SetHeroLevel", "SetLevel"], protos=[inner]))
        assert analysis.defs == {"Debug.SetHeroLevel": (["level", "quiet"], "test.lua"),
                                 "SetLevel": (["level", "quiet"], "test.lua")}

    def test_should_look_inside_nested_functions():
        inner = function([op("GETGLOBAL", 0, bx=0), op("CALL", 0, 1, 1)], ["Save"])
        assert seen(analyse(script([], protos=[inner])), "Save") == (1, {"0": 1}, set())

    def test_should_hide_text_passed_to_a_call():
        analysis = analyse(script(
            [op("GETGLOBAL", 0, bx=0), op("LOADK", 1, bx=1), op("CALL", 0, 2, 1)], ["Show", "A line of text"]))
        assert seen(analysis, "Show") == (1, {"1": 1}, {shapes.REDACTED})

    def test_should_hide_text_used_as_a_table_key():
        analysis = analyse(script(
            [op("GETGLOBAL", 0, bx=0), op("GETGLOBAL", 1, bx=1), op("GETTABLE", 1, 1, 256 + 2), op("CALL", 0, 2, 1)],
            ["Show", "Lines", "A line of text"]))
        assert seen(analysis, "Show") == (1, {"1": 1}, {"Lines.…"})

    def test_should_keep_a_function_name_longer_than_a_key():
        name = "Set" + "Metres" * 12
        analysis = analyse(script(
            [op("GETGLOBAL", 0, bx=0), op("GETTABLE", 0, 0, 256 + 1), op("CALL", 0, 1, 1)], ["Debug", name]))
        assert seen(analysis, "Debug." + name) == (1, {"0": 1}, set())

    def test_should_skip_a_file_that_is_not_bytecode():
        assert not shapes.Analysis().add(b"print('hello')", "test.lua")


def describe_main():
    def test_should_read_a_bank_and_loose_scripts(tmp_path, monkeypatch, capsys):
        call = script([op("GETGLOBAL", 0, bx=0), op("GETTABLE", 0, 0, 256 + 1), op("CALL", 0, 1, 1)], ["Debug", "Reset"])
        (tmp_path / "gamescripts.bnk").write_bytes(bank("scripts\\a.lua", call))
        loose = tmp_path / "Startup"
        loose.mkdir()
        (loose / "b.lua").write_bytes(call)
        (loose / "notes.txt").write_bytes(b"")
        out, data = tmp_path / "shapes.md", tmp_path / "shapes.json"
        monkeypatch.setattr("sys.argv", ["lua_callshapes.py", str(tmp_path), str(out), "--json", str(data),
                                         "--loose", str(loose)])

        shapes.main()

        printed = capsys.readouterr()
        assert printed.out.startswith("2 scripts, 1 called functions")
        assert "guiscripts.bnk" in printed.err  # the bank that isn't there
        assert "| `Debug.Reset` | 2 | 0 args: 2 |  |" in out.read_text(encoding="utf-8")
        assert json.loads(data.read_text())["Debug.Reset"] == {"n": 2, "argc": {"0": 2}, "lits": []}
