# Tiny photo mode text on discs without English: technical notes

**Status:** open PR #368 · **Commits:** 01955af (#368) · **Last checked against:** 7a07bdb

## Symptom

On GOTY Italy photo mode, the difficulty cards and the benchmark's text use ImGui's own font, and the log says `[photo-mode] menu font gui_large.bft not loaded (not found)`.

## Root cause

**Verified:** the app tried `data/language/{en-uk,en-us,en}/fonts/` only. That disc has `data/language/it-it` alone.

## What changed

`gamefont::LanguageFolders` (`src/core/photo_mode_font.h`) lists the three English folders first, then every other folder of `data/language` by name. **Inference:** the font files of the languages have the same layout; only `it-it` was tried. On a disc without English and with a language like Japanese, whose font could be laid out differently, the text could look wrong.

## Verification

- `tests/native/test_photo_mode_font.cpp` (new): a disc with one language, English before the others, and no game data. It passes on Windows 11. The function is new, so the test can't run on the old code.
- In the game (Linux, Vulkan, GOTY Italy): photo mode shows the game's font. The cards do too, seen on an earlier build.
- In the game on Windows 11 (GOTY Italy, Direct3D 12 and Vulkan), the log says `menu fonts: 3 of 3 loaded`, with the old code `0 of 3`. Photo mode, the difficulty cards and the benchmark's list show the game's font there, in a build that also had the sharp menu fonts of #373.

## Not tested

A disc with several languages and no English.
