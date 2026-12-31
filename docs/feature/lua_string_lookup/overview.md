# Search Lua string keys once

**Status:** merged · **Commits:** 819fd85 (#301) · **Last checked against:** 86c7d0b

The game often looks up a script value by its name. It used to walk a list of
possible matches twice, even when the first entry was the right one. The PC
build now checks each entry as it goes and stops at the first match.

There is no new setting. Scripts, saves and the launcher work as before.
The tests cover the lookup itself. They do not predict a frame rate.
