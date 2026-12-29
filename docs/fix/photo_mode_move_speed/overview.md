# Photo mode move speed: overview

**Status:** open PR #342 · **Commits:** 177e78b · **Last checked against:** a3e822d

## What players saw

The photo mode move speed set in the launcher or in `fable2_config.toml` did nothing. The camera always started at 4 metres per second.

## What caused it

The camera already had a speed of its own when photo mode opened, so the one from the settings was never used.

## What's different now

Photo mode starts at the speed from the settings. Changing it in the photo mode menu still works.

## What players need to do

Nothing.
