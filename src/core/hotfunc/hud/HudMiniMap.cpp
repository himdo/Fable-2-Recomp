// Hand-tuned override
//
// The HUD mini-map (docs/feature/hud_minimap/technical.md): the pause menu's round region map at
// the bottom right of the HUD, with the hero, the dog and the quest markers, whole or zoomed in on
// the hero. [patches] hud_minimap, or Options > Game > Mini-Map.
//
// The game has no such element in its HUD, so this makes one out of a HUD picture:
//   1. The first HUD update after the HUD loads runs a short GUI Lua string in the HUD's
//      presentation (GuiPresentation_RunLuaString_823F8908, as the pause page does from native
//      code). It clones one of the HUD's off-screen icon components into Scene.Layer, and
//      copies its picture once per piece. Being part of the layer, the map fades and hides with
//      the rest of the HUD (g_HUD.Enable / Disable set the layer's opacity).
//   2. Each piece gets its texture natively, the way the pause page sets the region's picture
//      (MapScreen_SetUp_8240DD98: the model's texture handle at +512, changed flag at +548).
//   3. The region's picture, turn and scale come from the game's MinimapInfo def
//      (MapScreen_ReadRegionInfo_82410740), places on it from MapScreen_WorldToMap_8240FFB8, and
//      the markers from MapScreen_UpdateQuestMarkers_8240F508, whose two helpers are overridden
//      below to write the markers down instead of looking for the pause screen's elements.
//   4. Zoomed, the picture is drawn through a stack of strips that stay inside the round frame
//      (ZoomWindow in hud_minimap.h), each showing its part of the texture.
//   5. Demon doors and family members come from MapPlaces.cpp, which also puts them on the pause
//      menu's map.
//   6. Enemies near the hero are red orbs, friendly people pale ones, friendly fighters green ones and
//      the Heroes green ones with a gold rim, all from the game's own mini-map icons. They are looked
//      up on the world's thread (OnWorldUpdate): who they are a few times a second, where they are on
//      every update, or the icons would hop. The rest runs on the thread that updates the HUD.
//   7. The shops' coins are painted into the region's picture. Those parts of it are drawn again over
//      the people and the demon doors (hud_minimap_shops.h).
//   8. Carriage drivers, town criers and travelling traders get a shop's coin instead of an orb
//      (hud_minimap_sellers.h), in the whole region as the shops do.
//   9. The map fades and rises with the gestures at the bottom left (the HUD's dpad element), whose
//      opacity and height are read on every update (Gestures).
#include "fable_2_pch.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstring>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <rex/logging/log_category.h>
#include <rex/ppc/context.h>

#include "fable2_settings.h"
#include "fable2_config.h"  // which icons are on
#include "hotfunc/hud/hud_minimap_world.h"
#include "hotfunc/hud/map_places.h"
#include "hotfunc/hud/map_world.h"
#include "hotfunc/options_row.h"  // Frame, GuestAlloc, MakePathHandle
#include "hud_minimap.h"
#include "hud_minimap_heroes.h"
#include "hud_minimap_sellers.h"
#include "hud_minimap_shops.h"

