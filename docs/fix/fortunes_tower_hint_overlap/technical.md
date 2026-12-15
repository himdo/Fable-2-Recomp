# Fortune's Tower: two table hints drawn on top of each other: technical notes

**Status:** open PR #289 (branch `fix/fortunes-tower-hint-overlap`) · **Commits:** — · **Last checked against:** 3cd2ad3

Labels: **Verified** (read in the movie's code), **Reported** (seen by a tester, not reproduced
here), **Inference** (reasoned, not checked).

## Symptom

**Reported** (himdo, Linux, keyboard and mouse): in Fortune's Tower, after the first row of a hand
was dealt, the left stick's hint (W A / S D keycap, "Adjust Bet") stayed on screen and B's "Take
Offer" was drawn over it in the same place, so the two words ran into each other. The screenshot
shows 485 chips with a bet of 15, so it was the first hand after sitting down.

## Root cause

All of this is in the Fortune's Tower movie (`data/pubgames/wizardstower/game.swf`), read with
`tools/swf_as2_dump.py`. Nothing in it depends on the platform; **Inference:** Windows does the
same.

- **Verified:** the table hints are `_root[N + "button"]` (icon) and `_root[N + "ButtonText"]`
  (words) for N in A B Y LT RT LS. The left stick's pair (`LSbutton`, `LSButtonText`, words
  `txtChangeBet`) and B's pair sit in the same place: the game shows the left stick while you bet
  and B ("Take Offer", `txtTakeWin`, set by `SetPushOnAndCashOutButtons` through `SetButtonText`)
  while a hand is dealt.
- **Verified:** `WizardsTower.GameLoop` fades the left stick's pair out (`Fade.Out`, 0.5 s, no group)
  and sets `ShowLSButton = false` when the player deals; at the end of a hand it fades them back in
  (0.5 s). `PostGameViewInit` (the table opening) fades them in over **1 s**, and
  `RestoreAllButtons` (a dialog closing) over 0.5 s while `ShowLSButton` is set.
- **Verified:** a `Fade` (`__Packages.Fade`, pooled in `Fade.Preallocated`) takes the clip's
  `_alpha` on its first run (`StartAlpha`) and sets `_alpha = StartAlpha + PercentDone *
  (FinalAlpha - StartAlpha)` each tick until its own time is up. `CallbackManager.DoCallbacks`
  runs every unfinished action each tick, in the order they were added. Nothing stops an older
  fade on the same clip, so when a fade-in that lasts longer than a later fade-out is still
  running, the fade-out ends first and the fade-in then brings the clip back.
- **Verified:** `GameLoop` returns before ticking the actions (`Action.DefaultCallbackManager`)
  while a dialog is open (`overlayManager.AbsorbedInput()`, quick tips, standings), and later
  passes its own ticks, so a fade started just before a dialog is frozen part way and carries on
  after it.
- **Inference** (the order of the table opening and the first menu was not traced in game): the
  1 s fade-in from `PostGameViewInit` was still running, or frozen behind the first menu, when the
  player dealt. The deal's 0.5 s fade-out ended first, and the rest of the fade-in brought "Adjust
  Bet" back under "Take Offer". With the mouse, clicking straight through the first menu and Deal
  makes this easy.

## The fix

The recomp's frame-1 script (`src/gui/pubgame_swf.h`, `BuildCursorScript`), only when
`_global.WizardsTower` exists (Spinnerbox's `Fade` is different code; Keystone has none), wraps two
methods so that **the newest fade on a clip wins**:

- `Fade.prototype.Init` (`detail::BuildFadeInit`): after the original, numbers the fade in the order
  it was made (`Fade.recompSeq`, kept on the fade as `recompSeq`) and clears `recompRetired` (the
  pool reuses objects).
- `Fade.prototype.IncrementTime` (`detail::BuildFadeIncrementTime`; Action's method, which
  `Fade.Run` calls first each tick, looked up on `this`, so the wrap is seen even by fades whose
  `Run` delegate was made before the script ran):
  - a retired fade ends at once and leaves the clip as it is (`StartAlpha` and `FinalAlpha` set to
    the clip's `_alpha`, `PercentDone` 1). Run then drops it, which also ends any wait on it
    (`BlockOn`);
  - when a fade starts (the original says it runs this tick and `StartAlpha` is still null), every
    older fade on the same clip still in use (`InUse`) is retired.

Fades queued one after the other on a clip (SetButtonText's blocked fade-out, new words, fade-in,
all in one group) start one after the other, so they are never cut short; only fades that would
run on a clip at the same time are affected, and the last one asked for decides where the clip
ends up.

## Testing

- `tests/native/test_swf_patch.cpp` ("in Fortune's Tower the newest fade on a clip wins"): the
  script carries the guard and both wraps, and the movie still parses.
- The real movie, patched by a scratch driver that calls `AddCursorScript`, disassembled with
  `tools/swf_as2_dump.py`: both wraps land on `_global.Fade.prototype` behind the
  `WizardsTower` check, and the branches go where they should.
- **In game (2026-12-15, delta4o):** Windows 11, Release build of 2db55e1 (this branch with
  `master` at 3cd2ad3), Direct3D 12, with keyboard and mouse and with a controller. "Adjust Bet"
  no longer stays under "Take Offer", and nothing else looked wrong.
- **Not checked:** the Linux build, where the overlap was reported.
