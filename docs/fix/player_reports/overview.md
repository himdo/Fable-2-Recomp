# Open player reports: overview

**Status:** no commit yet (research only) · **Commits:** none · **Last checked against:** 57dfcbf

Three of the reports first collected here now have their own page: the [crash with an older Intel processor](../new_game_loading_crash/overview.md), the [slow inventory menus](../slow_inventory_menus/overview.md) and the [notification black screen](../title_unlock_black_screen/overview.md). This page covers the rest.

## What players saw

- **Texture problems on Android.**
- **Crashes with an old AMD graphics driver.**

## What caused it

Neither is fixed yet, so some of this is still a guess. The details are in [technical.md](technical.md).

- **Android:** the Android version is made by a separate project and draws the game differently, so the problem is most likely on that side.
- **Old AMD driver:** the game's log names your graphics card on both graphics modes, but it only records the driver version on Vulkan. That makes it hard to tell which driver someone was using. A different AMD freeze in Wraithmarsh has already been fixed.

## What's different now

Nothing yet. Planned next step: write the graphics driver version into the game log, and add a bug report form that asks for it.

## What players need to do

When you report any problem, attach these files from the game folder:

- the **logs** folder;
- **fable2_crash.log**, if there is one (it's written when the game crashes);
- **fable2_stall_dump.log**, if there is one (it's written when the picture freezes for more than a few seconds).

Also say which graphics card and driver version you have, which processor you have, and whether you play with the default graphics mode or Vulkan.

- **AMD crash:** update your graphics driver.
- **Android:** report it to the Android project.
