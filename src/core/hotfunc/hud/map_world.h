// What the maps look up in the game world: the region, the entities in it and where they are
// (HudMiniMap.cpp, MapPlaces.cpp; docs/feature/hud_minimap/technical.md).
#pragma once

#include "fable_2_pch.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <vector>

#include "hotfunc/options_row.h"  // Frame, and guest_entity.h
#include "hud_minimap.h"

extern "C" void __imp__EntityTable_FindById_82264448(PPCContext& ctx, uint8_t* base);

namespace fable2::hudminimap {

using namespace fable2::guest;
using fable2::optionsrow::Frame;

inline float F32(uint32_t a) { return std::bit_cast<float>(U32(a)); }
inline void WF32(uint32_t a, float v) { W32(a, std::bit_cast<uint32_t>(v)); }

// The game world object: *(*(*(0x83496920)+12)+88)+4. Its +0 is player 1, +8 leads to the region.
inline uint32_t World() {
  uint32_t a = U32(0x83496920u);
  for (const uint32_t off : {12u, 88u, 4u}) {
    if (!Ptr(a)) return 0;
    a = U32(a + off);
  }
  return Ptr(a) ? a : 0;
}

// The current region: +4 is its info (name at +172, bounds {min x, min y, max x, max y} at +152),
// as the pause page reads it.
inline uint32_t CurrentLevel() {
  uint32_t a = World();
  for (const uint32_t off : {8u, 4u, 36u}) {
    if (!Ptr(a)) return 0;
    a = U32(a + off);
  }
  return Ptr(a) && Ptr(U32(a + 4)) ? a : 0;
}

inline bool InWorld(uint32_t entity) {
  return Ptr(entity) && (U8(entity + 144) & 0x40) != 0 && Ptr(U32(entity + 124));
}

// The entity's position: its body at +124, vtable +64.
inline std::array<float, 3> Position(PPCContext& ctx, uint8_t* base, uint32_t entity) {
  Frame f(ctx);
  const uint32_t out = f.at(0), body = U32(entity + 124);
  ctx.r3.u64 = out;
  ctx.r4.u64 = body;
  const uint32_t call = U32(U32(body) + 64);
  REX_CALL_INDIRECT_FUNC(call);
  const uint32_t at = ctx.r3.u32;
  return {F32(at), F32(at + 4), F32(at + 8)};
}

inline EntityId IdOf(uint32_t entity) { return {U32(entity + 20), U32(entity + 24)}; }

// The entity with this id, 0 if it is gone: the game's own lookup, in the table of the world's
// entities. On the world's thread.
inline uint32_t EntityById(PPCContext& ctx, uint8_t* base, EntityId id) {
  const uint32_t world = World(), entities = world != 0 ? U32(world) : 0;
  if (!Ptr(entities) || id == EntityId{}) return 0;
  Frame f(ctx);
  const uint32_t at = f.at(0);
  W32(at, id.first);
  W32(at + 4, id.second);
  ctx.r3.u64 = entities;
  ctx.r4.u64 = at;
  __imp__EntityTable_FindById_82264448(ctx, base);
  return ctx.r3.u32;
}

// False for the dead, which stay in the world. The health is at +20 of the health component, and
// the limit is the game's own (HealthComp_CheckDeath_8268E3A0).
inline bool Alive(uint32_t entity) {
  const uint32_t health = FindComponent(entity, 36);
  return Ptr(health) && F32(health + 20) > 0.0001f;
}

// The entities within `range` of a place (roughly: whole cells), from the grid the game searches
// for things nearby (EntityGrid_CollectNearby_823B1B30 reads it the same way): a few layers of square cells, each cell a
// list of {entry, next} with the entity at entry +4. An entity can be in several cells.
inline std::vector<uint32_t> EntitiesNear(float x, float y, float range) {
  constexpr uint32_t kLayerCount = 0x83496B1Cu, kLayers = 0x8331A228u;
  constexpr size_t kMost = 100000;  // in case a list is broken
  std::vector<uint32_t> out;
  uint32_t grid = World();
  for (const uint32_t off : {12u, 4u, 4u, 36u, 4u, 100u}) {
    if (!Ptr(grid)) return out;
    grid = U32(grid + off);
  }
  if (!Ptr(grid)) return out;
  const uint32_t widths = U32(grid + 8), layers = U32(grid + 24);
  if (!Ptr(widths) || !Ptr(layers)) return out;
  const auto bound = [grid](uint32_t off) { return static_cast<int32_t>(U32(grid + off)); };
  const uint32_t count = std::min(U32(kLayerCount), 5u);
  for (uint32_t i = 0; i < count; ++i) {
    const uint32_t shift = U32(kLayers + 16 * i + 4) & 31;
    const uint32_t width = U32(widths + 20 * i + 4), cells = U32(layers + 16 * i + 4);
    if (!Ptr(cells)) continue;
    const Cells across = CellsNear(x, range, bound(36), bound(44), shift);
    const Cells up = CellsNear(y, range, bound(40), bound(48), shift);
    for (int32_t row = up.first; row < up.end; ++row) {
      for (int32_t col = across.first; col < across.end; ++col) {
        uint32_t node = U32(cells + 4 * (static_cast<uint32_t>(row) * width + static_cast<uint32_t>(col)));
        for (; Ptr(node) && out.size() < kMost; node = U32(node + 4)) {
          const uint32_t entry = U32(node);
          if (Ptr(entry)) out.push_back(U32(entry + 4));
        }
      }
    }
  }
  std::sort(out.begin(), out.end());
  out.erase(std::unique(out.begin(), out.end()), out.end());
  return out;
}

}  // namespace fable2::hudminimap
