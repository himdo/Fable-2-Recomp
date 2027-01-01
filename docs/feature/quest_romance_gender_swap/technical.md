# Quest Romance Gender Swap: technical

**Status:** open PR #363 · **Commits:** 1318b16 · **Last checked against:** 85ff8f0

`[patches] quest_romance_gender_swap` (bool, default false, read at start-up). Code: `src/core/quest_romance.h` (no game needed, tested by `tests/native/test_quest_romance.cpp`), `src/core/hotfunc/lua/ScriptPatches.cpp` (the version) and `src/core/hotfunc/quest/QuestRomance.cpp` (Alex's preference).

## The version of the quest

The quest is `QO240_HauntedShore`. Its main thread compares the hero's gender with `EG_MALE` in one place and keeps the outcome in `PlayerIsMale` (Verified in the script's bytecode, the same in both script banks). The ghost, the Alex, the scenes and the objectives all go by `PlayerIsMale`.

- The check runs every 2 seconds while the ghost's region is loaded, until the quest is accepted. It switches the right ghost's layer on and the other's off, so a save from before that point changes version by itself, in both directions.
- From then on `PlayerIsMale` is part of the quest's saved state and isn't worked out again.

`LuaUndump_LoadFunction_82A36D00` is Lua's own loader of one compiled function. The wrapper looks at each function it returns: one with the constant `QO240_VictorLayer` that holds the whole check (`FindGenderCheck`) gets the A bit of its `EQ` instruction flipped, which turns "equal" into "not equal". It finds the check by its contents, not by a position, and does nothing if it isn't there exactly once. Game files aren't touched.

## Alex's preference

Both Alexes have `EGP_OPPOSITESEX` (0) in the game's data. `DoesPlayerFitGenderPreference` was false for the female Alex with a female hero (measured in game), and courting and marrying depend on it.

`LuaOpinionReaction_DoesPlayerFitGenderPreference_8226B098` is that check, for scripts and for the 14 native callers. When it says no, the option is on, the person is Alex, they like the opposite sex and have the hero's gender, the wrapper sets their preference to `EGP_SAMESEX` the way `LuaOpinionReaction_SetGenderPreference_82755E98` does (+512 and the byte at +516 of the opinion component) and asks again.

Alex is known by the row of `globals.gdb` the entity was made from (entity +28): `0xB9B3BA2B` `QO240_AlexFemale`, `0x21A47989` `QO240_AlexMale` (Verified in the file and in game with `GetRecord():GetID()`).

The changed preference is part of the save, so it stays when the option is switched off later.

## Tested

In game, Windows, 2026-12-31, in a copy of the install; the hero is female unless noted. "Ring" is `BehaviourReceiveGift.RefuseRing`, the game's own answer to a proposal, with a 5-star ring and full love.

| Option | Case | Result |
| --- | --- | --- |
| off | Ring, female Alex | refused, `WRONG_TYPE` |
| on | Ghost's shore, on a save from before the option existed | Victor, female Alex |
| on | Ring, female Alex | accepted |
| on | Male hero (`entitytype CreatureHero`) | Victoria; the male Alex accepts the ring, the female Alex's preference is untouched |
| off | Save with the swapped quest accepted and Alex met | still swapped, Alex still accepts |
| off | Save made with the option on, quest not accepted yet | back to Victoria; the female Alex refuses again |

The swapped quest was played from the ghost to the end screen: look at the ghost, accept, Alex's two scenes, the choice of note or marriage, the wedding and Victor's last scene. Alex's love, the engagement, the wedding and the travelling were done from the console, and so was the quest's 7-second wait after accepting.

Again on 2027-01-01 after the move to SDK 0.15 (Windows, Vulkan only): with the option on and a female hero, Victor is the ghost and the female Alex accepts the ring. The other rows were not repeated.

Not tested: courting and the wedding by hand, the ending with the rejection note, co-op, the other language versions, Linux.
