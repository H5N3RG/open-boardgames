#include "render.hpp"

#include <algorithm>
#include <cmath>
#include <functional>

#include "shell/gui.hpp"
#include "raylib.h"
#include "raymath.h"
#include "rlgl.h"
#include "settings.hpp"
#include "shell/platform.hpp"
#include "shell/render3d.hpp"

using namespace chess;

const BoardTheme BOARD_THEMES[] = {
    {"Holz", {226, 190, 142, 255}, {140, 92, 52, 255}, {88, 52, 28, 255}, 0.14f,
     {56, 72, 104, 255}, {14, 16, 26, 255}},
    {"Marmor", {232, 232, 226, 255}, {112, 118, 130, 255}, {58, 60, 68, 255}, 0.30f,
     {70, 74, 88, 255}, {16, 16, 20, 255}},
    {"Turnier", {238, 238, 210, 255}, {118, 150, 86, 255}, {66, 48, 34, 255}, 0.10f,
     {50, 78, 70, 255}, {12, 20, 18, 255}},
    {"Mitternacht", {128, 148, 190, 255}, {38, 48, 82, 255}, {22, 24, 38, 255}, 0.38f,
     {36, 30, 74, 255}, {6, 6, 16, 255}},
};
const int BOARD_THEME_COUNT = sizeof(BOARD_THEMES) / sizeof(BOARD_THEMES[0]);

const PieceTheme PIECE_THEMES[] = {
    {"Elfenbein & Ebenholz", {242, 232, 208, 255}, {48, 42, 42, 255}, 0.45f, 40},
    {"Gold & Silber", {236, 188, 84, 255}, {168, 174, 190, 255}, 0.9f, 64},
    {"Rubin & Saphir", {210, 44, 56, 255}, {44, 76, 200, 255}, 0.75f, 80},
    {"Ahorn & Nussbaum", {226, 196, 150, 255}, {104, 64, 38, 255}, 0.2f, 20},
};
const int PIECE_THEME_COUNT = sizeof(PIECE_THEMES) / sizeof(PIECE_THEMES[0]);

namespace {

const float PIECE_HEIGHT[7] = {0, 0.56f, 0.8f, 0.82f, 0.68f, 0.9f, 1.07f};
}  // namespace

Vector3 Scene::squareCenter(int sq) { return {fileOf(sq) - 3.5f, 0.0f, 3.5f - rankOf(sq)}; }

bool Scene::init(const std::string& dir) {
    lit_.load();

    const char* names[7] = {nullptr, "pawn", "knight", "bishop", "rook", "queen", "king"};
    bool ok = true;
    for (int t = PAWN; t <= KING; t++) {
        std::string p = platform::join(dir, std::string("models/") + names[t] + ".glb");
        pieces_[t] = LoadModel(p.c_str());
        if (pieces_[t].meshCount == 0) ok = false;
        lit_.use(pieces_[t]);
    }
    frame_ = LoadModel(platform::join(dir, "models/frame.glb").c_str());
    if (frame_.meshCount == 0) ok = false;
    lit_.use(frame_);
    square_ = LoadModelFromMesh(GenMeshCube(1.0f, 0.12f, 1.0f));
    lit_.use(square_);
    quad_ = LoadModelFromMesh(GenMeshPlane(1.0f, 1.0f, 1, 1));
    lit_.use(quad_);

    texShadow_ = makeAlphaTexture(128, [](float u, float v) {
        float d = std::sqrt(u * u + v * v);
        return 0.75f * (1 - smoothstep(0.25f, 1.0f, d));
    });
    texDot_ = makeAlphaTexture(128, [](float u, float v) {
        float d = std::sqrt(u * u + v * v);
        return 1 - smoothstep(0.88f, 1.0f, d);
    });
    texRing_ = makeAlphaTexture(128, [](float u, float v) {
        float d = std::sqrt(u * u + v * v);
        return smoothstep(0.68f, 0.76f, d) * (1 - smoothstep(0.9f, 0.98f, d));
    });
    texGlow_ = makeAlphaTexture(128, [](float u, float v) {
        float d = std::max(std::fabs(u), std::fabs(v));
        return 0.35f + 0.65f * smoothstep(0.7f, 0.98f, d);
    });

    update(0, false);
    return ok;
}

void Scene::shutdown() {
    for (int t = PAWN; t <= KING; t++) UnloadModel(pieces_[t]);
    UnloadModel(frame_);
    UnloadModel(square_);
    UnloadModel(quad_);
    UnloadTexture(texShadow_);
    UnloadTexture(texDot_);
    UnloadTexture(texRing_);
    UnloadTexture(texGlow_);
    lit_.unload();
}

void Scene::setViewSide(int color, bool instant) { cam_.seekYaw(color == SIDE_WHITE ? 0.0f : PI, instant); }

void Scene::resetCamera() {
    cam_.pitch = 0.92f;
    cam_.dist = 14.5f;
}

int Scene::facingColor() const { return std::cos(cam_.yaw) >= 0 ? SIDE_WHITE : SIDE_BLACK; }

