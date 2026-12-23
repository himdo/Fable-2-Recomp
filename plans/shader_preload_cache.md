# Shader preload cache: record golden runs, replay on fresh installs

Goal: no shader hitches during play, even on a fresh install. A few "golden
runs" record every shader/pipeline the game uses; the recording is replayed
*before the game starts* (no gameplay, no loading screens) so future fresh
installs are fast from their very first run.

## What already exists (measured in this repo)

Most of the record/replay machinery is in the SDK already:

- **Persistent shader storage** under `<data>/cache/shaders/shareable/`
  (today: `4D5307F1.xsh` ~239 KB, `4D5307F1.fbo.vk.xpso`,
  `4D5307F1.rtv.d3d12.xpso` — ~280 KB total):
  - `.xsh` — guest (Xenos) shader ucode, append-only, keyed by ucode hash,
    checksummed (`'XESH'` header). **Backend-independent.**
  - `.vk.xpso` / `.d3d12.xpso` — pipeline *descriptions* (render state +
    shader hashes), append-only, XXH3-validated, per-backend, filtered per
    GPU by `ArePipelineRequirementsMet`. These store descriptions, not driver
    blobs, so they are **portable across machines/drivers**.
- **Replay at startup**: `GraphicsSystem::InitializeShaderStorage(cache_root,
  title_id, /*blocking=*/true)` runs in `ReXApp::LaunchModule` *before* the
  guest module resumes. It re-translates every stored guest shader to host
  SPIR-V and creates every stored pipeline on N threads
  (`vulkan_pipeline_creation_threads`). This is exactly "replay the shader
  loading without doing anything in the game".
