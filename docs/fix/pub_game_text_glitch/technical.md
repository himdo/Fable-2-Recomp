# Broken letters in the pub games: technical notes

**Status:** merged, confirmed in game · **Commits:** 62d0861 (#290), SDK dadba2b (rexglue-sdk#58) · **Last checked against:** 86c7d0b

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

## Cause: a write missed while a texture loads

- **Inference:** the Flash player (Scaleform GFx 2.1) draws each letter into a glyph-cache texture
  the first time it is needed at a size, so the CPU keeps writing to a texture that the GPU thread
  is already using. Not traced in the guest code. The playtest below fits this: the texture whose
  race broke the text is 1024x1024 with one 8-bit channel (`k_8`), the usual shape of a glyph cache.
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

## The fix (SDK, rexglue-sdk#58, dadba2b)

- `CommitPreparedTextureLoad` checks, in the same critical region as the watch registration, that
  the pages are still valid (`SharedMemory::IsRangeValid`). If not, the texture stays outdated and
  the next draw using it loads it again.
- `MakeTextureUpToDateAndWatch` (direct resolves) is left alone: it marks textures up to date whose
  memory was deliberately not written.
- `texture_recheck_after_load` (SDK cvar, default on, hot reload) turns the reload off for
  comparison. Each detected case is counted (`FrameEvents::texture_loads_raced`) and logged, with
  either setting, as `Texture written by the CPU while loading`: every case on a texture 256 texels
  or more on a side (such as a font's glyph texture), and for smaller ones the first 50 cases of
  all, then every 1000th. The count in the line covers every case.

## How to confirm it

With SDK 0.10. 0.15 has this fix of its own (`TextureCache::Texture::UpdateAndWatch`), without the setting and the log lines.

In the `~` console, then open a pub game:

1. `f2 cvar texture_recheck_after_load false`: the letters should still break, and the log should have
   `NOT loading it again` lines at that time.
2. `f2 cvar texture_recheck_after_load true` (the default): the log has `will load it again` lines and
   the letters never break.

If letters break with no such line in the log, this isn't the cause. Next suspect: with resolution
scaling on, `IsRangeScaledResolved` treats a whole texture as a scaled resolve if any of its pages
still is one, so a glyph texture placed in an old render target's memory would be read from the
scaled copy. Testing at resolution scale 1 separates the two.

## Playtest (2026-12-19)

Release build on Windows, Direct3D 12 with draw resolution scaling on, after master was merged into
the branch. The cvar was set on the command line (`--texture_recheck_after_load=false`) or in the `~` console.

| Session | Setting | Races on the 1024x1024 `k_8` texture | Letters |
| --- | --- | --- | --- |
| 1 (about 18 min, Fortune's Tower and Keystone) | off after the first 2 min | 1, in the first 2 min, with the fix on (reloaded) | fine |
| 2 (about 3 min, Keystone) | off from launch | 1, at base `1216C000`, not reloaded, 8 s after a table opened | **a string broke** |
| 3 (about 2 min, Keystone, 4 tables) | on from launch | 4, at the same base `1216C000`, all reloaded | fine |

- **Reported:** the string broke in session 2 right after the only race on that texture, and the
  letters stayed fine in session 3 through four races on it.
- **Verified (log):** races are common, mostly on small textures (16x16 interface pieces, 256x1 and
  64x1 gradients) and map textures, in bursts when a pub game table opens. Only the race on the
  `k_8` texture showed on screen.
- **Verified (log):** the reload path ran 36 times in session 3 with nothing else going wrong.
- **Inference:** turning the fix on in the middle of a session doesn't repair text that already
  broke: the texture was marked up to date and its pages stay writable, so it stays wrong. Compare
  whole sessions.
- Draw resolution scaling was on in every session, so the `IsRangeScaledResolved` suspect above
  wasn't needed: the glitch came and went with this setting alone.
- Session 1 showed that the first log cap (the first 50 cases, then every 1000th) could hide the
  race that matters, so large textures are now logged every time (above).

## Testing

- Baseline before the change: pytest 705 passed, 1 skipped, 15 xfailed; native tests pass.
- After the change and the master merge: the Release build succeeds, the native tests pass, and
  pytest has 750 passed, 1 skipped, 15 xfailed (master added tests).
- In game: see the playtest above. Only Direct3D 12 was played; the Vulkan renderer shares the
  changed code but wasn't tested. Spinnerbox wasn't played.
- No automated test covers the race: the native tests don't build the SDK's texture cache.
