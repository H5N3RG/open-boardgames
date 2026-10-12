#pragma once
// Gemeinsame HUD-Bausteine fuer laufende Partien: Spielerkaesten, Statuszeile,
// Zugliste, Hinweiszeile, Chat-Eingabe. Ein Spiel setzt daraus zusammen, was
// es braucht, und zeichnet Eigenes mit gui:: dazu.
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
void hint(const std::string& text);                            // rechts unten

// Chat-Eingabezeile; solange Editing geliefert wird, jedes Frame aufrufen.
enum class Chat { Editing, Sent, Cancelled };
Chat chatInput(std::string& text);

}  // namespace hud
