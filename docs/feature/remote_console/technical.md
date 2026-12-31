# Remote console: technical notes

**Status:** merged · **Commits:** 633728d (#267) · **Last checked against:** 50778ec

Labels: **Verified** means read in the repo, or measured with the tests and checks below. **Inference** means reasoned, not tested.

## Goal

The remote-control server (`src/input/remote_control_server.h`, Debug builds only) lets a script or an AI assistant press buttons, take screenshots and read the front-end screen over a local TCP port. It couldn't run f2 console commands, so a tool on the server had no way to:
- load a save (`boot slot`);
- read values (`money`, `peek`);
- check memory (`expect`).

The function-mapping research listed this as missing ([function_mapping](../function_mapping/technical.md)). The f2 console can also be driven through `console\in.txt` in any build, which is how the scenario runner works (`tools/run_scenario.py`, PR #264, not merged yet). This change gives tools that already talk to the server the same commands, without polling files.

## Design

### The `console` command

| | |
| --- | --- |
| **Request** | `{"cmd":"console","line":"money; stats","timeout_ms":30000}`. `line` holds one or more lines, and `;` chains work, exactly as typed after `f2` or in an `exec` file. `timeout_ms` is optional (default 30000, at most 600000) |
| **Reply** | `{"ok":…,"finished":…,"dropped":…,"failing":N,"truncated":…,"lines":["[lua] = 120", …]}`, plus `"error"` when `ok` is false, and the request's `id` if it had one |
| **`ok`** | true when the commands finished in time and no reply was a failure |
| **`dropped`** | true when a `waitui` timed out: the console then clears its whole queue, so the rest of the request never runs. The request ends at once with `"error":"a waitui timed out and dropped the rest of the commands"` instead of waiting out its timeout |
| **A failing reply** | See "Which replies fail" below |
| **`truncated`** | true after 2,000 replies to one request; the rest is still written to `console\out.txt` |

### Which replies fail

`fable2::console::replies::IsFailingLine` in `src/core/fable2_console_replies.h` (new; no SDK dependencies, so it has a native test). A reply fails when it is:

- `[tag] ERR …`, from any host command (a failed `expect`, `boot` or `waitui`);
- `[lua] error: …` (a Lua error) or `[lua] unknown command …` (a line that is neither a command nor Lua);
- a Lua command whose game call didn't work, as `src/lua/console_cmds.lua` words it: `<label> failed: …`, `… not available …`, `… not found …` (each as whole words, before any `"` or `=`, so a value such as `[lua] = "Quest failed"` doesn't count), or one starting `no hero (load a save first)`, `usage: …` or `cannot compile`.

These are the rules `tools/run_scenario.py` applies to `console\out.txt` on PR #264, so the two routes agree on what a failure is. Change both together; the header says so. The branch first counted only `ERR` and `[lua] error:`, so a `usage:` reply or a Lua call that "failed" came back `ok:true` (Verified in the game: `warp no_such_place_x` now fails on its `usage:` reply). `IsQueueDroppedLine` in the same header recognises the `waitui` reply that clears the queue.

### How it runs (Verified in the code)

- **Fable2App connects the server to the console** (`SetConsoleRunner` in `src/core/fable_2_app.h`, inside the `FABLE2_REMOTE_CONTROL` block). So the server header still doesn't include the console header. This is the same arrangement as `SetPresenterProvider`.
- **`fable2::console::run_remote` (in `src/core/fable2_console.h`):**
  - registers a **capture** for this request, with a numbered start and end marker;
  - sets `active`, as typing `f2` does, so the queue runs even with the file transport off;
  - queues `echo __remote_start <n>`, the lines, and `echo __remote_done <n>` with `enqueue_text`, which locks the queue, so the server's thread may call it;
  - waits until the end marker's reply arrives, a `waitui` drops the queue, the timeout passes, or the server stops.
- **`out()` hands every reply to the captures** (`feed_captures`).
  - A capture only collects replies after its own start marker. Without it, the replies of an earlier request that timed out, which still run, landed in the next request's reply, end marker included (Verified in the game; see "Verification").
  - The `waitui` reply that drops the queue ends every open capture, including one whose start marker hadn't come yet: its lines were in the cleared queue.
  - Replies come from the game thread, the console thread and the Lua `cprint` hook, so the captures have their own lock. The lock order is always `out()`'s lock, then the capture lock.
  - An atomic count lets `out()` skip the capture lock when no request is waiting, which is always the case in Release builds, where the server doesn't exist.
- **Where the commands run:** only the queuing happens on the server's thread. Host commands still run on the game thread, and Lua runs on the world thread, through the queue as always. Nothing here calls `RunScript` (CLAUDE.md's alt-tab rule), and `tests/core/test_world_thread_runscript.py` still passes.
- **Waiting:**
  - The wait wakes at least every 250 ms to check whether the server is stopping, so `Stop()` doesn't hang on a long request. It never wakes past the deadline.
  - The connection is busy until the reply. The timer thread still releases timed pad inputs meanwhile.
