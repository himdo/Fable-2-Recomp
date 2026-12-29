# Native Lua integer lookup technical notes

**Status:** open PR · **Commits:** — · **Last checked against:** c9b4832

The helper at `0x82229260` returns the address of a Lua value. Dense integer keys take two table reads. Sparse keys convert through the guest stack, select a numeric bucket and walk its chain. The implementation uses a direct 20-byte node stride, keeps the original register widths and returns the guest nil pointer on a miss.

No table pointers survive the call. Numeric conversion, tag checks and the guest conversion slot remain observable. This entry is separate from the string-key lookup. Run `tests/run_native_tests.cmd` for synthetic array and hash cases. The option check itself costs time, so compare real frames before considering a default change.
