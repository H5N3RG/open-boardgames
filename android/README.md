# Open Boardgames für Android

Hier liegt nur die Verpackung. Gebaut wird aus denselben Quellen wie die
Desktop-Fassung:

| Was | Wo |
| --- | --- |
| Anwendung und Spiele | `../src/` (gemeinsam mit Linux) |
| Android-Plattformschicht | `../src/shell/platform_android.cpp` |
| Modelle, Font, Icon | `../assets/` (gemeinsam, wird ins APK gepackt) |
| Nativer Build | `../CMakeLists.txt` (Zweig `if(ANDROID)`) |
| Activity, Hintergrunddienst | `app/src/main/java/de/openboardgames/` |
| Korrekturen an raylib 5.5 | `cmake/` (Drehen des Geräts, Zurück-Taste) |

Die Versionsnummer liest Gradle aus der `project(...)`-Zeile der
Wurzel-`CMakeLists.txt`.

## Bauen

Voraussetzungen: JDK 17, Gradle 8, Android-SDK mit Plattform 36, NDK
27.3.13750724 und CMake 3.22.1. Der SDK-Pfad steht in `ANDROID_HOME` oder in
`android/local.properties` (`sdk.dir=…`).

```sh
cd android
gradle assembleDebug        # android/build/openboardgames-<version>-debug.apk
gradle assembleRelease      # unsigniert; zum Verteilen noch signieren
adb install -r build/openboardgames-*-debug.apk
```

Gebaut wird für `arm64-v8a` (Geräte) und `x86_64` (Emulator, Waydroid). Nur
eine Architektur, etwa zum schnellen Testen:

```sh
gradle assembleDebug -Pandroid.injected.build.abi=x86_64
```

Das APK liegt dann unter `app/build/intermediates/apk/debug/` und wird nicht
nach `android/build/` kopiert.

Der GitHub-Actions-Release-Workflow baut ein ARM64-Release-APK und signiert es
mit dem Projekt-Keystore. Dafür müssen in den Repository-Secrets
`ANDROID_KEYSTORE_BASE64`, `ANDROID_KEYSTORE_PASSWORD`, `ANDROID_KEY_ALIAS` und
`ANDROID_KEY_PASSWORD` gesetzt sein. `ANDROID_KEYSTORE_BASE64` ist der
base64-kodierte vorhandene Keystore, zum Beispiel erzeugt mit
`base64 -w0 release-keystore.jks`. Den Keystore und Passwörter niemals ins
Repository einchecken oder im Chat teilen.

Ein Debug-Build verpackt inkrementell: Ersetzte Dateien hinterlassen ungenutzten
Platz im APK, das so mit jedem Durchlauf wächst. Vor einer Weitergabe daher frisch
verpacken:

```sh
rm -rf app/build/outputs/apk app/build/intermediates/apk && gradle assembleDebug
```

raylib wird beim ersten Konfigurieren heruntergeladen (einmal je Architektur).

## Was auf Android anders ist

Alles Folgende entscheidet die Plattformschicht; die Spiele fragen höchstens
`platform::touch()`.

- **Bedienung:** Antippen statt Klicken, zwei Finger drehen und zoomen die
  Kamera. Statt der Tastenhinweise stehen unten rechts Schaltflächen für Menü
  und Chat. Die Zurück-Taste wirkt wie Esc; in der Spielauswahl verlässt sie
  die App.
- **Bildgröße:** Die Oberfläche richtet sich nach der Bildschirmdichte. Im
  Hochformat rücken Status und Zugliste unter den oberen Spielerkasten, die
  Kamera tritt zurück, bis das Brett in die Breite passt.
- **Texteingabe:** Die Activity hält ein unsichtbares Eingabefeld als Ziel der
  Bildschirmtastatur und meldet dessen Inhalt an die native Seite.
- **Netzwerkspiel im Hintergrund:** Solange eine Verbindung besteht, läuft ein
  Vordergrunddienst mit Benachrichtigung; die native Seite sendet weiter
  Lebenszeichen. Sehr lange Abwesenheit kostet bei Partien mit Uhr trotzdem
  die Bedenkzeit.
- **Dateien:** Einstellungen im internen App-Speicher, gespeicherte Partien
  unter `Android/data/de.openboardgames/files/`.
- **Einstellungen:** Vollbild und V-Sync entfallen.

## Launcher-Icon

```sh
python3 android/icon/make_launcher_icon.py    # aus assets/icon.png, braucht Pillow
```

## Zum Ausprobieren ohne Gerät

Die Touch-Oberfläche lässt sich auch im Linux-Build einschalten:

```sh
OBG_TOUCH=1 OBG_DENSITY=1.3 ./build/openboardgames --size 540x1200
```

Nur ARM64 (normal installierbare APK): beim Gradle-Aufruf `-PobgAndroidAbis=arm64-v8a` anhaengen. Nicht `android.injected.build.abi` verwenden; der IDE-Parameter markiert die APK als `testOnly`.
