// fable_2 - ReXGlue Recompiled Project
//
// Fit the game to the window, part 2: the HUD on a wide window.
//
// The HUD, the title screen and the menus are Anark Gameface presentations
// (Art\GUI\Gameface\*.bgf, Lua in guiscripts.bnk). They are laid out on a
// 1280x720 canvas, and the GUI camera follows the same aspect as the 3D view,
// so on a window of aspect A the visible canvas runs from 640 - 360*A to
// 640 + 360*A. Nothing moves the HUD out of the centre 0..1280 part, so it
// sits in a 16:9 box in the middle of a wide window.
//
// The HUD already has a widescreen layout. Each edge element carries a
// WidescreenAdapter behaviour (Scripts\Gameface\HUD\WidescreenAdapter.lua):
// on the "setWidescreenMode" event it moves its parent from the 4:3 position
// to the authored 16:9 position in widescreenXPos/widescreenYPos (and sets
// scale.x from WidescreenXWidth). This pushes each of those elements a
// further dx = 360*A - 640 canvas units the same way, so the HUD sits at the
// real screen edges.
//
// How the Lua gets in: every presentation goes through
// GuiPresentation_RunLoadScripts_823FE988 when it loads, which runs short Lua
// strings in it ("GUI:StoreScriptsDirectoryAndLoadAppropriateScripts()") with
// ConstructRefCounted_8222CF18 + GuiPresentation_RunLuaString_823F8908. The
// hook below runs one more string the same way, after the game's own.
//
// Layout log (fit_window_ui_log = true): writes [ui-layout] lines to the main
// game log with each presentation's element tree (names, positions, scales)
// and every message Gameface reports (its Lua "output" function and its
// script errors). Gameface sends those to a callback pointer that the game
// leaves at NoOp_Stub_829CE870, so the stub is hooked and only messages from
// Gameface code (0x82BA0000-0x82BE0000) are kept.

#pragma once

#include "fable2_config.h"  // [perf] menu_layout_cache
#include "fable2_ui_events.h"
#include "pubgame_cursor.h"  // the pub game tables' letterbox (TickVideo; src/input/)
#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/ppc/context.h>
#include <rex/system/xmemory.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

REXCVAR_DEFINE_BOOL(fit_window_hud_to_edges, true, "Display",
                    "With fit_game_to_window: move the HUD's edge elements to "
                    "the edges of a wide window");
REXCVAR_DEFINE_BOOL(fit_window_native_16x9, true, "Display",
                    "With fit_game_to_window: keep the game's own 2D screens "
                    "(loading screens, the saving banner) at 16:9 in the "
                    "middle of a wide window instead of stretching them");
REXCVAR_DEFINE_DOUBLE(fit_window_quad_power, 1.0, "Display",
                      "With fit_window_native_16x9: the game's own 2D quads are "
                      "squeezed by ((16/9)/aspect)^this (clip space)");
REXCVAR_DEFINE_DOUBLE(fit_window_text_power, 1.0, "Display",
                      "With fit_window_native_16x9: the game's own 2D text x "
                      "moves toward the centre by ((16/9)/aspect)^this");
REXCVAR_DEFINE_BOOL(fit_window_ui_log, false, "Display",
                    "Log [ui-layout] lines: the element tree of each menu "
                    "and HUD screen as it loads, plus Gameface script messages");

namespace fable2::fitwindow {
inline float CurrentAspect();
inline bool WriteGuestAspect(float aspect);
}

