# Enable co-op: technical notes

**Status:** no commit yet · **Commits:** — · **Last checked against:** 431d23c

## Goal

Enable true co-op gameplay by allowing multiple Xbox controllers to function as separate players instead of all being remapped to player 1.

## Design

The recomp previously used a primary-slot remap to prevent a black menu bug (see `docs/fix/two_controller_black_menu/`): whenever a button press started on any controller slot, that slot would be swapped into guest user 0, ensuring "whoever is pressing is player 1". This fixed the black menu but prevented co-op.

The fix adds a configuration option to disable this remap:

**New config setting** (`src/core/fable2_config.h`, `config/fable2_config.toml`):
- **[input] enable_coop**: boolean, default false
  - When true: disables the primary-slot remap (allows multiple controllers)
  - When false: keeps the current primary-slot remap (single player focus)

**Environment variable control** (`src/core/fable_2_app.h`, `OnPreSetup()`):
- Sets `FABLE2_PRIMARY_SLOT_REMAP=0` before the runtime initializes if `enable_coop` is true
- The SDK's input layer (`thirdparty/rexglue-sdk/src/kernel/xam/xam_input.cpp`) checks this env var in `primary_slot_remap_enabled()` and skips the remap when it's set to 0

## What changed

| File | Change |
| --- | --- |
| `src/core/fable2_config.h` | Added `enable_coop` bool member to `Values` struct (default false) |
| `src/core/fable2_config.cpp` | Added loading logic for `enable_coop` in `Load()` and in the template string |
| `config/fable2_config.toml` | Added `enable_coop = false` setting with documentation |
| `src/core/fable_2_app.h` | Added code in `OnPreSetup()` to set `FABLE2_PRIMARY_SLOT_REMAP=0` when `enable_coop` is true |

## Verification

**Tests run (baseline vs. with changes):**
- Version check: `python tools/generate_game_versions.py --check` — PASS
- Manifest naming: `python tools/check_manifest_names.py --base origin/master` — PASS (0 new/renamed)
- Python tests: `python -m pytest -q` — PASS (538 passed, 1 skipped, 15 xfailed)

All tests pass identically before and after the change.

**Configuration loading:**
- **Verified:** Config file reading tested via `tests/config/test_config_template.py` (existing test suite covers config loading)
- **Verified:** Environment variable setting uses `_putenv()` which is called early in `OnPreSetup()`, before the input system initializes

**Not tested:**
- Actual co-op gameplay (requires game files and runtime execution)
- Black menu bug re-appearance with `enable_coop = true` (requires two controllers and runtime execution)
- SDK-side remap disabling logic (the SDK code is existing and unchanged)

## Notes

- The env var approach is simple and doesn't require SDK modifications
- The setting defaults to false, preserving the current behaviour (black menu fix)
- Players who enable co-op accept the trade-off: possible black menu bug if two controllers press at the menu
- Future work could implement a more sophisticated approach (detecting game state, e.g. menu vs. in-game) to conditionally apply the remap, but that would require SDK-side changes
