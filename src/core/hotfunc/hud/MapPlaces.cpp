// fable_2 - demon doors and family members on the pause menu's map and the HUD mini-map, with
// pictures the game ships but doesn't use (docs/feature/hud_minimap/technical.md).
//
//   1. Places() finds them: an object with the demon door component, and the spouses and children in
//      the hero's family component. A door is open when the layer its quest switches on is active.
//   2. The pause menu's map gets a marker for each, after the game has placed its own.
//   3. Its legend gets a row for each of the three kinds, copies of its last one.
// A kind that is switched off ([patches] map_icon_*) is left out of all three.
#include "fable_2_pch.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <string>
#include <utility>
#include <vector>

#include <rex/logging/log_category.h>
#include <rex/ppc/context.h>

#include "fable2_config.h"  // which icons are on
#include "game_locales.h"    // the legend's texts (locales.txt)
#include "guest_language.h"  // the game's current language
#include "hotfunc/hud/map_places.h"
#include "hotfunc/hud/map_world.h"
#include "hotfunc/options_row.h"

extern "C" void __imp__LuaLayers_IsLayerActive_82340768(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__ProcessConstructString_82BFD780(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__GuiPresentation_RunLuaString_823F8908(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__GuiElement_SetVisible_823F86F8(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__MapScreen_UpdateQuestMarkers_8240F508(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__MapScreen_PlaceMarker_82410390(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__MapScreen_SetMarkerCorners_82410620(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__MapScreen_FillLegend_8240FA10(PPCContext& ctx, uint8_t* base);

namespace {

using namespace fable2::hudminimap;
using namespace fable2::optionsrow;

constexpr uint32_t kDoorComponent = 62, kFamilyComponent = 136;
constexpr auto kInterval = std::chrono::seconds(1);

// The game's nine demon doors, one to a region: the layer the door's quest (QO900 to QO990) switches
// on when it opens, which the save keeps. The door itself stays in the world, except in Bloodstone,
// where it goes with its quest's own layer once the quest ends: that one needs its place here.
struct Door {
  const char* region;
  const char* open_layer;
  std::array<float, 3> gone_from{};
};
constexpr Door kDoors[] = {
    {"DunecrestNew", "Layer_DemonDoorDC"},
    {"Ravenscar", "Layer_RVSExitToDD"},
    {"Westcliff", "WC_Demondoor_RegionTransition"},
    {"BWSCemetary", "Layer_DemonDoorCem"},
    {"BowerLake", "Layer_BLExitToDD"},
    {"Brightwood", "Layer_DemonDoorOpenBW"},
    {"Wraithmarsh", "Layer_DemonDoorWM"},
    {"FairfaxCastleGardens", "Layer_FF_DemonDoorRegionTransition"},
    {"Bloodstone", "Layer_DemonDoorBloodstone", {338.94f, 269.03f, 51.07f}},
};

struct Kind {
  const char* texture;
  const char* text;  // the legend's, in locales.txt
};
constexpr Kind kKinds[kPlaceKinds] = {
    {"art\\gui\\wheelicons\\minimap\\minimap20.tex", "Game_Map_LockedDemonDoor"},
    {"art\\gui\\wheelicons\\minimap\\minimap21.tex", "Game_Map_OpenDemonDoor"},
    {"art\\gui\\wheelicons\\minimap\\minimap14.tex", "Game_Map_Family"},
};

std::string GuestString(uint32_t handle) {
  std::string s;
  const uint32_t text = Ptr(handle) ? U32(handle) : 0;
  for (uint32_t i = 0; Ptr(text) && i < 128; ++i) {
    const char c = static_cast<char>(U8(text + i));
    if (c == '\0') break;
    s += c;
  }
  return s;
}

bool Same(const std::string& a, const char* b) {
  return std::equal(a.begin(), a.end(), b, b + std::char_traits<char>::length(b), [](char x, char y) {
    return std::tolower(static_cast<unsigned char>(x)) == std::tolower(static_cast<unsigned char>(y));
  });
}

// Whether the kind's icon is switched on ([patches] map_icon_*).
bool IconOn(PlaceKind kind) {
  const auto& config = fable2::config::Get();
  return kind == kLockedDoor ? config.map_icon_locked_doors
         : kind == kOpenDoor ? config.map_icon_open_doors
                             : config.map_icon_family;
}

// --- Finding them -----------------------------------------------------------------------

// Lua's Layers.IsLayerActive. The layer manager is at +4 of the object at +8 of the world.
bool LayerActive(PPCContext& ctx, uint8_t* base, const char* layer) {
  const uint32_t levels = U32(World() + 8), manager = Ptr(levels) ? U32(levels + 4) : 0;
  if (!Ptr(manager)) return false;
  Frame f(ctx);
  const uint32_t name = f.at(0);
  uint32_t i = 0;
  for (; layer[i] != '\0'; ++i) *Mem(name + i) = static_cast<uint8_t>(layer[i]);
  *Mem(name + i) = 0;
  ctx.r3.u64 = manager;
  ctx.r4.u64 = name;
  __imp__LuaLayers_IsLayerActive_82340768(ctx, base);
  return (ctx.r3.u32 & 0xFFu) != 0;
}

std::vector<MapPlace> FindPlaces(PPCContext& ctx, uint8_t* base, uint32_t level) {
  std::vector<MapPlace> out;
  const uint32_t hero = Player1Entity();
  if (!InWorld(hero)) return out;
  const std::vector<EntityId> family = FamilyIds(hero);
  const std::string region = GuestString(U32(U32(level + 4) + 172));
  const Door* door = nullptr;
  for (const Door& d : kDoors) {
    if (Same(region, d.region)) door = &d;
  }
  const PlaceKind state = door != nullptr && LayerActive(ctx, base, door->open_layer) ? kOpenDoor : kLockedDoor;
  const std::array<float, 3> at = Position(ctx, base, hero);
  for (const uint32_t entity : EntitiesNear(at[0], at[1], 1.0e6f)) {
    if (!InWorld(entity)) continue;
    if (Ptr(FindComponent(entity, kDoorComponent))) {
      out.insert(out.begin(), {state, Position(ctx, base, entity)});  // first: the HUD's map has few markers
    } else if (IsOneOf(entity, family) && Alive(entity)) {
      out.push_back({kFamily, Position(ctx, base, entity)});
    }
  }
  const bool found = !out.empty() && out.front().kind != kFamily;
  if (!found && state == kOpenDoor && door->gone_from != std::array<float, 3>{}) {
    out.insert(out.begin(), {kOpenDoor, door->gone_from});
  }
  std::erase_if(out, [](const MapPlace& place) { return !IconOn(place.kind); });
  return out;
}

// --- The pause menu's map ---------------------------------------------------------------

constexpr uint32_t kMarkerTemplate = 0x83497CB8u;  // the QuestGiver marker's name handle
constexpr int kLastRow = 9;                        // the game's own rows in the legend

struct Page {
  uint32_t gui = 0;  // the pause menu's presentation, from the legend, which is filled first
  uint32_t chunk = 0;
  std::array<uint32_t, kPlaceKinds> names{}, images{};  // the rows' path handles
};
Page g_page;

uint32_t FindElement(PPCContext& ctx, uint8_t* base, uint32_t gui, uint32_t path) {
  Frame f(ctx);
  const uint32_t name = f.at(0);
  W32(name, 0);
  ctx.r3.u64 = name;
  ctx.r4.u64 = path;
  __imp__CopyAssign_RefCounted_821F0108(ctx, base);
  ctx.r3.u64 = name;
  ctx.r4.u64 = gui;
  __imp__Gui_FindElement_823F8C30(ctx, base);  // destroys the name handle
  return ctx.r3.u32;
}

// The element's model: *(element+4) is its render record, type 2 at +10. Its texture handle is at
// +512, a changed flag at +548.
uint32_t Model(uint32_t element) {
  const uint32_t record = Ptr(element) ? U32(element + 4) : 0;
  const uint32_t model = Ptr(record) && U8(record + 10) == 2 ? U32(record) : 0;
  return Ptr(model) ? model : 0;
}

// The kinds that get a row in the legend, from the top down.
const std::vector<PlaceKind>& LegendKinds() {
  static const std::vector<PlaceKind> kinds = [] {
    std::vector<PlaceKind> on;
    for (const PlaceKind kind : {kLockedDoor, kOpenDoor, kFamily}) {
      if (IconOn(kind)) on.push_back(kind);
    }
    return on;
  }();
  return kinds;
}

// How much larger than the game's markers the one being placed is drawn.
float g_marker_scale = 1.0f;

// The GUI Lua that copies the legend's last row once per kind in LegendKinds. For Lua, clone() keeps the old name
// and puts the copy last, so it is renamed; the game's own lookup goes by the name given to clone().
std::string LegendChunk() {
  return "local ok, err = pcall(function()\n"
         "local f = getElement('Scene.Layer.Foreground.Pages.Contents.MiniMap.Legend.Fixed')\n"
         "if not f then return end\n"
         "local function last(n) local r for _, c in ipairs(getChildren(f)) do "
         "if getAttribute(c, 'name') == n then r = c end end return r end\n"
         "for i = " + std::to_string(kLastRow + 1) + ", " + std::to_string(kLastRow + LegendKinds().size()) + " do\n"
         "  for _, k in ipairs({'KeyName', 'KeyImage'}) do if not last(k .. i) then\n"
         "    local a, b = last(k .. '" + std::to_string(kLastRow - 1) + "'), last(k .. '" + std::to_string(kLastRow) +
         "')\n"
         "    local ya, yb = getAttribute(a, 'position.y'), getAttribute(b, 'position.y')\n"
         "    clone(b, k .. i, f)\n"
         "    local e = last(k .. '" + std::to_string(kLastRow) + "')\n"
         "    setAttribute(e, 'name', k .. i)\n"
         "    setAttribute(e, 'position.y', yb + (i - " + std::to_string(kLastRow) + ") * (yb - ya))\n"
         "  end end\n"
         "end\n"
         "end)\nif not ok then output('[hud-minimap] ' .. tostring(err)) end\n";
}

bool FillRows(PPCContext& ctx, uint8_t* base, uint32_t gui) {
  const std::string locale = fable2::menu::CurrentGuestLanguage(base);
  const std::vector<PlaceKind>& kinds = LegendKinds();
  for (size_t i = 0; i < kinds.size(); ++i) {
    const uint32_t name = FindElement(ctx, base, gui, g_page.names[i]);
    const uint32_t image = FindElement(ctx, base, gui, g_page.images[i]);
    if (!Ptr(name) || !Ptr(image)) return false;
    SetElementText(ctx, base, gui, g_page.names[i], fable2::menu::ResolveGameTextNarrow(kKinds[kinds[i]].text, locale));
    if (const uint32_t model = Model(image); model != 0) {
      *Mem(model + 548) = 1;
      W32(model + 512, PlaceTexture(ctx, base, kinds[i]));
    }
    for (const uint32_t element : {name, image}) {
      Frame f(ctx);
      ctx.r3.u64 = element;
      ctx.r4.u64 = gui;
      ctx.r5.u64 = 1;
      __imp__GuiElement_SetVisible_823F86F8(ctx, base);
    }
  }
  return true;
}

}  // namespace

// The ids of the hero's spouses and children. The family component has a linked list of households
// at +16 (its end marker is at +20): the spouse's id at +8 of a node, the children's list at +16,
// with an id at +8 of each node (read in PlayerFamily_IsFamilyMember_828259A0, Lua's PlayerFamily.IsFamilyMember).
std::vector<EntityId> fable2::hudminimap::FamilyIds(uint32_t hero) {
  constexpr size_t kMost = 64;  // in case a list is broken
  std::vector<EntityId> ids;
  const auto add = [&ids](uint32_t at) {
    const EntityId id{U32(at), U32(at + 4)};
    if (id != EntityId{}) ids.push_back(id);
  };
  const uint32_t family = FindComponent(hero, kFamilyComponent);
  const uint32_t end = Ptr(family) ? U32(family + 20) : 0;
  if (!Ptr(end)) return ids;
  for (uint32_t home = U32(end); Ptr(home) && home != end && ids.size() < kMost; home = U32(home)) {
    add(home + 8);
    const uint32_t last = U32(home + 20);
    if (!Ptr(last)) continue;
    for (uint32_t child = U32(last); Ptr(child) && child != last && ids.size() < kMost; child = U32(child)) {
      add(child + 8);
    }
  }
  return ids;
}

bool fable2::hudminimap::IsOneOf(uint32_t entity, const std::vector<EntityId>& ids) {
  return !ids.empty() && std::find(ids.begin(), ids.end(), IdOf(entity)) != ids.end();
}

const std::vector<MapPlace>& fable2::hudminimap::Places(PPCContext& ctx, uint8_t* base) {
  static std::vector<MapPlace> places;
  static uint32_t last_level = 0;
  static std::chrono::steady_clock::time_point last;
  const auto now = std::chrono::steady_clock::now();
  const uint32_t level = CurrentLevel();
  if (level == 0) {
    places.clear();
  } else if (level != last_level || now - last >= kInterval) {
    places = FindPlaces(ctx, base, level);
    last = now;
  }
  last_level = level;
  return places;
}

uint32_t fable2::hudminimap::PlaceTexture(PPCContext& ctx, uint8_t* base, PlaceKind kind) {
  static std::array<uint32_t, kPlaceKinds> textures{};
  if (textures[kind] == 0) {
    const uint32_t path = MakePathHandle(ctx, base, kKinds[kind].texture);
    Frame f(ctx);
    ctx.r3.u64 = path;
    __imp__ProcessConstructString_82BFD780(ctx, base);
    textures[kind] = ctx.r3.u32;
  }
  return textures[kind];
}

// r4 = the copy of a model that MapScreen_PlaceMarker_82410390 is about to put on the map. This sets
// its four corners (x and z at +16 and +24, 64 bytes apart) to 10 on each side of the middle, so
// that every marker is 20 wide. Ours get their own size.
extern "C" void MapScreen_SetMarkerCorners_82410620(PPCContext& __restrict ctx, uint8_t* base) {
  const uint32_t model = ctx.r4.u32;
  __imp__MapScreen_SetMarkerCorners_82410620(ctx, base);
  if (g_marker_scale == 1.0f) return;
  for (uint32_t i = 0; i < 4; ++i) {
    for (const uint32_t at : {model + 16 + 64 * i, model + 24 + 64 * i}) WF32(at, F32(at) * g_marker_scale);
  }
}

// r3 = the pause page. The game places its quest markers here, once each time the page opens; ours
// follow. A marker is made from the model of a hidden element, so that one gets our picture for the
// length of the call.
extern "C" void MapScreen_UpdateQuestMarkers_8240F508(PPCContext& __restrict ctx, uint8_t* base) {
  const uint32_t page = ctx.r3.u32;
  __imp__MapScreen_UpdateQuestMarkers_8240F508(ctx, base);
  if (U8(page + 100) == 0) return;  // the map wasn't ready, so the game tries again
  const uint32_t model = Model(FindElement(ctx, base, g_page.gui, kMarkerTemplate));
  if (model == 0) return;
  const uint32_t texture = U32(model + 512);
  const uint8_t changed = U8(model + 548);
  for (const MapPlace& place : Places(ctx, base)) {
    W32(model + 512, PlaceTexture(ctx, base, place.kind));
    *Mem(model + 548) = 1;
    g_marker_scale = PlaceScale(place.kind) / kMarkerScale;
    Frame f(ctx);
    const uint32_t at = (f.at(0) + 15) & ~15u;
    for (uint32_t i = 0; i < 3; ++i) WF32(at + 4 * i, place.at[i]);
    WF32(at + 12, 0.0f);
    ctx.r3.u64 = page;
    ctx.r4.u64 = kMarkerTemplate;
    ctx.r5.u64 = at;
    __imp__MapScreen_PlaceMarker_82410390(ctx, base);
  }
  W32(model + 512, texture);
  *Mem(model + 548) = changed;
  g_marker_scale = 1.0f;
}

// r3 = the pause page, r4 = its presentation, r5 = whether the active quest is in this region. The
// game fills the legend's nine rows, once each time the page opens; ours follow.
extern "C" void MapScreen_FillLegend_8240FA10(PPCContext& __restrict ctx, uint8_t* base) {
  const uint32_t gui = ctx.r4.u32;
  __imp__MapScreen_FillLegend_8240FA10(ctx, base);
  g_page.gui = gui;
  if (g_page.chunk == 0) {
    const std::string rows = "Foreground.Pages.Contents.MiniMap.Legend.Fixed.";
    for (size_t i = 0; i < kPlaceKinds; ++i) {
      const std::string n = std::to_string(kLastRow + 1 + i);
      g_page.names[i] = MakePathHandle(ctx, base, rows + "KeyName" + n);
      g_page.images[i] = MakePathHandle(ctx, base, rows + "KeyImage" + n);
    }
    g_page.chunk = MakePathHandle(ctx, base, LegendChunk());
  }
  if (FillRows(ctx, base, gui)) return;
  {
    Frame f(ctx);
    ctx.r3.u64 = g_page.chunk;
    ctx.r4.u64 = gui;
    __imp__GuiPresentation_RunLuaString_823F8908(ctx, base);
  }
  if (!FillRows(ctx, base, gui)) REXSYS_WARN("[hud-minimap] the legend's extra rows couldn't be made");
}
