# Speed up plain Lua table reads

**Status** Merged · **Commits** c95ccf0 (#315) · **Last checked against** c9b4832

World scripts often read a table using a text key. This option reduces the work needed to reach the existing string lookup for ordinary tables. Changes to a table take effect on the next read.

To check gameplay, revisit a busy area, talk to several residents and interact with objects before and after reloading a save.

## Try it

In the launcher, open **Advanced Options → Patches → Experimental**, enable **Native Lua string dispatch**, save and restart the game. The option is off by default. To edit the file manually, set `native_string_dispatch = true` in the existing `[perf]` section of `fable2_config.toml` and restart. Set it back to `false` and restart to use the original routine.
