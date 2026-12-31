# Folder in place of a recomp script: overview

**Status:** merged · **Commits:** c79ae63 (#352) · **Last checked against:** a3e822d

## What players saw

Nobody reported it, a test showed it: on Linux, with the game files in a folder of their own, the game would close at startup when that folder held a folder named like one of the recomp's Lua scripts, such as `F5.lua`.

## What caused it

Before the start the recomp compares its scripts with the ones in the game folder. Linux opens a folder as if it was a file, and the error comes only when it is read. Nothing expected it there.

## What's different now

The game starts. The log says which script could not be copied; only the feature that needs that script is missing.

## What players need to do

Nothing. If the log names a script, remove the folder with its name from `data/scripts/recomp` in the game folder.
