# Broken letters in the pub games: technical notes

**Status:** in progress (branch `fix/pub-game-text-glitch`, SDK branch `fix/pub-game-text-glitch`); cause not yet confirmed in game · **Commits:** — · **Last checked against:** 3cd2ad3

Labels: **Verified** (read in the code), **Reported** (seen by a tester, not reproduced here),
**Inference** (reasoned, not checked).

## Symptom

- **Reported:** at random, some letters in the pub games' text draw broken or missing, or show
  pieces of other pictures (Keystone's bank menu and exit confirmation, a digit on a chip stack,
  Fortune's Tower).
- **Reported:** the original movies do it too (`cvar pubgame_movie game`), so the patched movies
  (`docs/fix/gamble_minigames/`) aren't the cause.
- **Reported:** it comes and goes between sessions, text drawn at a size not drawn before is what
  breaks, and redrawing the text (hover) can clear it.

## Likely cause: a write missed while a texture loads

- **Inference:** the Flash player (Scaleform GFx 2.1) draws each letter into a glyph-cache texture
  the first time it is needed at a size, so the CPU keeps writing to a texture that the GPU thread
  is already using. Not traced in the guest code.
- **Verified:** `TextureCache::CommitPreparedTextureLoad` (SDK, `src/graphics/pipeline/texture/cache.cpp`)
  loaded a texture in three steps: request its pages from the shared memory (which marks them valid
  and write-protects them), record the copy into the host texture, then mark the texture up to date
  and register its watch. It didn't check whether the pages were still valid in the last step.
- **Verified:** a CPU write between the first and last steps faults and makes the pages writable and
  invalid, but the texture has no watch to fire at that moment. The texture is then marked up to
  date with the old data. The pages stay writable, so later writes to them don't fault either, until
  something else requests those pages or a write lands on a page that is still protected.
- That would leave a new letter's place in the texture with whatever the memory held before, which
  fits all three reports. Both renderers (Direct3D 12 and Vulkan) share this code.

## The fix (SDK)

- `CommitPreparedTextureLoad` checks, in the same critical region as the watch registration, that
  the pages are still valid (`SharedMemory::IsRangeValid`). If not, the texture stays outdated and
  the next draw using it loads it again.
- `MakeTextureUpToDateAndWatch` (direct resolves) is left alone: it marks textures up to date whose
  memory was deliberately not written.
- `texture_recheck_after_load` (SDK cvar, default on, hot reload) turns the reload off for
  comparison. Each detected case is counted (`FrameEvents::texture_loads_raced`) and logged, with
  either setting, as `Texture written by the CPU while loading` (the first 50, then every 1000th).

## How to confirm it

In the `~` console, then open a pub game:

1. `f2 cvar texture_recheck_after_load false`: the letters should still break, and the log should have
   `NOT loading it again` lines at that time.
2. `f2 cvar texture_recheck_after_load true` (the default): the log has `will load it again` lines and
   the letters never break.

If letters break with no such line in the log, this isn't the cause. Next suspect: with resolution
scaling on, `IsRangeScaledResolved` treats a whole texture as a scaled resolve if any of its pages
still is one, so a glyph texture placed in an old render target's memory would be read from the
scaled copy. Testing at resolution scale 1 separates the two.

## Testing

- Baseline before the change: pytest 705 passed, 1 skipped, 15 xfailed; native tests pass.
- After the change: pytest the same; the Release build succeeds. Native tests not rerun.
- **Not yet tested in game.** No automated test covers the race: the native tests don't build the
  SDK's texture cache.
