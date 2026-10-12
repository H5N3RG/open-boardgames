#include "view.hpp"

#include <algorithm>
#include <cmath>

#include "raymath.h"
#include "rlgl.h"
#include "settings.hpp"
#include "shell/gui.hpp"
#include "shell/platform.hpp"

namespace mill {

const Theme THEMES[] = {
    {"Ahorn", {214, 178, 124, 255}, {92, 56, 32, 255}, {58, 36, 22, 255},
     {240, 230, 206, 255}, {44, 40, 42, 255}, 0.45f, 40, {56, 72, 104, 255}, {14, 16, 26, 255}},
    {"Schiefer", {72, 78, 90, 255}, {34, 36, 44, 255}, {214, 206, 184, 255},
     {236, 232, 222, 255}, {178, 62, 50, 255}, 0.6f, 56, {70, 74, 88, 255}, {16, 16, 20, 255}},
    {"Filz", {44, 104, 74, 255}, {70, 44, 28, 255}, {226, 190, 96, 255},
     {242, 236, 220, 255}, {36, 36, 40, 255}, 0.35f, 28, {50, 78, 70, 255}, {12, 20, 18, 255}},
};
const int THEME_COUNT = sizeof(THEMES) / sizeof(THEMES[0]);

namespace {
// Geometrie der Modelle, siehe blender/make_mill_assets.py
const float STONE_R = 0.36f, STONE_H = 0.17f;
const float TRAY_Z = 3.7f + 1.35f / 2;  // Mitte der Ablagemulde
const float TRAY_Y = 0.03f;             // Boden der Ablagemulde
const float RESERVE_STEP = 0.78f;
}  // namespace

Vector3 BoardView::pointPos(int p) { return {fileOf(p) - 3.0f, 0.0f, 3.0f - rankOf(p)}; }

Vector3 BoardView::reservePos(int side, int index) {
    return {(index - (STONES - 1) / 2.0f) * RESERVE_STEP, TRAY_Y, side == SIDE_WHITE ? TRAY_Z : -TRAY_Z};
}

bool BoardView::init(const std::string& dir) {
    lit_.load();
    bool ok = true;
    auto load = [&](Model& m, const char* name) {
        m = LoadModel(platform::join(dir, std::string("models/") + name + ".glb").c_str());
        if (m.meshCount == 0) ok = false;
        lit_.use(m);
    };
    load(stone_, "stone");
    load(board_, "board");
    load(inlay_, "inlay");
    load(frame_, "frame");
    quad_ = LoadModelFromMesh(GenMeshPlane(1.0f, 1.0f, 1, 1));
    lit_.use(quad_);

    auto radius = [](float u, float v) { return std::sqrt(u * u + v * v); };
    texShadow_ = makeAlphaTexture(128, [=](float u, float v) { return 0.8f * (1 - smoothstep(0.45f, 1.0f, radius(u, v))); });
    texDot_ = makeAlphaTexture(128, [=](float u, float v) { return 1 - smoothstep(0.88f, 1.0f, radius(u, v)); });
    texRing_ = makeAlphaTexture(128, [=](float u, float v) {
        float d = radius(u, v);
        return smoothstep(0.70f, 0.78f, d) * (1 - smoothstep(0.9f, 0.98f, d));
    });
    texGlow_ = makeAlphaTexture(128, [=](float u, float v) { return 1 - smoothstep(0.35f, 1.0f, radius(u, v)); });

    resetCamera();
    camera.target = {0, -0.2f, 0};
    camera.update(0, false);
    return ok;
}

void BoardView::shutdown() {
    UnloadModel(stone_);
    UnloadModel(board_);
    UnloadModel(inlay_);
    UnloadModel(frame_);
    UnloadModel(quad_);
    UnloadTexture(texShadow_);
    UnloadTexture(texDot_);
    UnloadTexture(texRing_);
    UnloadTexture(texGlow_);
    lit_.unload();
}

void BoardView::resetCamera() {
    camera.pitch = 1.04f;
    camera.dist = 18.0f;
}

void BoardView::update(float dt, bool cameraInput) {
    camera.update(dt, cameraInput);
    for (auto& a : anims_) a.t += dt;
    anims_.erase(std::remove_if(anims_.begin(), anims_.end(), [](const Anim& a) { return a.t >= a.dur; }),
                 anims_.end());
    for (auto& f : fades_) f.t += dt;
    fades_.erase(std::remove_if(fades_.begin(), fades_.end(), [](const Fade& f) { return f.t > f.delay + 0.45f; }),
                 fades_.end());
}

void BoardView::animate(const State& before, const Move& m, float dur) {
    clearAnimations();
    if (dur <= 0) return;
    // gesetzte Steine kommen vom letzten belegten Ablageplatz
    Vector3 from = m.from >= 0 ? pointPos(m.from) : reservePos(before.side, before.inHand[before.side] - 1);
    float dist = Vector3Distance(from, pointPos(m.to));
    bool slide = m.from >= 0 && dist < 3.01f && !before.flying(Rules{});
    float d = dur * std::clamp(0.7f + dist * 0.07f, 0.7f, 1.3f);
    anims_.push_back({m.to, from, 0, d, slide ? 0.0f : 0.5f + dist * 0.06f});
    if (m.remove >= 0) fades_.push_back({before.side ^ 1, m.remove, 0, d * 0.8f});
}

void BoardView::drawDecal(Vector3 p, Texture2D tex, Color c, float size, float y) {
    quad_.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture = tex;
    p.y = y;
    DrawModelEx(quad_, p, {0, 1, 0}, 0, {size, 1, size}, c);
}

void BoardView::draw(const State& st, const Marks& mk, const MillSettings& s) {
    const Theme& th = THEMES[std::clamp(s.theme, 0, THEME_COUNT - 1)];
    DrawRectangleGradientV(0, 0, GetScreenWidth(), GetScreenHeight(), th.skyTop, th.skyBottom);

    // Position jedes Steins (inkl. Animation): erst das Brett, dann die Ablagen
    struct Drawn { int side; Vector3 p; };
    std::vector<Drawn> drawn;
    for (int p = 0; p < POINTS; p++) {
        if (st.at[p] == EMPTY) continue;
        Vector3 pos = pointPos(p);
        for (const Anim& a : anims_) {
            if (a.to != p) continue;
            float t = std::clamp(a.t / a.dur, 0.0f, 1.0f);
            float e = t * t * (3 - 2 * t);
            pos = Vector3Lerp(a.from, pointPos(p), e);
            pos.y += std::sin(t * PI) * a.lift;
        }
        drawn.push_back({st.at[p], pos});
    }
    for (int side = 0; side < 2; side++)
        for (int i = 0; i < st.inHand[side]; i++) drawn.push_back({side, reservePos(side, i)});

    lit_.setViewPos(camera.cam.position);
    BeginMode3D(camera.cam);
    rlEnableDepthTest();

    lit_.set(true, 0.22f, 24);
    DrawModel(frame_, {0, 0, 0}, 1, th.frame);
    lit_.set(true, 0.18f, 20);
    DrawModel(board_, {0, 0, 0}, 1, th.board);
    lit_.set(true, 0.5f, 48);
    DrawModel(inlay_, {0, 0, 0}, 1, th.inlay);

    // Markierungen und Schatten (unbeleuchtet, ohne Tiefenschreiben)
    lit_.set(false);
    rlDisableDepthMask();
    float pulse = 0.75f + 0.25f * std::sin((float)GetTime() * 6);
    for (int p : mk.mill) drawDecal(pointPos(p), texGlow_, {255, 214, 70, 200}, 1.5f, 0.004f);
    if (mk.lastFrom >= 0) drawDecal(pointPos(mk.lastFrom), texRing_, {255, 230, 90, 150}, 0.6f, 0.005f);
    if (mk.lastTo >= 0) drawDecal(pointPos(mk.lastTo), texGlow_, {255, 230, 90, 150}, 1.25f, 0.005f);
    if (mk.hover >= 0) drawDecal(pointPos(mk.hover), texGlow_, {255, 255, 255, 110}, 1.2f, 0.006f);
    if (mk.selected >= 0) drawDecal(pointPos(mk.selected), texGlow_, {90, 200, 255, 230}, 1.45f, 0.007f);
    for (int p : mk.removable)
        drawDecal(pointPos(p), texGlow_, {255, 50, 40, (unsigned char)(230 * pulse)}, 1.5f, 0.007f);
    if (s.shadows)
        for (auto& d : drawn) {
            float lift = d.p.y - (std::fabs(d.p.z) > 3.7f ? TRAY_Y : 0.0f);
            float sz = 1.05f + lift * 0.5f;
            quad_.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture = texShadow_;
            DrawModelEx(quad_, {d.p.x + 0.07f + lift * 0.2f, d.p.y - lift + 0.003f, d.p.z + 0.05f + lift * 0.15f},
                        {0, 1, 0}, 0, {sz, 1, sz}, {0, 0, 0, (unsigned char)(190 / (1 + lift * 2))});
        }
    if (s.showLegal)
        for (int p : mk.targets) drawDecal(pointPos(p), texDot_, {60, 210, 120, 220}, 0.34f, 0.008f);
    rlEnableDepthMask();

    // Steine
    lit_.set(true, th.spec, th.shininess);
    for (auto& d : drawn) DrawModel(stone_, d.p, 1, d.side == SIDE_WHITE ? th.white : th.black);

    // genommene Steine heben ab und verblassen
    for (const Fade& f : fades_) {
        float t = std::clamp((f.t - f.delay) / 0.45f, 0.0f, 1.0f);
        Vector3 p = pointPos(f.point);
        p.y = t * 0.7f;
        Color c = f.side == SIDE_WHITE ? th.white : th.black;
        c.a = (unsigned char)(255 * (1 - t));
        DrawModel(stone_, p, 1, c);
    }
    EndMode3D();

    // Koordinaten am Brettrand (auf der dem Betrachter zugewandten Seite)
    if (s.showCoords) {
        float side = std::cos(camera.yaw) >= 0 ? 1.0f : -1.0f;
        Color c = th.inlay;
        c.a = 220;
        for (int i = 0; i < 7; i++) {
            Vector2 a = GetWorldToScreen({i - 3.0f, 0.01f, side * 3.5f}, camera.cam);
            Vector2 b = GetWorldToScreen({-side * 3.5f, 0.01f, 3.0f - i}, camera.cam);
            std::string f(1, char('a' + i)), r(1, char('1' + i));
            Vector2 fm = gui::measure(f, 15), rm = gui::measure(r, 15);
            gui::text(f, a.x - fm.x / 2, a.y - fm.y / 2, 15, c, false);
            gui::text(r, b.x - rm.x / 2, b.y - rm.y / 2, 15, c, false);
        }
    }
}

int BoardView::pick(Vector2 mouse, const State& st) const {
    Ray ray = GetScreenToWorldRay(mouse, camera.cam);
    float best = 1e9f;
    int bestPoint = -1;
    // Steine haben Hoehe: zuerst ihre Koerper treffen
    for (int p = 0; p < POINTS; p++) {
        if (st.at[p] == EMPTY) continue;
        Vector3 c = pointPos(p);
        BoundingBox bb = {{c.x - STONE_R, 0, c.z - STONE_R}, {c.x + STONE_R, STONE_H, c.z + STONE_R}};
        RayCollision hit = GetRayCollisionBox(ray, bb);
        if (hit.hit && hit.distance < best) { best = hit.distance; bestPoint = p; }
    }
    if (bestPoint >= 0 || std::fabs(ray.direction.y) < 1e-5f) return bestPoint;
    float t = -ray.position.y / ray.direction.y;
    if (t <= 0) return -1;
    Vector3 hit = Vector3Add(ray.position, Vector3Scale(ray.direction, t));
    float bestDist = 0.46f;  // grosszuegiger Fangradius um jeden Punkt
    for (int p = 0; p < POINTS; p++) {
        Vector3 c = pointPos(p);
        float d = std::hypot(hit.x - c.x, hit.z - c.z);
        if (d < bestDist) { bestDist = d; bestPoint = p; }
    }
    return bestPoint;
}

}  // namespace mill
