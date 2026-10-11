#pragma once
#include <string>

struct Settings {
    // Anzeige
    bool fullscreen = false;
    bool vsync = true;
    bool msaa = true;
    int boardTheme = 0;
    int pieceTheme = 0;
    bool reflections = true;
    bool shadows = true;
    float uiAlpha = 0.62f;
    // Spiel
    bool autoRotate = true;   // Brett im lokalen Spiel zum Spieler am Zug drehen
    bool showLegal = true;
    bool showCoords = true;
    bool showMoveList = true;
    int animSpeed = 1;        // 0 langsam, 1 normal, 2 schnell, 3 aus
    float volume = 0.7f;
    // Vorgaben fuer neue Partien
    int mode = 1;             // 0 lokal, 1 Computer
    int colorChoice = 0;      // 0 Weiss, 1 Schwarz, 2 Zufall
    int aiLevel = 2;
    int timeControl = 0;
    // Netzwerk
    std::string playerName = "Spieler";
    std::string lastHost = "127.0.0.1";
    int port = 5555;

    void load();
    void save() const;
    static std::string configDir();
};

struct TimeControl {
    const char* name;
    int baseSec;
    int incSec;
};
extern const TimeControl TIME_CONTROLS[];
extern const int TIME_CONTROL_COUNT;