- **After a timeout,** the queued lines still run. They can't be taken back out of the queue.
- **The markers show in `console\out.txt`** as `[echo] __remote_start <n>` and `[echo] __remote_done <n>`. The scenario runner ignores them: they are neither failures nor its own marker.

### Client

`tools/fable2_control.py console "<commands>"` or `console --file scenario.txt`, with `--timeout-ms N`.
- It sends the request and prints the reply, like every other command.
- It exits 0 when `ok` is true, otherwise 1.
- The socket waits for the timeout plus 5 s, because the server answers only once the commands finish. Every other command keeps the old 10 s.
- Giving neither or both of the commands and `--file`, a missing file, or a timeout below 1 ms is a usage error (exit 2).

### Why both this and the file route

The file route (`console\in.txt`) works in Release builds, which run much faster, and needs no server. This route needs a Debug build, but answers directly and fits tools that already use the server, such as a harness that presses buttons and takes `screenshot`s in between. Once both are merged, `tools/run_scenario.py` could get a `--port` option to use this route.

## What changed

- **`src/core/fable2_console_replies.h` (new):** `IsFailingLine` and `IsQueueDroppedLine`.
- **`src/core/fable2_console.h`:**
  - the capture (`Capture` with its start and end markers, `feed_captures`, called at the end of `out()`), which also ends on a dropped queue;
  - `run_remote` and its `RemoteResult` (`finished`, `dropped`, `truncated`, `lines`);
  - the includes `<condition_variable>`, `<functional>` and `fable2_console_replies.h`.
- **`src/input/remote_control_server.h`:**
  - `ConsoleReply` (with `dropped`), `ConsoleRunner` and `SetConsoleRunner`;
  - `HandleConsole`, which counts failing replies with `IsFailingLine` and reports `dropped`;
  - `console` in the dispatch, in the unknown-command list and in the header comment.
