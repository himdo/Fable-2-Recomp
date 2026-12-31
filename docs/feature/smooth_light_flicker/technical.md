# Smoother flickering lights technical notes

**Status:** merged · **Commits:** a3e822d (#325) · **Last checked against:** c9b4832

## Reason and scope

Light_UpdateModulation_821F0918 advances a random state and uses the same sample for intensity and, when allowed, reach. The changing radius is especially visible where a lit surface meets darkness. This is an optional presentation change. It does not establish a renderer bug or correct unrelated shadow or texture artifacts.

## Implementation

The three manifest hooks call src/core/fable2_hooks.cpp. The toggle is read in src/core/fable2_config.cpp and defaults to false in src/core/fable2_config.h and both configuration templates.

- After the register copy at 0x821F0B10, change only f13. The original seed and the clamped state at +444 are already stored. The guest still advances them.
- Before the radius store at 0x821F0B50, halve the excursion from 1. The original branch skips this store for a fixed radius.
- Before the brightness store at 0x821F0B94, halve the excursion after clamping. The camera distance fade still runs afterwards.

src/core/light_flicker.h uses a monotonic clock and the light's guest address to choose an independent phase. Each 2500 ms slot contains a target in its first 500 ms, so the gap lies between 2000 and 3000 ms. Cubic interpolation has zero slope at both ends. The rate sets the target depth rather than the cadence. There is no per-light allocation or retained pointer. A reconstructed light may receive a new phase. After a long stall the curve advances directly to the current time.

## Verification

The native tests in tests/native/test_light_flicker.cpp check the interval bounds, continuity, midpoint, inactive inputs and output scaling. The config tests cover the reader and both templates. A local regeneration verified all three call sites. A Windows Vulkan playtest of the same curve in an integrated build was judged smoother at a tavern fireplace. The standalone hook version still needs a game run.

Compare both settings from the same save with the camera fixed for at least 15 seconds. Watch the wall at the light boundary separately from the flame. Then move away, check a fixed-radius spotlight, pause and resume. With the setting disabled, all three hooks must leave their registers unchanged.
