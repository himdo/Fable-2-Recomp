# Co-op: every controller is player 1: overview

**Status:** no commit yet (research only) · **Commits:** none · **Last checked against:** 57dfcbf

## What players saw

With two controllers connected, both control the same hero, so you can't play couch co-op.

**How much it hurts:** blocking for co-op players. Single-player is unaffected.

## What caused it

It's on purpose, as a workaround. In 1.5.1, co-op worked, but pressing A on the second controller at the title screen turned the screen black. Version 1.6 avoided that by treating whichever controller you press as player 1. That fixed the black screen, but it also turned off co-op.

The black screen happens because the game expects the second controller to belong to a guest player, and the recomp doesn't yet pretend one exists.

## What's different now

Nothing in a release yet. A fix is in review: it adds a co-op switch to the launcher and lets you choose which controller (or keyboard and mouse) is player 1 and player 2.

## What players need to do

- **For now:** if you want co-op, use version 1.5.1. Press A on the title screen with the controller you connected first, then let player 2 join in game with Start.
- **When the fix is out:** turn on co-op in the launcher's advanced options and choose each player's device. The launcher lists each controller by number and name, such as "Gamepad 1 - Xbox Wireless Controller". With several controllers of different brands, the order may not match the game's, so check who's who before you start.
