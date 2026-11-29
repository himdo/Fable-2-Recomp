# Scenario runner: technical notes

**Status:** no commit yet · **Commits:** none · **Last checked against:** a1ebb93

Labels: **Verified** means read in the repo or measured with the tool and its tests. **Inference** means reasoned, not tested.

## Goal

The function-mapping research proposes **scenario files**: short scripted play sessions that drive the game and check the result ([function_mapping](../function_mapping/technical.md), "Tie-in with the automated checking loop"). They would be E5 evidence for manifest names and regression tests for features. Scenarios also let an AI assistant running on the same machine play the game and see what happened, instead of only reading code.

The research assumed this needed new C++ in the Debug-only remote-control server. Reading the code shows that the f2 console's file transport already does most of it, in Release builds too. What was missing was a runner: something that hands a scenario to the game, waits until it's done, and reports pass or fail.

## Design

### What the console already provides (Verified in `src/core/fable2_console.h`)

| Need | Already there |
| --- | --- |
| Send commands | Lines written to `<game root>\console\in.txt` are read about every 10 frames. The file is then deleted, and its lines are queued: `#` comments, `;` chains, the same as `exec` files |
| Read replies | Host replies are appended to `console\out.txt` as `[tag] msg`, and failures as `[tag] ERR msg`. Lua replies tagged `[console] ` are copied there as `[lua] …` lines by the `cprint` hook |
| Wait for Lua | The queue holds until a Lua command replies, or gives up after 30 s with `[lua] ERR no reply from the Lua command within 30 s` |
| Start from a save | `boot slot <n>` goes from the start-up screens into a save, and prints `[boot] in game` or `[boot] ERR gave up: <step>` |
| Input, reads, checks | `pad`, `wait`, `waitfor ram`, `peek`, `expect` (`ok` or `ERR`), and Lua commands such as `money` and `stats` |
| Off switch | `console_enabled = false` or `FABLE2_CONSOLE=0` turns the transport off |

### The runner: `tools/run_scenario.py`

`python tools/run_scenario.py --root <game root> [--timeout 300] <scenario file>`

**The scenario file** is a plain list of console commands, the same format as an `exec` file, so the same file also runs by hand with `f2 exec`. It's read as UTF-8 with an optional byte order mark (BOM). PowerShell 5.1's `Out-File` writes one, and the console doesn't strip it (`enqueue_text` in `src/core/fable2_console.h`, Verified), so a BOM left in would turn the first command into an unknown Lua line.

**Steps:**

