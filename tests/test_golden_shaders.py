"""tests/test_golden_shaders.py — the golden shader recording tool.

Builds synthetic SDK storage streams (the append-only .xsh / .xpso formats the
game's cache holds) and checks that capture, merge and check keep the golden
recording correct: record-level dedup, stamp handling and the version-mismatch
guard.
"""
import importlib.util
import json
from pathlib import Path
import struct

import pytest

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("golden_shaders", ROOT / "tools/golden_shaders.py")
golden_shaders = importlib.util.module_from_spec(spec)
spec.loader.exec_module(golden_shaders)

XSH_VERSION = 0x20201219
XPSO_VERSION = 0x20260228
VK_FBO_API = 0
D3D12_RTV_API = 0x54525844


def xsh_bytes(records):
    """A .xsh stream: 'XESH' header, then (hash, flags, dwords) records."""
    out = struct.pack("<II", 0x48534558, XSH_VERSION)
    for ucode_hash, dwords, shader_type in records:
        out += struct.pack("<QI", ucode_hash, len(dwords) // 4 | (shader_type << 31))
        out += dwords
    return out


def xpso_bytes(api, records, stride):
    """An .xpso stream: 'XEPS' header, then (description_hash, description) records."""
    out = struct.pack("<III", 0x53504558, api, XPSO_VERSION)
    for description_hash, description in records:
        assert len(description) == stride - 8
        out += struct.pack("<Q", description_hash) + description
    return out


def description(size):
    return bytes(range(size % 251)) * ((size // 251) + 1)


@pytest.fixture
def cache(tmp_path):
    """A build cache root: the xex marker plus one storage stream per backend."""
    cache_dir = tmp_path / "cache"
    shareable = cache_dir / "shaders" / "shareable"
    shareable.mkdir(parents=True)
    (cache_dir / "default.xex.sha256").write_text(
        "hash=" + "ab" * 32 + "\nsource_path=X\nsize=1\nmtime=2\n", encoding="utf8")
    (shareable / "4D5307F1.xsh").write_bytes(xsh_bytes([
        (1, b"\x00" * 8, 1),
        (2, b"\x11" * 4, 0),
    ]))
    (shareable / "4D5307F1.fbo.vk.xpso").write_bytes(xpso_bytes(
        VK_FBO_API, [(10, description(60)), (11, description(52) + b"\x01" * 8)], 68))
    (shareable / "4D5307F1.rtv.d3d12.xpso").write_bytes(xpso_bytes(
        D3D12_RTV_API, [(20, description(64))], 72))
    # Not storage: the tool must leave it alone.
    (shareable / "warm_vulkan").write_text("noise", encoding="utf8")
    return cache_dir


def test_capture_writes_the_golden_recording(cache, tmp_path):
    golden_dir = tmp_path / "golden" / "shaders"
    golden_shaders.cmd_capture(
        type("Args", (), {"cache_dir": str(cache), "golden": str(golden_dir)})())

    assert sorted(p.name for p in golden_dir.iterdir()) == [
        "4D5307F1.fbo.vk.xpso", "4D5307F1.rtv.d3d12.xpso", "4D5307F1.xsh"]
    manifest = json.loads((golden_dir.parent / "golden.json").read_text(encoding="utf8"))
    assert manifest["format"] == 1
    assert manifest["xex_sha256"] == ["ab" * 32]
    assert manifest["files"]["4D5307F1.xsh"] == {"kind": "shaders", "records": 2}
    assert manifest["files"]["4D5307F1.fbo.vk.xpso"] == {"kind": "pipelines", "records": 2}
    assert manifest["files"]["4D5307F1.rtv.d3d12.xpso"] == {"kind": "pipelines", "records": 1}
    # The bytes round-trip: golden holds exactly what the cache held.
    assert (golden_dir / "4D5307F1.xsh").read_bytes() == \
        (cache / "shaders/shareable/4D5307F1.xsh").read_bytes()


def test_merge_adds_only_the_records_golden_does_not_have(cache, tmp_path):
    golden_dir = tmp_path / "golden" / "shaders"
    args = type("Args", (), {"cache_dir": str(cache), "golden": str(golden_dir)})
    golden_shaders.cmd_capture(args)

    # The player's cache: both golden vk records, plus one new shader and one
    # new vk pipeline (a straggler a golden run missed).
    shareable = cache / "shaders" / "shareable"
    (shareable / "4D5307F1.xsh").write_bytes(xsh_bytes([
        (1, b"\x00" * 8, 1),          # already golden
        (2, b"\x11" * 4, 0),          # already golden
        (3, b"\x22" * 12, 1),         # new
    ]))
    (shareable / "4D5307F1.fbo.vk.xpso").write_bytes(xpso_bytes(
        VK_FBO_API,
        [(10, description(60)), (11, description(52) + b"\x01" * 8), (12, description(60))],
        68))
    golden_shaders.cmd_merge(args)

    stream = golden_shaders.Stream(golden_dir / "4D5307F1.xsh")
    assert [key for key, _ in stream.records] == [1, 2, 3]
    stream = golden_shaders.Stream(golden_dir / "4D5307F1.fbo.vk.xpso")
    assert [key for key, _ in stream.records] == [10, 11, 12]
    manifest = json.loads((golden_dir.parent / "golden.json").read_text(encoding="utf8"))
    assert manifest["files"]["4D5307F1.xsh"]["records"] == 3
    assert manifest["files"]["4D5307F1.fbo.vk.xpso"]["records"] == 3
    # Merging the same cache again changes nothing.
    golden_shaders.cmd_merge(args)
    stream = golden_shaders.Stream(golden_dir / "4D5307F1.xsh")
    assert [key for key, _ in stream.records] == [1, 2, 3]


def test_a_merge_with_nothing_new_leaves_golden_untouched(cache, tmp_path, capsys):
    golden_dir = tmp_path / "golden" / "shaders"
    args = type("Args", (), {"cache_dir": str(cache), "golden": str(golden_dir)})
    golden_shaders.cmd_capture(args)
    before = {p: p.read_bytes() for p in golden_dir.parent.rglob("*") if p.is_file()}

    # The same cache again: every record is already golden, nothing changes.
    golden_shaders.cmd_merge(args)
    out = capsys.readouterr().out
    assert "nothing new" in out
    after = {p: p.read_bytes() for p in golden_dir.parent.rglob("*") if p.is_file()}
    assert after == before


def test_merge_adds_a_file_golden_does_not_have(cache, tmp_path):
    golden_dir = tmp_path / "golden" / "shaders"
    args = type("Args", (), {"cache_dir": str(cache), "golden": str(golden_dir)})
    golden_shaders.cmd_capture(args)

    # The player ran Vulkan with fragment-shader interlock: a second vk stream
    # the golden recording does not have.
    shareable = cache / "shaders" / "shareable"
    (shareable / "4D5307F1.fsi.vk.xpso").write_bytes(
        xpso_bytes(1, [(30, description(60))], 68))
    golden_shaders.cmd_merge(args)
    assert golden_shaders.Stream(golden_dir / "4D5307F1.fsi.vk.xpso").records[0][0] == 30


def test_merge_skips_a_version_mismatch(cache, tmp_path, capsys):
    golden_dir = tmp_path / "golden" / "shaders"
    args = type("Args", (), {"cache_dir": str(cache), "golden": str(golden_dir)})
    golden_shaders.cmd_capture(args)

    # An SDK change rewrote the streams with a different header.
    path = cache / "shaders/shareable/4D5307F1.xsh"
    path.write_bytes(xsh_bytes([(9, b"\x00" * 8, 1)]).replace(
        struct.pack("<I", XSH_VERSION), struct.pack("<I", XSH_VERSION + 1)))
    golden_shaders.cmd_merge(args)
    assert "header mismatch" in capsys.readouterr().out
    stream = golden_shaders.Stream(golden_dir / "4D5307F1.xsh")
    assert [key for key, _ in stream.records] == [1, 2]  # golden untouched


def test_merge_stamps_a_second_xex(cache, tmp_path):
    golden_dir = tmp_path / "golden" / "shaders"
    args = type("Args", (), {"cache_dir": str(cache), "golden": str(golden_dir)})
    golden_shaders.cmd_capture(args)
    marker = cache / "default.xex.sha256"
    marker.write_text("hash=" + "cd" * 32 + "\n", encoding="utf8")
    golden_shaders.cmd_merge(args)
    manifest = json.loads((golden_dir.parent / "golden.json").read_text(encoding="utf8"))
    assert manifest["xex_sha256"] == ["ab" * 32, "cd" * 32]


def bank_bytes(names, records=30, version=3, debug=0):
    """A minimal ShaderBankFile v3: header plus NUL-terminated shader names.

    Each name carries the 6-byte trailer (``00 <type> 00 00 <u16 ref>``); a
    plain string gets a fresh reference per name, a ``(name, ref)`` tuple lets
    two variants share one ucode reference.
    """
    out = b"ShaderBankFile" + struct.pack(">I", version) + bytes([debug]) \
        + struct.pack(">I", records)
    for i, name in enumerate(names):
        if isinstance(name, tuple):
            name, ref = name
        else:
            ref = i * 4
        type_byte = 1 if name.startswith("PSHADER") else 2
        out += name.encode() + b"\x00" + bytes([type_byte]) + b"\x00\x00" \
            + struct.pack(">H", ref)
    return out


def test_bank_counts_the_named_variants(cache, tmp_path, capsys):
    bank = tmp_path / "Shaders.sbk"
    bank.write_bytes(bank_bytes([
        "PSHADER_STANDARDMATERIAL_BLT1_GLT1_MIST0",
        "PSHADER_STANDARDMATERIAL_BLT2_GLT1_MIST1",
        "VSHADER_TREEMATERIAL_BLT1_GLT1_MIST0",
        "PSHADER_CLOUDS",
    ]))
    golden_dir = tmp_path / "golden" / "shaders"
    golden_shaders.cmd_capture(
        type("Args", (), {"cache_dir": str(cache), "golden": str(golden_dir)})())

    golden_shaders.cmd_bank(type("Args", (), {"bank": str(bank), "list": False})())
    out = capsys.readouterr().out
    assert "4 named shader variants" in out
    assert "3 pixel (PSHADER), 1 vertex (VSHADER)" in out
    assert "STANDARD" in out and "TREE" in out and "(special)" in out
    # check folds the bank total in next to the recording.
    golden_shaders.cmd_check(type("Args", (),
                                  {"golden": str(golden_dir), "game_root": None,
                                   "bank": str(bank)})())
    assert "bank defines 4 named shader variants" in capsys.readouterr().out


def test_bank_lists_every_variant_when_asked(tmp_path, capsys):
    bank = tmp_path / "Shaders.sbk"
    bank.write_bytes(bank_bytes(["PSHADER_CLOUDS", "VSHADER_TREEMATERIAL_BLT1"]))
    golden_shaders.cmd_bank(type("Args", (), {"bank": str(bank), "list": True})())
    out = capsys.readouterr().out
    assert "PSHADER_CLOUDS" in out and "VSHADER_TREEMATERIAL_BLT1" in out


def test_bank_groups_variants_into_programs(tmp_path, capsys):
    bank = tmp_path / "Shaders.sbk"
    # Two variants share ucode reference 8 (program 2); the tree shader gets 12.
    bank.write_bytes(bank_bytes([
        ("PSHADER_STANDARDMATERIAL_BLT1_GLT1", 8),
        ("PSHADER_STANDARDMATERIAL_BLT2_GLT1", 8),
        ("VSHADER_TREEMATERIAL_BLT1", 12),
    ]))
    golden_shaders.cmd_bank(
        type("Args", (), {"bank": str(bank), "list": True, "missing": False})())
    out = capsys.readouterr().out
    assert "2 ucode references across 2 bank programs" in out
    assert "[  2] 2P/0V (2 variants):" in out
    assert "[  3] 0P/1V (1 variants):" in out


def test_bank_missing_reports_coverage(cache, tmp_path, capsys):
    bank = tmp_path / "Shaders.sbk"
    bank.write_bytes(bank_bytes(["PSHADER_CLOUDS", "VSHADER_TREEMATERIAL_BLT1"]))
    golden_dir = tmp_path / "golden" / "shaders"
    golden_shaders.cmd_capture(
        type("Args", (), {"cache_dir": str(cache), "golden": str(golden_dir)})())
    golden_shaders.cmd_bank(
        type("Args", (), {"bank": str(bank), "list": False, "missing": True,
                          "golden": str(golden_dir)})())
    out = capsys.readouterr().out
    assert "2 shader ucodes recorded" in out
    assert "2 of 2 ucode references recorded" in out


def test_bank_rejects_a_foreign_file(tmp_path):
    bank = tmp_path / "Shaders.sbk"
    bank.write_bytes(b"NotABank" + bytes(32))
    with pytest.raises(ValueError):
        golden_shaders.parse_bank(bank)
    bank.write_bytes(bank_bytes(["PSHADER_CLOUDS"], version=4))
    with pytest.raises(ValueError):
        golden_shaders.parse_bank(bank)


def test_check_reports_the_recording_and_the_stamp(cache, tmp_path, capsys):
    golden_dir = tmp_path / "golden" / "shaders"
    golden_shaders.cmd_capture(
        type("Args", (), {"cache_dir": str(cache), "golden": str(golden_dir)})())

    game_root = tmp_path / "game"
    game_root.mkdir()
    (game_root / "default.xex").write_bytes(bytes(64))
    import hashlib
    actual = hashlib.sha256((game_root / "default.xex").read_bytes()).hexdigest()

    golden_shaders.cmd_check(type("Args", (), {"golden": str(golden_dir), "game_root": str(game_root)})())
    out = capsys.readouterr().out
    assert "2 shaders" in out and "3 pipelines" in out
    assert "NOT stamped" in out  # the synthetic xex is not the captured one

    marker = golden_dir.parent / "golden.json"
    manifest = json.loads(marker.read_text(encoding="utf8"))
    manifest["xex_sha256"].append(actual)
    marker.write_text(json.dumps(manifest), encoding="utf8")
    golden_shaders.cmd_check(type("Args", (), {"golden": str(golden_dir), "game_root": str(game_root)})())
    out = capsys.readouterr().out
    assert f"{actual} (matches)" in out
