# Release white-screen startup delay: overview

**Status:** merged · **Commits:** 3cd2ad3 (#287), SDK 62d4f25 (rexglue-sdk#57) · **Last checked against:** a6ba107

## What players saw

On Linux, the normal Release build opened a white window at startup and kept
it for 10-40 seconds before the first video or menu appeared. The Debug and
the profiler builds showed real content after a couple of seconds, so the
game looked "stuck" only in the Release build.

## What caused it

The white screen is the game's boot phase before the first video. The runtime
library (the SDK's `librexruntime.so`) decides how fast that phase ends, and
the compiler's **inlining** optimisation — on in the Release runtime, off in
the Debug runtime — slowed it down: the same game binary started in 2-4
seconds with the Debug runtime and took 10-40+ seconds with the Release one.
It was not the settings, the shader cache, the window size or the GPU backend;
it was inlining in two of the runtime's libraries.

## What's different now

On SDK 0.10 those two libraries (`rexcore`, `rexruntime`) are built with `-O3` but
without inlining, on clang. The Release build starts its first video in 1-6 seconds,
like the Debug build, and the window shows content right away.
SDK 0.15 doesn't have this delay, so there the libraries are built as usual.

A follow-up removed the last white flash: while the game boots it hands the
host blank (not-yet-drawn) frames, and on NVIDIA those read back white, so the
window flashed white for a fraction of a second before the first real frame.
The host now shows its black clear until the game has actually drawn something.
What is left at startup is the game's own content: its first frame fades in
from white over about half a second, and the Lionhead logo video is white by
design (`[patches] skip_intro_videos` skips the boot logo videos).

The startup work that is not needed for the first frames — building the
keyboard-prompt textures and the pub-game movies — now happens on a background
thread while the engine initializes, so the first content appears roughly
0.2 seconds sooner.

## What players need to do

Nothing.