void Scene::update(float dt, bool input) {
    cam_.update(dt, input);
    for (auto& a : anims_) a.t += dt;
    anims_.erase(std::remove_if(anims_.begin(), anims_.end(), [](const Anim& a) { return a.t >= a.dur; }),
                 anims_.end());
    for (auto& f : fades_) f.t += dt;
    fades_.erase(std::remove_if(fades_.begin(), fades_.end(), [](const Fade& f) { return f.t > f.delay + 0.45f; }),
                 fades_.end());
}

void Scene::animateMove(const Position& before, const Move& m, float dur) {
    anims_.clear();
    fades_.clear();
    if (dur <= 0) return;
    int piece = before.board[m.from];
    float dx = float(fileOf(m.to) - fileOf(m.from)), dz = float(rankOf(m.to) - rankOf(m.from));
    float dist = std::sqrt(dx * dx + dz * dz);
    float d = dur * std::clamp(0.6f + dist * 0.08f, 0.6f, 1.2f);
    float lift = typeOf(piece) == KNIGHT ? 0.7f : 0.12f + dist * 0.02f;
    anims_.push_back({m.to, m.from, 0, d, lift});
    if (m.flags & CASTLE) {
        int rf = m.to > m.from ? m.from + 3 : m.from - 4, rt = m.to > m.from ? m.from + 1 : m.from - 1;
        anims_.push_back({rt, rf, -d * 0.4f, d, 0.35f});
    }
    if (m.flags & EN_PASSANT) {
        int cap = m.to + (before.side == SIDE_WHITE ? -8 : 8);
        fades_.push_back({before.board[cap], cap, 0, d * 0.7f});
    } else if (before.board[m.to]) {
        fades_.push_back({before.board[m.to], m.to, 0, d * 0.7f});
    }
}

Color Scene::pieceColor(int piece, const ChessSettings& s) const {
    const PieceTheme& th = PIECE_THEMES[std::clamp(s.pieceTheme, 0, PIECE_THEME_COUNT - 1)];
    return colorOf(piece) == SIDE_WHITE ? th.white : th.black;
}

void Scene::drawPiece(int piece, Vector3 pos, Color tint, float scaleY, float alpha) {
    tint.a = (unsigned char)(255 * alpha);
    // nur Springer blicken zum Gegner; Koenigskreuz und Laeuferschlitz bleiben quer zur Grundreihe
    float angle = typeOf(piece) != KNIGHT ? 0.0f : colorOf(piece) == SIDE_WHITE ? 90.0f : -90.0f;
    if (scaleY < 0) pos.y = -pos.y;
    DrawModelEx(pieces_[typeOf(piece)], pos, {0, 1, 0}, angle, {1, scaleY, 1}, tint);
}

void Scene::drawQuad(int sq, Texture2D tex, Color c, float size, float y) {
    quad_.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture = tex;
    Vector3 p = squareCenter(sq);
    p.y = y;
    DrawModelEx(quad_, p, {0, 1, 0}, 0, {size, 1, size}, c);
}

