# Vulkan presentation recovery after an invalid swapchain: overview

**Status:** merged, not tested in game: [rexglue-sdk#61](https://github.com/himdo/rexglue-sdk/pull/61), in `master` since #318 moved the submodule to e85f09f · **Commits:** SDK e4d97b4 (rexglue-sdk#61), pin in 779aa24 (#318) · **Last checked against:** 779aa24

## What players saw

With the Vulkan graphics mode, the window can lose its connection to the
screen. This happens when you minimize and restore, alt-tab out of
fullscreen, change the resolution, or when a monitor sleeps or is
unplugged. The game then has to rebuild that connection before it can show
anything again. Sometimes it didn't, and the window stayed frozen on the last
picture (or black) until you resized it or minimized and restored it again.
The D3D12 mode isn't affected.

## What caused it

When a picture couldn't be shown, the game didn't reconnect right away. It
waited for one more redraw request. If that request didn't get through,
nothing else asked again, so the window just sat there.

## What's different now

The game reconnects as soon as a picture is dropped, and then shows the
picture that was missed. If the window can't be drawn to yet (for example
while it is minimized), it reconnects when the window comes back, as before.

## What players need to do

Nothing.

## Known issues

Not tested in the game yet. Based on work by NSA88 in
[#301](https://github.com/himdo/Fable-2-Recomp/pull/301).
