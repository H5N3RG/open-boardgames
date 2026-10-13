#pragma once
// 3D-Darstellung des Kartenbretts: Spielflaeche, Rahmen mit Kartensockeln, Karten, Bewegung.
//
// Vorn und hinten ist in den Rahmen ein keilfoermiger Sockel eingearbeitet, an
// dessen Schraege die Handkarten des jeweiligen Spielers lehnen. Die Karten
// haben zwei Seiten: Wer um das Brett herumschaut, sieht von den Karten des
// Gegners statt des Bildes nur ein Fragezeichen.
#include <string>
#include <vector>

#include "maumau.hpp"
#include "raylib.h"
#include "shell/render3d.hpp"

namespace maumau {

struct MauMauSettings;

struct Theme {
    const char* name;
    Color surface, frame, inlay;
    float spec, shininess;  // Glanz der Spielflaeche
    Color skyTop, skyBottom;
};
extern const Theme THEMES[];
extern const int THEME_COUNT;
struct BackColor {
    const char* name;
    Color color;
};
extern const BackColor BACKS[];
extern const int BACK_COUNT;

class TableView {
public:
    OrbitCamera camera;

    bool init(const std::string& assetDir);
    void shutdown();
    void resetCamera();

    void reset();  // neue Runde: alle Karten kommen wieder vom Talon
    // Tisch aus Sicht des Spielers uebernehmen; instant setzt die Karten sofort an ihren Platz
    void sync(const Table& t, bool instant = false);
    void update(float dt, int animSpeed, bool cameraInput);
    // hover: Index der Handkarte unter der Maus (-1 = keine), sie wird angehoben
    void draw(const Table& t, const Rules& rules, const MauMauSettings& s, int hover);

    int handAt(Vector2 mouse) const;    // Index der Handkarte unter der Maus, -1 = keine
    bool stockAt(Vector2 mouse) const;  // Maus ueber dem Talon

private:
    // Lage einer Karte: Mittelpunkt, Neigung um die Querachse (0 = liegt offen, PI = liegt verdeckt),
    // Drehung um die Hochachse
    struct Pose {
        Vector3 c{};
        float tilt = 0, yaw = 0;
    };
    struct Anim {
        Pose cur, target;
        float pileYaw = 0;  // so wurde die Karte abgelegt
        bool shown = false;
    };

    LitShader lit_;
    Model board_{}, inlay_{}, frame_{};
    Texture2D atlas_{}, texShadow_{};
    Anim cards_[52];           // Karten, deren Wert der Spieler kennt
    std::vector<Card> hand_;   // eigene Hand in Reihenfolge
    std::vector<Card> pile_;   // zuletzt gesehene Ablagekarten, oberste hinten
    std::vector<Pose> opp_;    // Karten des Gegners, Wert unbekannt
    int stockCount_ = 0, discardCount_ = 0;

    static Pose rackPose(int seat, int index, int count);
    static Pose stockPose(int height, float yaw = 0);
    static Pose pilePose(Card c, int height, float yaw);
    void quad(const Pose& p, float w, float h, Rectangle src, Texture2D tex, Color c, bool mirror = false);
    void card(const Pose& p, Rectangle front, Color frontTint, Color backTint);
    void shadow(const Pose& p, float lift);
    bool facing(const Pose& p) const;  // schaut die Kamera auf die Vorderseite?
    bool rayHit(Vector2 mouse, const Pose& p) const;
};

}  // namespace maumau
