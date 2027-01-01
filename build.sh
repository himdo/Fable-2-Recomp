#!/usr/bin/env bash
# Build the Fable 2 ReXGlue project on Linux (x86-64).
#
# Toolchain: clang 20 + lld + Ninja + CMake. The ReXGlue SDK (runtime, Vulkan GPU
# plugin and codegen tool) is built from the pinned source submodule
# (thirdparty/rexglue-sdk) as part of this build.
#
# Usage:
#   ./build.sh                 build the full recompiled executable (Release)
#   ./build.sh -debug [t]      build as Debug instead of Release
#   ./build.sh -clean          wipe the build dir for the config
#   ./build.sh fable_2_profiler  Release (-O3) + symbols and frame pointers,
#                              for profilers (mirrors build.cmd fable_2_profiler)
#   ./build.sh launcher        build the launcher (self-contained by default;
#                              needs only the .NET SDK, like build.cmd launcher)
#   ./build.sh launcher-dev    build the small framework-dependent launcher
#   ./build.sh package         Release + the launcher + the release archives in
#                              out/dist (mirrors build.cmd package)
#   ./build.sh <target>        build any other CMake target
#
# Needs default.xex in the project root (see README "How to extract").
# Compilers are taken from PATH (clang++-20 / clang++), or from a local
# unpacked toolchain under out/tooling/llvm20 when none is installed.
set -euo pipefail
cd "$(dirname "$0")"
ROOT="$PWD"

CONFIG=Release
TARGET=fable_2
CLEAN=0
LAUNCHER_MODE=
PROFILER=0
PACKAGE=0
for arg in "$@"; do
    case "$arg" in
        -debug|-d) CONFIG=Debug ;;
        -release|-r) CONFIG=Release ;;
        -clean|-c) CLEAN=1 ;;
        launcher) LAUNCHER_MODE=self-contained ;;
        launcher-dev) LAUNCHER_MODE=framework-dependent ;;
        fable_2_profiler) PROFILER=1; TARGET=fable_2 ;;
        package) PACKAGE=1 ;;
        *) TARGET="$arg" ;;
    esac
done

# The launcher only needs the .NET SDK, not the much larger C++ toolchain
# (mirrors build.cmd launcher / launcher-dev). Self-contained is the default
# so the published executable needs no .NET install.
if [ -n "$LAUNCHER_MODE" ]; then
    exec "$ROOT/launcher/build-launcher.sh" "$LAUNCHER_MODE"
fi
PRESET="linux-amd64-$(echo "$CONFIG" | tr '[:upper:]' '[:lower:]')"
if [ "$PROFILER" = 1 ]; then
    # Profiler build (mirrors the win-amd64-release-profiling preset):
    # Release (-O3 -DNDEBUG) + symbols + frame pointers for clean profiler
    # stacks. NO_PE_CLEAN is a Windows-only option but passed for parity.
    PRESET="linux-amd64-release-profiling"
fi
BUILD="$ROOT/out/build/$PRESET"

if [ "$CLEAN" = 1 ]; then
    rm -rf "$BUILD"
    echo "Cleaned $BUILD"
    exit 0
fi

# Clang: prefer one on PATH, else the local unpacked packages.
LOCAL_LLVM="$ROOT/out/tooling/llvm20/usr"
if command -v clang++-20 >/dev/null; then
    CC=clang-20 CXX=clang++-20
elif command -v clang++ >/dev/null; then
    CC=clang CXX=clang++
elif [ -x "$LOCAL_LLVM/lib/llvm-20/bin/clang++" ]; then
    CC="$LOCAL_LLVM/lib/llvm-20/bin/clang" CXX="$LOCAL_LLVM/lib/llvm-20/bin/clang++"
    export LD_LIBRARY_PATH="$LOCAL_LLVM/lib/x86_64-linux-gnu:$LOCAL_LLVM/lib/llvm-20/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
else
    echo "Error: clang not found. Install clang 20 and lld" \
         "(Debian/Ubuntu: apt install clang-20 lld-20;" \
         "Fedora: dnf install clang20 lld20; Arch: pacman -S clang lld)." >&2
    exit 1
