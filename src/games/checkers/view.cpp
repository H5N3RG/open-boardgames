#include "view.hpp"

#include <algorithm>
#include <cmath>

#include "raymath.h"
#include "rlgl.h"
#include "settings.hpp"
#include "shell/gui.hpp"
#include "shell/platform.hpp"

namespace checkers {

const Theme THEMES[] = {
    {"Klassisch", {226, 196, 150, 255}, {112, 70, 42, 255}, {70, 42, 26, 255},
     {238, 228, 204, 255}, {52, 44, 44, 255}, 0.45f, 40, {56, 72, 104, 255}, {14, 16, 26, 255}},
    {"Turnier", {236, 232, 208, 255}, {66, 120, 80, 255}, {58, 44, 34, 255},
     {244, 240, 228, 255}, {180, 50, 44, 255}, 0.5f, 48, {50, 78, 70, 255}, {12, 20, 18, 255}},
    {"Mitternacht", {132, 150, 190, 255}, {40, 50, 86, 255}, {22, 24, 38, 255},
     {232, 226, 210, 255}, {224, 160, 60, 255}, 0.7f, 64, {36, 30, 74, 255}, {6, 6, 16, 255}},
};
const int THEME_COUNT = sizeof(THEMES) / sizeof(THEMES[0]);

namespace {
// Geometrie der Modelle, siehe blender/make_checkers_assets.py
const float PIECE_R = 0.37f, PIECE_H = 0.15f;
const float TRAY_X = 4.0f + 1.4f / 2;  // Mitte der Ablagemulde
const float TRAY_Y = 0.03f;            // Boden der Ablagemulde
}  // namespace

Vector3 BoardView::squarePos(int sq) { return {fileOf(sq) - 3.5f, 0.0f, 3.5f - rankOf(sq)}; }

// Geschlagene Steine liegen zu zweit gestapelt: weisse links, schwarze rechts.
Vector3 BoardView::trayPos(int side, int index) {
    float z = (index / 2 - 2.5f) * 1.2f;
    return {side == SIDE_WHITE ? -TRAY_X : TRAY_X, TRAY_Y + (index % 2) * PIECE_H, side == SIDE_WHITE ? z : -z};
}

bool BoardView::init(const std::string& dir) {
    lit_.load();
    bool ok = true;
    auto load = [&](Model& m, const char* name) {
        m = LoadModel(platform::join(dir, std::string("models/") + name + ".glb").c_str());
        if (m.meshCount == 0) ok = false;
        lit_.use(m);
    };
    load(man_, "man");
    load(king_, "king");
    load(tilesLight_, "tiles_light");
    load(tilesDark_, "tiles_dark");
    load(frame_, "frame");
    quad_ = LoadModelFromMesh(GenMeshPlane(1.0f, 1.0f, 1, 1));
    lit_.use(quad_);

    auto radius = [](float u, float v) { return std::sqrt(u * u + v * v); };
    texShadow_ = makeAlphaTexture(128, [=](float u, float v) { return 0.8f * (1 - smoothstep(0.45f, 1.0f, radius(u, v))); });
    texDot_ = makeAlphaTexture(128, [=](float u, float v) { return 1 - smoothstep(0.88f, 1.0f, radius(u, v)); });
    texRing_ = makeAlphaTexture(128, [=](float u, float v) {
        float d = radius(u, v);
        return smoothstep(0.72f, 0.80f, d) * (1 - smoothstep(0.9f, 0.98f, d));
    });
    texGlow_ = makeAlphaTexture(128, [=](float u, float v) { return 1 - smoothstep(0.35f, 1.0f, radius(u, v)); });
    texSquare_ = makeAlphaTexture(128, [](float u, float v) {
        float d = std::max(std::fabs(u), std::fabs(v));
        return 0.35f + 0.65f * smoothstep(0.7f, 0.98f, d);
    });

    resetCamera();
    camera.update(0, false);
    return ok;
}

void BoardView::shutdown() {
    for (Model* m : {&man_, &king_, &tilesLight_, &tilesDark_, &frame_, &quad_}) UnloadModel(*m);
    for (Texture2D* t : {&texShadow_, &texDot_, &texRing_, &texGlow_, &texSquare_}) UnloadTexture(*t);
    lit_.unload();
}

void BoardView::resetCamera() {
    camera.pitch = 0.95f;
    camera.dist = 16.0f;
}

void BoardView::update(float dt, bool cameraInput) {
    camera.update(dt, cameraInput);
    for (auto& a : anims_) a.t += dt;
    anims_.erase(std::remove_if(anims_.begin(), anims_.end(),
                                [](const Anim& a) { return a.t >= a.seg * (a.way.size() - 1); }),
                 anims_.end());
    for (auto& f : fades_) f.t += dt;
    fades_.erase(std::remove_if(fades_.begin(), fades_.end(), [](const Fade& f) { return f.t > f.delay + 0.45f; }),
                 fades_.end());
}

void BoardView::animate(const State& before, const Move& m, float dur, int fromIndex) {
    clearAnimations();
    if (dur <= 0) return;
    Anim a{m.to(), before.at[m.from()], {}, 0, 0, 0};
    for (int i = fromIndex; i < m.n; i++) a.way.push_back(squarePos(m.path[i]));
    if (a.way.size() < 2) return;
    float dist = Vector3Distance(a.way[0], a.way[1]);
    a.seg = dur * (m.nCaptured ? 0.85f : std::clamp(0.7f + dist * 0.06f, 0.7f, 1.2f));
    a.lift = m.nCaptured ? 0.55f : 0.0f;  // Schlagen springt, Ziehen gleitet
    anims_.push_back(a);
    // geschlagene Steine verschwinden, sobald der Sprung ueber sie vorbei ist
    for (int i = 0; i < m.nCaptured; i++)
        fades_.push_back({before.at[m.captured[i]], m.captured[i], 0, std::max(0.0f, i - fromIndex + 0.5f) * a.seg});
}

void BoardView::drawPiece(int piece, Vector3 pos, const Theme& th, float alpha) {
    Color c = sideOf(piece) == SIDE_WHITE ? th.white : th.black;
    c.a = (unsigned char)(255 * alpha);
    DrawModel(typeOf(piece) == KING ? king_ : man_, pos, 1, c);
}

void BoardView::drawDecal(Vector3 p, Texture2D tex, Color c, float size, float y) {
    quad_.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture = tex;
    p.y = y;
    DrawModelEx(quad_, p, {0, 1, 0}, 0, {size, 1, size}, c);
}

void BoardView::draw(const State& st, const Marks& mk, const CheckersSettings& s) {
    const Theme& th = THEMES[std::clamp(s.theme, 0, THEME_COUNT - 1)];
    DrawRectangleGradientV(0, 0, GetScreenWidth(), GetScreenHeight(), th.skyTop, th.skyBottom);

    // Position jedes Steins (inkl. Animation); geschlagene Steine liegen in den Ablagen
    struct Drawn { int piece; Vector3 p; bool faded; };
    std::vector<Drawn> drawn;
    for (int sq = 0; sq < 64; sq++) {
        int pc = st.at[sq];
        if (pc == EMPTY) continue;
        Vector3 pos = squarePos(sq);
        for (const Anim& a : anims_) {
            if (a.to != sq) continue;
            float u = std::clamp(a.t / a.seg, 0.0f, float(a.way.size() - 1) - 0.0001f);
            int k = int(u);
            float t = u - k, e = t * t * (3 - 2 * t);
            pos = Vector3Lerp(a.way[k], a.way[k + 1], e);
            pos.y = std::sin(t * PI) * a.lift;
            pc = a.piece;  // waehrend des Zugs noch als Stein zeigen, auch wenn er zur Dame wird
        }
        bool faded = std::find(mk.captured.begin(), mk.captured.end(), sq) != mk.captured.end();
        drawn.push_back({pc, pos, faded});
    }
    int fading[2] = {0, 0};
    for (const Fade& f : fades_) fading[sideOf(f.piece)]++;
    for (int side = 0; side < 2; side++) {
        int lost = 12 - st.count(side) - fading[side];
        for (int i = 0; i < lost; i++) drawn.push_back({makePiece(MAN, side), trayPos(side, i), false});
    }

    lit_.setViewPos(camera.cam.position);
    BeginMode3D(camera.cam);
    rlEnableDepthTest();

    lit_.set(true, 0.22f, 24);
    DrawModel(frame_, {0, 0, 0}, 1, th.frame);
    lit_.set(true, 0.3f, 40);
    DrawModel(tilesLight_, {0, 0, 0}, 1, th.light);
    DrawModel(tilesDark_, {0, 0, 0}, 1, th.dark);

    // Markierungen und Schatten (unbeleuchtet, ohne Tiefenschreiben)
    lit_.set(false);
    rlDisableDepthMask();
    float pulse = 0.75f + 0.25f * std::sin((float)GetTime() * 6);
    if (mk.lastFrom >= 0) drawDecal(squarePos(mk.lastFrom), texSquare_, {255, 230, 90, 90}, 0.98f, 0.004f);
    if (mk.lastTo >= 0) drawDecal(squarePos(mk.lastTo), texSquare_, {255, 230, 90, 120}, 0.98f, 0.004f);
    if (mk.mustCapture && mk.selected < 0)
        for (int sq : mk.movable)
            drawDecal(squarePos(sq), texSquare_, {255, 120, 60, (unsigned char)(200 * pulse)}, 0.98f, 0.005f);
    if (mk.hover >= 0) drawDecal(squarePos(mk.hover), texSquare_, {255, 255, 255, 70}, 0.98f, 0.005f);
    if (mk.selected >= 0) drawDecal(squarePos(mk.selected), texSquare_, {90, 200, 255, 200}, 0.98f, 0.007f);
    for (int sq : mk.captured) drawDecal(squarePos(sq), texGlow_, {255, 50, 40, 220}, 1.4f, 0.007f);
    if (s.shadows)
        for (auto& d : drawn) {
            bool inTray = std::fabs(d.p.x) > 4.0f;
            float lift = d.p.y - (inTray ? TRAY_Y : 0.0f);
            if (inTray && lift > 0.01f) continue;  // der obere Stein eines Stapels wirft keinen eigenen Schatten
            float sz = 1.05f + lift * 0.5f;
            quad_.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture = texShadow_;
            DrawModelEx(quad_, {d.p.x + 0.07f + lift * 0.2f, d.p.y - lift + 0.003f, d.p.z + 0.05f + lift * 0.15f},
                        {0, 1, 0}, 0, {sz, 1, sz}, {0, 0, 0, (unsigned char)(190 / (1 + lift * 2))});
        }
    if (s.showLegal)
        for (int sq : mk.targets) {
            bool occupied = st.at[sq] != EMPTY;
            drawDecal(squarePos(sq), occupied ? texRing_ : texDot_, {60, 210, 120, 220}, occupied ? 0.95f : 0.32f, 0.008f);
        }
    rlEnableDepthMask();

    // Steine
    lit_.set(true, th.spec, th.shininess);
    for (auto& d : drawn) drawPiece(d.piece, d.p, th, d.faded ? 0.45f : 1.0f);

    // geschlagene Steine heben ab und verblassen
    for (const Fade& f : fades_) {
        float t = std::clamp((f.t - f.delay) / 0.45f, 0.0f, 1.0f);
        Vector3 p = squarePos(f.sq);
        p.y = t * 0.7f;
        drawPiece(f.piece, p, th, 1 - t);
    }
    EndMode3D();

    // Koordinaten: Spalten am vorderen Rahmen, Reihen zwischen Brett und Ablage
    if (s.showCoords) {
        float side = std::cos(camera.yaw) >= 0 ? 1.0f : -1.0f;
        for (int i = 0; i < 8; i++) {
            Vector2 a = GetWorldToScreen({i - 3.5f, 0.09f, side * 4.24f}, camera.cam);
            Vector2 b = GetWorldToScreen({-side * 4.13f, 0.09f, 3.5f - i}, camera.cam);
            std::string f(1, char('a' + i)), r(1, char('1' + i));
            Vector2 fm = gui::measure(f, 16), rm = gui::measure(r, 16);
            gui::text(f, a.x - fm.x / 2, a.y - fm.y / 2, 16, {235, 225, 205, 210});
            gui::text(r, b.x - rm.x / 2, b.y - rm.y / 2, 16, {235, 225, 205, 210});
        }
    }
}

int BoardView::pick(Vector2 mouse, const State& st) const {
    Ray ray = GetScreenToWorldRay(mouse, camera.cam);
    float best = 1e9f;
    int bestSq = -1;
    // Steine haben Hoehe: zuerst ihre Koerper treffen
    for (int sq = 0; sq < 64; sq++) {
        if (st.at[sq] == EMPTY) continue;
        Vector3 c = squarePos(sq);
        float h = typeOf(st.at[sq]) == KING ? 2 * PIECE_H : PIECE_H;
        BoundingBox bb = {{c.x - PIECE_R, 0, c.z - PIECE_R}, {c.x + PIECE_R, h, c.z + PIECE_R}};
        RayCollision hit = GetRayCollisionBox(ray, bb);
        if (hit.hit && hit.distance < best) { best = hit.distance; bestSq = sq; }
    }
    if (std::fabs(ray.direction.y) > 1e-5f) {
        float t = -ray.position.y / ray.direction.y;
        if (t > 0 && t < best) {
            Vector3 p = Vector3Add(ray.position, Vector3Scale(ray.direction, t));
            int f = int(std::floor(p.x + 4)), r = int(std::floor(4 - p.z));
            if (f >= 0 && f < 8 && r >= 0 && r < 8) bestSq = makeSquare(f, r);
        }
    }
    return bestSq;
}

}  // namespace checkers
