# Sun shadow bias: overview

**Status:** merged · **Commits:** 88ed080 (#268) · **Last checked against:** 0c0593a

## What it does

Each sun shadow is drawn from a shadow map, and the game pushes every shadow caster a little away from the surfaces it shades so a surface doesn't shadow itself. This push is the shadow bias. Too much bias loses the small shadows where objects meet a surface: under roof eaves, behind railings and fence posts. Too little shows as shadow acne, a speckle that crawls over lit ground. The game has one bias for nearby shadows and one for distant shadows, each with a fixed part and a part that grows on surfaces at an angle to the sun. This makes all four adjustable.

## What's different now

The defaults are lower than the game's, which keeps more contact shadows. Adjustable bias helps with every renderer setting, but the best values differ between them. The defaults were tuned with the SDK's absolute depth offset option (`depth_float24_absolute_polygon_offset`) on. With that option off, a near constant of 0.002 with the game's other values stops the road flicker around midday.

## What players need to do

Nothing. To change a value, edit it in the `[patches]` section of `fable2_config.toml` and restart the game:

| Setting | Default | The game's own |
| --- | ---: | ---: |
| `shadow_near_constant_bias` | 0.0005 | 0.001 |
| `shadow_far_constant_bias` | 0.0005 | 0.005 |
| `shadow_near_slope_bias` | 1.5 | 2 |
| `shadow_far_slope_bias` | 4.0 | 5 |

## Known issues

- With the absolute depth offset off, the defaults can show shadow acne; use the values above for that mode.
- The values were tuned in game at internal resolution 3x. At 1x the shadow map is coarser, so there is less room against acne.
- Other game editions are left alone if their shadow settings aren't where this build expects them; the log says so.
