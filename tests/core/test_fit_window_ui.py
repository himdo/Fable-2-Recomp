"""Check the menu layout cache in src/core/fable2_fit_window_ui.h ([perf] menu_layout_cache).

The header runs one Lua chunk (kScript) in every Gameface presentation. On a window that is
not 16:9 it moves the menus to the window's edges on every update. With the cache on, it
records the moves of one full pass and replays them, instead of searching the element tree
again on every update, and at 16:9 it stops after the first pass. With the cache off it must
behave exactly as before.

The host-side tests read the C++ source. The script tests run the real chunk in Lua 5.1
(lupa) on a small in-memory scene that stands in for Gameface's element API; they are
skipped when lupa is not installed. Ported from NSA88's PR #301.
"""
from pathlib import Path
import re

import pytest

from .test_world_thread_runscript import named

ROOT = Path(__file__).resolve().parents[2]
HEADER_PATH = "src/core/fable2_fit_window_ui.h"
HEADER = (ROOT / HEADER_PATH).read_text(encoding="utf-8")
SCRIPT = HEADER.split('kScript[] = R"lua(', 1)[1].split(')lua";', 1)[0]
CACHE_LINE = "[menu-layout-cache] "


def body(name):
    function, = named(name, HEADER_PATH)
    return function.body


def describe_the_host_side():
    def test_should_keep_the_forced_layout_log_while_the_cache_is_off():
        """Test builds always log the layout; the cache must not change that when it is off."""
        assert "inline constexpr bool kAlwaysLogLayout = true;" in HEADER
        assert re.search(r"return\s+kAlwaysLogLayout\s*\|\|\s*REXCVAR_GET\(fit_window_ui_log\);",
                         body("LogLayout"))

    def test_should_let_fit_window_ui_log_alone_decide_while_the_cache_is_on():
        """The script only replays while the tree log is off, so the forced log has to go."""
        assert re.search(r"if\s*\(MenuLayoutCache\(\)\)\s*return\s+REXCVAR_GET\(fit_window_ui_log\);",
                         body("LogLayout"))

    def test_should_default_fit_window_ui_log_to_off():
        """With it on by default, turning the cache on would never replay anything."""
        assert re.search(r"REXCVAR_DEFINE_BOOL\(fit_window_ui_log,\s*false,", HEADER)

    def test_should_read_the_cache_from_the_config_file():
        assert "fable2::config::Get().menu_layout_cache" in body("MenuLayoutCache")

    def test_should_have_the_cache_on_by_default():
        """Off, the script searches every menu on every update and slows the menus down (#299)."""
        config = (ROOT / "src/core/fable2_config.h").read_text(encoding="utf-8")
        assert "bool menu_layout_cache = true;" in config

    def test_should_count_menu_updates_in_the_steps_the_script_reports():
        """`ws` shows the menu's updates per second; it must match the script's report interval."""
        assert 'if fixTick % 10 == 0 then pcall(output, "[fitwin-menu]") end' in SCRIPT
        assert "10.0 * 1000.0 * g_menu_reports.load()" in body("MenuUpdatesPerSecond")

    def test_should_pass_the_setting_to_the_script():
        assert "MenuLayoutCache()" in body("BuildScript")
        assert "local A, dx, moveHud, logTree, layoutCache = " in HEADER

    def test_should_not_use_an_environment_switch():
        """PR #301 switched the cache with an environment variable; the project uses config keys."""
        assert "getenv" not in HEADER

    def test_should_mark_menu_video_and_forward_events_before_the_logging_gate():
        """The cache turns the layout log off; menu video and the console's waitui must still work."""
        code = body("OnGamefaceMessage")
        gate = code.index("LogLayout(")
        assert code.index("uievents::OnMessage(") < gate
        assert code.index("NoteMenuReport(") < gate

    def test_should_fit_the_script_in_its_guest_buffer():
        """OnPresentationLoaded refuses a script that does not fit: the menus would stop moving."""
        buffer = int(re.search(r"kScriptBufferSize = (\d+) \* 1024;", HEADER).group(1)) * 1024
        header_size = int(re.search(r"char header\[(\d+)\];", HEADER).group(1))
        assert header_size + len(SCRIPT.encode("utf-8")) < buffer


