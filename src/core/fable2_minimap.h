// fable_2 - The minimap's game side: once per world update, on the world's thread, read
// the level's map settings and the hero's position and direction for minimap_dialog.h.
// Reads only; it changes nothing in the game. See docs/feature/minimap/.
#pragma once

#include <algorithm>
#include <cmath>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include "fable2_console.h"
#include "fable2_photo_mode.h"
#include "minimap_state.h"

extern "C" void MapPage_GetLevelSettings_82410740(PPCContext& ctx, uint8_t* base);
extern "C" void MapPage_WorldToPage_8240FFB8(PPCContext& ctx, uint8_t* base);
extern "C" void Entity_GetForward_821E70C8(PPCContext& ctx, uint8_t* base);
extern "C" void LuaPlayer_IsCutsceneInEffect_821A0310(PPCContext& ctx, uint8_t* base);
extern "C" void LuaGUI_IsQuickMenuOpen_82907BD8(PPCContext& ctx, uint8_t* base);
extern "C" void LuaBreadcrumber_IsActive_822D3508(PPCContext& ctx, uint8_t* base);
extern "C" void Faction_GetRelationship_822040D0(PPCContext& ctx, uint8_t* base);

namespace fable2::minimap {

namespace guest {

namespace pm = fable2::photomode::detail;

inline void st32(uint8_t* base, uint32_t a, uint32_t v) { REX_STORE_U32(a, v); }

// Follow pointers from `a`; 0 as soon as one is missing.
template <typename... Offsets>
inline uint32_t Follow(uint8_t* base, uint32_t a, Offsets... offsets) {
  for (const uint32_t off : {uint32_t(offsets)...}) {
    if (!pm::ptr_ok(a)) return 0;
    a = pm::ld32(base, a + off);
  }
  return pm::ptr_ok(a) ? a : 0;
}

// Player 1's entity, or 0: the weak handle Player_GetEntity_8222C210 follows.
inline uint32_t Hero(uint8_t* base) {
  const uint32_t e = Follow(base, pm::world_ptr(base) ? pm::ld32(base, pm::game_ptr(base) + 88) : 0, 4, 0, 108, 0);
  return e && (pm::ld8(base, e + 144) & 0x40) ? e : 0;
}

// The entity's component of a type, or 0. An entity has a word of presence bits per 32
// types at +36 and {type, component} pairs, sorted by type, from *(+72) to *(+76).
constexpr uint32_t kVillagerType = 26, kShopkeeperType = 27, kPlayerType = 33, kHealthType = 36, kShopType = 124,
                   kFactionType = 133, kTrailType = 162;
inline uint32_t Component(uint8_t* base, uint32_t entity, uint32_t type) {
  if (!((pm::ld32(base, entity + 36 + 4 * (type >> 5)) >> (type & 31)) & 1)) return 0;
  const uint32_t end = pm::ld32(base, entity + 76);
  for (uint32_t pair = Follow(base, entity, 72); pair && pair < end; pair += 8)
    if (pm::ld32(base, pair) == type) return Follow(base, pair, 4);
  return 0;
}

// The glowing trail's target and route. The player component has a handle to a helper entity
// at +316, and that entity has the trail component: the target at +32 (one set by a script at
// +144 goes first), and at +320 a pointer to the route, one of two linked lists the game
// switches between. A list has its end marker at +4 and its length at +8. A node is {next,
// previous, position}; the end marker's next is the first one, and the last leads back to it.
inline GameTrail ReadTrail(PPCContext& ctx, uint8_t* base, uint32_t player) {
  GameTrail out;
  const uint32_t helper = Follow(base, player, 320, 0);
  const uint32_t trail = helper ? Component(base, helper, kTrailType) : 0;
  if (!trail) return out;
  ctx.r3.u64 = trail;
  LuaBreadcrumber_IsActive_822D3508(ctx, base);
  out.on = (ctx.r3.u32 & 0xFF) != 0;
  if (!out.on) return out;
  const auto place = [&](uint32_t a) { return Place{pm::ldf(base, a), pm::ldf(base, a + 4)}; };
  out.target = place(trail + 144);
  if (out.target.x == 0 && out.target.y == 0) out.target = place(trail + 32);
  const uint32_t list = Follow(base, trail, 320);
  const uint32_t end = list ? Follow(base, list, 4) : 0;
  if (!end) return out;
  const uint32_t count = std::min(pm::ld32(base, list + 8), 2000u);
  out.route.reserve(count);
  for (uint32_t node = Follow(base, end, 0); node && node != end && out.route.size() < count; node = Follow(base, node, 0))
    out.route.push_back(place(node + 8));
  return out;
}

// Offsets in the scratch frame below the game's stack pointer.
constexpr uint32_t kFrame = 1024, kSettings = 0x100, kPosition = 0x140, kForward = 0x150, kResult = 0x160,
                   kPage = 0x200;

// Every entity in the level, from the grid the game itself searches for things nearby
// (EntityGrid_FindInRect_823B1B30): some layers of square cells, each with a linked list of
// {entry, next}; the entry has the entity at +4. An entity can be in several cells.
inline std::vector<uint32_t> Entities(uint8_t* base) {
  constexpr uint32_t kLayerCount = 0x83496B1Cu, kLayerTable = 0x8331A228u;
  constexpr size_t kMost = 20000;  // list nodes, in case a list is broken
  std::vector<uint32_t> out;
  const uint32_t index = Follow(base, pm::ld32(base, pm::game_ptr(base) + 88), 4, 12);
  const uint32_t grid = index ? Follow(base, index, 4, 4, 36, 4, 100) : 0;
  const uint32_t widths = grid ? Follow(base, grid, 8) : 0, layers = grid ? Follow(base, grid, 24) : 0;
  if (!widths || !layers) return out;
  const auto bound = [&](uint32_t off) { return int32_t(pm::ld32(base, grid + off)); };
  const int32_t across = bound(44) - bound(36), up = bound(48) - bound(40);
  if (across <= 0 || up <= 0 || across > 4096 || up > 4096) return out;
  const uint32_t count = std::min(pm::ld32(base, kLayerCount), 5u);
  for (uint32_t i = 0; i < count; ++i) {
    const uint32_t shift = pm::ld32(base, kLayerTable + 16 * i + 4) & 31;
    const uint32_t width = pm::ld32(base, widths + 20 * i + 4), cells = Follow(base, layers, 16 * i + 4);
    if (!cells) continue;
    for (uint32_t row = 0; row <= uint32_t(up - 1) >> shift; ++row)
      for (uint32_t col = 0; col <= uint32_t(across - 1) >> shift; ++col)
        for (uint32_t node = pm::ld32(base, cells + 4 * (row * width + col)); pm::ptr_ok(node) && out.size() < kMost;
             node = pm::ld32(base, node + 4))
          if (const uint32_t entity = Follow(base, node, 0, 4)) out.push_back(entity);
  }
  std::sort(out.begin(), out.end());
  out.erase(std::unique(out.begin(), out.end()), out.end());
  return out;
}

// Dead people stay in the level, and in the grid. The game's own limit for dying
// (HealthComp_CheckDeath_8268E3A0); someone who can't die is put back to 1 there.
inline bool Dead(uint8_t* base, uint32_t entity) {
  const uint32_t health = Component(base, entity, kHealthType);
  return health && pm::ldf(base, health + 20) <= 0.0001f;
}

// The shops and living people to show. `sp` = the scratch frame, `hero` and `at` = the hero.
inline std::vector<Mark> ReadMarks(PPCContext& ctx, uint8_t* base, uint32_t sp, uint32_t hero, Place at,
                                   uint32_t wanted) {
  constexpr float kNearby = 60.0f;  // people further away aren't shown
  std::vector<Mark> out;
  for (const uint32_t entity : Entities(base)) {
    if (entity == hero || !(pm::ld8(base, entity + 144) & 0x40)) continue;
    const uint32_t faction = Component(base, entity, kFactionType);
    const bool keeper = Component(base, entity, kShopkeeperType) != 0;
    const bool villager = !keeper && Component(base, entity, kVillagerType) != 0;
    const bool shop = !keeper && !villager && Component(base, entity, kShopType) != 0;
    if (!faction && !keeper && !villager && !shop) continue;
    if (!shop && Dead(base, entity)) continue;
    const uint32_t mover = Follow(base, entity, 124);
    if (!mover) continue;
    ctx.r3.u64 = sp + kPosition;
    ctx.r4.u64 = mover;
    pm::call_guest(ctx, base, pm::ld32(base, pm::ld32(base, mover) + 64));
    const Place place{pm::ldf(base, sp + kPosition), pm::ldf(base, sp + kPosition + 4)};
    const bool nearby = Distance(place, at) <= kNearby;
    Element kind = keeper ? Element::kMerchants : shop ? Element::kShops : Element::kVillagers;
    if (faction && nearby && (wanted & Bit(Element::kEnemies))) {
      ctx.r3.u64 = faction;
      ctx.r4.u64 = hero;
      Faction_GetRelationship_822040D0(ctx, base);
      if (ctx.r3.u32 == 4) kind = Element::kEnemies;
    }
    if (kind == Element::kVillagers && (!villager || !nearby)) continue;
    if (wanted & Bit(kind)) out.push_back({kind, place});
  }
  return out;
}

// The level's MinimapInfo, read by the game's own function (it also picks the map for the
// current chapter). `sp` = the scratch frame.
inline LevelMap ReadLevel(PPCContext& ctx, uint8_t* base, uint32_t sp, uint32_t level) {
  const uint32_t at = sp + kSettings;
  for (uint32_t i = 0; i < 0x40; i += 4) st32(base, at + i, 0);
  pm::stf(base, at + 0x20, 1.0f);
  ctx.r4.u64 = at;         // the picture's id
  ctx.r5.u64 = at + 4;     // its rotation
  ctx.r6.u64 = at + 8;     // the markers' extra rotation
  ctx.r7.u64 = at + 0x10;  // their offset (a vector)
  ctx.r8.u64 = at + 0x20;  // their scale
  ctx.r9.u64 = at + 0x24;  // HasProperMinimap (a byte)
  MapPage_GetLevelSettings_82410740(ctx, base);
  LevelMap m;
  m.picture = pm::ld32(base, at);
  m.picture_deg = pm::ldf(base, at + 4);
  m.icon_deg = pm::ldf(base, at + 8);
  m.offset_right = pm::ldf(base, at + 0x10);
  m.offset_up = pm::ldf(base, at + 0x18);
  m.icon_scale = pm::ldf(base, at + 0x20);
  m.has_map = pm::ld8(base, at + 0x24) != 0;
  const auto bound = [&](uint32_t off) { return int32_t(pm::ld32(base, level + off)); };
  m.world_size = float(std::max(bound(160) - bound(152), bound(164) - bound(156)));
  return m;
}

// `minimap check`: our WorldToMap() against the game's own conversion, for the hero and
// the level's corners, on a stand-in page object with the fields that function reads.
inline void Check(PPCContext& ctx, uint8_t* base, uint32_t sp, const Snapshot& s, size_t game_route, uint32_t hero_entity) {
  const LevelMap& m = s.level;
  const uint32_t page = sp + kPage;
  for (uint32_t i = 0; i < 0x100; i += 4) st32(base, page + i, 0);
  pm::stf(base, page + 52, m.world_size);
  pm::stf(base, page + 84, m.picture_deg);
  pm::stf(base, page + 216, m.icon_deg);
  pm::stf(base, page + 224, m.offset_right);
  pm::stf(base, page + 232, m.offset_up);
  pm::stf(base, page + 240, m.icon_scale);
  const float w = m.world_size;
  const float points[][2] = {{s.x, s.y}, {0, 0}, {w, 0}, {0, w}, {w, w}, {w * 0.5f, w * 0.5f}};
  float worst = 0;
  for (const auto& p : points) {
    pm::stf(base, sp + kPosition, p[0]);
    pm::stf(base, sp + kPosition + 4, p[1]);
    ctx.r3.u64 = sp + kResult;
    ctx.r4.u64 = page;
    ctx.r5.u64 = sp + kPosition;
    ctx.f1.f64 = kLevelUnits;
    MapPage_WorldToPage_8240FFB8(ctx, base);
    const Spot ours = WorldToMap(m, p[0], p[1]);
    worst = std::max({worst, std::fabs(ours.right * kPictureUnits - pm::ldf(base, sp + kResult)),
                      std::fabs(ours.up * kPictureUnits - pm::ldf(base, sp + kResult + 8))});
  }
  const Spot hero = WorldToMap(m, s.x, s.y);
  char line[400];
  std::snprintf(line, sizeof(line),
                "picture %08X, map %s, size %.0f, rotation %.1f + %.1f, scale %.3f, offset %.2f %.2f; hero (%.1f, %.1f) "
                "at right %.3f up %.3f, facing %.0f deg; cutscene %s, trail %zu points (the game has %zu)",
                m.picture, m.has_map ? "yes" : "no", m.world_size, m.picture_deg, m.icon_deg, m.icon_scale,
                m.offset_right, m.offset_up, s.x, s.y, hero.right, hero.up,
                HeadingOnMap(m, s.facing_x, s.facing_y) / kRadians, s.cutscene ? "yes" : "no", s.trail.size(),
                game_route);
  console::out("minimap", line);
  std::snprintf(line, sizeof(line), "largest difference from the game's own conversion: %.4f of %.0f units", worst,
                kPictureUnits);
  console::out("minimap", line, !(worst < 0.05f));

  // All kinds, also the ones that are switched off.
  const auto from = std::chrono::steady_clock::now();
  const std::vector<Mark> marks = ReadMarks(ctx, base, sp, hero_entity, {s.x, s.y}, ~0u);
  const float ms = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - from).count();
  std::string text = std::to_string(Entities(base).size()) + " entities";
  for (const Element e : {Element::kShops, Element::kMerchants, Element::kVillagers, Element::kEnemies}) {
    text += ", " + std::to_string(std::count_if(marks.begin(), marks.end(), [e](const Mark& m) { return m.kind == e; })) +
            " " + std::string(kElementNames[uint32_t(e)]);
    int shown = 0;
    for (const Mark& mark : marks) {
      if (mark.kind != e || ++shown > 5) continue;
      std::snprintf(line, sizeof(line), " (%.0f, %.0f)", mark.at.x, mark.at.y);
      text += line;
    }
  }
  std::snprintf(line, sizeof(line), "; read in %.2f ms", ms);
  console::out("minimap", text + line);
}

}  // namespace guest

