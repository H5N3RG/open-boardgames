#!/usr/bin/env bash
# Baut dist/OpenBoardgames-x86_64.AppImage
#
#   packaging/build_appimage.sh              # Binary im Ubuntu-22.04-Container (podman/docker) bauen
#                                            #   -> laeuft auf allen Distros mit glibc >= 2.35
#   packaging/build_appimage.sh --native     # mit dem Compiler des Hosts bauen (nur fuer gleich neue Systeme)
#   packaging/build_appimage.sh --assets     # Modelle & Icon vorher mit Blender neu erzeugen
#
# Umgebungsvariable JOBS steuert die Parallelitaet (Standard 4).
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
TOOLS="$ROOT/packaging/tools"
JOBS="${JOBS:-4}"
NATIVE=0
for a in "$@"; do
    case "$a" in
        --native) NATIVE=1 ;;
        # das Icon verwendet die Assets der Spiele und kommt deshalb zuletzt
        --assets) for s in "$ROOT"/blender/make_*_assets.py "$ROOT"/blender/make_icon.py; do blender --background --factory-startup --python "$s" -- "$ROOT"; done ;;
        *) echo "Unbekannte Option: $a" >&2; exit 1 ;;
    esac
done

ENGINE=""
if [[ $NATIVE == 0 ]]; then
    ENGINE="$(command -v podman || command -v docker || true)"
    [[ -z "$ENGINE" ]] && { echo "Kein podman/docker gefunden – baue nativ."; NATIVE=1; }
fi

if [[ $NATIVE == 1 ]]; then
    BUILD="$ROOT/build-release"
    cmake -S "$ROOT" -B "$BUILD" -DCMAKE_BUILD_TYPE=Release
    cmake --build "$BUILD" -j"$JOBS" --target openboardgames
else
    BUILD="$ROOT/build-portable"
    # rootless podman: Container-root ist der eigene User; bei docker Besitz danach zurueckgeben
    FIXOWNER=""
    [[ "$(basename "$ENGINE")" == docker ]] && FIXOWNER="chown -R $(id -u):$(id -g) /src/build-portable"
    "$ENGINE" run --rm -v "$ROOT":/src:Z -w /src -e JOBS="$JOBS" -e FIXOWNER="$FIXOWNER" \
        docker.io/library/ubuntu:22.04 bash -euc '
        export DEBIAN_FRONTEND=noninteractive
        apt-get update -qq
        apt-get install -y -qq --no-install-recommends build-essential cmake ca-certificates git \
            libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libgl-dev >/dev/null
        cmake -S /src -B /src/build-portable -DCMAKE_BUILD_TYPE=Release
        cmake --build /src/build-portable -j"$JOBS" --target openboardgames
        if [ -n "$FIXOWNER" ]; then $FIXOWNER; fi'
fi

APPDIR="$BUILD/AppDir"
rm -rf "$APPDIR"
install -Dm755 "$BUILD/openboardgames" "$APPDIR/usr/bin/openboardgames"
strip "$APPDIR/usr/bin/openboardgames"
mkdir -p "$APPDIR/usr/share/openboardgames"
cp -r "$ROOT/assets/." "$APPDIR/usr/share/openboardgames/"
install -Dm755 "$ROOT/packaging/AppRun" "$APPDIR/AppRun"
install -Dm644 "$ROOT/packaging/openboardgames.desktop" "$APPDIR/openboardgames.desktop"
install -Dm644 "$ROOT/packaging/openboardgames.desktop" "$APPDIR/usr/share/applications/openboardgames.desktop"
install -Dm644 "$ROOT/assets/icon.png" "$APPDIR/openboardgames.png"
install -Dm644 "$ROOT/assets/icon.png" "$APPDIR/usr/share/icons/hicolor/256x256/apps/openboardgames.png"

mkdir -p "$TOOLS"
TOOL="$TOOLS/appimagetool-x86_64.AppImage"
if [[ ! -x "$TOOL" ]]; then
    curl -fL -o "$TOOL" https://github.com/AppImage/appimagetool/releases/download/continuous/appimagetool-x86_64.AppImage
    chmod +x "$TOOL"
fi
mkdir -p "$ROOT/dist"
ARCH=x86_64 "$TOOL" --no-appstream "$APPDIR" "$ROOT/dist/OpenBoardgames-x86_64.AppImage" >/dev/null
echo "glibc-Mindestversion: $(objdump -T "$APPDIR/usr/bin/openboardgames" | grep -oE 'GLIBC_[0-9.]+' | sort -V | tail -1)"
echo "Fertig: $ROOT/dist/OpenBoardgames-x86_64.AppImage"
