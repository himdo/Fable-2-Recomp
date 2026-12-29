# Pack animation transforms for drawing

**Status** Merged · **Commits** 107ade3 (#313) · **Last checked against** c9b4832

## Design

The cost here is converting three rows per transform to the title's 16-bit format. The original truncates the mantissa, preserves signed zero and maps magnitudes above 65504 to a signed 0x7fff, including infinities and NaNs. Ordinary round-to-nearest half conversion changes the buffer.

- `src/core/hotfunc/render/Pose_UploadTransforms_82207A90.cpp` keeps both guest buffer calls, alternates the two slots and emits the rows in guest order. Empty lists, irregular ranges and buffer growth go to the original implementation before any write.
- `src/core/hotfunc/render/pose_pack.h` uses integer SSE2 operations on a row. Rows with a half subnormal and hosts without SSE2 use the scalar conversion. The 48-byte input produces 24 output bytes.
- The manifest also names `GpuBuffer_BeginWrite_822C6288` and `GpuBuffer_EndWrite_822C2628`. Their implementations are unchanged.

The list holds its begin and end pointers at +4 and +8. The owner stores the slot number at +676. The two 12-byte slots start at +652 with a buffer pointer and capacity in bytes. On return from the write helper the loop rechecks the range, since a guest call can change it.

## Verification

`tests/native/test_native_pose_pack.cpp` checks the conversion boundaries and compares 65,536 rows to the scalar implementation. A separate local comparison exercised 12,000 calls against the recompiled routine with simulated buffer callbacks and checked guest memory, register state and the calls to those callbacks. Real GPU buffer synchronization and visual output still need an in-game check.

The game reads `[perf].native_pose_pack` at startup. The launcher preserves it when saving the configuration. Run `tests/run_native_tests.cmd` on Windows for the native tests.
