#pragma once
// Plattformabhaengige Orte und Eigenheiten. Einzige Stelle, an der Shell und
// Spiele erfahren, wo Dateien liegen; pro Plattform eine eigene platform_*.cpp.
#include <string>

namespace platform {

std::string assetDir();    // Wurzel der mitgelieferten Daten (fonts/, games/<id>/…)
std::string configDir();   // Einstellungen
std::string dataDir();     // vom Nutzer erzeugte Dateien (Spielstaende, Exporte)

// Einstellungsdatei der Vorgaengeranwendung (chess3d), leer falls es keine gibt.
std::string legacySettingsFile();

// Asset-Pfad zusammensetzen; ein leeres dir bleibt relativ (ohne fuehrenden '/').
std::string join(const std::string& dir, const std::string& rest);

}  // namespace platform
