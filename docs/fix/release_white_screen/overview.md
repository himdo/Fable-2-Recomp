# Release white-screen startup delay: overview

**Status:** open (branch fix/linux-wayland-whitescreen; SDK branch fix/release-white-screen) · **Last checked against:** a6ba107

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

Those two libraries (`rexcore`, `rexruntime`) now build with `-O3` but without
inlining, on clang. The Release build starts its first video in 1-6 seconds,
like the Debug build, and the window shows content right away.

## What players need to do

Nothing.
