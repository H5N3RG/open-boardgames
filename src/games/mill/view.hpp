#pragma once
// 3D-Darstellung des Muehlebretts: Brett, Steine, Ablage, Markierungen, Animationen.
#include <string>
#include <vector>

#include "mill.hpp"
#include "raylib.h"
#include "shell/render3d.hpp"

namespace mill {

struct MillSettings;

struct Theme {
    const char* name;
    Color board, frame, inlay, white, black;
    float spec, shininess;
    Color skyTop, skyBottom;
};
extern const Theme THEMES[];
extern const int THEME_COUNT;

struct Marks {
    int selected = -1;
    int hover = -1;
    int lastFrom = -1, lastTo = -1;
    std::vector<int> targets;    // moegliche Zielpunkte
    std::vector<int> removable;  // Steine, die gerade genommen werden duerfen
    std::vector<int> mill;       // Punkte der eben geschlossenen Muehle
};

class BoardView {
public:
    OrbitCamera camera;

    bool init(const std::string& assetDir);
    void shutdown();
    void update(float dt, bool cameraInput);
    void resetCamera();

    // Animation fuer einen Zug; 'before' ist die Stellung davor
    void animate(const State& before, const Move& m, float duration);
    void fadeOut(int side, int point) { fades_.push_back({side, point, 0, 0}); }  // genommener Stein
    void clearAnimations() { anims_.clear(); fades_.clear(); }
    bool animating() const { return !anims_.empty(); }

    void draw(const State& st, const Marks& marks, const MillSettings& s);
    int pick(Vector2 mouse, const State& st) const;  // Punkt unter der Maus oder -1

    static Vector3 pointPos(int p);
    static Vector3 reservePos(int side, int index);  // Ablageplatz eines noch nicht gesetzten Steins

private:
    struct Anim { int to; Vector3 from; float t, dur, lift; };
    struct Fade { int side, point; float t, delay; };

    LitShader lit_;
    Model stone_{}, board_{}, inlay_{}, frame_{}, quad_{};
    Texture2D texShadow_{}, texDot_{}, texRing_{}, texGlow_{};
    std::vector<Anim> anims_;
    std::vector<Fade> fades_;

    void drawDecal(Vector3 p, Texture2D tex, Color c, float size, float y);
};

}  // namespace mill
