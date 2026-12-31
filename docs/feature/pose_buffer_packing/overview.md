# Pack animation transforms for drawing

**Status** Merged · **Commits** 107ade3 (#313) · **Last checked against** c9b4832

Each visible animated character can send many transforms to the graphics buffer on each frame. This option groups the four components of each row on CPUs with SSE2. Animation timing and the number of characters stay the same.

Compare the same busy scene with the option off and on. Check moving characters, clothing and shadows as people enter and leave the scene.

## Try it

In the launcher, open **Advanced Options → Patches → Experimental**, enable **Native pose packing**, save and restart the game. The option is off by default. To edit the file manually, set `native_pose_pack = true` in the existing `[perf]` section of `fable2_config.toml` and restart. Set it back to `false` and restart to use the original routine.