extern "C" void __imp__Hud_Update_82293568(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__MapScreen_ReadRegionInfo_82410740(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__MapScreen_WorldToMap_8240FFB8(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__MapScreen_UpdateQuestMarkers_8240F508(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__MapScreen_MeasureMap_82410150(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__MapScreen_PlaceMarker_82410390(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__GuiElement_SetPosition_823F7678(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__GuiElement_SetRotation_823F7960(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__GuiElement_SetVisible_823F86F8(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__GuiElement_GetNumber_822844B0(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__GuiPresentation_RunLuaString_823F8908(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__ProcessConstructString_82BFD780(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__Players_GetLocal_821C7D38(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__Player_GetCharacter_82455F20(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__Player_GetDog_8235F3D8(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__Entity_GetForward_821E70C8(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__Faction_GetRelationship_822040D0(PPCContext& ctx, uint8_t* base);

namespace {

namespace hm = fable2::hudminimap;
using namespace fable2::optionsrow;
using hm::Alive;
using hm::CurrentLevel;
using hm::EntitiesNear;
using hm::F32;
using hm::InWorld;
using hm::Position;
using hm::WF32;
using hm::World;

// --- The pieces -----------------------------------------------------------------------

// Places and sizes from the pause menu's screen (art/gui/gameface/pausemainmenu.bgf), measured
// from the map picture's centre; smaller z is nearer.
struct Piece {
  const char* name;
  const char* texture;  // "" = set for each region
  float x, y, z, scale;
  int opacity;
};
constexpr size_t kMarkers = 8;
constexpr size_t kPlaces = 12;  // demon doors and family members
constexpr size_t kFriends = 32;  // people who aren't enemies
constexpr size_t kFighters = 16;  // those of them who can fight
constexpr size_t kEnemies = 16;
constexpr size_t kHeroes = 6;  // Hammer, Garth, Reaver and Theresa
constexpr size_t kSellers = 12;  // carriage drivers, town criers and travelling traders
constexpr size_t kCoins = hm::kMostShops * hm::kCoinParts;  // the shops'
enum : size_t {
  kMap, kRing, kGlass, kNorth, kDog, kHero,
  kFirstMarker,
  kFirstPlace = kFirstMarker + kMarkers,
  kFirstFriend = kFirstPlace + kPlaces,
  kFirstFighter = kFirstFriend + kFriends,
  kFirstEnemy = kFirstFighter + kFighters,
  kFirstHero = kFirstEnemy + kEnemies,
  kFirstSeller = kFirstHero + kHeroes,
  kFirstWindow = kFirstSeller + kSellers,  // from here on, pieces that show a part of the region's picture
  kFirstBack = kFirstWindow + hm::kWindows,
  kFirstCoin = kFirstBack + hm::kWindows,
  kPieces = kFirstCoin + kCoins
};
constexpr Piece kFixed[] = {
    {"Map", "", 0.0f, 0.0f, 0.0f, 3.5f, 100},
    {"Ring", "art\\gui\\frames\\received_item_circle.tex", 1.06f, -1.43f, -1.0f, 3.9f, 100},
    {"Glass", "art\\gui\\frames\\maphighlight.tex", 3.92f, 45.71f, -2.0f, 2.56f, 50},
    {"North", "art\\gui\\frames\\mapkeystonenorth.tex", -2.0f, 178.0f, -3.0f, 0.64f, 100},
    {"Dog", "art\\gui\\wheelicons\\minimap\\minimap11.tex", 0.0f, 0.0f, -3.5f, 0.3f, 100},
    {"Hero", "art\\gui\\wheelicons\\minimap\\minimap16.tex", 0.0f, 0.0f, -4.0f, 0.3f, 100},
};
// The layers, from the bottom up. The dog and the player's arrow (kFixed) are above them all.
constexpr float kFriendZ = -3.05f;
constexpr float kFighterZ = -3.06f;
constexpr float kHeroZ = -3.07f;
constexpr float kDoorZ = -3.08f;
constexpr float kShopZ = -3.09f;
// The region's picture is solid, and the game draws solid pieces before those with see-through parts,
// such as the orbs, whatever their z (in game). Just below 100 the coins count as see-through too.
constexpr float kCoinOpacity = 99.0f;
constexpr float kSellerZ = -3.1f;
constexpr float kFamilyZ = -3.12f;
constexpr float kMarkerZ = -3.15f;
constexpr float kEnemyZ = -3.2f;
constexpr const char* kEnemyTexture = "art\\gui\\wheelicons\\minimap\\minimap7.tex";   // a red orb
constexpr const char* kFriendTexture = "art\\gui\\wheelicons\\minimap\\minimap9.tex";  // a pale orb
constexpr const char* kFighterTexture = "art\\gui\\wheelicons\\minimap\\minimap4.tex";  // a green orb
constexpr const char* kHeroTexture = "art\\gui\\wheelicons\\minimap\\minimap6.tex";    // green, gold rim
constexpr const char* kCoinTextures[hm::kCoinKinds] = {
    "art\\gui\\wheelicons\\minimap\\minimap22.tex",  // red: weapons
    "art\\gui\\wheelicons\\minimap\\minimap23.tex",  // green: appearance
    "art\\gui\\wheelicons\\minimap\\minimap24.tex",  // blue: the rest
};
constexpr const char* kTexturePath = ".Material4019.icon_level_exit";  // the texture in every copy
// What the zoomed map leaves open past the region's edge is filled with one colour: a point of the
// frame's dark inner rim. (A tint on the material, diffuse.r / g / b, does nothing here.)
constexpr hm::Point kBackPoint{0.5f - 171.0f / 390.0f, 0.5f};
constexpr float kBackZ = 0.5f;
constexpr uint32_t kScriptWait = 600;  // updates; the HUD's script normally runs within a few
constexpr uint32_t kAskEvery = 30;     // updates between two runs of the script
constexpr uint32_t kSettle = 4;        // updates; what is set before the slide starts is lost
constexpr float kProjectionSize = 240.0f;  // what the pause menu passes for the hero and the dog

// The three marker elements of the pause menu: their name handles, and their pictures (read in game:
// the picture names in pausemainmenu.bgf, minimap2 and minimap4, are out of date).
struct MarkerKind {
  uint32_t name;
  const char* texture;
};
constexpr MarkerKind kKinds[] = {
    {0x83497CB0u, "art\\gui\\wheelicons\\minimap\\minimap1.tex"},   // Quest: the current one, a gold seal
    {0x83497CB4u, "art\\gui\\wheelicons\\minimap\\minimap17.tex"},  // QuestExit
    {0x83497CB8u, "art\\gui\\wheelicons\\minimap\\minimap3.tex"},   // QuestGiver: other quests, a green seal
};

std::string PieceName(size_t i) {
  if (i < kFirstMarker) return kFixed[i].name;
  if (i < kFirstPlace) return "Marker" + std::to_string(i - kFirstMarker + 1);
  if (i < kFirstFriend) return "Place" + std::to_string(i - kFirstPlace + 1);
  if (i < kFirstEnemy) return "Friend" + std::to_string(i - kFirstFriend + 1);
  if (i < kFirstHero) return "Enemy" + std::to_string(i - kFirstEnemy + 1);
  if (i < kFirstSeller) return "Lead" + std::to_string(i - kFirstHero + 1);  // "Hero" is the player's arrow
  if (i < kFirstWindow) return "Seller" + std::to_string(i - kFirstSeller + 1);
  if (i < kFirstBack) return "Zoom" + std::to_string(i - kFirstWindow + 1);
  if (i < kFirstCoin) return "Back" + std::to_string(i - kFirstBack + 1);
  return "Coin" + std::to_string(i - kFirstCoin + 1);
}

// The GUI Lua that makes the pieces. For Lua, clone() keeps the old name and puts the copy last, so
// each copy is the last child with that name (as on the options pages) and gets renamed. The game's
// own lookup (Gui_FindElement_823F8C30) goes by the name given to clone(). The component's own
// picture can't be a piece: its slides set its size. Made in one go while the HUD loads; later the
// parked component lists nothing in it until it is started, so the first run only does that.
std::string BuildChunk() {
  std::string s =
      "local ok, err = pcall(function()\n"
      "local function last(p, n) local r for _, c in ipairs(getChildren(p)) do "
      "if getAttribute(c, 'name') == n then r = c end end return r end\n"
      "local layer = getElement('Scene.Layer')\n"
      "local src = getElement('Scene.Layer.HenchmanOffScreenWorldIcon')\n"
      "local m = layer and last(layer, 'HudMiniMap')\n"
      "if layer and src and not m and clone(src, 'HudMiniMap', layer) then\n"
      "  m = last(layer, 'HenchmanOffScreenWorldIcon')\n"
      "  setAttribute(m, 'name', 'HudMiniMap')\n"
      "  setAttribute(m, 'position.z', 0) setAttribute(m, 'opacity', 100)\n"
      "  local s = " + std::to_string(hm::kScale) + "\n"
      "  setAttribute(m, 'scale.x', s) setAttribute(m, 'scale.y', s)\n"
      "end\n"
      "if not m then return end\n"
      "local contents = last(m, 'Contents')\n"
      "local icon = contents and last(contents, 'Icon')\n"
      "if not icon then goToSlide(m, 3) return end\n"
      "if not last(icon, 'Map') then\n"
      "  local title = last(contents, 'Title') if title then setAttribute(title, 'opacity', 0) end\n"
      "  setAttribute(icon, 'position.y', 0) setAttribute(icon, 'opacity', 100)\n"
      "  local function piece(n, x, y, z, k, o)\n"
      "    clone(last(icon, 'ImageModel'), n, icon) setAttribute(last(icon, 'ImageModel'), 'name', n)\n"
      "    local e = last(icon, n)\n"
      "    setAttribute(e, 'position.x', x) setAttribute(e, 'position.y', y) setAttribute(e, 'position.z', z)\n"
      "    setAttribute(e, 'scale.x', k) setAttribute(e, 'scale.y', k) setAttribute(e, 'opacity', o)\n"
      "  end\n";
  const auto add = [&s](const std::string& n, float x, float y, float z, float k, int o) {
    s += "  piece('" + n + "', " + std::to_string(x) + ", " + std::to_string(y) + ", " + std::to_string(z) + ", " +
         std::to_string(k) + ", " + std::to_string(o) + ")\n";
  };
  for (const Piece& p : kFixed) add(p.name, p.x, p.y, p.z, p.scale, p.opacity);
  // The component stays empty until it is sent to a slide. The game's icons use "Fade In" (1), "Fade
  // Out" (2) and so on; "NonClamped" (3) keeps the picture up without an animation.
  const char* start = "  setAttribute(last(icon, 'ImageModel'), 'opacity', 0)\n  goToSlide(m, 3)\n";
  for (size_t i = kFirstMarker; i < kFirstPlace; ++i) add(PieceName(i), 0, 0, kMarkerZ, hm::kMarkerScale, 100);
  for (size_t i = kFirstPlace; i < kFirstFriend; ++i) add(PieceName(i), 0, 0, kDoorZ, hm::kDoorScale, 100);
  for (size_t i = kFirstFriend; i < kFirstFighter; ++i) add(PieceName(i), 0, 0, kFriendZ, hm::kOrbScale, 100);
  for (size_t i = kFirstFighter; i < kFirstEnemy; ++i) add(PieceName(i), 0, 0, kFighterZ, hm::kOrbScale, 100);
  for (size_t i = kFirstEnemy; i < kFirstHero; ++i) add(PieceName(i), 0, 0, kEnemyZ, hm::kOrbScale, 100);
  for (size_t i = kFirstHero; i < kFirstSeller; ++i) add(PieceName(i), 0, 0, kHeroZ, hm::kHeroScale, 100);
  for (size_t i = kFirstSeller; i < kFirstWindow; ++i) add(PieceName(i), 0, 0, kSellerZ, hm::kCoinScale, 100);
  for (size_t i = kFirstWindow; i < kFirstCoin; ++i) add(PieceName(i), 0, 0, i < kFirstBack ? 0 : kBackZ, 1, 100);
  for (size_t i = kFirstCoin; i < kPieces; ++i) add(PieceName(i), 0, 0, kShopZ, 1, 0);
  // An error shows in the log with fit_window_ui_log on (fable2_fit_window_ui.h).
  return s + start + "end\nend)\nif not ok then output('[hud-minimap] ' .. tostring(err)) end\n";
}

// The gestures at the bottom left. A pause fades the first, a subtitle raises the second, the HUD's
// start moves the third, and the game fades the last in and out.
constexpr const char* kGestures[] = {"dpad", "dpad.dpad", "dpad.dpad.dpadmenu", "dpad.dpad.dpadmenu.group"};
constexpr float kGesturesY = -260.0f;  // where the first one is at rest

// What the game shows in the same corner; the map makes way for it. Their opacity is 0 while they
// are off (in game).
constexpr const char* kCornerUsers[] = {
    "wheelmenu.Buttons",                    // the expression wheel's Accept / Back
    "CornerBox.CornerBox.CornerBox.Group",  // the trade box: item, needed, in stock
};

// --- State (the HUD's thread only) ------------------------------------------------------

struct State {
  uint32_t root_path = 0;                      // guest name handles, made once
  uint32_t group_path = 0;
  std::array<uint32_t, std::size(kCornerUsers)> corner_paths{};
  std::array<uint32_t, std::size(kGestures)> gesture_paths{};
  std::array<uint32_t, kPieces> paths{};
  std::array<uint32_t, kPieces - kFirstWindow> window_paths{};  // the strips' and coins' textures
  std::array<uint32_t, std::size(kFixed)> texture_paths{};
  std::array<uint32_t, std::size(kKinds)> kind_paths{};
  uint32_t enemy_path = 0, friend_path = 0, fighter_path = 0, hero_path = 0;
  std::array<uint32_t, hm::kCoinKinds> coin_paths{};
  uint32_t chunk = 0;                          // the script, as a string handle
  uint32_t page = 0;                           // stands in for the pause page object

  uint32_t gui = 0;                            // the HUD presentation the elements are in
  uint32_t failed_gui = 0;                     // a presentation the pieces couldn't be made in
  uint32_t asked_gui = 0;                      // the presentation the script was given to
  uint32_t waited = 0;                         // updates since then
  uint32_t settling = 0;                       // updates since the elements appeared
  uint32_t root = 0;                           // the component's element: placed on the screen
  uint32_t group = 0;                          // the group with the pieces: its opacity is the map's
  std::array<uint32_t, kPieces> elements{};
  std::array<uint32_t, kPieces - kFirstWindow> window_textures{};
  std::array<int8_t, kPieces> shown{};         // -1 = not set yet
  std::array<float, kPieces> scales{};         // of the icons, 0 = not set yet
  float group_opacity = -1;                    // 0-100, -1 = not set yet
  float fade = 0;                              // 0-1, see FadeStep
  float coins_grown = 0;                       // how much larger the coins were last drawn
  std::chrono::steady_clock::time_point last_update;
  std::array<uint32_t, std::size(kFixed)> textures{};
  std::array<uint32_t, std::size(kKinds)> kind_textures{};
  uint32_t enemy_texture = 0, friend_texture = 0, fighter_texture = 0, hero_texture = 0;
  std::array<uint32_t, hm::kCoinKinds> coin_textures{};

  uint32_t level = 0;                          // the region the info below is for
  uint32_t ticks = 0;
};
State g;

// The page fields MapScreen_WorldToMap_8240FFB8 reads, at the pause page's offsets.
constexpr uint32_t kPageExtent = 52, kPageCentre = 64, kPageDegrees = 84, kPageIconRotation = 216,
                   kPageIconOffset = 224, kPageIconScale = 240, kPageHasMap = 244, kPageTexture = 304,
                   kPageSize = 512;

struct Marker {
  size_t kind;
  float x, y, z;
};
thread_local bool t_capture = false;  // the two overrides at the end write markers down
std::vector<Marker> g_markers;

// The groups of people with icons of their own.
enum Group : size_t { kEnemyGroup, kFriendGroup, kFighterGroup, kHeroGroup, kSellerGroup, kFamilyGroup, kGroups };
constexpr std::array<size_t, kGroups> kMost = {kEnemies, kFriends, kFighters, kHeroes, kSellers, kPlaces};

// What the world's thread found, for the HUD's.
struct Creatures {
  std::mutex mutex;
  uint32_t level = 0;  // the region they are in
  struct Shown {
    std::array<float, 3> at;
    hm::CoinKind coin;  // a seller's
  };
  // One for each icon of the group; empty ones aren't used.
  using Groups = std::array<std::vector<std::optional<Shown>>, kGroups>;
  Groups groups;
};
Creatures g_creatures;
std::atomic<bool> g_map_on_screen{false};

// --- Guest calls ----------------------------------------------------------------------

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

void SetVec(PPCContext& ctx, uint8_t* base, void (*set)(PPCContext&, uint8_t*), uint32_t element, uint32_t gui,
            float x, float y, float z) {
  if (!Ptr(element)) return;
  Frame f(ctx);
  ctx.r3.u64 = element;
  ctx.r4.u64 = gui;
  ctx.f1.f64 = x;
  ctx.f2.f64 = y;
  ctx.f3.f64 = z;
  set(ctx, base);
}

void SetShown(PPCContext& ctx, uint8_t* base, uint32_t element, uint32_t gui, int8_t& now, bool shown) {
  if (now == static_cast<int8_t>(shown) || !Ptr(element)) return;
  now = shown;
  Frame f(ctx);
  ctx.r3.u64 = element;
  ctx.r4.u64 = gui;
  ctx.r5.u64 = shown;
  __imp__GuiElement_SetVisible_823F86F8(ctx, base);
}

// Sets one of an element's attributes, the way GuiElement_SetOpacity_823F8510 sets the opacity. `hash` is the
// address of the attribute's name hash.
void SetNumber(PPCContext& ctx, uint8_t* base, uint32_t element, uint32_t gui, uint32_t hash, float value) {
  if (!Ptr(element)) return;
  Frame f(ctx);
  ctx.r3.u64 = gui;
  const uint32_t get = U32(U32(gui) + 32);
  REX_CALL_INDIRECT_FUNC(get);
  const uint32_t elements = ctx.r3.u32;
  if (!Ptr(elements)) return;
  ctx.r3.u64 = elements;
  ctx.r4.u64 = element;
  ctx.r5.u64 = U32(hash);
  ctx.r6.u64 = std::bit_cast<uint32_t>(value);
  const uint32_t set = U32(U32(elements) + 72);
  REX_CALL_INDIRECT_FUNC(set);
}
constexpr uint32_t kOpacity = 0x834BE200u, kPositionY = 0x834BE208u;
constexpr uint32_t kScaleX = 0x834BE21Cu, kScaleY = 0x834BE220u;
// The game passes only these four on to a texture (GuiTexture_ApplyScaleAndPivot_82815E00); it has
// positionu / positionv and rotationuv too, but they do nothing.
constexpr uint32_t kScaleU = 0x834BE2D8u, kScaleV = 0x834BE2DCu, kPivotU = 0x834BE2E0u, kPivotV = 0x834BE2E4u;

uint32_t LoadTexture(PPCContext& ctx, uint8_t* base, uint32_t path) {
  Frame f(ctx);
  ctx.r3.u64 = path;
  __imp__ProcessConstructString_82BFD780(ctx, base);
  return ctx.r3.u32;
}

// As the pause page sets the region's picture: *(element+4) is the element's render record; type
// 2 is a model, with its texture handle at +512 and a changed flag at +548.
void SetTexture(uint32_t element, uint32_t texture) {
  if (!Ptr(element) || texture == 0) return;
  const uint32_t record = U32(element + 4);
  if (!Ptr(record) || U8(record + 10) != 2) return;
  const uint32_t model = U32(record);
  if (!Ptr(model) || U32(model + 512) == texture) return;
  *Mem(model + 548) = 1;
  W32(model + 512, texture);
}

hm::Point Project(PPCContext& ctx, uint8_t* base, const std::array<float, 3>& world) {
  Frame f(ctx);
  const uint32_t out = f.at(0), pos = f.at(0x20);
  for (uint32_t i = 0; i < 3; ++i) WF32(pos + 4 * i, world[i]);
  WF32(pos + 12, 0.0f);
  ctx.r3.u64 = out;
  ctx.r4.u64 = g.page;
  ctx.r5.u64 = pos;
  ctx.f1.f64 = kProjectionSize;
  __imp__MapScreen_WorldToMap_8240FFB8(ctx, base);
  return {F32(out), F32(out + 8)};
}

// One of an element's attributes, as GuiElement_SetVisible_823F86F8 reads the opacity. `hash` as
// for SetNumber. 0 if it can't be read.
float Number(PPCContext& ctx, uint8_t* base, uint32_t element, uint32_t hash) {
  if (!Ptr(element)) return 0.0f;
  Frame f(ctx);
  const uint32_t out = f.at(0);
  WF32(out, 0.0f);
  ctx.r3.u64 = element;
  ctx.r4.u64 = U32(hash);
  ctx.r5.u64 = out;
  __imp__GuiElement_GetNumber_822844B0(ctx, base);
  return (ctx.r3.u32 & 0xFFu) != 0 ? F32(out) : 0.0f;
}

// How much of the corner the game leaves to the map: 0 while it shows something there itself, 1
// while it doesn't, and in between while that fades.
float CornerFree(PPCContext& ctx, uint8_t* base, uint32_t gui) {
  float taken = 0;
  for (const uint32_t path : g.corner_paths) {
    if (path != 0) taken = std::max(taken, Number(ctx, base, FindElement(ctx, base, gui, path), kOpacity));
  }
  return 1.0f - std::clamp(taken / 100.0f, 0.0f, 1.0f);
}

// What the gestures at the bottom left look like now.
struct Gestures {
  float frame = 1;  // opacity (0-1) without the last element's: what hides them even if they have
                    // something to offer
  float group = 0;  // the last element's
  float rise = 0;   // how much higher than usual they are
};
Gestures ReadGestures(PPCContext& ctx, uint8_t* base, uint32_t gui) {
  Gestures now;
  for (size_t i = 0; i < std::size(kGestures); ++i) {
    const uint32_t element = FindElement(ctx, base, gui, g.gesture_paths[i]);
    const float opacity = std::clamp(Number(ctx, base, element, kOpacity) / 100.0f, 0.0f, 1.0f);
    if (i + 1 == std::size(kGestures)) {
      now.group = opacity;
      break;
    }
    now.frame *= opacity;
    now.rise += Number(ctx, base, element, kPositionY) - (i == 0 ? kGesturesY : 0.0f);
  }
  return now;
}

// The game's screen fade (ScreenFade_Start_823B3E00 starts one, GUI.FadeScreenOut / FadeScreenIn among others):
// progress at +0, and the colours it goes from and to at +8 and +12, opacity last.
hm::ScreenFade ReadScreenFade() {
  const uint32_t fade = U32(U32(0x834968A4u) + 64);
  if (!Ptr(fade)) return {};
  return {U8(fade + 11), U8(fade + 15), F32(fade)};
}

void SetGroupOpacity(PPCContext& ctx, uint8_t* base, uint32_t gui, float opacity) {
  if (opacity == g.group_opacity || !Ptr(g.group)) return;
  g.group_opacity = opacity;
  SetNumber(ctx, base, g.group, gui, kOpacity, opacity);
}

// --- Making the elements ----------------------------------------------------------------

bool MakeGuestData(PPCContext& ctx, uint8_t* base) {
  if (g.page != 0) return true;
  const uint32_t block = GuestAlloc(ctx, base, kPageSize + 16);
  if (!Ptr(block)) return false;
  g.root_path = MakePathHandle(ctx, base, "HudMiniMap");
  g.chunk = MakePathHandle(ctx, base, BuildChunk());
  g.group_path = MakePathHandle(ctx, base, "HudMiniMap.Contents.Icon");
  bool ok = g.root_path != 0 && g.group_path != 0 && g.chunk != 0;
  for (size_t i = 0; i < kPieces; ++i) {
    g.paths[i] = MakePathHandle(ctx, base, "HudMiniMap.Contents.Icon." + PieceName(i));
    ok = ok && g.paths[i] != 0;
  }
  for (size_t i = 0; i < g.window_paths.size(); ++i) {
    g.window_paths[i] =
        MakePathHandle(ctx, base, "HudMiniMap.Contents.Icon." + PieceName(kFirstWindow + i) + kTexturePath);
    ok = ok && g.window_paths[i] != 0;
  }
  for (size_t i = 0; i < std::size(kFixed); ++i) {
    if (kFixed[i].texture[0] != '\0') g.texture_paths[i] = MakePathHandle(ctx, base, kFixed[i].texture);
  }
  for (size_t i = 0; i < std::size(kCornerUsers); ++i) g.corner_paths[i] = MakePathHandle(ctx, base, kCornerUsers[i]);
  for (size_t i = 0; i < std::size(kGestures); ++i) {
    g.gesture_paths[i] = MakePathHandle(ctx, base, kGestures[i]);
    ok = ok && g.gesture_paths[i] != 0;
  }
  for (size_t i = 0; i < std::size(kKinds); ++i) g.kind_paths[i] = MakePathHandle(ctx, base, kKinds[i].texture);
  g.enemy_path = MakePathHandle(ctx, base, kEnemyTexture);
  g.friend_path = MakePathHandle(ctx, base, kFriendTexture);
  g.fighter_path = MakePathHandle(ctx, base, kFighterTexture);
  g.hero_path = MakePathHandle(ctx, base, kHeroTexture);
  for (size_t i = 0; i < hm::kCoinKinds; ++i) g.coin_paths[i] = MakePathHandle(ctx, base, kCoinTextures[i]);
  if (!ok) return false;
  g.page = (block + 15) & ~15u;
  std::memset(Mem(g.page), 0, kPageSize);
  return true;
}

// The map's elements in this HUD. During play GuiPresentation_RunLuaString_823F8908 only queues the
// script (byte 100 of the GUI root is 0), and the script may first have to start the component, so
// it is given again every kAskEvery updates until every piece is there. The component is looked up
// every time: a new HUD (another save, a co-op guest) doesn't have it.
bool EnsureElements(PPCContext& ctx, uint8_t* base, uint32_t gui) {
  if (gui == g.failed_gui) return false;
  const uint32_t root = FindElement(ctx, base, gui, g.root_path);
  if (Ptr(root) && root == g.root && gui == g.gui) return true;
  g.root = 0;
  if (gui != g.asked_gui) {
    g.asked_gui = gui;
    g.waited = 0;
    g.settling = 0;
  }
  g.group = Ptr(root) ? FindElement(ctx, base, gui, g.group_path) : 0;
  bool ok = Ptr(g.group);
  std::string missing = ok ? "" : "HudMiniMap";
  for (size_t i = 0; ok && i < kPieces; ++i) {
    g.elements[i] = FindElement(ctx, base, gui, g.paths[i]);
    ok = Ptr(g.elements[i]);
    if (!ok) missing = PieceName(i);
  }
  for (size_t i = 0; ok && i < g.window_textures.size(); ++i) {
    g.window_textures[i] = FindElement(ctx, base, gui, g.window_paths[i]);
    ok = Ptr(g.window_textures[i]);
    if (!ok) missing = PieceName(kFirstWindow + i) + kTexturePath;
  }
  if (!ok) {
    g.settling = 0;
    if (g.waited >= kScriptWait) {
      g.failed_gui = gui;
      g.group_opacity = -1;
      SetGroupOpacity(ctx, base, gui, 0);
      REXSYS_WARN("[hud-minimap] the map's elements couldn't be made in HUD {:08X} ({} is missing): no mini-map", gui,
                  missing);
      return false;
    }
    if (g.waited++ % kAskEvery == 0) {
      Frame f(ctx);
      ctx.r3.u64 = g.chunk;
      ctx.r4.u64 = gui;
      __imp__GuiPresentation_RunLuaString_823F8908(ctx, base);
    }
    return false;
  }
  if (++g.settling < kSettle) return false;
  g.asked_gui = 0;
  g.root = root;
  g.gui = gui;
  g.group_opacity = -1;
  g.fade = 0;
  g.shown.fill(-1);
  g.scales.fill(0);
  g.failed_gui = 0;
  g.level = 0;  // read the region again
  for (size_t i = 0; i < std::size(kFixed); ++i) {
    if (g.texture_paths[i] != 0) g.textures[i] = LoadTexture(ctx, base, g.texture_paths[i]);
  }
  for (size_t i = 0; i < std::size(kKinds); ++i) g.kind_textures[i] = LoadTexture(ctx, base, g.kind_paths[i]);
  g.enemy_texture = LoadTexture(ctx, base, g.enemy_path);
  g.friend_texture = LoadTexture(ctx, base, g.friend_path);
  g.fighter_texture = LoadTexture(ctx, base, g.fighter_path);
  g.hero_texture = LoadTexture(ctx, base, g.hero_path);
  for (size_t i = 0; i < hm::kCoinKinds; ++i) g.coin_textures[i] = LoadTexture(ctx, base, g.coin_paths[i]);
  REXSYS_INFO("[hud-minimap] ready in HUD {:08X}", gui);
  return true;
}

// --- What to show ---------------------------------------------------------------------

void ReadRegion(PPCContext& ctx, uint8_t* base, uint32_t level) {
  std::memset(Mem(g.page), 0, kPageSize);
  const uint32_t bounds = U32(level + 4) + 152;
  const auto edge = [bounds](uint32_t off) { return static_cast<int32_t>(U32(bounds + off)); };
  const int32_t width = edge(8) - edge(0), height = edge(12) - edge(4);
  WF32(g.page + kPageExtent, static_cast<float>(width > height ? width : height));
  Frame f(ctx);
  ctx.r3.u64 = g.page;
  ctx.r4.u64 = g.page + kPageTexture;
  ctx.r5.u64 = g.page + kPageDegrees;
  ctx.r6.u64 = g.page + kPageIconRotation;
  ctx.r7.u64 = g.page + kPageIconOffset;
  ctx.r8.u64 = g.page + kPageIconScale;
  ctx.r9.u64 = g.page + kPageHasMap;
  __imp__MapScreen_ReadRegionInfo_82410740(ctx, base);
}

void ReadMarkers(PPCContext& ctx, uint8_t* base) {
  g_markers.clear();
  t_capture = true;
  {
    Frame f(ctx);
    ctx.r3.u64 = g.page;
    __imp__MapScreen_UpdateQuestMarkers_8240F508(ctx, base);
  }
  t_capture = false;
}

// --- Enemies and friendly people (the world's thread) -----------------------------------

constexpr uint32_t kFactionComponent = 133;
// CECGossip: all people have it, also Hammer, Garth and Reaver, who aren't villagers (type 26).
// Animals, the dog and monsters don't.
constexpr uint32_t kGossipComponent = 155;
// CECBlock: a person who can parry, so one who fights: guards, sheriffs, bodyguards, thugs. Townspeople,
// monks and children don't have it (children do have CECCombatTalk, type 101).
constexpr uint32_t kBlockComponent = 119;
constexpr uint32_t kVillagerComponent = 26;  // the job is at +156 (read by Lua's Villager.GetOccupation)
constexpr uint32_t kShopComponent = 124;     // a seller's own shop; its database row is at +28 (in game)
constexpr uint32_t kTemplate = 28;            // in an entity: the database row it was made from
constexpr int32_t kRegardsAsEnemy = 4;       // Faction_GetRelationship_822040D0
constexpr float kCreatureRange = 60.0f;      // world units from the hero
constexpr auto kCreatureInterval = std::chrono::milliseconds(200);
constexpr auto kSellerInterval = std::chrono::seconds(1);
constexpr float kWholeRegion = 100000.0f;

enum class Creature { kNone, kEnemy, kFriend, kFighter, kHero, kSeller };

std::optional<hm::CoinKind> CoinOf(uint32_t entity) {
  const uint32_t villager = FindComponent(entity, kVillagerComponent);
  if (!Ptr(villager)) return std::nullopt;
  const uint32_t shop = FindComponent(entity, kShopComponent);
  return hm::SellerCoin(U32(villager + 156), Ptr(shop) ? U32(shop + 28) : 0);
}

// Alive and not a player. An enemy's faction regards the hero as one: the test the difficulty's
// enemy health makes (Difficulty.cpp), and Lua's Faction.IsMyEnemy. The other people are friends,
// four of them Heroes (hud_minimap_heroes.h), and some get a shop's coin (hud_minimap_sellers.h).
Creature KindOf(PPCContext& ctx, uint8_t* base, uint32_t entity, uint32_t hero) {
  if (entity == hero || !InWorld(entity) || Ptr(FindComponent(entity, kPlayerComponent))) return Creature::kNone;
  const uint32_t faction = FindComponent(entity, kFactionComponent);
  if (!Ptr(faction) || !Alive(entity)) return Creature::kNone;
  Frame f(ctx);
  ctx.r3.u64 = faction;
  ctx.r4.u64 = hero;
  __imp__Faction_GetRelationship_822040D0(ctx, base);
  if (ctx.r3.s32 == kRegardsAsEnemy) return Creature::kEnemy;
  if (hm::IsHeroTemplate(U32(entity + kTemplate))) return Creature::kHero;
  if (CoinOf(entity)) return Creature::kSeller;
  if (!Ptr(FindComponent(entity, kGossipComponent))) return Creature::kNone;
  return Ptr(FindComponent(entity, kBlockComponent)) ? Creature::kFighter : Creature::kFriend;
}

// Whether the group's icon is switched on ([patches] map_icon_*).
bool IconOn(Group group) {
  const auto& config = fable2::config::Get();
  switch (group) {
    case kEnemyGroup: return config.map_icon_enemies;
    case kFriendGroup: return config.map_icon_people;
    case kFighterGroup: return config.map_icon_fighters;
    case kHeroGroup: return config.map_icon_heroes;
    case kSellerGroup: return config.map_icon_sellers;
    case kFamilyGroup: return config.map_icon_family;
    default: return false;
  }
}

// Who has which icon. Only the world's thread uses it.
struct Tracked {
  uint32_t level = 0;
  std::array<std::vector<hm::EntityId>, kGroups> ids;
  std::vector<std::pair<hm::EntityId, hm::CoinKind>> coins;  // the sellers'
};
Tracked g_tracked;

using Found = std::vector<std::pair<float, hm::EntityId>>;  // the distance and who

// The nearest of them get the group's icons.
void Track(Group group, Found& found) {
  std::sort(found.begin(), found.end());
  std::vector<hm::EntityId> nearest;
  for (size_t i = 0; i < std::min(found.size(), kMost[group]); ++i) nearest.push_back(found[i].second);
  g_tracked.ids[group].resize(kMost[group]);
  hm::AssignSlots(g_tracked.ids[group], nearest);
}

void FindCreatures(PPCContext& ctx, uint8_t* base) {
  std::array<Found, kGroups> found;
  const uint32_t hero = Player1Entity(), level = CurrentLevel();
  if (InWorld(hero) && level != 0) {
    const std::array<float, 3> at = Position(ctx, base, hero);
    const std::vector<hm::EntityId> family = hm::FamilyIds(hero);  // they have their own icon
    for (const uint32_t entity : EntitiesNear(at[0], at[1], kCreatureRange)) {
      const Creature kind = KindOf(ctx, base, entity, hero);
      if (kind == Creature::kNone || kind == Creature::kSeller) continue;
      if ((kind == Creature::kFriend || kind == Creature::kFighter) && hm::IsOneOf(entity, family)) continue;
      const Group group = kind == Creature::kEnemy     ? kEnemyGroup
                          : kind == Creature::kHero    ? kHeroGroup
                          : kind == Creature::kFighter ? kFighterGroup
                                                       : kFriendGroup;
      if (!IconOn(group)) continue;
      const std::array<float, 3> place = Position(ctx, base, entity);
      const float distance = std::hypot(place[0] - at[0], place[1] - at[1]);
      if (distance > kCreatureRange) continue;
      found[group].emplace_back(distance, hm::IdOf(entity));
    }
  }
  for (const Group group : {kEnemyGroup, kFriendGroup, kFighterGroup, kHeroGroup}) Track(group, found[group]);
}

// The sellers and the family in the whole region. That is a longer search, so it runs once a second.
void FindSellersAndFamily(PPCContext& ctx, uint8_t* base) {
  Found sellers, relatives;
  g_tracked.coins.clear();
  const uint32_t hero = Player1Entity(), level = CurrentLevel();
  if (InWorld(hero) && level != 0) {
    const std::array<float, 3> at = Position(ctx, base, hero);
    const std::vector<hm::EntityId> family = hm::FamilyIds(hero);
    for (const uint32_t entity : EntitiesNear(at[0], at[1], kWholeRegion)) {
      if (!InWorld(entity)) continue;
      const bool relative = hm::IsOneOf(entity, family);
      if (!IconOn(relative ? kFamilyGroup : kSellerGroup)) continue;
      const auto coin = relative ? std::nullopt : CoinOf(entity);
      if (relative ? !Alive(entity) : !coin || KindOf(ctx, base, entity, hero) != Creature::kSeller) continue;
      const std::array<float, 3> place = Position(ctx, base, entity);
      (relative ? relatives : sellers)
          .emplace_back(std::hypot(place[0] - at[0], place[1] - at[1]), hm::IdOf(entity));
      if (coin) g_tracked.coins.emplace_back(hm::IdOf(entity), *coin);
    }
  }
  Track(kSellerGroup, sellers);
  Track(kFamilyGroup, relatives);
}

// Where everyone with an icon is now, for the HUD's thread.
void FollowCreatures(PPCContext& ctx, uint8_t* base) {
  Creatures::Groups groups;
  for (size_t group = 0; group < kGroups; ++group) {
    for (const hm::EntityId id : g_tracked.ids[group]) {
      auto& shown = groups[group].emplace_back();
      const uint32_t entity = hm::EntityById(ctx, base, id);
      if (!InWorld(entity)) continue;
      shown = {Position(ctx, base, entity), hm::kOtherCoin};
      for (const auto& [seller, coin] : g_tracked.coins) {
        if (seller == id) shown->coin = coin;
      }
    }
  }
  const std::lock_guard<std::mutex> lock(g_creatures.mutex);
  g_creatures.level = g_tracked.level;
  g_creatures.groups = std::move(groups);
}

void Place(PPCContext& ctx, uint8_t* base, uint32_t gui, size_t piece, hm::Point p, float z) {
  SetVec(ctx, base, &__imp__GuiElement_SetPosition_823F7678, g.elements[piece], gui, p.x, p.y, z);
}

void Resize(PPCContext& ctx, uint8_t* base, uint32_t gui, size_t piece, float scale) {
  if (g.scales[piece] == scale) return;
  g.scales[piece] = scale;
  SetNumber(ctx, base, g.elements[piece], gui, kScaleX, scale);
  SetNumber(ctx, base, g.elements[piece], gui, kScaleY, scale);
}

// Draws one of the strips or a part of a coin, `turn` round the map's centre, with its part of the texture.
void DrawWindow(PPCContext& ctx, uint8_t* base, uint32_t gui, size_t piece, const hm::Window& w, float turn,
                float z) {
  const uint32_t element = g.elements[piece], texture = g.window_textures[piece - kFirstWindow];
  SetVec(ctx, base, &__imp__GuiElement_SetRotation_823F7960, element, gui, 0, 0, turn);
  Place(ctx, base, gui, piece, hm::Turn(w.centre, turn), z);
  SetNumber(ctx, base, element, gui, kScaleX, w.size.x / hm::kElementSize);
  SetNumber(ctx, base, element, gui, kScaleY, w.size.y / hm::kElementSize);
  SetNumber(ctx, base, texture, gui, kScaleU, w.scale.x);
  SetNumber(ctx, base, texture, gui, kScaleV, w.scale.y);
  SetNumber(ctx, base, texture, gui, kPivotU, w.pivot.x);
  SetNumber(ctx, base, texture, gui, kPivotV, w.pivot.y);
}

// The picture `zoom` times as large, with `hero` (a place on the whole map) in the middle. `turn` = how
// far the picture is turned to put north up.
void DrawWindows(PPCContext& ctx, uint8_t* base, uint32_t gui, hm::Point hero, float turn, uint32_t picture,
                 float zoom) {
  const hm::Point on_picture = hm::Turn(hero, -turn);
  for (int i = 0; i < hm::kWindows; ++i) {
    const size_t piece = kFirstWindow + i, back = kFirstBack + i;
    const auto w = hm::ZoomWindow(i, on_picture, zoom);
    if (w) {
      SetTexture(g.elements[piece], picture);
      DrawWindow(ctx, base, gui, piece, *w, turn, 0);
    }
    SetShown(ctx, base, g.elements[piece], gui, g.shown[piece], w.has_value());

    if (g.shown[back] == 1) continue;  // these stay as they are
    const hm::Strip s = hm::WindowStrip(i);
    SetTexture(g.elements[back], g.textures[kRing]);
    DrawWindow(ctx, base, gui, back, {s.centre, {2 * s.half.x, 2 * s.half.y}, {0.001f, 0.001f}, kBackPoint}, 0,
               kBackZ);
    SetShown(ctx, base, g.elements[back], gui, g.shown[back], true);
  }
}

// The shops' coins, drawn a second time over the people and the doors. One that touches the frame is
// left to the map itself, which goes under the frame.
template <typename OnMap>
void DrawShops(PPCContext& ctx, uint8_t* base, uint32_t gui, uint32_t picture, float turn, float grown,
               const OnMap& on_map) {
  const bool resized = grown != g.coins_grown;
  g.coins_grown = grown;
  // Not with SetShown: GuiElement_SetVisible_823F86F8 is made for an opacity of 100, and left these
  // on the map of the next region (in game).
  const auto show = [&](size_t piece, bool shown) {
    if (g.shown[piece] == static_cast<int8_t>(shown)) return;
    g.shown[piece] = shown;
    SetNumber(ctx, base, g.elements[piece], gui, kOpacity, shown ? kCoinOpacity : 0.0f);
  };
  size_t piece = kFirstCoin;
  for (const hm::ShopCoin& coin : hm::kShopCoins) {
    if (coin.picture != picture || piece + hm::kCoinParts > kPieces) continue;
    for (int i = 0; i < hm::kCoinParts; ++i, ++piece) {
      hm::Window w = hm::CoinPart(i, coin);
      const hm::Point p = on_map(hm::Turn(w.centre, turn));
      const bool shown = std::hypot(p.x, p.y) + hm::kCoinRadius * grown <= hm::kRingInner;
      if (shown && (resized || g.shown[piece] != 1)) {
        SetTexture(g.elements[piece], picture);
        w.size = {w.size.x * grown, w.size.y * grown};
        DrawWindow(ctx, base, gui, piece, w, turn, kShopZ);
      }
      if (shown) Place(ctx, base, gui, piece, p, kShopZ);
      show(piece, shown);
    }
  }
  for (; piece < kPieces; ++piece) show(piece, false);
}

// True when there is a map to show, with everything placed. `rise` = how much higher than usual.
bool Draw(PPCContext& ctx, uint8_t* base, uint32_t gui, bool zoom, float rise) {
  const uint32_t level = CurrentLevel();
  if (level == 0) return false;
  uint32_t hero = 0;
  {
    Frame f(ctx);
    ctx.r3.u64 = U32(0x834968A4u);
    __imp__Players_GetLocal_821C7D38(ctx, base);
    if (!Ptr(ctx.r3.u32)) return false;
    __imp__Player_GetCharacter_82455F20(ctx, base);
    hero = ctx.r3.u32;
  }
  if (!InWorld(hero)) return false;
  // The pause menu shows its map only when this byte of the hero's player component is set.
  const uint32_t player = FindComponent(hero, kPlayerComponent);
  if (!Ptr(player) || U8(player + 53) == 0) return false;

  ++g.ticks;
  // A new region, and now and then the same one: its picture can change with the story.
  if (level != g.level || g.ticks % 64 == 0) {
    ReadRegion(ctx, base, level);
    if (level != g.level) {
      REXSYS_INFO("[hud-minimap] region map {:08X}, own map {}, size {:.0f}, turn {:.0f}", U32(g.page + kPageTexture),
                  U8(g.page + kPageHasMap), F32(g.page + kPageExtent), F32(g.page + kPageDegrees));
    }
    if (level != g.level) g_markers.clear();
    g.level = level;
    g.shown.fill(-1);  // set again, in case a slide change put them back
    g.scales.fill(0);
  }
  const uint32_t picture = U32(g.page + kPageTexture);
  if (picture == 0 || U8(g.page + kPageHasMap) == 0 || F32(g.page + kPageExtent) <= 0.0f) return false;

  g.textures[kMap] = picture;
  for (size_t i = 0; i < std::size(kFixed); ++i) SetTexture(g.elements[i], g.textures[i]);

  const float degrees = F32(g.page + kPageDegrees);
  const float turn = degrees * 0.017453f;
  SetVec(ctx, base, &__imp__GuiElement_SetRotation_823F7960, g.elements[kMap], gui, 0, 0, turn);

  {
    Frame f(ctx);
    const uint32_t out = f.at(0);
    ctx.r3.u64 = out;
    ctx.r4.u64 = hero;
    __imp__Entity_GetForward_821E70C8(ctx, base);
    SetVec(ctx, base, &__imp__GuiElement_SetRotation_823F7960, g.elements[kHero], gui, 0, 0,
           hm::ArrowAngle(F32(g.page + kPageIconRotation), degrees, F32(out), F32(out + 4)));
  }
  const hm::Point at = hm::ToEdge(Project(ctx, base, Position(ctx, base, hero)));
  // What is painted into the picture grows with it, so the icons do too.
  const float grown = zoom ? hm::ZoomFactor(hm::ZoomPercent().load()) : 1.0f;
  const auto on_map = [zoom, at, grown](hm::Point p) { return zoom ? hm::Zoomed(p, at, grown) : p; };
  Place(ctx, base, gui, kHero, on_map(at), kFixed[kHero].z);
  Resize(ctx, base, gui, kHero, kFixed[kHero].scale * grown);
  Resize(ctx, base, gui, kDog, kFixed[kDog].scale * grown);

  SetShown(ctx, base, g.elements[kMap], gui, g.shown[kMap], !zoom);
  if (zoom) {
    DrawWindows(ctx, base, gui, at, turn, picture, grown);
  } else {
    for (size_t i = kFirstWindow; i < kFirstCoin; ++i) SetShown(ctx, base, g.elements[i], gui, g.shown[i], false);
  }

  DrawShops(ctx, base, gui, picture, turn, grown, on_map);

  uint32_t dog = 0;
  if (const uint32_t owner = U32(World()); Ptr(owner)) {
    Frame f(ctx);
    ctx.r3.u64 = owner;
    __imp__Player_GetDog_8235F3D8(ctx, base);
    dog = ctx.r3.u32;
  }
  bool dog_shown = false;
  if (InWorld(dog)) {
    const hm::Point p = on_map(Project(ctx, base, Position(ctx, base, dog)));
    dog_shown = hm::OnMap(p);
    if (dog_shown) Place(ctx, base, gui, kDog, p, kFixed[kDog].z);
  }
  SetShown(ctx, base, g.elements[kDog], gui, g.shown[kDog], dog_shown);

  if (g.ticks % 4 == 0) ReadMarkers(ctx, base);
  for (size_t i = 0; i < kMarkers; ++i) {
    const size_t piece = kFirstMarker + i;
    const bool used = i < g_markers.size();
    if (used) {
      const Marker& m = g_markers[i];
      SetTexture(g.elements[piece], g.kind_textures[m.kind]);
      Resize(ctx, base, gui, piece, hm::kMarkerScale * grown);
      Place(ctx, base, gui, piece, hm::ToEdge(on_map(Project(ctx, base, {m.x, m.y, m.z}))), kMarkerZ);
    }
    SetShown(ctx, base, g.elements[piece], gui, g.shown[piece], used);
  }

  Creatures::Groups people;
  {
    const std::lock_guard<std::mutex> lock(g_creatures.mutex);
    if (g_creatures.level == level) people = g_creatures.groups;
  }

  std::vector<hm::MapPlace> places = hm::Places(ctx, base);
  std::erase_if(places, [](const hm::MapPlace& place) { return place.kind == hm::kFamily; });
  for (const auto& relative : people[kFamilyGroup]) {
    if (relative) places.push_back({hm::kFamily, relative->at});
  }
  for (size_t i = 0; i < kPlaces; ++i) {
    const size_t piece = kFirstPlace + i;
    const hm::Point p = i < places.size() ? on_map(Project(ctx, base, places[i].at)) : hm::Point{};
    const bool used = i < places.size() && hm::OnMap(p);
    if (used) {
      SetTexture(g.elements[piece], hm::PlaceTexture(ctx, base, places[i].kind));
      Resize(ctx, base, gui, piece, hm::PlaceScale(places[i].kind) * grown);
      Place(ctx, base, gui, piece, p, places[i].kind == hm::kFamily ? kFamilyZ : kDoorZ);
    }
    SetShown(ctx, base, g.elements[piece], gui, g.shown[piece], used);
  }

  const auto icons = [&](Group group, size_t first, const auto& texture, float z, float scale) {
    const auto& all = people[group];
    for (size_t i = 0; i < kMost[group]; ++i) {
      const size_t piece = first + i;
      const bool there = i < all.size() && all[i].has_value();
      const hm::Point p = there ? on_map(Project(ctx, base, all[i]->at)) : hm::Point{};
      const bool used = there && hm::OnMap(p);
      if (used) {
        SetTexture(g.elements[piece], texture(*all[i]));
        Resize(ctx, base, gui, piece, scale * grown);
        Place(ctx, base, gui, piece, p, z);
      }
      SetShown(ctx, base, g.elements[piece], gui, g.shown[piece], used);
    }
  };
  const auto orb = [](uint32_t texture) { return [texture](const Creatures::Shown&) { return texture; }; };
  icons(kEnemyGroup, kFirstEnemy, orb(g.enemy_texture), kEnemyZ, hm::kOrbScale);
  icons(kFriendGroup, kFirstFriend, orb(g.friend_texture), kFriendZ, hm::kOrbScale);
  icons(kFighterGroup, kFirstFighter, orb(g.fighter_texture), kFighterZ, hm::kOrbScale);
  icons(kHeroGroup, kFirstHero, orb(g.hero_texture), kHeroZ, hm::kHeroScale);
  icons(kSellerGroup, kFirstSeller, [](const Creatures::Shown& s) { return g.coin_textures[s.coin]; }, kSellerZ,
        hm::kCoinScale);

  const float shift =
      fable2::Settings().fit_window_hud_to_edges.Get() ? hm::EdgeShift(hm::Aspect()) : 0.0f;
  SetVec(ctx, base, &__imp__GuiElement_SetPosition_823F7678, g.root, gui, hm::kCentre.x + shift,
         hm::kCentre.y + rise, 0);
  return true;
}

// True when the map is on the screen.
bool Update(PPCContext& ctx, uint8_t* base, uint32_t hud) {
  const uint32_t gui = Ptr(hud) ? U32(hud + 4) : 0;
  const uint32_t manager = U32(0x834968A4u);
  if (!Ptr(gui) || !Ptr(manager) || U8(manager + 101) == 0) return false;  // no game yet
  const hm::Mode mode = hm::Current().load();
  const bool on = mode != hm::Mode::kOff;
  if (!on && g.root == 0) return false;  // never shown: nothing to make or hide
  if (!MakeGuestData(ctx, base) || !EnsureElements(ctx, base, gui)) return false;
  const auto time = std::chrono::steady_clock::now();
  const float seconds = std::min(std::chrono::duration<float>(time - g.last_update).count(), 0.1f);
  g.last_update = time;
  const Gestures gestures = ReadGestures(ctx, base, gui);
  g.fade = hm::FadeStep(g.fade, gestures.group, hm::Dark(ReadScreenFade()), seconds);
  float opacity = on ? 100.0f * gestures.frame * g.fade * CornerFree(ctx, base, gui) : 0.0f;
  if (opacity < 1.0f || !Draw(ctx, base, gui, mode == hm::Mode::kZoom, gestures.rise)) opacity = 0.0f;
  // The component's own opacity doesn't reach what is in it (in game), its Icon group's does: the
  // game's "Fade Out" slide hides an icon the same way.
  SetGroupOpacity(ctx, base, gui, opacity);
  return opacity > 0.0f;
}

}  // namespace

void fable2::hudminimap::OnWorldUpdate(PPCContext& ctx, uint8_t* base) {
  if (!g_map_on_screen.load()) return;
  static std::chrono::steady_clock::time_point last;  // this thread only
  static std::chrono::steady_clock::time_point last_sellers;
  const auto now = std::chrono::steady_clock::now();
  const uint32_t level = CurrentLevel();
  const bool moved = level != g_tracked.level;  // to another region
  g_tracked.level = level;
  if (moved || now - last >= kCreatureInterval) {
    last = now;
    FindCreatures(ctx, base);
  }
  if (moved || now - last_sellers >= kSellerInterval) {
    last_sellers = now;
    FindSellersAndFamily(ctx, base);
  }
  FollowCreatures(ctx, base);
}

// r3 = the HUD object, f1 = the time. The game's update, then the mini-map.
extern "C" void Hud_Update_82293568(PPCContext& __restrict ctx, uint8_t* base) {
  const uint32_t hud = ctx.r3.u32;
  __imp__Hud_Update_82293568(ctx, base);
  g_map_on_screen.store(Update(ctx, base, hud));
}

// r3 = the pause page; returns whether its map elements are there. While the HUD's markers are
// being read there is no pause screen: yes.
extern "C" void MapScreen_MeasureMap_82410150(PPCContext& __restrict ctx, uint8_t* base) {
  if (t_capture) {
    ctx.r3.u64 = 1;
    return;
  }
  __imp__MapScreen_MeasureMap_82410150(ctx, base);
}

// r3 = the pause page, r4 = the marker element's name handle, r5 = the world position. While the
// HUD's markers are being read, the marker is written down instead.
extern "C" void MapScreen_PlaceMarker_82410390(PPCContext& __restrict ctx, uint8_t* base) {
  if (!t_capture) {
    __imp__MapScreen_PlaceMarker_82410390(ctx, base);
    return;
  }
  if (g_markers.size() >= kMarkers) return;
  const uint32_t name = U32(ctx.r4.u32), pos = ctx.r5.u32;
  for (size_t kind = 0; kind < std::size(kKinds); ++kind) {
    if (U32(kKinds[kind].name) == name) {
      g_markers.push_back({kind, F32(pos), F32(pos + 4), F32(pos + 8)});
      return;
    }
  }
}
