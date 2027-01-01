# Family protection: overview

**Status:** open PR #364 · **Commits:** 9b75594 · **Last checked against:** 1940984

## What players saw

Spouses vanished or died for no visible reason:

- a husband or wife who was a **guard or sheriff** (or a prostitute, coach driver, ship captain or traveller) was gone after a quest had cleared their region;
- a husband who was a **monk** in Oakfield was gone after the second monk quest;
- **Alex**, married at the end of "Till Death Do Us Part", dropped dead after being hurt;
- a villager who had been **evicted** before the wedding walked out of the region and never came back;
- the game stopped with an error when **Lady Grey** had been evicted.

Two more were about the family's house:

- a **baby stayed behind** in the old house when the family moved, and never followed;
- after **"Buy and Move In"** on the house your spouse already lives in, the house counted as empty. Selling it right away left your family tied to a house that was no longer yours.

## What caused it

The first four are in the original game. Quests delete villagers by their job and never ask whether one of them is family. Alex's quest kills Alex at low health, which is one of its endings, and keeps doing so after the wedding. And an evicted villager stays evicted after marrying you; only Lady Grey's quest takes that back, for her. Doing so stopped the recomp, because it had never been told about the game function that does it.

The two about the house are in the original game as well. A baby is carried to a cot, else a bed, else a free bit of floor, but the game forgets to use the floor. So the third baby in most houses stayed behind, and every baby in Brightwood Tower and the Gravekeeper's Mansion, which have no such places at all. And moving in evicts everybody: your family refuses to go, but was already crossed off the list. That lasted until you left the region and came back.

## What's different now

Your spouses and children are left out of all of these. Babies always move along: to the free floor, or next to the house if it has no room for them. And family who stay in a house stay on its list.

Everyone else is treated as before, an Alex you haven't married can still die, and so can one you sacrifice at the Temple of Shadows.

Your family can still be killed in a fight, leave you when they are unhappy, be kidnapped, or be lost to the choice at the end of the story. Those are part of the game.

## What players need to do

Nothing. `family_protection = false` under `[patches]` in `fable2_config.toml` brings the original behaviour back (after a restart).

One limit: a save made **during** Alex's quest, by a version without this fix, keeps the old rule for Alex until that quest is over.

A baby who was already left behind is not fetched by itself. Moving the family once more should bring the baby along, but that is not tested.
