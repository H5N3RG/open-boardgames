#include "render.hpp"

#include <algorithm>
#include <cmath>
#include <functional>

#include "gui.hpp"
#include "raylib.h"
#include "raymath.h"
#include "rlgl.h"
#include "settings.hpp"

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

// Asset-Pfad zusammensetzen. Auf Android ist dir == "" (APK-Assets ueber den
// AAssetManager) und Pfade muessen relativ ohne fuehrenden '/' sein.
std::string assetJoin(const std::string& dir, const std::string& rest) {
    return dir.empty() ? rest : dir + "/" + rest;
}

// OpenGL ES 2.0 (Android) versteht kein "#version 330"; dort gilt GLSL ES 1.00.
#ifdef __ANDROID__
const char* VS = R"(precision highp float;
attribute vec3 vertexPosition;
attribute vec2 vertexTexCoord;
attribute vec3 vertexNormal;
attribute vec4 vertexColor;
uniform mat4 mvp;
uniform mat4 matModel;
uniform mat4 matNormal;
varying vec3 fragPos;
varying vec2 fragTexCoord;
varying vec3 fragNormal;
varying vec4 fragColor;
void main() {
    fragPos = vec3(matModel * vec4(vertexPosition, 1.0));
    fragTexCoord = vertexTexCoord;
    fragColor = vertexColor;
    fragNormal = normalize(vec3(matNormal * vec4(vertexNormal, 0.0)));
    gl_Position = mvp * vec4(vertexPosition, 1.0);
}
)";

const char* FS = R"(#ifdef GL_FRAGMENT_PRECISION_HIGH
precision highp float;
#else
precision mediump float;
#endif
varying vec3 fragPos;
varying vec2 fragTexCoord;
varying vec3 fragNormal;
varying vec4 fragColor;
uniform sampler2D texture0;
uniform vec4 colDiffuse;
uniform vec3 viewPos;
uniform vec3 lightDir;
uniform vec3 ambient;
uniform float lit;
uniform float specStrength;
uniform float shininess;
void main() {
    vec4 base = texture2D(texture0, fragTexCoord) * colDiffuse * fragColor;
    if (lit < 0.5) { gl_FragColor = base; return; }
    vec3 n = normalize(fragNormal);
    vec3 L = normalize(-lightDir);
    vec3 V = normalize(viewPos - fragPos);
    vec3 H = normalize(L + V);
    float diff = max(dot(n, L), 0.0);
    float fill = max(dot(n, normalize(vec3(0.6, 0.35, 0.7))), 0.0) * 0.22;
    float spec = pow(max(dot(n, H), 0.0), shininess) * specStrength;
    float rim = pow(1.0 - max(dot(n, V), 0.0), 3.0) * 0.28;
    // leichte Verdunkelung nahe dem Brett (Kontaktschatten)
    float ao = mix(0.72, 1.0, clamp(abs(fragPos.y) * 3.0, 0.0, 1.0));
    vec3 c = base.rgb * (ambient + diff * 0.78 + fill) * ao + vec3(spec) + rim * vec3(0.55, 0.65, 0.9);
    gl_FragColor = vec4(c, base.a);
}
)";
#else
const char* VS = R"(#version 330
in vec3 vertexPosition;
in vec2 vertexTexCoord;
in vec3 vertexNormal;
in vec4 vertexColor;
uniform mat4 mvp;
uniform mat4 matModel;
uniform mat4 matNormal;
out vec3 fragPos;
out vec2 fragTexCoord;
out vec3 fragNormal;
out vec4 fragColor;
void main() {
    fragPos = vec3(matModel * vec4(vertexPosition, 1.0));
    fragTexCoord = vertexTexCoord;
    fragColor = vertexColor;
    fragNormal = normalize(vec3(matNormal * vec4(vertexNormal, 0.0)));
    gl_Position = mvp * vec4(vertexPosition, 1.0);
}
)";

