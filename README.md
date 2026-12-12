# Open Boardgames

Native, quelloffene Brettspielsammlung in C++20 mit [raylib](https://www.raylib.com/): eine Anwendung, eine Oberfläche, mehrere Spiele. Die Spiele teilen sich das Dach, nicht die Engine – Ziele und Leitlinien stehen in [`ROADMAP.md`](ROADMAP.md). Enthalten sind **Schach**, **Mühle** und **Dame** in 3D sowie das Kartenspiel **Mau-Mau**; die Oberfläche ist im halbtransparenten Popup-Stil von Neverball gehalten, die Assets entstehen per Skript in Blender.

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

## Mau-Mau

- **Spiel:** 32 Blatt, zwei Spieler. Farbe auf Farbe oder Wert auf Wert; Sieben lässt zwei ziehen (mit eigener Sieben weiterreichen), Acht lässt aussetzen, der Bube passt immer und wünscht eine Farbe. Handgröße 5–7 und „Bube auf Bube“ wählbar, gezählt werden die gewonnenen Runden
- **Spielmodi:** gegen den Computer (3 Stufen) oder im Netzwerk
- **Darstellung:** 3D-Brett wie bei den Brettspielen, frei drehbar, 4 Designs. Vorn und hinten ist in den Rahmen ein keilförmiger Sockel eingearbeitet, an dessen Schräge die Handkarten lehnen. Die Karten haben zwei Seiten: Wer um das Brett herumschaut, sieht von den Karten des Gegners statt des Bildes ein Fragezeichen. Bube, Dame und König zeigen die Schachfiguren der Sammlung
- **Bedienung:** Handkarte anklicken legt sie, ein Klick auf den Talon (oder die Leertaste) zieht bzw. gibt nach dem Ziehen weiter. Spielbare Karten sind hervorgehoben
- **Verdeckte Karten im Netz:** Der Host mischt, gibt und prüft; der Gast erfährt nur seine eigene Hand, die oberste Ablagekarte und die Kartenzahl des Gegners

## Bauen

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j4
./build/openboardgames
ctest --test-dir build          # Schach: Perft + KI; Mühle: Regeln + KI; Dame: Perft, Regeln + KI; Mau-Mau: Regeln + KI
```

raylib 5.5 wird beim Konfigurieren automatisch heruntergeladen und statisch gelinkt.

## AppImage

```sh
packaging/build_appimage.sh            # baut im Ubuntu-22.04-Container (podman/docker), läuft ab glibc 2.35
packaging/build_appimage.sh --native   # ohne Container, mit dem Host-Compiler
packaging/build_appimage.sh --assets   # vorher Modelle und Icon mit Blender neu erzeugen
```

Ergebnis: `dist/OpenBoardgames-x86_64.AppImage`

## Windows

Die Windows-Fassung entsteht unter Linux aus denselben Quellen, übersetzt mit MinGW-w64. Es gibt sie in zwei Ausführungen:

| Archiv | für | Grafik |
|---|---|---|
| `dist/OpenBoardgames-windows-x86_64.zip` | 64-Bit-Windows ab 7 | OpenGL 3.3, wie unter Linux |
| `dist/OpenBoardgames-windows-x86.zip` | Windows XP bis 11, ältere Rechner | OpenGL 2.1 |

```sh
packaging/build_windows.sh             # beide, im Ubuntu-24.04-Container (podman/docker)
packaging/build_windows.sh --64        # nur 64 Bit (--32: nur 32 Bit)
packaging/build_windows.sh --native    # ohne Container, mit dem MinGW-w64 des Hosts
packaging/build_windows.sh --icon      # vorher das Symbol aus assets/icon.png neu erzeugen
```

Jedes Archiv enthält einen Ordner aus `OpenBoardgames.exe` und `assets/`. Er läuft ohne Installation von jedem Ort; die exe braucht keine weiteren DLLs.

Was Windows eigen ist, steckt in `src/shell/platform_windows.cpp` und `packaging/windows/`: Einstellungen liegen unter `%APPDATA%\Open Boardgames`, gespeicherte Partien unter `Gespeicherte Spiele\Open Boardgames` (XP: `Eigene Dateien\Open Boardgames`). Bedienung und Aussehen entsprechen der Linux-Fassung; der 32-Bit-Build nutzt dieselben Shader wie Android, weil OpenGL 2.1 deren Sprachstand teilt.

### Windows XP

Der 32-Bit-Build läuft auch unter XP (SP3) mit einer Grafikkarte, deren Treiber OpenGL 2.1 kann. Dafür weicht er zur Laufzeit auf Funktionen aus, die es schon unter XP gab, und bringt Ersatz für zwei Funktionen mit, die Bibliotheken der Toolchain sonst fest aus Vista importieren (`src/shell/platform_windows_xp.c`). Netzwerkpartien mit allen anderen Fassungen funktionieren, weil alle aus denselben Quellen stammen.

Ob die exe nur Funktionen importiert, die XP kennt, prüft ein Skript gegen die System-DLLs eines echten XP (aus `C:\WINDOWS\system32` kopiert; Wine taugt dafür nicht):

```sh
packaging/windows/check_xp_imports.py build-windows-i686/OpenBoardgames.exe <ordner-mit-xp-dlls>
```

## Android

Die Android-App wird aus denselben Quellen (`src/`) und Daten (`assets/`) gebaut wie die Desktop-Fassung; unter `android/` liegt nur die Verpackung (Gradle-Projekt, Manifest, Activity, Icon). Was sich unterscheidet, steckt in der Plattformschicht (`src/shell/platform_android.cpp`): Bedienung per Touch mit eigenen Schaltflächen, Hoch- und Querformat, Texteingabe über die Bildschirmtastatur, Netzwerkpartien überstehen den Wechsel in eine andere App.

```sh
cd android && gradle assembleDebug     # Ergebnis: android/build/openboardgames-<version>-debug.apk
```

Voraussetzungen und Einzelheiten: `android/README.md`.

## Assets

Alle Modelle entstehen per Skript in Blender, pro Spiel eines:

```sh
blender --background --factory-startup --python blender/make_chess_assets.py -- .   # Figuren (Staunton-Stil), Brettrahmen
blender --background --factory-startup --python blender/make_mill_assets.py -- .    # Stein, Brett mit Fräsungen, Einlage, Rahmen mit Ablage
blender --background --factory-startup --python blender/make_checkers_assets.py -- . # Stein, Dame, Feldplättchen, Rahmen mit Ablagen
blender --background --factory-startup --python blender/make_maumau_assets.py -- .   # Kartenatlas (ein Renderdurchgang, ca. 30 s), Brett, Einlagen, Rahmen mit Kartensockeln
blender --background --factory-startup --python blender/make_icon.py -- .            # Anwendungs-Icon aus den fertigen Assets: Schachkönig, Damestein, Ass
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

Zeilenbasiert über TCP, Standard-Port 5555 für die ganze Sammlung. Jedes Spiel hat sein eigenes Protokoll: `src/games/chess/protocol.hpp` (unverändert Version 1, kompatibel zu chess3d-Clients), `src/games/mill/protocol.hpp`, `src/games/checkers/protocol.hpp` und `src/games/maumau/protocol.hpp`. Verbindungsaufbau, Lebenszeichen (`PING`), `CHAT`, `BYE` und `ERROR` übernimmt die gemeinsame Lobby (`src/shell/lobby.*`), alles andere das Spiel. Spiel und Version stehen im Handshake; verbinden sich zwei verschiedene Spiele oder Versionen, lehnt der Host mit einer Meldung ab. Empfangene Züge werden immer auf Legalität geprüft. Bei den Brettspielen führen beide Seiten die Partie und tauschen Züge aus; beim Kartenspiel führt sie der Host allein und schickt dem Gast nur dessen Sicht auf den Tisch.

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
src/games/maumau/         Mau-Mau, in sich abgeschlossen
  maumau.*                Karten, Zugregeln, Sicht eines Spielers auf den Tisch
  ai.*                    Computergegner (sieht nur, was ein Spieler sieht)
  view.*                  3D-Brett mit Kartensockeln, zweiseitige Karten aus dem Atlas, Bewegung
  module.*                Bildschirme, Spielablauf, HUD, Netzwerkpartie
  protocol.hpp            Netzwerkprotokoll
assets/fonts, icon.png    Anwendung
assets/games/<id>/        Modelle und Texturen des jeweiligen Spiels
```

Ein neues Spiel ist ein Asset-Skript unter `blender/`, ein Verzeichnis unter `src/games/<id>/` mit einer `GameModule`-Klasse, einem Eintrag in `src/games/games.cpp` und seinen Quellen in `CMakeLists.txt`. Wie es intern aufgebaut ist, entscheidet das Spiel.

Entwicklerhilfe: `openboardgames [--game <chess|mill|checkers|maumau>] [--scene <name>] --shot bild.png [--frames N]` rendert eine Szene im versteckten Fenster und speichert einen Screenshot (Szenen: Schach `newgame game pause mate promo closeup black network host join help`, Mühle `newgame game pause mill moving closeup network host join help`, Dame `newgame game pause kings closeup network host join help`, Mau-Mau `newgame deal game many wish behind side closeup pause won network host join help`, dazu `autohost`/`autojoin`: zwei Instanzen spielen im Netz von selbst mehrere Runden, überall `settings`). `--game <id>` allein startet direkt im Spiel.

### Language / Sprache

The display settings offer System (Auto), Deutsch and English. Auto uses the
local device's UI locale (German if available, English otherwise). A manual
choice is stored in settings.ini and takes precedence over the device locale.
Network commands and saved game formats are unchanged. Existing player names
are preserved. Already displayed notifications and generated player labels may
retain their previous language until a new game is started.
