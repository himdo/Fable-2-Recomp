import importlib.util
import json
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location("check_recomplauncher", ROOT / "tools/check_recomplauncher.py")
checker = importlib.util.module_from_spec(spec)
spec.loader.exec_module(checker)


@pytest.fixture
def manifest():
    return json.loads((ROOT / "recomplauncher.json").read_text(encoding="utf-8"))


def rows(manifest):
    return [row for row in manifest["settings"] if row.get("choices")]


def describe_the_choices():
    # --- Happy flow -------------------------------------------------------

    def test_should_cover_every_choice_of_every_row(manifest):
        # The runs are set by the row with the most choices, so each row's
        # choices rotate through them and none is left out.
        needed = max(len(checker.choices_of(row)) for row in rows(manifest))
        seen = {row["id"]: set() for row in rows(manifest)}
        for run in range(needed):
            for row_id, (choice, _) in checker.pick(manifest, run, quick=False).items():
                seen[row_id].add(choice["label"])

        assert all(seen[row["id"]] == {choice["label"] for choice in checker.choices_of(row)}
                   for row in rows(manifest))
        assert needed == 6

    def test_should_not_run_a_choice_the_build_cannot(manifest):
        # The Windows build draws with D3D12 only: asking a run for Vulkan makes
        # the game exit before its console comes up.
        renderer = next(row for row in rows(manifest) if row["id"] == "renderer")

        assert [choice["label"] for choice in checker.choices_of(renderer)] == ["D3D12"]
        assert checker.skipped(manifest) == [(renderer, renderer["choices"][1],
                                              "the Windows build draws with D3D12 only")]
        for run in range(len(checker.UNRUNNABLE) + 4):
            picked = checker.pick(manifest, run, quick=False)
            assert "xenos-vulkan" not in " ".join(str(value) for value in picked["renderer"][0]["set"].values())

    def test_should_take_the_first_choice_when_quick(manifest):
        picked = checker.pick(manifest, 3, quick=True)

        assert all(choice is row["choices"][0] for choice, row in picked.values())

    def test_should_group_the_choices_by_the_config_they_write(manifest):
        picked = checker.pick(manifest, 0, quick=False)

        files = checker.entries_for(picked)

        assert set(files) <= set(checker.config_ids(manifest))
        for config_id, entries in files.items():
            row_of = {row["id"]: row for row in manifest["settings"]}
            for key in entries:
                assert any(key in (choice.get("set") or {})
                           for row_id, (choice, _) in picked.items() if row_of[row_id].get("in", "main") == config_id)

    def test_should_read_the_value_the_way_the_file_holds_it():
        assert checker.parse_value("1280") == 1280
        assert checker.parse_value("true") is True
        assert checker.parse_value('"fxaa"') == "fxaa"
        assert checker.expected_text("true") == "true"
        assert checker.expected_text('"xenos"') == "xenos"
        assert checker.expected_text("30") == "30"


def describe_the_files_it_writes():
    def test_should_write_the_cvars_flat_and_the_own_config_by_section(tmp_path):
        # The SDK's file has no sections; the game's config does, and a settings
        # key names it as "Section/Key".
        target = tmp_path / "fable_2.toml"
        checker.write_config(target, {"window_width": "1280", "vsync": "false", "gpu_plugin": '"xenos"'})

        assert target.read_text(encoding="utf-8").splitlines() == [
            'window_width = 1280', 'vsync = false', 'gpu_plugin = "xenos"']

    def test_should_edit_the_file_it_finds_and_add_a_missing_section(tmp_path):
        target = tmp_path / "fable2_config.toml"
        target.write_text("[input]\nmouse_look = true\nmouse_look_scale = 256\n", encoding="utf-8")
        checker.write_config(target, {"input/mouse_look_scale": "512", "audio/output_channels": '"stereo"'})

        lines = target.read_text(encoding="utf-8").splitlines()

        assert "mouse_look = true" in lines          # a key this run does not touch
        assert "mouse_look_scale = 512" in lines     # the one it does
        assert "[audio]" in lines and 'output_channels = "stereo"' in lines

    def test_should_read_a_real_config_file(tmp_path):
        target = tmp_path / "fable2_config.toml"
        checker.write_config(target, {"patches/high_tick_rate": "true"})

        import tomllib
        assert tomllib.loads(target.read_text(encoding="utf-8"))["patches"]["high_tick_rate"] is True


