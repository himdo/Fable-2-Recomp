"""Check the autumn cemetery fix (docs/fix/autumn_cemetery/).

After the Spire, the gameflow script asks Layers.ActivateScenario for level BWSCemetery and
scenario CH3_Cemetery, but data/scenarios.list spells them BWSCemetary and CH3_Cemetary, so
the cemetery's autumn version never loads. src/lua/autumn_cemetery.lua wraps the call to fix
the names and catches up saves already past that point. The host runs it after every save
load, when [patches] fix_autumn_cemetery is on.

These tests read the sources: the script can only run inside the game.
"""
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[2]
SCRIPT = ROOT / "src/lua/autumn_cemetery.lua"
CONSOLE = ROOT / "src/core/fable2_console.h"
CONFIG_H = ROOT / "src/core/fable2_config.h"


def lua_string(name):
    m = re.search(r'^local\s+' + name + r'\s*=\s*"([^"]*)"', SCRIPT.read_text(encoding="utf-8"), re.M)
    assert m, f"{name} not found in {SCRIPT.name}"
    return m.group(1)


def service_world_thread_body():
    text = CONSOLE.read_text(encoding="utf-8")
    start = text.index("inline void service_world_thread(")
    end = text.index("\n}\n", start)
    return text[start:end]


def describe_the_script():
    def test_should_correct_the_misspelled_pair_to_the_level_list_names():
        # The misspelled pair (lower case, as the wrapper compares) and the names the level
        # list uses. Each correct name differs from its misspelling only in e -> a.
        assert lua_string("BAD_LEVEL") == "bwscemetery"
        assert lua_string("BAD_SCENARIO") == "ch3_cemetery"
        assert lua_string("LEVEL") == "BWSCemetary"
        assert lua_string("SCENARIO") == "CH3_Cemetary"

    def test_should_use_bowerlake_as_the_sign_that_the_spire_step_ran():
        # The same gameflow step switches Bowerlake to chapter3 just before the cemetery.
        assert lua_string("MARKER_LEVEL") == "Bowerlake"
        assert lua_string("MARKER_SCENARIO") == "chapter3"

    def test_should_report_with_the_log_tag_the_docs_name():
        assert "[autumn-cemetery]" in SCRIPT.read_text(encoding="utf-8")


def describe_the_host():
    def test_should_run_it_after_each_load_only_when_the_switch_is_on():
        body = service_world_thread_body()
        m = re.search(r"if\s*\(\s*fable2::config::Get\(\)\.fix_autumn_cemetery\s*\)\s*"
                      r'run_world_script\(\s*ctx\s*,\s*base\s*,\s*"scripts/recomp/autumn_cemetery\.lua"\s*\)',
                      body)
        assert m, "service_world_thread must run autumn_cemetery.lua, gated on fix_autumn_cemetery"
        load_block = body.index("s.pump_install_wanted.store(true);")
        block_end = body.index("}", load_block)
        assert load_block < m.start() < block_end, "autumn_cemetery.lua must run in the after-load block"

    def test_should_default_the_switch_to_on():
        assert re.search(r"bool\s+fix_autumn_cemetery\s*=\s*true\s*;", CONFIG_H.read_text(encoding="utf-8"))
