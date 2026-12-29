# Linux build stopped at the benchmark: overview

**Status:** merged · **Commits:** ef3b7c0 (#351) · **Last checked against:** a3e822d

## What players saw

`./build.sh` stopped with an error in the benchmark's code, so the game could not be built from source on Linux. Windows was not affected.

## What caused it

The part that reads saved benchmark results uses a type that contains a list of itself. Windows' standard library accepts it as it was written, the one on Linux doesn't.

## What's different now

The game builds on Linux again. Nothing changes in the game.

## What players need to do

Nothing.
