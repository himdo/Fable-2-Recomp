# Silent dialogue in the prologue: technical notes

**Status:** no commit yet (research only) · **Commits:** none · **Last checked against:** 57dfcbf

Claims are labelled **Verified** (checked in this repo), **Reported** (a source says so, not checked here) or **Inference** (reasoned, not tested). Source: issue #263, as summarised on 2 Dec 2026. The issue wasn't re-read from this machine (`gh` wasn't signed in).

**Blocked on the reporter:** delta4o asked for the OS and PC specs, with no reply yet.

## Symptom

- **Reported (#263, gymonx11):** at the start of the game, Monty talks to Belinda on a balcony, but no audio plays.
- **Reported:** pressing LT (the cinematic view of the woman on the balcony) brings the audio back for a few seconds. Then it goes silent again, although they keep talking.

### Reproducing

Start a new game. The scene is in the prologue, a few minutes in, so no save is needed. Listen with the normal camera, then hold LT.

## Root cause

Unknown. Hypotheses, all **Inference**:

- Because the cinematic camera brings the sound back for a moment, the cause is probably tied to where the listener is. Candidates:
  1. 3D distance attenuation that makes the voices too quiet from the normal camera.
  2. Voice emitters culled by distance.
  3. The listener position not updating outside the cinematic camera, or updating from the wrong object.
- Or voice priority: the game's limit on simultaneous voices gives the slot to ambient sound.
- Platform differences (audio device, sample rate, Windows vs Linux/Proton) can't be ruled out until the reporter answers.

## Proposed fixes

1. Reproduce from a new game on Windows. If it doesn't reproduce, the reporter's setup matters, and the missing info below becomes the next step.
2. Check other distant or raised NPC dialogue (people talking on balconies, across a street).
3. Find where the game sets the listener position and how the cinematic camera changes it. Name those functions with `/name-functions`.
4. If it's attenuation or culling, compare the distances against the original console behaviour before changing anything.

## What changed

Nothing yet.

## Verification

How to test a fix: play the balcony scene from a new game with the normal camera and with LT held, and check the dialogue is heard all the way through in both. Check that other ambient sound in the scene is unchanged.

## Not tested

- Not reproduced. No code was read for this bug.

## Missing info to request

- OS and whether the game runs natively or through Proton.
- CPU, GPU and RAM.
- Audio output: device, speakers or headphones, stereo or surround, sample rate.
- Game version or commit, and whether it happens elsewhere.
