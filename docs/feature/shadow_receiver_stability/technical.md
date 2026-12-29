# Shadow receiver stability: technical notes

**Status:** merged · **Commits:** 4e2d87e (#269) · **Last checked against:** 50778ec

## Goal

Stop sun shadow edges from sliding along static geometry while the camera moves, without changing the shadow maps, the filter, the comparison depth or the caster bias.

## Design

**Where the matrix comes from (Verified, read in the guest image).** `Shadow_UploadSunReceiver_821E2488` runs once per cascade (`r3` = the cascade, `r4` = which cascade, `r5` = a camera matrix). It multiplies the cascade's world-to-texture matrix at `cascade+0x200` by `r5` into a stack copy, then uploads its four rows as pixel shader constants: `c36`–`c39` for the near cascade (`li r4,36`), `c40`–`c43` for the far one (`li r4,40`). The receiver pass uses them to turn a screen position and depth into a shadow-map position and depth.

**What is wrong with it (Verified offline, Codex's captures).** Each of the U, V and depth rows splits into a right, an up and a forward coefficient, plus an eye term. The forward coefficient should be the camera's forward axis, which is the normalised cross product of its right and up axes. In the game's matrix it isn't quite. The difference changes as the camera moves, so the reconstructed shadow-map position, and with it the shadow edge, slides against the surface.

**The correction (`src/core/shadow_receiver.h`, `correct_uv`).**
1. From the w row and each U/V/depth row, separate the eye term, then divide the right, up and forward coefficients by the length of the matching light axis (the cascade's world-to-texture rows). That leaves the camera's right, up and forward axes in world space.
2. Rebuild forward as the normalised cross product of right and up, with the sign of the game's own forward.
3. Add the difference, scaled back by the light-axis lengths, to the U and V translation terms (`[0][3]`, `[1][3]`). The depth row and the w row are left as the game built them.

It refuses, and leaves the matrix untouched, if:
- the w row isn't that of a centred perspective camera (`|w.x|`, `|w.y|` above 1e-5, or `w.z` non-finite or below 1e-8);
- a light-axis length or the cross product is zero or non-finite;
- the correction is larger than 1e-2 in length (about 0.57°), so other projections are left alone;
- the result overflows a float.

The other two callers of the upload pass a matrix without a camera. That gives `w.z` = 0, so the correction never applies to them.

**Hooks (`src/core/fable2_hooks.cpp`).** Two mid-asm hooks in `Shadow_UploadSunReceiver_821E2488`, after the `li r4,36` and `li r4,40` that come just before each upload call. Registers: `r30` (the cascade) and `r5` (the staged rows). Each reads the staged rows and the light matrix with `LoadF32`, and writes back only the two changed floats (byte-swapped). Only that stack copy changes, and the game rebuilds it on every call, so nothing accumulates between frames or reaches the game's own state. The hooks run on the guest thread that builds the cascades, which also uploads them (checked with a runtime probe, see Verification).

**Config.** `[patches] shadow_near_receiver_uv` and `shadow_far_receiver_uv`, both `true` by default, read through `fable2::config::Get()` on every call.

## What changed

- `src/core/shadow_receiver.h`: the correction (new).
- `src/core/fable2_hooks.cpp`: the two hooks.
- `fable_2_manifest.toml`: the two `[[entrypoint.midasm_hook]]` entries, and the name `Shadow_UploadSunReceiver_821E2488` (was `sub_821E2488`).
- `src/core/fable2_config.h`, `src/core/fable2_config.cpp` (template and reader), `config/fable2_config.toml`: the two keys.

## Verification

- **In game (Reported):** both cascades steadier while moving, on D3D12 RTV, D3D12 ROV and Vulkan. The packaged build (b24ea3b) runs with its matching SDK DLLs; earlier startup crashes (`0xc0000374`) came from mismatched DLLs.
- **Offline (Verified):** the correction replayed on the receiver captures and checked against the compiled code's output.
- **Ordering (Verified, runtime probe):** every cascade update is followed by its receiver uploads on the same thread, never two updates per upload. So the light matrix the hook reads is the one the upload was built from.
- **Config:** `tests/config/test_config_template.py` passes. The manifest naming check passes.

## Not tested

- Split-screen co-op, cutscenes and photo mode. A camera that is deliberately slightly off-centre would pass the 0.57° limit and be corrected as if it were centred.
- Other game editions.

## Remaining motion

Distant shadow edges still move slightly (0.3–0.6 preview pixels in the captures). With the cascade centre frozen, the edge still moves; the update order is clean; and the receiver's camera matches the scene camera to within about 0.2 pixels. So what's left is most likely sampling of the far pass's hard 2×2 filter edge, not a matrix error. Improving it needs a replacement shader with a smoother filter.

## Follow-ups

- A shader replacement for smoother far shadow filtering, and light-space noise for the near filter.
