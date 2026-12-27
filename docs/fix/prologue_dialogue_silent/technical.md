# Silent dialogue in the prologue: technical notes

**Status:** open PR #276 (not reproduced; opt-in option; needs SDK [himdo/rexglue-sdk#51](https://github.com/himdo/rexglue-sdk/pull/51)) · **Commits:** 99e90d3, d96d8f1 (research notes), dcf8751 · **Last checked against:** 0c0593a (SDK 22ef700 + 29bd67e from SDK #51)

Claims are labelled **Verified** (read in this repo, in the generated code, in the SDK or SDL source, or in local logs), **Reported** (a source says so, not checked here) or **Inference** (reasoned, not tested). SDK paths are relative to `thirdparty/rexglue-sdk/`. The first two revisions were researched on a Mac without game files. This one was done on Windows with the game files, the generated code and a Release build.

## Symptom

- **Reported (#263, gymonx11, 29 Nov 2026):** at the start of the game, Monty is talking to Belinda on a balcony, but the player can't hear them. Holding LT for the cinematic view of the balcony brings the voices back for a few seconds, then they go quiet again.
- **Reported (#263):** no OS, specs, audio device or log yet.

### Reproducing

Start a new game; the scene is a few minutes into the prologue, at the LT prompt (`Story_LookLittleSparrow`). Listen from the normal camera, then hold LT.

**Not reproduced** on the development machine (3 Dec 2026, Release build of this branch): the voices were heard from both cameras on a 7.1 headset and on 2-channel monitor speakers, with every in-game speaker setting (see "In game" under Verification). The suspected trigger is an output device that reports surround (5.1 or 7.1) but only plays front left and right to the ears; no such device was available.

## Summary

- **The game always mixes 5.1 itself** and hands the host one finished 6-channel frame at a time. It never asks what speakers there are, so the SDK can't make it mix for stereo.
- **On a device that reports more than 2 channels, the SDK sends the 5.1 mix unchanged,** and SDL copies it into the device layout. On a 7.1 device that leaves the centre and rear on their own channels and folds nothing into front left and right.
- **If the device only plays front left and right,** everything the game puts in the centre or rear is lost. That includes a conversation behind or beside the camera. When the LT shot turns the camera to face the balcony, the voices move to the front channels and come back (**Inference**: this matches the report, but it wasn't reproduced).
- **The bug didn't reproduce here** on either path: a 7.1 headset taking the 6-channel path, or monitor speakers taking the stereo fold. The headset folds the 7.1 channels into the ears itself even with its virtual surround off.
- **A host option, `[audio] output_channels`** (launcher: Audio → Output), can force the SDK's stereo fold, which keeps centre and rear, whatever the device reports. The default (`auto`) is unchanged. It's an opt-in for players whose device drops channels, **not a confirmed fix** for #263 until the reporter tries it.

## Root cause

### The game always mixes 5.1

- **Verified:** the game imports only these audio kernel calls: `XMACreateContext`, `XMAReleaseContext`, `XAudioRegisterRenderDriverClient`, `XAudioUnregisterRenderDriverClient`, `XAudioSubmitRenderDriverFrame`, `XAudioGetVoiceCategoryVolume` and `XAudioGetVoiceCategoryVolumeChangeMask` (import table in the generated `fable_2_init.cpp`).
  - It does **not** import `XAudioGetSpeakerConfig`, `XAudioSetSpeakerConfig` or `XAudioOverrideSpeakerConfig`.
  - None of its 15 `ExGetXConfigSetting` calls reads the audio-flags setting.
  - **This corrects the earlier version of this doc**, which assumed the game reads the speaker config the SDK reports (`0x00010001`, Dolby Digital) and so ruled in a "report stereo" fix. That fix can't work.
- **Verified:** the sound engine is Lionhead's own (LHAudio, from source-path strings in the image). There are no X3DAudio, XACT or other middleware strings. Its sound definitions have distance culling and a primary/secondary listener flag.
- **Verified:** `AudioRender_RegisterClient_82CD8100` registers the render client. `AudioRender_SubmitFrame_82CD82E8` mixes into a frame through the client's vtable and submits it. The frame is 256 samples × 6 channels, big-endian float, in the order FL FR FC LFE BL BR (`include/rex/audio/downmix.h:17`).
- **Verified:** `AudioRender_UpdateAndRun_82CDABC8` polls the voice-category volume change mask. The SDK always returns mask 0 (`src/kernel/xboxkrnl/xboxkrnl_audio.cpp:32-41`), so the game never reads a category volume and nothing on the host turns speech down.
- **Verified:** the in-game TV / HiFi / Surround option (`OptionsAudio_BuildSpeakerModePicker_828DA800` → `SoundManager_SetSpeakerMode_829F8B58`) doesn't change the channel layout.
  - In this build the setter only hashes the profile name and calls a no-op stub.
  - `data/audio/profiles.amp` gives each mode only a limiter threshold.

### What the host does with the six channels

- **Verified:** `SDLAudioDriver::InitializeDevice` (`src/audio/sdl/sdl_audio_driver.cpp`) opens a 6-channel F32 stream and asks for the device format.
  - **2 channels or fewer:** it reopens the stream as stereo and folds the mix itself: left = (FL + 0.707·FC + 0.707·BL) × 0.586, LFE dropped (`include/rex/audio/conversion.h`, `downmix.h:26-31`). Centre and rear survive.
  - **Any other count:** it submits all 6 channels and SDL converts them.
- **Verified (SDL 3, `thirdparty/sdl3`):**
  - WASAPI opens the endpoint at its mix format, so a 7.1 endpoint gives an 8-channel device (`src/audio/wasapi/SDL_wasapi.c:697-707`).
  - SDL's 5.1 → 7.1 converter (`SDL_Convert51To71`, `src/audio/SDL_audio_channel_converters.h:778-797`) copies FL FR FC LFE BL BR to the same slots and writes **silence** to the side pair. Nothing is folded into the front.
  - No hint or cvar changed this before the fix: `SDL_HINT_AUDIO_CHANNELS` only applies when the requested count is 0.
- **Verified (local logs, 108 runs on the development machine):**
  - 83 runs show `audio endpoint 'Speakers (Logitech PRO X Wireless Gaming Headset)': 8 ch, 48000 Hz, format 0x8120; submitting 6 ch`.
  - 25 runs on a TV or monitor over HDMI show `2 ch … submitting 2 ch`.
  - This headset reports 7.1, but **Verified by ear:** with G HUB's surround sound off it still plays the centre and rear. The voices were heard on the 6-channel path, so its driver or firmware folds the channels itself. It isn't a device that reproduces the bug.

### Explanations, re-ranked

| # | Explanation | Status |
| --- | --- | --- |
| 1 | **A surround-reporting output that only plays front L/R.** The conversation is behind or beside the camera, so it's in the rear channels; the LT shot faces it and moves it to the front | Still the best fit for the LT clue, and the host-side mechanism is verified. Not reproduced: no device here drops channels |
| 2 | **The game's own distance or listener handling.** The engine has distance culling and a subtitle cutoff of 25 m (`LuaDebug_SetSubtitleCutoffDistance_823A6DE0`, float at 0x83319314) | Less likely: the same scene played correctly here from both cameras, on 2 and 8 channels |
| 5 | **Something else in the reporter's setup** (OS, Proton or the Linux build, game version, audio enhancements) | Unknown until the reporter answers |
| 3 | **XMA decoding.** See below | Doesn't fit |
| 4 | **A recompilation bug in the 3D math** | Unlikely; would show in every scene |

### The XMA error in the logs

- **Verified:** 11 of the 108 local logs contain `XmaContext N: There are no bits to copy!` (153 lines). They come in bursts across about 7 contexts in the same millisecond, about 11 s apart, minutes into a session. They appear on both the 8-channel headset and the 2-channel TV.
- **Verified:** the error is logged in `XmaContext::Decode` (`src/audio/xma_context.cpp:632-636`) when the next frame's size reads as 0, i.e. the read offset is in the padding after the last frame.
  - The context then swaps to its other input buffer, which throws away the rest of the current one (usually padding).
  - It doesn't disable the context or zero the output.
- **Inference:** at most it drops the tail of one buffer. It can't cause a silence that depends on the camera, so it isn't this bug. It may be worth a separate look, next to the cut-off line endings reported on xenia-canary (game-compatibility #74).

## What changed

**SDK** ([himdo/rexglue-sdk#51](https://github.com/himdo/rexglue-sdk/pull/51), branch `fix/audio-output-channels`, commit 29bd67e):

- `src/audio/sdl/sdl_audio_driver.cpp`:
  - **New string cvar `audio_output_channels`:** `auto` (default, unchanged behaviour), `stereo` or `surround`. It's restricted to those values (`.allowed`) and needs a restart (`kRequiresRestart`).
    - `stereo` takes the stereo-fold path whatever the endpoint reports.
    - `surround` keeps 6 channels even on a stereo endpoint, which leaves the downmix to SDL.
  - The `audio endpoint` log line now ends with `(audio_output_channels=<mode>)`.

**App** (this branch):

- **New setting `[audio] output_channels`** (default `"auto"`) in `config/fable2_config.toml` and the embedded template in `src/core/fable2_config.cpp`.
  - `[audio]` is added to the known sections.
  - The value is read case-insensitively; an unknown value logs a warning and keeps `auto`.
  - It's stored in `Values::output_channels` (`src/core/fable2_config.h`).
- **`src/core/fable_2_app.h` (`OnPostSetup`):** seeds the SDK cvar with `SetFlagByName` unless it was set on the command line or in `fable_2.toml`, next to `gpu_sync_at_frame_start`.
  - The driver reads it when the guest registers its render client, which is later.
- **Launcher:** an Audio panel under Performance with an Output combo box (`launcher/Fable2.Launcher/MainWindow.xaml`, `MainWindow.xaml.cs`), backed by `Fable2ConfigValues.OutputChannels` and `NormalizeOutputChannels` in `Fable2ConfigFile.cs`.
  - The strings are six new `Launcher_*` keys in `locales.txt` (`en` only).
- **Tests and scenario:**
  - The launcher roundtrip and fallback checks cover `output_channels` (`tests/Fable2.Launcher.ConfigTests/Program.cs`).
  - New scenario `tools/scenarios/audio.txt` fails when the build's SDK lacks the cvar. It's listed in `tests/README.md` and `tests/tools/test_run_scenario.py`.

**Functions named in `fable_2_manifest.toml`:**

| Address | Name | Was | Evidence |
| --- | --- | --- | --- |
| 0x82CD8100 | `AudioRender_RegisterClient_82CD8100` | `sub_82CD8100` | Verified |
| 0x82CD82E8 | `AudioRender_SubmitFrame_82CD82E8` | `ProcessAndProcessAndProcess913_82CD82E8` | Verified |
| 0x82CDABC8 | `AudioRender_UpdateAndRun_82CDABC8` | `ProcessAndProcessAndProcess909_82CDABC8` | Verified (sub-mix pass purpose Inference) |
| 0x829F8B58 | `SoundManager_SetSpeakerMode_829F8B58` | `sub_829F8B58` | Verified |
| 0x828DA800 | `OptionsAudio_BuildSpeakerModePicker_828DA800` | `sub_828DA800` | Verified (text id names Inference) |
| 0x823A6DE0 | `LuaDebug_SetSubtitleCutoffDistance_823A6DE0` | `sub_823A6DE0` | Store Verified; Lua name from the image, not re-checked |

## Verification

| Suite | Before | After |
| --- | --- | --- |
| `python tools/generate_game_versions.py --check` | up to date | up to date |
| `python tools/check_manifest_names.py --base origin/master` | OK, 0 new | OK, 6 new or renamed |
| `python tools/check_manifest_collisions.py …` | — | OK |
| `python -m pytest` | 653 passed, 1 skipped, 15 xfailed | 659 passed, 1 skipped, 15 xfailed (+6: the `audio.txt` scenario checks) |
| Launcher tests | all passed | all passed, with the new `output_channels` checks |
| `tests\run_native_tests.cmd` | 16 of 16 binaries passed | 16 of 16 binaries passed |
| `build.cmd -release fable_2` | — | builds; no new warnings |

**In game** (3 Dec 2026, Windows 11, Release build of this branch, new game, the balcony conversation at the LT prompt):

| Run | Output device | `output_channels` | Log `audio endpoint` | In-game speaker setting | Voices |
| --- | --- | --- | --- | --- | --- |
| 1 | Logitech PRO X Wireless, G HUB surround sound off | `auto` | 8 ch, submitting 6 ch | 5.1 Surround | Heard from the normal camera and with LT |
| 2 | Same | `stereo` | 8 ch, submitting 2 ch | TV, HiFi and 5.1 Surround | Heard; nothing else missing |
| 3 | LG monitor speakers over HDMI (spatial sound off) | `auto` | 2 ch, submitting 2 ch | 5.1 Surround and TV | Heard from the normal camera and with LT |

- None of the runs logged an XMA error.
- The in-game speaker setting made no audible difference, which matches `SoundManager_SetSpeakerMode_829F8B58` only changing a limiter.
- **Conclusion:** the stereo option works, and on its own path it loses nothing. Neither path reproduces #263 on this machine. The cause depends on something in the reporter's setup that wasn't available here.

## Not tested

- #263 itself: not reproduced, and the reporter's device, OS and log are still unknown. No device that really drops the centre and rear channels was available, so it's untested whether `stereo` fixes that case. It should, from the code.
- The Linux build and Proton: the cvar is in the platform-independent SDL driver, but no Linux build was made.
- `surround` on a stereo device (SDL's own 5.1 → stereo converter) was not listened to.
- The Lua name of `LuaDebug_SetSubtitleCutoffDistance_823A6DE0` wasn't re-read from the image (`pycryptodome` isn't installed).

## Follow-ups

- Ask the reporter on #263 for their log's `audio endpoint` line, their output device and how it's connected, their OS (Windows, Proton or the Linux build), and whether Output = Stereo helps once it's released.
- If the setting confirms the cause, consider whether `auto` should fold to stereo on endpoints Windows reports as headphones or headsets. SDL doesn't expose the endpoint form factor today.
- The XMA "no bits to copy" bursts (above).
- The SDK fork's `main` is 13 commits ahead of the pinned 22ef700, with no audio changes. Bumping the submodule to the merged fix brings those in too.

## Sources

1. [Issue #263 · himdo/Fable-2-Recomp](https://github.com/himdo/Fable-2-Recomp/issues/263)
2. [xenia-canary `src/xenia/kernel/xconfig.h` and `xconfig.cc`](https://github.com/xenia-canary/xenia-canary/tree/canary_experimental/src/xenia/kernel) (audio flag names)
3. [xenia-canary `src/xenia/apu/sdl/sdl_audio_driver.cc`](https://github.com/xenia-canary/xenia-canary/blob/canary_experimental/src/xenia/apu/sdl/sdl_audio_driver.cc)
4. [xenia-canary game-compatibility #74: Fable 2](https://github.com/xenia-canary/game-compatibility/issues/74)
5. [xenia game-compatibility #205: Fable 2](https://github.com/xenia-project/game-compatibility/issues/205)
