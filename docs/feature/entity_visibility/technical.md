# Native entity visibility technical notes

**Status:** merged · **Commits:** 12047fa (#323) · **Last checked against:** c9b4832

## Reason and implementation

Repeated translated register operations add work to every visibility check. The named overrides in src/core/hotfunc/entity/EntityVisibility.cpp keep the guest callbacks for position, camera and history. The helpers in entity_visibility.h implement the timing and range decisions.

EntityVisibility_Refresh_822142E0 records a check even if the entity misses its phase. Only a full refresh advances the second timestamp. Combining the two can postpone a refresh each time a phase is skipped. EntityVisibility_InRange_82214420 compares squared distance with the squared radius and uses the existing history and cached visibility when required. The manifest names both functions. Incompatible register configurations retain the generated implementation.

## Verification

The native tests in tests/native/test_entity_visibility.cpp exercise phase selection, time boundaries, wraparound and distance decisions. Local differential testing compared 89,280 cases with the generated functions, including context, memory, read order and callbacks. The integrated town run included other changes. Repeat the same route with identical settings on both revisions before attributing a performance difference to this change.
