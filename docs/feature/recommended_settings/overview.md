# Recommended settings: overview

**Status:** no commit yet (branch `feature/recommended-settings`, stacked on `feature/hardware-probe`) · **Commits:** — · **Last checked against:** 86c7d0b

## What it does

The launcher's Quick presets are replaced by **Recommended settings**: Low, Medium, High and Ultra, plus a Steam Deck preset when you are on one. The launcher looks at your PC (the "Your PC" panel) and:

- **marks the preset it recommends** and says why, for example "Picked for your graphics card", "Output 2560 × 1440 to fit your display" or "60 FPS cap for your 60 Hz display";
- **fills in what depends on your PC** in whichever preset you choose:
  - the output resolution that fits your screen;
  - a 30 or 60 FPS cap, instead of the experimental Unlimited;
  - on Windows 10 with a newer Intel processor, running the game on the performance cores;
  - if the game is on a hard disk and you have enough memory, preloading the game data;
- **on first start, asks once** whether to use the recommended preset. It shows exactly what would change and never changes anything without asking.

**Choosing a preset** shows a list of every change, old value to new value, with how much each one affects speed. Nothing changes until you confirm.

**Your own settings are kept.** "Revert to my previous settings" puts back exactly what you had before. Change any setting after applying a preset and the panel shows "Custom".

The Advanced page also gets a **Prefer performance cores** switch. The game already had this option, but it could only be changed by editing its config file.

## What's different now

- Quick presets (Original, Balanced, Enhanced, Ultra) are gone.
- The new presets change the render scale, texture filtering, anti-aliasing and the game's MSAA. On top of that they set the machine-specific options above.
- Display mode, VSync, the renderer and all controls stay as you set them.

## What players need to do

Nothing. On first start, choose **Use recommended** or **Keep my settings**. You can pick a preset, or go back to your own settings, at any time.

## Known issues

- **The preset values are a first guess.** There are no measurements from players yet, so which graphics card gets which preset may change in later versions.
- Testers can try other values by putting a `presets.json` next to the launcher (see the technical notes).
