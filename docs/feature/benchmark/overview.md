# In-game benchmark: overview

**Status:** research only, nothing built yet (branch `feature/benchmark`, on top of `feature/performance-tracking`) · **Commits:** no commit yet · **Last checked against:** d061983

## What it will do

You start the benchmark from the game. It plays the same short scene every time and then shows a table with your result, the previous result and the difference. That way you can change a setting, run it again and see whether it helped.

Each run measures two things: a **frozen** scene, which mostly tests drawing, and the same scene **living**, with the game running as normal.

**It isn't built yet.** This page describes the research that came first.

## What we found

- **There is a good scene for it.** Towns are never the same twice, because people walk around as they like. Memory Lane, a quiet area behind a demon door, has nobody in it, so the benchmark can place its own people there.
- **The results repeat.** The game was restarted eight times on one PC. The average FPS stayed within 2% for the frozen part and within 3% for the living part.
- **Small differences mean little.** Below about 3% is noise. Once, in 13 launches, the game ran about 6% faster for no reason we could find, so it's worth running the benchmark twice before trusting a small gain.
- **Your save is safe.** Saving is switched off during the test and works again afterwards.

## What's different now

Nothing in the game yet. Contributors get a small script that sets up the scene and checks that it still works.

## What players need to do

Nothing.

## Known issues

- It has only been tried on one PC, with a camera that doesn't move.
- The benchmark will end at the title screen without saving, so save your game before you start it.
