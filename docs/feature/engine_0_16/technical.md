# ReXGlue SDK 0.16.1: technical notes

**Status:** open PR #376 · **Commits:** 4121bdc (#376) · **Last checked against:** 7a07bdb

## Goal

Run the game on ReXGlue SDK 0.16.1 with the features the project's fork had on 0.15.

## Design

The fork has the real history of 0.15, so 0.16.1 is an ordinary merge into its `main` (rexglue-sdk#104). `git show --remerge-diff` on the merge commit shows what was resolved by hand.

0.16.1 gives its own version as 0.16.0. That is the number in `CMakeLists.txt` (`find_package`) and in `fable_2_manifest.toml` (`sdk_version`).

The game's code needed no change. The generated functions are the same set as on 0.15, and so are the 9 branches codegen reports as unresolved.

### What the SDK does differently

- Where 0.16.1 already does what one of the fork's changes did, its own version is used: the spdlog symbols on Linux, the readback buffers that were freed too early, the GPU copies of memory that gets allocated again, and some of the Vulkan shader fixes.
- 0.16.1 has its own code for the texture fetch that caused the [Vulkan green glow](../../fix/vulkan_green_glow/technical.md).
- `dxbc_clamp_relative_float_constants`, `cube_map_edge_filtering_off` and `allow_invalid_fetch_constants` are gone. The SDK takes the old names and ignores them.
- `gpu.xenos.skip_color_overwrite_transfers` works on Direct3D 12 too. It is off by default.
- The fork's occlusion queries are used, not the ones 0.16.1 added.
- `gpu.xenos.resolve_direct_to_texture` leaves out textures with gamma components, because 0.16.1 converts those when it loads them.

### Speed

On Linux (RTX 4070 Laptop, Vulkan, 1080p at 2x) the GPU needs 12.5 ms per frame in Bowerstone, 12.3 on 0.15. **Verified:** the difference comes from the code for integer textures in `ConvertTextureFixedPoint` (`spirv_translator_fetch.cpp`). It costs about 0.4 ms by being in the shader, even when it never runs.

## What changed

- `thirdparty/rexglue-sdk`: the merge of 0.16.1 and the commits after it.
- `CMakeLists.txt`, `fable_2_manifest.toml`, `README.md`: the version.

## Verification

On Windows 11 (RTX 4070 Laptop, GOTY Italy), with exactly this code:

- The SDK's unit tests pass in Debug and RelWithDebInfo. `python -m pytest`, the launcher tests and the native tests pass too.
- Twelve views in six regions, 2560 x 1440 at 2x, next to the same ones on 0.15, with Direct3D 12 and with Vulkan. They look the same, and there is no green glow. In one Direct3D 12 run distant trees at Bower Lake and in Brightwood were blue, see below.
- The same twelve views at 1x with 2x MSAA and Vulkan, with `gpu.xenos.edram_merge_tiles` on and off: no difference.
- A new game up to the castle and the gypsy camp, at 1080p and 2x, with both renderers.

On Linux (RTX 4070 Laptop, Vulkan, GOTY Italy, 1080p at 2x), in a build that also had other open fixes:

- A save, a new game up to the castle and the gypsy camp, a mercenary quest and its save, and co-op.
- Twelve views in six regions next to the same ones on 0.15, and twelve pictures of lanterns and shop windows at night: no green glow.

## Known issues

On Direct3D 12 the distant trees at Bower Lake and in Brightwood can turn blue, usually until the game is closed. It was seen once on 0.16.1, in one of 15 starts. It is an older fault that 0.15 has too, and it looks like Nvidia's driver. rexglue-sdk#105 fixes it.

## Not tested

- Android and the new `shadergen`, which come with 0.16.1.
- Other graphics cards, on Windows and on Linux. rexglue-sdk#100 fixes a GPU hang at Bower Lake on an RTX 2070 SUPER with SDK 0.15 and Direct3D 12. 0.16.1 rewrote that shader code and still has a branch there, so that card should be tried.
