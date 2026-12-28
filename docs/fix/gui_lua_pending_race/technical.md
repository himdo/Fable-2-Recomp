# GUI Lua queue read without its lock: technical notes

**Status:** merged · **Commits:** 7fc316b (#308) · **Last checked against:** c9b4832

Labels: **Verified** (read in the code), **Reported** (seen by someone, not reproduced here),
**Inference** (reasoned, not checked).

Ported from NSA88's [PR #301](https://github.com/himdo/Fable-2-Recomp/pull/301) (the
"pending work indicator" part of its GameFace and Lua changes). This is that part on its own, with
the hooked functions named.

## Symptom

No crash or glitch has been reported that traces back to this. It is a data race: undefined
behaviour that may never show, or may show as a rare crash or a lost GUI command.

## Root cause

`src/core/fable2_gui_lua.h` runs Lua chunks inside GameFace's GUI Lua state (see
[gui_lua_bridge.md](../../reference/gui_lua_bridge.md)). Chunks wait in `State::pending`, a
`std::deque<Pending>`.

- **Verified:** chunks are added under `State::mu` by `enqueue()` (the console's `gui` command)
  and `enqueue_all()`. `enqueue_all()` is also called by `send_ui_aspect()` in
  `src/core/fable2_console.h` on every UI aspect change (a window resize, `ws` on/off), and by
  the `ws apply`/`ws tune` console commands.
- **Verified:** the three hooked GameFace natives (`GameFace_LuaGetElement_82BB68D8`,
  `GameFace_LuaGetAttribute_82BB6CA0` and `GameFace_LuaSetAttribute_82BB7100`) called
  `s.pending.empty()` **without** `mu`, on the GUI thread, before deciding to call `drain()`.
  `getAttribute` runs about 2,700 times a second in gameplay (from the source comment).
- **Verified:** `drain()` also read `s.states.size()` without `mu` in its retry check, while
  `note_state()` adds to `states` under `mu`. `status_line()` (`gui status`) read both containers
  without `mu`.
- Reading a standard container while another thread changes it is undefined behaviour in C++,
  even for a read as small as `empty()`.
- **Inference:** the hooks only check the queue once `armed` is set, and `poll()` sets it on the
  console's first frame, so in normal play the unlocked read runs on every one of those calls.
  A resize at the same moment could make the GUI thread read the deque mid-change.

## What changed

- `src/core/fable2_gui_lua.h`:
  - `State::has_work`, a `std::atomic<bool>`, says whether `pending` has anything. It is only
    written while holding `mu`: after every `push_back`/`push_front` (`true`) and after
    `pop_front` (whether any are left).
  - The three hooks check `has_work.load(std::memory_order_acquire)` instead of
    `pending.empty()`. `drain()` still takes `mu` and checks the deque itself before using it,
    so a stale `true` costs one lock and nothing else.
  - The retry check in `drain()` reads `states.size()` under `mu`, and `status_line()` holds
    `mu`. Nothing calls `status_line()` with `mu` held, so this can't deadlock (**Verified**: its
    only caller is the `gui status` command in `src/core/fable2_console.h`).
  - The overrides are renamed to the manifest names below, and so are their `__imp__` calls.
- `fable_2_manifest.toml`: three functions named, each with a comment saying what it does and
  how that is known. The comment of `ProcessAndCompareAndProcess_82BA8AC8` follows the rename.
- `docs/reference/gui_lua_bridge.md`: the address table shows the new names.
- `tests/core/test_gui_lua_queue.py`: checks the source so the unlocked read can't come back,
  because CI can't build the game.

Functions named:

| Address | Name | Was | Evidence |
| --- | --- | --- | --- |
| `0x82BB68D8` | `GameFace_LuaGetElement_82BB68D8` | `ProcessAndHandleType3_82BB68D8` | **Verified** earlier from GameFace's registration table (`gui_lua_bridge.md`), and at runtime: the console's `gui` commands run from this hook |
| `0x82BB6CA0` | `GameFace_LuaGetAttribute_82BB6CA0` | `ProcessAndHandleType_82BB6CA0` | Same |
| `0x82BB7100` | `GameFace_LuaSetAttribute_82BB7100` | `ProcessAndReadAndProcess_82BB7100` | Same |

The registration was not read again for this branch, because the generated code isn't available
on the machine the change was made on.

## Verification

| Check | Before | After |
| --- | --- | --- |
| `python tools/generate_game_versions.py --check` | up to date | up to date |
| `python tools/check_manifest_names.py --base origin/master` | OK, 0 new or renamed | OK, 3 renamed |
| `python -m pytest -q` | 747 passed, 4 skipped, 15 xfailed | 791 passed, 4 skipped, 15 xfailed (the 44 new tests in `tests/core/test_gui_lua_queue.py`) |
| Launcher tests (`dotnet run --project tests/Fable2.Launcher.ConfigTests -c Release`) | pass | pass |

The new test was also run against two broken copies of the header (outside the repo): with one
hook switched back to `!s.pending.empty()`, and with the `has_work.store` after `enqueue`'s push
removed. It reported both.

## Not tested

Merged on 2026-12-23 as 7fc316b (#308). This list is what the PR itself didn't test; add any in-game check made since.

- No build: the change was made on a Mac, without the game files or `generated/`, so it has not
  been compiled.
- Not run in the game: the `gui` console commands, `gui status` and window resizing still need
  checking in a Windows Release build.
- Native tests (Windows only) not run.
- `check_manifest_collisions.py` not run (it needs a built SDK). The new names start with
  `GameFace_`, which no runtime export uses.
