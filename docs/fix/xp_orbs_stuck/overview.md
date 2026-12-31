# Stuck experience orbs: overview

**Status:** no commit yet · **Commits:** none yet · **Last checked against:** 1940984

## What players saw

Some experience orbs never came in, however long RT was held. A few sat in plain view against a wall or on a ledge. Others were out of sight below the floor, mostly in caves and tombs. The original game does this too.

## What caused it

- **Out of sight:** a few of the orbs an enemy drops fall through the floor and keep sinking. Holding RT pulls them back up, but slowly, so a deep one takes much longer than anyone holds the button. Letting go lets it sink again.
- **In plain view:** an orb wedges on the terrain. The game has a rescue that collects an orb once it has stopped for a second, but a wedged orb can look as if it is still moving a little, so the rescue never finishes.

## What's different now

An orb is collected after 6 seconds of holding RT without letting go, wherever it is. Orbs that come in normally do so as before. Orbs can still fall through the floor or wedge, but their experience is no longer lost.

## What players need to do

Nothing. To change the time, set `orb_hold_limit_seconds` in the `[patches]` section of `fable2_config.toml` and restart the game. 0 gives the original behaviour.

## Known issues

An orb below the floor is collected where it is, so it isn't seen arriving.
