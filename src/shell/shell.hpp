#pragma once
// Anwendung: Fenster, Spielauswahl, gemeinsame Einstellungen, Dialoge und
// Meldungen. Startet und beendet Spiele (GameModule) und stellt ihnen die
// gemeinsamen Dienste bereit.
#include <memory>
#include <string>
#include <vector>

#include "game_module.hpp"
#include "gui.hpp"
#include "raylib.h"
#include "settings.hpp"

class Shell {
public:
    void addGame(GameInfo info) { games_.push_back(std::move(info)); }
    void run();

    // Startoptionen (Kommandozeile)
    std::string startGame;   // Spiel-ID: direkt in dieses Spiel starten
    std::string startScene;  // Entwicklerhilfe, siehe GameModule::debugScene
    std::string shotFile;    // Screenshot speichern und beenden
    int windowWidth = 1280, windowHeight = 800;
    int shotFrames = 90;

    // ---- Dienste fuer Spiele
    AppSettings& settings() { return cfg_; }
    std::string assetDir(const std::string& gameId) const;   // mitgelieferte Daten des Spiels
    std::string configDir(const std::string& gameId) const;  // Einstellungen des Spiels
    std::string dataDir(const std::string& gameId) const;    // Spielstaende, Exporte

    void toast(const std::string& text, Color color = gui::col::TEXT);
    void message(const std::string& title, const std::string& text);
    void openSettings();
    void exitToCollection();  // wirkt nach dem laufenden Frame
    bool modal() const { return settingsOpen_ || messageOpen_; }

private:
    struct Toast {
        std::string text;
        double time;
        Color color;
    };

    AppSettings cfg_;
    std::string assetRoot_;
    std::vector<GameInfo> games_;
    std::unique_ptr<GameModule> active_;
    std::string activeId_;
    bool quit_ = false, exitRequested_ = false;
    bool settingsOpen_ = false, messageOpen_ = false;
    int settingsTab_ = 0;
    std::string msgTitle_, msgText_;
    std::vector<Toast> toasts_;

    void initWindow();
    bool launch(const GameInfo& g);
    void closeGame();
    void drawBackdrop();
    void runCollection();
    void runSettings();
    void runMessage();
    void applySetting(int id);
    void drawToasts();
};
