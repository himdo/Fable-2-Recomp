# In-game benchmark: overview

**Status:** in progress; works in the game (branch `feature/benchmark-menu`, on top of `feature/benchmark-npc-test` and `feature/benchmark-bowerstone`) · **Commits:** bb79306 (research), adbb4dc (results and commit stamp), f0d5a65 (the run), 53b665e (Bowerstone Market), 9436183 (the test with people), adca002 (limits), 4d62c11 (window size), c6d44b2 (menu) · **Last checked against:** adca002

## What it will do

You start the benchmark from the game. It plays the same short scene every time and then shows a table with your result, the previous result and the difference. That way you can change a setting, run it again and see whether it helped.

There will be two kinds of test:

- **Flying tours** show only the scenery. The camera flies through a town at noon, with everybody gone and the world standing still. **Bowerstone Market** is the first: from the city gate, past the clock tower and into the tavern.
- **A test with people** starts in an empty lane and brings in five guards at a time, up to twenty, to show what a crowd costs. Each step is measured twice: with the world standing still, and with the world moving. It takes a little over five minutes.

During a run, text at the top of the screen says what is happening. Your controls are off, and Escape or Start stops the run. Leave the window alone too: when it changes size, the run doesn't count.

**Benchmark** is in the main menu, under **Options**. Choose a test, load a save, and the test starts by itself. It ends at the title screen, where the results open: your result, the previous one and the difference. Nothing is saved.

Developers can also start both from the console, with a save loaded: `f2 bench run market` and `f2 bench run crowd`.

## What we found

- **There is a good scene for it.** Towns are never the same twice, because people walk around as they like. Memory Lane, a quiet area behind a demon door, has nobody in it, so the benchmark can place its own people there.
- **The results repeat.** The game was restarted eight times on one PC. The average FPS stayed within 2% for the frozen part and within 3% for the living part.
- **The Bowerstone Market tour repeats even better.** Over five restarts the average FPS stayed within 0.6%. Two runs from an hour earlier were 3% slower for a reason we don't know, so run the "before" and "after" shortly after each other.
- **Small differences mean little.** Below about 3% is noise. Twice, in about 25 launches on one PC, the game ran about 6% faster for no reason we could find. So up to 8% the benchmark asks you to restart the game and run it again.
- **Towns can join in when they are empty.** The game can clear Bowerstone Market of people, and the empty town square gave the same FPS after a restart. That made the flying tours possible.
- **Twenty guards cost about 12% of the FPS** on one PC when the world stands still, and about 17% when it moves. That cost was nearly the same after each of five restarts.
- **It works on an AMD card too.** A second, faster PC (Core Ultra 7 270K Plus and RX 9070 XT) ran both tests five times without problems. It was 2 to 2.7 times as fast as the first (i5-8600K and GTX 1080 Ti): 110 against 55 FPS in Bowerstone Market. Its runs differed a little more from each other, but never by more than the 8% above.
- **Your save is safe.** Saving is switched off during the test and works again afterwards.

## What's different now

- **For players:** the main menu has a new item, Options, with Benchmark in it.
- **For contributors:** `f2 bench run market` and `f2 bench run crowd` play a test and also print the result. A small script sets up the scene and checks that it still works. A build you make yourself now remembers which commit it came from, and so does its performance log.

## What players need to do

Nothing.

## Known issues

- It has only been tried on two PCs, both with Windows and D3D12. Vulkan and Linux haven't been tried.
- The benchmark will end at the title screen without saving, so save your game before you start it.
- Always use the same save. With another hero, the average FPS changed by 3% to 8%, and the benchmark doesn't notice that it was a different one.
