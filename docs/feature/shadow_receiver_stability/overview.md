# Shadow receiver stability: overview

**Status:** merged · **Commits:** 4e2d87e (#269) · **Last checked against:** 50778ec

## What it does

The sun shadows are drawn in two steps. First the game renders shadow maps from the sun's point of view. Then, for each pixel on screen, it works out where that pixel lies in the shadow map and whether it is in shadow. The matrix the game uses for the second step has a small inconsistency in its camera direction, so as the camera moves, shadow edges slide back and forth along walls and roofs that don't move. This rebuilds that part of the matrix from the camera's own axes, for the nearby and the distant shadows separately.

## What's different now

Shadow edges on buildings stay much steadier while you walk or turn the camera. Shadow shape, softness, coverage and cost are unchanged. It works the same with every renderer setting (D3D12, ROV and Vulkan).

## What players need to do

Nothing; both corrections are on by default. To turn one off, set it to `false` in the `[patches]` section of `fable2_config.toml`:

- `shadow_near_receiver_uv`: nearby shadows (up to about 20 m);
- `shadow_far_receiver_uv`: distant shadows.

## Known issues

- Distant shadow edges can still move a little. That comes from the game's simple filter for distant shadows, not from this matrix, and would need a replacement shader to improve.
