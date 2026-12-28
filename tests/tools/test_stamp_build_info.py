import importlib.util
import json
from pathlib import Path
import re
import subprocess

import pytest

ROOT = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location("stamp_build_info", ROOT / "tools/stamp_build_info.py")
tool = importlib.util.module_from_spec(spec)
spec.loader.exec_module(tool)


def git(root, *arguments):
    subprocess.run(["git", "-C", str(root), "-c", "user.name=Test", "-c", "user.email=test@example.invalid",
                    "-c", "commit.gpgsign=false", *arguments], check=True, capture_output=True)


@pytest.fixture
def checkout(tmp_path):
    root = tmp_path / "checkout"
    root.mkdir()
    git(root, "init")
    (root / "code.cpp").write_text("one")
    git(root, "add", "code.cpp")
    git(root, "commit", "-m", "First")
    return root


class TestCommit:
    def test_names_the_commit_of_a_clean_checkout(self, checkout):
        assert re.fullmatch(r"[0-9a-f]{10,}", tool.commit(checkout))

    def test_marks_changes_that_are_not_committed(self, checkout):
        clean = tool.commit(checkout)
        (checkout / "code.cpp").write_text("two")
        assert tool.commit(checkout) == clean + "-dirty"

    def test_ignores_files_git_does_not_track(self, checkout):
        clean = tool.commit(checkout)
        (checkout / "notes.txt").write_text("mine")
        assert tool.commit(checkout) == clean

    def test_ignores_line_endings_the_build_rewrote(self, checkout):
        git(checkout, "config", "core.autocrlf", "true")
        (checkout / "made.toml").write_bytes(b"one\r\ntwo\r\n")
        git(checkout, "add", "made.toml")
        git(checkout, "commit", "-m", "Second")
        clean = tool.commit(checkout)
        (checkout / "made.toml").write_bytes(b"one\ntwo\n")
        assert tool.commit(checkout) == clean
        assert not clean.endswith("-dirty")

    def test_has_none_outside_a_checkout(self, checkout):
        inside = checkout / "unpacked-source"
        inside.mkdir()
        assert tool.commit(inside) is None

    def test_has_none_without_git(self, checkout, monkeypatch):
        def missing(*_, **__):
            raise FileNotFoundError("git")
        monkeypatch.setattr(tool.subprocess, "run", missing)
        assert tool.commit(checkout) is None


class TestStamp:
    @pytest.fixture
    def source(self, tmp_path):
        path = tmp_path / "configured.json"
        path.write_text('{"profiles": ["goty"]}')
        return path

    def test_adds_the_commit_and_keeps_the_rest(self, source, tmp_path):
        tool.stamp(source, tmp_path / "out.json", "abc1234567")
        assert json.loads((tmp_path / "out.json").read_text()) == {"profiles": ["goty"], "commit": "abc1234567"}

    def test_drops_the_commit_of_an_earlier_build(self, source, tmp_path):
        tool.stamp(source, tmp_path / "out.json", "abc1234567")
        tool.stamp(source, tmp_path / "out.json", None)
        assert json.loads((tmp_path / "out.json").read_text()) == {"profiles": ["goty"]}

    def test_leaves_the_configured_file_alone(self, source, tmp_path):
        tool.stamp(source, tmp_path / "out.json", "abc1234567")
        assert json.loads(source.read_text()) == {"profiles": ["goty"]}


def test_the_build_stamps_a_separate_copy():
    """The exe's folder is CMake's binary folder. If CMake configured the file right there, a
    reconfigure would put it back without its commit and nothing would stamp it again."""
    cmake = (ROOT / "CMakeLists.txt").read_text(encoding="utf8")
    configured = re.search(r"configure_file\(config/fable2_build\.json\.in (\S+)", cmake)[1]
    assert configured != "${CMAKE_CURRENT_BINARY_DIR}/fable2_build.json"
    assert re.search(r"tools/stamp_build_info\.py\"?\s+\"" + re.escape(configured) + r"\"\s+"
                     r"\"\$<TARGET_FILE_DIR:fable_2>/fable2_build\.json\"", cmake)