const char* FS = R"(#version 330
in vec3 fragPos;
in vec2 fragTexCoord;
in vec3 fragNormal;
in vec4 fragColor;
uniform sampler2D texture0;
uniform vec4 colDiffuse;
uniform vec3 viewPos;
uniform vec3 lightDir;
uniform vec3 ambient;
uniform float lit;
uniform float specStrength;
uniform float shininess;
out vec4 finalColor;
void main() {
    vec4 base = texture(texture0, fragTexCoord) * colDiffuse * fragColor;
    if (lit < 0.5) { finalColor = base; return; }
    vec3 n = normalize(fragNormal);
    vec3 L = normalize(-lightDir);
    vec3 V = normalize(viewPos - fragPos);
    vec3 H = normalize(L + V);
    float diff = max(dot(n, L), 0.0);
    float fill = max(dot(n, normalize(vec3(0.6, 0.35, 0.7))), 0.0) * 0.22;
    float spec = pow(max(dot(n, H), 0.0), shininess) * specStrength;
    float rim = pow(1.0 - max(dot(n, V), 0.0), 3.0) * 0.28;
    // leichte Verdunkelung nahe dem Brett (Kontaktschatten)
    float ao = mix(0.72, 1.0, clamp(abs(fragPos.y) * 3.0, 0.0, 1.0));
    vec3 c = base.rgb * (ambient + diff * 0.78 + fill) * ao + vec3(spec) + rim * vec3(0.55, 0.65, 0.9);
    finalColor = vec4(c, base.a);
}
)";
#endif

Texture2D makeTexture(int size, const std::function<float(float, float)>& alphaAt) {
    Image img = GenImageColor(size, size, BLANK);
    Color* px = (Color*)img.data;
    for (int y = 0; y < size; y++)
        for (int x = 0; x < size; x++) {
            float u = (x + 0.5f) / size * 2 - 1, v = (y + 0.5f) / size * 2 - 1;
            float a = std::clamp(alphaAt(u, v), 0.0f, 1.0f);
            px[y * size + x] = {255, 255, 255, (unsigned char)(a * 255)};
        }
    Texture2D t = LoadTextureFromImage(img);
    UnloadImage(img);
    GenTextureMipmaps(&t);
    SetTextureFilter(t, TEXTURE_FILTER_TRILINEAR);
    return t;
}

float smooth(float e0, float e1, float x) {
    float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

const float PIECE_HEIGHT[7] = {0, 0.56f, 0.8f, 0.82f, 0.68f, 0.9f, 1.07f};
}  // namespace

Vector3 Scene::squareCenter(int sq) { return {fileOf(sq) - 3.5f, 0.0f, 3.5f - rankOf(sq)}; }

bool Scene::init(const std::string& dir) {
    shader_ = LoadShaderFromMemory(VS, FS);
    shader_.locs[SHADER_LOC_MATRIX_MODEL] = GetShaderLocation(shader_, "matModel");
    shader_.locs[SHADER_LOC_MATRIX_NORMAL] = GetShaderLocation(shader_, "matNormal");
    locViewPos_ = GetShaderLocation(shader_, "viewPos");
    locLit_ = GetShaderLocation(shader_, "lit");
    locSpec_ = GetShaderLocation(shader_, "specStrength");
    locShine_ = GetShaderLocation(shader_, "shininess");
    locLightDir_ = GetShaderLocation(shader_, "lightDir");
    locAmbient_ = GetShaderLocation(shader_, "ambient");
    Vector3 ld = Vector3Normalize({-0.45f, -1.0f, -0.35f});
    Vector3 amb = {0.34f, 0.34f, 0.38f};
    SetShaderValue(shader_, locLightDir_, &ld, SHADER_UNIFORM_VEC3);
    SetShaderValue(shader_, locAmbient_, &amb, SHADER_UNIFORM_VEC3);

    const char* names[7] = {nullptr, "pawn", "knight", "bishop", "rook", "queen", "king"};
    bool ok = true;
    auto useShader = [&](Model& m) {
        for (int i = 0; i < m.materialCount; i++) m.materials[i].shader = shader_;
    };
    for (int t = PAWN; t <= KING; t++) {
        std::string p = assetJoin(dir, std::string("models/") + names[t] + ".glb");
        pieces_[t] = LoadModel(p.c_str());
        if (pieces_[t].meshCount == 0) ok = false;
        useShader(pieces_[t]);
    }
    frame_ = LoadModel(assetJoin(dir, "models/frame.glb").c_str());
    if (frame_.meshCount == 0) ok = false;
    useShader(frame_);
    square_ = LoadModelFromMesh(GenMeshCube(1.0f, 0.12f, 1.0f));
    useShader(square_);
    quad_ = LoadModelFromMesh(GenMeshPlane(1.0f, 1.0f, 1, 1));
    useShader(quad_);

    texShadow_ = makeTexture(128, [](float u, float v) {
        float d = std::sqrt(u * u + v * v);
        return 0.75f * (1 - smooth(0.25f, 1.0f, d));
    });
    texDot_ = makeTexture(128, [](float u, float v) {
        float d = std::sqrt(u * u + v * v);
        return 1 - smooth(0.88f, 1.0f, d);
    });
    texRing_ = makeTexture(128, [](float u, float v) {
        float d = std::sqrt(u * u + v * v);
        return smooth(0.68f, 0.76f, d) * (1 - smooth(0.9f, 0.98f, d));
    });
    texGlow_ = makeTexture(128, [](float u, float v) {
        float d = std::max(std::fabs(u), std::fabs(v));
        return 0.35f + 0.65f * smooth(0.7f, 0.98f, d);
    });

    cam_.up = {0, 1, 0};
    cam_.fovy = 40;
    cam_.projection = CAMERA_PERSPECTIVE;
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
    UnloadShader(shader_);
}

