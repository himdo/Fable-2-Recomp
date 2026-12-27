# Audio mixer latency: overview

**Status:** rexglue-sdk [#62](https://github.com/himdo/rexglue-sdk/pull/62)–[#65](https://github.com/himdo/rexglue-sdk/pull/65) merged, [#66](https://github.com/himdo/rexglue-sdk/pull/66) open; #62–#65 are in `master` since #318 moved the submodule to e85f09f, not tested in game · **Commits:** SDK 632971d (#62), 521fe47 (#63), 8c6acc8 (#64), 22d2ca4 (#65), pin in 779aa24 (#318) · **Last checked against:** 779aa24 (SDK main e85f09f)

Based on NSA88's work in PR [#301](https://github.com/himdo/Fable-2-Recomp/pull/301).

## What it does

Sound can cut out for a moment when the computer is busy, and the gaps can click. This change fixes a few places where the audio code waited longer than it needed to or lost track of audio it had already played, and smooths over a gap when one does happen so it doesn't click.

## What's different now

- After a short pause in the audio, sound comes back right away instead of up to half a second later.
- A rare error could make the game's audio stop for good. That can no longer happen.
- Not in yet (rexglue-sdk#66): when the audio briefly runs dry, it fades out and back in over a millisecond instead of clicking.
- Three advanced switches let testers try further timing changes; they are off (or, for one, unchanged) until they have been measured.

## What players need to do

Nothing. None of this is in a release yet: it needs a listening test on Windows and Linux first.

## Known issues

Not tested in the game yet.
