"""tools/locale_coverage.py, which reports what locales.txt still misses, on small made-up files."""
import importlib.util
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location("locale_coverage", ROOT / "tools/locale_coverage.py")
tool = importlib.util.module_from_spec(spec)
spec.loader.exec_module(tool)


@pytest.fixture
def locales(tmp_path):
    def write(text):
        path = tmp_path / "locales.txt"
        path.write_text(text, encoding="utf-8")
        return path

    return write


@pytest.fixture
def report(locales, monkeypatch, capsys):
    """Runs the tool on a file with this text: its exit code and what it printed."""
    def run(text):
        monkeypatch.setattr(tool.sys, "argv", ["locale_coverage.py", str(locales(text))])
        code = tool.main()
        return code, capsys.readouterr().out

    return run


def keys(count, extra=""):
    return "".join(f"[Game_Key{i:03}]\n  en = Text\n{extra}" for i in range(count))


def describe_parse_suffix():
    @pytest.mark.parametrize("meta, expected", [
        ("credit: Jane, human", ("Jane", True)),
        ("credit = Jane", ("Jane", None)),
        ("human: false", (None, False)),
        ("machine", (None, False)),
        ("credit: Jane, machine", ("Jane", False)),
        ("credit:", (None, None)),
        ("human: maybe", (None, None)),
        ("an aside", (None, None)),
    ])
    def test_should_read_the_maker_and_the_human_flag(meta, expected):
        assert tool.parse_suffix(meta) == expected


def describe_parse():
    def test_should_split_a_translation_from_its_credit(locales):
        entries, _, problems, _ = tool.parse(locales("[Game_Quit]\n  de-de = Beenden (credit: Jane, machine)\n"))
        assert entries == {"Game_Quit": {"de-de": {"text": "Beenden", "credit": "Jane", "human": False}}}
        assert problems == []

    def test_should_read_a_credit_with_parentheses_of_its_own(locales):
        entries, *_ = tool.parse(locales("[Game_Quit]\n  de-de = Beenden (credit: Jane (github), human)\n"))
        assert entries["Game_Quit"]["de-de"] == {"text": "Beenden", "credit": "Jane (github)", "human": True}

    def test_should_keep_parentheses_that_belong_to_the_text(locales):
        entries, *_ = tool.parse(locales("[Game_Quit]\n  en = Quit (to desktop)\n"))
        assert entries["Game_Quit"]["en"]["text"] == "Quit (to desktop)"

    def test_should_credit_plain_english_to_the_project(locales):
        entries, *_ = tool.parse(locales("[Game_Quit]\n  en = Quit\n"))
        assert entries["Game_Quit"]["en"] == {"text": "Quit", "credit": "Fable 2 Recompiled", "human": True}

    def test_should_skip_comments_and_empty_values(locales):
        entries, _, problems, _ = tool.parse(locales("# a\n; b\n[Game_Quit]\n  en = Quit\n  de-de =\n"))
        assert list(entries["Game_Quit"]) == ["en"]
        assert problems == []

    def test_should_read_the_catalogue_and_the_display_names(locales):
        _, known, problems, names = tool.parse(locales(
            "[game-locales]\n  de-de\n  de-de\n  FR-FR\n[display-names]\n  de-de = Deutsch\n  de-de = Again\n"))
        assert known == ["de-de", "fr-fr"]
        assert names == {"de-de": "Deutsch"}
        assert problems == []

    @pytest.mark.parametrize("text, problem", [
        ("[Menu_Quit]\n", ("unknown section", "Menu_Quit")),
        ("en = Quit\n", ("outside a section", "en = Quit")),
        ("[Game_Quit]\nQuit\n", ("bad line", "Quit")),
        ("[Game_Quit]\n-de = Beenden\n", ("bad locale", "-de")),
        ("[game-locales]\nde_de\n", ("bad game locale", "de_de")),
        ("[display-names]\nDeutsch\n", ("bad line", "Deutsch")),
        ("[display-names]\nde-de =\n", ("bad display name", "de-de =")),
    ])
    def test_should_report_a_malformed_line(locales, text, problem):
        assert tool.parse(locales(text))[2] == [problem]


def describe_main():
    def test_should_pass_when_every_key_has_english(report):
        code, out = report("[Game_Quit]\n  en = Quit\n  de-de = Beenden (credit: Jane, machine)\n")
        assert code == 0
        assert "en: complete (1 translated)" in out
        assert "makers: Jane" in out
        assert "machine-translated: Game_Quit" in out

    def test_should_fail_when_a_key_has_no_english(report):
        code, out = report("[Game_Quit]\n  de-de = Beenden\n")
        assert code == 1
        assert out.endswith("Keys missing English (required fallback):\n  - Game_Quit\n")

    def test_should_show_the_malformed_lines(report):
        code, out = report("[Menu_Quit]\n")
        assert code == 0
        assert "unknown section: Menu_Quit" in out

    def test_should_show_the_catalogue_and_the_display_names(report):
        _, out = report("[game-locales]\nde-de\nfr-fr\n[display-names]\nde-de = Deutsch\n"
                        "[Game_Quit]\nen = Quit\nde-de = Beenden\n")
        assert "game-locales: 2 known — present in file: de-de\n" in out
        assert "display-names: 1 — de-de=Deutsch" in out

    def test_should_list_every_missing_key_up_to_sixty(report):
        _, out = report(keys(60) + "[Game_Last]\n  en = Text\n  de-de = Text\n")
        assert out.count("      - Game_Key") == 60
        assert "more" not in out

    def test_should_list_sixty_missing_keys_and_count_the_rest(report):
        _, out = report(keys(65) + "[Game_Last]\n  en = Text\n  de-de = Text\n")
        assert out.count("      - Game_Key") == 60
        assert "      ... and 5 more\n" in out

    def test_should_find_nothing_wrong_with_the_real_file(monkeypatch, capsys):
        monkeypatch.setattr(tool.sys, "argv", ["locale_coverage.py", str(ROOT / "locales.txt")])
        assert tool.main() == 0
        assert "Problem lines" not in capsys.readouterr().out
