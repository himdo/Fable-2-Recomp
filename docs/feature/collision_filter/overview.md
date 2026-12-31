# Native collision group filtering overview

**Status:** open PR #326 · **Commits:** — · **Last checked against:** 1940984

Test native collision filtering without changing which pairs may collide.

In the launcher, open **Advanced Options → Patches → Experimental**, enable **Native collision filter**, save and restart the game. Alternatively, set `[perf] native_collision_filter = true` to try the experiment. It defaults to false. Restart between runs and compare the same crowded street, stairs and doorways. Watch for missed contacts or stuck characters. A timing of the function on its own shows no speedup (see the technical notes).
