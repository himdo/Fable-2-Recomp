# Audio mixer latency: technical notes

**Status:** merged, not tested in game · **Commits:** SDK 632971d, 521fe47, 8c6acc8, 22d2ca4, f9e548d (rexglue-sdk#62–#66), pins in 779aa24 (#318) and e6f81a1 (#350) · **Last checked against:** 779aa24 (SDK main e85f09f)

Ported from the audio part of NSA88's PR [#301](https://github.com/himdo/Fable-2-Recomp/pull/301), which shipped its SDK changes as a `.patch` file. That PR describes this area as "Remove an extra mixer wait, adjust the SDL buffer and XMA paths". The SDK changes here are real commits on an SDK branch instead; the game side needed only a submodule bump, which came with #318 (779aa24).

The text describes SDK 0.10. In SDK 0.15 the device callback mixes all streams, so there is no frame pipe (5), and the permit returns when the mix takes a frame (6). The rest is carried over. The fade (8) follows the mix: a stream that misses a frame while another plays does not fade. The three switches are `runtime.audio_worker_high_priority`, `runtime.audio_volume_mask_yield` and `runtime.xma_kick_wakes_worker`, without old names.

## Goal

Fewer audio dropouts and less output latency, without changing the default timing until it has been measured on Windows and Linux. The guest mixes one 5.1 frame of 256 samples (5.3 ms at 48 kHz) per permit; the SDK queues up to `audio_maxqframes` (default 8, about 43 ms) of them for SDL.

How a frame moves (**Verified** in the SDK source):

1. `AudioSystem::WorkerThreadMain` waits on the client's semaphore (one permit per free queue slot) and calls the guest's render callback.
2. The guest mixes (`AudioRender_UpdateAndRun_82CDABC8`, which calls `XAudioGetVoiceCategoryVolumeChangeMask` and then releases the semaphore that wakes its own mixing workers) and submits the frame (`AudioRender_SubmitFrame_82CD82E8` → `XAudioSubmitRenderDriverFrame` → `AudioSystem::SubmitFrame`, under the audio system's global lock).
3. `SDLAudioDriver::SubmitFrame` queues a copy; the SDL device callback converts it, hands it to SDL and returns the permit.

## Design

Each change, why it should help, and its risk. Changes to timing sit behind a cvar that defaults to the current behaviour; bug fixes do not.

| # | Change | Why | Risk | Default |
| --- | --- | --- | --- | --- |
| 1 | **Worker: no 500 ms sleep after an empty wake.** When `WaitAny` (500 ms timeout, alertable) ended with a timeout or an APC, the worker then slept another 500 ms. | The wait already waited. A permit the device returns during that sleep goes unserviced, so the guest mixes nothing for up to half a second (**Inference**: how often an APC lands on this thread in Fable II is not measured). | Low: the worst case is an extra loop turn per timeout or APC. | Always (bug fix) |
| 2 | **Worker: 1 ms sleep after a failed wait.** | A failing `WaitAny` used to spin the thread at 100%. | None. | Always (bug fix) |
| 3 | **Worker priority** (`audio_worker_high_priority`). Raises only the worker thread to above normal, on Windows. | The worker has a 5.3 ms deadline per frame; a busy CPU can make it miss it. POSIX `set_priority` asks for `SCHED_FIFO`, so Linux is left alone. | Could take time from the game's own threads on a machine with few cores. | Off |
| 4 | **Volume-mask yield** (`audio_volume_mask_yield`). `XAudioGetVoiceCategoryVolumeChangeMask` slept 1 µs: a `SwitchToThread` on Windows, a short `nanosleep` on Linux. | Fable II calls it at most once per mix pass, just before it wakes its mixing workers (**Verified** in the manifest entry for `AudioRender_UpdateAndRun_82CDABC8`). Yielding there can give away the render thread's timeslice at the worst moment (**Inference**). The yield comes from Xenia, for titles that poll this in a loop. | Off could make such a title spin; Fable II does not poll it. | On (current) |
| 5 | **Lock-free frame pipe** (`include/rex/audio/sdl/frame_pipe.h`). A fixed 64-slot single-producer, single-consumer ring replaces the mutex, `std::queue` and free-list `std::stack`. | The device callback no longer takes a lock the guest also takes, and the producer never allocates. The producer is serialized by the audio system's global lock; 64 is the most permits there can ever be (`static_assert` in `SDLAudioSystem::CreateDriver`). | A guest that submits without a permit now has frames dropped (warned once) instead of an ever-growing queue. | Always |
| 6 | **Permit before the SDL put.** The callback returns the permit as soon as the frame is converted and its slot freed. | Before, a failed `SDL_PutAudioStreamData` recycled the frame but never returned its permit, so each failure lost one for good (**Verified** in the old code). The guest can also mix the next frame while SDL queues this one. | None found. | Always (bug fix) |
| 7 | **Underrun silence sized to the request.** | Before, an underrun put a whole 256-sample frame of silence even when SDL asked for less; the extra sat in the stream ahead of the next real frame, up to 5.3 ms late (**Verified** in the old code). | None found. | Always (bug fix) |
| 8 | **Gap ramp** (`include/rex/audio/sdl/gap_ramp.h`). On an underrun, ramps the last sample to silence over 1 ms, then fades the next frame in over 1 ms. | Hides the click of a jump to zero and back. Uninterrupted playback is left bit-identical (unit test). | Changes samples only around a gap, which was already a fault. | Always |
| 9 | **XMA: check again under the lock** in `XmaContext::Work`. | A kick decodes inline on the guest thread while the XMA worker sweeps; both could pass the unlocked check and decode one kick twice. | None: the second caller now returns false. | Always (bug fix) |
| 10 | **XMA: worker wake per kick** (`xma_kick_wakes_worker`). | A kick is the only thing that enables a context (**Verified**, `git grep`), and the kick decodes it inline, so the sweep it wakes normally finds nothing. Off saves a thread wake and a 320-context pass per kick. | Off: a context kicked before it is allocated is not decoded until its next kick. | On (current) |

Not ported from #301 (and why):

- **`audio_maxqframes` 8 → 16.** Doubles the queued audio (about 85 ms) in trade for fewer dropouts. The cvar already exists, so the game can try 16 without an SDK change.
- **Audio statistics** (`FABLE2_AUDIO_STATS` environment variable, a 5-second `[audio-flow]` log line, gap and peak counters; its credits say it was adapted from Fable2RE's `hooks_audio_trace.cpp`, MIT). Pure instrumentation behind an environment variable; not needed for the change.
- **AVX2 `XmaContext::ConvertFrame`.** Only compiled with `__AVX2__`, and this project builds with `-march=x86-64-v2`, so it would be dead code. It matched the SSE path bit for bit on 4000 random frames (including out-of-range values and NaN) under Rosetta, so it can come back with a Haswell build if that is ever adopted.
- **Kick loop rewrite** with `std::countr_zero`. Same behaviour, no measurable gain.

## What changed

SDK (`thirdparty/rexglue-sdk`), split into five PRs so each can merge on its own:

| PR | Branch | Changes (numbered as in Design) | State |
| --- | --- | --- | --- |
| [rexglue-sdk#62](https://github.com/himdo/rexglue-sdk/pull/62) | `fix/audio-worker-empty-wake` | 1, 2 | merged, 632971d |
| [rexglue-sdk#63](https://github.com/himdo/rexglue-sdk/pull/63) | `fix/xma-kick-double-decode` | 9 | merged, 521fe47 |
| [rexglue-sdk#64](https://github.com/himdo/rexglue-sdk/pull/64) | `feature/audio-timing-cvars` | 3, 4, 10 | merged, 8c6acc8 |
| [rexglue-sdk#65](https://github.com/himdo/rexglue-sdk/pull/65) | `feature/sdl-audio-frame-pipe` | 5, 6, 7 | merged, 22d2ca4 |
| [rexglue-sdk#66](https://github.com/himdo/rexglue-sdk/pull/66) | `feature/sdl-audio-underrun-fade` (rebased onto main) | 8 | merged, f9e548d |

`master` has pinned `thirdparty/rexglue-sdk` at e85f09f since #318 (779aa24), which includes #62–#65, and at bd4654f since #350 (e6f81a1), which also includes #66.

Files:

- `src/audio/audio_system.cpp`: changes 1–3, cvar `audio_worker_high_priority`.
- `src/kernel/xboxkrnl/xboxkrnl_audio.cpp`: change 4, cvar `audio_volume_mask_yield`.
- `include/rex/audio/sdl/frame_pipe.h` (new), `include/rex/audio/sdl/gap_ramp.h` (new), `include/rex/audio/sdl/sdl_audio_driver.h`, `src/audio/sdl/sdl_audio_driver.cpp`, `src/audio/sdl/sdl_audio_system.cpp`: changes 5–8.
- `src/audio/xma_context.cpp`: change 9. `src/audio/xma_decoder.cpp`: change 10, cvar `xma_kick_wakes_worker`.
- `tests/unit/audio/frame_pipe_test.cpp` (new) and `tests/unit/CMakeLists.txt`: Catch2 tests for the pipe and the ramp.

Game repo: these docs only. No manifest entries were added or renamed; the two game functions mentioned already have names.

## Verification

- Frame pipe and gap ramp tests: 9 test cases built with Apple clang on macOS and run, also under ThreadSanitizer and AddressSanitizer + UBSan. All passed; ThreadSanitizer reported nothing for the two-thread test (20,000 frames).
- Every changed SDK source passes `clang++ -fsyntax-only` for x86-64 (`-march=x86-64-v2`) with the SDK's include paths.
- The game was built with #62–#65 in #318 (Windows Release, SDK e85f09f). The audio changes themselves were **not tested in the game**.

## Not tested

Everything in the running game, on Windows and on Linux:

- A listening test on a crowded route (a busy town at midday, a fight with many enemies) with the defaults, then with `runtime.audio_volume_mask_yield=false`, `runtime.xma_kick_wakes_worker=false` and `runtime.audio_worker_high_priority=true`, one at a time.
- A dropout and latency measurement: count underruns (callbacks that found the pipe empty) per minute and the pipe depth, before and after. The removed statistics code is one way to get them; a perf counter is another.
- Both XMA music (streamed, long) and short SFX (combat, footsteps), stereo and 5.1 endpoints.
- Alt-tab, the pause menu, loading screens and a save load: no stuck or silent audio afterwards, no click storm when audio comes back.

## Follow-ups

- If the measurements favour the new behaviour, flip the defaults in the SDK, or set the cvars from the game.
- If `audio_maxqframes = 16` helps, expose it as a game setting (the four places in CLAUDE.md, plus `recomplauncher.json`).
