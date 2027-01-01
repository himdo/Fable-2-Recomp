"""Check `recomplauncher.json`, the file RecompLauncher reads from a release.

RecompLauncher (https://recomplauncher.com, issue #244) installs this game as a
folder it moves, updates and uninstalls. Everything it does for the player comes
from that one file, which ships at the top of every release zip
(`tools/package_release.py`): what the player's copy is, the setup step that
copies the game's files out of it, the program Play starts, which settings the
game's page shows and where the saves are. Its rules:
https://recomplauncher.com/sdk (spec) and docs/recomplauncher.schema.json.

The schema is not fetched, and these tests stay offline, so they check the parts
a hand edit or a renamed program breaks:

- the file's own fields: `format`, `repo`, the `$schema` address;
- every program in `start` and `prepare` is a file the release really ships;
- every key a setting writes is one the game knows: a `section/key` in
  `config/fable2_config.toml`, or a key of the SDK's cvar config (the launcher's
  own managed list, the README's command line, or the SDK's cvar table when its
  submodule is checked out);
- every path (`saves`, `folders`, `config`, `prepare.done`) is under `{install}`
  or `{data}`, never outside them and never a `..`, which the Developer tab
  calls an error;
- every `actions` button opens a folder this file names;
- every `Launcher_*` string the setup step prints is in `locales.txt`.

Nothing here needs the game files, a GPU or .NET.
"""
from pathlib import Path
import importlib.util
import json
import re
import subprocess
import tomllib

import pytest

ROOT = Path(__file__).resolve().parents[1]
RECOMPJSON = ROOT / "recomplauncher.json"
SCHEMA_URL = "https://recomplauncher.com/schema/recomplauncher.json"

# The two files the settings write to, by the id recomplauncher.json gives them.
CONFIG_FILES = {"main": "config/fable2_config.toml", "graphics": "fable_2.toml"}
# A setting key of the form "section/key" names a table and a key inside it.
SECTION_KEY = re.compile(r"^[a-z0-9_]+/[a-z0-9_]+$")


def load_json(path):
    return json.loads(path.read_text(encoding="utf-8"))


def packaged_programs():
    """The program names a release ships, on every system (tools/package_release.py).
    recomplauncher.json lists a program per system and the launcher runs the one
    built for the player's PC, so both systems' names count as packaged.
    """
    spec = importlib.util.spec_from_file_location("package_release", ROOT / "tools/package_release.py")
    packager = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(packager)
    names = set(packager.WINDOWS.build_files) | set(packager.LINUX.build_files)
    return names | {Path(packager.WINDOWS.launcher).name, Path(packager.LINUX.launcher).name}


def staged_config():
    """The settings the game reads, as {section: {key: value}} (config/fable2_config.toml)."""
    return tomllib.loads((ROOT / "config/fable2_config.toml").read_text(encoding="utf-8"))


def recomp_config_keys():
    """{(section, key)} of every setting in that file."""
    return {(section, key) for section, table in staged_config().items() for key in table}


def sdk_cvar_keys():
    """The bare names the SDK still reads (its alias table), or None when its submodule isn't checked out."""
    source = ROOT / "thirdparty/rexglue-sdk/src"
    if not source.is_dir():
        return None
    # The table maps the bare names recomplauncher.json uses to the settings they are now.
    pattern = re.compile(r'\{"(\w+)", "[\w.]+"\}')
    return set(pattern.findall((source / "base/settings/aliases.cpp").read_text(encoding="utf-8")))


def launcher_managed_keys():
    """The keys the launcher writes to fable_2.toml (GraphicsSettings.ManagedKeys)."""
    text = (ROOT / "launcher/Fable2.Launcher/GraphicsSettings.cs").read_text(encoding="utf-8")
    managed = re.search(r"ManagedKeys\s*=\s*\[(.*?)\]", text, re.S)
    return set(re.findall(r'"([\w]+)"', managed.group(1)))


def readme_cvar_names():
    """The cvar names the README documents on the command line (--some_cvar)."""
    return set(re.findall(r"--(\w+)", (ROOT / "README.md").read_text(encoding="utf-8")))


def settings_keys(data):
    """(setting id, config id, key) for every key a setting reads or writes."""
    for setting in data.get("settings", []):
        config_id = setting.get("in", "main")
        for choice in setting.get("choices", []):
            for key in choice.get("set", {}):
                yield setting["id"], config_id, key
        for key in (setting.get("defaults") or {}):
            yield setting["id"], config_id, key
        slider = setting.get("slider")
        if slider:
            yield setting["id"], config_id, slider["key"]


def paths_of(data):
    """Every path the file gives the launcher, as (where, path)."""
    found = [("saves", path) for path in data.get("saves", [])]
    for name, places in (data.get("folders") or {}).items():
        found += [(f"folders.{name}", place["path"]) for place in places]
    for entry in data.get("config", []):
        found += [("config", place["path"]) for place in entry["file"]]
    found += [("prepare.done", path) for path in (data.get("prepare") or {}).get("done", [])]
    return found


def locale_keys_used_by_the_setup_step():
    """The locales.txt keys PrepareStep.cs prints, read straight out of its source."""
    text = (ROOT / "launcher/Fable2.Launcher/PrepareStep.cs").read_text(encoding="utf-8")
    return set(re.findall(r'Localization\.GetText\("((?:Launcher|Game)_[A-Za-z0-9_]+)"', text))


