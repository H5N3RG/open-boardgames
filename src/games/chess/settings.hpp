#pragma once
// Einstellungen des Schachmoduls (Darstellung, Spielhilfen, Vorgaben fuer neue Partien).
#include <string>

struct ChessSettings {
    // Darstellung
    int boardTheme = 0;
    int pieceTheme = 0;
    bool reflections = true;
    bool shadows = true;
    // Spiel
    bool autoRotate = true;   // Brett im lokalen Spiel zum Spieler am Zug drehen
    bool showLegal = true;
    bool showCoords = true;
    bool showMoveList = true;
    int animSpeed = 1;        // 0 langsam, 1 normal, 2 schnell, 3 aus
    // Vorgaben fuer neue Partien
    int mode = 1;             // 0 lokal, 1 Computer
    int colorChoice = 0;      // 0 Weiss, 1 Schwarz, 2 Zufall
    int aiLevel = 2;
    int timeControl = 0;
    // Netzwerk
    std::string lastHost = "127.0.0.1";
    int port = 5555;

    void load(const std::string& configDir);
    void save(const std::string& configDir) const;
};

struct TimeControl {
    const char* name;
    int baseSec;
    int incSec;
};
extern const TimeControl TIME_CONTROLS[];
extern const int TIME_CONTROL_COUNT;
