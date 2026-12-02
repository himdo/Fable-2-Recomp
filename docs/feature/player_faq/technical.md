# Specs, settings guidance and FAQ: technical notes

**Status:** no commit yet (research only) · **Commits:** none · **Last checked against:** 57dfcbf

Claims are labelled **Verified** (checked in this repo), **Reported** (a source says so, not checked here) or **Inference** (reasoned, not tested). Source: the project's Discord (21 Nov to 2 Dec 2026), as summarised on 2 Dec 2026. This is documentation work, not a code fix; the full proposal is in [overview.md](overview.md).

## Goal

- **Reported:** there's no minimum or recommended spec. Both maintainers said so.
- **Reported:** there's no guide from hardware to settings (which render scale or FPS cap suits which machine). It's planned, based on two to three weeks of player feedback.
- **Reported:** a player found the README's settings descriptions hard to follow.
- **Verified:** the repo has no issue templates (`.github/` holds only `workflows/tests.yml`), so nothing asks reporters for specs, driver or logs ([player_reports](../../fix/player_reports/technical.md)).

## Design

- A player-facing FAQ and a specs page. Where they live is for himdo to decide: the root `README.md`, `launcher/README.md`, or a new page they link to.
- `.github/ISSUE_TEMPLATE/` with fields for version, OS, CPU, GPU, driver, backend, display mode and settings, and a request to attach `logs/` and `fable2_crash.log`. This also serves #221 and every "missing info" list in the fix docs.
- Specs need data first. The reports collected on 2 Dec 2026 (below) are a start.

### Hardware reported so far (2 Dec 2026)

| CPU | GPU | RAM | OS / setup | Experience | Doc |
|---|---|---|---|---|---|
| i7-3770 | GTX 1650 | 16 GB | Windows 10 | Crash on New Game | [new_game_loading_crash](../../fix/new_game_loading_crash/technical.md) |
| i5-13600K | GTX 1650 4 GB | 32 GB | Windows | Texture stutter, input lag | [texture_reload_stutter](../../fix/texture_reload_stutter/technical.md) |
| Ryzen 7 7800X3D | RTX 5070 | — | Windows, v1.6.1 | Shader stutter at first | [shader_compile_stutter](../../fix/shader_compile_stutter/technical.md) |
| 9850X3D | RTX 5080 | — | Windows 11 | Shader stutter at first | [shader_compile_stutter](../../fix/shader_compile_stutter/technical.md) |
| i9-12900K | — | — | 1440p, 2× scale | Low FPS in busy areas | [busy_area_fps](../../fix/busy_area_fps/technical.md) |
| — | — | — | Linux, Proton | ~30 FPS busy, 60–70 elsewhere | [busy_area_fps](../../fix/busy_area_fps/technical.md) |
| Ryzen 7 3700X | RTX 4070 | 16 GB | Windows | Playable with dips; slow inventory | [busy_area_fps](../../fix/busy_area_fps/technical.md) |
| Ryzen 7 7700X | — | — | — | Runs fine, some texture issues | [texture_reload_stutter](../../fix/texture_reload_stutter/technical.md) |
| Ryzen 9 7950X | RTX 4070 | 64 GB | Windows 11 | Shooting-range bug only | [hit_objects_stay_visible](../../fix/hit_objects_stay_visible/technical.md) |

## What changed

Nothing yet.

## Not tested

Nothing to test until the pages exist. Then: ask one or two players who found the README hard to read to follow the new pages.
