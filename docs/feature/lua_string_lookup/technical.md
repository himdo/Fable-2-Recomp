# World Lua string lookup

**Status:** merged · **Commits:** 819fd85 (#301) · **Last checked against:** 86c7d0b

## Why this path does extra work

`LuaTable_FindString_82228570` receives the table in r3 and an interned string
in r4. Its first pass follows every link in a bucket to issue PowerPC `dcbt`
hints. The current recompiler emits no host instruction for those hints.
The translated link loads still run, even on an immediate hit. The second
pass starts from the original head and overwrites the first pass's scratch
register and comparison result before either can be used.

## Change

The strong override in `src/core/hotfunc/lua/` performs the second pass
directly. It reads the table's count at +8, the string hash at +8 and the
bucket base at +20. Each node occupies 20 bytes. A match requires tag 4
at +12 and pointer equality at +8. The next link is at +16. On a miss the
result is the game's fixed nil object, including its sign extension.

The override preserves the 32-bit shifts, the full-width additions and the
final values of r3, r7–r11 and CR6. It uses the guest word loader and keeps
no cached node pointers. Like the existing search it requires a stable Lua
table. It provides no synchronization for concurrent table mutation.

## Verification

`tests/native/test_lua_string_lookup.cpp` runs in the normal native suite
with synthetic words. It checks the read order for a head hit, a tag mismatch
and a collision ending in a miss, plus register results and XER.SO propagation.

On Windows x64 a local harness compared 6,000 synthetic lookups with the
unmodified generated routine. Guest memory and the complete PPC context
matched. A second instrumented run checked the load sequence after removing
only the prefetch traversal. The harness and generated inputs stay outside
the repository. A standalone game session with this override has not been run.
