# Roadmap: Open-Boardgame-Collection

Zielbild: Eine App, ein UX-Stil, zwei Plattformen (Linux-Desktop zuerst,
Windows wenn möglich, Android je Spiel nachgelagert). Spiele: **Schach**
(gesetzt), **Mühle**, **Dame**, später **Solitaire** in mehreren Kategorien
(Klondike → Spider → Freecell). Aktueller Stand: ~4000 LOC stark
schachgekoppeltes C++20/raylib-Projekt (`src/`), Android als eigenständige
Kopie unter `android/` (s. `android/TASK.md`).

Grundsatz: **Desktop führt, Android folgt pro Spiel erst, wenn es auf dem
Desktop läuft.** Kein Spiel wird mobil begonnen.

## Phase 0 – Umbenennung (zuerst!)

Je später, desto teurer (Pfade, IDs, Doku, Stores). Einmalig durchziehen:

- [ ] Neuer Name fest: Anzeige **„Open Boardgame Collection"**, Binary `obc`,
      Vorschlag App-ID `org.openboardcollection` (Entscheidung nötig —
      Play-Store-ID-Wechsel = neue App ohne Update-Pfad, daher vor dem
      ersten Release setzen).
- [ ] Umbenennen: Binary/Targets, `packaging/chess3d.desktop`, AppImage-Name,
      `~/.config/chess3d` → `~/.config/obc` (mit Migrationspfad: alt lesen,
      neu schreiben), Android-`applicationId`/Manifest/Java-Paket/Assets,
      Protokoll-Strings prüfen (`net.hpp`-Kommentare, keine Wire-Änderung nötig).
- [ ] `README.md`, `android/README.md` (falls vorhanden), Doku anpassen.

## Phase 1 – Engine-Abstraktion (teuerster Schritt, Piloten: Schach)