- **Async compilation** during play (`async_shader_compilation`, default on),
  but the first draw that needs an uncached pipeline still waits ("pipeline
  wait" in the `[guest-fps]` log) — that is the visible hitch.
- **Cache/game-build coupling**: `cache/default.xex.sha256` already ties the
  cache to the compiled `default.xex` (host-side, `fable_2_app.h`).
- **Coverage signal for free**: the `[guest-fps]` log line counts
  "N shaders translated, M pipelines created" in the worst 5 s window
  (`command_processor.cpp`).
- The full guest shader bank is `data/Shaders/Shaders.sbk` (+
  `ShadersRelease.sbk`) — a static source of truth for "every shader in the
  game", though pipeline *state combinations* are only discovered at draw
  time.

### The actual gaps

1. A fresh install has an empty cache, so its first run still hitches (and
   pays full compile cost mid-game).
2. There is no "the recording is complete" signal — nothing tells us when a
   golden run has caught everything.
3. There is no promotion path: nothing turns a played-out cache into a
   golden recording that ships with the release.
4. Stragglers (a rare effect seen once) are silent: no per-item report of
   what was created *after* startup preload.

## Plan

### Phase 1 — Coverage & recording diagnostics

Make "did the golden runs catch everything?" answerable.

- **SDK (small):** snapshot the shader/pipeline counters when
  `InitializeShaderStorage` finishes (end of `startup_loading_`), and log at
  shutdown (and on demand via a console command, e.g. `shader_coverage`):
  "post-startup: X shaders translated, Y pipelines created". Optionally log
  each post-startup creation with its shader hash so misses are identifiable.
  The counters already exist (`g_frame_events.shader_translations`,
  `pipelines_created`); this is baseline + reporting, not new tracking.
- **Tooling:** `tools/shader_coverage.py <cache-dir>` — parse the log (or the
  storage files) and report: number of stored shaders, pipelines per backend,
  post-startup delta, and a diff mode between two cache dirs.
- Done when: after a play session, one command says how complete the
  recording is.

### Phase 2 — Golden runs and capture

- **Golden runs** are ordinary play sessions (a human plays, or a scripted
  tour via `tools/scenarios/` + `run_scenario.py` + the remote-control server
  visits menus, each major area, cutscene-heavy moments and photo mode).
  Nothing new is required from the player: the cache accumulates
  automatically, append-only — so "catch all future shaders in case anything
  is missed" is inherent: every run adds whatever the previous ones missed.
  A scripted tour can be added later to make runs reproducible; the design
  must not depend on it.
- **New tool** `tools/golden_shaders.py`:
  - `capture <run-cache-dir>` — validate the storage files and copy
    `*.xsh` + `*.vk.xpso` + `*.d3d12.xpso` into a golden folder, stamped with
    the `default.xex` SHA-256 and the SDK/translator versions (the storage
    headers already carry versions; a mismatch means "re-capture", see
    risks).
  - `check <golden-dir>` — completeness report (counts, stamp vs current
    build).
  - `merge <golden-dir> <player-cache-dir>` (later, optional) — fold a
    player's local discoveries back into the golden set.
- **Repo layout:** `golden/shaders/` with the stamped files (tiny, ~300 KB;
  comfortably committable, following the "game content is not committed"
  rule since these are generated caches, not game data — confirm in review).

### Phase 3 — Replay on a fresh install

- `tools/package_release.py` stages `golden/shaders/` into the release next
  to the exe (self-contained layout; also works for the RecompLauncher
  layout).
- **Host-side seeding** (in `Fable2App::OnConfigurePaths` or just before
  shader-storage init): if `cache/shaders/shareable` is empty/missing and a
  golden stamp matches the current `default.xex` hash, copy the golden files
  in. The existing blocking `InitializeShaderStorage` then replays *everything*
  before the guest starts — the compile cost moves from mid-game hitches to
  startup ("Preparing shaders…"), which is what the user asked for.
- Surface it: the SDK already logs "Created N graphics pipelines from
  storage"; add a localized host message (`locales.txt`, `Game_` key) while
  the blocking preload runs if it is long, or a launcher/progress hint. Keep
  it minimal in the first iteration.
- If a setting is added (e.g. `[perf] shader_preload`), follow the
  four-places rule; the recommendation is **on by default, silent when the
  golden cache is absent** so nothing changes for existing installs.

### Phase 4 — Stragglers and the maintenance loop

- Post-startup creations are logged (Phase 1), so a missed shader shows up
  in any player's log and in the golden-run report.
- Re-golden rule: whenever `default.xex` changes, the SDK/translator version
  bumps, or a coverage run reports a nonzero post-startup delta, the
  maintainer re-runs the golden capture and commits the new files. A CI job
  (or scenario) could run an automated tour and fail when the post-startup
  delta exceeds a threshold — nice-to-have, not required for v1.

## Verification

- Python tests for `tools/golden_shaders.py` and `tools/shader_coverage.py`
  (`tests/`, pytest).
- End-to-end check: empty a cache dir, launch with the golden cache staged,
  confirm the log shows the full preload ("Created N graphics pipelines from
  storage", N ≈ recorded count) and a fixed scenario afterwards produces
  **zero** post-startup pipeline creations.
- Fresh-install simulation on a second machine (different GPU) to confirm the
  stored descriptions replay (they are hardware-independent; per-GPU
  filtering is already in the SDK).

## Decisions (2026-12, agreed)

1. **Commit the golden cache** to the repo (`golden/shaders/`, ~280 KB).
2. **Golden runs are the maintainer's own play sessions** — nothing slows the
   player down; `tools/golden_shaders.py merge` folds a run's cache into the
   committed recording (record-level dedup, stamp extended) for commit.
3. **Both backends** ship: `.xsh` is shared, `.vk.xpso` and `.d3d12.xpso`
   both recorded and seeded.
4. **Keep the message**: one modal "Preparing shaders…" box
   (`Game_PreparingShaders`) on the launch that seeds a fresh install, right
   before the SDK's blocking startup preload.

## Risks / open questions

1. **Version invalidation**: storage headers carry translator/pipeline
   versions; an SDK or shader-translator change invalidates old files (the
   SDK truncates and re-records). The golden stamp must include these
   versions so we re-capture instead of shipping a dead cache.
2. **D3D12 vs Vulkan**: Windows ships both renderers. `.xsh` is shared; the
   `.xpso` files are per-backend — ship both (cheap).
3. **Startup cost**: replaying everything at startup can add seconds on a
   weak machine. Accepted by design ("before the game starts"), but worth
   measuring; `vulkan_pipeline_creation_threads` already parallelises it.
4. **Static vs dynamic completeness**: `Shaders.sbk` tells us every shader
   that *exists*; only draws tell us every pipeline *state combination* that
   is used. The golden runs cover the latter; the `.sbk` scan could later
   back a "these N shaders were never seen" report if we want belt-and-braces.
5. **Committing generated files**: golden cache is generated output, ~300 KB.
   Decide: commit to repo (simplest, reproducible releases) vs regenerate in
   `package` from a maintainer machine. Recommendation: commit.
6. **Scripted golden tour**: how much should v1 automate vs accept human play
   sessions? Recommendation: v1 = human runs + coverage tooling; scripted
   tour as a follow-up.
