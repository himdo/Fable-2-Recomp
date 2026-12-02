# Co-op: crash after "pick profile": overview

**Status:** no commit yet (research only) · **Commits:** none · **Last checked against:** 57dfcbf

## What players saw

With a second controller connected, pressing a button on it opened a menu. Choosing "pick profile" crashed the game.

**How much it hurts:** blocking when it happens, because you lose progress since the last save. It only affects players with two controllers.

## What caused it

Not known yet. The menu is most likely the game asking the second player to sign in. The recomp only has one player profile, so when the game asks about the second player it may get an answer it can't handle.

## What's different now

Nothing yet.

## What players need to do

- **Workaround:** don't press buttons on the second controller during single-player, or disconnect it. If the menu appears, back out of it instead of picking a profile.
- **If this happens to you, please send:** your game version, `fable2_crash.log` and the `logs` folder from the game folder, and how your controllers are connected.
