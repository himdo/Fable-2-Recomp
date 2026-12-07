# Sun shadow bias: technical notes

**Status:** merged · **Commits:** 88ed080 (#268) · **Last checked against:** 0c0593a

## Goal

Two problems, both from the sun shadow casters' depth bias:

- On the default host render target path, roads flicker around midday (shadow acne), because the host turns the game's constant polygon offset into far less bias than the console applies at the depths flat ground has in the shadow map.
- The SDK option that fixes that flicker, `depth_float24_absolute_polygon_offset` (the console's semantics, like ROV), shows how much the game's own far constant removes. At 0.005 of a 155 m depth range (about 77 cm), the far map drops contact shadows under eaves, on fence posts and railings that the default path showed.

The goal: let players set the four bias values. Configurable bias helps on every rendering path (host render targets with or without the absolute offset, ROV, Vulkan), though the best values differ between them.

## Design

**Where the game keeps the bias (Verified, in the guest image and live).** The two cascade records are 9 words each in `.data`:

| Record | Address | Map size | Constant | Slope |
| --- | --- | --- | --- | --- |
| Near | `0x8331D940` | `0x8331D948` = 1024 | `0x8331D958` = 0.001 | `0x8331D95C` = 2 |
| Far | `0x8331D964` | `0x8331D96C` = 1024 | `0x8331D97C` = 0.005 | `0x8331D980` = 5 |

- The constant reaches `PA_SU_POLY_OFFSET_*_OFFSET` unchanged, and the slope reaches `*_SCALE` ×16 (1/16-pixel units), as the shadow probe showed (−0.001/−32 and −0.005/−80 with reversed depth).
- The game reads the records every frame: values written with the console's `pokef`/`freezef` changed the caster offsets in the next frame (Verified, `shadow_probe` logs).
- The code that copies each record replaces words 3–5 (the cascade distances) with constants from `.rodata` (Verified, read in the guest image). This is why writing those words changes nothing, and why only the bias words are written here.

**What is written (Verified, read in the code).** `fable2::patches::ApplySunShadowBias`, called from `Fable2App::OnPostLoadXexImage` right after `ApplyAll`, checks that all four bias words hold the game's values (another edition is logged and left alone), then writes the four configured values:

| Key | Default | Game |
| --- | ---: | ---: |
| `shadow_near_constant_bias` | 0.0005 | 0.001 |
| `shadow_far_constant_bias` | 0.0005 | 0.005 |
| `shadow_near_slope_bias` | 1.5 | 2 |
| `shadow_far_slope_bias` | 4.0 | 5 |

**Where the defaults come from (Reported, tested in game at resolution scale 3).**
- 0.0005 / 0.0005 / 1.5 / 4: the preferred coverage with `depth_float24_absolute_polygon_offset` on (SDK PR #44), without acne in the tested areas.
- With the absolute offset off, near constant 0.002 with the game's other values stops the road flicker. The defaults above can show acne in that mode. Which mode Fable II uses by default depends on #44, so the defaults may change with it.

**Config.** Four `Read<double>` keys in `[patches]`.

**Resolution scale (Verified in the SDK, the numbers are Inference).** The SDK applies the constant unscaled on every path, and multiplies the slope by the draw resolution scale (D3D12 `SlopeScaledDepthBias`, Vulkan `vkCmdSetDepthBias`). As the host shadow map is `scale` times finer, the slope bias stays the same in world units at every scale. What changes is the error it must cover, which is about one host texel along the surface's slope. So the slope margin is `slope × scale` host texels: 1.5 and 4 at 1x, 3 and 8 at 2x, 4.5 and 12 at 3x. At 1x it is the console's own ratio (2 and 5) scaled by 0.75 and 0.8. The constant doesn't depend on the scale.

With the default values and the absolute offset, at the cascade sizes the probe measured (near map about 60 m across with a 115 m depth range, far about 140 m and 155 m):

| | Near | Far |
| --- | ---: | ---: |
| Constant 0.0005 | 5.8 cm | 7.8 cm |
| Game constant | 11.5 cm (0.001) | 77.5 cm (0.005) |
| Texel at 1x / 2x / 3x | 5.9 / 2.9 / 2.0 cm | 13.7 / 6.8 / 4.6 cm |

So at 1x the far constant is about half a texel, and acne on flat, sunlit ground (where the slope term is near zero) is most likely at 1x with the absolute values. That needs checking in game.

## What changed

- `src/core/fable2_patches.cpp`, `fable2_patches.h`: `ApplySunShadowBias`.
- `src/core/fable_2_app.h`: the call in `OnPostLoadXexImage`.
- `src/core/fable2_config.h`, `fable2_config.cpp` (template and reader), `config/fable2_config.toml`: `[patches] shadow_near_constant_bias`, `shadow_far_constant_bias`, `shadow_near_slope_bias`, `shadow_far_slope_bias` (0.0005, 0.0005, 1.5, 4.0).
- No game functions are called, hooked or overridden, so no manifest names. No SDK change.

## Verification

- `tests/config/test_config_template.py` (the config template, reader and staged config agree): 12 passed, run without the pytest-describe plugin.
- `fable2_patches.cpp` and `fable2_config.cpp` compile (clang, C++23, syntax only, against the SDK headers).
- The values were set live with `freezef` and checked in game (Reported), at resolution scale 3, D3D12, with and without the absolute offset.

## Not tested

- This branch built and run: the startup write and the log lines.
- Resolution scales 1 and 2 in game.
- Vulkan and ROV in game with these values.
- Other editions (German, French, Italian, Russian, Spanish GOTY). Their records may be elsewhere; the signature check skips them.

## Follow-ups

- Longer shadow cascades. The cascade distances are the `.rodata` constants the record copy uses (near 15, 100, 10; far 35, 120, 25; far 35 is `c12.y`), not the `.data` words.
- Launcher rows and an F4 settings entry.
