"""tools/locale_coverage.py, which reports translation coverage for locales.txt."""
import importlib.util
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location("locale_coverage", ROOT / "tools/locale_coverage.py")
coverage = importlib.util.module_from_spec(spec)
spec.loader.exec_module(coverage)


def write_locales(tmp_path, text):
    path = tmp_path / "locales.txt"
    path.write_text(text, encoding="utf-8")
    return path


def describe_parse_suffix():
    def test_should_read_credit_and_human_flag():
        assert coverage.parse_suffix("credit: Alice, human=false") == ("Alice", False)

    def test_should_treat_machine_as_not_human():
        assert coverage.parse_suffix("machine") == (None, False)


def describe_parse():
    def test_should_read_translations_and_locale_catalogues(tmp_path):
        path = write_locales(tmp_path, """
[game-locales]
  pt-br
[display-names]
  pt-br = Português (Brasil)
[Launcher_SaveSettings]
  en = Save settings
  pt-br = Salvar configurações (credit: Alice, human)
""")

        entries, known, problems, display_names = coverage.parse(path)

        assert known == ["pt-br"]
        assert display_names == {"pt-br": "Português (Brasil)"}
        assert problems == []
        assert entries["Launcher_SaveSettings"]["en"]["text"] == "Save settings"
        assert entries["Launcher_SaveSettings"]["pt-br"] == {
            "text": "Salvar configurações",
            "credit": "Alice",
            "human": True,
        }

    def test_should_default_english_credit_and_human_status(tmp_path):
        path = write_locales(tmp_path, """
[Game_QuitMenuItem]
  en = Quit
""")

        entries, _, _, _ = coverage.parse(path)

        assert entries["Game_QuitMenuItem"]["en"] == {
            "text": "Quit",
            "credit": "Fable 2 Recompiled",
            "human": True,
        }

    def test_should_report_unknown_sections_and_bad_lines(tmp_path):
        path = write_locales(tmp_path, """
[not-a-key]
  en = Outside a valid key
[Launcher_SaveSettings]
  this is not a locale line
""")

        _, _, problems, _ = coverage.parse(path)

        assert ("unknown section", "not-a-key") in problems
        assert any(reason == "bad line" for reason, _ in problems)

    def test_should_leave_unrecognized_parenthetical_suffix_in_the_text(tmp_path):
        path = write_locales(tmp_path, """
[Game_QuitMenuItem]
  en = Quit now (reviewed)
""")

        entries, _, problems, _ = coverage.parse(path)

        assert entries["Game_QuitMenuItem"]["en"]["text"] == "Quit now (reviewed)"
        assert problems == []
