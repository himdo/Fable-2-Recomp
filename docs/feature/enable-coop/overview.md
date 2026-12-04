# Enable co-op: overview

**Status:** open PR #272 · **Commits:** 0e66663, 7f204a0, d6941be, f2e3c65, 692ace9, cd6f344, bf8abbb, 3aee3d3, 5efa5b7, cfc0a1d, 9046ce4, c68058f, 36c3d66 · **Last checked against:** 431d23c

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

The launcher's Advanced Options page has a new **Co-op** panel:

- An **Enable co-op** checkbox. Off (default) keeps the original single-player
  behaviour unchanged: every controller maps to player 1.
- **Player 1 Device** / **Player 2 Device** dropdowns: Keyboard & Mouse, or
  Gamepad 1-4 (in controller connection order), each marked "(connected)" or
  "(not connected)" so a player can tell how many gamepads are plugged in
  without guessing. The list follows controllers being plugged in and
  unplugged while the page is open. Each player gets exactly the device
  picked for them — nothing is shared or merged between players.
- Picking the gamepad the other player already has swaps the two players'
  devices rather than giving them both the same pad. Both players on
  **Keyboard & Mouse** is a real setup, not a clash: they get separate maps.
- A **Player 2 Keyboard** panel for player 2's own keys, with the same
  press-a-key editor as player 1's. It appears whenever player 2 is on the
  keyboard. Player 2 also gets camera bindings (`RStickUp` and friends),
  because the mouse stays with player 1.
- A line under the dropdowns saying what the current pick means and which key
  player 2 joins with, plus a warning if the two keyboard maps share a key
  (which would move both heroes at once).

## The black main menu is fixed, not traded away

Player 2's device reports *not connected* until a game is actually running, so
a press on player 2's pad can never reach Fable II's front end — which is what
used to turn the main menu black. Player 2 connects on its own within about a
quarter of a second of the world coming up, stays connected through menus,
dialogue, cutscenes, loading screens and the co-op join screen, and
disconnects again when you quit to the main menu. Nobody has to wait or be
careful.

## Joining actually works now

When the second player presses Start, Fable II shows its own join screen,
asking whether that player wants to use their own profile or play with player
1's heroes. Two things were wrong with it:

- **Player 2 couldn't operate it.** The screen covers the world, and the first
  version of the gate above read "something is covering the world" as "player
  2 has left", so about two seconds after the screen appeared player 2's
  controller went dead — on the one screen that was waiting for them to
  choose.
- **Choosing a profile froze the game.** On an Xbox 360 that row opens the
  system sign-in overlay. There is no such overlay here, and the game waited
  for it to appear for ever, on the thread that runs everything.

Player 2 is now simply treated as signed in on player 1's profile while a game
is running — which is what "use player 1's heroes" means anyway, and all this
runtime can offer, since it hosts a single Xbox profile. The screen no longer
asks for a sign-in it can't get, and nothing is left waiting for a window that
never opens.

## What players need to do

To play co-op:
1. In the launcher, open **Advanced Options**.
2. Check **Enable co-op**.
3. Pick each player's device from the two dropdowns.
4. If player 2 is on the keyboard, check their keys in the **Player 2
   Keyboard** panel (the default is the numpad, so it never collides with
   player 1's WASD).
5. Save, plug in the gamepad(s) you assigned, and start the game.
6. Load your save as usual. Once you are in the world, player 2 presses
   **Start** (NumpadEnter on the default keyboard map) to join.

## Known issues

- Picking a gamepad that isn't plugged in isn't blocked: that player simply
  has no controller until the pad is connected or the assignment is changed.
- Player 2 on the keyboard has no mouse, so their camera is whatever keys they
  bind to `RStickUp`/`RStickDown`/`RStickLeft`/`RStickRight`. The shipped
  numpad default has no spare keys for it.
- The "(connected)" marks come from Windows' own gamepad list, which can't see
  a non-XInput pad the game itself can (e.g. a DualSense over native
  Bluetooth). Such a pad works but isn't counted in the dropdown.
- Player 2 has no separate profile: they play on player 1's, so there is no
  way for a second player to bring their own hero or keep their own
  achievements and saves. That is a limit of the runtime (one Xbox profile),
  not of this feature.
- How far the join goes after the profile screen — the second hero appearing
  and being playable to the end of a session — has not been tested on two
  controllers yet; see `technical.md`.
