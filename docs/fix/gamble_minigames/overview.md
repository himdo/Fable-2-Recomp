# Gambling minigames on PC: overview

**Status:** in review (branch `fix/gamble-minigames`) · **Commits:** — · **Last checked against:** f80eb74

## What players saw

The pub gambling games (Keystone, Spinnerbox, Fortune's Tower) were made for an Xbox controller
and a 16:9 TV. On PC:

- **The screen was stretched** on windows wider than 16:9.
- **Choosing things was awkward.** Keystone's board is chosen with WASD, so diagonal spaces were
  hard to reach, and moving the mouse changed the bet.
- **The button prompts showed Xbox buttons**, even though the rest of the game shows keyboard keys.

## What changes

- The games stay 16:9 in the middle of a wide window. If the window changes shape after the game
  started (for example a 16:9 window maximized on a wide screen), the tables show black bars at the
  sides instead, as the original game does, because part of the table's picture keeps the shape
  the game started with. Leaving the table goes back to the full window.
- While a table is open the mouse points at the board with a gold pointer drawn in the game's
  style (the Windows arrow is hidden over the game). In Keystone, including the Bloodstone
  variant, pointing at a space chooses it. Moving the mouse no longer changes the bet. The pointer
  hides when you stop using the mouse or play with a controller. In all three games, pointing at
  a line of a menu (the first menu, the Esc menu, the bank) selects it, and clicking uses it.
- In the games' paper dialogs (quit, bank, cash-out, help, …) the button prompts are clickable
  words while you use the mouse: clicking "Cancel" cancels, "Confirm" confirms, and the word under
  the pointer grows. With keys or a controller the key icons come back. A click
  elsewhere on the paper does nothing; right click still goes back. In menus with a list, the
  "Select" prompt is hidden while you use the mouse (click the line instead) and the other one is
  centred; the pause menu shows no prompts with the mouse, since its first line resumes. On the Get Chips / Pay Debt
  slider, press or drag on the bar to set the amount, or use the wheel.
- The row of hints at the bottom of a table (Spin, Payouts, Bank, Stats, …) can be clicked too:
  clicking one does what its key does, and the hint under the pointer turns red. Adjust Bet is
  the wheel, so it isn't clickable.
- The table controls:

  | Key | Does |
  | --- | --- |
  | Left click | place a bet (A) |
  | Right click | lower a bet, or go back (B) |
  | Mouse wheel | raise or lower the bet |
  | Q | the bank (Y) |
  | E | move on from the arch bets to the inside bets (X) |
  | F | the odds |
  | Esc | the quit menu |

  Every other key works as in the rest of the game.
- The prompts show these keys (the same keycaps as the rest of the game, sized like the game's
  own buttons) when you play with keyboard and mouse, and the Xbox buttons with a controller,
  switching as soon as you change device.

## How

The games are small Flash movies. When the game starts, the recomp writes adjusted copies next to
them (the originals are untouched) and loads those when you sit down at a table.

## Settings

In the launcher's Advanced options, the **Pub games** panel (or `fable2_config.toml`, `[input]`):

- `pubgame_mouse_cursor` (default on). Off keeps the mouse as the camera stick at the tables, and
  the normal keys, as before.
- `pubgame_key_map` (default `"LMB:A,RMB:B,E:X,Q:Y,F:LT"`): the table controls above, in the
  `keyboard_gamepad_map` format. A key listed here replaces what it does elsewhere, only at the
  tables. The prompts follow it after a restart. In the launcher it is edited like the main
  keybinds (click a key box, press the key); it is greyed out while the cursor is off.

## Not covered

- The controller picture on the games' help "Controls" page.
- Spinnerbox and Fortune's Tower have no board spaces to point at; the keys, the wheel and the
  hints at the bottom work there.

## Known issue

Some letters and digits sometimes draw broken in the games' text. The original movies do it too
(checked with the debug cvar `pubgame_movie game`), so it isn't caused by this fix; it is a
separate rendering problem to be fixed on its own.
