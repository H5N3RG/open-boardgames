#!/usr/bin/env bash
# Baut dist/OpenBoardgames-windows-x86_64.zip (64 Bit, ab Windows 10)
#
#   packaging/build_windows.sh              # im Ubuntu-24.04-Container (podman/docker) mit MinGW-w64
#   packaging/build_windows.sh --native     # mit dem MinGW-w64 des Hosts
#   packaging/build_windows.sh --icon       # vorher das Symbol aus assets/icon.png neu erzeugen (Python mit Pillow)
#
# Das Archiv enthaelt einen Ordner mit OpenBoardgames.exe und assets/; er laeuft
# von jedem Ort ohne Installation. Umgebungsvariable JOBS steuert die Parallelitaet.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
JOBS="${JOBS:-4}"
NATIVE=0
for a in "$@"; do
    case "$a" in
        --native) NATIVE=1 ;;
        --icon) python3 -c "
from PIL import Image
im = Image.open('$ROOT/assets/icon.png').convert('RGBA')
im.save('$ROOT/packaging/windows/openboardgames.ico', sizes=[(s, s) for s in (16, 24, 32, 48, 64, 128, 256)])" ;;
        *) echo "Unbekannte Option: $a" >&2; exit 1 ;;
    esac
done

BUILD="$ROOT/build-windows"
CONFIGURE=(cmake -S "$ROOT" -B "$BUILD" -DCMAKE_BUILD_TYPE=Release
           -DCMAKE_TOOLCHAIN_FILE="$ROOT/packaging/windows/mingw-w64.cmake")
if [[ $NATIVE == 1 ]]; then
    "${CONFIGURE[@]}"
    cmake --build "$BUILD" -j"$JOBS" --target openboardgames
else
    ENGINE="$(command -v podman || command -v docker || true)"
    [[ -z "$ENGINE" ]] && { echo "Kein podman/docker gefunden; mit --native baut der Host." >&2; exit 1; }
    # rootless podman: Container-root ist der eigene User; bei docker Besitz danach zurueckgeben
    FIXOWNER=""
    [[ "$(basename "$ENGINE")" == docker ]] && FIXOWNER="chown -R $(id -u):$(id -g) /src/build-windows"
    "$ENGINE" run --rm -v "$ROOT":/src:Z -w /src -e JOBS="$JOBS" -e FIXOWNER="$FIXOWNER" \
        docker.io/library/ubuntu:24.04 bash -euc '
        export DEBIAN_FRONTEND=noninteractive
        apt-get update -qq
        apt-get install -y -qq --no-install-recommends g++-mingw-w64-x86-64-posix cmake make ca-certificates git >/dev/null
        cmake -S /src -B /src/build-windows -DCMAKE_BUILD_TYPE=Release \
            -DCMAKE_TOOLCHAIN_FILE=/src/packaging/windows/mingw-w64.cmake
        cmake --build /src/build-windows -j"$JOBS" --target openboardgames
        x86_64-w64-mingw32-strip /src/build-windows/OpenBoardgames.exe
        if [ -n "$FIXOWNER" ]; then $FIXOWNER; fi'
fi

STAGE="$BUILD/OpenBoardgames"
rm -rf "$STAGE"
mkdir -p "$STAGE"
cp "$BUILD/OpenBoardgames.exe" "$STAGE/"
cp -r "$ROOT/assets" "$STAGE/assets"
mkdir -p "$ROOT/dist"
OUT="$ROOT/dist/OpenBoardgames-windows-x86_64.zip"
rm -f "$OUT"
(cd "$BUILD" && zip -qr "$OUT" OpenBoardgames)
echo "Fertig: $OUT"
