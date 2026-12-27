# Silent dialogue in the prologue: overview

**Status:** open PR #276 (not reproduced; opt-in option; needs SDK [himdo/rexglue-sdk#51](https://github.com/himdo/rexglue-sdk/pull/51)) · **Commits:** 99e90d3, d96d8f1 (research notes), dcf8751 · **Last checked against:** 0c0593a (SDK 22ef700 + 29bd67e from SDK #51)

## What players saw

At the start of the game, Monty talks to Belinda on a balcony, but you hear nothing. Holding LT to look at the balcony brings the voices back for a few seconds, then they go quiet again.

**How much it hurts:** annoying. You miss story dialogue at the very start of the game, and other sounds behind the camera may be missing all game.

## What caused it

Not known yet. We couldn't make it happen: the voices were heard from both cameras on a 7.1 gaming headset and on monitor speakers, with every in-game speaker setting.

The best guess is the sound device. The game always mixes surround sound (5.1), with sounds behind the camera in the rear speakers. Some devices tell Windows they have surround speakers but only play the front left and right into your ears. On those, the recomp passed the surround mix straight through, so anything behind the camera would be lost. Looking at the balcony with LT puts the voices in front of you for a moment, which would explain why they came back.

On a plain stereo device the recomp already mixes everything into left and right, so nothing is lost there.

## What's different now

There is a new **Audio output** setting:

- **Auto**, the default, works as before.
- **Stereo** always mixes the sound down to left and right, keeping the centre and rear sounds.
- **Surround** always sends 5.1.

Stereo was tested and loses nothing. It hasn't been confirmed to fix this report, because we couldn't reproduce it.

## What players need to do

- If voices or sounds behind the camera go missing, open the launcher, find **Audio** under Performance, and set **Output** to **Stereo**. Or set `output_channels = "stereo"` under `[audio]` in `fable2_config.toml`. Then restart the game.
- If you have a real surround speaker system, leave it on Auto.
- **Please say whether Stereo helps** on issue #263. Also say:
  - what you listen on (headphones or speakers) and how it's connected;
  - whether you play on Windows, through Proton or with the Linux version;
  - whether the voices come back when you walk under the balcony;
  - and attach the **logs** folder from the game folder. Its "audio endpoint" line shows how your sound output was set up.
