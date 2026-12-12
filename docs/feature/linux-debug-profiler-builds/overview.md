# Linux Debug and profiler builds: overview

**Status:** open (branch fix/linux-wayland-whitescreen; SDK branch fix/release-white-screen) · **Last checked against:** a6ba107

## What players saw

Linux could only build the game in Release. The Debug build crashed about a
second after starting, and there was no profiler build at all.

## What's different now

`./build.sh -debug` builds and runs the Debug build (with the remote-control
server the Debug builds use for automated input), and
`./build.sh fable_2_profiler` builds the Release+symbols profiler build in its
own directory, mirroring what `build.cmd` does on Windows. The Debug build's
startup crash is fixed (its memory-state sampler read unmapped memory on
Linux), and its JSON input parser and remote-control server now compile with
the Linux toolchain.

## What players need to do

Nothing — unless they want to build on Linux and would like the Debug build
to be the default there, in which case use `./build.sh -debug`.
