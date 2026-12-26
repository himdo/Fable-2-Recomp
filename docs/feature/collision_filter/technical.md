# Native collision group filtering technical notes

**Status:** open PR · **Commits:** — · **Last checked against:** c9b4832

The leaf at `0x82DB0650` tests two packed group words. A shared, nonzero system uses two subgroup exclusions. Other pairs select one live matrix bit. The native version uses a direct bit test in place of a leading-zero sequence and keeps the original read before the byte store, including when addresses overlap.

The override preserves CR6 and the scratch registers. The generated implementation remains available through the original entry. Run `tests/run_native_tests.cmd` for synthetic exclusion, table, write-order and register checks. An instrumented gameplay comparison is still needed to evaluate dispatch cost.