# A stand-in for the Gameface element API: just enough of a main menu or book screen for
# the menu fix to find (Layer, a RightFrame cover, Pages with one Contents page, the pause
# fade camera and tint, one HUD edge element). `probe` counts tree searches, `pageReads`
# counts reads of Pages' children, `markers` records the updates that said "a menu is open",
# and `diagnostics` keeps the cache's own log line.
SCENE = """
local function node(name, x, ...)
    return {name = name, ["position.x"] = x, children = {...}}
end
page = node("Contents", 30)
pages = node("Pages", 0, page)
cover = node("RightFrame", 200, node("Group", 40))
camera = node("Camera")
camera["position.z"] = -90
tint = node("Material")
tint["diffuse.r"] = 255
adapter = node("Adapter")
adapter.widescreenXPos = 900
hud = node("Hud", 900, adapter)
local layer = node("Layer", 0, cover, pages, camera, node("BackgroundTint", 0, tint), hud)
if screen == "main" then
    table.insert(layer.children, node("choosecard"))
    table.insert(layer.children, node("Foreground"))
elseif screen == "title" then
    table.insert(layer.children, node("PressStart"))
end
probe = node("NoTokensHere", 0, node("Nested", 0))
table.insert(layer.children, probe)
local scene = node("Scene", 0, layer)
searches = 0
function replacePages(x)
    page = node("Contents", x)
    pages = node("Pages", 0, page)
    layer.children[2] = pages
end
function addTokenPage(x)
    tokens = node("ReusableTokens", x)
    page = node("Contents", 30, tokens)
    pages.children[1] = page
end
function replacePage(x)
    page = node("Contents", x)
    pages.children[1] = page
end
updates, pageReads, markers, diagnostics = 0, 0, {}, {}
function getElement(name, e)
    if name == "Scene" then return scene end
    if name == "parent" and e == adapter then return hud end
end
function getChildren(e)
    if e == probe then searches = searches + 1 end
    if e == pages then pageReads = pageReads + 1 end
    return e.children
end
function getElementType(e) return e == adapter and "behavior" or "node" end
function hasAttribute(e, name) return e[name] ~= nil end
function getAttribute(e, name) return e[name] end
function setAttribute(e, name, value) e[name] = value end
function output(s)
    if s:find("^%[menu%-layout%-cache%] ") then table.insert(diagnostics, s) end
    if s == "[fitwin-menu]" then table.insert(markers, updates) end
end
GUI = {}
function GUI.onUpdate(...)
    updates = updates + 1
    args = {n = select("#", ...), ...}
end
function advance(count)
    for i = 1, count do GUI.onUpdate(7, nil, 12) end
end
"""


def load_scene(screen, cache, aspect=16 / 9):
    """Run the real chunk once, as a presentation load does, and return the Lua globals."""
    lua = pytest.importorskip("lupa.lua51").LuaRuntime()
    state = lua.globals()
    state.screen = screen
    lua.execute(SCENE)
    # The same first line as BuildScript, at its precision: 16:9 arrives as 1.7778.
    first_line = (f"local A, dx, moveHud, logTree, layoutCache = {aspect:.4f}, "
                  f"{360 * aspect - 640:.4f}, true, false, {str(cache).lower()}")
    lua.execute(first_line + SCRIPT)
    return state


def extra_width(aspect):
    """dx: the canvas units a window of this aspect adds on each side of 16:9."""
    return 360 * aspect - 640