- **`src/core/fable_2_app.h`:** connects the two, Debug builds only.
- **`tools/fable2_control.py`:** the `console` subcommand (`build_console`), and a `timeout` parameter for `run()`.
- **`tests/native/test_console_replies.cpp` (new)** and its line in `tests/run_native_tests.cmd`: 45 assertions in 3 test cases. The cases are the ones `tests/tools/test_run_scenario.py` (#264) uses for its rules, plus whole-word and non-reply cases and the dropped-queue line.
- **`tests/tools/test_fable2_control.py`:** 10 tests:
  - the request from an argument or a file;
  - the default and smallest timeout;
  - the socket timeout, for `console` and for other commands;
  - the four usage errors;
  - `run()` passing its timeout to the connection.
- **`tests/README.md`:** the client's row and the native tests' list.
- **`plans/ai-remote-input-control.md`:** `console` in the protocol table.

No game functions are called, hooked or overridden, so none needed names.

## Verification

On macOS, before Windows was available:

| Check | Before | After |
| --- | --- | --- |
| `python -m pytest -q` | 494 passed, 15 xfailed | 504 passed, 15 xfailed |
| `python tools/generate_game_versions.py --check` | up to date | up to date |

- **Client coverage:** 97% of `tools/fable2_control.py`. The lines not run are `conn()`, which the tests replace, and `__main__`.
- **`feed_captures` and `run_remote`** (the first version, without the start marker or the dropped queue): copied out of the header into a test program, with a stand-in queue that replies from another thread, and run under ThreadSanitizer. A finished request, a 400 ms timeout and a stopping server all behaved as described, with no data races reported.

**On Windows 11** (master merged in at 50778ec; Verified):

| Suite | Result |
| --- | --- |
| `build.cmd fable_2` (Debug) | Failed at first: `R"(,"error":"{} failing line(s)")"` ends the raw string at `line(s)"`, so the branch had never compiled. With a `R"j(…)j"` delimiter it builds; the one warning (`-Wabstract-final-class` in `fable_2_app.h:75`) is older than this branch |
| `python -m pytest -q` | 548 passed, 1 skipped, 15 xfailed, the same as before the change |
| `python tools/generate_game_versions.py --check` | up to date |
| `tests\run_native_tests.cmd` (LLVM on PATH) | every test passed, including `console-replies` (45 assertions, 3 test cases) |

- **Breaking the rules on purpose:** each of six breaks failed a native test:
  - no `"`/`=` limit;
  - no word boundary at the start, or at the end;
  - `unknown command` left out;
  - the dropped line matched without its ending;
  - an empty tag `[] ERR` allowed.

**In the game** (Debug build, 3440x1440 window, `python tools/fable2_control.py` on the same machine):

| Request | Result |
| --- | --- |
| `ping`; `console "status; echo hello"` on the title screen | `ok:true`, both replies |
| `console "waitui NO_SUCH_EVENT 2s; status; echo after"` | After 2 s: `ok:false`, `dropped:true`, the `waitui` line only, exit 1. Before the change it would have waited out the 20 s timeout |
| `console "wait 10s; echo late" --timeout-ms 2000`, then `console "echo next"` | The first: `finished:false` after 2 s. **Before the start marker**, the second reply held `[echo] late` and `[echo] __remote_done 3` from the first request as well as `[echo] next`. After it (with `wait 5s` and 1 s): only `[echo] next` |
| `console "mony"` on the title screen | `ok:false`: `[lua] ERR Lua commands are not ready (load a save first); dropped: mony` |
| `console --file` with `boot slot 1`, `status`, `level`, `money`, `mony`, timeout 400 s | `ok:true` in 38 s: `[boot] in game`, `level: ok -> "albion", "bwsmarket"`, `money: ok -> 5599996`. `mony` replied `[lua] = (nothing)`: on master a lone unknown word isn't flagged; #264 changes `console_cmds.lua` so it replies `unknown command: mony`, which this rule already counts |
| `lua error("boom")`, `warp no_such_place_x`, `expect 8209FE7C 0x12345678 32` | Each `ok:false`, `failing:1` (a Lua error, a `usage:` reply, an `expect` ERR) |
| `lua return Money.Get(QuestManager.HeroEntity) ~= nil`, `time` | `ok:true` (`[lua] = true`, `timeofday: ok -> 0.807…`) |
| `console "wait 120s; echo never" --timeout-ms 300000`, then the game window closed by hand | The game logged "Window closing" and hard-exited 0.2 s later; the client got "connection forcibly closed" at once, exit 1. Nothing hung |

- **The Debug build has its own saves** (`out\build\win-amd64-debug\saves`). Its only save there was an early one, so the first `boot slot 1` loaded the start of the story, and its two Lua commands then timed out (`no reply … within 30 s`). With the Release saves copied in, the same request passed. Use the same saves in both builds before testing `boot` over the server.

## Not tested

- **The server's own stop path** (`keep_waiting` returning false during a request): closing the window hard-exits the process without stopping the server first, so the 250 ms check never ran in the game. It was only tested with the stand-in (macOS, ThreadSanitizer).
- Two requests at once on two connections, and a request while a scenario runs through `console\in.txt`. Each capture keeps its own markers, but replies from the other source that are printed between them would show in both (Inference).
- More than 2,000 replies in one request (`truncated`).
- **Linux:** the Linux build, where the server exists in Debug builds too. The new header uses only the standard library.

## Follow-ups

- After this and `feature/scenario-runner` (#264) are both merged:
  - `--port` for `tools/run_scenario.py`;
  - a link from the `console_commands` doc to this route;
  - a test that compares `IsFailingLine` with `run_scenario.py`'s rules on the same lines, so the two can't drift apart.
