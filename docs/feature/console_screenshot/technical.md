# Console screenshot: technical notes

**Status:** no commit yet · **Commits:** none · **Last checked against:** 50778ec

Labels: **Verified** means read in the repo or measured. **Inference** means reasoned, not tested.

## Goal

A scenario played through the f2 console (`tools/run_scenario.py` and `docs/feature/scenario_runner/`, PR #264, not merged yet) can read values and check memory, but it can't show what was on screen. An AI assistant running on the game's machine can open PNG files, so a screenshot at any step of a scenario lets it see the result of what it did, not just read numbers.

Before this change, screenshots came only from two places (Verified):

- photo mode, through its screenshot key (`fable2::photomode::take_screenshot` in `src/core/fable2_photo_mode.h`);
- the remote-control server's `screenshot` command, which exists only in Debug builds (`src/input/remote_control_server.h`).

The console had no way to take one.

## Design

A new host command, `shot [file]`, in `run_host_command` (`src/core/fable2_console.h`).

- **The capture:** it uses the same `fable2::framecapture::CaptureGuestOutputToPng` as photo mode and the server (`src/diagnostics/fable2_frame_capture.h`). That code reads the game's own rendered frame back from the GPU at the game's resolution, so covering windows never show up, and it works with D3D12 and Vulkan (Verified in the header's comments). The renderer comes from `fable2::photomode::presenter_provider()` (`src/input/photo_mode_state.h`), which `src/core/fable_2_app.h` sets at start-up for every build type. So `shot` works in Release builds and without photo mode on.
- **Where the file goes:**
  - With no argument, it goes to `<game root>\console\shots\shot_<YYYYMMDD>_<HHMMSS>.png`, with `_2`, `_3` and so on added when that name is taken. This matches photo mode's naming.
  - A relative `<file>` is relative to `console\`, like `exec`. The rest of the line is the name, so it may contain spaces.
  - The folder is created if needed.
- **The reply:**
  - `[shot] saved <path> <w>x<h>` when it worked. This is the line `tools/run_scenario.py` lists under "Screenshots:", so the two must keep the same form.
  - An extra `[shot] the frame looks black (a loading screen or a fade?)` when the capture's brightness check says so. It isn't an error.
  - `[shot] ERR capture failed: <reason>`, or `[shot] ERR no renderer to capture from yet` before the window exists. A failed write names the file (`could not write the PNG file <path>`), so a bad name is easy to spot.
- **Threads:** the capture waits for a GPU readback, so, as in photo mode, it runs on a thread of its own, not on the game thread that runs the console queue.
  - The command bumps `shot_seq` and sets `shot_wait`.
  - The thread writes its reply through `out()`, which has its own lock, and then stores its number in the atomic `shot_done`.
  - The queue holds while `shot_wait` is set, in the same way it waits for a Lua reply (`lua_seq`/`lua_done`). So the next command, and a scenario's end marker, come after the reply.
  - After 15 s the queue gives up with `[shot] ERR the capture didn't finish within 15 s`. A late thread from an earlier `shot` can't release a newer one, because the numbers differ.
- **Guest memory:** the thread touches none. The command does a little file-system work on the game thread (`exists`, `create_directories`), as `exec` and `out.txt` already do.
- **Linux:** the one platform-specific call is `localtime_s` on Windows; other platforms use `localtime_r`, as photo mode does.
- **The picture's shape (all screenshots):**
  - **The problem (Verified in the game):** with fit-to-window on, the game draws a wider or narrower view into its 16:9 output, and the presenter stretches that to the window (`docs/feature/fit_window/technical.md`). The capture reads the output before that stretch. So on a 3440x1440 window every screenshot came out 3840x2160 and squeezed sideways by 2.389 / 1.778 = 1.34x. This includes photo mode's, which use the same capture. Measured on the same spot at the window's aspect and at a forced 16:9: the quest text was 724 px against 975 px wide, a ratio of 1.35.
  - **The fix:**
    - `src/diagnostics/fable2_frame_aspect.h` (no SDK dependencies):
      - `DisplaySize(w, h, aspect)` gives the size the frame shows at. The side that fits the aspect stays and the other shrinks: 3840x2160 becomes 3840x1607 at 2.39 and 2880x2160 at 4:3. It keeps the frame as it is for aspect 0 (fit-to-window off), a value that isn't finite or isn't above 0, or a shape within a pixel of the frame's own.
      - `ShrinkRgb` averages the covered pixels along that one axis, weighted by area, so thin lines and text don't flicker the way they would with nearest-pixel sampling.
    - `CaptureGuestOutputToPng` (`src/diagnostics/fable2_frame_capture.h`) applies the two after reading the frame. The aspect comes from `framecapture::DisplayAspectSource()`, which `src/core/fable_2_app.h` points at `fable2::fitwindow::CurrentAspect`, as it does for mouse aim (`mouseaim::AspectSource`). `CurrentAspect` is 0 with fit-to-window off, so such captures stay 16:9 as before.
    - Pictures are only ever made smaller, never stretched up. `Result::frame_width`/`frame_height` keep the output's own size when it was shrunk.
  - **Which captures:** photo mode's screenshot key, `shot`, and the Debug-only remote server's `screenshot` all go through `CaptureGuestOutputToPng`, so all three get the fix without changes of their own.
- **Not while paused:** `shot` isn't in `runs_while_paused`, so while `pause` holds the game it waits in the queue like most commands. **Inference:** a capture of a held frame might work, but that's untested, so it's left out.

## What changed

- `src/core/fable2_console.h`:
  - the `shot` command;
  - three state fields and a deadline (`shot_seq`, `shot_done`, `shot_wait`, `shot_deadline`);
  - the queue's wait for it, and `shot_wait` in the idle check;
  - `shot` added to `help`, `hosthelp` and the command list at the top of the file;
  - the include of `fable2_frame_capture.h`, which `main.cpp`, the only file that includes the console header, already pulled in through photo mode.
- `src/diagnostics/fable2_frame_aspect.h` (new): `DisplaySize` and `ShrinkRgb`.
- `src/diagnostics/fable2_frame_capture.h`:
  - `DisplayAspectSource()`;
  - the shrink to the shape the player sees;
  - `Result::frame_width`/`frame_height`;
  - the file name in the write error;
  - the header comment (its users, and the cost now measured).
- `src/core/fable_2_app.h`: points `DisplayAspectSource()` at `fitwindow::CurrentAspect`, next to mouse aim's `AspectSource`.
- `tests/native/test_frame_aspect.cpp` (new) and a line in `tests/run_native_tests.cmd`. 13 sections:
  - the shrunk height at 2.39 and 32:9, and the shrunk width at 4:3;
  - 16:9 and within-a-pixel kept;
  - 0, negative, NaN and infinity kept;
  - never larger, nor below one pixel;
  - halving rows, 1.5-row weights, columns, a flat colour at 2.39, channels kept apart;
  - inputs that aren't a one-axis shrink returned unchanged.
- `tests/README.md`: the native tests' list.
- `docs/feature/console_commands/technical.md`: a `shot` row in the photo mode and research table.

No game functions are called, hooked or overridden, so none needed names.

## Verification

On macOS, before Windows was available: `python -m pytest -q` gave 494 passed, 15 xfailed, before and after. That includes `tests/core/test_world_thread_runscript.py`, which checks that only the world-update service runs game Lua; the new thread only writes replies.

**On Windows 11** (Release build, master merged in at 50778ec, game files from the disc, 3440x1440 window, fit-to-window on; Verified):

| Suite | Result |
| --- | --- |
| `build.cmd -release fable_2` | Builds. The one warning (`-Wabstract-final-class` in `fable_2_app.h:75`) is older than this branch |
| `python -m pytest -q` | 538 passed, 1 skipped, 15 xfailed, the same as before the change |
| `python tools/generate_game_versions.py --check` | up to date |
| `python tools/check_manifest_names.py --base origin/master` | OK, nothing new |
| `tests\run_native_tests.cmd` (LLVM on PATH) | every test passed, including `frame-aspect` (35 assertions, 2 test cases) |
| `dotnet run --project tests/Fable2.Launcher.ConfigTests -c Release` | passed |

- **Breaking the helpers on purpose:** each break failed a native test:
  - every pixel weighted 1 (the 1.5-row and column sections);
  - the aspect comparison flipped (the 2.39, 32:9 and 4:3 sizes);
  - the one-pixel tolerance removed.

**In the game**, `shot` run from a scenario (`tools/run_scenario.py` from `feature/scenario-runner`) with nobody at the controls:

| Step | Result |
| --- | --- |
| `shot` on the title screen | `[shot] saved …\console\shots\shot_<date>_<time>.png 3840x2160` in 0.7 s; the runner listed it under "Screenshots:" |
| `boot slot 1`, `wait 3s`, `shot`, `shot test shots\in the market.png`, `status` | Both saved; the folder with a space was created; `status` came after both replies, so the queue waited for each file |
| `shot Q:\no such drive\x.png` | `[shot] ERR capture failed: …`, exit 1 |
| Names with control characters (a test-script mistake turned `\f` and `\a` into form feed and bell) | `ERR … could not write the PNG file`: Windows refuses such names. That is why the error now names the file |
| Before the fix: the same spot at the window's aspect and at `ws aspect 16:9` | Both 3840x2160; the window-aspect one squeezed 1.35x (quest text 724 against 975 px wide) |
| After the fix: the same spot at the window's aspect, `ws aspect 16:9`, `ws aspect 4:3`, and the window's aspect again | 3840x1607, 3840x2160, 2880x2160, 3840x1607. The "E" keycap measures 1.26, 1.25 and 1.29 (width / height), and 0.039 of the picture's height in each, so nothing is squeezed. The 2.39 picture shows the wider view the player sees |

- **Claude Code opened the pictures** with its file reader, the full 24.9 MB 3840x2160 ones included, which it scaled down for viewing. So no smaller size option is needed.
- **File sizes** (uncompressed PNG, width x height x 3 bytes): 24.9 MB at 3840x2160 and 18.5 MB at 3840x1607.
- **A capture takes about 0.5 s**, measured as the time between the `shot` reply and the next one.

## Not tested

- The black-frame line on a loading screen or fade.
- Photo mode's own screenshot key after the fix. It uses the same function, so it should get the same shapes (Inference).
- The Debug-only remote server's `screenshot` after the fix (same function; Inference).
- A window narrower than 16:9 at its own aspect, rather than forced with `ws aspect 4:3`.
- **The Linux build** (`localtime_r` branch, and the new header, which uses only the standard library).

## Follow-ups

- **A scenario with `shot`:** `tools/scenarios/shot.txt` on `feature/shot-scenario`, which builds on #264 and this PR.
- **Smaller files (optional):** the PNGs are uncompressed. Real deflate compression would make them several times smaller, but it needs zlib or a small encoder.
