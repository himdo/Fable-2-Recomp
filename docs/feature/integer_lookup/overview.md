# Native Lua integer lookup overview

**Status:** open PR · **Commits:** — · **Last checked against:** c9b4832

Test native integer-key reads from Lua tables, including sparse keys.

In the launcher, open **Advanced Options → Patches → Experimental**, enable **Native Lua integer lookup**, save and restart the game. Alternatively, set `[perf] native_integer_lookup = true` and restart to try it. The default is false. Compare quest transitions, inventory and scripted NPC interactions with the same save. No performance gain has been established.