// Called from the world-update service, before the game's own update. r3 = the world state.
inline void OnWorldUpdate(PPCContext& ctx, uint8_t* base) {
  using namespace guest;
  Shared& shared = State();
  if (!shared.overlay_on.load() && !shared.check_wanted.load()) return;
  const uint32_t hero = Hero(base);
  const uint32_t mover = hero ? Follow(base, hero, 124) : 0;
  const uint32_t world = pm::world_ptr(base);
  const uint32_t level = Follow(base, world, 8, 4, 36, 4);
  if (!mover || !level) return;

  const PPCContext saved = ctx;
  if (pm::world_is_top(ctx, base, saved.r3.u32)) {
    const uint32_t sp = (saved.r1.u32 - kFrame) & ~15u;
    ctx = saved;
    ctx.r1.u64 = sp;
    st32(base, sp, saved.r1.u32);  // back chain

    // The settings depend on the level and the story chapter: read them on a new level and
    // now and then after that.
    static uint32_t last_level = 0;
    static LevelMap map;
    static std::chrono::steady_clock::time_point read_at{};
    const auto now = std::chrono::steady_clock::now();
    static TrailKeeper keeper;
    static std::vector<Mark> marks;
    static std::chrono::steady_clock::time_point marks_at{};
    if (level != last_level || !shared.Shows(Element::kTrail)) keeper = {};
    if (level != last_level) marks_at = {};
    if (level != last_level || now - read_at > std::chrono::seconds(2)) {
      map = ReadLevel(ctx, base, sp, level);
      last_level = level;
      read_at = now;
    }

    Snapshot s;
    s.level = map;
    s.when = now;
    ctx.r3.u64 = sp + kPosition;
    ctx.r4.u64 = mover;
    pm::call_guest(ctx, base, pm::ld32(base, pm::ld32(base, mover) + 64));  // its position
    s.x = pm::ldf(base, sp + kPosition);
    s.y = pm::ldf(base, sp + kPosition + 4);
    ctx.r3.u64 = sp + kForward;
    ctx.r4.u64 = hero;
    Entity_GetForward_821E70C8(ctx, base);
    s.facing_x = pm::ldf(base, sp + kForward);
    s.facing_y = pm::ldf(base, sp + kForward + 4);
    size_t game_route = 0;
    if (const uint32_t player = Component(base, hero, kPlayerType)) {
      ctx.r3.u64 = player;
      LuaPlayer_IsCutsceneInEffect_821A0310(ctx, base);
      s.cutscene = ctx.r3.u32 != 0;
      if (map.has_map && shared.Shows(Element::kTrail)) {
        GameTrail trail = ReadTrail(ctx, base, player);
        game_route = trail.route.size();
        s.trail = keeper.Update(std::move(trail), {s.x, s.y});
      }
    }
    // Four times a second is enough for people walking.
    constexpr uint32_t kPeopleAndShops =
        Bit(Element::kShops) | Bit(Element::kMerchants) | Bit(Element::kVillagers) | Bit(Element::kEnemies);
    const uint32_t wanted = shared.elements.load() & kPeopleAndShops;
    if (!wanted || !map.has_map) {
      marks.clear();
      marks_at = {};
    } else if (now - marks_at > std::chrono::milliseconds(250)) {
      marks = ReadMarks(ctx, base, sp, hero, {s.x, s.y}, wanted);
      marks_at = now;
    }
    s.marks = marks;
    if (Follow(base, 0x834968A4u, 0, 28)) {  // the interface object that function reads
      LuaGUI_IsQuickMenuOpen_82907BD8(ctx, base);
      s.quick_menu = ctx.r3.u32 != 0;
    }
    if (shared.check_wanted.exchange(false)) Check(ctx, base, sp, s, game_route, hero);
    const std::lock_guard<std::mutex> lock(shared.mu);
    shared.snapshot = std::move(s);
  }
  ctx = saved;
}

}  // namespace fable2::minimap