1. Check that `<root>\console\` exists.
2. Wait up to 10 s for any earlier `in.txt` to be taken. If it isn't, stop, and leave that file alone, because it isn't the runner's.
3. Note the size of `out.txt`. Only replies written after that point count.
4. Write the scenario plus a last line `echo __scenario_done <id>` to `in.txt.tmp`, then rename it to `in.txt`, so the game never reads half a file. `<id>` is the time in nanoseconds plus the process id, so a marker from an earlier run never matches. The console's `echo` replies `[echo] <text>` (Verified).
5. Wait up to 10 s for the game to take `in.txt`. If it doesn't, delete the file again, so the scenario can't start later with nobody watching, and stop with a hint: is the game running, with `console_enabled` on?
6. Read `out.txt` from the noted size until `[echo] __scenario_done <id>` arrives, or until `--timeout` runs out. If `out.txt` got shorter, for example because someone cleared it, it is read from the start.
7. Stop early if a `waitui` times out. The console then clears its whole queue (`s.queue.clear()` in `poll`, Verified) and prints `[waitui] ERR timed out waiting for <event>; queued commands dropped`. The end marker goes with the queue, so without this the runner would wait out `--timeout`. It reports the replies up to that line as a FAIL instead. A failed `boot` doesn't clear the queue, so it needs no special case.

**The report:**

- Every reply the scenario produced is printed.
- A reply is a **failure** when it matches `^\[[^\]]+\] ERR ` (any host command's error, including a failed `expect` or `boot`), starts with `[lua] error:`, or starts with `[lua] unknown command`. The last one is what `console_cmds.lua` replies to a typo: `unknown command: <word>` for a lone word that is neither a command nor a Lua value, and `unknown command (and not valid Lua): …` for a line that isn't Lua at all. Neither carries `ERR`, so without this rule a misspelt step would pass.
- **Screenshots** are lines of the form `[shot] saved <path> <w>x<h>`. They are listed at the end, so whoever runs the scenario knows which pictures to open. The `shot` command on `feature/console-screenshot` writes exactly this form; master has no such command yet.

**Exit codes:**

| Code | Meaning |
| --- | --- |
| 0 | No reply was a failure |
| 1 | At least one reply was a failure, including a `waitui` timeout that dropped the rest of the scenario |
| 2 | The scenario couldn't be run or didn't finish: no console folder, an unreadable scenario, `in.txt` not taken, or the timeout. A timeout also prints the replies so far |

Arguments that are out of range, such as a timeout of 0 or less, are usage errors (also 2).

### Example (run in the game, see "Verification")

```text
# From the start-up screens into the first save, then read and change gold (net zero).
boot slot 1
money
gold 100
money
gold -100
money
```

The `money` lines print the gold. `gold -100` takes the 100 back, so an autosave leaves the save as it was. The runner shows them, but it can't compare them yet (see "Follow-ups"). `expect <addr> <value>` is the check that exists today; it needs a known guest address, such as one found with `scan`.

### Scenarios in `tools/scenarios`

Two ready-made scenarios, both run in the game (see "Verification"). Each file starts with a comment saying what it checks, how to start the game for it and how long it takes.

| File | What it checks | Fails when | Start from |
| --- | --- | --- | --- |
| `smoke.txt` | The build gets into a save and Lua works: `boot slot 1`, then `status`, `level`, `pos`, `info`, `money` | `boot` gives up, Lua isn't ready or reports an error, or the game crashes (exit 2) | The start-up screens |
| `widescreen.txt` | The fit-window code writes the right floats into the camera. `ws aspect 21:9` must write 21/9 (`0x40155555`) to `8209FE7C` and 1.75 (`0x3FE00000`) to `8209FDF4`; `ws aspect 16:9` must give back the game's own `0x3FE38E39` and `0x3FAAAAAB`. Ends with `ws aspect auto` | An `expect` finds another value | Anywhere, no save needed |

- **Why these two:** the smoke test is the check behind most PRs: one command, about a minute, no hands. The widescreen test is the first to check a feature's *effect* in game memory rather than only "no errors", and it takes a second.
- **Why not photo mode (yet):** a third scenario opened photo mode, posed and closed it three times. It passed in the game but didn't test what it meant to, so it was dropped (see "Verification" and "Follow-ups").
- **Values:** the floats come from `ApplySize` in `src/core/fable2_fit_window.h`: the aspect is a float, the reference is `aspect * 0.75f`, and a 16:9 aspect gets the original constants back bit for bit. `expect` reads its value with `strtoll(..., 0)`, so hex needs `0x` (Verified in `parse_i`).
- **`boot` needs the start-up screens.** Started from inside a save, it would wait for a title that doesn't come and give up after 4 minutes, or press A in play (Verified in `BootStep`). Restart the game before each scenario that starts with `boot`. `widescreen.txt` can run first, on the start-up screens, then `smoke.txt`.
- **Comments go on their own lines.** The console only skips lines that start with `#` (`enqueue_text`). A `#` after a command becomes part of its arguments.
- **Checked without the game:** `tests/tools/test_run_scenario.py` reads the command names from `fable2_console.h` (`name == "..."`) and `console_cmds.lua` (`add("...")`) and fails if a scenario uses an unknown command, puts a comment after a command, gives `expect`, `poke` or `freeze` a value `strtoll` can't read, has a BOM or has no header comment.

### How an AI assistant uses it

On the machine that runs the game, the assistant writes a scenario, runs the runner, and reads the printed replies. This much was done in the game (see "Verification"). Once `shot` exists, it can also open the screenshots in the list, since Claude Code can read PNG files. That is the loop that gets it "closer to the game": it can try something, look at the result and try again, without anyone pressing buttons.

