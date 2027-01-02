# Protect hand-tuned overrides and reject ambiguous recomp patches

**Status** · Open as #344.

## Implementation

Read the first line with `utf-8-sig` and mark the existing stick override as hand-tuned. Remove the obsolete `RightStickLookProcess_832BB018` target and five UI entries without matching override files. The generator no longer claims ownership of those functions. The manifest and the UI hooks are unchanged.

Why each entry could go:

| Entry | Why |
| --- | --- |
| `UIText_FrameRender`, `UIText_FrameRenderIter`, `UITextItem_Dispatch` | Hooked in `src/diagnostics/`, with no file under `src/core/hotfunc/` |
| `ConstructString_8217AB58`, `Trampoline_8217A978` | No override anywhere |
| `RightStickLookProcess_832BB018` | No override file, and not marked as hand-tuned, so a full run created one. What is known about the function is in the comment above its manifest entry |

A full run on real generated code shows the effect. Before, it wrote a second `LookStickProcess_83045778` under `camera/` and a new 4798-line copy of `RightStickLookProcess_832BB018`. Now it only rewrites `yield/Yield_82CBD098.cpp`, the one override that is still generated.

The patch step looks for a second occurrence starting one character after the first. Overlapping matches count too. The ambiguous file stays untouched and the error names the patch and file. Matches in separate translation units remain valid. Files already carrying the patch marker are skipped. This is a per-file check, with no rollback of earlier files.

## Reproduction

Run from the repository root with the dependencies in tests/requirements.txt.

    python -m pytest -q tests/tools/test_make_hotfunc_overrides.py tests/tools/test_apply_recomp_patches.py

The original 5 cases now run as ordinary regression tests. I used generated-code fixtures and the tracked override catalogue. The full run above used the output of a local codegen and wrote to a scratch folder. I did not regenerate the full game or test camera behaviour.
