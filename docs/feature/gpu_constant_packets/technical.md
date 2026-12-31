# Batch GPU constant writes

**Status** Merged · **Commits** 55e42e7 (#314) · **Last checked against** c9b4832

## Design

`Gpu_EmitFloatConstants_8221DF98` and `Gpu_EmitFetchConstants_8221D2E0` write runs of changed constants to the guest command ring. Both overrides live in `src/core/hotfunc/render/`. They scan the mask from its high bit, keep the required packet alignment and headers, and copy each 64-byte float block or 24-byte fetch block in guest byte order. The fetch path includes the two trailing writes.

`constant_packets.h` computes a conservative upper bound before changing guest state. Each run can cost up to 16 header and padding bytes. The bound allows another 24 bytes for the tail and cursor margin. The original writer handles refills, non-linear ranges, misaligned cursors, overlap with the cursor fields and empty masks. Single fetch blocks use the original routine too. Staging one block at a time keeps overlapping reads and writes ordered.

The command state in r3 holds the cursor at +48 and the refill limit at +52. The float writer reads its source from r6 and the first register from r5. The fetch writer starts at state +1152 and register 0x4800. A bit in r4 selects 16 or 6 register words respectively.

## Verification

`tests/native/test_native_constant_packets.cpp` covers mask boundaries, room checks, mapping boundaries and overlapping block copies. A separate local comparison checked 12,000 calls per writer against the recompiled functions, comparing the full test memory and guest registers. No real GPU submission or device benchmark was part of that comparison.

The game reads `[perf].native_constant_packets` at startup. The launcher preserves it when saving the configuration. Run `tests/run_native_tests.cmd` on Windows for the native tests.