def describe_the_script_with_the_cache_off():
    def test_should_load_the_real_script():
        """Guard: the other tests would pass on an empty chunk if the split above broke."""
        assert "layoutCache" in SCRIPT
        assert "GUI.onUpdate" in SCRIPT

    def test_should_walk_the_pages_on_every_update_at_16_9():
        state = load_scene("main", cache=False)
        initial = state.pageReads

        state.advance(11)

        assert state.pageReads > initial

    def test_should_move_the_page_by_the_extra_width_on_a_4_3_window():
        state = load_scene("main", cache=False, aspect=4 / 3)

        assert state.page["position.x"] == pytest.approx(30 + 1.2 * extra_width(4 / 3))

    def test_should_search_the_tree_again_on_every_update():
        state = load_scene("main", cache=False, aspect=4 / 3)
        initial = state.searches

        state.advance(95)

        assert state.searches >= initial + 95

    def test_should_not_log_the_cache_line():
        state = load_scene("main", cache=False)

        state.advance(15)

        assert len(state.diagnostics) == 0


def describe_the_script_with_the_cache_on():
    def test_should_make_the_same_first_pass_as_without_the_cache():
        cached = load_scene("main", cache=True)
        uncached = load_scene("main", cache=False)

        assert cached.pageReads == uncached.pageReads > 0

    def test_should_stop_walking_the_pages_after_the_first_pass_at_16_9():
        state = load_scene("main", cache=True)
        initial = state.pageReads

        state.advance(11)
        state["__fitwin_A"] = 1.77778  # 16:9 as the host formats it
        state.advance(10)

        assert state.pageReads == initial
        assert state.page["position.x"] == pytest.approx(30, abs=0.01)

    def test_should_keep_reporting_an_open_menu_at_16_9():
        """The host uses the marker to keep a menu's small videos from letterboxing the screen."""
        state = load_scene("main", cache=True)

        state.advance(21)

        assert list(state.markers.values()) == [0, 10, 20]

    def test_should_keep_calling_the_games_own_update_with_its_arguments():
        state = load_scene("main", cache=True)

        state.advance(21)

        assert state.updates == 21
        assert state.args.n == 3
        assert [state.args[1], state.args[2], state.args[3]] == [7, None, 12]

    def test_should_not_search_the_tree_again_while_nothing_changes():
        state = load_scene("main", cache=True, aspect=4 / 3)
        initial = state.searches

        state.advance(95)

        assert initial > 0
        assert state.searches == initial

    def test_should_say_native_once_for_a_menu_loaded_at_16_9():
        state = load_scene("main", cache=True)

        state.advance(15)

        assert list(state.diagnostics.values()) == [CACHE_LINE + "mainmenu native"]

    def test_should_say_cached_once_for_a_menu_loaded_at_4_3():
        state = load_scene("main", cache=True, aspect=4 / 3)

        state.advance(15)

        assert list(state.diagnostics.values()) == [CACHE_LINE + "mainmenu cached"]

    def test_should_move_the_menu_like_the_uncached_script_after_a_resize():
        cached = load_scene("main", cache=True)
        uncached = load_scene("main", cache=False)
        cached.advance(3)
        uncached.advance(3)

        cached["__fitwin_A"] = 2.25
        uncached["__fitwin_A"] = 2.25
        cached.advance(1)
        uncached.advance(1)

        assert cached.page["position.x"] == pytest.approx(30 + 1.2 * extra_width(2.25))
        assert cached.page["position.x"] == uncached.page["position.x"]
        assert cached.cover["position.x"] == pytest.approx(200 + extra_width(2.25))
        assert cached.hud["position.x"] == pytest.approx(900 + extra_width(2.25))

    def test_should_zoom_the_pause_fade_camera_after_a_resize():
        state = load_scene("main", cache=True)
        state.advance(3)

        state["__fitwin_A"] = 2.25
        state.tint["diffuse.r"] = 0  # the tint is dark: the fade is running
        state.advance(1)

        assert state.camera["position.z"] == pytest.approx(-90 / (2.25 * 9 / 16))

    def test_should_put_the_menu_back_when_the_window_returns_to_16_9():
        state = load_scene("main", cache=True)
        state.advance(3)
        state["__fitwin_A"] = 2.25
        state.advance(1)

        state["__fitwin_A"] = 16 / 9
        state.advance(1)

        assert state.page["position.x"] == pytest.approx(30)
        assert state.cover["position.x"] == pytest.approx(200)

    def test_should_move_the_book_covers_group_on_a_book_screen():
        """Book screens move the right cover's Group, not the cover itself."""
        state = load_scene("book", cache=True, aspect=21 / 9)

        state.advance(3)

        assert state.cover.children[1]["position.x"] == pytest.approx(40 + 1.2 * extra_width(21 / 9))

    def test_should_reapply_the_offset_after_the_game_resets_a_slide():
        state = load_scene("main", cache=True, aspect=4 / 3)
        moved = 30 + 1.2 * extra_width(4 / 3)
        state.advance(10)

        state.page["position.x"] = 30  # a slide change puts the authored value back
        state.advance(1)

        assert state.page["position.x"] == pytest.approx(moved, abs=0.0001)

    def test_should_follow_live_tuning_without_adding_up():
        state = load_scene("main", cache=True, aspect=4 / 3)
        state.advance(4)
        tune = state["__fitwin_tune"]

        tune["page"] = 0.5
        state.advance(1)
        half = state.page["position.x"]
        tune["page"] = 1.75
        state.advance(1)

        assert half == pytest.approx(30 + extra_width(4 / 3) * 0.5)
        assert state.page["position.x"] == pytest.approx(30 + extra_width(4 / 3) * 1.75)


