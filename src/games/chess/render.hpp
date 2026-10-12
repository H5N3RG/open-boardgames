#pragma once
// 3D-Darstellung: Brett, Figuren, Spiegelungen, Markierungen, Animationen, Kamera.
#include <string>
#include <vector>

#include "chess.hpp"
#include "raylib.h"
#include "shell/render3d.hpp"

struct ChessSettings;

struct BoardTheme {
    const char* name;
    Color light, dark, frame;
    float reflect;
    Color skyTop, skyBottom;
};
struct PieceTheme {
    const char* name;
    Color white, black;
    float spec, shininess;
};
extern const BoardTheme BOARD_THEMES[];
extern const int BOARD_THEME_COUNT;
extern const PieceTheme PIECE_THEMES[];
extern const int PIECE_THEME_COUNT;

struct Highlights {
    int selected = -1;
    std::vector<chess::Move> targets;
    int lastFrom = -1, lastTo = -1;
    int checkSq = -1;
    int hover = -1;
};

class Scene {
public:
    bool init(const std::string& assetDir);
    void shutdown();

    void update(float dt, bool cameraInput);
    void setViewSide(int color, bool instant = false);
    void setOrbit(bool on) { cam_.autoOrbit = on; }
    void resetCamera();
    void setView(float pitch, float dist) { cam_.pitch = pitch; cam_.dist = dist; }
    int facingColor() const;  // Farbe, deren Grundreihe der Kamera zugewandt ist

    // Animation fuer einen Zug; 'before' ist die Stellung vor dem Zug
    void animateMove(const chess::Position& before, const chess::Move& m, float duration);
    void clearAnimations() { anims_.clear(); fades_.clear(); }
    bool animating() const { return !anims_.empty(); }

    void draw(const chess::Position& pos, const Highlights& h, const ChessSettings& s);
    int pickSquare(Vector2 mouse, const chess::Position& pos) const;

    static Vector3 squareCenter(int sq);

private:
    struct Anim { int to, from; float t, dur, lift; };
    struct Fade { int piece, sq; float t, delay; };

    LitShader lit_;
    Model pieces_[7]{};
    Model frame_{}, square_{}, quad_{};
    Texture2D texShadow_{}, texDot_{}, texRing_{}, texGlow_{};
    OrbitCamera cam_;
    std::vector<Anim> anims_;
    std::vector<Fade> fades_;

    void drawPiece(int piece, Vector3 pos, Color tint, float scaleY, float alpha);
    void drawQuad(int sq, Texture2D tex, Color c, float size, float y);
    Color pieceColor(int piece, const ChessSettings& s) const;
};
