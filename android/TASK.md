# TASK: Android-Version vollständig und unabhängig unter `android/`

Beschluss: Der Desktop-Code (Repo-Wurzel: `src/`, `CMakeLists.txt`, …) bleibt
unangetastet. Der Android-Port lebt **komplett und eigenständig** unter
`android/` — keine geteilten Sourcen, keine `#ifdef __ANDROID__`-Eingriffe
im Desktop-Code, kein `../../../src`-Geraffel im Gradle-Build.

## Warum

Der erste Port-Ansatz teilte sich `src/` mit dem Desktop (Ifdefs, Drawer-,
OSK- und Touch-Umbauten). Das hat die Desktop-UX mit verändert („verunstaltet").
Per Hardreset ist `src/` wieder rein Desktop. Zukünftige Android-Arbeit findet
nur noch unter `android/` statt.

## Zielstruktur

```
android/
  TASK.md                 diese Datei
  README.md               Bauanleitung (bauen, installieren, testen)
  settings.gradle / build.gradle / gradle.properties
  app/
    build.gradle          applicationId de.chess3d, minSdk 26, ABIs arm64-v8a+x86_64
    src/main/
      AndroidManifest.xml (.ChessActivity, fullSensor, INTERNET)
      java/de/chess3d/    ChessActivity + IME-Brücke (Systemtastatur per JNI)
      res/                adaptives Icon (König/Bauer), Farben
      cpp/CMakeLists.txt  Nativ-Build NUR aus android/src + raylib
      assets/             Modelle/Font/Icon (Kopie oder Submodul, kein ../-Link)
  src/                    EIGENE Kopie der Engine (chess/ai/net/gui/render/…)
                          + android-only: gyro, syskb, Touch-Kamera, Portrait-FOV
  cmake/                  Toolchain-Helfer (raylib-Resize-Fix u.ä.)
  icon/                   Icon-Quellen (icon.svg + generate_icon.py)
  build/                  fertige APKs (ignoriert, reproduzierbar)
```

## Sync-Regel mit Desktop

- `android/src` startet als Kopie von `src/` (Stand: Commit `4613662` plus
  gezielt wiederhergestellte Android-Anpassungen, s.u.).
- Danach: Manuelle Übernahmen bei Bedarf (Regeln/KI sind stabil, GUI driftet
  bewusst auseinander: M3-Drawer nur mobil). Jede Übernahme im Commit nennen.
- Keine automatischen Diffs/Symlinks Richtung Desktop.

## Wiederherzustellende Android-Anpassungen (aus Git-Historie)

Nach dem Hardreset fehlen in `android/src` gezielt (nicht im Desktop!):

1. GLES2-Shader (`#version`-frei, ES 1.00) statt `#version 330`.
2. Asset-Pfade relativ ohne führenden `/` (AAssetManager).
3. Settings/PGN in `internalDataPath` (NativeActivity), nicht `$HOME`.
4. `ANativeActivity_onCreate` per `-u`-Linkerflag erzwingen.
5. Touch-Kamera (Zwei-Finger-Drehen, Pinch-Zoom), Portrait-FOV-Weitung.
6. M3-Drawer/TopBar/Dock-Menüs, HUD-Touch-Buttons, Portrait-HUD.
   Stand: Drawer-Menü (`runMobile` in `android/src/gui.cpp`: randloses
   Fullscreen-Menü, Hamburger+TopBar, Einfahren von links, Schmalseiten-
   Skalierung, Scroll) gebaut, Gerätetest offen.
7. Gyroskop-Kamera (optional, NDK-Sensoren) + Toggle in Einstellungen.
8. Tastatur (siehe Keyboard-Plan, Fix gebaut).
9. (Später) 3D-Modelle „schlagen Wellen“ bei Kamerabewegung: Verdacht
   `precision mediump float` im Android-Fragment-Shader
   (`android/src/render.cpp`); Fix-Kandidat `highp` mit
   `GL_FRAGMENT_PRECISION_HIGH`-Fallback.
   Stand: umgesetzt (VS `highp` explizit, FS `highp` mit Fallback),
   Gerätetest offen. Falls Restwackeln bleibt: Depth-Bits/MSAA prüfen.
11. Lebenszyklus: App lief nach komplettem Schließen weiter (START_STICKY-
    Zombie-Service) und crashte beim Wiederöffnen (stale Native-State).
    Fix: START_NOT_STICKY + bgservice::reset() beim Start. Menü-TopBar
    +50 % (84dp-Basis, größerer Burger). Launcher-Icon: SVG-Pipeline
    pensioniert, Vordergrund ist jetzt PNG aus android/assets/icon.png
    (432px mit Safe-Padding, icon.svg bleibt Store-Artwork).
10. Hintergrund: Partie überlebt App-Wechsel (Netzwerk). Umsetzung
    Termux-Muster: `GameService` (Foreground-Service, Typ dataSync,
    Notification) hält Prozess/Socket bei aktiver Netzwerkpartie
    (inkl. Lobby); Engine-Karenz (12s) für Stall-Watchdogs nach Rückkehr;
    Display-an (`KEEP_SCREEN_ON`) gegen Sleep. Start/Stopp via
    `bgservice.{hpp,cpp}`, nur bei Netzwerkaktivität. Grenzen: sehr lange
    Abwesenheit verliert regulär auf Zeit (Peer-Uhr), OS-Kill trotz
    Service möglich (selten).

## Keyboard-Plan (offen)

- Primär: **Systemtastatur per JNI-Brücke** (`ChessActivity` + unsichtbares
  EditText als IME-Ziel, Vollabgleich an die Engine). Stand: Ursache gefunden —
  `NativeActivity` lädt `libchess3d` nur per dlopen, Java-`native`-Methoden
  brauchen zusätzlich `System.loadLibrary("chess3d")` in der Activity (sonst
  `UnsatisfiedLinkError`: Tastatur öffnet, aber kein Text/Enter). Fix in
  `android/` gebaut (`syskb.{hpp,cpp}` + `loadLibrary`), Gerätetest offen.
- Fallback: **eingebaute Bildschirmtastatur** (QWERTZ, aus Historie
  wiederherstellbar) — funktioniert, keine Berechtigungen, keine IME-Quirks
  (auch Oreo 8.0 / P10 lite).
- Nächster Schritt wahlweise: Brücke mit Breadcrumb-Diagnose am Gerät
  eingrenzen (App zeigt beim Neustart die Absturzstelle, kein Root/ADB nötig)
  oder Fallback als Standard festschreiben.

## Harte Anforderung: Netzwerkprotokoll-Kompatibilität (Multiplayer)

Desktop ↔ Android müssen **miteinander spielen können**. Das heißt:

- Gleiches Protokoll (`net.hpp`: Version 1, Nachrichten `HELLO/WELCOME/MOVE/
  RESIGN/DRAW_*/TIMEOUT/REMATCH/CHAT/PING/BYE`, Port 5555, Zeilen/UTF-8).
- Gleiche Regel-Engine für die beidseitige Zugprüfung (`chess.*`: UCI,
  Legalität, Rochade/en passant/Umwandlung). Drift hier = Desync der Partie.
- Konsequenz für die Entkopplung: `net.*` und der Regelkern `chess.*` dürfen
  **nicht auseinanderdriften**. Zwei zulässige Wege:
  a) als geteilte, versionierte Dateien referenzieren statt kopieren
     (einzige dokumentierte Ausnahme von der Unabhängigkeit), oder
  b) Kopie + Protokoll-Konformitätstest (Testvektoren / Loopback
     Desktop-Build ↔ Android-Build).
- `PROTOCOL_VERSION` bei inkompatiblen Änderungen erhöhen, Matrix pflegen.
- Abnahmetest vor jedem Release: Handshake + Testpartie Desktop ↔ Android
  (Waydroid), inkl. Chat, Remis, Aufgabe, Revanche.

## Offene Punkte

- [ ] `android/src` + `android/assets` anlegen, Gradle/CMake darauf umstellen
- [ ] Rebuild rein aus `android/` verifizieren (Desktop-Build unberührt lassen)
- [ ] Keyboard-Entscheidung (Brücke fixen vs. Fallback)
- [ ] Drawer-/M3-UX nur in der Android-Variante fertigstellen
- [ ] Rotation/Portrait-Retest in Waydroid (Resize-Fix mitnehmen)
- [ ] minSdk 26 (Oreo) beibehalten und ggf. auf P10 lite testen
- [ ] Commit-Strategie: `android/` eigenständig committbar halten

## Nicht-Ziele

- Keine Änderungen an `src/`, `CMakeLists.txt` (Root), Desktop-UX.
- Kein Zurück zum Shared-Source-Ansatz ohne neuen Beschluss.
