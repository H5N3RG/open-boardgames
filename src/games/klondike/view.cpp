#include "view.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

#include "raymath.h"
#include "rlgl.h"
#include "settings.hpp"
#include "shell/platform.hpp"

namespace klondike {

const Theme THEMES[] = {
    {"Grüner Filz", {34, 108, 70, 255}, {92, 56, 32, 255}, {40, 66, 60, 255}, {10, 18, 16, 255}},
    {"Blauer Filz", {36, 78, 132, 255}, {70, 48, 34, 255}, {44, 58, 92, 255}, {10, 12, 24, 255}},
    {"Bordeaux", {120, 40, 50, 255}, {48, 34, 28, 255}, {70, 44, 52, 255}, {18, 10, 14, 255}},
    {"Schiefer", {70, 76, 86, 255}, {34, 36, 44, 255}, {60, 64, 78, 255}, {14, 14, 18, 255}},
};
const int THEME_COUNT = sizeof(THEMES) / sizeof(THEMES[0]);

const BackColor BACKS[] = {
    {"Blau", {70, 110, 220, 255}}, {"Rot", {214, 66, 66, 255}}, {"Grün", {60, 160, 100, 255}},
    {"Violett", {150, 96, 210, 255}}, {"Anthrazit", {110, 116, 128, 255}},
};
const int BACK_COUNT = sizeof(BACKS) / sizeof(BACKS[0]);

namespace {
// Atlas, siehe blender/make_klondike_assets.py
const float ATLAS_W = 4096, ATLAS_H = 2048, CELL_W = 312, CELL_H = 408, CARD_PX_W = 292, CARD_PX_H = 400;
const float CARD_W = 1.0f, CARD_H = CARD_PX_H / CARD_PX_W;
enum { ROW_EXTRA = 4, COL_BACK = 0, COL_SUIT_SLOT = 1, COL_STOCK_SLOT = 5, COL_EMPTY_SLOT = 6 };

// Tischaufteilung: x nach rechts, z zum Betrachter
const float COL_STEP = 1.22f;
const float TOP_Z = -3.25f;                              // Mitte der oberen Reihe
const float TABLEAU_Z = TOP_Z + CARD_H + 0.30f;          // Mitte der ersten Karte eines Spielstapels
const float TABLEAU_MAX = 4.05f - CARD_H / 2 - TABLEAU_Z;  // laenger darf ein Faecher nicht werden
const float FAN_DOWN = 0.17f, FAN_UP = 0.36f, FAN_WASTE = 0.30f;

Rectangle cell(int col, int row) {
    return {col * CELL_W + (CELL_W - CARD_PX_W) / 2, row * CELL_H + (CELL_H - CARD_PX_H) / 2, CARD_PX_W, CARD_PX_H};
}
}  // namespace

// ================================================================ Aufteilung

Vector2 TableView::slot(int pile) {
    if (pile == STOCK) return {-3 * COL_STEP, TOP_Z};
    if (pile == WASTE) return {-2 * COL_STEP, TOP_Z};
    if (isFoundation(pile)) return {(pile - FOUNDATION) * COL_STEP, TOP_Z};
    return {(pile - TABLEAU - 3) * COL_STEP, TABLEAU_Z};
}

Vector2 TableView::cardPos(const State& st, int drawCount, int pile, int index) {
    Vector2 p = slot(pile);
    const auto& cards = st.piles[pile];
    int n = int(cards.size());
    if (pile == STOCK) {
        float lift = std::min(index, 23) * 0.004f;  // leichter Versatz laesst den Stapel dick wirken
        return {p.x - lift, p.y - lift};
    }
    if (pile == WASTE) {
        if (drawCount == 3) p.x += std::max(0, index - std::max(0, n - 3)) * FAN_WASTE;
        return p;
    }
    if (isFoundation(pile)) return p;
    // Spielstapel: verdeckte Karten eng, offene weiter gefaechert; lange Stapel ruecken zusammen
    float down = 0, up = 0;
    for (int i = 0; i + 1 < std::max(n, index + 1); i++) (i < n && !cards[i].faceUp ? down : up) += 1;
    float scale = std::min(1.0f, TABLEAU_MAX / std::max(0.01f, down * FAN_DOWN + up * FAN_UP));
    for (int i = 0; i < index; i++) p.y += (i < n && !cards[i].faceUp ? FAN_DOWN : FAN_UP) * scale;
    return p;
}

bool TableView::hit(const State& st, int drawCount, Vector2 p, int& pile, int& index) const {
    auto inside = [&](Vector2 c) { return std::fabs(p.x - c.x) <= CARD_W / 2 && std::fabs(p.y - c.y) <= CARD_H / 2; };
    for (int pl = 0; pl < PILE_COUNT; pl++) {
        for (int i = int(st.piles[pl].size()) - 1; i >= 0; i--)
            if (inside(cardPos(st, drawCount, pl, i))) {
                pile = pl;
                index = i;
                return true;
            }
        if (st.piles[pl].empty() && inside(slot(pl))) {
            pile = pl;
            index = -1;
            return true;
        }
    }
    return false;
}

// ================================================================ Aufbau

bool TableView::init(const std::string& dir) {
    lit_.load();
    felt_ = LoadModel(platform::join(dir, "models/felt.glb").c_str());
    rim_ = LoadModel(platform::join(dir, "models/rim.glb").c_str());
    lit_.use(felt_);
    lit_.use(rim_);
    // Der Atlas hat durchsichtige Raender: vormultipliziert bleiben die Kanten beim Filtern sauber
    Image img = LoadImage(platform::join(dir, "cards.png").c_str());
    bool ok = img.data != nullptr && felt_.meshCount > 0 && rim_.meshCount > 0;
    if (img.data) {
        ImageAlphaPremultiply(&img);
        atlas_ = LoadTextureFromImage(img);
        UnloadImage(img);
        GenTextureMipmaps(&atlas_);
        SetTextureFilter(atlas_, TEXTURE_FILTER_ANISOTROPIC_8X);
    }
    texShadow_ = makeAlphaTexture(128, [](float u, float v) {
        // weiches abgerundetes Rechteck im Kartenformat
        float dx = std::max(0.0f, std::fabs(u) - 0.62f), dy = std::max(0.0f, std::fabs(v) - 0.62f);
        return 1 - smoothstep(0.08f, 0.36f, std::sqrt(dx * dx + dy * dy));
    });
    // schmaler Blickwinkel und fast senkrechter Blick: die Karten bleiben gut lesbar
    camera_.cam.fovy = 22;
    camera_.pitch = 1.42f;
    camera_.target = {0, 0, -0.42f};
    fitCamera();
    return ok;
}

void TableView::shutdown() {
    UnloadModel(felt_);
    UnloadModel(rim_);
    UnloadTexture(atlas_);
    UnloadTexture(texShadow_);
    lit_.unload();
}

// Abstand so waehlen, dass der Tisch bei jedem Fensterformat ganz zu sehen ist
void TableView::fitCamera() {
    const float needW = 9.6f, needH = 9.1f;
    float aspect = float(GetScreenWidth()) / std::max(1, GetScreenHeight());
    float t = std::tan(camera_.cam.fovy * DEG2RAD / 2);
    float dist = std::max(needH / (2 * t), needW / (2 * t * aspect));
    camera_.minDist = camera_.maxDist = camera_.dist = dist;
    camera_.minPitch = camera_.maxPitch = camera_.pitch;
    camera_.update(0, false);
}

bool TableView::tablePoint(Vector2 mouse, Vector2& out) const {
    Ray ray = GetScreenToWorldRay(mouse, camera_.cam);
    if (std::fabs(ray.direction.y) < 1e-5f) return false;
    float t = -ray.position.y / ray.direction.y;
    if (t <= 0) return false;
    out = {ray.position.x + ray.direction.x * t, ray.position.z + ray.direction.z * t};
    return true;
}

// ================================================================ Bewegung

void TableView::sync(const State& st, int drawCount, bool instant) {
    for (int pl = 0; pl < PILE_COUNT; pl++)
        for (int i = 0; i < int(st.piles[pl].size()); i++) {
            const Card& c = st.piles[pl][i];
            target_[c.id()] = cardPos(st, drawCount, pl, i);
            faceUp_[c.id()] = c.faceUp;
            if (instant) {
                pos_[c.id()] = target_[c.id()];
                flip_[c.id()] = c.faceUp ? 1.0f : 0.0f;
            }
        }
}

void TableView::gatherAt(int pile) {
    for (int id = 0; id < 52; id++) {
        pos_[id] = slot(pile);
        flip_[id] = 0;
    }
}

void TableView::update(float dt, int animSpeed) {
    static const float RATE[4] = {7.0f, 13.0f, 24.0f, 0.0f};
    float rate = RATE[std::clamp(animSpeed, 0, 3)];
    float k = rate > 0 ? std::min(1.0f, dt * rate) : 1.0f;
    float turn = rate > 0 ? dt * rate * 0.45f : 1.0f;
    for (int id = 0; id < 52; id++) {
        pos_[id] = Vector2Lerp(pos_[id], target_[id], k);
        float want = faceUp_[id] ? 1.0f : 0.0f;
        flip_[id] = want > flip_[id] ? std::min(want, flip_[id] + turn) : std::max(want, flip_[id] - turn);
    }
    fitCamera();
}

// ================================================================ Zeichnen

void TableView::quad(Vector2 c, float y, float w, float h, Rectangle src, Texture2D tex, Color col) {
    float u0 = src.x / tex.width, v0 = src.y / tex.height;
    float u1 = (src.x + src.width) / tex.width, v1 = (src.y + src.height) / tex.height;
    rlSetTexture(tex.id);
    rlBegin(RL_QUADS);
    rlColor4ub(col.r, col.g, col.b, col.a);
    rlNormal3f(0, 1, 0);
    rlTexCoord2f(u0, v0); rlVertex3f(c.x - w / 2, y, c.y - h / 2);
    rlTexCoord2f(u0, v1); rlVertex3f(c.x - w / 2, y, c.y + h / 2);
    rlTexCoord2f(u1, v1); rlVertex3f(c.x + w / 2, y, c.y + h / 2);
    rlTexCoord2f(u1, v0); rlVertex3f(c.x + w / 2, y, c.y - h / 2);
    rlEnd();
    rlSetTexture(0);
}

void TableView::card(int col, int row, Vector2 center, float y, float scaleX, Color c) {
    quad(center, y, CARD_W * scaleX, CARD_H, cell(col, row), atlas_, c);
}

void TableView::draw(const State& st, int drawCount, const Drag& drag, const KlondikeSettings& s) {
    const Theme& th = THEMES[std::clamp(s.theme, 0, THEME_COUNT - 1)];
    Color back = BACKS[std::clamp(s.back, 0, BACK_COUNT - 1)].color;
    DrawRectangleGradientV(0, 0, GetScreenWidth(), GetScreenHeight(), th.skyTop, th.skyBottom);

    lit_.setViewPos(camera_.cam.position);
    BeginMode3D(camera_.cam);
    rlEnableDepthTest();
    lit_.set(true, 0.04f, 8);
    DrawModel(felt_, {0, 0, 0}, 1, th.felt);
    lit_.set(true, 0.25f, 24);
    DrawModel(rim_, {0, 0, 0}, 1, th.rim);

    // Karten liegen flach uebereinander: ohne Tiefentest von unten nach oben zeichnen
    rlDrawRenderBatchActive();
    rlDisableDepthTest();
    rlDisableBackfaceCulling();
    BeginBlendMode(BLEND_ALPHA_PREMULTIPLY);

    // Platzhalter der Stapel
    const Color faint = {70, 70, 70, 70};  // vormultipliziert
    for (int pl = 0; pl < PILE_COUNT; pl++) {
        int col = pl == STOCK ? COL_STOCK_SLOT : isFoundation(pl) ? COL_SUIT_SLOT + (pl - FOUNDATION) : COL_EMPTY_SLOT;
        card(col, ROW_EXTRA, slot(pl), 0.002f, 1, faint);
    }

    struct Item { int id; Vector2 p; bool raised, shadow; };
    std::vector<Item> flatCards, moving, held;
    for (int pl = 0; pl < PILE_COUNT; pl++) {
        const auto& cards = st.piles[pl];
        for (int i = 0; i < int(cards.size()); i++) {
            int id = cards[i].id();
            // Schatten nur, wo die Karte unter der naechsten hervorschaut oder zuunterst liegt
            bool shadow = i == 0 || Vector2Distance(target_[id], target_[cards[i - 1].id()]) > 0.02f;
            if (drag.active && pl == drag.pile && i >= drag.index) {
                Vector2 p = {drag.pos.x, drag.pos.y + (i - drag.index) * FAN_UP};
                pos_[id] = p;  // nach dem Loslassen laeuft die Karte von hier weiter
                held.push_back({id, p, true, true});
            } else if (Vector2Distance(pos_[id], target_[id]) > 0.03f) {
                moving.push_back({id, pos_[id], true, true});
            } else {
                flatCards.push_back({id, pos_[id], false, shadow});
            }
        }
    }
    auto drawItems = [&](const std::vector<Item>& items) {
        for (const Item& it : items) {
            float f = flip_[it.id];
            float sx = std::fabs(1 - 2 * f);  // Umdrehen: Karte wird schmal und zeigt dann die andere Seite
            if (s.shadows && it.shadow) {
                float off = it.raised ? 0.11f : 0.035f;
                unsigned char a = it.raised ? 110 : 80;
                quad({it.p.x + off, it.p.y + off * 1.2f}, 0.003f, CARD_W * 1.16f * std::max(sx, 0.3f), CARD_H * 1.12f,
                     {0, 0, float(texShadow_.width), float(texShadow_.height)}, texShadow_, {0, 0, 0, a});
            }
            if (f > 0.5f) card(it.id % 13, it.id / 13, it.p, 0.004f, sx, WHITE);
            else card(COL_BACK, ROW_EXTRA, it.p, 0.004f, sx, back);
        }
    };
    drawItems(flatCards);
    // Stapel, der die gehaltenen Karten annehmen wuerde
    if (drag.active && drag.dropPile >= 0) {
        Vector2 p = st.piles[drag.dropPile].empty()
                        ? slot(drag.dropPile)
                        : cardPos(st, drawCount, drag.dropPile, int(st.piles[drag.dropPile].size()) - 1);
        card(COL_EMPTY_SLOT, ROW_EXTRA, p, 0.005f, 1.04f, {255, 220, 60, 255});
    }
    drawItems(moving);
    drawItems(held);

    rlDrawRenderBatchActive();
    EndBlendMode();
    rlEnableBackfaceCulling();
    rlEnableDepthTest();
    EndMode3D();
}

}  // namespace klondike