fi
if ! command -v ninja >/dev/null; then
    if [ -x "$ROOT/out/tooling/bin/ninja" ]; then
        export PATH="$ROOT/out/tooling/bin:$PATH"
    else
        echo "Error: ninja not found. Install it (Debian/Ubuntu/Fedora:" \
             "ninja-build; Arch: ninja)." >&2
        exit 1
    fi
fi

# Optional locally unpacked -dev packages (for machines without root access;
# the normal route is installing the X11 xcb and XScrnSaver dev packages).
LOCAL_PC="$ROOT/out/tooling/sysdeps/usr/lib/x86_64-linux-gnu/pkgconfig"
if [ -d "$LOCAL_PC" ]; then
    export PKG_CONFIG_PATH="$LOCAL_PC${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}"
    export LIBRARY_PATH="$(dirname "$LOCAL_PC")${LIBRARY_PATH:+:$LIBRARY_PATH}"
fi

if [ ! -f "$ROOT/default.xex" ]; then
    echo "Error: default.xex not found in $ROOT (see README \"How to extract\")." >&2
    exit 1
fi

# Pinned SDK source + its dependencies. The Linux fixes live in the SDK fork
# itself (himdo/rexglue-sdk), so the tree is used as pinned; the prepare step
# only fetches the SDK's submodules and is a quick no-op once they are there.
SDKSRC="$ROOT/thirdparty/rexglue-sdk"
if [ ! -f "$SDKSRC/CMakeLists.txt" ]; then
    git submodule update --init thirdparty/rexglue-sdk
fi
python3 "$ROOT/tools/prepare_runtime_sdk.py" "$SDKSRC"

# SDL3 treats the X11 screensaver extension as required when X11 is enabled;
# it only inhibits the screensaver, so build without it when the XScrnSaver
# headers are not installed instead of failing the configure.
SDL_ARGS=()
if [ ! -f /usr/include/X11/extensions/scrnsaver.h ]; then
    SDL_ARGS+=(-DSDL_X11_XSCRNSAVER=OFF)
fi

EXTRA_ARGS=()
if [ "$PROFILER" = 1 ]; then
    EXTRA_ARGS+=(
        -DCMAKE_CXX_FLAGS_RELEASE="-O3 -DNDEBUG -g" -DCMAKE_C_FLAGS_RELEASE="-O3 -DNDEBUG -g" \
        -DFABLE2_PROFILER_FRIENDLY=ON -DFABLE2_NO_PE_CLEAN=ON
    )
fi

configure() {
    cmake -S "$ROOT" -B "$BUILD" -G Ninja \
        -DCMAKE_BUILD_TYPE="$CONFIG" \
        -DCMAKE_C_COMPILER="$CC" -DCMAKE_CXX_COMPILER="$CXX" \
        -DCMAKE_C_FLAGS="-march=x86-64-v2" -DCMAKE_CXX_FLAGS="-march=x86-64-v2" \
        -DREXSDK_DIR="$SDKSRC" \
        -DREXGLUE_ENABLE_TRACY=OFF -DREXGLUE_BUILD_TESTS=OFF \
        "${EXTRA_ARGS[@]}" \
        "${SDL_ARGS[@]}"
}

# A build folder of SDK 0.10 has spdlog settings saved that SDK 0.15 refuses.
# Only the cache goes: the folder also holds the player's saves and settings.
if grep -qs "SPDLOG_FMT_EXTERNAL:BOOL=ON" "$BUILD/CMakeCache.txt"; then
    rm "$BUILD/CMakeCache.txt"
fi
configure
# The recompiled sources are only known to CMake once codegen has run, so on a
# fresh tree this build generates them first and then configures again by itself.
cmake --build "$BUILD" --target "$TARGET"

# The player release (mirrors build.cmd package): the game above, the launcher
# next to it, then the archives. Linux ships the folder twice, as a .tar.gz and
# as an AppImage, which is what RecompLauncher asks for; the AppImage needs
# appimagetool and is skipped with a note when the machine has no copy of it.
if [ "$PACKAGE" = 1 ]; then
    "$ROOT/launcher/build-launcher.sh" self-contained
    python3 "$ROOT/tools/package_release.py" --platform linux
fi
