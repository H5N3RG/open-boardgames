#pragma once
// Einstellungen des Mau-Mau-Moduls.
#include <string>

namespace maumau {

struct MauMauSettings {
    // Darstellung
    int theme = 0;      // Tisch
    int back = 0;       // Farbe der Kartenrueckseite
    bool shadows = true;
    bool showPlayable = true;  // nicht spielbare Handkarten abdunkeln
    int animSpeed = 1;  // 0 langsam, 1 normal, 2 schnell, 3 aus
    // Vorgaben fuer neue Partien
    int aiLevel = 1;
    int handSize = 0;   // 0 = fuenf, 1 = sechs, 2 = sieben Karten
    bool jackOnJack = false;
    // Netzwerk
    std::string lastHost = "127.0.0.1";
    int port = 5555;

    void load(const std::string& configDir);
    void save(const std::string& configDir) const;
};

}  // namespace maumau
