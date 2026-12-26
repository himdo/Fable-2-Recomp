# Native Lua integer lookup overview

**Status:** open PR · **Commits:** — · **Last checked against:** c9b4832

Test native integer-key reads from Lua tables, including sparse keys.

Set `[perf] native_integer_lookup = true` and restart to try it. The default is false. Compare quest transitions, inventory and scripted NPC interactions with the same save. No performance gain has been established.
