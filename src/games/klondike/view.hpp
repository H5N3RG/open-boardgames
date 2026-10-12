#pragma once
// Darstellung des Kartentischs: Tisch, Karten aus dem Atlas, Schatten, Bewegung.
#include <string>

#include "klondike.hpp"
#include "raylib.h"
#include "shell/render3d.hpp"

namespace klondike {

struct KlondikeSettings;

struct Theme {
    const char* name;
    Color felt, rim, skyTop, skyBottom;
};
extern const Theme THEMES[];
extern const int THEME_COUNT;
struct BackColor {
    const char* name;
    Color color;
};
extern const BackColor BACKS[];
extern const int BACK_COUNT;

// Karten, die gerade mit der Maus gehalten werden
struct Drag {
    bool active = false;
    int pile = -1, index = -1;  // ab dieser Karte aufwaerts
    Vector2 pos{};              // Tischposition der untersten gehaltenen Karte
    int dropPile = -1;          // Stapel, der die Karten annehmen wuerde
};

class TableView {
public:
    bool init(const std::string& assetDir);
    void shutdown();

    // Zielpositionen aus der Stellung uebernehmen; instant setzt die Karten sofort dorthin
    void sync(const State& st, int drawCount, bool instant = false);
    void gatherAt(int pile);  // alle Karten auf einen Stapel legen (Start der Geb-Animation)
    void update(float dt, int animSpeed);
    void draw(const State& st, int drawCount, const Drag& drag, const KlondikeSettings& s);

    bool tablePoint(Vector2 mouse, Vector2& out) const;  // Mausposition auf der Tischebene
    // Oberste Karte unter dem Punkt; index -1 = leerer Stapelplatz
    bool hit(const State& st, int drawCount, Vector2 p, int& pile, int& index) const;

    static Vector2 slot(int pile);
    static Vector2 cardPos(const State& st, int drawCount, int pile, int index);

private:
    LitShader lit_;
    OrbitCamera camera_;
    Model felt_{}, rim_{};
    Texture2D atlas_{}, texShadow_{};
    Vector2 pos_[52]{}, target_[52]{};
    float flip_[52]{};      // 0 = Rueckseite, 1 = Vorderseite
    bool faceUp_[52]{};

    void fitCamera();
    void quad(Vector2 center, float y, float w, float h, Rectangle src, Texture2D tex, Color c);
    void card(int col, int row, Vector2 center, float y, float scaleX, Color c);
};

}  // namespace klondike
