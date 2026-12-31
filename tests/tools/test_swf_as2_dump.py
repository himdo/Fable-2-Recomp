"""tools/swf_as2_dump.py, the ActionScript 2 disassembler, on small movies built here."""
import importlib.util
from pathlib import Path
import struct
import zlib

import pytest

ROOT = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location("swf_as2_dump", ROOT / "tools/swf_as2_dump.py")
tool = importlib.util.module_from_spec(spec)
spec.loader.exec_module(tool)

SHOW_FRAME, DO_ACTION, SPRITE, EXPORTS, INIT_ACTION = 1, 12, 39, 56, 59


def tag(code, body=b""):
    """A tag with the short header, or the long one from 63 bytes."""
    if len(body) < 63:
        return struct.pack("<H", code << 6 | len(body)) + body
    return struct.pack("<HI", code << 6 | 63, len(body)) + body


def swf(*tags):
    # An empty stage rectangle (one byte), the frame rate and the frame count.
    body = b"\0" + struct.pack("<HH", 30 << 8, 1) + b"".join(tags) + tag(0)
    return b"FWS\x08" + struct.pack("<I", 8 + len(body)) + body


def action(op, body=b""):
    return bytes([op]) + struct.pack("<H", len(body)) + body


def export(sprite, name):
    return tag(EXPORTS, struct.pack("<HH", 1, sprite) + name.encode() + b"\0")


@pytest.fixture
def dump(tmp_path, capsys):
    """Runs the tool on a movie and returns the lines it printed."""
    def run(data, *arguments):
        path = tmp_path / "game.swf"
        path.write_bytes(data)
        assert tool.main([str(path), *arguments]) == 0
        return capsys.readouterr().out.splitlines()

    return run


def describe_load_swf():
    def test_should_unpack_a_compressed_movie(tmp_path):
        plain = swf(tag(SHOW_FRAME))
        path = tmp_path / "game.swf"
        path.write_bytes(b"CWS" + plain[3:8] + zlib.compress(plain[8:]))
        assert tool.load_swf(path) == plain

    def test_should_refuse_another_file(tmp_path):
        path = tmp_path / "game.swf"
        path.write_bytes(b"ZWS\x0d")
        with pytest.raises(SystemExit, match="not a SWF"):
            tool.load_swf(path)


def describe_tags():
    def test_should_read_short_and_long_headers_and_stop_at_the_end_tag():
        data = tag(SHOW_FRAME) + tag(DO_ACTION, b"x" * 100) + tag(0) + tag(SHOW_FRAME)
        assert [(code, length, start) for code, _, length, start in tool.tags(data, 0, len(data))] == [
            (SHOW_FRAME, 0, 0), (DO_ACTION, 100, 2), (0, 0, 108)]


def describe_first_tag_offset():
    @pytest.mark.parametrize("bits, offset", [(0, 13), (15, 21)])
    def test_should_skip_the_stage_rectangle(bits, offset):
        assert tool.first_tag_offset(b"\0" * 8 + bytes([bits << 3])) == offset


def describe_push_values():
    @pytest.mark.parametrize("body, value", [
        (b"\0hi\0", "'hi'"),
        (b"\1" + struct.pack("<f", 1.5), "1.5f"),
        (b"\2", "null"),
        (b"\3", "undefined"),
        (b"\4\7", "r7"),
        (b"\5\1", "true"),
        (b"\5\0", "false"),
        (b"\6" + struct.pack("<d", 0.1)[4:] + struct.pack("<d", 0.1)[:4], "0.1"),
        (b"\7" + struct.pack("<i", -3), "-3"),
        (b"\x08\1", "'b'"),
        (b"\x09\0\0", "'a'"),
        (b"\x08\5", "pool[5]?"),
        (b"\x20", "?type32"),
    ])
    def test_should_read_each_kind_of_value(body, value):
        assert tool.push_values(body, ["a", "b"]) == [value]

    def test_should_read_several_values_in_order():
        assert tool.push_values(b"\2\4\1\0x\0", []) == ["null", "r1", "'x'"]


def describe_disassemble():
    def test_should_name_pushed_strings_from_the_constant_pool():
        code = action(0x88, struct.pack("<H", 2) + b"_root\0bet\0") + action(0x96, b"\x08\1") + b"\x1c\0"
        assert tool.disassemble(code) == [
            "    0: constantPool 2 entries", "   15: push 'bet'", "   20: getVariable", "   21: end"]

    @pytest.mark.parametrize("op, name", [(0x99, "jump"), (0x9D, "if")])
    def test_should_print_where_a_branch_goes(op, name):
        assert tool.disassemble(action(op, struct.pack("<h", -5))) == [f"    0: {name} -5 -> 0"]

    def test_should_print_the_registers_of_a_functions_parameters():
        body = b"deal\0" + struct.pack("<HBH", 2, 4, 0x2A) + b"\3card\0" + b"\0seat\0" + struct.pack("<H", 0)
        assert tool.disassemble(action(0x8E, body)) == ["    0: defineFunction2 deal(r3=card, seat) regs=4 flags=0x002A"]

    def test_should_print_a_function_without_a_name():
        body = b"\0" + struct.pack("<H", 1) + b"card\0" + struct.pack("<H", 0)
        assert tool.disassemble(action(0x9B, body)) == ["    0: defineFunction <anon>(card)"]

    def test_should_print_registers_labels_and_unknown_operations():
        code = action(0x87, b"\2") + action(0x8C, b"win\0") + b"\x70"
        assert tool.disassemble(code) == ["    0: storeRegister r2", "    4: goToLabel 'win'", "   11: op_70"]


def describe_main():
    movie = swf(tag(DO_ACTION, b"\7\0"), tag(SPRITE, struct.pack("<HH", 5, 12)), export(5, "__Packages.Fade"),
                tag(INIT_ACTION, struct.pack("<H", 5) + b"\6\0"), tag(INIT_ACTION, struct.pack("<H", 9) + b"\7\0"))

    def test_should_name_each_class_after_its_export(dump):
        assert dump(movie) == [
            "===== DoAction (frame 1)", "    0: stop", "    1: end",
            "===== DoInitAction __Packages.Fade", "    0: play", "    1: end",
            "===== DoInitAction sprite9", "    0: stop", "    1: end"]

    def test_should_print_only_the_classes_asked_for(dump):
        assert dump(movie, "--class", "Fade") == ["===== DoInitAction __Packages.Fade", "    0: play", "    1: end"]

    def test_should_list_the_tags(dump):
        lines = dump(movie, "--tags")
        assert lines[0] == "@0000000D DoAction len=2"
        assert lines[1] == "@00000011 DefineSprite len=4 id=5 frames=12 export='__Packages.Fade'"
        assert lines[-1].endswith(" End len=0")

    def test_should_write_to_a_file(dump, tmp_path):
        out = tmp_path / "listing.txt"
        assert dump(movie, "--class", "Fade", "--out", str(out)) == []
        assert out.read_text(encoding="utf-8").startswith("===== DoInitAction __Packages.Fade\n")
