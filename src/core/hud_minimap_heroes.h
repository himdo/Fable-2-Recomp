// The Heroes on the HUD mini-map: Hammer, Garth, Reaver and Theresa
// (docs/feature/hud_minimap/technical.md).
//
// An entity knows the row of the game's database (data/Globals/globals.gdb) it was made from, and
// the story has a row of its own for these four in nearly every quest. This is every row that
// descends from Hammer's, Garth's, Reaver's or Theresa's first one (the "parent" field), with its
// name where that is known. QC180_Judge1, somebody else made from Theresa's, is left out.
#pragma once

#include <algorithm>
#include <cstdint>
#include <iterator>

namespace fable2::hudminimap {

inline constexpr uint32_t kHeroTemplates[] = {  // in order, for the search
    0x06F48416,  // Garth: QC160_Garth
    0x0A3F3369,  // Hammer: HammerMonkTemplate
    0x0F3DB12E,  // Theresa: QC240_Theresa
    0x111B1903,  // Theresa: QC075_Theresa
    0x1202C107,  // Hammer: HammerOldTemplate
    0x13C4F30F,  // Hammer: Hammer
    0x1852EF0B,  // Hammer: QC160_Hammer
    0x19FED4C5,  // Garth
    0x1DA704D2,  // Garth: QC130_Garth
    0x25C10443,  // Theresa: QC220_Theresa
    0x308A4B94,  // Hammer: QC240_Hammer
    0x3B99D262,  // Garth: QC140_Garth
    0x3CA73799,  // Theresa: QC010_Theresa
    0x3E1AB13E,  // Garth
    0x40FB0D3D,  // Hammer
    0x41645911,  // Theresa: GuildTheresa
    0x47CB1D7D,  // Reaver: Reaver
    0x484F12A5,  // Hammer: QC085_HammerRVS
    0x4907E613,  // Garth
    0x4A1B054C,  // Reaver: QC200_Reaver
    0x4CF208D3,  // Hammer
    0x507E192B,  // Garth: QC200_Garth
    0x5A7727FA,  // Reaver
    0x5BAF07F2,  // Hammer: HammerTemplate
    0x5DCE91D9,  // Garth: GarthTemplate
    0x6167BB94,  // Theresa: CreatureVillagerScriptedTheresa
    0x62E75F13,  // Hammer: HammerMonkTemplateCopy
    0x65317283,  // Hammer: QC085_OutroHammer
    0x65EF9F2A,  // Hammer: GuildHammer
    0x66EC88E7,  // Hammer: QC110_Hammer
    0x68283447,  // Reaver
    0x68EA203C,  // Garth: QC220_Garth
    0x699D9FBA,  // Theresa: Theresa
    0x6AD2197A,  // Garth
    0x705E5B72,  // Hammer
    0x768708E5,  // Theresa
    0x7A526E6B,  // Hammer
    0x7B79DC44,  // Garth
    0x86AB4185,  // Hammer: QC120_Hammer
    0x86AE0976,  // Garth
    0x9429564D,  // Theresa: QC085_Theresa
    0x9600C530,  // Reaver: ReaverTemplate
    0x965338D8,  // Hammer
    0x9923B447,  // Reaver: QC220_Reaver
    0x99352E7F,  // Theresa
    0x9B45B65F,  // Hammer: QC220_Hammer
    0x9CBF1907,  // Theresa: QO880_Theresa
    0xA1318847,  // Garth: QC010_Garth
    0xA3245680,  // Hammer
    0xA72786CB,  // Garth
    0xA77244D4,  // Theresa: QC060_Theresa
    0xA82FE402,  // Hammer: QC080_Hammer
    0xA8EE9D22,  // Hammer
    0xA9682444,  // Hammer
    0xA970F227,  // Hammer
    0xABDAC9D3,  // Garth
    0xB218124D,  // Garth: QC240_Garth
    0xB291768C,  // Theresa
    0xB9D00DBA,  // Theresa: QC160_Theresa
    0xBA206251,  // Hammer
    0xC5EB86E3,  // Theresa: QC200_Theresa
    0xC9D28C10,  // Hammer
    0xCA820603,  // Reaver: QC180_Reaver
    0xCC5D642F,  // Hammer
    0xD326198C,  // Hammer
    0xDBEB4DF1,  // Reaver: QC240_Reaver
    0xE1CCD260,  // Reaver
    0xE3CB839F,  // Garth
    0xF01EA069,  // Hammer
    0xF2DBB8BF,  // Hammer: QC130_Hammer
    0xF540273F,  // Garth: QC090_BWGarth
    0xF7202978,  // Hammer: QC200_Hammer
    0xFEC0036B,  // Garth
};

inline bool IsHeroTemplate(uint32_t id) {
  return std::binary_search(std::begin(kHeroTemplates), std::end(kHeroTemplates), id);
}

}  // namespace fable2::hudminimap
