# Launcher not restarting after an update: overview

**Status:** open PR #369 · **Commits:** b163937 (#369) · **Last checked against:** 7a07bdb

## What players saw

After an update from inside the launcher, **Restart launcher** closed the launcher and nothing opened. The update itself was installed, and starting the launcher by hand worked.

## What caused it

The launcher reads parts of itself from its own file the first time it needs them. After an update that file is the new version, so the part that starts a program could not be read and the launcher crashed.

## What's different now

The launcher reads everything it needs before it replaces any file, so the restart works.

## What players need to do

Nothing. The old launcher installs the update, so the fix works from the first update after the version that brings it. For that version itself, start the launcher again by hand.
