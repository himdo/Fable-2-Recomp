# Restoring depth of field after photo mode technical notes

**Status:** merged · **Commits:** 33ffe0d (#324) · **Last checked against:** c9b4832

## Reason and implementation

A paused world can keep the same camera alive without refreshing its focus. A single global snapshot also cannot represent several cameras. In src/core/photo_mode_dof.h each camera tracks the original and last written values across fourteen words. The integration in src/core/fable2_photo_mode.h restores a word only while it still matches the override. If the game has changed it, that update wins.

The off mode controls four intensity fields and releases the others. A camera that was never overridden is left alone. No renderer or SDK change is required.

## Verification

The three cases in tests/native/test_photo_mode_dof.cpp check 16 transitions, camera isolation and external writes with 101 assertions. The native runner includes them. In-game verification still needs a paused camera, a switch to another camera and a return to normal play with and without blur.
