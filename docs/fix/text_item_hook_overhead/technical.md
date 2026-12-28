# Wasted work in the UI text hooks: technical notes

**Status:** merged · **Commits:** 47645a4 (#309) · **Last checked against:** c9b4832

Labels: **Verified** (read in the code), **Reported** (seen by someone, not reproduced here),
**Inference** (reasoned, not checked).

Ported from NSA88's [PR #301](https://github.com/himdo/Fable-2-Recomp/pull/301) (its changes to
`fable2_text_append.h` and `fable2_text_probe.h`), with the same fix applied to the DEADBEEF switch,
which runs in the same hook.

## Symptom

No visible symptom. The hooks on the game's UI text functions ran for every text element or text
item drawn, and did work that nothing used, or read environment variables every time.

## Root cause

- **Verified:** `UITextElement_Draw` (`src/diagnostics/fable2_text_append.h`) pushed every drawn
  element onto `recent_draws()`, and every 4,096 entries it shifted 2,048 of them down. It also
  wrote `last_drawn_el()`/`last_drawn_ctx()` and called `is_clone()`. Nothing reads
  `recent_draws()` (`was_recently_drawn()` has no callers), and the anchors are only read by
  `append_segment()`, which has no callers: the element-clone append was replaced by shifting
  glyphs in `UIFont_EmitGlyphQuad`, as the comment in `UIText_RenderSegment` says.
- **Verified:** `fable2::textprobe::enabled()` (`src/diagnostics/fable2_text_probe.h`) and
  `fable2::deadbeef::enabled()` (`src/diagnostics/fable2_deadbeef.h`) called `getenv_s` (Windows)
  or `getenv` on every call. `UITextItem_Dispatch` calls both for every UI text item, and
  `UITextContainer_ProcessChildren` read `steady_clock::now()` each time even with the probe off.
  Nothing in the code sets `FABLE2_TEXT_PROBE` or `FABLE2_DEADBEEF` at runtime (**Verified**:
  no `setenv`/`_putenv`/`SetEnvironmentVariable` for them).
- **Inference:** on Windows `getenv_s` takes the C runtime's environment lock, so every UI text
  thread waited on the same lock for each item.
- **Inference:** `recent_draws()` is a plain `std::vector` pushed from a hook. If text is drawn on
  more than one thread, that was a data race too. Removing it removes the question.

## What changed

- `src/diagnostics/fable2_text_append.h`: `UITextElement_Draw` no longer tracks drawn elements;
  `recent_draws()` and `was_recently_drawn()` are gone. `last_drawn_el()`/`last_drawn_ctx()` and
  `append_segment()` stay with the disabled clone path, with a comment saying nothing sets them now.
- `src/diagnostics/fable2_text_probe.h`: `enabled()` reads the variable once (a `static const`, like
  `fable2_glyph_probe.h`). `UITextContainer_ProcessChildren` reads the clock only when the probe
  is on.
- `src/diagnostics/fable2_deadbeef.h`: `enabled()` reads the variable once, the same way.

No game functions were named: the functions this touches (`UITextElement_Draw`,
`UITextContainer_ProcessChildren`, `UITextItem_Dispatch`, `UIText_RenderSegment`,
`UIFont_EmitGlyphQuad`) already have names in the manifest.

Behaviour change: the probe and DEADBEEF switches are now read once at startup. Setting either
variable while the game is running no longer turns it on or off. Nothing did that.

## Verification

| Check | Before | After |
| --- | --- | --- |
| `python tools/generate_game_versions.py --check` | up to date | up to date |
| `python tools/check_manifest_names.py --base origin/master` | OK, 0 new or renamed | OK, 0 new or renamed |
| `python -m pytest -q` | 747 passed, 4 skipped, 15 xfailed | 747 passed, 4 skipped, 15 xfailed |
| Launcher tests | pass | pass |

No test was added: the change removes dead work and caches two switches, and a source-level test
for "is this cached" would mostly test its own parser.

## Not tested

Merged on 2026-12-23 as 47645a4 (#309). This list is what the PR itself didn't test; add any in-game check made since.

- No build: made on a Mac, without the game files or `generated/`.
- Not run in the game. Needed on Windows: text in menus and the HUD still draws, and
  `FABLE2_TEXT_PROBE=1` and `FABLE2_DEADBEEF=1` still work when set before starting the game.
- No timing measurement of the saving.

## Follow-ups

- `fable2::modmenu::enabled()`/`logging()` (`src/diagnostics/fable2_modmenu.h`) and the trace-window
  `enabled()` in `src/diagnostics/fps_meter.h` also read the environment on every call. They are not
  on the text-item hooks, so they were left alone here.
- `append_segment()`, `is_clone()` and the clone table are dead code. Removing the clone path is a
  separate clean-up.
