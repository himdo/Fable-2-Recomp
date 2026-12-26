# In-game benchmark: overview

**Status:** in progress, only from the developer console so far (branch `feature/benchmark-npc-test`, on top of `feature/benchmark`) · **Commits:** bb79306 (research), adbb4dc (results and commit stamp), f0d5a65 (the run), 9436183 (the test with people) · **Last checked against:** 9436183

## What it will do

You start the benchmark from the game. It plays the same short scene every time and then shows a table with your result, the previous result and the difference. That way you can change a setting, run it again and see whether it helped.

There will be two kinds of test:

- **Flying tours** show only the scenery. The camera flies through a town at noon, with everybody gone and the world standing still. **Bowerstone Market** will be the first: from the city gate, past the clock tower and into the tavern.
- **A test with people** starts in an empty lane and brings in five guards at a time, up to twenty, to show what a crowd costs. Each step is measured twice: with the world standing still, and with the world moving. It takes a little over five minutes.

During a run, text at the top of the screen says what is happening. Your controls are off, and Escape or Start stops the run.

**The test with people can be run from the developer console,** with a save loaded: `f2 bench run crowd`. The menu comes later.

## What we found

- **There is a good scene for it.** Towns are never the same twice, because people walk around as they like. Memory Lane, a quiet area behind a demon door, has nobody in it, so the benchmark can place its own people there.
- **The results repeat.** The game was restarted eight times on one PC. The average FPS stayed within 2% for the frozen part and within 3% for the living part.
- **Small differences mean little.** Below about 3% is noise. Twice, in about 25 launches, the game ran about 6% faster for no reason we could find. So restart the game and run the benchmark again before trusting a gain of that size.
- **Towns can join in when they are empty.** The game can clear Bowerstone Market of people, and the empty town square gave the same FPS after a restart. That made the flying tours possible.
- **Twenty guards cost about 12% of the FPS** on one PC when the world stands still, and about 17% when it moves. That cost was nearly the same after each of five restarts.
- **Your save is safe.** Saving is switched off during the test and works again afterwards.

## What's different now

- **For players:** nothing in the game yet.
- **For contributors:** a small script sets up the scene and checks that it still works. A build you make yourself now remembers which commit it came from, and so does its performance log.

## What players need to do

Nothing.

## Known issues

- It has only been tried on one PC, with a camera that doesn't move.
- The benchmark will end at the title screen without saving, so save your game before you start it.
- Results from different saves shouldn't be compared: your hero, your dog and how far you are in the story can change the numbers.
