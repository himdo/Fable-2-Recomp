# Same Sex Children: technical

**Status:** open PR #363 · **Commits:** 1318b16 · **Last checked against:** 85ff8f0

`[patches] same_sex_children` (bool, default false, read at start-up). Code: `src/core/same_sex_children.h` (no game needed, tested by `tests/native/test_same_sex_children.cpp`) and `src/core/hotfunc/lua/ScriptPatches.cpp`, which changes the scripts in memory as they are loaded.

## The two checks

Verified in the scripts' bytecode, the same in both script banks.

- **The birth**, `SexFunction.Begin` (`miscellaneous/sexfunctions.lua`, line 103): a partner counts when their gender isn't the hero's and `PlayerFamily.CanHaveChildWithThisEntityOnThisLevel` says yes. The jump taken for equal genders gets a distance of 0, so only the second condition is left.
- **The bed's menu**, `OnActionUseBed.Sex` (`miscellaneous/actionusescripts/onactionusebed.lua`, lines 224-225): a variable that enables the protected choice becomes false when the hero and all followers are female. That `false` is turned into `true`. The next check, whether the hero has a condom, stays.

Both are found by what they do, not by position, and left alone if they aren't there exactly once. The log says `[same_sex_children]` once for each.

`LuaPlayerFamily_CanHaveChildWithThisEntityOnThisLevel_8282A0F0` doesn't look at gender: the spouse is alive and in the hero's family, none of their children is a baby (`PlayerFamily_SpouseHasNoBaby_8281F818`), and the spouse has a home. It also skips a spouse whose family entry has the byte at +84 set. What sets that is not known; it happened in game to a second spouse in the same town, whatever the genders. The script of the spouse after a birth (`BehaviourSpousePostChildBirth`) doesn't look at gender either.

## Tested

In game, Windows, 2026-12-31, in a copy of the install. The marriages, the homes and the scene (`SexFunction.Begin`) were set up from the console.

| Option | Case | Result |
| --- | --- | --- |
| on | Female hero and wife | a baby |
| on | Male hero (`entitytype CreatureHero`) and husband | a baby in the spouse's home; the film and the family tutorial as usual |
| on | Male hero and husband, protected | no baby |
| on | Male hero and wife | a baby, as before |
| on | Bed's menu, two women | "protected" offered with a condom, greyed out without |
| off | Save with the two husbands' baby | still there |
| off | Female hero and wife | no baby, "protected" greyed out with a condom |

Again on 2027-01-01 after the move to SDK 0.15 (Windows, Vulkan only): with the option on, a female hero and wife have a baby, and "protected" is offered with a condom and greyed out without. The other rows were not repeated.

Not tested: the whole thing by hand from courting on, the child growing up over time, co-op, the other language versions, Linux.
