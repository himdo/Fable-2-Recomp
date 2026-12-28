# Protect hand-tuned overrides and reject ambiguous recomp patches

**Status** · Prepared for review against 9233b84.

## Implementation

Read the first line with `utf-8-sig` and mark the existing stick override as hand-tuned. Remove the obsolete `RightStickLookProcess_832BB018` target and five UI entries without matching override files. The generator no longer claims ownership of those functions. The manifest and the UI hooks are unchanged.

The patch step looks for a second occurrence starting one character after the first. Overlapping matches count too. The ambiguous file stays untouched and the error names the patch and file. Matches in separate translation units remain valid. Files already carrying the patch marker are skipped. This is a per-file check, with no rollback of earlier files.

## Reproduction

Run from the repository root with the dependencies in tests/requirements.txt.

    python -m pytest -q tests/tools/test_make_hotfunc_overrides.py tests/tools/test_apply_recomp_patches.py

The original 5 cases now run as ordinary regression tests. I used generated-code fixtures and the tracked override catalogue. I did not regenerate the full game or test camera behaviour.