def describe_the_script_with_the_cache_on_at_the_edges():
    def test_should_leave_a_page_alone_while_the_game_animates_it():
        state = load_scene("main", cache=True, aspect=4 / 3)

        state.page["position.x"] = 72
        state.advance(1)
        first = state.page["position.x"]
        state.page["position.x"] = 103
        state.advance(1)

        assert first == 72
        assert state.page["position.x"] == 103

    def test_should_use_a_settled_position_as_the_new_base():
        """Ten unchanged updates make a new base; the next update moves it by the offset."""
        state = load_scene("main", cache=True, aspect=4 / 3)
        state.page["position.x"] = 145
        state.advance(11)
        settled = state.page["position.x"]

        state.advance(1)

        assert settled == 145
        assert state.page["position.x"] == pytest.approx(145 + 1.2 * extra_width(4 / 3))

    def test_should_pick_up_a_page_the_game_swapped_in():
        state = load_scene("main", cache=True, aspect=4 / 3)
        state.advance(95)

        state.replacePage(51)
        state.advance(1)

        assert state.page["position.x"] == pytest.approx(51 + 1.2 * extra_width(4 / 3), abs=0.001)

    def test_should_pick_up_pages_replaced_at_16_9_on_the_first_resize():
        state = load_scene("main", cache=True)
        state.advance(5)
        state.replacePages(51)
        state.advance(5)

        state["__fitwin_A"] = 21 / 9
        state.advance(1)

        assert state.page["position.x"] == pytest.approx(51 + 1.2 * extra_width(21 / 9))

    def test_should_find_map_tokens_that_appear_after_a_page_change():
        state = load_scene("book", cache=True, aspect=21 / 9)
        state.advance(5)

        state.addTokenPage(100)
        state.advance(1)
        moved = state.tokens["position.x"]
        state["__fitwin_A"] = 16 / 9
        state.advance(1)

        assert moved == pytest.approx(100 + 1.2 * extra_width(21 / 9))
        assert state.tokens["position.x"] == pytest.approx(100)

    def test_should_treat_an_aspect_just_off_16_9_as_a_resize():
        """1.778 is outside the 16:9 tolerance, so the menu keeps being laid out."""
        state = load_scene("main", cache=True, aspect=1.778)
        initial = state.pageReads

        state.advance(2)

        assert state.pageReads > initial
        assert state.cover["position.x"] == pytest.approx(200 + extra_width(1.778))

    def test_should_leave_the_title_screen_alone():
        state = load_scene("title", cache=True)

        state.advance(21)

        assert state.updates == 21
        assert len(state.markers) == 0
