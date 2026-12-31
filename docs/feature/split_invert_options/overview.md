# Invert Camera and Invert Aim: overview

**Status:** merged · **Commits:** d54421c (#297) · **Last checked against:** 5162170

## What it does

The game has one option, Invert Aim, and it flips up/down for both the camera and aiming. Now there are two, in the game's own **Options > Controls** page:

| Option | Choices |
| --- | --- |
| Invert Aim | Off, Vertical, Horizontal, Both |
| Invert Camera | Off, Vertical, Horizontal, Both |

## What's different now

- The camera and aiming can be set separately, and left/right can be flipped too.
- **Nothing changes until you pick something.** If Invert Aim was On, both options show Vertical, which is what On did.
- First-person view follows Invert Aim.
- While you're locked on to a target, pushing left or right still picks the target on that side.

## What players need to do

Nothing, unless you want to change it. Pick your choices in Options > Controls and press Accept. The same two options are in the launcher's Mouse panel and in `fable2_config.toml` (`[input] invert_camera` and `invert_aim`).

## Good to know

- The two options belong to player 1 and count for every hero. In co-op, player 2 keeps the game's own Invert Aim.
- They're for a controller. The mouse has its own settings (`mouse_look_invert_y` and `mouse_aim_invert_y`).
