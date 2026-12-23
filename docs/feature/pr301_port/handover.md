# Porting PR #301: handover

**Last updated:** 2026-12-23 · **Last checked against:** 86c7d0b · **Owner so far:** delta4o

This is for whoever continues the port of NSA88's
[PR #301](https://github.com/himdo/Fable-2-Recomp/pull/301): another contributor, or the same
person in a later session. Read this first, then [plan.md](plan.md), then
[technical.md](technical.md) for the detail of each PR.

## Where things stand in one paragraph

Ten PRs are open: four in this repo (#308–#311) and six on himdo/rexglue-sdk (#61–#66). All of them
were written and tested on a Mac without the game files, so **none has been built as the game or
run in the game yet**. That is the next job, on Windows, and it blocks every merge. Two game
branches are pushed without PRs and wait for SDK merges, so they can get the submodule bump. Nine
pieces of #301 are not ported yet. Some need Windows, some wait on #202 or #232, and one waits on a
question to himdo. Everything else in #301 was dropped on purpose.

## Open PRs

| PR | Branch | Head | Waiting on |
| --- | --- | --- | --- |
| [#308](https://github.com/himdo/Fable-2-Recomp/pull/308) | `fix/gui-lua-pending-race` | `91f7a6e` | Windows build + in-game check (plan 1.1) |
| [#309](https://github.com/himdo/Fable-2-Recomp/pull/309) | `fix/text-append-draw-tracking` | `dc3ae26` | Windows build + in-game check (plan 1.2) |
| [#310](https://github.com/himdo/Fable-2-Recomp/pull/310) | `feature/menu-layout-cache` | `822b6ef` | Windows build, in-game check and timing (plan 1.3); himdo's view on the log default and `recomplauncher.json` |
| [#311](https://github.com/himdo/Fable-2-Recomp/pull/311) | `feature/native-memory-refcount` | `30919fe` | Generated-code comparison for the refcount override, native tests, in-game check (plan 1.4) |
| [rexglue-sdk#61](https://github.com/himdo/rexglue-sdk/pull/61) | `fix/vulkan-present-recovery` | `446ee23` | Vulkan run on Windows and Linux (plan 1.5) |
| [rexglue-sdk#62](https://github.com/himdo/rexglue-sdk/pull/62) | `fix/audio-worker-empty-wake` | `9fa8325` | Listening test (plan 1.6) |
| [rexglue-sdk#63](https://github.com/himdo/rexglue-sdk/pull/63) | `fix/xma-kick-double-decode` | `dd251b7` | Listening test |
| [rexglue-sdk#64](https://github.com/himdo/rexglue-sdk/pull/64) | `feature/audio-timing-cvars` | `a3a6d84` | Listening test with each cvar |
| [rexglue-sdk#65](https://github.com/himdo/rexglue-sdk/pull/65) | `feature/sdl-audio-frame-pipe` | `a5de8ee` | Listening test, underrun count |
| [rexglue-sdk#66](https://github.com/himdo/rexglue-sdk/pull/66) | `feature/sdl-audio-underrun-fade` | `3292723` | #65 merging first, then a retarget to `main` |

## Pushed branches without a PR

| Branch | Holds | Next step |
| --- | --- | --- |
| `fix/vulkan-present-recovery` (this repo) | Docs for rexglue-sdk#61 (`docs/fix/vulkan_present_recovery/`) | After #61 merges: bump `thirdparty/rexglue-sdk` to the squash commit, update the doc headers, open the PR |
| `feature/audio-mixer-latency` (this repo) | Docs for rexglue-sdk#62–#66 (`docs/feature/audio_mixer_latency/`) | Same, after #62–#66 merge |
| `feature/pr301-port-status` (this repo) | These three files | Keep up to date as PRs merge. Open a PR for it if the maintainer wants it on master |

## Decisions already made

- **Dropped from #301:**
  - the co-op device menu (co-op is merged as #272);
  - the villager rules (they change saved state);
  - the N7 launcher, its binary-delta installer, `Start-N7.ps1` and the launcher N7 mode;
  - the README banner and the `n7/` folder;
  - the SDK's co-op join code;
  - the unexplained `GuestMem(base, …)` refactor;
  - audio instrumentation, the AVX2-only `ConvertFrame`, and `audio_maxqframes` 8→16.
- **The audio work is five SDK PRs, not one**, so the clear bug fixes (#62, #63) can merge without
  the riskier ones.
- **`lupa` is an approved test dependency** (`tests/requirements.txt`, used by #310's Lua tests).
- **Experimental `[perf]` keys stay out of the launcher UI and `recomplauncher.json`** unless the
  maintainer asks. That matches `prefer_performance_cores` and the other existing `[perf]` keys.
  #310 does add a launcher checkbox, and its PR asks himdo about `recomplauncher.json`.
- **`NativeRelease.h` is not ported** until `/hotfunc Release_RefCounted_829FF648` exists. #301 only
  used it by hash-patching generated code.
- **The timing pieces wait for #202 and the register flags wait for #232**, so this work doesn't
  open PRs that compete with them.

## Open questions

For himdo (asked in the PRs):
- #310: is `fit_window_ui_log` defaulting to false acceptable? Should the key be in
  `recomplauncher.json`?
- #311: should `CopyAssign_RefCounted_821F0108` be renamed? It looks like a copy constructor
  (Inference), with 2,524 callers.
- G10: does he want the Lua GC/lookup specialisations at all? Not asked yet.
- Does he want this status folder on master? Not asked yet.

For whoever has the Windows machine:
- Does the generated `MemCpy_SdkRuntime_82CA2C60` `dcbz` the destination before reading the source?
  The answer decides whether `[perf] native_overlapping_copy` is safe.
- Does `NativeRefcount.cpp` match the generated bodies?

## How to resume

1. `git fetch origin` and read the PRs above for new review comments. Answer those first.
2. On Windows, work through plan Phase 1 in order. Record each result in the PR's description
   ("Tested") and in its docs folder. Then fill in this file's tables.
3. When an SDK PR merges, do the submodule bump on its game branch (plan, after Phase 1).
4. Start Phase 2 with G5a (the matrix override) or S6, S5 or S3. G5a, S5 and S6 can be done
   without Windows.
5. After each new PR, link it on #301 and add it to technical.md and this file.

## Gotchas met on the way

- **Branch tracking:** make branches with `--no-track`, otherwise a new branch tracks master and
  a push can land in the wrong place. After `git push -u`, check `git rev-parse --abbrev-ref @{upstream}`.
- **The submodule pointer:** in a game checkout where the SDK submodule was switched to an SDK
  branch, `git status` shows ` M thirdparty/rexglue-sdk`. Never `git add .` there. Bump the pointer
  only to a commit that is on SDK `main`.
- **#301's diff:** `gh pr diff 301 --repo himdo/Fable-2-Recomp`. The SDK changes sit inside
  `n7/rexglue-sdk.patch`, whose lines carry one extra leading `+`. Strip it to get an ordinary diff.
- **No `generated/` on the Mac:** nothing that includes `fable_2_pch.h` compiles there. SDK files and
  standalone headers can be syntax-checked with clang++ for an x86-64 target (see the plan's matrix).
- **Signed commits:** the original author's commits need a hardware-key touch. A commit that seems
  to hang is waiting for it.
- **Line endings:** `.cmd` files are CRLF, and some sources are CRLF on Windows checkouts. Edit with
  tools that keep line endings; don't use Git Bash `sed -i`.
- **The register model:** master's codegen keeps CR, XER, CTR, the reservation and MSR in
  `PPCContext` (all register flags are off; see #232). Code written for #301's flags (locals named
  `xer`, `cr0`, `reserved`) does not compile or behave the same on master.
