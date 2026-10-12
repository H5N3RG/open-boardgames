#pragma once
// Vertrag zwischen Anwendung (Shell) und einem Spiel.
//
// Der Vertrag regelt nur den Lebenszyklus und die Einbettung in die Anwendung.
// Regeln, Brettdarstellung, KI, Netzwerkprotokoll und Spiel-Oberflaeche gehoeren
// vollstaendig dem Spiel; die Shell weiss darueber nichts.
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace gui {
class Menu;
}
class Shell;

class GameModule {
public:
    virtual ~GameModule() = default;

    // Ressourcen laden / freigeben. Die Shell bleibt waehrend der gesamten
    // Laufzeit des Spiels gueltig. Bei false wird das Spiel nicht gestartet.
    virtual bool start(Shell& shell) = 0;
    virtual void stop() = 0;

    // Einmal pro Frame, in dieser Reihenfolge. draw() zeichnet das gesamte Bild
    // des Spiels inklusive eigener Menues und HUD. Solange Shell::modal() gilt,
    // liegt ein Dialog der Anwendung darueber: weiterzeichnen, aber keine
    // Eingaben verarbeiten.
    virtual void update(float dt) = 0;
    virtual void draw() = 0;

    // Eigene Reiter im gemeinsamen Einstellungsdialog (optional). Widget-IDs
    // des Spiels muessen kleiner als SHELL_ID_BASE sein; settingChanged() meldet
    // die ID des gerade geaenderten Widgets.
    virtual std::vector<std::string> settingsTabs() const { return {}; }
    virtual void buildSettingsTab(int /*tab*/, gui::Menu& /*menu*/) {}
    virtual void settingChanged(int /*id*/) {}

    // Entwicklerhilfe (--scene): vordefinierten Zustand herstellen.
    virtual void debugScene(const std::string& /*name*/) {}
};

constexpr int SHELL_ID_BASE = 9000;

struct GameInfo {
    std::string id;       // stabil, klein geschrieben: Verzeichnisname fuer Assets und Daten
    std::string name;     // Anzeigename
    std::string tagline;  // kurze Beschreibung fuer die Spielauswahl
    std::function<std::unique_ptr<GameModule>()> create;
};
