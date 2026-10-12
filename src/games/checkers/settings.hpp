#pragma once
// Einstellungen des Damemoduls.
#include <string>

namespace checkers {

struct CheckersSettings {
    // Darstellung
    int theme = 0;
    bool shadows = true;
    bool showLegal = true;
    bool showCoords = true;
    bool showMoveList = true;
    bool autoRotate = true;  // Brett im lokalen Spiel zum Spieler am Zug drehen
    int animSpeed = 1;       // 0 langsam, 1 normal, 2 schnell, 3 aus
    // Vorgaben fuer neue Partien
    int mode = 1;            // 0 lokal, 1 Computer
    int colorChoice = 0;     // 0 Weiss, 1 Schwarz, 2 Zufall
    int aiLevel = 2;
    // Netzwerk
    std::string lastHost = "127.0.0.1";
    int port = 5555;

    void load(const std::string& configDir);
    void save(const std::string& configDir) const;
};

}  // namespace checkers