### Why not the remote-control server

The server (`src/input/remote_control_server.h`) only exists in Debug builds, which run much slower, and it has no console command. The file transport works in the Release builds that players and contributors run. A `console` command in the server is still useful for tools that already talk to it, so it's planned separately.

## What changed

- `tools/run_scenario.py`: the new runner, stdlib only.
- `tools/scenarios/{smoke,widescreen}.txt`: two ready-made scenarios (see above).
- `tests/tools/test_run_scenario.py`: 58 tests in describe/should style. The `main()` tests run against a **fake game**, a thread that takes `in.txt`, deletes it and appends replies to `out.txt`, all inside a temporary folder. The last group checks the files in `tools/scenarios` against the console's command names.
- `tests/README.md`: a row for the new tests.
- `docs/feature/function_mapping/{technical,overview}.md`: the "What's missing for scenario files" list said nothing could read game state, run checks or load a save. It now lists what the console already does, and what is really still missing.
- `src/lua/console_cmds.lua`: a lone word that is neither a command nor a Lua value now replies `unknown command: <word>  -- try help` instead of `= (nothing)`. The first real run showed that a misspelt `mony` ran as Lua, read an undefined global and passed. A call that returns nothing still prints `= (nothing)`, because the rule only covers a single bare name.
- `docs/feature/console_commands/technical.md`: points to the runner, notes that Lua replies are also copied to `out.txt`, and describes the new `unknown command:` reply.

No functions were named or renamed.

## Verification

All on macOS (Verified):

| Suite | Before | After |
| --- | --- | --- |
| `python -m pytest -q` | 494 passed, 15 xfailed | 529 passed, 15 xfailed |
| `python tools/generate_game_versions.py --check` | up to date | up to date |

- Coverage of `tools/run_scenario.py` is 99%. The one line not run is `sys.exit(main())`.
- The runner tests passed three runs in a row (they use threads and real timing, with 10 ms polls).
- **The tests can fail.** The runner was broken on purpose in eight places, for example: the ERR pattern loosened, Lua errors not counted, the marker check dropped, `out.txt` read from the start, the screenshot size not required, a direct write instead of the rename, and the unwatched `in.txt` left behind. Each break failed at least one test.
- A run by hand against a stand-in game printed the PASS report with its screenshot list, and the FAIL report for a failed `expect`.

Then on Windows 11, after reading the runner against the console code (Verified):

| Suite | Before | After |
| --- | --- | --- |
| `python -m pytest -q` | 573 passed, 1 skipped, 15 xfailed (master merged in) | 579 passed, 1 skipped, 15 xfailed |
| `python tools/generate_game_versions.py --check` | up to date | up to date |

- That reading found three gaps, each now fixed with a test: a `waitui` timeout drops the end marker, a typo replied without `ERR`, and a byte order mark reached the console.
- Coverage of `tools/run_scenario.py` is still 99%.
- Each fix was broken on purpose (the typo rule removed, plain `utf-8`, the early stop removed), and each break failed its test.
- With `tools/scenarios` and their checks: 591 passed, 1 skipped, 15 xfailed. A misspelt `mony` in `smoke.txt`, `3FE00000` without `0x` in `widescreen.txt` and a comment after a command (tried in the dropped photo-mode scenario) each failed one test.

**In the game** (Windows 11, Release build of this branch, game started on the start-up screens, nobody at the controls; Verified):

