# Fix: family members deleted or killed by scripts

**Status:** open PR #364 · **Commits:** 9b75594 · **Last checked against:** 85ff8f0

**Option:** `[patches] family_protection` (default `true`, read when the scripts load)

## Root causes

| What | Where | Why |
| --- | --- | --- |
| Region clean-ups | `quests/miscfunctions.lua` `ScriptFunction.TurnOff{Transients,Whores,CoachDrivers}InLevel`; `ai/aimanager.lua` `AIManager.OnLevelLoad` (two loops) | `villager:Destroy()` for everyone with the job, no family check |
| Monk quest | `quests/qc085_monksquest2.lua` `Update`, filter `FilterMonks` | Deletes every adult male monk |
| Alex | `quests/qo240_hauntedshore.lua` `QO240_AlexSaveFromDeathThread`, lines 1367 and 1381 | Kills Alex below 20% health, whoever did it, also after the wedding |
| Evicted, then married | `PlayerFamily_Marry_82824C38` leaves the evicted flag (+165 of the villager component) set | `BehaviourEvicted` walks them out and deletes them. `Villager_Evict_827A0BB0` itself refuses family members |
| Baby left behind | `PlayerFamily_MoveHousehold_8281CF60` | Asks `ManagedLocations_PickFreeSpot_829229C0` for a free cot (48), bed (27), then clear floor (11), but branches past the placement after the third call (0x8281DCB0). Normal houses have one cot and one bed; `BWTower` and `GravekeeperHouseFinal` have none of the three. Babies fetched from another region are placed next to the house first, so only those already in the region are left |
| Family off the house's list | `Building_EvictAll_8274E050`, from "Buy and Move In" (`HouseSign_MoveIn_825984F0`) and the marital home (`HouseSign_MakeFamilyHome_82598850`) | Takes each resident off the list, then evicts them. `Villager_Evict_827A0BB0` refuses family, whose home stays the house. `Ownership_SellProperty_828B01C8` only frees residents on the list. Loading the region rebuilds it |
| Lady Grey | `Villager.SetEvicted` = `LuaVillager_SetEvicted_827A0DE0` | Its address is only built in code, so codegen missed it and the dispatcher stopped the game |

### Who can be married

The clean-ups of only guards and sheriffs (`TurnOffGuardsInLevel`, `QO400_Derek.DestroyAllSheriffs`) or only ship captains (`TurnOffShipCaptainsInLevel`) are left alone, because the hero can't marry one of those. Read in `globals.gdb`, the scripts and the generated code:

| Job | Can be married | Why |
| --- | --- | --- |
| Guard, sheriff | no | `GenderPreference` 3, `EGP_ASEXUAL`: `LuaOpinionReaction_DoesPlayerFitGenderPreference_8226B098` says no, so `BehaviourReceiveGift.RefuseRing` refuses every ring. Farmer Giles (`QO100`) is built on the guard's row and isn't asexual, but has `CanReceiveGift` 0, so he can't be given one |
| Ship captain | no | `BehaviourReceiveGift.CanAcceptGift` refuses every gift |
| Prostitute, coach driver | yes | |
| Traveller | most | One of the five rows can also draw an asexual personality |
| Monk | some | The pious personality is asexual, the rarer deviant one isn't |

`PlayerFamily.Marry` and `PlayerFamily.CanMarry` don't look at any of this, so a marriage made through the console proves nothing here.

## Fix

- **Script functions** are changed in memory as Lua loads them (`LuaUndump_LoadFunction_82A36D00`, `src/core/hotfunc/lua/ScriptPatches.cpp`). `src/core/family_protection.h` finds the place by what the function does, not by address, and inserts eight instructions: `PlayerFamily.IsFamilyMember(GetPlayerHero(), villager)`, or `IsMarriedTo` for Alex, and a jump past the deletion. Jumps are moved along. `FamilyProtection.cpp` resizes the arrays through Lua's own allocator.
- **Only functions that never wait are made longer.** Scripts stopped halfway are written into saves with their position, which would then be wrong. `QC085_MonksQuest2.Update` waits, so its filter is changed instead.
- **Marriage**: an override of `PlayerFamily_Marry_82824C38` clears the evicted flag afterwards.
- **Moving** (`src/core/hotfunc/family/FamilyHousing.cpp`): the hook `fable2_hook_family_move_baby` at 0x8281DCB0 uses the clear-floor spot. Without one, the wrapper of the move calls `Entity_PlaceNear_8256B730` with the distance the move itself uses.
- **House list** (same file): the wrapper of `Building_EvictAll_8274E050` notes the residents, and afterwards adds back those whose home is still this house (`Building_AddOccupant_8274BBF0`).
- **Lady Grey**: the function is registered in the manifest (not behind the option).

### Saves

Alex's two conditions are closures that the save stores with their code. So a save made during that quest by an older version keeps the old rule (tested: Alex still dies), and one made with the fix keeps the new one. It only uses functions of the game, so it loads without the fix too.

## Verification

Native test: `tests/native/test_family_protection.cpp`. All 10408 functions of `gamescripts.bnk` and 10484 of `gamescripts_r.bnk` went through the same code: 9 checks went into 8 functions of each, all meant to be, and none of those functions waits.

In game (Windows, save started from a test copy, villagers married through the console):

| Check | Without | With |
| --- | --- | --- |
| Prostitute spouse, clean-up of Bloodstone | deleted (read in the script) | stays, the 2 others go; still there after leaving and coming back |
| Coach driver spouse, clean-up of Bowerstone Market | deleted (read in the script) | stays (the only one there); still there after leaving and coming back |
| Traveller spouse, clean-up of Bowerstone Market | deleted (read in the script) | stays, the 4 others go |
| Region clean-up on loading (`AIManager.OnLevelLoad`), with a sheriff husband as the spouse | deleted | stays, the other sheriff goes |
| Monk husband, the quest's own filter | chosen | not chosen, the 5 others are |
| Alex, married, 10 of 70 health | dies | lives; also after saving and loading |
| Alex, not married, 10 of 70 health | dies (read in the script) | dies |
| Alex, married, sacrificed | dies | dies |
| Married after being evicted | leaves, deleted | stays |
| `Villager.SetEvicted(villager, true / false)` | game stops | works |
| Move in where the spouse lives, 2 strangers there too | list empty | strangers evicted, spouse and baby listed |
| Selling that house at once | family keeps the sold house as home | family has no home, as after any sale |
| Three babies, farmhouse to farmhouse | third stays in the old house, also after a day and a region reload | all three move |
| Six babies to one farmhouse, region left and entered again | not tried | all six in the house |
| Babies already in the region, to Brightwood Tower / the Gravekeeper's Mansion | one baby: stays | six babies: all next to the house, the hero can walk to them |

The housing rows ran the sign menu's own functions through a temporary console hook, not the menu itself.

Again on 2027-01-01 after the move to SDK 0.15 (Windows, Vulkan only): the prostitute and coach driver spouses, the villager married after being evicted, `Villager.SetEvicted`, moving in where the spouse lives, and a baby already in the region moving to a house without a spot. The log shows the changes for Alex and the monks; those two were not played again.

Not tested: the quests played from start to end (also those that sell the Tower, the Mansion and Castle Fairfax), Lady Grey herself being evicted, a left-behind baby growing up or being fetched by another move, and saving and loading after a move.

## Checked and fine

The bartender job, the assassination targets' stored copies, villagers a quest renames, the return from the Spire (baby grown up, wife and child stored and fetched), 279 days away with and without gold, the engine's own evictions, and the kidnap and Temple of Shadows quests (read only).
