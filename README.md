# Open Boardgames

Native, quelloffene Brettspielsammlung in C++20 mit [raylib](https://www.raylib.com/): eine Anwendung, eine Oberfläche, mehrere Spiele. Die Spiele teilen sich das Dach, nicht die Engine – Ziele und Leitlinien stehen in [`ROADMAP.md`](ROADMAP.md). Enthalten sind **Schach**, **Mühle** und **Dame** in 3D sowie das Kartenspiel **Klondike**; die Oberfläche ist im halbtransparenten Popup-Stil von Neverball gehalten, die Assets entstehen per Skript in Blender.

## Schach

- **Spielmodi:** zwei Spieler am selben Rechner, gegen den Computer (5 Stufen von Anfänger bis Meister) oder über das Netzwerk (TCP, IPv4/IPv6)
- **Vollständige Regeln:** Rochade, en passant, Umwandlung mit Auswahl, Schach/Matt/Patt, 50-Züge-Regel, dreifache Wiederholung, ungenügendes Material
- **Bedenkzeiten:** ohne Uhr, Bullet, Blitz, Schnellschach, Klassisch (mit Inkrement)
- **Netzwerkspiel:** Chat, Remisangebot, Aufgabe, Revanche mit Farbwechsel, Verbindungsüberwachung
- **Darstellung:** Spiegelungen im Brett, weiche Schatten, Zug-Animationen, 4 Brett- und 4 Figuren-Designs
- **Bedienung:** Menüs per Maus und Tastatur, Zugliste mit Figurensymbolen, Zug zurücknehmen, PGN-Export nach `~/.local/share/openboardgames/games/chess/partien/`
- Einstellungen: `~/.config/openboardgames/settings.ini` (Anwendung) und `~/.config/openboardgames/games/chess/settings.ini` (Schach); vorhandene chess3d-Einstellungen werden beim ersten Start übernommen

## Mühle

- **Spielmodi:** zwei Spieler am selben Rechner oder gegen den Computer (5 Stufen)
- **Regeln:** Setzen, Ziehen, Springen mit drei Steinen (abschaltbar), Steine in geschlossenen Mühlen sind geschützt; verloren hat, wer weniger als drei Steine hat oder eingeschlossen ist; unentschieden bei dreifacher Stellungswiederholung oder 50 Zügen ohne Mühle
- **Darstellung:** Brett mit gefrästen Linien, Steinablage im Rahmen, 3 Brett-Designs, Zugliste (`d2`, `d2-d3`, mit Schlag `d2-d3xa1`)
- Bedienung wie beim Schach: Stein oder Punkt anklicken, Steine auch ziehen; nach einer Mühle den zu nehmenden Stein anklicken
- **Netzwerkspiel:** Host/Beitreten über TCP wie beim Schach, mit Chat, Remisangebot, Aufgabe und Revanche mit Farbwechsel

## Dame

- **Variante:** Deutsche Dame auf 8×8, Weiß beginnt. Steine ziehen und schlagen nur vorwärts, die Dame zieht und schlägt diagonal beliebig weit. Schlagzwang; eine Schlagfolge muss beendet werden, die längste muss nicht gewählt werden. Die Umwandlung beendet den Zug
- **Spielmodi:** zwei Spieler am selben Rechner, gegen den Computer (5 Stufen) oder über das Netzwerk mit Chat, Remisangebot, Aufgabe und Revanche
- **Spielende:** verloren hat, wer keinen Zug mehr hat; unentschieden bei dreifacher Stellungswiederholung oder 40 Zügen ohne Schlag und Steinzug
- **Darstellung:** einzelne gefaste Feldplättchen, geriffelte Steine, Damen als Doppelstein mit Krone, Ablagen für geschlagene Steine, 3 Brett-Designs
- **Bedienung:** Stein wählen, dann Zielfeld (oder ziehen); bei verzweigten Schlagfolgen die Landefelder nacheinander anklicken. Steine mit Schlagzwang sind markiert

## Klondike

- **Spiel:** klassisches Solitär mit 52 Karten, wahlweise eine oder drei Karten vom Talon; der Talon darf beliebig oft durchgespielt werden
- **Bedienung:** Karten und offene Folgen ziehen und ablegen, oder anklicken – sie gehen zum passenden Stapel. Rechtsklick legt direkt auf den Zielstapel, ein Klick auf den Talon (oder die Leertaste) zieht
- **Komfort:** Zurücknehmen ohne Grenze, dasselbe Blatt neu beginnen, automatisches Fertigspielen sobald alle Karten offen sind
- **Wertung:** Punkte wie beim bekannten Vorbild (+10 Zielstapel, +5 Ablage auf Spielstapel und Aufdecken, −15 vom Zielstapel zurück, −100 pro Talon-Durchlauf beim Einzelziehen), dazu Züge und Zeit
- **Darstellung:** Kartentisch mit 4 Bespannungen und 5 Rückseitenfarben; Bube, Dame und König zeigen Springer, Dame und König aus dem Schach

## Bauen

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j4
./build/openboardgames
ctest --test-dir build          # Schach: Perft + KI; Mühle: Regeln + KI; Dame: Perft, Regeln + KI; Klondike: Regeln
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

Alle Modelle entstehen per Skript in Blender, pro Spiel eines:

```sh
blender --background --factory-startup --python blender/make_chess_assets.py -- .   # Figuren (Staunton-Stil), Brettrahmen, Icon
blender --background --factory-startup --python blender/make_mill_assets.py -- .    # Stein, Brett mit Fräsungen, Einlage, Rahmen mit Ablage
blender --background --factory-startup --python blender/make_checkers_assets.py -- . # Stein, Dame, Feldplättchen, Rahmen mit Ablagen
blender --background --factory-startup --python blender/make_klondike_assets.py -- . # Kartenatlas (ein Renderdurchgang, ca. 40 s), Tisch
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

## Netzwerkprotokoll

Zeilenbasiert über TCP, Standard-Port 5555 für die ganze Sammlung. Jedes Spiel hat sein eigenes Protokoll: `src/games/chess/protocol.hpp` (unverändert Version 1, kompatibel zu chess3d-Clients), `src/games/mill/protocol.hpp` und `src/games/checkers/protocol.hpp`. Verbindungsaufbau, Lebenszeichen (`PING`), `CHAT`, `BYE` und `ERROR` übernimmt die gemeinsame Lobby (`src/shell/lobby.*`), alles andere das Spiel. Spiel und Version stehen im Handshake; verbinden sich zwei verschiedene Spiele oder Versionen, lehnt der Host mit einer Meldung ab. Empfangene Züge werden immer auf Legalität geprüft.

## Projektstruktur

```
src/main.cpp              Programmstart
src/shell/                Anwendung: Fenster, Spielauswahl, Einstellungen, Dialoge, Meldungen
  game_module.hpp         Vertrag zwischen Anwendung und Spiel (Lebenszyklus, Einstellungsreiter)
  shell.*                 Hauptschleife, Spielauswahl, Dienste für Spiele
  gui.*                   Neverball-artige Sofortmodus-GUI
  render3d.*              beleuchteter Shader, Orbit-Kamera, Markierungs-Texturen für 3D-Spiele
  hud.*                   HUD-Bausteine: Spielerkästen, Statuszeile, Zugliste, Hinweis, Chat-Eingabe
  lobby.*                 Netzwerk-Lobby: Verbindungsmenü, Warten/Verbinden, Überwachung, Chat
  audio.*  net.*  ini.*   Klangeffekte, TCP-Transport (zeilenbasiert), key=value-Dateien
  platform.*              Orte für Assets, Einstellungen, Daten (pro Plattform eine platform_*.cpp)
src/games/games.cpp       Liste der Spiele
src/games/chess/          Schach, in sich abgeschlossen
  chess.*                 Regeln, Zuggenerator, SAN/PGN
  ai.*                    Alpha-Beta-Suche (PVS, TT, Quiescence) im Hintergrund-Thread
  render.*                3D-Szene, Shader, Spiegelungen, Animationen, Kamera
  module.*                Bildschirme, Spielablauf, HUD, Netzwerkpartie
  protocol.hpp            Netzwerkprotokoll
src/games/mill/           Mühle, in sich abgeschlossen
  mill.*                  Brett, Zugregeln, Spielverlauf, Notation
  ai.*                    Alpha-Beta-Suche im Hintergrund-Thread
  view.*                  3D-Brett, Steine, Ablage, Markierungen, Animationen
  module.*                Bildschirme, Spielablauf, HUD, Netzwerkpartie
  protocol.hpp            Netzwerkprotokoll
src/games/checkers/       Dame, in sich abgeschlossen
  checkers.*              Brett, Zugregeln (Schlagfolgen), Spielverlauf, Notation
  ai.*                    Alpha-Beta-Suche im Hintergrund-Thread
  view.*                  3D-Brett, Steine, Ablagen, Markierungen, Animationen
  module.*                Bildschirme, Spielablauf, HUD, Netzwerkpartie
  protocol.hpp            Netzwerkprotokoll
src/games/klondike/       Klondike, in sich abgeschlossen
  klondike.*              Karten, Stapel, Zugregeln, Wertung, Zurücknehmen
  view.*                  Kartentisch, Karten aus dem Atlas, Schatten, Bewegung
  module.*                Bildschirme, Spielablauf, Ziehen und Ablegen, HUD
assets/fonts, icon.png    Anwendung
assets/games/<id>/        Modelle und Texturen des jeweiligen Spiels
```

Ein neues Spiel ist ein Asset-Skript unter `blender/`, ein Verzeichnis unter `src/games/<id>/` mit einer `GameModule`-Klasse, einem Eintrag in `src/games/games.cpp` und seinen Quellen in `CMakeLists.txt`. Wie es intern aufgebaut ist, entscheidet das Spiel.

Entwicklerhilfe: `openboardgames [--game <chess|mill|checkers|klondike>] [--scene <name>] --shot bild.png [--frames N]` rendert eine Szene im versteckten Fenster und speichert einen Screenshot (Szenen: Schach `newgame game pause mate promo closeup black network host join help`, Mühle `newgame game pause mill moving closeup network host join help`, Dame `newgame game pause kings closeup network host join help`, Klondike `newgame deal game draw3 drag pause won help`, überall `settings`). `--game <id>` allein startet direkt im Spiel.