def describe_the_file_itself():
    @pytest.fixture
    def data():
        assert RECOMPJSON.is_file(), "RecompLauncher reads recomplauncher.json from the top of a release"
        return load_json(RECOMPJSON)

    def test_should_name_the_schema_and_the_repository(data):
        assert data["$schema"] == SCHEMA_URL
        assert data["repo"] == "himdo/Fable-2-Recomp"
        assert data["format"] == 1

    def test_should_be_tracked_by_git():
        # A release only carries a file that is in the repository.
        result = subprocess.run(["git", "-C", str(ROOT), "ls-files", "recomplauncher.json"],
                                capture_output=True, text=True, encoding="utf-8", check=True)

        assert [path for path in result.stdout.splitlines() if path] == ["recomplauncher.json"]

    def test_should_ask_for_one_copy_of_the_game(data):
        inputs = data["inputs"]
        games = [entry for entry in inputs if entry.get("role", "game") == "game"]

        assert len(games) == 1 and games[0]["id"] == "game"
        assert games[0]["check"], "the launcher checks the player's copy before it sets up"


def describe_what_it_starts():
    @pytest.fixture
    def data():
        return load_json(RECOMPJSON)

    def test_should_start_a_program_the_release_ships(data):
        shipped = packaged_programs()

        assert set(data["start"]["program"]) <= shipped

    def test_should_run_its_setup_step_on_a_program_the_release_ships(data):
        shipped = packaged_programs()

        assert set(data["prepare"]["program"]) <= shipped

    def test_should_pass_the_copy_as_one_argument(data):
        # RecompLauncher leaves a whole argument out when the player didn't pick
        # a file, so a flag and its file must share one argument (keeps_copy).
        arguments = data["prepare"]["args"]

        assert any(argument.startswith("--game={input:game}") for argument in arguments)
        assert not [argument for argument in arguments if argument == "--game"]

    def test_should_keep_the_setup_step_s_own_result(data):
        # done: when the game is set up again without the player's copy, the
        # launcher can tell that the step finished.
        assert data["prepare"]["done"], "keeps_copy needs done"


def describe_the_settings():
    @pytest.fixture
    def data():
        return load_json(RECOMPJSON)

    def test_should_write_only_keys_the_game_knows(data):
        config_keys = recomp_config_keys()
        managed = launcher_managed_keys() | readme_cvar_names()
        cvars = sdk_cvar_keys()
        unknown = []
        for setting_id, config_id, key in settings_keys(data):
            if SECTION_KEY.match(key):
                section, name = key.split("/")
                known = (section, name) in config_keys
            else:
                known = key in managed or (cvars is not None and key in cvars)
            if not known:
                unknown.append(f"{setting_id} ({CONFIG_FILES[config_id]}): {key}")

        assert unknown == []

    def test_should_let_one_of_its_choices_explain_the_default(data):
        # RecompLauncher's Developer tab warns "none of its choices match the
        # file" when the values on disk are not one of the row's choices, and
        # then shows the first one as if the player had picked it. The frame rate
        # row did exactly that: its choices turned guest_vblank_pacing off for
        # every cap but 30, while the game's own setting is pacing on with no
        # limit, which no choice explained.
        unmatched = []
        for setting in data["settings"]:
            choices = setting.get("choices") or []
            defaults = setting.get("defaults") or {}
            if not choices or not defaults:
                continue
            written = {key for choice in choices for key in (choice.get("set") or {})}
            mine = {key: value for key, value in defaults.items() if key in written}
            if not any({key: value for key, value in (choice.get("set") or {}).items()
                        if key in mine} == mine for choice in choices):
                unmatched.append(setting["id"])

        assert unmatched == []

    def test_should_point_every_setting_at_a_config_this_file_names(data):
        ids = {entry.get("id", "main") for entry in data["config"]}

        assert {config_id for _, config_id, _ in settings_keys(data)} <= ids

    def test_should_give_the_player_the_games_own_default_for_each_setting(data):
        # "Keys the file doesn't have yet are read from defaults", so a setting
        # with no default shows the wrong choice on a fresh install.
        staged = staged_config()
        missing = []
        for setting in data["settings"]:
            if setting.get("in", "main") != "main":
                continue
            for key, value in (setting.get("defaults") or {}).items():
                section, name = key.split("/")
                # The file's values are written as the launcher writes them: TOML
                # fragments in strings ("256", "\"direct\"", "true").
                if staged.get(section, {}).get(name) != tomllib.loads(f"value = {value}")["value"]:
                    missing.append(f"{setting['id']}: {key}")

        assert missing == []


def describe_where_it_writes():
    @pytest.fixture
    def data():
        return load_json(RECOMPJSON)

    def test_should_write_only_under_install_or_data(data):
        outside = [f"{where}: {path}" for where, path in paths_of(data)
                   if not path.startswith(("{install}", "{data}")) or ".." in path.split("/")]

        assert outside == []

    def test_should_open_only_the_folders_it_names(data):
        named = set(data.get("folders") or {})
        buttons = [button["open"] for button in data.get("actions", []) if "open" in button]

        assert set(buttons) <= named

    def test_should_say_where_the_saves_are(data):
        # Without it the launcher doesn't guess, and nothing is backed up.
        assert data["saves"]


def describe_the_setup_steps_strings():
    def test_should_have_a_locale_line_for_every_string_it_prints():
        file_keys = set(re.findall(r"^\[((?:Launcher|Game)_[A-Za-z0-9_]+)\]",
                                   (ROOT / "locales.txt").read_text(encoding="utf-8"), re.M))

        assert locale_keys_used_by_the_setup_step() <= file_keys
