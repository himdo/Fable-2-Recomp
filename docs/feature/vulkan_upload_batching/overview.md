# Vulkan upload batching and draw-path work: overview

**Status:** merged, not measured in game · **Commits:** SDK 85f457f, a467f23, 25f513e, 0067a19, 21cba4a, 0ab3467, 82c19dc, 1c917cb (rexglue-sdk#71–#78), pin in e6f81a1 (#350) · **Last checked against:** c9b4832 (SDK main 22d2ca4)

## What it does

More small speed-ups for the Vulkan mode, taken from the community work in [#301](https://github.com/himdo/Fable-2-Recomp/pull/301) by NSA88, two of them darokk's Steam Deck changes. They cut repeated work in the part of the game that hands each object's drawing data to the graphics card:

- When the game sends the same settings again, they aren't sent to the graphics card again.
- The list of points that makes up an object is set up once and reused by the next objects instead of being set up again for each one.
- The data several pieces of an object need is fetched together instead of one piece at a time, and the graphics card isn't interrupted when nothing actually changed.
- Copying finished images back for later use takes fewer steps.

It also fixes a small bug where a piece of memory could be copied to the graphics card twice in one go, which the graphics card's rules don't allow.

## What's different now

The work is in the game since #350 moved the SDK to a version that has it. The bug fix and the parts that can't change the result are always on. The other speed-ups start switched off, so the game looks and runs as before until testing shows they help and they are turned on.

## What players need to do

Nothing. The new options are developer settings for testing (`vulkan_skip_unchanged_constants`, `vulkan_reuse_index_buffer_binding`, `vulkan_batch_vertex_buffer_requests`, `vulkan_skip_unchanged_upload_barrier`, `vulkan_batch_edram_dumps`), off by default. They only affect the Vulkan mode.

## Known issues

- Not built or tested in the game yet, on Windows or Linux, and the speed gain hasn't been measured.
