# Silent dialogue in the prologue: overview

**Status:** no commit yet (research only) · **Commits:** none · **Last checked against:** 57dfcbf (SDK 22ef700)

## What players saw

At the start of the game, Monty talks to Belinda on a balcony, but you hear nothing. Holding LT to look at the balcony brings the voices back for a few seconds, then they go quiet again.

**How much it hurts:** annoying. You miss story dialogue at the very start of the game.

## What caused it

Not known yet. One player has reported it so far. There are two likely explanations, and a couple of quick tests can tell them apart.

- **The game decides how loud the voices are from where the camera is.** The conversation comes from the balcony, so from the normal camera it may simply be too far away. LT moves the camera close for a few seconds, which would explain why the voices come back for exactly that long. If this is it, the original game may behave the same way.
- **Your sound output drops some channels.** The recomp tells the game it's playing on a 5.1 surround system. If your PC reports a surround output (for example a TV or monitor connected by HDMI, a "7.1" gaming headset, or Windows set to 5.1 or 7.1 speakers) but you only hear the front left and right, sounds that come from behind the camera are lost. With LT the camera faces the balcony, so the voices come from the front for a while. On a normal stereo output, the recomp mixes everything into left and right, so nothing should be lost.

A problem decoding the game's speech files is a less likely third cause.

## What's different now

Nothing yet. The way the recomp passes sound to your PC has been checked, and a possible small fix has been found for the second explanation: an option to always mix down to stereo. It hasn't been made, and it only helps if that turns out to be the cause.

## What players need to do

- **Things to try** (not yet tested):
  - turn on subtitles to follow the conversation;
  - walk closer to the balcony, or turn the camera to face it without holding LT;
  - if you use a TV, monitor speakers or a surround headset, set your sound output to stereo (on Windows: Sound settings, then your output device's speaker setup) and try again.
- **If you see this too, please say:**
  - whether the voices come back when you walk under the balcony, or when you face it without LT;
  - what you listen on (headphones or speakers) and how it's connected (USB, a headphone jack, HDMI to a TV or monitor), and whether it's set to stereo or surround;
  - whether other sounds seem to go missing when they're behind you;
  - your operating system, whether you play on Windows, through Proton or with the Linux version, and which version of the game;
  - and attach the **logs** folder from the game folder. Its "audio endpoint" line shows how your sound output was set up.
