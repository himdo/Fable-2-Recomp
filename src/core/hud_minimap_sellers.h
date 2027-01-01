// The people who get a shop's coin on the HUD mini-map: carriage drivers, town criers and travelling
// traders (docs/feature/hud_minimap/technical.md).
//
// The game's villager component knows a person's job, and the shop component which shop they carry: a
// row of the game's database (data/Globals/globals.gdb). Many travelling traders get one of 46 shops
// at random. These lists are every shop a travelling trader can have, by the coin the region maps
// have painted on such shops. All others, such as food, gifts, books and potions, are blue.
#pragma once

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <optional>

namespace fable2::hudminimap {

// In the order of the game's icons minimap22, 23 and 24: a red, a green and a blue coin.
enum CoinKind : uint8_t { kWeaponCoin, kAppearanceCoin, kOtherCoin, kCoinKinds };

// From the game's own list (EJobType in its scripts).
inline constexpr uint32_t kCoachDriverJob = 14, kTownCrierJob = 31, kTravellingTraderJob = 41;

inline constexpr uint32_t kWeaponShops[] = {  // in order, for the search; augments count as weapons
    0x0EA46C10,  // Rifle_Flintlock
    0x160C8851,  // Rifle_Clockwork, Crossbow_Repeater, Pistol_Clockwork
    0x1D40372B,  // Pistol_Turret, Pistol_Clockwork
    0x1F8D6379,  // Crossbow_Repeater, Light_Katana
    0x265161E2,  // Pistol_Flintlock
    0x27A7DC0E,  // Rifle_Blunderbuss
    0x28D9CE80,  // Light_Katana
    0x2A4B475A,  // Light_Cleaver
    0x342249F1,  // one of every rusty weapon
    0x46EEB457,  // Rifle_Turret, Rifle_Clockwork
    0x47001DF2,  // Crossbow_Heavy
    0x4B579258,  // Crossbow_Light
    0x5AD82206,  // Pistol_Turret
    0x8D2BC15C,  // Crossbow_Repeater
    0xA20824F6,  // Light_Cutlass
    0xBEE3B3E3,  // Light_LongSword
    0xD5B344FE,  // Heavy_Hammer
    0xD64873D4,  // Augmentations
    0xDD088AC8,  // heavy weapons
    0xE03FECCC,  // Pistol_Clockwork
    0xE7BF496A,  // Rifle_Clockwork
    0xECD9EC94,  // Rifle_Turret
    0xFAA9A204,  // heavy weapons
};
inline constexpr uint32_t kAppearanceShops[] = {  // in order, for the search
    0x0D9DDD39,  // clothes
    0x3C0DADA6,  // Clothes_Gypsy
    0x48ECBCF6,  // tattoos
    0x6791D6F7,  // Clothes_YearOut
    0x68C1977B,  // Clothes_Gypsy, Clothes_Highwayman, Clothes_YearOut
    0x78876409,  // clothes
    0x7CE64EA3,  // Clothes_Will, Dye_Rare
    0x88005ACB,  // Dye_Basic, Dye_Rare
    0x8FA75980,  // clothes
    0x93AB9987,  // Clothes_Wizard, Clothes_Will
    0x93D20235,  // hair, beards, make-up
    0xA34C235B,  // clothes
    0xA80D5506,  // Clothes_Highwayman
    0xAF09A0F5,  // clothes
    0xAF570629,  // Clothes_Bandit
    0xB37AB849,  // clothes
    0xB50C0064,  // Dye_Basic, Accessories_Clothes
    0xCC7195FF,  // Clothes_Poor
    0xEEC4CAA7,  // Clothes_Poor
};

// The coin for a person with this job who carries this shop (0 = none). Nothing for other jobs.
inline std::optional<CoinKind> SellerCoin(uint32_t job, uint32_t shop) {
  if (job == kCoachDriverJob || job == kTownCrierJob) return kOtherCoin;
  if (job != kTravellingTraderJob) return std::nullopt;
  if (std::binary_search(std::begin(kWeaponShops), std::end(kWeaponShops), shop)) return kWeaponCoin;
  if (std::binary_search(std::begin(kAppearanceShops), std::end(kAppearanceShops), shop)) return kAppearanceCoin;
  return kOtherCoin;
}

}  // namespace fable2::hudminimap
