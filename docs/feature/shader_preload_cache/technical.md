# Shader preload cache: technical

**Status:** no commit yet (branch Feature/PreloadingCache) · **Commits:** — · **Last checked against:** 5162170

## Goal

Record every shader the game compiles during play, and replay the whole
recording *before the game starts*, so a fresh install never hitches on a
first-time shader. No player action, no loading-screen detours: the maintainer
plays golden runs, the recording is committed, and fresh installs seed it.

## What already existed (the mechanism, not the recording)

The SDK persists everything it compiles under `<cache>/shaders/shareable/`:

- `<title>.xsh` — guest (Xenos) shader ucode, append-only, keyed by a 64-bit
  ucode hash (`'XESH'` header + big-endian version). Backend-independent.
- `<title>.<fbo|fsi>.vk.xpso` and `<title>.<rtv|rov>.d3d12.xpso` — pipeline
  *descriptions* (render state + shader hashes), append-only, XXH3-validated
  per record, filtered per GPU by `ArePipelineRequirementsMet`. Descriptions,
  not driver blobs, so they replay on any machine.

`GraphicsSystem::InitializeShaderStorage(cache_root, title_id, /*blocking=*/true)`
(`src/ui/rex_app.cpp`, `ReXApp::LaunchModule`) replays both before the guest
module resumes: every stored shader is re-translated to host SPIR-V and every
stored pipeline is created on `vulkan_pipeline_creation_threads` threads.
During play, `async_shader_compilation` keeps new pipelines off the critical
path, but the first draw of an uncached pipeline still waits — the hitch.
`cache/default.xex.sha256` already ties the cache to the game build, and the
`[guest-fps]` log line already counts shaders translated / pipelines created
per 5 s window.

The gap was purely: **a fresh install starts with an empty cache, and nothing
turned a played-out cache into a recording that ships.**

## The shader bank (found in `default.xex`, 2026-12-21)

`data/Shaders/Shaders.sbk` and `ShadersRelease.sbk` are the game's static
shader list: `"ShaderBankFile"` version 3, identical shader tables (only a
debug-flag byte differs). The engine's loader (xex `0x82B7CC50`, reached via
the `"ShaderBankFile"` magic xref) reads, in order: the 14-byte magic, a
version u32 (3), a debug-flag byte, then **N1 = 30 shader records** — 52 bytes
each (13 u32s) with parameter names inline: atmosphere
(`m_BetaRayleigh`, `m_BetaMie`, `m_SunDirection`, …), lights
(`Positions`, `Colors`, `InvRadii`, `SpotDirections`, …), mist
(`m_MistColour`, `m_MistDensity…`), water (`m_FresnelBias`, …). After the
records come two string items and the engine's shader-entry table (0x70-byte
objects on a global vector the loader iterates last).

The 30 records are *parameter groups*, not the shader count. The real list is
the bank's **named variant table**: `PSHADER_`/`VSHADER_` names, one per
pixel/vertex stage variant the engine can bind — **1301 of them** (1012 pixel,
289 vertex), grouped by material: STANDARD 608, TREE 240, REPEATED 144,
LANDSCAPE 36, POSTPROCESSING 33, FUR 27, PARTICLE 17, OUTLINE 5, plus 191
special/effect shaders (BINK, CLOUDS, GUI, DECAL, …). Only the **debug bank**
(`Shaders.sbk`) keeps these names; `ShadersRelease.sbk` strips them, so the
tool reads the debug bank for the checklist.

So the game has a finite, named set of **1301 shader variants**; the cache
records the subset the engine actually binds — childhood alone produced 223
`.xsh` records. Those variants are not all distinct programs: each name carries
a 6-byte trailer whose u16 is a **shared ucode reference** (variants naming the
same reference bind the same bank program). The 1301 names resolve to **575
ucode references across 146 programs** (`program = u16 >> 2`). `bank --list`
prints the whole checklist grouped by program; `bank --missing` reports what the
recording covers (223 ucodes against the 575 references, per material). So the
open question "how many shaders are there" has a hard answer and the recording
has a measurable target: 223 of 575 references recorded, converging with play,
with `merge` saying "nothing new" still the completion signal.

(The bank stores each program's ucode, but the guest compiles it into the ucodes
it binds, so a `.xsh` record cannot be traced back to a bank name statically —
the program/variant checklist is the practical coverage meter, and the per
material ucode-reference counts in `bank --missing` are what a golden run plays
against.)