void Scene::setViewSide(int color, bool instant) {
    float want = color == SIDE_WHITE ? 0.0f : PI;
    // kuerzesten Drehweg waehlen
    float d = std::remainder(want - yaw_, 2 * PI);
    targetYaw_ = yaw_ + d;
    seekYaw_ = true;
    if (instant) yaw_ = targetYaw_;
}

void Scene::resetCamera() {
    pitch_ = 0.92f;
    dist_ = 14.5f;
}

int Scene::facingColor() const { return std::cos(yaw_) >= 0 ? SIDE_WHITE : SIDE_BLACK; }

void Scene::update(float dt, bool input) {
    if (input) {
        if (IsMouseButtonDown(MOUSE_BUTTON_RIGHT) || IsMouseButtonDown(MOUSE_BUTTON_MIDDLE)) {
            Vector2 d = GetMouseDelta();
            yaw_ -= d.x * 0.006f;
            pitch_ += d.y * 0.004f;
            seekYaw_ = false;
        }
        // Touchscreen (Android): Zwei-Finger-Ziehen dreht, Auf-/Zuziehen zoomt.
        // Ein-Finger-Eingaben laufen ueber die Maus-Emulation (Figuren ziehen).
        static bool havePrevTouch = false;
        if (GetTouchPointCount() >= 2) {
            static Vector2 prevA{}, prevB{};
            Vector2 a = GetTouchPosition(0), b = GetTouchPosition(1);
            if (!havePrevTouch) {
                prevA = a;
                prevB = b;
                havePrevTouch = true;
            } else {
                Vector2 midPrev = {(prevA.x + prevB.x) * 0.5f, (prevA.y + prevB.y) * 0.5f};
                Vector2 midNow = {(a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f};
                yaw_ -= (midNow.x - midPrev.x) * 0.008f;
                pitch_ += (midNow.y - midPrev.y) * 0.006f;
                float dPrev = Vector2Distance(prevA, prevB), dNow = Vector2Distance(a, b);
                if (dPrev > 1.0f && dNow > 1.0f) dist_ *= dPrev / dNow;
                seekYaw_ = false;
                prevA = a;
                prevB = b;
            }
        } else {
            havePrevTouch = false;
        }
        float rot = (IsKeyDown(KEY_LEFT) || IsKeyDown(KEY_A) ? 1.f : 0.f) -
                    (IsKeyDown(KEY_RIGHT) || IsKeyDown(KEY_D) ? 1.f : 0.f);
        if (rot != 0) { yaw_ += rot * dt * 1.8f; seekYaw_ = false; }
        float tilt = (IsKeyDown(KEY_UP) || IsKeyDown(KEY_W) ? 1.f : 0.f) -
                     (IsKeyDown(KEY_DOWN) || IsKeyDown(KEY_S) ? 1.f : 0.f);
        pitch_ += tilt * dt * 1.2f;
        float wheel = GetMouseWheelMove();
        dist_ *= 1.0f - wheel * 0.08f;
        if (IsKeyDown(KEY_PAGE_UP)) dist_ *= 1.0f - dt;
        if (IsKeyDown(KEY_PAGE_DOWN)) dist_ *= 1.0f + dt;
    }
    pitch_ = std::clamp(pitch_, 0.2f, 1.5f);
    dist_ = std::clamp(dist_, 6.5f, 24.0f);
    if (orbit_) {
        yaw_ += dt * 0.09f;
        seekYaw_ = false;
    } else if (seekYaw_) {
        yaw_ += (targetYaw_ - yaw_) * std::min(1.0f, dt * 4.0f);
        if (std::fabs(targetYaw_ - yaw_) < 0.001f) seekYaw_ = false;
    }
    cam_.target = {0, -0.3f, 0};
    cam_.position = {dist_ * std::cos(pitch_) * std::sin(yaw_), dist_ * std::sin(pitch_),
                     dist_ * std::cos(pitch_) * std::cos(yaw_)};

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

void Scene::setLit(bool lit, float spec, float shine) {
    float l = lit ? 1.0f : 0.0f;
    SetShaderValue(shader_, locLit_, &l, SHADER_UNIFORM_FLOAT);
    SetShaderValue(shader_, locSpec_, &spec, SHADER_UNIFORM_FLOAT);
    SetShaderValue(shader_, locShine_, &shine, SHADER_UNIFORM_FLOAT);
}

Color Scene::pieceColor(int piece, const Settings& s) const {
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

void Scene::draw(const Position& pos, const Highlights& h, const Settings& s) {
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

    Vector3 vp = cam_.position;
    SetShaderValue(shader_, locViewPos_, &vp, SHADER_UNIFORM_VEC3);

    BeginMode3D(cam_);
    rlEnableDepthTest();

    // 1. Spiegelbilder unterhalb der Brettebene
    if (s.reflections) {
        rlDisableBackfaceCulling();
        setLit(true, pt.spec * 0.5f, pt.shininess);
        for (auto& d : drawn) drawPiece(d.piece, d.p, pieceColor(d.piece, s), -1, 1);
        rlEnableBackfaceCulling();
    }

    // 2. Rahmen
    setLit(true, 0.25f, 24);
    DrawModel(frame_, {0, 0, 0}, 1, bt.frame);

    // 3. Felder (bei Spiegelung leicht durchscheinend)
    setLit(true, 0.35f, 48);
    unsigned char alpha = s.reflections ? (unsigned char)(255 * (1 - bt.reflect)) : 255;
    for (int sq = 0; sq < 64; sq++) {
        Color c = ((fileOf(sq) + rankOf(sq)) & 1) ? bt.light : bt.dark;
        c.a = alpha;
        Vector3 p = squareCenter(sq);
        p.y = -0.06f;
        DrawModel(square_, p, 1, c);
    }

    // 4. Markierungen und Schatten (unbeleuchtet, ohne Tiefenschreiben)
    setLit(false);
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
    setLit(true, pt.spec, pt.shininess);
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
        float side = std::cos(yaw_) >= 0 ? 1.0f : -1.0f;
        for (int i = 0; i < 8; i++) {
            Vector2 a = GetWorldToScreen({i - 3.5f, 0.03f, side * 4.25f}, cam_);
            Vector2 b = GetWorldToScreen({-side * 4.25f, 0.03f, 3.5f - i}, cam_);
            std::string f(1, char('a' + i)), r(1, char('1' + i));
            Vector2 fm = gui::measure(f, 18), rm = gui::measure(r, 18);
            gui::text(f, a.x - fm.x / 2, a.y - fm.y / 2, 18, {235, 225, 205, 210});
            gui::text(r, b.x - rm.x / 2, b.y - rm.y / 2, 18, {235, 225, 205, 210});
        }
    }
}

int Scene::pickSquare(Vector2 mouse, const Position& pos) const {
    Ray ray = GetScreenToWorldRay(mouse, cam_);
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
