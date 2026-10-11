# 3D Schach

Netzwerkfähiges 3D-Schachspiel in C++20 mit [raylib](https://www.raylib.com/). Die Assets entstehen per Skript in Blender, die Oberfläche ist im halbtransparenten Popup-Stil von Neverball gehalten.

## Features

- **Spielmodi:** zwei Spieler am selben Rechner, gegen den Computer (5 Stufen von Anfänger bis Meister) oder über das Netzwerk (TCP, IPv4/IPv6)
- **Vollständige Regeln:** Rochade, en passant, Umwandlung mit Auswahl, Schach/Matt/Patt, 50-Züge-Regel, dreifache Wiederholung, ungenügendes Material
- **Bedenkzeiten:** ohne Uhr, Bullet, Blitz, Schnellschach, Klassisch (mit Inkrement)
- **Netzwerkspiel:** Chat, Remisangebot, Aufgabe, Revanche mit Farbwechsel, Verbindungsüberwachung
- **Darstellung:** Spiegelungen im Brett, weiche Schatten, Zug-Animationen, 4 Brett- und 4 Figuren-Designs
- **Bedienung:** Menüs per Maus und Tastatur, Zugliste mit Figurensymbolen, Zug zurücknehmen, PGN-Export nach `~/chess3d-partien/`
- Einstellungen werden in `~/.config/chess3d/settings.ini` gespeichert

## Bauen

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j4
./build/chess3d
ctest --test-dir build          # Perft-Tests des Zuggenerators + KI-Tests
```

raylib 5.5 wird beim Konfigurieren automatisch heruntergeladen und statisch gelinkt.

## AppImage

```sh
packaging/build_appimage.sh            # baut im Ubuntu-22.04-Container (podman/docker), läuft ab glibc 2.35
packaging/build_appimage.sh --native   # ohne Container, mit dem Host-Compiler
packaging/build_appimage.sh --assets   # vorher Modelle und Icon mit Blender neu erzeugen
```

Ergebnis: `dist/Chess3D-x86_64.AppImage`

## Assets

`blender/make_assets.py` erzeugt alle Figuren (Staunton-Stil), den Brettrahmen und das Icon:

```sh
blender --background --factory-startup --python blender/make_assets.py -- .
```

Der Font ist DejaVu Sans Bold (siehe `assets/fonts/DejaVu-LICENSE.txt`).

## Steuerung

| Eingabe | Aktion |
|---|---|
| Linksklick / Ziehen | Figur wählen und ziehen |
| Rechte oder mittlere Maustaste, Pfeiltasten, WASD | Kamera drehen |
| Mausrad, Bild↑/↓ | Zoom |
| F / C | Brett drehen / Kamera zurücksetzen |
| U, Strg+Z | Zug zurücknehmen (nicht im Netzwerkspiel) |
| M | Zugliste ein/aus |
| Enter, T | Chat (Netzwerk) |
| Esc | Menü |

## Netzwerkprotokoll

Zeilenbasiert über TCP, Standard-Port 5555. Die Beschreibung steht in `src/net.hpp`. Empfangene Züge werden immer auf Legalität geprüft.

## Projektstruktur

```
src/chess.*     Regeln, Zuggenerator, SAN/PGN
src/ai.*        Alpha-Beta-Suche (PVS, TT, Quiescence) im Hintergrund-Thread
src/net.*       nicht-blockierende TCP-Verbindung
src/render.*    3D-Szene, Shader, Spiegelungen, Animationen, Kamera
src/gui.*       Neverball-artige Sofortmodus-GUI
src/main.cpp    Bildschirme, Spielablauf, HUD
```

Entwicklerhilfe: `chess3d --scene <menu|game|pause|mate|promo|settings|network|host|join> --shot bild.png [--frames N]` rendert eine Szene im versteckten Fenster und speichert einen Screenshot.
