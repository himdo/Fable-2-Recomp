# Invert Camera and Invert Aim: overview

**Status:** merged; the mouse part isn't yet · **Commits:** d54421c (#297) · **Last checked against:** 85ff8f0

## What it does

The game has one option, Invert Aim, and it flips up/down for both the camera and aiming. Now there are two, in the game's own **Options > Controls** page:

| Option | Choices |
| --- | --- |
| Invert Aim | Off, Vertical, Horizontal, Both |
| Invert Camera | Off, Vertical, Horizontal, Both |

## What's different now

- The camera and aiming can be set separately, and left/right can be flipped too.
- **Nothing changes until you pick something.** If Invert Aim was On, both options show Vertical, which is what On did.
- Both options count for the controller and the mouse.
- First-person view follows Invert Aim.
- While you're locked on to a target, pushing left or right still picks the target on that side.

## What players need to do

Nothing, unless you want to change it. Pick your choices in Options > Controls and press Accept. The same two options are in `fable2_config.toml` (`[input] invert_camera` and `invert_aim`). They aren't in the launcher.

## Good to know

- The two options belong to player 1 and count for every hero. In co-op, player 2 keeps the game's own Invert Aim.
- **Mouse players:** the mouse used to ignore the game's Invert Aim. If your hero has it On, the mouse is now inverted up/down too. Set both options to Off to get the old feel back.
- **One device inverted, the other not:** `mouse_look_invert_y` (camera) and `mouse_aim_invert_y` (aiming) in `fable2_config.toml` turn up/down around once more, for the mouse only. They don't count in first-person view.
