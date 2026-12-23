# Batch GPU constant writes

**Status** Open PR · **Commits** Pending · **Last checked against** c9b4832

Drawing a busy scene can require frequent updates to the numbers and resource descriptions used by shaders. This option reduces CPU work when writing those updates into the command buffer. It keeps the same detail settings.

For a visual check, turn the camera across a busy area and check characters, surfaces and shadows for missing or flickering details.

## Try it

The option is off by default. Set `native_constant_packets = true` in the existing `[perf]` section of `fable2_config.toml` and restart. Set it back to `false` and restart to use the original routine.
