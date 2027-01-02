# Linux crash after a mercenary quest: technical notes

**Status:** open PR #367 · **Commits:** 3a51796 (#367) · **Last checked against:** 7a07bdb

## Symptom

On Linux, after the reward screen of the first mercenary quest (the beetles in Bowerstone, handed in to the guard in Fairfax Gardens), the game ends with status 139. The save written there ends the same way at every load (#349):

```
Unhandled guest access violation: read of guest 0x00000010
```

## Root cause

- **Verified** (crash report, disassembly): the read is in the host hook `LuaBind_RunScript_82806168` in `src/core/fable2_f5_lua.h`, not in the game. The hook sees every call from Lua to C++ and reads its string argument at +16, to find the script runner for F5. Here the string is a null pointer, so it reads guest address 0x10.
- **Verified**: the hook does ask `rdable()` in `src/diagnostics/fable2_text_append.h` first. On Windows that is a `VirtualQuery` and refuses the page. On Linux it was a stub that returned true.
- **Verified**: the load of such a save crashes at the same instruction.
- **Inference**: the call comes from the script that closes the quest. I didn't look for which call it is. `Layers.DeactivateLayer(nil)` from the console is not it.

## What changed

- `src/diagnostics/host_memory.h` (new): `Readable()`, with the `VirtualQuery` loop that was in `rdable()` on Windows, and `process_vm_readv` on Linux, which fails on an unreadable page instead of faulting. `src/diagnostics/fable2_ui_input_probe.h` already reads that way.
- `rdable()` calls it on both systems.
- The other checks that always said yes on Linux use it there: `wr()` in `fable2_text_append.h` (the console's writes), `fable2_glyph_probe.h`, `fable2_font_probe.h`, `fable2_ui_text_dump.h` and `fable2_modmenu.h`, whose `read_g()` also said it had read memory without reading it. Their Windows code is unchanged. On Linux the write checks only tell that a page can be read.

## Verification

Linux (Fedora 44 container, clang 20, RTX 4070 Laptop, Vulkan), 1280x720:

| | Before | After |
| --- | --- | --- |
| Load a save made after the quest | status 139, read of 0x10 | loads, closes with status 0 |
| Hand in the quest and take the reward | status 139, same instruction | goes on, closes with status 0 |
| Load the save made after that | | loads, closes with status 0 |

- The build of the first column also had two commits about fonts, which don't touch this code. #349 has the same crash on 85ff8f0 alone.
- Cost: about half a microsecond per check. Loading a save makes about 2,200 checks, 1.2 ms in all; after that there are a few per second.
- `tests/native/test_memory_guards.cpp` (new): 3 of its 10 checks fail with the old stub, all pass now. The other native tests pass on Linux.
- Windows 11 (VM, LLVM 23.1.5): `build.cmd package`, `python -m pytest` (970 passed), the launcher tests and the native tests pass, the new one too.
- The game on Windows 11 (RTX 4070 Laptop, 1280x720), with Direct3D 12 and with Vulkan: the save made after the quest loads and F5 opens its menu. From the save before it, the quest is handed in and pays its 750 gold, and the save made after that loads. Every run closes with status 0.
- Mistrin tried 3a51796 on Linux with a save that crashed before, five times with a fresh copy of it: it loaded every time (#349).
- The glyph and font probes on Linux, in a build that also had my other open fixes: both write real data, and the game closes with status 0. The font probe looks for the English "Press ... to start", so on the Italian disc I gave it that text in a message box (`ui msg`).
- The mod menu probe on Linux, in a build of this branch: the third row of the main menu reads MOD MENU, and LOADED after pressing A on it. For this test I built it with `FABLE2_REMOTE_CONTROL` on, which is normally only in Debug builds, and with the Italian label in place of "Downloadable Content". That build didn't close: the main thread waits for the remote control server, which is still in `accept()`. This change doesn't touch that code.

## Not tested

- The save of the player who reported it.
- `fable2_ui_text_dump.h`: the game doesn't include it, so it wasn't even built.
