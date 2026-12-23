# Pack animation transforms for drawing

**Status** Open PR · **Commits** Pending · **Last checked against** c9b4832

Each visible animated character can send many transforms to the graphics buffer on each frame. This option groups the four components of each row on CPUs with SSE2. Animation timing and the number of characters stay the same.

Compare the same busy scene with the option off and on. Check moving characters, clothing and shadows as people enter and leave the scene.

## Try it

The option is off by default. Set `native_pose_pack = true` in the existing `[perf]` section of `fable2_config.toml` and restart. Set it back to `false` and restart to use the original routine.
