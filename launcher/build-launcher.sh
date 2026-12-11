#!/usr/bin/env bash
# Build the Linux launcher (the Avalonia port of launcher/Fable2.Launcher,
# mirroring launcher/build-launcher.cmd).
#
# Usage:
#   build-launcher.sh                self-contained: bundles the .NET 8 runtime,
#                                    the executable needs no .NET install
#   build-launcher.sh dev            framework-dependent: small and fast, but
#                                    needs the .NET 8 runtime on the machine
#   build-launcher.sh framework-dependent   (same as dev)
#
# The result is a double-clickable Fable2Launcher executable in
# out/tests/launcher-build — the same output folder the Windows launcher
# publishes to. Move it next to the fable_2 build (by hand or with a package
# command) and it manages that folder: like the Windows launcher, it defaults
# to its own folder as the game location.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
PROJECT="$ROOT/launcher/Fable2.Launcher.Avalonia/Fable2.Launcher.Avalonia.csproj"
OUTPUT="$ROOT/out/tests/launcher-build"

MODE="${1:-self-contained}"
SELF_CONTAINED=true
case "$MODE" in
    self-contained) ;;
    dev|framework-dependent) SELF_CONTAINED=false ;;
    *) echo "Error: unknown mode '$MODE' (use self-contained, dev or framework-dependent)." >&2; exit 1 ;;
esac

# dotnet on PATH, else the user-level install (the dotnet-install script puts
# it in ~/.dotnet; see Linux.md).
if command -v dotnet >/dev/null 2>&1; then
    DOTNET=dotnet
elif [ -x "$HOME/.dotnet/dotnet" ]; then
    DOTNET="$HOME/.dotnet/dotnet"
else
    echo "Error: dotnet 8 SDK not found." >&2
    echo "  Fedora:   dnf install dotnet-sdk-8.0" >&2
    echo "  Ubuntu:   apt install dotnet-sdk-8.0" >&2
    echo "  or run https://dot.net/v1/dotnet-install.sh (installs into ~/.dotnet)." >&2
    exit 1
fi

# The publish overwrites the executable, and Linux refuses to write to a
# running one (ETXTBSY, "Text file busy"), so stop a running instance first.
if pgrep -x Fable2Launcher >/dev/null 2>&1; then
    echo "Stopping the running Fable2Launcher so the publish can overwrite it..."
    pkill -x Fable2Launcher || true
    sleep 1
fi

if [ "$SELF_CONTAINED" = true ]; then
    "$DOTNET" publish "$PROJECT" -c Release -r linux-x64 --self-contained true \
        -p:PublishSingleFile=true -p:IncludeNativeLibrariesForSelfExtract=true \
        -o "$OUTPUT"
else
    "$DOTNET" publish "$PROJECT" -c Release -r linux-x64 --self-contained false \
        -p:PublishSingleFile=true \
        -o "$OUTPUT"
fi

echo "Launcher built: $OUTPUT/Fable2Launcher"