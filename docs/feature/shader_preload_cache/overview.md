# Shader preload cache: overview

**Status:** no commit yet (branch Feature/PreloadingCache) · **Commits:** — · **Last checked against:** 5162170

## What it does

Shaders are compiled the first time the game draws with them, so a fresh
install hitches every time a new shader appears — sometimes minutes into play.
The game now ships with a **golden recording** of every shader and graphics
pipeline the game uses: play sessions record them, the recording is committed
with the release, and a fresh install **replays the whole recording before the
game starts**. One message ("Preparing shaders…") and a slightly longer first
start, then no shader hitches for the rest of the game.

## What's different now

- A fresh install (empty `cache/`) seeds its shader cache from the committed
  `golden/shaders/` recording next to the game, and the runtime recreates all
  recorded pipelines at startup instead of mid-game.
- The first start shows **"Preparing shaders…"** and may take a few seconds
  longer than usual; every start after that is unchanged.
- Nothing a player does feeds the recording — the maintainer plays "golden
  runs", and any shader the recording missed is picked up automatically by
  the player's own cache and merged back into the committed set
  (`tools/golden_shaders.py merge`), so new builds keep getting faster.
- Both renderers are recorded: the D3D12 and the Vulkan pipeline caches ship
  side by side, and the game seeds whichever it loads.
- The game's shader list is finite and known: its shader bank names **1301
  variants** across **146 programs** (`tools/golden_shaders.py bank`), and
  `bank --missing` reports what the recording already covers — so golden runs
  can be aimed at the materials and programs not yet covered instead of played
  blind.

## What players need to do

Nothing. The recording ships inside the release; the only visible change is
the one-time "Preparing shaders…" message on a fresh install.

## Known issues

- The recording is stamped with the `default.xex` hash it was captured from.
  A disc revision the recording doesn't cover skips the seed and records
  normally (the same first-run hitches as before) until the next capture.
- A shader that appears exactly once, in a place no golden run visits, still
  hitches the first time — until it is merged into the recording.
