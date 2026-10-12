# Open Boardgames

Native, quelloffene Brettspielsammlung in C++20 mit [raylib](https://www.raylib.com/): eine Anwendung, eine Oberfläche, mehrere Spiele. Die Spiele teilen sich das Dach, nicht die Engine – Ziele und Leitlinien stehen in [`ROADMAP.md`](ROADMAP.md). Erstes Spiel ist **Schach** in 3D; die Oberfläche ist im halbtransparenten Popup-Stil von Neverball gehalten, die Assets entstehen per Skript in Blender.

## Schach

- **Spielmodi:** zwei Spieler am selben Rechner, gegen den Computer (5 Stufen von Anfänger bis Meister) oder über das Netzwerk (TCP, IPv4/IPv6)
- **Vollständige Regeln:** Rochade, en passant, Umwandlung mit Auswahl, Schach/Matt/Patt, 50-Züge-Regel, dreifache Wiederholung, ungenügendes Material
- **Bedenkzeiten:** ohne Uhr, Bullet, Blitz, Schnellschach, Klassisch (mit Inkrement)
- **Netzwerkspiel:** Chat, Remisangebot, Aufgabe, Revanche mit Farbwechsel, Verbindungsüberwachung
- **Darstellung:** Spiegelungen im Brett, weiche Schatten, Zug-Animationen, 4 Brett- und 4 Figuren-Designs
- **Bedienung:** Menüs per Maus und Tastatur, Zugliste mit Figurensymbolen, Zug zurücknehmen, PGN-Export nach `~/.local/share/openboardgames/games/chess/partien/`
- Einstellungen: `~/.config/openboardgames/settings.ini` (Anwendung) und `~/.config/openboardgames/games/chess/settings.ini` (Schach); vorhandene chess3d-Einstellungen werden beim ersten Start übernommen

## Bauen

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j4
./build/openboardgames
ctest --test-dir build          # Perft-Tests des Zuggenerators + KI-Tests
```

raylib 5.5 wird beim Konfigurieren automatisch heruntergeladen und statisch gelinkt.

## AppImage

```sh
packaging/build_appimage.sh            # baut im Ubuntu-22.04-Container (podman/docker), läuft ab glibc 2.35
packaging/build_appimage.sh --native   # ohne Container, mit dem Host-Compiler
packaging/build_appimage.sh --assets   # vorher Modelle und Icon mit Blender neu erzeugen
```

Ergebnis: `dist/OpenBoardgames-x86_64.AppImage`

## Android

Unter `android/` liegt der bisherige, eigenständige Android-Port des reinen Schachspiels (eigene Kopie der Quellen, Stand vor dem Umbau zur Sammlung; siehe `android/TASK.md`). Er wird neu aufgebaut, sobald die Linux-Fassung der Sammlung steht, und dann aus derselben Basis gebaut wie der Desktop.

## Assets

`blender/make_assets.py` erzeugt alle Figuren (Staunton-Stil), den Brettrahmen und das Icon:

```sh
blender --background --factory-startup --python blender/make_assets.py -- .
```

Der Font ist DejaVu Sans Bold (siehe `assets/fonts/DejaVu-LICENSE.txt`).

## Steuerung (Schach)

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

## Netzwerkprotokoll (Schach)

Zeilenbasiert über TCP, Standard-Port 5555. Die Beschreibung steht in `src/games/chess/protocol.hpp`; alle Clients müssen dieselbe Protokollversion sprechen. Empfangene Züge werden immer auf Legalität geprüft.

## Projektstruktur

```
src/main.cpp              Programmstart
src/shell/                Anwendung: Fenster, Spielauswahl, Einstellungen, Dialoge, Meldungen
  game_module.hpp         Vertrag zwischen Anwendung und Spiel (Lebenszyklus, Einstellungsreiter)
  shell.*                 Hauptschleife, Spielauswahl, Dienste für Spiele
  gui.*                   Neverball-artige Sofortmodus-GUI
  audio.*  net.*  ini.*   Klangeffekte, TCP-Transport (zeilenbasiert), key=value-Dateien
  platform.*              Orte für Assets, Einstellungen, Daten (pro Plattform eine platform_*.cpp)
src/games/games.cpp       Liste der Spiele
src/games/chess/          Schach, in sich abgeschlossen
  chess.*                 Regeln, Zuggenerator, SAN/PGN
  ai.*                    Alpha-Beta-Suche (PVS, TT, Quiescence) im Hintergrund-Thread
  render.*                3D-Szene, Shader, Spiegelungen, Animationen, Kamera
  module.*                Bildschirme, Spielablauf, HUD, Netzwerkpartie
  protocol.hpp            Netzwerkprotokoll
assets/fonts, icon.png    Anwendung
assets/games/chess/       Modelle des Schachspiels
```

Ein neues Spiel ist ein Verzeichnis unter `src/games/<id>/` mit einer `GameModule`-Klasse, einem Eintrag in `src/games/games.cpp` und seinen Quellen in `CMakeLists.txt`. Wie es intern aufgebaut ist, entscheidet das Spiel.

Entwicklerhilfe: `openboardgames [--game chess] [--scene <newgame|game|pause|mate|promo|closeup|black|settings|network|host|join|help>] --shot bild.png [--frames N]` rendert eine Szene im versteckten Fenster und speichert einen Screenshot. `--game <id>` allein startet direkt im Spiel.
