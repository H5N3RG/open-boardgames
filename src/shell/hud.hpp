#pragma once
// Gemeinsame HUD-Bausteine fuer laufende Partien: Spielerkaesten, Statuszeile,
// Zugliste, Bedienzeile, Chat-Eingabe. Ein Spiel setzt daraus zusammen, was
// es braucht, und zeichnet Eigenes mit gui:: dazu. Ist das Bild zu schmal fuer
// alles nebeneinander (Hochformat), ruecken Status und Zugliste unter den
// oberen Spielerkasten.
#include <string>
#include <vector>

#include "raylib.h"

#include "gui.hpp"

namespace hud {

enum class Slot { Top, Bottom };

struct Player {
    std::string name;            // inklusive Farbmarke, z.B. "○ Anna"
    bool active = false;         // ist am Zug
    std::string side;            // rechts oben, z.B. Uhr (leer = nichts)
    Color sideColor = gui::col::TEXT;
    std::string detail;          // zweite Zeile, z.B. geschlagene Figuren
    float detailSize = 20;
};

void playerBox(Slot slot, const Player& p);                    // links oben bzw. links unten
void status(const std::string& text, Color color = gui::col::TEXT);  // Mitte oben
void moveList(const std::vector<std::string>& plies, float width = 250);  // rechts, zwei Halbzuege pro Zeile

// Bedienzeile rechts unten. Mit Maus und Tastatur ist das der Hinweistext keys;
// auf dem Touchscreen stehen dort Schaltflaechen fuer das, was sonst Tasten
// ausloesen (Menue, im Netzwerkspiel Chat). Ein Tipp wird erst im folgenden
// Frame geliefert, damit er nicht zugleich das Menue bedient, das er oeffnet.
enum class Action { None, Menu, Chat };
Action controls(const std::string& keys, bool chat);

// Hilfezeilen zur Bedienung auf dem Touchscreen, die in jedem Spiel gleich
// sind (Kamera, Menue); fuer die Hilfeseite der Spiele.
void touchHelp(gui::Menu& menu);

// Chat-Eingabezeile; solange Editing geliefert wird, jedes Frame aufrufen.
enum class Chat { Editing, Sent, Cancelled };
Chat chatInput(std::string& text);

}  // namespace hud
