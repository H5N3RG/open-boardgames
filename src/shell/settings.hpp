#pragma once
// Einstellungen der Anwendung (fuer alle Spiele gleich). Spielspezifisches
// speichert jedes Spiel selbst, z.B. games/chess/settings.hpp.
#include <string>

struct AppSettings {
    // Anzeige
    int language = 0; // 0 system, 1 German, 2 English
    bool fullscreen = false;
    bool vsync = true;
    bool msaa = true;
    float uiAlpha = 0.62f;
    // Ton
    float volume = 0.7f;
    // Profil
    std::string playerName = "Spieler";

    void load();
    void save() const;
};
