#pragma once
// Einstellungen des Klondike-Moduls.
#include <string>

namespace klondike {

struct KlondikeSettings {
    int theme = 0;      // Tisch
    int back = 0;       // Farbe der Kartenrueckseite
    bool shadows = true;
    int animSpeed = 1;  // 0 langsam, 1 normal, 2 schnell, 3 aus
    int drawCount = 0;  // 0 = eine Karte ziehen, 1 = drei Karten

    void load(const std::string& configDir);
    void save(const std::string& configDir) const;
};

}  // namespace klondike
