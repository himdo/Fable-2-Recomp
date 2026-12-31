# Native collision group filtering technical notes

**Status:** open PR #326 · **Commits:** — · **Last checked against:** 1940984

The leaf at `0x82DB0650` tests two packed group words. A shared, nonzero system uses two subgroup exclusions. Other pairs select one live matrix bit. The native version uses a direct bit test in place of a leading-zero sequence and keeps the original read before the byte store, including when addresses overlap.

The override preserves CR6 and the scratch registers. The generated implementation remains available through the original entry. Run `tests/run_native_tests.cmd` for synthetic exclusion, table, write-order and register checks.

## Measured

On 2026-12-31 the override and the generated function were built with the game's Release flags (Clang 23, i5-8600K). Over 4 million random cases, the context and guest memory were the same after each call. Time per call, best of 25 runs of 409,600 calls:

| Pairs of the same system | Original | Option off | Option on |
| --- | --- | --- | --- |
| 0% | 4.6 ns | 6.5 ns | 4.9 ns |
| 20% | 5.6 ns | 7.7 ns | 6.0 ns |
| 50% | 7.6 ns | 9.3 ns | 7.4 ns |

So the native version is about as fast as the generated one, and having the override in the build costs about 2 ns per call while the option is off. This times the function alone, called from one place. How often the game calls it per frame is not measured.
