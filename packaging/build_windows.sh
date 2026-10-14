#!/usr/bin/env bash
# Baut die Windows-Fassung, ab Windows 7:
#   dist/OpenBoardgames-windows-x86_64.zip   64 Bit
#   dist/OpenBoardgames-windows-x86.zip      32 Bit, fuer aeltere Rechner
#
#   packaging/build_windows.sh              # beide, im Ubuntu-24.04-Container (podman/docker) mit MinGW-w64
#   packaging/build_windows.sh --64         # nur 64 Bit
#   packaging/build_windows.sh --32         # nur 32 Bit
#   packaging/build_windows.sh --native     # mit dem MinGW-w64 des Hosts
#   packaging/build_windows.sh --icon       # vorher das Symbol aus assets/icon.png neu erzeugen (Python mit Pillow)
#
# Jedes Archiv enthaelt einen Ordner mit OpenBoardgames.exe und assets/; er laeuft
# von jedem Ort ohne Installation. Umgebungsvariable JOBS steuert die Parallelitaet.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
JOBS="${JOBS:-4}"
NATIVE=0
ARCHS=()
for a in "$@"; do
    case "$a" in
        --native) NATIVE=1 ;;
        --64) ARCHS+=(x86_64) ;;
        --32) ARCHS+=(i686) ;;
        --icon) python3 -c "
from PIL import Image
im = Image.open('$ROOT/assets/icon.png').convert('RGBA')
im.save('$ROOT/packaging/windows/openboardgames.ico', sizes=[(s, s) for s in (16, 24, 32, 48, 64, 128, 256)])" ;;
        *) echo "Unbekannte Option: $a" >&2; exit 1 ;;
    esac
done
[[ ${#ARCHS[@]} == 0 ]] && ARCHS=(x86_64 i686)

builddir() { [[ $1 == x86_64 ]] && echo build-windows || echo "build-windows-$1"; }
zipname() { [[ $1 == x86_64 ]] && echo OpenBoardgames-windows-x86_64.zip || echo OpenBoardgames-windows-x86.zip; }

# Befehle fuer eine Architektur; laufen im Container unter /src oder nativ im Projekt
script() {
    local root="$1" arch build
    for arch in "${ARCHS[@]}"; do
        build="$root/$(builddir "$arch")"
        echo "cmake -S '$root' -B '$build' -DCMAKE_BUILD_TYPE=Release -DMINGW_ARCH=$arch" \
             "-DCMAKE_TOOLCHAIN_FILE='$root/packaging/windows/mingw-w64.cmake'"
        echo "cmake --build '$build' -j$JOBS --target openboardgames"
        echo "$arch-w64-mingw32-strip '$build/OpenBoardgames.exe'"
    done
}

if [[ $NATIVE == 1 ]]; then
    bash -euc "$(script "$ROOT")"
else
    ENGINE="$(command -v podman || command -v docker || true)"
    [[ -z "$ENGINE" ]] && { echo "Kein podman/docker gefunden; mit --native baut der Host." >&2; exit 1; }
    PACKAGES=""
    for arch in "${ARCHS[@]}"; do PACKAGES+=" g++-mingw-w64-${arch//_/-}-posix"; done
    # rootless podman: Container-root ist der eigene User; bei docker Besitz danach zurueckgeben
    FIXOWNER=""
    [[ "$(basename "$ENGINE")" == docker ]] && FIXOWNER="chown -R $(id -u):$(id -g) /src/build-windows*"
    "$ENGINE" run --rm -v "$ROOT":/src:Z -w /src -e FIXOWNER="$FIXOWNER" \
        docker.io/library/ubuntu:24.04 bash -euc "
        export DEBIAN_FRONTEND=noninteractive
        apt-get update -qq
        apt-get install -y -qq --no-install-recommends $PACKAGES cmake make ca-certificates git >/dev/null
        $(script /src)
        if [ -n \"\$FIXOWNER\" ]; then \$FIXOWNER; fi"
fi

mkdir -p "$ROOT/dist"
for arch in "${ARCHS[@]}"; do
    BUILD="$ROOT/$(builddir "$arch")"
    STAGE="$BUILD/OpenBoardgames"
    rm -rf "$STAGE"
    mkdir -p "$STAGE"
    cp "$BUILD/OpenBoardgames.exe" "$STAGE/"
    cp -r "$ROOT/assets" "$STAGE/assets"
    OUT="$ROOT/dist/$(zipname "$arch")"
    rm -f "$OUT"
    (cd "$BUILD" && zip -qr "$OUT" OpenBoardgames)
    echo "Fertig: $OUT"
done
