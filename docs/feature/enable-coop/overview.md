# Enable co-op: overview

**Status:** open PR #272 · **Commits:** 0e66663, 7f204a0, d6941be, f2e3c65, 692ace9, cd6f344, bf8abbb, 3aee3d3, 5efa5b7, cfc0a1d, 9046ce4, c68058f · **Last checked against:** 431d23c

## What it does

Lets two players play Fable 2 together: player 1 and player 2 each pick, from
the launcher, which device (keyboard & mouse, or one of up to four gamepads)
drives them. Previously every controller was always remapped onto player 1,
so two-player co-op wasn't possible at all.

## What caused the limitation

When two controllers were plugged in, the game's input system remapped all
controller input onto player 1 to work around a bug where pressing a button
on the second controller at the main menu turned the screen black. That
workaround blocked co-op outright, and even once it was relaxed there was no
way to say *which* device should drive *which* player.

## What's different now

The launcher's Advanced Options page has a new **Co-op Device Assignment**
panel:

- An **Enable co-op** checkbox. Off (default) keeps the original single-player
  behaviour unchanged: every controller maps to player 1.
- **Player 1 Device** / **Player 2 Device** dropdowns: Keyboard & Mouse, or
  Gamepad 1-4 (in controller connection order, each labelled with its name —
  "Gamepad 1 — Xbox Wireless Controller" — when the launcher can read one).
  Each player gets exactly the device picked for them — nothing is shared or
  merged between players.
- A separate keyboard map for player 2 (`keyboard_gamepad_map_p2` in
  `fable2_config.toml`), so both players can use the same keyboard with
  different keys if neither has a gamepad.

## What players need to do

To play co-op:
1. In the launcher, open **Advanced Options**.
2. Check **Enable co-op**.
3. Pick each player's device from the two dropdowns, then save.
4. Plug in the gamepad(s) you assigned before starting the game.

**Note:** with co-op enabled, the original black-menu bug can still appear if
a second controller presses a button while the main menu is loading. This is
an accepted trade-off for co-op support; see "Known issues" below.

## Known issues

- With co-op enabled, pressing a button on a second controller at the main
  menu may still turn it black (the bug the old remap-everything-to-player-1
  workaround existed to avoid). Wait for the main menu to finish loading
  before pressing anything on player 2's controller.
- Assigning the same gamepad to both players, or picking a gamepad that isn't
  plugged in, isn't blocked by the launcher; that player's input just won't
  do what you expect until the assignment is fixed.
