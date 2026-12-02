# Community fork rexed02/Fable-2-recomp-60fps-optimization: technical notes

**Status:** no commit yet (research only) · **Commits:** none · **Last checked against:** 57dfcbf

Claims are labelled **Verified** (checked in this repo), **Reported** (a source says so, not checked here) or **Inference** (reasoned, not tested). Source: the project's Discord (21 Nov to 2 Dec 2026), as summarised on 2 Dec 2026. The fork itself wasn't read.

## Goal

Decide whether the fork's changes belong upstream, and in what form.

- **Fork:** [rexed02/Fable-2-recomp-60fps-optimization](https://github.com/rexed02/Fable-2-recomp-60fps-optimization), by rexed02, built with Claude. Developed on a GTX 1650 4 GB, i5-13600K, 32 GB DDR4.
- **Reported claims:** less texture-load stutter ([texture_reload_stutter](../texture_reload_stutter/technical.md)) and lower input lag ([input_lag](../input_lag/technical.md)).
- **Reported regressions (per the author):**
  - changing appearance (hair, clothing colour) only shows after a restart;
  - menus glitch on screen if opened too quickly.
- **Status (Reported):** the author was invited to open a PR following the project's standards, with hardware listed in the PR. Judging the approach is left to himdo. Another player planned to try it.

## Design (to find out)

- What it changes compared with upstream master: `git diff` against the master commit it's based on, file by file (game code, SDK, config defaults).
- **Inference:** the restart-to-apply regression suggests a texture or render-target cache that isn't invalidated when a texture's contents change. Appearance changes rewrite the hero's textures in place, so a cache that keeps textures longer (which would also explain less reload stutter) would keep showing the old ones. If so, the stutter fix and the regression are the same change, and the upstream version needs proper invalidation.
- **Inference:** the menu glitch may be the old "skip draws whose pipeline isn't ready" behaviour (`async_pipeline_wait = false`, see [runtime_fixes](../runtime_fixes/technical.md)), which was removed upstream because it caused exactly this kind of flicker.
- Check whether its texture-cache changes are just the SDK cvars (`texture_cache_memory_limit_*`); if so, they can be tried upstream without code.

## Proposed next steps

1. Read the fork's diff and list each change with its purpose.
2. Reproduce its claims and regressions on master vs the fork, same machine, release builds.
3. If a PR comes, review it against the project's rules: small focused PRs, named functions, a docs pair, the setting added in all four places, no hand-edits to `generated/`.

## What changed

Nothing.

## Not tested

- The fork wasn't read or run.
