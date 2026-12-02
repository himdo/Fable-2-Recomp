# Co-op: crash after "pick profile": overview

**Status:** no commit yet (research only) · **Commits:** none · **Last checked against:** 57dfcbf (SDK 22ef700)

## What players saw

With a second controller connected, pressing a button on it opened a menu. Choosing "pick profile" crashed the game.

**How much it hurts:** blocking when it happens, because you lose progress since the last save. It only affects players with two controllers.

## What caused it

Not confirmed yet, but there's a likely explanation.

- The menu is the game's own co-op menu, where a second player can join. Picking a profile there asks the system to sign in a second player.
- On a console, a sign-in screen would open. The recomp has no such screen and only one player profile. Instead, it tells the game straight away that a sign-in has finished, even though nobody signed in.
- The game then goes looking for the second player's profile, name and saves. It finds nothing, or finds the first player's saves instead. That is the most likely moment it crashes.

The second controller shouldn't reach that menu at all in version 1.6, where every controller is player 1. The code has a few gaps where a press can still slip through as player 2.

The upcoming co-op option (in review) makes the second player join this way on purpose, so this needs fixing before co-op ships.

## What's different now

Nothing yet. Possible fixes, smallest first:

- treat "pick profile" as cancelled, so the game goes back to the join menu, and the second player can still join without a profile;
- close the gaps that let a second controller through when co-op is off;
- later, give the second player a real profile of their own.

## What players need to do

- **Workaround:** don't press buttons on the second controller during single-player, or disconnect it. If the menu appears, back out of it instead of picking a profile. In co-op, try joining without picking a profile (not yet confirmed to avoid the crash).
- **If this happens to you, please send:**
  - your game version and operating system;
  - how your controllers are connected (USB, Bluetooth or a wireless adapter), and which button opened the menu;
  - `fable2_crash.log`, `fable2_av_probe.log` (if there is one) and the `logs` folder from the game folder.
