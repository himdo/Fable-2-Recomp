# Silent dialogue in the prologue: technical notes

**Status:** no commit yet (research only) · **Commits:** none · **Last checked against:** 57dfcbf (SDK 22ef700)

Claims are labelled **Verified** (checked in this repo, in the SDK at the pinned commit, or in the named upstream source), **Reported** (a source says so, not checked here) or **Inference** (reasoned, not tested). Issue #263 and its comments were read through the GitHub API on 2 Dec 2026. The code was read on a Mac without game files, so nothing was built, run or reproduced. SDK paths are relative to `thirdparty/rexglue-sdk/`.

## Symptom

- **Reported (#263, gymonx11, 29 Nov 2026):** at the start of the game, Monty is talking to Belinda on a balcony, but the player can't hear them. The game offers LT for a cinematic view of the woman on the balcony. Holding it brings the voices back for a few seconds. Then they go completely quiet again, although the two are still talking.
- **Reported (#263, delta4o, 2 Dec 2026):** asked for the OS and PC specs. No reply yet.
- **Verified:** one reporter, no labels on the issue, and no platform, version, audio device or log given. The earlier version of this doc asked about Linux and Proton; the issue itself doesn't mention either.

### Reproducing

Start a new game. The scene is in the prologue, a few minutes in, so no save is needed. Listen from the normal camera where the LT prompt appears, then hold LT, then walk closer to the balcony, then turn the camera so the balcony is behind you.

## Summary

- **The host never sees individual voices.** The game mixes all of its sound itself and hands the SDK one finished 5.1 frame at a time. So a host-side bug can only silence dialogue by losing a whole channel, or by breaking the decoding of the voice's compressed audio (XMA).
- **The SDK tells the game it's on a Dolby Digital 5.1 console**, so the game spreads its 3D sound over all six channels, including the two rear ones.
- **On a stereo output, the SDK folds all six channels into left and right**, centre and rear included. Nothing is dropped there.
- **On an output that reports more than two channels**, the SDK passes all six channels through. If that output is really stereo headphones or TV speakers that don't reproduce the extra channels, everything the game puts in the rear (or centre) is lost.
- **The LT clue fits two explanations best:** the game's own distance or direction handling (with the camera as the listener), or a multichannel output that drops the rear channels. The tests below tell them apart.

## Root cause

### How guest audio reaches the speakers

- **Verified:** the game registers render clients through the kernel exports `XAudioRegisterRenderDriverClient` and `XAudioSubmitRenderDriverFrame` (`src/kernel/xboxkrnl/xboxkrnl_audio.cpp:54-106`). Each submitted frame is already mixed: 256 samples × 6 channels, big-endian float, channel order FL FR FC LFE BL BR (`include/rex/audio/downmix.h:17-19`, `src/audio/sdl/sdl_audio_driver.cpp:131-164`).
- **Verified:** the mixing itself (XAudio and any 3D positioning, like X3DAudio) is code inside the game executable, so it's recompiled guest code, not SDK code. The SDK exports no XAudio2 or X3DAudio functions. Its audio exports are the render-driver kernel calls above plus `XAudioGetSpeakerConfig`, `XAudioGetVoiceCategoryVolume*` and `XAudioEnableDucker`; the rest, including `XAudioSetSpeakerConfig`, `XAudioOverrideSpeakerConfig` and the ducker and digital-bypass calls, are stubs (`xboxkrnl_audio.cpp:110-150`).
- **Verified:** the only host back end is SDL3 (`src/audio/sdl/`), with a silent fallback when no device opens (`sdl_audio_driver.cpp:39-56`, [runtime_fixes](../runtime_fixes/technical.md)). Windows uses SDL's WASAPI back end. The Linux build and Proton both end up in PulseAudio or PipeWire (**Inference** for Proton: Wine's audio layer forwards to them).
- **Verified:** the compressed audio the game streams (XMA) is decoded by the SDK with FFmpeg (`src/audio/xma_context.cpp`, `src/audio/xma_decoder.cpp`). Decode failures are logged as errors (`XmaContext N: Error sending packet for decoding`, `Error during decoding`, `Invalid packet index`, at `xma_context.cpp:511`, `:522`, `:573`).

### What the game is told about the speakers

- **Verified:** `XAudioGetSpeakerConfig` always returns `0x00010001` (`xboxkrnl_audio.cpp:27-30`), and the XConfig audio flags return the same value (`src/kernel/xboxkrnl/xboxkrnl_xconfig.cpp:70-73`).
- **Verified (xenia-canary `src/xenia/kernel/xconfig.h`, fetched 2 Dec 2026):** in that encoding, `0x00010000` is Dolby Digital and `0x00000001` is Dolby Pro Logic. Canary's default (`xconfig.cc:97`) is the same pair. So the game believes it has digital 5.1 output, and mixes for it.
- **Verified:** `XAudioGetVoiceCategoryVolume` always reports 1.0 and the change mask always 0 (`xboxkrnl_audio.cpp:32-48`), so the SDK never turns a category such as speech down.

### What the output stage does with the six channels

- **Verified:** when the default output reports 2 channels or fewer, the SDK opens a stereo stream (`sdl_audio_driver.cpp:95-113`) and folds 5.1 into stereo: left = (FL + 0.707·FC + 0.707·BL) × 0.586, right likewise. LFE is dropped (`include/rex/audio/conversion.h:71-111` and `:126-144`, defaults in `downmix.h:26-31`). Centre and rear survive at −3 dB; the whole mix is about −4.6 dB.
- **Verified:** when the output reports more than 2 channels, the SDK submits all 6 channels unchanged (`SurroundMix` is unity by default, `downmix.h:44-48`) and SDL converts them to the device's layout (`sdl_audio_driver.cpp:71-76`, `:236-238`). xenia-canary's SDL driver makes the same choice.
- **Verified:** the endpoint is logged at INFO, which is the default level (`src/core/logging.cpp:39`): `audio endpoint '<name>': <N> ch, <rate> Hz, format 0x…; submitting <2 or 6> ch` (`sdl_audio_driver.cpp:119-121`). Every player's log therefore shows which path they're on.
- **Verified:** when no frame is queued, the callback writes silence for the whole mix (`sdl_audio_driver.cpp:214-224`). An underrun silences everything at once, not only voices, so it doesn't fit this report.
- **Verified:** fable_2 sets no audio cvar and never calls `SetStereoFold`, `SetSurroundMix` or `SetOutputGain`. A `git grep` of `src/`, `config/` and the launcher finds no audio settings. The SDK's audio cvars are `audio_mute`, `audio_maxqframes` (default 8, range 4–64) and `ffmpeg_verbose` (`sdl_audio_driver.cpp:27`, `src/audio/audio_system.cpp:27-29`, `src/audio/xma_decoder.cpp:29`). The back end can only be changed with SDL's own `SDL_AUDIO_DRIVER` environment variable, which `tools/StartWithoutAudio.cmd` uses to force the silent fallback.

### Explanations, and what each predicts

| # | Explanation | Fits the LT clue because | Predicts | Rank |
|---|---|---|---|---|
| 1 | **The game's own attenuation, with the camera as listener.** The conversation is a 3D sound source on the balcony; from the normal camera it's too far or off-axis, and the LT camera moves the listener close (**Inference**) | The cinematic shot lasts a few seconds, then the camera returns | Voices get louder as you walk under the balcony; turning the camera barely matters; same on every PC and output; possibly the original game's behaviour too | Most likely |
| 2 | **A multichannel output that drops rear (and maybe centre) channels.** The endpoint reports 5.1 or 7.1 (an HDMI TV or monitor, a "7.1" USB headset with its virtualisation off, Windows speakers set to 5.1/7.1, or a PipeWire surround profile on stereo hardware), but only front left and right reach the ears (**Inference**) | The LT camera faces the balcony, which puts the voices in the front channels. The normal camera has them behind or beside, in the rear channels | Voices come back whenever the balcony is in front of the camera, without LT; other sounds behind you are missing everywhere in the game; the log shows `N ch` above 2 and `submitting 6 ch`; switching the output to stereo fixes it | Second |
| 3 | **Voice streaming or XMA decoding.** The speech stream stalls or a packet fails to decode (**Inference**) | Only if the LT shot happens to restart the line | Silence regardless of distance and facing; other dialogue elsewhere cuts out too; `XmaContext` errors in the log | Less likely |
| 4 | **A recompilation bug in the game's 3D math or listener update** (for example a vector instruction translated wrongly, or a listener that only updates in cinematic cameras) (**Inference**) | Any camera-dependent bug would | Wrong positioning for every 3D sound, in every scene; many reports would be expected, and there is one | Least likely |

- **Reported (xenia-canary game-compatibility #74):** in Fable II on canary, "minor audio issues including sentences cutting off" (2021), and on a 2025 build "the dialog cutting off the ends of character's lines. Not all lines but some." That's a different symptom (endings cut, not a whole conversation silent), but worth checking alongside explanation 3.
- **Reported (xenia game-compatibility #205, 2021 comment):** older Fable II audio problems were said to be fixed in canary. No match for this symptom was found in either tracker.

## Proposed fixes (ranked by value for effort)

1. **Ask the reporter for the log and two quick tests** (no code). The `audio endpoint` line, any `XmaContext` errors, their output device, and two tests: walk under the balcony from the normal camera, and turn the camera to face the balcony without LT. That alone separates explanations 1, 2 and 3.
2. **If it's explanation 2: an SDK cvar to force the stereo fold** (small, low risk, SDK fork). For example `audio_force_stereo`, making `InitializeDevice` take the 2-channel path whatever the device reports (`sdl_audio_driver.cpp:97`). The fold already keeps centre and rear. It could be exposed in `[audio]` or the launcher later, following the four-place setting rule in `CLAUDE.md`. A wider variant would report stereo through `XAudioGetSpeakerConfig` so the game pans for stereo itself. That changes the game's own mix for everyone, so it should only be an option.
3. **If it's explanation 1: compare with the original game first.** If the console behaves the same, it isn't a bug, and the answer is subtitles. If it differs, find the guest's listener and emitter update with generated code (the callers of the conversation's speech trigger and of the 3D positioning) and name them before any hook.
4. **If it's explanation 3:** read the `XmaContext` errors, compare the SDK's decoder with xenia-canary's current XMA code, and check whether the cut-off line endings reported on canary also happen here.
5. **Explanation 4** only becomes worth chasing if other scenes show wrong 3D positioning.

## Names needed

None for fixes 1, 2 and 4; they're SDK or no-code work. Fix 3 would need the guest's listener update, emitter positioning and conversation speech trigger named in `fable_2_manifest.toml`. Their addresses can't be found without generated code; a starting point is grepping the generated code for calls to `__imp__XAudioGetSpeakerConfig` and the game's speech functions.

## What changed

Nothing yet. This revision (2 Dec 2026) replaced the hypotheses with what the SDK audio path actually does.

## Corrections to the first version of this doc

- It said no code had been read. The whole host audio path has now been read; see "Root cause".
- It listed "platform differences (sample rate, Windows vs Linux/Proton)" without a mechanism. The concrete platform-dependent mechanism is the output channel count (explanation 2). Sample rate is handled by SDL's stream conversion and isn't a likely cause.
- "Voice priority" (the game's voice limit) is guest-side behaviour that would exist on a console too, so it now sits under explanation 1 or 3, not as a host issue.

## Verification

How to test, on Windows (and the Linux build or Proton, if the reporter uses them):

1. Note the `audio endpoint` line in the log. Start a new game with a plain stereo output (2 channels in the log).
2. At the LT prompt, listen from the normal camera. Then walk under the balcony. Then turn the camera to face the balcony. Then hold LT. Note in which of these the voices are heard.
3. Repeat with the output set to 5.1 or 7.1 (Windows: Sound settings, speaker configuration; Linux: a surround profile in PipeWire or PulseAudio) while listening on stereo headphones. If the voices now disappear when the balcony is behind the camera, and come back when facing it, explanation 2 is confirmed.
4. Search the log for `XmaContext` errors. Rerun with `--log_level=debug` if needed.
5. Compare with how the scene plays on the original console (the conversation should be heard from the same spot), without sharing any game footage or audio in the repo.

A fix is done when the conversation is heard all the way through from the normal camera at the prompt spot, with ambient sound unchanged.

## Not tested

- Not reproduced. No build was run, and no game files were available.
- Explanations 1 and 4 can't be checked without generated code or a run.
- The decoding of `0x00010001` comes from xenia-canary's constant names, not from an XDK header.
- Proton's audio path was not read; its route to PulseAudio or PipeWire is inferred.

## Missing info to request

- The `audio endpoint` line from the log, and any `XmaContext` lines.
- Output device: headphones or speakers, connected how (USB, analogue, HDMI or DisplayPort to a TV or monitor), and the speaker configuration set in the OS.
- OS, and whether the game runs on Windows, through Proton, or as the native Linux build. Game version.
- Whether the voices come back when walking under the balcony, or when facing it without LT.
- Whether other sounds seem missing when they're behind you, or other dialogue cuts out elsewhere.

## Sources

1. [Issue #263 · himdo/Fable-2-Recomp](https://github.com/himdo/Fable-2-Recomp/issues/263)
2. [xenia-canary `src/xenia/kernel/xconfig.h` and `xconfig.cc`](https://github.com/xenia-canary/xenia-canary/tree/canary_experimental/src/xenia/kernel) (audio flag names and defaults)
3. [xenia-canary `src/xenia/apu/sdl/sdl_audio_driver.cc`](https://github.com/xenia-canary/xenia-canary/blob/canary_experimental/src/xenia/apu/sdl/sdl_audio_driver.cc)
4. [xenia-canary game-compatibility #74: Fable 2](https://github.com/xenia-canary/game-compatibility/issues/74)
5. [xenia game-compatibility #205: Fable 2](https://github.com/xenia-project/game-compatibility/issues/205)
