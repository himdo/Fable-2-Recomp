# Enable co-op: overview

**Status:** open PR #272 · **Commits:** 0e66663, 7f204a0, d6941be, f2e3c65, 692ace9, cd6f344, bf8abbb, 3aee3d3, 5efa5b7, cfc0a1d, 9046ce4, c68058f, 36c3d66, 89266e4, 43d609e, c9634ff, e651d13, 71006e7 · **Last checked against:** 431d23c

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

## The button prompts speak to both players

The prompts the game draws — the A on the menu medallion, the B on a Back
button, the icons on every "press this" hint — used to be whatever player 1
had. With player 1 on the keyboard, the player holding a pad read "Space" and
"Tab"; with player 1 on a pad, the player at the keyboard got button icons and
had to remember which key each one was.

There is one screen and one copy of each of those pictures, so neither answer
can be right for both. When the two players are on different kinds of device,
the prompts now carry **both**: the key, at full size, with the button it
stands for as a small badge in the corner — a green A, a red B, the left
bumper. Each player reads the half that is theirs.

Nothing changes when both players are on pads (the game's own icons) or both
on the keyboard (keycaps), and nothing changes in single-player.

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

This was played through on a real save: second player presses Start, picks
their henchman on the screen (it responds to them now), both players accept,
and the second character appears beside the hero and walks around under player
2's control.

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

- The corner badge is small: on a face button it is the colour that tells the
  two apart (green A, red B, yellow Y, blue X), not the letter, and on the
  shoulder and trigger icons it is the shape. A label too long to leave the
  corner free ("Tab", "RMB", the WASD grid) shrinks a little to make room.
- **Don't use "Select Save" on player 2's side of the join screen.** There is
  no second Xbox profile here, so it opens a list with no usable save in it
  ("this saved game is corrupted") that no button closes — the game keeps
  running, but that screen has to be escaped by restarting it. Player 2 should
  just press **Accept**: their gold and experience are shared with player 1 as
  the sliders say, they simply have no save file of their own.
- The warning that comes up while joining ("the player profile ... was
  removed") is this runtime having one profile, not a problem with the save.
  Continue past it.
- Picking a gamepad that isn't plugged in isn't blocked: that player simply
  has no controller until the pad is connected or the assignment is changed.
- Only when **both** players are on the keyboard does player 2 get the numpad
  map, and then they have no mouse: their camera is whatever keys they bind to
  `RStickUp`/`RStickDown`/`RStickLeft`/`RStickRight`, and the shipped numpad
  default has no spare keys for it. A player 2 who is the only one on the
  keyboard uses the ordinary keyboard & mouse controls instead, mouse camera
  included.
- The "(connected)" marks come from Windows' own gamepad list, which can't see
  a non-XInput pad the game itself can (e.g. a DualSense over native
  Bluetooth). Such a pad works but isn't counted in the dropdown.
- Player 2 has no separate profile: they play on player 1's, so there is no
  way for a second player to bring their own hero or keep their own
  achievements and saves. That is a limit of the runtime (one Xbox profile),
  not of this feature.
- The join was played through on one keyboard driving both players, not on two
  physical gamepads, and only for the first minute of co-op; see
  `technical.md`.
