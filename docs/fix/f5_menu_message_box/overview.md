# F5 menu dead after a message box: overview

**Status:** merged · **Commits:** 136838f (#343) · **Last checked against:** 9233b84

## What players saw

After "Get Player Position" in the F5 menu, F5 no longer opened the menu.

## What caused it

When a message box closes, the game sends the same signal as after a load. That signal starts a clean-up of old scripts left in a save, which also ended the F5 menu's own script.

## What's different now

The clean-up leaves the F5 menu alone, so F5 opens it again. Old scripts are still ended.

## What players need to do

Nothing.
