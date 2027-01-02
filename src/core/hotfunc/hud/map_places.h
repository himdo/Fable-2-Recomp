// The demon doors and the hero's family on the maps (MapPlaces.cpp,
// docs/feature/hud_minimap/technical.md).
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include <rex/ppc/context.h>

#include "hud_minimap.h"

namespace fable2::hudminimap {

enum PlaceKind : size_t { kLockedDoor, kOpenDoor, kFamily, kPlaceKinds };

constexpr float PlaceScale(PlaceKind kind) { return kind == kFamily ? kFamilyScale : kDoorScale; }

struct MapPlace {
  PlaceKind kind;
  std::array<float, 3> at;
};

// The region's demon doors and the family members in it, those whose icon is switched on
// ([patches] map_icon_*), looked up once a second at most. On the
// game's main thread, with the hero in the world. The HUD's map has the family from the world's
// thread instead (HudMiniMap.cpp), which follows them as they walk.
const std::vector<MapPlace>& Places(PPCContext& ctx, uint8_t* base);

// The ids of the hero's spouses and children, wherever they are, and whether an entity has one.
std::vector<EntityId> FamilyIds(uint32_t hero);
bool IsOneOf(uint32_t entity, const std::vector<EntityId>& ids);

// The kind's picture, one of the game's own mini-map icons, as a texture handle.
uint32_t PlaceTexture(PPCContext& ctx, uint8_t* base, PlaceKind kind);

}  // namespace fable2::hudminimap
