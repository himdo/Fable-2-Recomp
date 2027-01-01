// Hand-tuned override
//
// [patches] family_protection, the housing part (docs/fix/family_protection/technical.md):
//
// 1. When the hero's family moves, each baby in the region is carried to a free spot of the new house:
//    a cot, else a bed, else clear floor. The game asks for the clear floor and then drops the answer,
//    so a baby without a cot or bed stayed in the old house for good. The hook at 0x8281DCB0 uses the
//    answer. A house without any of these spots (Brightwood Tower, the Gravekeeper's Mansion) gets the
//    baby the way the game places family that comes from another region: next to the house.
//
// 2. "Buy and Move In" and the marital home evict everybody: each resident is taken off the house's
//    list, then evicted. Family members refuse the eviction and go on living there, but were off the
//    list until the region loaded again. Whoever still lives there afterwards is put back.
#include "fable_2_pch.h"

#include <bit>
#include <utility>
#include <vector>

#include <rex/logging/log_category.h>

#include "fable2_config.h"
#include "hotfunc/guest_entity.h"

extern "C" {
void __imp__PlayerFamily_MoveHousehold_8281CF60(PPCContext& ctx, uint8_t* base);
void __imp__Building_EvictAll_8274E050(PPCContext& ctx, uint8_t* base);
// r3 = the building component, r4 = the villager.
void Building_AddOccupant_8274BBF0(PPCContext& ctx, uint8_t* base);
// r3 = the creature, r4 = the entity to put it next to, f1 = the distance. r3 = 1 if it was moved.
void Entity_PlaceNear_8256B730(PPCContext& ctx, uint8_t* base);
}

namespace {
using namespace fable2::guest;

constexpr uint32_t kVillagerComponent = 26;
constexpr uint32_t kVillagerHome = 12;          // a weak handle
constexpr uint32_t kBuildingEntity = 4;
constexpr uint32_t kBuildingOccupants = 120;    // a list: +4 its end node, +8 the count
constexpr uint32_t kBuildingOccupantCount = 128;
constexpr uint32_t kNodeVillager = 8;           // a weak handle
constexpr uint32_t kPlaceNearDistance = 0x820F6B84;  // the float the move itself passes as f1

bool Alive(uint32_t entity) { return Ptr(entity) && (U8(entity + 144) & 0x40) != 0; }

// The babies of the move in progress that got no spot. Null while no family moves.
thread_local std::vector<uint32_t>* t_babies_without_spot = nullptr;
}  // namespace

// In PlayerFamily_MoveHousehold_8281CF60, right after it asked for a clear-floor spot (r3, 0 = none)
// for the baby r29. True continues at 0x8281DCB4, which puts the baby on the spot in r30.
bool fable2_hook_family_move_baby(PPCRegister& spot, PPCRegister& baby, PPCRegister& chosen) {
  if (!fable2::config::Get().family_protection) return false;
  if (spot.u32 != 0) {
    chosen.u64 = spot.u32;
    REXLOG_INFO("[family_protection] a baby without a cot moves along, to a free spot on the floor");
    return true;
  }
  if (t_babies_without_spot) t_babies_without_spot->push_back(baby.u32);
  return false;
}

// r3 = the household, r4 = the new house.
extern "C" void PlayerFamily_MoveHousehold_8281CF60(PPCContext& __restrict ctx, uint8_t* base) {
  const uint32_t house = ctx.r4.u32;
  std::vector<uint32_t> babies;
  const auto outer = std::exchange(t_babies_without_spot, &babies);
  __imp__PlayerFamily_MoveHousehold_8281CF60(ctx, base);
  t_babies_without_spot = outer;

  for (const uint32_t baby : babies) {
    if (!Alive(baby) || !Alive(house)) continue;
    ctx.r3.u64 = baby;
    ctx.r4.u64 = house;
    ctx.f1.f64 = std::bit_cast<float>(U32(kPlaceNearDistance));
    Entity_PlaceNear_8256B730(ctx, base);
    REXLOG_INFO("[family_protection] a baby moves along to a house without a spot for it: {}",
                ctx.r3.u32 & 0xFF ? "placed next to the house" : "no room found");
  }
}

// r3 = the building component.
extern "C" void Building_EvictAll_8274E050(PPCContext& __restrict ctx, uint8_t* base) {
  const uint32_t building = ctx.r3.u32;
  std::vector<uint32_t> residents;
  if (fable2::config::Get().family_protection) {
    const uint32_t end = U32(building + kBuildingOccupants + 4);
    const uint32_t count = U32(building + kBuildingOccupantCount);
    uint32_t node = Ptr(end) ? U32(end) : 0;
    for (uint32_t n = 0; n < count && Ptr(node) && node != end; ++n, node = U32(node))
      if (const uint32_t villager = HandleEntity(node + kNodeVillager); Ptr(villager))
        residents.push_back(villager);
  }
  __imp__Building_EvictAll_8274E050(ctx, base);

  const uint32_t house = U32(building + kBuildingEntity);
  uint32_t kept = 0;
  for (const uint32_t villager : residents) {
    if (!Alive(villager)) continue;
    const uint32_t component = FindComponent(villager, kVillagerComponent);
    if (!Ptr(component) || HandleEntity(component + kVillagerHome) != house) continue;
    ctx.r3.u64 = building;
    ctx.r4.u64 = villager;
    Building_AddOccupant_8274BBF0(ctx, base);
    ++kept;
  }
  if (kept) REXLOG_INFO("[family_protection] {} family member(s) stay listed as living in the house", kept);
}
