# Stuck experience orbs: technical notes

**Status:** no commit yet · **Commits:** none yet · **Last checked against:** 1940984

## Symptom

Some experience orbs are not collected during one long, unbroken hold of RT. The original game has the same problem.

To reproduce it with the limit off (`orb_hold_limit_seconds = 0`):

- **Below the floor:** in Thag's Cave, Shadow Court or Lady Grey's Tomb, kill about seven hobbes, press RT for a second to clear the visible orbs, wait 30 seconds, then hold RT.
- **Wedged:** in the Temple of Shadows, orbs of about 0.13 m radius around (208.04, 170.92, 115.37), hero at (210.6, 172.3, 115.4). In Ravenscar, orbs at (190.02, 138.75, 30.36), hero at (185.6, 138.2, 26.9).

## Root cause

`ExperienceOrb_Update_82523E10` runs 15 times a second for each orb. While absorb is on it sets the orb's velocity straight at the hero, at 7 to 10 m/s, with the upward part halved. It has its own rescue: each tick in which the orb's speed towards the hero is below 0.1 m/s adds 1/15 s to a timer at +60, and at 1 second it calls `ExperienceOrb_Collect_82526510` at any distance. The timer is cleared when absorb goes off. Two kinds of orb never fill it.

- **Below the floor (Verified in the game).** A few drops fall through the floor and keep sinking; after 30 seconds some were more than 200 m down. With the upward part halved they climb at about 3 m/s. They really are approaching, so the timer doesn't run, and letting go of RT makes them sink again.
- **Wedged (Verified in the game).** The orb moves by about a millimetre, but its physics body keeps reporting 0.10 to 0.19 m/s towards the hero, so the timer stops and starts or doesn't run at all.

What makes a drop fall through the floor hasn't been worked out. Drops appear above the ground, and none of 88 fusions was followed by a fall. The frame rate makes no difference to wedged orbs (30 and 60 FPS compared).

## What changed

- `src/core/orb_hold_limit.h`: `HoldClock` counts the ticks each orb has been absorbed without a break. The count starts again when absorb stops, when there is a gap of more than half a second, or when the address belongs to another entity.
- `src/core/fable2_hooks.cpp` and `fable_2_manifest.toml`: `fable2_hook_orb_hold_tick` runs just before the game's speed check (0x82524404). At the limit it sets the speed to 0 and the rescue timer to 1 second, so the game's own code collects the orb on that tick. `fable2_hook_orb_hold_reset` forgets the count where the game collects an orb (0x82524434) and where it clears its own timer (0x82524444). The 1 second rescue is unchanged.
- `[patches] orb_hold_limit_seconds` in `config/fable2_config.toml` and `src/core/fable2_config.cpp`, 6.0 by default, 0 for the original behaviour. Like most rendering patches it has no launcher switch.

6 seconds leaves ordinary orbs alone: of 4,311 orbs that started near or above the floor, 99% were in within 3.1 seconds.

Functions named:

| Address | Name | Was |
| --- | --- | --- |
| 0x82523E10 | `ExperienceOrb_Update_82523E10` | no entry |
| 0x82526510 | `ExperienceOrb_Collect_82526510` | no entry |

## Verification

On Windows 10 with Direct3D 12, in single-player. Every hold is unbroken, with the level's own creatures removed first. "Off" is `orb_hold_limit_seconds = 0` on the first build of the change (based on 3d3e8ef); "on" is this branch with the default of 6.

| Case | Off | On |
| --- | --- | --- |
| Drops that sank for 30 s (Shadow Court, Lady Grey's Tomb, Thag's Cave) | 3 of 5 not collected in 45 s, from 200 to 235 m down | all 7 collected by 6.0 s, the deepest from 303 m down |
| Wedged orbs, Ravenscar | 3 of 39 not collected in 25 s | 48 of 48 collected, slowest 6.0 s |
| Wedged orbs, Temple of Shadows | 48 of 48 collected, slowest 18.4 s | 48 of 48 collected, slowest 6.0 s |
| Ordinary fights (Bower Lake, Hobbe Cave, Treasure Island), orbs that started near or above the floor | 289 orbs, median 1.1 s | 285 orbs, median 1.1 s, slowest 2.5 s |

- Holding RT for 4 s, letting go for under a second and holding again collected a sunken orb 5.9 s after the second press, in 3 of 3 tries.
- The wedged orbs were spawned with the console's `orbspawn`. No fresh drop from an enemy wedged at either spot, but drops that fuse reach the same size.
- After a sunken orb was collected the XP counters came up on screen, as for any other orb. The amount added wasn't checked.
- `python -m pytest`: 958 passed, 27 skipped, 9 xfailed before; 960 passed, 25 skipped, 9 xfailed after. No Python tests were added; the two extra passes are existing tests that were skipped in the fresh checkout, before the game was built.
- `tests\run_native_tests.cmd`: all pass, including the new `tests/native/test_orb_hold_limit.cpp`. The launcher tests pass.
- `python tools/check_manifest_names.py --base origin/master` and `check_manifest_collisions.py`: OK.
- No scenario was added: the console commands can't tell how many orbs are left.

## Not tested

- Co-op. When the orb is more than 2 m from both of the points the update measures to, the game can skip the rescue code, and with it the tick hook. This looks like the co-op case (Inference), so the game's own behaviour should remain there.
- Linux and Vulkan.

## Follow-ups

Orbs still fall through floors. Finding out why would let them be collected in view.