How this was found: `default.xex` is AES-128-CBC encrypted with basic-compression
blocks (decode: session key = AES-decrypt of the security info's `aes_key` with
the retail key; blocks expand `{data_size, zero_size} + data`), yielding a PE
image (PowerPC BE, ImageBase 0x82000000, sections placed at their VAs);
IDA with the `ppc` processor analyses 37,918 functions from it. The variant
names were then read straight out of the debug bank (a `[PV]SHADER_[A-Z0-9_]+`
scan); `tools/golden_shaders.py bank` does the same parse. The decoded image
and the IDA database live in `scratch/` (`default_ppc.bin`,
`default_ppc.bin.i64`) — throwaway, but reusable for more xex archaeology.

## Design

### The committed recording (`golden/`)

`golden/shaders/` holds the storage files captured from real play sessions,
and `golden/golden.json` the stamp:

```json
{
  "format": 1,
  "xex_sha256": ["<default.xex hash the recording was captured from>"],
  "captured": "YYYY-MM-DD",
  "files": { "<name>": { "kind": "shaders|pipelines", "records": N } }
}
```

`xex_sha256` is a list because several disc revisions are supported; a merge
adds a revision's hash instead of replacing the set. Current capture (from
`out/build/win-amd64-release/cache`, December 2026 runs): 219 shaders,
497 Vulkan pipelines, 615 D3D12 pipelines — ~280 KB committed.

### `tools/golden_shaders.py`

Pure Python, no game files needed; parses the two record formats directly
(layouts measured from the SDK's packed structs — `.xsh` record = 12-byte
header + ucode dwords; `.vk.xpso` record = 68 B; `.d3d12.xpso` record = 72 B —
and refuses a stream whose size is not a multiple of the record size, so an
SDK struct change fails loudly instead of corrupting):

- `capture <cache-dir>` — replaces the golden recording with the cache's
  streams (a clean re-record after an SDK/translator change).
- `merge <cache-dir>` — folds a play session's cache into the golden files:
  record-level dedup by the stored 64-bit hash, new files added, stamp
  extended. This is the "automatically moved and committed" path: play, merge,
  commit.
- `check [--game-root D]` — reports the recording's counts and whether the
  installed `default.xex` matches the stamp.

### Seeding on a fresh install (`src/core/fable2_golden_cache.h`)

`Fable2App::OnConfigurePaths` calls `fable2::goldencache::Seed(exe_dir,
game_data_root, cache_root)` right after the cache root is created:

1. If `<cache>/shaders/shareable` already holds any `.xsh`/`.xpso` stream, do
   nothing (the SDK's own recording takes over and only ever grows).
2. Find `golden/shaders/` next to the exe (CMake-staged in dev builds,
   shipped by `tools/package_release.py` in the release; the game content root
   is the fallback).
3. Seed only when `golden.json`'s `xex_sha256` list contains the installed
   `default.xex` hash (`xexverify::Sha256File`); a mismatch records normally.
4. Copy the storage files into the empty cache. The SDK's existing blocking
   startup preload then replays all of it before the guest resumes.

### The message: an in-window screen, not a modal box

When a launch seeded the recording, `Fable2App::OnPreLaunchModule` (which runs
immediately before the SDK's blocking `InitializeShaderStorage`, on the same
UI thread) logs the detail and shows the **"Preparing shaders…" screen inside
the game window**: `fable2::prepscreen::PreparingShadersDialog`
(`src/core/preparing_shaders_dialog.h`), a full-window black panel with the
`Game_PreparingShaders` text (locales.txt) centred in the game's UI cream,
drawn with the project's ImGui font.

The tricky part is that the preload blocks the UI thread, so no loop frame
would paint afterwards — and the runtime DLL only exports a curated subset of
to the exe (`WindowSDL::HandlePaintEvent` and several ImGui functions are not
among them). So `Fable2App::LaunchModule` reorders the launch instead: show
the dialog, `Window::RequestPaint()` (a queued paint event), then defer the
base `ReXApp::LaunchModule` one iteration. The loop processes the paint event
first — the screen is presented while the UI thread is free — and only then
runs the launch, whose preload blocks the thread with the frame already on
screen. `OnPostLaunchModule` hides the dialog once the guest is about to
resume, so the guest's first frame replaces it.

The dialog itself (`src/core/preparing_shaders_dialog.h`) lives within the
exported ImGui subset (Begin/End, PushStyleColor/Var, SetNextWindowPos/Size,
TextWrapped — the same functions the photo mode and difficulty dialogs use):
a full-window black panel plus an auto-sized window centred on the display
(`SetNextWindowPos` with the pivot overload), so no hand measurement is
needed.

It appears once per fresh install; returning players never see it.

### Staging and packaging

- `CMakeLists.txt`: POST_BUILD `copy_directory golden → <exe>/golden` (same
  pattern as the bundled keycap font).
- `tools/package_release.py`: `golden_files()` adds everything under `golden/`
  to the release zip/tarball (and to the in-place-upgrade checksum list);
  packaging works without the folder (a release before the first capture).

## Workflow (maintainer)

1. Play a golden run (any number of sessions; the local cache accumulates
   automatically, append-only — missed shaders are caught by *any* later run).
2. `python tools/golden_shaders.py merge out/build/win-amd64-release/cache`
   (or `capture` after an SDK/translator version change).
3. Commit `golden/`. Fresh installs from that build replay the new recording.

**What is the target?** `python tools/golden_shaders.py bank --missing` reports
what the recording covers (223 ucodes against the bank's 575 ucode references,
per material), and `bank --list` prints the full 1301-variant checklist grouped
by the 146 bank programs — so a golden run can be aimed at the materials and
programs not yet covered instead of played blind. The list is the finite upper
bound; the recording converges on whatever the game actually binds.

**Did the run find anything new?** The merge says so (`+N new … records added`
per file, or `nothing new; recording unchanged`), and an empty merge leaves
`golden/` byte-identical — so after a merge, `git status golden/` empty means
that run touched no shader the recording didn't already have. Runs can be
split over any number of sessions: the local cache is append-only, and merges
are idempotent, so merging after every session or once at the end gives the
same recording.

`python tools/golden_shaders.py check --game-root <root>` says whether a given
install is covered by the stamp.

## Tests

- `tests/test_golden_shaders.py` — synthetic `.xsh`/`.xpso` streams: capture
  round-trips bytes and counts; merge dedups by hash, adds new records and new
  streams, skips a header (version) mismatch, extends the stamp; `check`
  reports counts and stamp matches; `bank` parses a synthetic bank's named
  variants (counts, pixel/vertex split, material groups, `--list`) and rejects
  a foreign file or wrong version.
- `tests/tools/test_package_release.py` — the golden folder ships in both
  archives, and packaging tolerates its absence.

## Verified / not verified

- Verified: the tool against the real December cache (capture/check output
  above) and the synthetic tests; `python -m pytest` (757 passed) and the
  native suite green; Release build compiles the host changes.
- Verified in game (2026-12-20/21, `tools/scenarios/smoke.txt`): with the
  cache emptied, a launch seeded the 3 golden files
  (`[golden-shaders] 3 golden shader storage files seeded…`), replayed the
  recording before the guest started — "Translated 223 shaders from the
  storage in ~15 ms / Created 600 graphics pipelines … in ~600 ms" (Vulkan;
  615 D3D12 pipelines in 114 ms on the D3D12 backend) — and the smoke
  scenario PASSED (boot into save slot 1, Lua ready). The "Preparing
  shaders…" screen was captured on screen (black panel, centred cream text)
  on two launches. A second launch re-seeded nothing, showed no screen, and
  replayed the recording in ~50 ms.
- One boot quirk seen while testing (not a regression): `boot` waits for
  `END_LEGAL` with a 600 s look-back, so a scenario issued long after the
  title screen appeared misses it ("the title screen did not appear");
  issuing it a few minutes into the launch passes.
- Not verified: the Vulkan backend in game (the `.fbo.vk.xpso` seeds and the
  SDK loads it under `--gpu_plugin=xenos-vulkan`, but the runs above used the
  D3D12 default). The golden capture itself predates this branch; a fresh
  golden run + merge will refresh it.

## Follow-ups (not in this change)

- SDK-side "post-startup creations" reporting (baseline the shader/pipeline
  counters when the startup preload ends, log the delta at exit) would make
  "is the recording complete?" a one-line answer instead of a merge-count
  read. The `[guest-fps]` window log covers the same ground meanwhile.
- An automated golden tour (`tools/scenarios/` + remote control) to make runs
  reproducible; the design does not depend on it.
