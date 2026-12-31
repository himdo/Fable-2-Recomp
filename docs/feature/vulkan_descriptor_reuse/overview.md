# Vulkan descriptor and pipeline reuse: overview

**Status:** merged, not measured in game · **Commits:** SDK 5d952bc (rexglue-sdk#68), d338560 (rexglue-sdk#69), pin in e6f81a1 (#350) · **Last checked against:** 819fd85 (SDK main dadba2b)

## What it does

Small speed-ups for the Vulkan mode, taken from the community work in #301 by NSA88, which builds on darokk's Steam Deck changes. They make the part of the game that hands drawing work to the graphics card do less bookkeeping for each object it draws:

- It remembers the lists of textures it has already set up for the graphics card without asking for new memory every time.
- It can hand over a draw's settings in one step instead of two.
- It can let the graphics driver reuse work when it prepares the many slightly different versions of a shader, and skip preparing a stand-in that is never shown.

It also fixes two small bugs in the same area:

- Rarely, an object could be skipped for one frame while its shader was still being prepared.
- Shaders prepared just before quitting were not saved, so they had to be prepared again (a brief stutter) the next time.

## What's different now

The work is in the game since #350 moved the SDK to a version that has it. The two bug fixes are always on. The speed-ups start switched off, so the game looks and runs as before until testing shows they help and they are turned on.

## What players need to do

Nothing. The new options are developer settings for testing (`vulkan_merge_descriptor_set_binds`, `vulkan_pipeline_driver_cache`, `vulkan_skip_placeholder_on_wait`), off by default. They only affect the Vulkan mode.

## Known issues

- Not built or tested in the game yet, on Windows or Linux.