void Scene::draw(const Position& pos, const Highlights& h, const ChessSettings& s) {
    const BoardTheme& bt = BOARD_THEMES[std::clamp(s.boardTheme, 0, BOARD_THEME_COUNT - 1)];
    const PieceTheme& pt = PIECE_THEMES[std::clamp(s.pieceTheme, 0, PIECE_THEME_COUNT - 1)];

    DrawRectangleGradientV(0, 0, GetScreenWidth(), GetScreenHeight(), bt.skyTop, bt.skyBottom);

    // Position jeder Figur (inkl. Animation) bestimmen
    struct Drawn { int piece; Vector3 p; };
    std::vector<Drawn> drawn;
    for (int sq = 0; sq < 64; sq++) {
        int pc = pos.board[sq];
        if (!pc) continue;
        Vector3 p = squareCenter(sq);
        for (const Anim& a : anims_) {
            if (a.to != sq) continue;
            float t = std::clamp(a.t / a.dur, 0.0f, 1.0f);
            float e = t * t * (3 - 2 * t);
            p = Vector3Lerp(squareCenter(a.from), squareCenter(a.to), e);
            p.y = std::sin(t * PI) * a.lift;
        }
        drawn.push_back({pc, p});
    }

    lit_.setViewPos(cam_.cam.position);

    BeginMode3D(cam_.cam);
    rlEnableDepthTest();

    // 1. Spiegelbilder unterhalb der Brettebene
    if (s.reflections) {
        rlDisableBackfaceCulling();
        lit_.set(true, pt.spec * 0.5f, pt.shininess);
        for (auto& d : drawn) drawPiece(d.piece, d.p, pieceColor(d.piece, s), -1, 1);
        rlEnableBackfaceCulling();
    }

    // 2. Rahmen
    lit_.set(true, 0.25f, 24);
    DrawModel(frame_, {0, 0, 0}, 1, bt.frame);

    // 3. Felder (bei Spiegelung leicht durchscheinend)
    lit_.set(true, 0.35f, 48);
    unsigned char alpha = s.reflections ? (unsigned char)(255 * (1 - bt.reflect)) : 255;
    for (int sq = 0; sq < 64; sq++) {
        Color c = ((fileOf(sq) + rankOf(sq)) & 1) ? bt.light : bt.dark;
        c.a = alpha;
        Vector3 p = squareCenter(sq);
        p.y = -0.06f;
        DrawModel(square_, p, 1, c);
    }

    // 4. Markierungen und Schatten (unbeleuchtet, ohne Tiefenschreiben)
    lit_.set(false);
    rlDisableDepthMask();
    if (h.lastFrom >= 0) drawQuad(h.lastFrom, texGlow_, {255, 230, 90, 90}, 1.0f, 0.004f);
    if (h.lastTo >= 0) drawQuad(h.lastTo, texGlow_, {255, 230, 90, 120}, 1.0f, 0.004f);
    if (h.checkSq >= 0) {
        float pulse = 0.75f + 0.25f * std::sin((float)GetTime() * 6);
        drawQuad(h.checkSq, texShadow_, {255, 40, 30, (unsigned char)(255 * pulse)}, 1.25f, 0.006f);
    }
    if (h.hover >= 0) drawQuad(h.hover, texGlow_, {255, 255, 255, 70}, 1.0f, 0.005f);
    if (h.selected >= 0) drawQuad(h.selected, texGlow_, {90, 200, 255, 200}, 1.0f, 0.007f);
    if (s.shadows)
        for (auto& d : drawn) {
            Vector3 p = d.p;
            float sz = 0.95f + p.y * 0.4f;
            quad_.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture = texShadow_;
            DrawModelEx(quad_, {p.x + 0.06f, 0.003f, p.z + 0.04f}, {0, 1, 0}, 0, {sz, 1, sz},
                        {0, 0, 0, (unsigned char)(170 / (1 + p.y * 2))});
        }
    if (s.showLegal)
        for (const Move& m : h.targets) {
            bool cap = (m.flags & CAPTURE) != 0;
            drawQuad(m.to, cap ? texRing_ : texDot_, {60, 210, 120, 210}, cap ? 0.95f : 0.32f, 0.008f);
        }
    rlEnableDepthMask();

    // 5. Figuren
    lit_.set(true, pt.spec, pt.shininess);
    for (auto& d : drawn) drawPiece(d.piece, d.p, pieceColor(d.piece, s), 1, 1);

    // 6. geschlagene Figuren versinken und verblassen
    for (const Fade& f : fades_) {
        float t = std::clamp((f.t - f.delay) / 0.45f, 0.0f, 1.0f);
        Vector3 p = squareCenter(f.sq);
        p.y = -t * 0.5f;
        drawPiece(f.piece, p, pieceColor(f.piece, s), 1, 1 - t);
    }
    EndMode3D();

    // Koordinaten am Rahmen
    if (s.showCoords) {
        float side = std::cos(cam_.yaw) >= 0 ? 1.0f : -1.0f;
        for (int i = 0; i < 8; i++) {
            Vector2 a = GetWorldToScreen({i - 3.5f, 0.03f, side * 4.25f}, cam_.cam);
            Vector2 b = GetWorldToScreen({-side * 4.25f, 0.03f, 3.5f - i}, cam_.cam);
            std::string f(1, char('a' + i)), r(1, char('1' + i));
            Vector2 fm = gui::measure(f, 18), rm = gui::measure(r, 18);
            gui::text(f, a.x - fm.x / 2, a.y - fm.y / 2, 18, {235, 225, 205, 210});
            gui::text(r, b.x - rm.x / 2, b.y - rm.y / 2, 18, {235, 225, 205, 210});
        }
    }
}

int Scene::pickSquare(Vector2 mouse, const Position& pos) const {
    Ray ray = GetScreenToWorldRay(mouse, cam_.cam);
    float best = 1e9f;
    int bestSq = -1;
    for (int sq = 0; sq < 64; sq++) {
        int pc = pos.board[sq];
        if (!pc) continue;
        Vector3 c = squareCenter(sq);
        BoundingBox bb = {{c.x - 0.28f, 0, c.z - 0.28f}, {c.x + 0.28f, PIECE_HEIGHT[typeOf(pc)], c.z + 0.28f}};
        RayCollision hit = GetRayCollisionBox(ray, bb);
        if (hit.hit && hit.distance < best) { best = hit.distance; bestSq = sq; }
    }
    if (std::fabs(ray.direction.y) > 1e-5f) {
        float t = -ray.position.y / ray.direction.y;
        if (t > 0 && t < best) {
            Vector3 p = Vector3Add(ray.position, Vector3Scale(ray.direction, t));
            int f = int(std::floor(p.x + 4)), r = int(std::floor(4 - p.z));
            if (f >= 0 && f < 8 && r >= 0 && r < 8) { best = t; bestSq = makeSquare(f, r); }
        }
    }
    return bestSq;
}