def describe_what_reads_what():
    def test_should_name_the_cvar_behind_every_key_the_settings_write(manifest):
        written = {key for row in manifest["settings"] for choice in (row.get("choices") or [])
                   for key in (choice.get("set") or {})}

        assert all(checker.cvar_for(key) or key in checker.CONFIG_ONLY_KEYS for key in written)
        assert checker.cvar_for("window_width") == "window_width"
        assert checker.cvar_for("input/mouse_look_scale") == "mouse_look_scale"
        assert checker.cvar_for("audio/output_channels") == "audio_output_channels"
        assert checker.cvar_for("patches/high_tick_rate") is None

    def test_should_stop_on_a_key_nothing_reads():
        manifest = {"config": [{"id": "main"}, {"id": "graphics"}],
                    "settings": [{"id": "row", "choices": [{"label": "x", "set": {"nowhere/key": "1"}}]}]}

        problems = checker.check_file(manifest, [])

        assert problems == ["row: 'x' writes nowhere/key, which no run can report and nothing lists as config-only"]

    def test_should_stop_on_a_setting_with_no_choice_and_no_slider():
        manifest = {"config": [{"id": "main"}], "settings": [{"id": "row", "label": "x"}]}

        assert checker.check_file(manifest, []) == ["row: neither choices nor a slider"]

    def test_should_stop_on_a_setting_writing_an_unknown_config(manifest):
        manifest["settings"].append({"id": "row", "in": "nowhere", "choices": [{"label": "x", "set": {}}]})

        assert checker.check_file(manifest, []) == ["row: writes config 'nowhere', which the file does not define"]


def describe_which_launcher_it_runs():
    def test_should_use_the_launcher_it_is_given(tmp_path):
        launcher = tmp_path / "Fable2Launcher.exe"
        launcher.write_text("x", encoding="utf-8")

        found, stale = checker.find_launcher(launcher, tmp_path)

        assert found == launcher
        assert stale is False   # a file written now is newer than PrepareStep.cs

    def test_should_say_so_when_the_launcher_predates_the_setup_step(tmp_path):
        launcher = tmp_path / "Fable2Launcher.exe"
        launcher.write_text("x", encoding="utf-8")
        import os
        os.utime(launcher, (0, 0))

        assert checker.find_launcher(launcher, tmp_path)[1] is True

    def test_should_fall_back_to_a_launcher_that_is_not_there(tmp_path):
        missing = tmp_path / "nowhere" / "Fable2Launcher.exe"

        found, _ = checker.find_launcher(missing, tmp_path)

        assert found == missing
        assert not found.is_file()


def describe_the_game_answers():
    def test_should_report_a_value_the_game_read_differently():
        expected = {"frame_limit": ({"label": "30 FPS"}, {"id": "frame_rate"}, "frame_limit", "30")}

        problems = []
        checker.check_run("[cvar] frame_limit = 0  (default 0)\n", expected, problems, "run 1")

        assert problems == ["run 1: frame_rate '30 FPS' writes frame_limit = 30, the game reports '0'"]

    def test_should_report_an_unknown_cvar_as_its_own_problem():
        problems = []
        checker.check_run("[cvar] unknown cvar frame_limit (cvars frame_limit searches)\n", {}, problems, "run 1")

        assert problems == ["run 1: the game has no cvar 'frame_limit'"]

    def test_should_report_a_cvar_the_game_never_answered_for():
        problems = []
        checker.check_run("[cvar] vsync = true  (default true)\n",
                          {"vsync": ({"label": "On"}, {"id": "vsync"}, "vsync", "true"),
                           "frame_limit": ({"label": "60"}, {"id": "frame_rate"}, "frame_limit", "60")},
                          problems, "run 1")

        assert problems == ["run 1: the game did not answer for 'frame_limit'"]