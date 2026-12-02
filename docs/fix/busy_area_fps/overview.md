# Low FPS in large or busy outdoor areas: overview

**Status:** no commit yet (research only) · **Commits:** none · **Last checked against:** 57dfcbf

## What players saw

Indoors the game runs well, but in big or busy outdoor places such as Oakfield and Bower Lake the frame rate drops and the game stutters. Players with older processors notice it most.

**How much it hurts:** annoying. The game stays playable.

## What caused it

Not confirmed. The likely reason is that busy areas have many more people and creatures for the game to think about each frame, and that work runs on the processor. Processors that are slower per core feel it most.

## What's different now

Nothing yet. The next step is to measure where the time goes in those areas.

## What players need to do

- **Workaround:** lowering the internal render scale won't help much if the processor is the limit. Turning off High Tick Rate may help. On hybrid Intel processors, try the Prefer Performance Cores option (`[perf] prefer_performance_cores`).
- **You can help by saying:** your processor, graphics card and render scale, and your FPS indoors compared with a busy area.