namespace fable2::fitwindow::ui {

namespace detail {

// [perf] menu_layout_cache: the menu fix in kScript records the moves it
// makes and replays them, instead of searching each menu's element tree on
// every update (see docs/feature/menu_layout_cache/).
inline bool MenuLayoutCache() { return fable2::config::Get().menu_layout_cache; }

// Test builds log the layout whatever fit_window_ui_log says, because L's
// config file does not reach this cvar. Bump kBuild with each test zip.
// The menu layout cache turns that off: it only replays while the tree log
// is off (logTree in kScript), so with the cache on, fit_window_ui_log
// alone decides.
inline constexpr bool kAlwaysLogLayout = true;
inline constexpr int kBuild = 56;
inline bool LogLayout() {
  if (MenuLayoutCache()) return REXCVAR_GET(fit_window_ui_log);
  return kAlwaysLogLayout || REXCVAR_GET(fit_window_ui_log);
}

inline std::atomic<rex::memory::Memory*> g_memory{nullptr};
inline uint32_t g_script_buffer = 0;  // guest address, kScriptBufferSize bytes
inline constexpr uint32_t kScriptBufferSize = 32 * 1024;  // build 24 script was 16.1 KB and silently never ran
inline std::atomic<uint32_t> g_presentations{0};

inline constexpr uint32_t kGamefaceCodeBegin = 0x82BA0000;
inline constexpr uint32_t kGamefaceCodeEnd = 0x82BE0000;
inline constexpr uint32_t kMaxLogLines = 50000;

// Layout lines go to the main game log with a [ui-layout] prefix.
inline void Log(const char* format, ...) {
  static std::atomic<uint32_t> lines{0};
  char buffer[1024];
  va_list args;
  va_start(args, format);
  std::vsnprintf(buffer, sizeof(buffer), format, args);
  va_end(args);
  const uint32_t n = lines.fetch_add(1) + 1;
  if (n < kMaxLogLines) {
    REXSYS_INFO("[ui-layout] {}", buffer);
  } else if (n == kMaxLogLines) {
    REXSYS_INFO("[ui-layout] (line limit reached, no more layout lines)");
  }
}

// Copies a NUL-terminated guest string, or returns false if it is not in
// readable guest memory.
inline bool ReadGuestString(uint32_t address, std::string& out) {
  rex::memory::Memory* memory = g_memory.load();
  if (!memory || address < 0x10000) return false;
  auto* heap = memory->LookupHeap(address);
  if (!heap) return false;
  constexpr uint32_t kMax = 1000;
  // Stay inside the page the string starts on plus the next one.
  const uint32_t page = heap->page_size();
  const uint32_t limit = (address & ~(page - 1)) + 2 * page - address;
  const uint32_t length = std::min(kMax, limit);
  if (heap->QueryRangeAccess(address, address + length - 1) ==
      rex::memory::PageAccess::kNoAccess) {
    return false;
  }
  const char* text = memory->TranslateVirtual<const char*>(address);
  out.assign(text, strnlen(text, length));
  return true;
}

// The Lua run in each presentation, after a first line that sets A (window
// aspect), dx (extra canvas units per side), moveHud, logTree and
// layoutCache ([perf] menu_layout_cache). Lua 5.1; every Gameface call is wrapped in pcall so a missing element or
// attribute cannot stop the rest of the presentation's scripts.
inline constexpr const char kScript[] = R"lua(
local function out(s) if logTree then pcall(output, "[fitwin] " .. s) end end
local ok, scene = pcall(getElement, "Scene")
if not ok or not scene then scene = SCENE end
if not scene then out("no Scene element") return end
local function attr(e, n)
  local okh, has = pcall(hasAttribute, e, n)
  if not okh or not has then return nil end
  local okg, v = pcall(getAttribute, e, n)
  if okg then return v end
  return nil
end
local shown = { "position.x", "position.y", "position.z", "scale.x",
  "scale.y", "pivot.x", "active", "opacity", "widescreenXPos",
  "widescreenYPos", "WidescreenXWidth", "fov", "aspect", "orthographic",
  "width", "height" }
-- Live aspect: the host sets __fitwin_A in every GUI state when the window
-- or `f2 ws` changes the aspect, and each per-frame update re-reads it, so
-- every offset below follows it without reloading the screen (16:9 gives
-- dx 0 and r 1: the authored layout). This screen's load value goes in
-- first so a state never keeps an older one.
rawset(_G, "__fitwin_A", A)
local r = 360 * A / 640
local function live()
  local g = rawget(_G, "__fitwin_A")
  if type(g) == "number" and g > 0 and g ~= A then
    A = g
    dx = 360 * A - 640
    r = 360 * A / 640
  end
end
-- Tuning factors, also read every frame, so `f2 gui __fitwin_tune.x = v`
-- can adjust them live. Each is a multiple of dx, so 16:9 stays authored.
local tune = rawget(_G, "__fitwin_tune")
if type(tune) ~= "table" then
  tune = {}
  rawset(_G, "__fitwin_tune", tune)
end
local function tk(name, default)
  local v = tune[name]
  if type(v) == "number" then return v end
  tune[name] = default
  return default
end
local moved, lines = 0, 0
-- HUD edge elements: recorded once, then re-applied with the current dx/r.
local hudItems = {}
local function applyHud(it)
  if it.side ~= 0 then
    local nx = it.wx + it.side * dx
    if it.nx ~= nx then
      pcall(setAttribute, it.b, "widescreenXPos", nx)
      if it.moveParent then pcall(setAttribute, it.p, "position.x", nx) end
      it.nx = nx
    end
  end
  if it.ww then
    local w = it.ww * r
    if it.w ~= w then
      pcall(setAttribute, it.b, "WidescreenXWidth", w)
      if it.scaleParent then pcall(setAttribute, it.p, "scale.x", w) end
      it.w = w
    end
  end
end
local function adapt(b, depth)
  local wx = attr(b, "widescreenXPos")
  if not wx then return end
  local okp, p = pcall(getElement, "parent", b)
  if not okp or not p then return end
  local pname = tostring(attr(p, "name"))
  local it = { b = b, p = p, wx = wx, side = 0 }
  if wx ~= 0 then
    local cx = attr(p, "position.x") or wx
    if math.abs(wx - cx) > 1 then
      if wx > cx then it.side = 1 else it.side = -1 end
    elseif wx < 440 then it.side = -1
    elseif wx > 840 then it.side = 1 end
    it.moveParent = math.abs(cx - wx) <= 1
    if it.side ~= 0 then
      moved = moved + 1
      out(string.format("move %s: x now %.1f, 16:9 %.1f -> %.1f",
        pname, cx, wx, wx + it.side * dx))
    else
      out(string.format("keep %s: 16:9 x %.1f is near the centre", pname, wx))
    end
  end
  local ww = attr(b, "WidescreenXWidth")
  if ww and ww ~= 0 then
    local cs = attr(p, "scale.x") or ww
    it.ww = ww
    it.scaleParent = math.abs(cs - ww) < 0.001
    out(string.format("widen %s: scale.x %.3f -> %.3f", pname, ww, ww * r))
  end
  hudItems[#hudItems + 1] = it
  applyHud(it)
end
local function walk(e, depth)
  local okc, kids = pcall(getChildren, e)
  if not okc or type(kids) ~= "table" then return end
  for i = 1, #kids do
    local c = kids[i]
    local okt, t = pcall(getElementType, c)
    t = okt and t or "?"
    if logTree and lines < 3000 then
      lines = lines + 1
      local line = string.rep("  ", depth) .. tostring(attr(c, "name")) .. " <" .. tostring(t) .. ">"
      for j = 1, #shown do
        local v = attr(c, shown[j])
        if v ~= nil then line = line .. " " .. shown[j] .. "=" .. tostring(v) end
      end
      out(line)
    end
    if t == "behavior" then
      if moveHud then adapt(c, depth) end
    elseif t ~= "material" and t ~= "texture" then
      walk(c, depth + 1)
    end
  end
end
if logTree then
  local oks, w, h, m = pcall(getScreenInfo)
  out("screen info " .. tostring(w) .. " " .. tostring(h) .. " " .. tostring(m))
  out(string.format("aspect %.4f, extra width per side %.1f", A, dx))
end
walk(scene, 0)
out("moved " .. moved .. " widescreen elements")

-- Menus. They have no widescreen layout, so each known screen gets its own
-- fix, found by element names from the layout log.
if not moveHud then return end
local function kids(e)
  local okc, k = pcall(getChildren, e)
  if okc and type(k) == "table" then return k end
  return {}
end
local function child(e, name)
  if not e then return nil end
  local k = kids(e)
  for i = 1, #k do
    if attr(k[i], "name") == name then return k[i] end
  end
  return nil
end
local function find(e, name, depth)
  if depth > 12 then return nil end
  local k = kids(e)
  for i = 1, #k do
    if attr(k[i], "name") == name then return k[i] end
  end
  for i = 1, #k do
    local okt, t = pcall(getElementType, k[i])
    if okt and t ~= "material" and t ~= "texture" and t ~= "behavior" then
      local f = find(k[i], name, depth + 1)
      if f then return f end
    end
  end
  return nil
end
-- Logs at most 40 lines from the per-frame re-apply, so a flapping value
-- cannot flood the log.
local fixLines = 0
local function fout(s)
  if fixLines < 40 then fixLines = fixLines + 1 out(s) end
end
-- Sets attribute `name` of an element to a value derived from its authored
-- one (the first value seen, at load): first + p (nudge) or first * p
-- (scaleBy). This runs every frame and only touches the value while it sits
-- at the authored one or at the last value set here, so a slide change gets
-- re-applied, a new aspect retargets it, and a running animation is left
-- alone. At 16:9 the target is the authored value.
local first, applied, last, settle, settleN, resent = {}, {}, {}, {}, {}, {}
local fixTick = 0  -- per-frame counter (the onUpdate hook below)
-- Menu layout cache (layoutCache, [perf] menu_layout_cache). A full pass of
-- fixMenus records each nudge it makes (element, key, attribute, delta) in
-- `recording`; at the end of the pass that list becomes `plan`, and later
-- updates replay it through track() instead of searching the element tree
-- again (replay below). Only the moves are recorded: the values themselves
-- are read fresh on every replay, so the animation and settle logic in
-- track() works as before. `rebuild` asks for a full pass on the next update.
-- Every presentation runs its own copy of this script, so a plan belongs to
-- one screen.
local plan, recording, rebuild
local function track(e, key, name, mul, p, k)
  if not e then return end
  k = k or key .. "." .. name
  -- A value the game puts back every frame (build 8: the Boy and Girl
  -- cards) is one it animates; fighting it only flickers, so give up.
  if (applied[k] or 0) > 10 then return end
  local v
  -- With the cache, an attribute seen before is read with one getAttribute
  -- call instead of attr()'s two. A failed read means the element is gone
  -- or changed, so the next update makes a full pass.
  if layoutCache and first[k] ~= nil then
    local ok, current = pcall(getAttribute, e, name)
    if ok and type(current) == "number" then v = current end
    if not v then rebuild = true end
  end
  if not v then v = attr(e, name) end
  if v == nil then return end
  if first[k] == nil then first[k] = v applied[k] = 0 end
  local want = mul and first[k] * p or first[k] + p
  if math.abs(v - want) < 0.0005 or (math.abs(v - want) < 0.01 and not (last[k] and math.abs(want + 0.002 - v) < 0.0005)) then
    -- Already reads as wanted, but a value set while the element's own
    -- animation runs is overridden when it draws, and once that animation
    -- ends its last frame stays (console test: the main menu covers read
    -- -466 but drew at -236). Setting the same value again does nothing, and
    -- so does a hair off and back within one frame (build 31: the cards), so
    -- every 15 frames it goes a hair off on one frame and back on the next.
    -- Only for the first 6 re-sends (about 1.5 s) after the value was set,
    -- with a 0.002 offset: forever made menu text shake (build 50), and a
    -- 0.05 offset for 3 s still made it shake briefly (build 55).
    if want ~= first[k] and fixTick % 15 == 0 and (resent[k] or 0) < 6 then
      resent[k] = (resent[k] or 0) + 1
      pcall(setAttribute, e, name, want + 0.002)
      last[k] = want + 0.002
    end
    return
  elseif last[k] and math.abs(want + 0.002 - v) < 0.0005 then
    pcall(setAttribute, e, name, want)  -- the frame after the hair-off write
    last[k] = want
    return
  end
  local atFirst = math.abs(v - first[k]) < 0.01
  if not atFirst and not (last[k] and math.abs(v - last[k]) < 0.01) then
    -- Somewhere else: an animation is running, or the element has settled
    -- at its real place. The first value seen can be mid-animation (book
    -- screen Title: seen at 181 while sliding in, rests at -39, so first +
    -- delta landed on the rest spot and it never moved). A value that holds
    -- for 10 frames becomes the base.
    if settle[k] and math.abs(v - settle[k]) < 0.01 then
      settleN[k] = settleN[k] + 1
      if settleN[k] >= 10 then
        first[k], applied[k], settle[k] = v, 0, nil
        fout(string.format("%s %s settled at %.2f, now the base", key, name, v))
      end
    else
      settle[k], settleN[k] = v, 0
    end
    return
  end
  settle[k] = nil
  if atFirst then applied[k] = applied[k] + 1 end
  resent[k] = 0
  pcall(setAttribute, e, name, want)
  last[k] = want
  if applied[k] > 10 then
    -- childMove then moves this element's children instead, which only a
    -- full pass finds.
    rebuild = true
    out(key .. " " .. name .. " is driven by the game every frame, left alone")
  else
    fout(string.format("%s %s %.2f -> %.2f", key, name, v, want))
  end
end
local function nudge(e, key, name, delta)
  if not e then return end
  local k = key .. "." .. name
  if recording then
    -- owners: the element each key was applied to. When a full pass finds
    -- a key on another element (the game swapped a page for a new one) that
    -- does not sit at the value set here, the key's history is dropped, so
    -- the new element's own value becomes its base.
    local old = plan and plan.owners[k]
    if old and old ~= e then
      local v = attr(e, name)
      if v and (not last[k] or math.abs(v - last[k]) >= 0.01) then
        first[k], last[k], applied[k], settle[k], resent[k] = nil, nil, nil, nil, nil
      end
    end
    recording.owners[k] = e
    if not recording.untouched then recording[#recording + 1] = {e, key, name, delta, k} end
  end
  track(e, key, name, false, delta, k)
end
local function scaleBy(e, key, name, f) track(e, key, name, true, f) end
-- A full-screen plane authored at 1280 wide: widen it to the window.
local function widen(layer, name)
  local e = child(layer, name)
  local k = name .. ".scale.x"
  local sx = first[k] or (e and attr(e, "scale.x"))
  if not sx or math.abs(sx - 12.8) > 0.01 then return false end
  scaleBy(e, name, "scale.x", r)
  return true
end
-- Book screens spread to the window: the left cover and the menu column
-- (everything in the ExpandableMenu component) move left by dx, the right
-- cover and the paper pages move right by dx. Every move is re-applied each
-- frame with the current dx. cover/page/card are dx times a tuning factor
-- (fixMenus sets them each frame; __fitwin_tune.cover/page/card).
local cover, page, card, bookCover, paper = 0, 0, 0, 0, 0
local staticParts = { Buttons = true, KeyLight = true, MenuHighlight = true,
  Money = true }
-- The covers and the character cards are keyframe-animated on their own
-- node, which the engine rewrites after the scripts run (build 12: the
-- cards were reset every frame, the right cover never moved). Their child
-- nodes are not animated, so the move goes on a child.
local function childMove(parent, key, wantName, delta, deeper)
  if not parent then return end
  local k = kids(parent)
  for i = 1, #k do
    local n = tostring(attr(k[i], "name"))
    if n:find(wantName) then
      local path = key .. "/" .. n
      nudge(k[i], path, "position.x", delta)
      if deeper and (applied[path .. ".position.x"] or 0) > 10 then
        childMove(k[i], path, ".", delta, false)
      end
    end
  end
end
local screen = "other"
local function spreadMenu(menu)
  if not menu then return end
  local k = kids(menu)
  for i = 1, #k do
    local okt, t = pcall(getElementType, k[i])
    -- Any drawn child: the book screens' Title (Weapons, Items, ...) is not
    -- a node or component and stayed put while the menu column moved.
    if okt and t ~= "behavior" and t ~= "material" and t ~= "texture" then
      local n = tostring(attr(k[i], "name"))
      if n == "LeftFrame" and screen == "mainmenu" then
        -- Build 20: on the main menu the frame pieces are animated and the
        -- moves on them never showed, so the frame node moves instead.
        nudge(k[i], "LeftFrame", "position.x", -cover)
      elseif n == "LeftFrame" then
        childMove(k[i], "LeftFrame", "^frame_new", -cover)
      else
        -- Build 13 also shifted g_MenuPositionSlots, but those slots are
        -- relative to Buttons, so items moved twice and their labels slid
        -- under the cover.
        nudge(k[i], "ExpandableMenu/" .. n, "position.x", -dx)
      end
    end
  end
end
local dumped = false
local function dumpMenu(root, label)
  if dumped or not logTree or not root then return end
  dumped = true
  local count = 0
  local function walk2(e, depth)
    local k = kids(e)
    for i = 1, #k do
      local okt, t = pcall(getElementType, k[i])
      if okt and t ~= "material" and t ~= "texture" and count < 400 then
        count = count + 1
        local line = string.rep("  ", depth) .. tostring(attr(k[i], "name")) .. " <" .. tostring(t) .. ">"
        for _, a in ipairs({ "position.x", "position.y", "position.z", "scale.x",
          "opacity", "active", "textstring" }) do
          local v = attr(k[i], a)
          if v ~= nil then line = line .. " " .. a .. "=" .. tostring(v) end
        end
        out("dump " .. label .. ": " .. line)
        if depth < 5 then walk2(k[i], depth + 1) end
      end
    end
  end
  walk2(root, 0)
end
local layer = child(scene, "Layer")
if not layer then return end
screen = "other"
if child(layer, "PressStart") then screen = "title"
elseif child(layer, "choosecard") and child(layer, "Foreground") then screen = "mainmenu"
end
out("screen kind: " .. screen)
-- The title's black box stayed 16:9 in build 6 although its White plane
-- was widened, so something clips that layer. Log every layer attribute
-- from this list that exists, to find the one that sizes it.
if logTree then
  local names = { "background", "backgroundcolor", "backgroundcolour",
    "backgroundcolor.r", "bgcolor", "left", "top", "right", "bottom",
    "width", "height", "leftunits", "topunits", "rightunits", "bottomunits",
    "widthunits", "heightunits", "horzfields", "vertfields",
    "horizontalfields", "verticalfields", "size", "layerwidth",
    "layerheight", "clearcolor", "color", "colour", "disabledepthtest",
    "progressiveaa", "multisampleaa", "aamode", "temporalaa",
    "fullscreen", "anchor", "scalemode", "stretch" }
  local found = ""
  for i = 1, #names do
    local v = attr(layer, names[i])
    if v ~= nil then found = found .. " " .. names[i] .. "=" .. tostring(v) end
  end
  out("layer attributes:" .. (found == "" and " none of the probed names" or found))
  local okc, cam = pcall(getElement, "Camera", layer)
  if okc and cam then
    local cn = { "aspect", "aspectratio", "scalemode", "scaleanchor", "clipnear", "clipfar", "fov", "orthographic", "width", "height" }
    found = ""
    for i = 1, #cn do
      local v = attr(cam, cn[i])
      if v ~= nil then found = found .. " " .. cn[i] .. "=" .. tostring(v) end
    end
    out("camera attributes:" .. found)
  end
end
-- Every book screen (main menu, pause, shop, ...) has a LeftFrame and a
-- RightFrame somewhere under Layer.
local leftFrame = find(layer, "LeftFrame", 0)
local rightFrame = find(layer, "RightFrame", 0)
local menu = find(layer, "ExpandableMenu", 0)
local pages = find(layer, "Pages", 0)
local cards = child(layer, "choosecard")
local boy = cards and child(cards, "Boy")
local girl = cards and child(cards, "Girl")
if screen == "other" and (leftFrame or rightFrame) then screen = "book" end
out("screen kind now: " .. screen)
local masks, tokens, shadow
-- Pressing Start shows a 16:9 black box before the book: BackgroundTint
-- fading in from black. The game draws it at its animated scale while that
-- runs, so the camera zooms in by the window's extra width while the tint is
-- dark and goes back once it lights up. Logs the first frames to tune it.
local fadeCam, fadeZ, fadeLogs, fadeSet = nil, nil, 0, nil
local function pauseFade()
  local tint = child(layer, "BackgroundTint")
  if not tint then return end
  if not fadeCam then
    fadeCam = child(layer, "Camera")
    fadeZ = fadeCam and attr(fadeCam, "position.z")
    if not fadeZ or fadeZ >= 0 then fadeCam = nil return end
  end
  local m = kids(tint)[1]
  local d = m and attr(m, "diffuse.r")
  local o = attr(tint, "opacity")
  local dark = d ~= nil and d < 200
  if fadeLogs < 60 then
    fadeLogs = fadeLogs + 1
    out(string.format("pause fade: tint diffuse.r %s opacity %s -> %s",
      tostring(d), tostring(o), dark and "zoomed" or "normal"))
  end
  -- Zoom only for a window wider than 16:9 (r > 1); the z follows r live.
  local want = (dark and r > 1) and fadeZ / r or fadeZ
  if want ~= fadeSet then
    fadeSet = want
    pcall(setAttribute, fadeCam, "position.z", want)
  end
end
-- At 16:9 (dx 0) every target is the value the game authored, so with the
-- cache a menu loaded at 16:9 makes one pass and then leaves the layout to
-- the game. The tolerance covers BuildScript writing the aspect with four
-- decimals (16:9 arrives as 1.7778).
local untouched = layoutCache and math.abs(A - 16/9) < 0.00005
local function snapshot(parent)
  if not parent then return end
  local list, copy = kids(parent), {}
  for i = 1, #list do copy[i] = list[i] end
  return copy
end
local function sameChildren(parent, before)
  if not parent then return true end
  local now = kids(parent)
  if #now ~= #before then return false end
  for i = 1, #now do if now[i] ~= before[i] then return false end end
  return true
end
local function updateShadow()
  if not shadow then return end
  local want = dx > 0.5 and 0 or first["FrontPage/shadow.opacity"]
  if attr(shadow, "opacity") ~= want then pcall(setAttribute, shadow, "opacity", want) end
end
-- Replays the plan and returns true, or returns false when a full pass is
-- needed: there is no plan yet, an element the plan uses was replaced (the
-- children of Layer, Pages, the menu column or the right cover changed),
-- the offsets changed (aspect, `__fitwin_tune`, the cards waiting or not),
-- a rebuild was asked for, the tree log is on, or every 30th update (pages
-- can swap nested components without their parent changing).
local function replay(waiting)
  if not plan then return false end
  if plan.untouched or not sameChildren(layer, plan.layer) then
    masks, tokens = nil, nil
    if fadeCam ~= child(layer, "Camera") then fadeCam, fadeSet = nil, nil end
    leftFrame, rightFrame = find(layer, "LeftFrame", 0), find(layer, "RightFrame", 0)
    menu, pages = find(layer, "ExpandableMenu", 0), find(layer, "Pages", 0)
    cards = child(layer, "choosecard")
    boy, girl = child(cards, "Boy"), child(cards, "Girl")
    return false
  end
  if not sameChildren(pages, plan.pages) or not sameChildren(menu, plan.menu) or
     not sameChildren(rightFrame, plan.right) then
    tokens = nil
    return false
  end
  if rebuild or logTree or plan.dx ~= dx or plan.cover ~= cover or
     plan.page ~= page or plan.card ~= card or plan.bookCover ~= bookCover or
     plan.paper ~= paper or plan.waiting ~= waiting then return false end
  -- Refresh nested page components occasionally even when their parent
  -- handles survive a slide. Avoid a recursive search on this refresh.
  if fixTick % 30 == 0 then return false end
  for i = 1, #plan do
    local op = plan[i]
    track(op[1], op[2], op[3], false, op[4], op[5])
  end
  updateShadow()
  return true
end
local function fixMenus()
  -- Tuned live against vanilla 16:9 (build 29 screenshots at 4:3, 2.39 and
  -- 32:9): the covers keep their vanilla visible width at the window edges
  -- (dx), the paper stays under the right cover (1.2 dx: at dx a strip
  -- showed beside it on the Weapons screen), and the waiting
  -- cards, in a 0.75-scaled parent, stay off-screen (1.8 dx).
  cover = dx * tk("cover", 1)
  page = dx * tk("page", 1.2)
  card = dx * tk("card", 1.8)
  -- Book screens' right cover (ws tune bookcover, 1.2): moves with the
  -- pages, so pages meet it as in vanilla (shop front page, Items).
  bookCover = dx * tk("bookcover", 1.2)
  paper = dx * tk("paper", 1.5)
  if screen == "title" then
    -- Title: left as authored. Its 16:9 box (White) is on the title's
    -- timeline: scale, position.z and the title camera are put back when it
    -- draws (console tests, build 26-27), and clone() refuses it ("different
    -- time context"); only its opacity sticks. The main menu's panorama runs
    -- in another Lua state and shows at the box's sides until the box fades
    -- out after the legal text. Open: finding the box's keyframe data.
  elseif screen ~= "other" then
    -- Tell the host a menu is open: menus play small Bink previews (the
    -- Abilities pages), which must not letterbox the whole screen.
    if fixTick % 10 == 0 then pcall(output, "[fitwin-menu]") end
    -- At 16:9 every target is the authored value, so after the first pass
    -- there is nothing to move (until the aspect changes: see onUpdate).
    if untouched and fixTick > 0 then pauseFade() return end
    local bx = boy and girl and attr(boy, "position.x")
    local waiting = bx and math.abs(bx) > 500
    if untouched then
      recording = {untouched=true, owners={}}
    elseif layoutCache then
      if replay(waiting) then pauseFade() return end
      rebuild = false
      recording = {dx=dx, cover=cover, page=page, card=card, bookCover=bookCover,
        paper=paper, waiting=waiting, owners={}, layer=snapshot(layer),
        pages=snapshot(pages), menu=snapshot(menu), right=snapshot(rightFrame)}
    end
    spreadMenu(menu)
    if not menu and leftFrame then childMove(leftFrame, "LeftFrame", "^frame_new", -cover) end
    -- Build 42-43 (shop, 2.39:1): the game positions each page's Contents
    -- itself when it flips pages, so moving Contents left the next page at
    -- its vanilla x, beside the current one; moving the Book or a page
    -- component reads back but does not draw. So a component page moves its
    -- grandchildren (the nodes inside Contents and the page's Group), which
    -- the game leaves alone.
    if screen == "mainmenu" then
      nudge(rightFrame, "RightFrame", "position.x", cover)
    else
      -- Book screens: the right cover moves with the paper (page), so the
      -- page keeps its vanilla gap to it (build 44: at cover = dx, "Select
      -- A" slid under it; build 45: moving the text by dx instead put it
      -- out of step with the page's clip mask).
      childMove(rightFrame, "RightFrame", "^Group$", bookCover)
    end
    for _, pg in ipairs(kids(pages or {})) do
      local okt, t = pcall(getElementType, pg)
      local n = tostring(attr(pg, "name"))
      if okt and t == "component" then
        for _, c in ipairs(kids(pg)) do
          local okc, ct = pcall(getElementType, c)
          if okc and ct ~= "behavior" and ct ~= "material" and ct ~= "texture" then
            childMove(c, "Pages/" .. n .. "/" .. tostring(attr(c, "name")), ".", page, false)
          end
        end
      elseif okt and t ~= "behavior" and t ~= "material" and t ~= "texture" then
        -- The paper backing (Page1_Background) moves a little further than
        -- the page (paper, 1.5 dx; tuned live at 2.22:1 on Items and the
        -- shop): below it a thin line showed left of the page's curved
        -- frame, from 1.6 dx a seam showed inside the page.
        -- Only the backing uses `paper`; a page node (the pause menu's
        -- Pages.Contents: map, renown, R icons) moves with the pages, or it
        -- ran 0.2 dx ahead of the cover (build 52).
        local d = n:find("Background") and paper or page
        local path = "Pages/" .. n
        nudge(pg, path, "position.x", d)
        if (applied[path .. ".position.x"] or 0) > 10 then childMove(pg, path, ".", d, false) end
      end
    end
    -- Shops: the shop's front page (FrontPage) and its paper
    -- (PageTextureFar/Near) sit beside the Book under Foreground. The front
    -- page moves with the Book pages, its paper with the paper backing (left
    -- unmoved, a strip of it showed on its own on Buy Items). The drop shadow
    -- (FrontPage.Blade.shadow) showed as a grey strip left of the frame on a
    -- wide window, so it is hidden there.
    local fg = child(layer, "Foreground")
    shadow = nil
    local fp = fg and child(fg, "FrontPage")
    if fp then
      childMove(fp, "FrontPage", ".", page, false)
      childMove(child(fg, "PageTextureFar"), "PageTextureFar", ".", paper, false)
      childMove(child(fg, "PageTextureNear"), "PageTextureNear", ".", paper, false)
      local sh = child(child(fp, "Blade"), "shadow")
      if sh then
        if first["FrontPage/shadow.opacity"] == nil then
          first["FrontPage/shadow.opacity"] = attr(sh, "opacity") or 75
        end
        shadow = sh
        updateShadow()
      end
    end
    -- On the main menu the character cards wait just off a 16:9 screen, so
    -- they move out too (Boy left, Girl right), but only while they wait
    -- there: on New Game the game slides Boy and Girl in to the middle, and
    -- there the offset goes back to 0 so they land where vanilla puts them
    -- at any aspect (no overlap at 4:3). Waiting = Boy far out to the side
    -- (it rests at -831 after loading and -880 after New Game is backed out
    -- of; the slide-in spots are near +-150). Their parents' scale is
    -- animated, so stretching them distorts the cards (build 31), and the
    -- Group x did not draw right after loading, so the card's two faces
    -- (front, back) are moved.
    if boy and girl then
      local bg, gg = child(boy, "Group"), child(girl, "Group")
      -- The back face is turned, so its x runs the other way: Boy's back
      -- moves +card, its front -card (console tests: the back shows after
      -- loading, the front after backing out of New Game).
      childMove(bg, "Boy/Group", "^front$", waiting and -card or 0)
      childMove(bg, "Boy/Group", "^back$", waiting and card or 0)
      childMove(gg, "Girl/Group", "^front$", waiting and card or 0)
      childMove(gg, "Girl/Group", "^back$", waiting and -card or 0)
    end
    -- Build 19: widening BackgroundTint stretched the pause emblem (Options,
    -- which leaves it alone, looked right), so it is not touched any more.
    -- The minimap's quest markers are clones of ReusableTokens, which sits
    -- outside Pages, so it moves with the paper.
    -- Page text is clipped by Mask planes that sit outside Pages (Options:
    -- the settings were cut off), so every Mask outside Pages moves too.
    if not masks then
      masks = {}
      local function walkMasks(e, inPages)
        local k = kids(e)
        for i = 1, #k do
          local n = tostring(attr(k[i], "name"))
          local ip = inPages or n == "Pages" or n == "ExpandableMenu"
          if n:find("Mask") and not ip then masks[#masks + 1] = { k[i], n } end
          walkMasks(k[i], ip)
        end
      end
      walkMasks(layer, false)
    end
    for i = 1, #masks do
      nudge(masks[i][1], "Mask" .. i .. "/" .. masks[i][2], "position.x", page)
    end
    -- With the cache, a miss is kept too (false): most screens have no
    -- ReusableTokens, and looking for it searches the whole tree. A full pass
    -- after a page change looks again.
    if not layoutCache or tokens == nil then
      tokens = find(layer, "ReusableTokens", 0) or false
    end
    if tokens then nudge(tokens, "ReusableTokens", "position.x", page) end
    if recording then plan, recording = recording, nil end
    pauseFade()
  end
end
fixMenus()
-- Re-apply every frame from the UIContract behaviour's update, since a slide
-- change restores the authored values. GUI is that behaviour's self table.
if type(GUI) == "table" and not GUI.fitwinHooked then
  GUI.fitwinHooked = true
  local prev = GUI.onUpdate
  local frames = 0
  GUI.onUpdate = function(...)
    if prev then pcall(prev, ...) end
    frames = frames + 1
    fixTick = frames
    if frames == 1 then out("per-frame re-apply running (" .. screen .. ")") end
    if logTree and frames == 90 then dumpMenu(menu or find(layer, "Foreground", 0), screen) end
    live()
    -- Leaving 16:9 ends the shortcut for good: from then on the cached
    -- full passes run, also on the way back to 16:9, so every moved element
    -- is put back where the game authored it.
    if untouched and math.abs(A - 16/9) >= 0.00005 then
      untouched = false
    end
    -- One line per menu screen, which the host logs even with the layout log
    -- off: native = loaded at 16:9, cached = replaying recorded moves.
    if layoutCache and frames == 1 then
      pcall(output, "[menu-layout-cache] " .. screen .. (untouched and " native" or " cached"))
    end
    for i = 1, #hudItems do pcall(applyHud, hudItems[i]) end
    -- A pass that failed half way never becomes the plan.
    if not pcall(fixMenus) then recording, plan = nil, nil end
  end
  out("hooked GUI.onUpdate (" .. screen .. ")")
else
  out("no GUI table to hook: " .. tostring(GUI))
end
)lua";

inline std::string BuildScript(float aspect, bool move_hud, bool log_tree) {
  char header[160];
  std::snprintf(header, sizeof(header),
                "local A, dx, moveHud, logTree, layoutCache = %.4f, %.4f, %s, %s, %s",
                aspect, 360.0 * aspect - 640.0, move_hud ? "true" : "false",
                log_tree ? "true" : "false", MenuLayoutCache() ? "true" : "false");
  return std::string(header) + kScript;
}

}  // namespace detail

// Called from fitwindow::Install once the aspect hook is live.
inline void Install(rex::memory::Memory* memory) {
  if (!memory) return;
  detail::g_memory.store(memory);
  REXSYS_INFO("[fit-window] HUD edge script ready, test build {} "
              "(fit_window_hud_to_edges = {}, layout log = {}, "
              "menu layout cache = {})",
              detail::kBuild, REXCVAR_GET(fit_window_hud_to_edges),
              detail::LogLayout(), detail::MenuLayoutCache());
}

// Runs the layout script in a presentation that just loaded. ctx is the
// state right after the game's own GuiPresentation_RunLoadScripts_823FE988.
inline void OnPresentationLoaded(PPCContext& ctx, uint8_t* base,
                                 uint32_t presentation) {
  rex::memory::Memory* memory = detail::g_memory.load();
  if (!memory || !presentation) return;
  const bool move_hud = REXCVAR_GET(fit_window_hud_to_edges);
  const bool log_tree = detail::LogLayout();
  // 0 = the fit is off right now (`f2 ws off`): load the script at 16:9 so
  // the screen still follows a later `ws on` or `ws aspect`.
  float aspect = fable2::fitwindow::CurrentAspect();
  if (aspect <= 0.0f) aspect = 16.0f / 9.0f;
  if (!move_hud && !log_tree) return;

  const uint32_t index = detail::g_presentations.fetch_add(1) + 1;
  REXSYS_INFO("[fit-window] UI screen #{} loaded (0x{:08X}): running the HUD "
              "edge script, aspect {:.4f}",
              index, presentation, aspect);
  const std::string script = detail::BuildScript(aspect, move_hud, log_tree);
  if (script.empty() || script.size() >= detail::kScriptBufferSize) {
    REXSYS_WARN("[fit-window] HUD script is {} bytes, buffer is {}: not run",
                script.size(), detail::kScriptBufferSize);
    return;
  }

  // Same calls the game makes for its own strings, on a scratch frame below
  // the current stack pointer. Registers are restored afterwards.
  const PPCContext saved = ctx;
  if (!detail::g_script_buffer) {
    // One buffer for the script text, from the game's own allocator
    // (Allocate_SizeBucketed_Thunk_8221F3F0), kept for the whole run.
    ctx.r3.u64 = detail::kScriptBufferSize;
    REX_CALL_INDIRECT_FUNC(0x8221F3F0);
    detail::g_script_buffer = ctx.r3.u32;
    ctx = saved;
    if (!detail::g_script_buffer) {
      REXSYS_WARN("[fit-window] no guest memory for the HUD script; the HUD "
                  "stays in the middle");
      return;
    }
  }
  std::memcpy(memory->TranslateVirtual<char*>(detail::g_script_buffer),
              script.c_str(), script.size() + 1);
  const uint32_t frame = uint32_t(saved.r1.u64) - 256;
  const uint32_t string_object = frame + 96;
  *memory->TranslateVirtual<uint32_t*>(frame) =
      __builtin_bswap32(uint32_t(saved.r1.u64));  // back chain
  *memory->TranslateVirtual<uint32_t*>(string_object) = 0;
  ctx.r1.u64 = frame;

  ctx.r3.u64 = string_object;
  ctx.r4.u64 = detail::g_script_buffer;
  ctx.r5.s64 = -1;
  REX_CALL_INDIRECT_FUNC(0x8222CF18);  // ConstructRefCounted_8222CF18

  ctx.r3.u64 = string_object;
  ctx.r4.u64 = presentation;
  REX_CALL_INDIRECT_FUNC(0x823F8908);  // GuiPresentation_RunLuaString_823F8908

  ctx.r3.u64 = string_object;
  REX_CALL_INDIRECT_FUNC(0x82214F08);  // DestructRefCounted_82214F08

  ctx = saved;
}

inline std::atomic<int64_t> g_menu_ms{0};  // last "[fitwin-menu]" report
// How often the open menu updates, for `ws`. kScript reports every 10 updates;
// a gap of 2 s or more starts a new count. The frame rate doesn't show this:
// the picture keeps its rate while the menu's own updates fall behind.
inline std::atomic<int64_t> g_menu_first_ms{0};
inline std::atomic<uint32_t> g_menu_reports{0};  // since g_menu_first_ms
inline constexpr int64_t kMenuGapMs = 2000;

inline int64_t MenuNowMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(
             std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

inline void NoteMenuReport() {
  const int64_t now = MenuNowMs();
  if (now - g_menu_ms.load() >= kMenuGapMs) {
    g_menu_first_ms.store(now);
    g_menu_reports.store(0);
  } else {
    g_menu_reports.fetch_add(1);
  }
  g_menu_ms.store(now);
}

// Updates per second of the open menu, on average since it opened, or 0 when
// no menu is open or it only just opened.
inline double MenuUpdatesPerSecond() {
  const int64_t last = g_menu_ms.load();
  const int64_t span = last - g_menu_first_ms.load();
  if (MenuNowMs() - last >= kMenuGapMs || span <= 0) return 0.0;
  return 10.0 * 1000.0 * g_menu_reports.load() / double(span);
}

// A message from Gameface's report callback (r3 = level, r4 = text).

inline void OnGamefaceMessage(uint32_t level, uint32_t text) {
  std::string message;
  if (!detail::ReadGuestString(text, message) || message.empty()) return;
  fable2::uievents::OnMessage(message);  // for the console's waitui / boot
  // The cache's one line per menu screen (native or cached), logged even
  // with the layout log off so a test run can see which path ran.
  if (detail::MenuLayoutCache() && message.rfind("[menu-layout-cache] ", 0) == 0) {
    REXSYS_INFO("{}", message);
    return;
  }
  if (message.rfind("[fitwin-menu]", 0) == 0) {
    NoteMenuReport();
    return;
  }
  if (!detail::LogLayout()) return;
  while (!message.empty() &&
         (message.back() == '\n' || message.back() == '\r')) {
    message.pop_back();
  }
  detail::Log("%s%s", level ? "[gameface] " : "", message.c_str());
}

}  // namespace fable2::fitwindow::ui

extern "C" void GuiPresentation_RunLoadScripts_823FE988(PPCContext& ctx,
                                                        uint8_t* base) {
  const uint32_t presentation = ctx.r4.u32;
  __imp__GuiPresentation_RunLoadScripts_823FE988(ctx, base);
  fable2::fitwindow::ui::OnPresentationLoaded(ctx, base, presentation);
}

extern "C" void NoOp_Stub_829CE870(PPCContext& ctx, uint8_t* base) {
  const uint32_t caller = uint32_t(ctx.lr);
  if (caller - fable2::fitwindow::ui::detail::kGamefaceCodeBegin <
      fable2::fitwindow::ui::detail::kGamefaceCodeEnd -
          fable2::fitwindow::ui::detail::kGamefaceCodeBegin) {
    fable2::fitwindow::ui::OnGamefaceMessage(ctx.r3.u32, ctx.r4.u32);
  }
  __imp__NoOp_Stub_829CE870(ctx, base);
}

// The game's own 2D screens (loading screens, the "Saving content" banner)
// are not Gameface. Draw2D_QueueQuad_8235B570 queues one textured quad for them
// and Draw2D_BuildQuad_8235B110 (its only caller's helper) writes the quad's 4
// vertices: 64 bytes each, position first, laid out on the 1280x720 render
// target. That target is stretched to the window, so these screens come out
// stretched, while the game's 2D text already corrects for the aspect
// (Draw2D_QueueText_8235CF68 scales the text width it centres with by
// (1280/720)/A). Squeezing the quads the same way keeps them 16:9 in the
// middle, with the rest of the window black.
namespace fable2::fitwindow::ui::detail {
inline std::atomic<uint32_t> g_quad_logs{0};
inline thread_local uint32_t g_quad_caller = 0;  // who called Draw2D_QueueQuad_8235B570
inline float LoadBEFloat(const uint8_t* p) {
  uint32_t v;
  std::memcpy(&v, p, 4);
  v = __builtin_bswap32(v);
  float f;
  std::memcpy(&f, &v, 4);
  return f;
}
inline void StoreBEFloat(uint8_t* p, float f) {
  uint32_t v;
  std::memcpy(&v, &f, 4);
  v = __builtin_bswap32(v);
  std::memcpy(p, &v, 4);
}
// Is `address` readable guest memory (page readable and within a known heap)?
// Quads are read through `base`: the quad pointer is the caller's raw r5/r6,
// which can be garbage in a loading screen drawn with a stale state (observed:
// verts = 0x21 at a menu re-entry after a save load). Validate before reading.
inline bool QuadReadable(uint32_t address, uint32_t bytes) {
  rex::memory::Memory* memory = g_memory.load();
  if (!memory || address < 0x10000) return false;
  auto* heap = memory->LookupHeap(address);
  if (!heap) return false;
  return heap->QueryRangeAccess(address, address + bytes - 1) != rex::memory::PageAccess::kNoAccess;
}

inline bool QuadWritable(uint32_t address, uint32_t bytes) {
  rex::memory::Memory* memory = g_memory.load();
  if (!memory || address < 0x10000) return false;
  auto* heap = memory->LookupHeap(address);
  if (!heap) return false;
  const auto access = heap->QueryRangeAccess(address, address + bytes - 1);
  return access == rex::memory::PageAccess::kReadWrite ||
         access == rex::memory::PageAccess::kExecuteReadWrite;
}

inline void SqueezeQuad(uint8_t* base, uint32_t rect, uint32_t verts,
                        uint32_t caller) {
  if (!verts) return;
  if (!QuadReadable(verts, 4 * 64)) return;  // quad not in readable guest memory: skip
  const float aspect = fable2::fitwindow::CurrentAspect();
  const float kWide = 16.0f / 9.0f;
  uint8_t* v = base + verts;
  float x[4];
  for (int i = 0; i < 4; ++i) x[i] = LoadBEFloat(v + i * 64);
  const float lo = std::min(std::min(x[0], x[1]), std::min(x[2], x[3]));
  const float hi = std::max(std::max(x[0], x[1]), std::max(x[2], x[3]));
  // The quads come out in clip space; ((16/9)/A)^1 keeps the loading
  // screens and the saving/verifying banner at their 16:9 size with their
  // text inside (build 36, 32:9 screenshots). Build 15's square made the
  // banners too small and the text spilled out. fit_window_quad_power
  // changes the exponent live.
  const bool squeeze = QuadWritable(verts, 4 * 64) && REXCVAR_GET(fit_window_native_16x9) && aspect > kWide + 0.01f;
  if (squeeze) {
    const float s = float(std::pow(double(kWide / aspect), REXCVAR_GET(fit_window_quad_power)));
    for (int i = 0; i < 4; ++i) StoreBEFloat(v + i * 64, x[i] * s);
  }
  float r[4] = {0, 0, 0, 0};
  if (rect && QuadReadable(rect, 4 * 4)) {
    for (int i = 0; i < 4; ++i) r[i] = LoadBEFloat(base + rect + i * 4);
  }
  // Each new caller + rect once (a count limit only ever showed the first
  // loading screen): tells which builder draws a screen's pieces.
  bool fresh = false;
  if (LogLayout()) {
    static std::mutex mu;
    static std::vector<uint64_t> seen;
    const uint64_t key = (uint64_t(caller) << 32) ^ (uint64_t(uint32_t(r[0])) << 20) ^
                         (uint64_t(uint32_t(r[1])) << 10) ^ uint64_t(uint32_t(r[2]) + uint32_t(r[3]) * 7);
    std::lock_guard<std::mutex> lock(mu);
    if (seen.size() < 4096 && std::find(seen.begin(), seen.end(), key) == seen.end()) {
      seen.push_back(key);
      fresh = true;
    }
  }
  if (fresh) {
    Log("[native-2d] quad from 0x%08X rect {%.0f, %.0f, %.0f, %.0f}: x %.2f..%.2f%s",
        caller, r[0], r[1], r[2], r[3], lo, hi, squeeze ? " (squeezed)" : "");
  }
}
}  // namespace fable2::fitwindow::ui::detail

DECLARE_REX_FUNC(Draw2D_BuildQuad_8235B110);
DECLARE_REX_FUNC(Draw2D_QueueQuad_8235B570);
DECLARE_REX_FUNC(Draw2D_QueueQuadUv_8235B708);
DECLARE_REX_FUNC(Draw2D_BuildQuadUv_8235B350);
DECLARE_REX_FUNC(Draw2D_QueueText_8235CF68);

// The game's 2D text (Draw2D_QueueText_8235CF68, x in f1 on the 1280 canvas)
// already draws its letters at the right shape, but build 19-20 showed the text
// staying where it was while the banner behind it shrank to 16:9. So the x
// it is given moves toward the centre by (16/9)/A, matching the banner.
extern "C" void Draw2D_QueueText_8235CF68(PPCContext& ctx, uint8_t* base) {
  const float a = fable2::fitwindow::CurrentAspect();
  const float wide = 16.0f / 9.0f;
  if (REXCVAR_GET(fit_window_native_16x9) && a > wide + 0.01f) {
    ctx.f1.f64 = 640.0 + (ctx.f1.f64 - 640.0) *
                             std::pow(double(wide / a), REXCVAR_GET(fit_window_text_power));
  }
  __imp__Draw2D_QueueText_8235CF68(ctx, base);
}

// Build 16 log: Draw2D_QueueQuad_8235B570 only drew four corner pieces on a
// loading screen. Its sibling Draw2D_QueueQuadUv_8235B708 (a rect and 4 pairs of
// texture coordinates) builds its quad with Draw2D_BuildQuadUv_8235B350,
// vertices in r6, the same layout.
extern "C" void Draw2D_QueueQuadUv_8235B708(PPCContext& ctx, uint8_t* base) {
  fable2::fitwindow::ui::detail::g_quad_caller = uint32_t(ctx.lr) | 1;
  __imp__Draw2D_QueueQuadUv_8235B708(ctx, base);
}

extern "C" void Draw2D_BuildQuadUv_8235B350(PPCContext& ctx, uint8_t* base) {
  const uint32_t rect = ctx.r4.u32;
  const uint32_t verts = ctx.r6.u32;
  const uint32_t caller = fable2::fitwindow::ui::detail::g_quad_caller;
  // The original builder reads the rect (and writes the verts) unconditionally;
  // a stale/garbage pointer after a save-load re-entry crashes it before the
  // host hook runs. Skip the whole quad when either pointer is not readable —
  // the banner is cosmetic, the game must not die for it.
  if (!fable2::fitwindow::ui::detail::QuadReadable(rect, 16) ||
      !fable2::fitwindow::ui::detail::QuadReadable(verts, 4 * 64)) {
    return;
  }
  __imp__Draw2D_BuildQuadUv_8235B350(ctx, base);
  fable2::fitwindow::ui::detail::SqueezeQuad(base, rect, verts, caller);
}

extern "C" void Draw2D_QueueQuad_8235B570(PPCContext& ctx, uint8_t* base) {
  fable2::fitwindow::ui::detail::g_quad_caller = uint32_t(ctx.lr);
  __imp__Draw2D_QueueQuad_8235B570(ctx, base);
}

extern "C" void Draw2D_BuildQuad_8235B110(PPCContext& ctx, uint8_t* base) {
  const uint32_t rect = ctx.r4.u32;
  const uint32_t verts = ctx.r5.u32;
  const uint32_t caller = fable2::fitwindow::ui::detail::g_quad_caller;
  // See Draw2D_BuildQuadUv_8235B350: skip the whole quad on an unreadable
  // rect/verts.
  if (!fable2::fitwindow::ui::detail::QuadReadable(rect, 16) ||
      !fable2::fitwindow::ui::detail::QuadReadable(verts, 4 * 64)) {
    return;
  }
  __imp__Draw2D_BuildQuad_8235B110(ctx, base);
  fable2::fitwindow::ui::detail::SqueezeQuad(base, rect, verts, caller);
}


// Videos (Bink, art\videos\*.bik) are drawn full-screen by the game, so with
// the frame stretched to the window (present_letterbox = false) they came out
// stretched. While one plays, the presenter goes back to letterboxing, which
// keeps the game's 16:9 video-mode shape with bars at the sides, and returns
// to filling the window when it ends. "Playing" = one of the ten Bink entry
// points the game calls (the BINK section 0x832B3600-0x832C2A3C; call sites
// in the game's wrapper around 0x82A3B900) ran in the last 300 ms.
namespace fable2::fitwindow::ui::detail {
inline constexpr int kBinkEntries = 10;
inline std::atomic<uint32_t> g_bink_calls[kBinkEntries];
inline std::atomic<int64_t> g_bink_last_ms{0};
inline int64_t NowMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(
             std::chrono::steady_clock::now().time_since_epoch())
      .count();
}
inline void NoteBink(int entry) {
  g_bink_calls[entry].fetch_add(1, std::memory_order_relaxed);
  g_bink_last_ms.store(NowMs(), std::memory_order_relaxed);
}
}  // namespace fable2::fitwindow::ui::detail

namespace fable2::fitwindow::ui {
// Call once a frame (the console poll does). Switches letterboxing on while a
// video plays, or while a pub game table needs it (pubgame::NeedsBars: the
// window's shape moved away from the startup one), and back off after, if the
// fit is on.
inline void TickVideo() {
  static bool playing = false;
  static bool pub_bars = false;
  const int64_t last = detail::g_bink_last_ms.load(std::memory_order_relaxed);
  // A menu's own preview video (Abilities) is not a full-screen video.
  const bool menu_up = detail::NowMs() - g_menu_ms.load(std::memory_order_relaxed) < 600;
  const bool now_playing = last != 0 && detail::NowMs() - last < 300 && !menu_up;
  const bool now_pub_bars = pubgame::Active(pubgame::NowUs()) &&
                            pubgame::State().bars.load(std::memory_order_relaxed);
  if (now_playing == playing && now_pub_bars == pub_bars) return;
  const bool was_letterboxed = playing || pub_bars;
  const bool video_changed = now_playing != playing;
  playing = now_playing;
  pub_bars = now_pub_bars;
  if (rex::cvar::GetFlagByName("fit_game_to_window") != "true") return;
  const bool letterbox = playing || pub_bars;
  if (letterbox != was_letterboxed)
    rex::cvar::SetFlagByName("present_letterbox", letterbox ? "true" : "false");
  if (video_changed) {
    std::string counts;
    for (int i = 0; i < detail::kBinkEntries; ++i)
      counts += " " + std::to_string(detail::g_bink_calls[i].load(std::memory_order_relaxed));
    REXSYS_INFO("[fit-window] video {}: letterbox {} (Bink entry calls:{})",
                playing ? "started" : "ended", letterbox ? "on" : "off", counts);
  } else {
    REXSYS_INFO("[fit-window] pub game table {}: letterbox {}",
                pub_bars ? "resized from the startup shape" : "closed or back to it",
                letterbox ? "on" : "off");
  }
}
}  // namespace fable2::fitwindow::ui

DECLARE_REX_FUNC(Bink_GetFrameBuffersInfo_832B3DE0);
extern "C" void Bink_GetFrameBuffersInfo_832B3DE0(PPCContext& ctx, uint8_t* base) {
  fable2::fitwindow::ui::detail::NoteBink(0);
  __imp__Bink_GetFrameBuffersInfo_832B3DE0(ctx, base);
}

DECLARE_REX_FUNC(Bink_Open_832B3EB8);
extern "C" void Bink_Open_832B3EB8(PPCContext& ctx, uint8_t* base) {
  fable2::fitwindow::ui::detail::NoteBink(1);
  __imp__Bink_Open_832B3EB8(ctx, base);
}

DECLARE_REX_FUNC(Bink_ShouldSkip_832B4F98);
extern "C" void Bink_ShouldSkip_832B4F98(PPCContext& ctx, uint8_t* base) {
  fable2::fitwindow::ui::detail::NoteBink(2);
  __imp__Bink_ShouldSkip_832B4F98(ctx, base);
}

DECLARE_REX_FUNC(Bink_DoFrame_832B5530);
extern "C" void Bink_DoFrame_832B5530(PPCContext& ctx, uint8_t* base) {
  fable2::fitwindow::ui::detail::NoteBink(3);
  __imp__Bink_DoFrame_832B5530(ctx, base);
}

DECLARE_REX_FUNC(Bink_DoFramePlane_832B57E8);
extern "C" void Bink_DoFramePlane_832B57E8(PPCContext& ctx, uint8_t* base) {
  fable2::fitwindow::ui::detail::NoteBink(4);
  __imp__Bink_DoFramePlane_832B57E8(ctx, base);
}

DECLARE_REX_FUNC(Bink_NextFrame_832B5A18);
extern "C" void Bink_NextFrame_832B5A18(PPCContext& ctx, uint8_t* base) {
  fable2::fitwindow::ui::detail::NoteBink(5);
  __imp__Bink_NextFrame_832B5A18(ctx, base);
}

DECLARE_REX_FUNC(Bink_Goto_832B5C18);
extern "C" void Bink_Goto_832B5C18(PPCContext& ctx, uint8_t* base) {
  fable2::fitwindow::ui::detail::NoteBink(6);
  __imp__Bink_Goto_832B5C18(ctx, base);
}

DECLARE_REX_FUNC(Bink_Close_832B5E40);
extern "C" void Bink_Close_832B5E40(PPCContext& ctx, uint8_t* base) {
  fable2::fitwindow::ui::detail::NoteBink(7);
  __imp__Bink_Close_832B5E40(ctx, base);
}

DECLARE_REX_FUNC(Bink_Wait_832B6110);
extern "C" void Bink_Wait_832B6110(PPCContext& ctx, uint8_t* base) {
  fable2::fitwindow::ui::detail::NoteBink(8);
  __imp__Bink_Wait_832B6110(ctx, base);
}

DECLARE_REX_FUNC(Bink_SetVolume_832B6440);
extern "C" void Bink_SetVolume_832B6440(PPCContext& ctx, uint8_t* base) {
  fable2::fitwindow::ui::detail::NoteBink(9);
  __imp__Bink_SetVolume_832B6440(ctx, base);
}
