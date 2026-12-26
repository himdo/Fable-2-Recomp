# Native collision group filtering overview

**Status:** open PR · **Commits:** — · **Last checked against:** c9b4832

Test native collision filtering without changing which pairs may collide.

Set `[perf] native_collision_filter = true` to try the experiment. It defaults to false. Restart between runs and compare the same crowded street, stairs and doorways. Watch for missed contacts or stuck characters. No speedup has been established.