| Scenario | Result | Time |
| --- | --- | --- |
| The example above | PASS, exit 0. `boot` printed `[boot] in game`; the three `money` lines printed the gold before, +100 and back | 56 s, nearly all of it `boot` |
| `mony` (typo), before the `console_cmds.lua` change | **PASS, exit 0**: the console replied `[lua] = (nothing)`. This led to the change | under 1 s |
| `boot slot 1`, `mony`, `Debug`, `money`, after the change | FAIL, exit 1, on `[lua] unknown command: mony  -- try help` only. `Debug` still printed its table, `money` the gold | 56 s |
| Any scenario with the game closed | exit 2, "the game didn't read console/in.txt", and the runner's own `in.txt` was removed | 10 s |
| `tools/scenarios/widescreen.txt`, on the title screen | PASS, exit 0: all four `expect` lines `ok` with the values above; `ws aspect auto` went back to the window's 2.38889 | 1 s |
| `tools/scenarios/smoke.txt`, right after it | PASS, exit 0: `[boot] in game`, then `status`, `level` (`albion`, `bwsmarket`), `pos`, `info` and `money` answered | 55 s |
| A photo-mode scenario (dropped): `boot slot 1`, three times `photo on`, `photo pose 1`, `photo off` with waits, then `money` and `info` | **PASS, exit 0, but not a real test.** The three `[lua] pose …` and `pose: locked … again` replies came *after* the end marker | 92 s |

- **Why the photo-mode run proved little (Verified in the code and `out.txt`):**
  - Photo mode hands its `pose …` and `pose relock` lines to the console with `enqueue_text(line)` (`src/core/fable_2_app.h`), which adds them to the back of the queue, behind the rest of the scenario.
  - While the scenario holds the queue (here with `wait 5s`), photo mode waits 1 s for the console, logs `hero: the console did not answer within 1 s; freezing anyway` to the game log (three times in this run, once per pose), and freezes the world without the pose.
  - Its lines then run once the scenario's own lines and end marker are done, so the runner never sees them, and photo mode was closed by then.
  - A scenario can't work around this, because its own `wait` holds the same queue. Photo mode needs a lane of its own (see "Follow-ups").
  - Nothing broke: every pose ran and was locked again afterwards.
- **Gold isn't fixed between runs.** The same save showed 5,599,996 gold in the runs read a few seconds after `boot`, but 5,729,070 in the photo-mode run, read about 90 s after `boot`. Nothing in that scenario changes gold. The likely cause is the game paying out property rent some time after a load (Inference). A gold check should compare a change, not an absolute value.
- `in.txt` is picked up from the game root, the folder with `default.xex`. The game's script copy of `console_cmds.lua` is reloaded for each command, so the change was also tried in a running game.
- `[lua]` replies reach `out.txt` while a scenario runs.
- A Lua command straight after `boot` ran without a `wait` on this save.

## Not tested

- `widescreen.txt` with `fit_game_to_window` off. The `expect` lines would then fail, which is the intended result (Inference).
- A save that opens with a video. A Lua line waits at most 20 s for the Lua pump, then is dropped with `[lua] ERR Lua commands are not ready` (Verified in `poll`). Such a save might need a `wait` after `boot` (Inference).
- A `waitui` timeout in the game. The runner's early stop is tested against the fake game only.
- Two runners at once on one game root. The second waits for the first one's `in.txt`, but their replies would mix (Inference).
- The launcher and native tests, which this change doesn't touch.

## Follow-ups

- **Comparing Lua values,** for example a runner line such as `#expect money = 220`, or a console command that turns a Lua reading into `ok`/`ERR`.
- **`shot`:** a console command that saves a screenshot using photo mode's capture (`fable2::photomode::take_screenshot`, Release builds) and writes `[shot] saved <path> <w>x<h>`. Written on `feature/console-screenshot` (not built yet).
- **A `console` command in the remote-control server,** with `--port` for the runner. Planned on `feature/remote-console`.
- **A console lane for photo mode,** so its `pose …` and `pose relock` lines run even while a scenario holds the queue, for example a short list the console runs ahead of the queue and its waits. With that, a photo-mode scenario (open, pose, close a few times, then check that Lua still answers) becomes a real test of the path where photo mode starts game Lua. A script started from the wrong thread once corrupted Lua there (#189, [alt_tab_script_crash](../../fix/alt_tab_script_crash/technical.md)).
- **More scenarios:**
  - mouse look: `mouse diag on`, then the same `mouse inject` moves every run, read back with `tools/mouse_stats.py`;
  - evidence for function names: `traceworld` while `gold 100` runs and once without it, to list the functions only the gold change enters (needs a check that the trace catches the update the Lua command runs in).
