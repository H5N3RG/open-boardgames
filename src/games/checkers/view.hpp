#pragma once
// 3D-Darstellung des Damebretts: Felder, Steine, Ablagen, Markierungen, Animationen.
#include <string>
#include <vector>

#include "checkers.hpp"
#include "raylib.h"
#include "shell/render3d.hpp"

namespace checkers {

struct CheckersSettings;

struct Theme {
    const char* name;
    Color light, dark, frame, white, black;
    float spec, shininess;
    Color skyTop, skyBottom;
};
extern const Theme THEMES[];
extern const int THEME_COUNT;

struct Marks {
    int selected = -1;
    int hover = -1;
    int lastFrom = -1, lastTo = -1;
    std::vector<int> targets;   // moegliche naechste Landefelder
    std::vector<int> movable;   // Steine, die ziehen duerfen (bei Schlagzwang hervorgehoben)
    std::vector<int> captured;  // in der laufenden Schlagfolge bereits geschlagene Steine
    bool mustCapture = false;
};

class BoardView {
public:
    OrbitCamera camera;

    bool init(const std::string& assetDir);
    void shutdown();
    void update(float dt, bool cameraInput);
    void resetCamera();

    // Animation fuer einen Zug ab dem Pfadfeld fromIndex; 'before' ist die Stellung vor dem Zug
    void animate(const State& before, const Move& m, float duration, int fromIndex = 0);
    void clearAnimations() { anims_.clear(); fades_.clear(); }
    bool animating() const { return !anims_.empty(); }

    void draw(const State& st, const Marks& marks, const CheckersSettings& s);
    int pick(Vector2 mouse, const State& st) const;  // Feld unter der Maus oder -1

    static Vector3 squarePos(int sq);
    static Vector3 trayPos(int side, int index);  // Ablageplatz des index-ten geschlagenen Steins von 'side'

private:
    struct Anim { int to, piece; std::vector<Vector3> way; float t, seg, lift; };
    struct Fade { int piece, sq; float t, delay; };

    LitShader lit_;
    Model man_{}, king_{}, tilesLight_{}, tilesDark_{}, frame_{}, quad_{};
    Texture2D texShadow_{}, texDot_{}, texRing_{}, texGlow_{}, texSquare_{};
    std::vector<Anim> anims_;
    std::vector<Fade> fades_;

    void drawPiece(int piece, Vector3 pos, const Theme& th, float alpha = 1.0f);
    void drawDecal(Vector3 p, Texture2D tex, Color c, float size, float y);
};

}  // namespace checkers
