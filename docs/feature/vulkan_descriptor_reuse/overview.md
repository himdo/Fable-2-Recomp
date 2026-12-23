# Vulkan descriptor and pipeline reuse: overview

**Status:** open [rexglue-sdk PR #68](https://github.com/himdo/rexglue-sdk/pull/68) and [#69](https://github.com/himdo/rexglue-sdk/pull/69), not built; the game-side submodule bump follows their merge · **Commits:** SDK 9b6847e, f2e1f29 · **Last checked against:** 819fd85 (SDK main dadba2b)

## What it does

Small speed-ups for the Vulkan mode, taken from the community work in #301 by NSA88, which builds on darokk's Steam Deck changes. They make the part of the game that hands drawing work to the graphics card do less bookkeeping for each object it draws:

- It remembers the lists of textures it has already set up for the graphics card without asking for new memory every time.
- It can hand over a draw's settings in one step instead of two.
- It can let the graphics driver reuse work when it prepares the many slightly different versions of a shader, and skip preparing a stand-in that is never shown.

It also fixes two small bugs in the same area:

- Rarely, an object could be skipped for one frame while its shader was still being prepared.
- Shaders prepared just before quitting were not saved, so they had to be prepared again (a brief stutter) the next time.

## What's different now

Nothing yet: this work is not merged or built. Once it is, the two bug fixes are always on. The speed-ups start switched off, so the game looks and runs as before until testing shows they help and they are turned on.

## What players need to do

Nothing. The new options are developer settings for testing (`vulkan_merge_descriptor_set_binds`, `vulkan_pipeline_driver_cache`, `vulkan_skip_placeholder_on_wait`), off by default. They only affect the Vulkan mode.

## Known issues

- Not built or tested in the game yet, on Windows or Linux.
