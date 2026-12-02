# Test builds for PRs and features: technical notes

**Status:** no commit yet (research only) · **Commits:** none · **Last checked against:** 57dfcbf

Claims are labelled **Verified** (checked in this repo), **Reported** (a source says so, not checked here) or **Inference** (reasoned, not tested). Source: the project's Discord (25 Nov 2026), as summarised on 2 Dec 2026. This is process work, not a code fix; the full proposal is in [overview.md](overview.md).

## Goal

- **Reported (himdo):** the next patch won't be soon. Several PRs are open and need a lot of testing.
- **Reported:** community members offered to test, and the plan is to make testing simpler, for master and for single feature branches.

## Design

Three parts:

1. **Getting a build of a PR without a toolchain.**
   - **Verified:** CI (`.github/workflows/tests.yml`) runs the tests only and never builds the game, and a game build needs the user's own `default.xex` (`CLAUDE.md`).
   - **Verified:** releases already ship the built `fable_2.exe`, `rexruntime.dll` and `rexgpu-xenos.dll`, chosen from an allowlist by `tools/package_release.py` ([legal_and_distribution](../legal_and_distribution/technical.md#what-a-release-contains)). A PR build would be the same kind of zip.
   - **Inference:** the obstacle is the build, not the zip. GitHub-hosted CI would need `default.xex` uploaded to GitHub (as a secret or a cached file), which breaks the rule that the project never hands game files to anyone. Options that keep the XEX on a machine whose owner has the disc:
     - a **self-hosted runner** on a maintainer's Windows PC that builds labelled PRs with `build.cmd package` and attaches the zip as an artifact;
     - a maintainer or trusted contributor builds PRs by hand and posts the zip;
     - testers who can build use one command: `git fetch origin pull/<N>/head`, check it out, then `build.cmd -release fable_2`.
   - Whether PR builds should be public, or only for testers, is for himdo to decide.
   - The launcher alone has no game data, so CI could publish launcher builds per PR.
2. **A test checklist per feature.** Each PR description already says what was tested and what wasn't (`CLAUDE.md`, Workflow step 5). Add a short "How to test" list to each docs pair (most fix docs here have one under Verification), so testers know what to try.
3. **Hardware in every report.** The same fields as the issue template proposed in [player_faq](../player_faq/technical.md).

## What changed

Nothing yet.

## Not tested

Nothing to test until a process is agreed.
