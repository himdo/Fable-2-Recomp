# Audio mixer latency: overview

**Status:** open rexglue-sdk PRs [#62](https://github.com/himdo/rexglue-sdk/pull/62), [#63](https://github.com/himdo/rexglue-sdk/pull/63), [#64](https://github.com/himdo/rexglue-sdk/pull/64), [#65](https://github.com/himdo/rexglue-sdk/pull/65) and [#66](https://github.com/himdo/rexglue-sdk/pull/66) (#66 stacked on #65), not built; the game-side submodule bump follows their merge · **Commits:** SDK 9fa8325, dd251b7, a3a6d84, a5de8ee, 3292723 · **Last checked against:** 86c7d0b (SDK main dadba2b)

Based on NSA88's work in PR [#301](https://github.com/himdo/Fable-2-Recomp/pull/301).

## What it does

Sound can cut out for a moment when the computer is busy, and the gaps can click. This change fixes a few places where the audio code waited longer than it needed to or lost track of audio it had already played, and smooths over a gap when one does happen so it doesn't click.

## What's different now

- After a short pause in the audio, sound comes back right away instead of up to half a second later.
- A rare error could make the game's audio stop for good. That can no longer happen.
- When the audio briefly runs dry, it fades out and back in over a millisecond instead of clicking.
- Three advanced switches let testers try further timing changes; they are off (or, for one, unchanged) until they have been measured.

## What players need to do

Nothing. None of this is in a release yet: it needs an SDK update, a build and a listening test on Windows and Linux first.

## Known issues

Not built or played yet.