Architekturentscheidung (fest): **Core/Plugin-System.** Ein Kern
(„Dachverband") mit App-Shell (Spiel-Hub, Navigation), UX-Basisklassen
(Menü/Drawer/HUD-Theme, erweiter- und überschreibbar pro Spiel) und
Diensten (`ai_job.*`, `clock.*`, Settings, Netz-Transport, Audio,
Render-Helfer). Jedes Spiel ist ein Plugin: eigene Logik (Regeln,
Notation, KI-Bewertung), eigene Assets, eigene Screens — auf denselben
UX-Klassen. Registrierung über eine Spiel-Registry (ein Binary mit allen
Spielen, keine Einzel-Apps).

Heute ist alles schachspezifisch (`chess::Move`/UCI/SAN, `ai.*` auf
`chess::`-Typen, `main.cpp`-Ablauf, `net.*`-Uhren). Ziel: Spiele als Module
hinter schmalen Schnittstellen, ohne Schach zu zerbrechen. Konsequenz für
Android: Das heutige Vollkopie-Modell skaliert nicht auf 4 Spiele (8
Codebasen) — die Spiellogik wird **geteilt referenziert** (eine Quelle,
versioniert; Ausnahme vom Unabhängigkeits-Gebot in `android/TASK.md`),
nur Plattform-Glue (Java, Manifest, JNI-Brücken, HUD-Anpassungen) bleibt
android-seitig:

- [ ] `src/games/common.*`: Spieler/Farbe, `Result`/`Reason`, Bedenkzeit,
      Partie-Status, Zug-als-String (pro Spiel eigenes Format).
- [ ] `src/games/chess.*`: bestehenden Code 1:1 aus `chess.*` übernehmen,
      `ai.*` → `src/games/chess_ai.*` (Alpha-Beta/PVS/TT bleibt schachspezifisch).
- [ ] Gemeinsame Dienste auslagern: `ai_job.*` (Thread-Hülle statt
      `ai::Job`), `clock.*` (Uhren mit Inkrement), Notation/Export-Interface
      (`pgn()` → pro Spiel: PGN / PDN bei Dame).
- [ ] `main.cpp` entflechten: Spielauswahl-Hub + pro Spiel Ablaufmodul
      (`game_chess.cpp` …), HUD/Rahmen wiederverwenden.
- [ ] Netzwerk v2: Spiel-Aushandlung im Handshake (`HELLO`/`WELCOME` +
      Spiel-ID + Notation), `PROTOCOL_VERSION` erhöhen, Kompat-Matrix
      (Spiel × Desktop↔Android) als Release-Gate definieren.
- [ ] Tests pro Spielengin: Zählvektoren (Perft-Analogon), Parser-Tests,
      Protokoll-Loopback Desktop↔Desktop.
- [ ] Abnahme: Schach läuft exakt wie heute (Regression: Perft + KI-Test grün).

## Phase 2 – Mühle (erstes neues Spiel, kleinster Umfang)

- [ ] Regeln `src/games/muehle.*`: Setz-/Zug-/Sprungphase, Mühlen-Schließung,
      Stein-Entfernung, Schlagzwang-Alternativen als Option (deutsche
      Standardregeln zuerst, Varianten als Toggle).
- [ ] Notation: eigenes kompaktes Format (z. B. `a1-d1`, `x f6` für Nehmen),
      Spielstand-Export (Text).
- [ ] KI: Alpha-Beta auf Mühle-Position wiederverwenden (Bewertung: Material +
      Mobilität + Mühlen), 3 Stufen, Hintergrund-Thread via `ai_job.*`.
- [ ] 3D: Brett + Steine via `blender/`-Pipeline (Analogon zu Figuren-GLBs),
      Stein-Animation (Setzen/Springen), Kamera wie Schach.
- [ ] GUI/Netz: Menüs, HUD, Chat/Remis/Aufgabe/Revanche, Uhren — alles aus
      Phase 1 wiederverwenden; Protokoll-Spiel-ID `muehle`.
- [ ] Abnahme: Testpartien lokal/KI/Netz, Desktop Linux.

## Phase 3 – Dame (Variante vorab festlegen!)

- [ ] Entscheidung: **deutsche Dame (8×8) zuerst**; Internationale (10×10)
      optional später (andere Brettgröße, andere Schlagregeln).
- [ ] Regeln `src/games/dame.*`: Schlagzwang, Mehrfachsprünge,
      Damen-Umwandlung, Patt-/Remisregeln der Variante.
- [ ] Notation: PDN-Export (Standard!), Zugformat für Netz.
- [ ] KI: Suche mit Schlagzwang-Erweiterung (Quiescence über Sprünge),
      3 Stufen.
- [ ] 3D: Brett + Steine/Damen (Stapel-Darstellung), Sprung-Animationen.
- [ ] Abnahme wie Phase 2, Protokoll-Spiel-ID `dame`.

## Phase 4 – Solitaire (Kategorien, solo — kein Netz, keine KI)

- [ ] Reihenfolge: **Klondike → Spider → Freecell**, je Kategorie eigene
      Regeldatei, gemeinsame Karten-Engine (`stock/waste/foundation/tableau`,
      Misch-/Austeil-Logik, Undo/Redo, Statistik: Siege/Züge/Zeit).
- [ ] Interaktion: Karten ziehen per Drag & Drop (neues Eingabemuster —
      berührt `render.*`/Picking stärker als alle Brettspiele), Doppelklick =
      auto-foundation, Hinweis-Button.
- [ ] 3D/2D: Kartenblatt-Assets (Ränge/Farben als Texturen, generiert statt
      modelliert), Stapelfächer-Darstellung.
- [ ] Abnahme: je Kategorie gewinnbare Test-Deals, Undo-Kette, Desktop Linux.

## Phase 5 – Desktop-Plattformen (Linux fest, Windows als 3. Strang)

Drei Build-Stränge aus einer Quelle (Linux, Windows, Android); die
Spiellogik existiert nur einmal (s. Phase 1), Plattform-Code bleibt dünn.
Synchronität wird organisiert durch:

- [ ] CI-Matrix (fehlt heute!): bei jedem Push Linux-Build + Tests,
      Windows-Build, Android-APK — sonst divergieren drei Plattformen
      unbemerkt. CI zuerst, dann Windows.
- [ ] Kompatibilitäts-Gates: Protokoll-Loopback + Engine-Konformitätstests
      pro Spiel als Pflicht vor Release (Spiel × Desktop↔Android-Matrix).
- [ ] Linux: AppImage-Pipeline auf `obc` umstellen, Smoke-Test pro Spiel.
- [ ] Windows (wenn möglich): CMake-Preset (MSVC/MinGW), ZIP-Artefakt,
      optional Installer; Pfad-Sonderfälle (`%APPDATA%` statt `~/.config`),
      Test auf nativem Windows (kein Wine als Gate).

## Phase 6 – Android-Ports (je Spiel, nach Desktop-Abnahme)

Pro Spiel dieselbe Checkliste (Muster aus dem Schach-Port wiederverwenden):
`android/src`-Modul kopieren, `runMobile`-Drawer, `syskb`-Tastatur (nur wo
Texteingabe), `GameService`+Worker nur für Netz-Spiele (Solitaire: kein
Service), HUD-Portrait, Back-als-ESC, Protokoll-Konformitätstest gegen Desktop.

## Bedenken (ehrlich)

1. **Abstraktion ist der Engpass.** UCI/SAN/Rochade-Sonderwege sitzen tief in
   AI, Netz und GUI. Wer Phase 1 kleinredet, zahlt in Phase 2–4 dreifach.
   Mühle ist bewusst der Pilot: klein genug, um die Schnittstellen zu testen.
2. **UX-Widerspruch klären.** `android/TASK.md` schreibt heute bewusste
   Divergenz vor (Drawer mobil vs. Popup Desktop). „Derselbe UX-Stil"
   erfordert einen neuen Beschluss: Vorschlag Drawer+TopBar als gemeinsames
   Navigationsmuster, Popups nur für Dialoge — sonst wird alles doppelt gebaut.
3. **Netzwerk-Matrix wächst quadratisch** (Spiele × Plattformen). Protokoll v2
   mit Spiel-Aushandlung früh einfrieren, Loopback-Tests pro Spiel als Pflicht.
4. **Solitaire ist kein Brettspiel.** Karten-Drag, Stapel-Layout und Statistik
   sind eigene Arbeitspakete — nicht „noch schnell dazu".
5. **Kein CI, kein Windows-Know-how im Build.** Phase 5 braucht beides, sonst
   verrotten die Plattformen. CI zuerst, dann Windows.
6. **Scope.** Vier Spiele × drei Plattformen ist für ein Nebenprojekt nur
   phasenscharf machbar: kein Spiel auf zwei Plattformen gleichzeitig, kein
   neues Spiel vor Abnahme des vorherigen.
