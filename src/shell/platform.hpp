#pragma once
// Plattformabhaengige Orte und Eigenheiten. Einzige Stelle, an der Shell und
// Spiele erfahren, wo Dateien liegen; pro Plattform eine eigene platform_*.cpp.
#include <functional>
#include <string>

namespace platform {

std::string systemLanguage();
std::string assetDir();    // Wurzel der mitgelieferten Daten (fonts/, games/<id>/…)
std::string configDir();   // Einstellungen
std::string dataDir();     // vom Nutzer erzeugte Dateien (Spielstaende, Exporte)

// Einstellungsdatei der Vorgaengeranwendung (chess3d), leer falls es keine gibt.
std::string legacySettingsFile();

// Asset-Pfad zusammensetzen; ein leeres dir bleibt relativ (ohne fuehrenden '/').
std::string join(const std::string& dir, const std::string& rest);

// ---- Bedienung

// Touchscreen statt Maus und Tastatur: kein Tastaturfokus, groessere
// Bedienelemente, Schaltflaechen statt Tastenkuerzel.
bool touch();
// Bildpunkte je dichteunabhaengiger Einheit (dp) des Bildschirms; 0 = unbekannt.
float density();
// Die Anwendung hat ein Fenster, das der Nutzer verwaltet (Vollbild, V-Sync).
bool windowed();

// Texteingabe ueber die Bildschirmtastatur. Solange ein Feld bearbeitet wird,
// jedes Frame aufrufen; tag ist eine stabile Kennung des Felds. Liefert true,
// wenn sich field geaendert hat. Mit echter Tastatur geschieht nichts, die
// Zeichen kommen dann wie gewohnt ueber raylib.
bool textInput(const std::string& tag, std::string& field, int maxLen, bool digitsOnly, const std::string& hint);
bool textInputDone();  // "Fertig" auf der Bildschirmtastatur seit dem letzten Aufruf
void endTextInput();

// ---- Lebenszyklus

void frame();  // einmal pro Frame aus der Hauptschleife
// Laufende Netzwerkverbindung halten, waehrend die Anwendung im Hintergrund
// steht und die Hauptschleife ruht: heartbeat wird dann etwa alle vier
// Sekunden aus einem anderen Thread gerufen. nullptr hebt das Halten auf.
void holdConnection(std::function<void()> heartbeat);
void shutdown();  // letzter Aufruf vor dem Verlassen von main

}  // namespace platform
