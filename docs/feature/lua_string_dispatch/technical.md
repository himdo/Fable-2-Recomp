# Speed up plain Lua table reads

**Status** Merged · **Commits** c95ccf0 (#315) · **Last checked against** c9b4832

## Design

The existing `LuaTable_FindString_82228570` helper optimizes the bucket walk. Its caller still enters the generic key dispatcher for a plain string. `src/core/hotfunc/lua/LuaTable_GetValue_822286D0.cpp` recognizes a table with no metatable and an interned string key, then calls the shared lookup directly. Other types, metatables and input values overlapping the guest stack frames go through the original routine.

`src/core/hotfunc/lua/string_dispatch.h` keeps the guest stack writes, the nil branch and the two ordered word copies into the result. It retains no table or node pointers between calls. The string lookup and garbage collector are unchanged.

The object, key and result use r4, r5 and r6. A TValue stores its tag at +4. The guard checks for tags 5 and 4 and a null metatable at table +12. The two guest frames consume 160 and 112 bytes. A result may alias its source, so the second word is read after storing the first.

## Verification

`tests/native/test_native_string_dispatch.cpp` covers type and metatable checks, a collision chain, a nil value, frame writes and an overlapping destination. A separate local comparison checked 48,000 calls against the recompiled dispatcher with the same string lookup on both sides. It compared guest registers and memory. Gameplay scripting and frame times still need a live check.

The game reads `[perf].native_string_dispatch` at startup. The launcher preserves it when saving the configuration. Run `tests/run_native_tests.cmd` on Windows for the native tests.
