#include "view.hpp"

#include <algorithm>
#include <cmath>

#include "raymath.h"
#include "rlgl.h"
#include "settings.hpp"
#include "shell/platform.hpp"

namespace maumau {

const Theme THEMES[] = {
    {"Filz", {40, 104, 72, 255}, {70, 44, 28, 255}, {226, 190, 96, 255}, 0.05f, 8, {50, 78, 70, 255}, {12, 20, 18, 255}},
    {"Nachtblau", {34, 62, 114, 255}, {40, 30, 28, 255}, {210, 212, 222, 255}, 0.05f, 8,
     {44, 58, 96, 255}, {8, 10, 22, 255}},
    {"Nussbaum", {128, 84, 50, 255}, {58, 36, 22, 255}, {236, 212, 160, 255}, 0.30f, 40,
     {56, 72, 104, 255}, {14, 16, 26, 255}},
    {"Schiefer", {72, 78, 90, 255}, {34, 36, 44, 255}, {214, 206, 184, 255}, 0.40f, 56,
     {70, 74, 88, 255}, {16, 16, 20, 255}},
};
const int THEME_COUNT = sizeof(THEMES) / sizeof(THEMES[0]);

const BackColor BACKS[] = {
    {"Blau", {70, 110, 220, 255}}, {"Rot", {214, 66, 66, 255}}, {"Grün", {60, 160, 100, 255}},
    {"Violett", {150, 96, 210, 255}}, {"Anthrazit", {110, 116, 128, 255}},
};
const int BACK_COUNT = sizeof(BACKS) / sizeof(BACKS[0]);

namespace {
// Atlas und Brett, siehe blender/make_maumau_assets.py
const float CELL_W = 312, CELL_H = 408, CARD_PX_W = 292, CARD_PX_H = 400;
const float CARD_W = 1.0f, CARD_H = CARD_PX_H / CARD_PX_W;
enum { ROW_EXTRA = 4, COL_BACK = 0, COL_SUIT = 1, COL_UNKNOWN = 5 };
const float BOARD_D = 5.6f, FRAME_TOP = 0.08f, RACK_GAP = 0.20f, RACK_SLOPE = 0.62f, RACK_ANGLE = 65 * DEG2RAD;
const float RACK_LEN = 8.4f;
const float STOCK_X = -0.80f, PILE_X = 0.80f, WISH_X = 2.75f;

// x nach rechts, z zum eigenen Platz
const float FOOT_Z = BOARD_D / 2 + RACK_GAP + RACK_SLOPE * 0.4226f;  // Fuss der Schraege (cos 65 Grad)
const float FAN_STEP = 0.72f;   // Abstand der Handkarten, solange der Sockel reicht
const float LAYER = 0.012f;     // unterste Karte knapp ueber der Flaeche
const float THICK = 0.006f;     // Staerke einer Karte im Stapel

Rectangle cell(int col, int row) {
    return {col * CELL_W + (CELL_W - CARD_PX_W) / 2, row * CELL_H + (CELL_H - CARD_PX_H) / 2, CARD_PX_W, CARD_PX_H};
}
Vector3 rightOf(float yaw) { return {std::cos(yaw), 0, -std::sin(yaw)}; }
Vector3 upOf(float tilt, float yaw) {
    return {-std::cos(tilt) * std::sin(yaw), std::sin(tilt), -std::cos(tilt) * std::cos(yaw)};
}
Vector3 normalOf(float tilt, float yaw) { return Vector3CrossProduct(rightOf(yaw), upOf(tilt, yaw)); }
float mix(float a, float b, float k) { return a + (b - a) * k; }
}  // namespace

// ================================================================ Aufteilung

// Platz der Karte 'index' von 'count' am Sockel: seat 0 = eigener (vorn), 1 = gegenueber
TableView::Pose TableView::rackPose(int seat, int index, int count) {
    float step = count > 1 ? std::min(FAN_STEP, (RACK_LEN - 0.7f - CARD_W) / (count - 1)) : 0;
    float x = (index - (count - 1) / 2.0f) * step;
    Pose p;
    p.tilt = RACK_ANGLE;
    p.yaw = seat == 0 ? 0 : PI;  // die Vorderseite zeigt zum Besitzer
    Vector3 foot = {seat == 0 ? x : -x, FRAME_TOP, seat == 0 ? FOOT_Z : -FOOT_Z};
    // jede Karte liegt ein wenig auf der vorigen
    p.c = Vector3Add(Vector3Add(foot, Vector3Scale(upOf(p.tilt, p.yaw), CARD_H / 2)),
                     Vector3Scale(normalOf(p.tilt, p.yaw), 0.014f + 0.004f * index));
    return p;
}

TableView::Pose TableView::stockPose(int height, float yaw) {
    return {{STOCK_X, LAYER + std::max(0, height) * THICK, 0}, PI, yaw};
}

// Die Ablage liegt nicht ganz ordentlich: jede Karte bekommt ihren eigenen kleinen Versatz
TableView::Pose TableView::pilePose(Card c, int height, float yaw) {
    unsigned h = unsigned(c) * 2654435761u;
    float jx = (int(h >> 8 & 255) - 128) / 128.0f, jz = (int(h >> 16 & 255) - 128) / 128.0f;
    float jr = (int(h >> 24 & 255) - 128) / 128.0f;
    return {{PILE_X + jx * 0.05f, LAYER + std::max(0, height) * THICK, jz * 0.05f}, 0, yaw + jr * 0.14f};
}

// ================================================================ Aufbau

bool TableView::init(const std::string& dir) {
    lit_.load();
    board_ = LoadModel(platform::join(dir, "models/board.glb").c_str());
    inlay_ = LoadModel(platform::join(dir, "models/inlay.glb").c_str());
    frame_ = LoadModel(platform::join(dir, "models/frame.glb").c_str());
    for (Model* m : {&board_, &inlay_, &frame_}) lit_.use(*m);
    // Der Atlas hat durchsichtige Raender: vormultipliziert bleiben die Kanten beim Filtern sauber
    Image img = LoadImage(platform::join(dir, "cards.png").c_str());
    bool ok = img.data != nullptr && board_.meshCount > 0 && inlay_.meshCount > 0 && frame_.meshCount > 0;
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
    resetCamera();
    camera.update(0, false);
    return ok;
}

void TableView::shutdown() {
    for (Model* m : {&board_, &inlay_, &frame_}) UnloadModel(*m);
    UnloadTexture(atlas_);
    UnloadTexture(texShadow_);
    lit_.unload();
}

void TableView::resetCamera() {
    camera.pitch = 0.82f;
    camera.dist = 12.0f;
}

bool TableView::facing(const Pose& p) const {
    return Vector3DotProduct(normalOf(p.tilt, p.yaw), Vector3Subtract(camera.cam.position, p.c)) > 0;
}

// Trifft der Sehstrahl durch die Maus die Karte in dieser Lage?
bool TableView::rayHit(Vector2 mouse, const Pose& p) const {
    Ray ray = GetScreenToWorldRay(mouse, camera.cam);
    Vector3 r = rightOf(p.yaw), u = upOf(p.tilt, p.yaw), n = Vector3CrossProduct(r, u);
    float denom = Vector3DotProduct(ray.direction, n);
    if (std::fabs(denom) < 1e-5f) return false;
    float t = Vector3DotProduct(Vector3Subtract(p.c, ray.position), n) / denom;
    if (t <= 0) return false;
    Vector3 d = Vector3Subtract(Vector3Add(ray.position, Vector3Scale(ray.direction, t)), p.c);
    return std::fabs(Vector3DotProduct(d, r)) <= CARD_W / 2 && std::fabs(Vector3DotProduct(d, u)) <= CARD_H / 2;
}

int TableView::handAt(Vector2 mouse) const {
    if (hand_.empty()) return -1;
    // von vorn gesehen liegt die rechte Karte obenauf, von hinten die linke
    bool front = facing(cards_[hand_[0]].target);
    for (int k = 0; k < int(hand_.size()); k++) {
        int i = front ? int(hand_.size()) - 1 - k : k;
        if (rayHit(mouse, cards_[hand_[i]].target)) return i;
    }
    return -1;
}

bool TableView::stockAt(Vector2 mouse) const { return rayHit(mouse, stockPose(stockCount_)); }

// ================================================================ Bewegung

void TableView::reset() {
    for (Anim& a : cards_) a = Anim{};
    hand_.clear();
    pile_.clear();
    opp_.clear();
    stockCount_ = discardCount_ = 0;
}

void TableView::sync(const Table& t, bool instant) {
    auto contains = [](const std::vector<Card>& v, Card c) { return std::find(v.begin(), v.end(), c) != v.end(); };

    // Ablage: eine neue oberste Karte kommt aus der eigenen Hand, sonst vom Gegner
    if (t.top == NO_CARD) {
        pile_.clear();
    } else if (pile_.empty() || pile_.back() != t.top) {
        bool first = pile_.empty();
        pile_.erase(std::remove(pile_.begin(), pile_.end(), t.top), pile_.end());
        Anim& a = cards_[t.top];
        if (a.shown && contains(hand_, t.top)) {
            a.pileYaw = 0;
        } else {
            a.cur = first ? stockPose(t.stockCount) : opp_.empty() ? rackPose(1, 0, 1) : opp_.back();
            a.pileYaw = first ? 0 : PI;  // der Gegner legt die Karte aus seiner Richtung
            a.shown = true;
        }
        pile_.push_back(t.top);
    }
    // nur die obersten Karten bleiben sichtbar; nach dem Neumischen liegt wieder eine allein
    size_t keep = size_t(std::clamp(t.discardCount, 1, 6));
    while (pile_.size() > keep) {
        cards_[pile_.front()].shown = false;
        pile_.erase(pile_.begin());
    }

    // eigene Hand: neue Karten kommen verdeckt vom Talon
    for (Card c : hand_)
        if (!contains(t.hand, c) && !contains(pile_, c)) cards_[c].shown = false;
    for (int i = 0; i < int(t.hand.size()); i++) {
        Card c = t.hand[i];
        Anim& a = cards_[c];
        pile_.erase(std::remove(pile_.begin(), pile_.end(), c), pile_.end());
        if (!a.shown || !contains(hand_, c)) {
            a.cur = stockPose(t.stockCount);
            a.shown = true;
        }
        a.target = rackPose(0, i, int(t.hand.size()));
    }
    hand_ = t.hand;
    for (int k = 0; k < int(pile_.size()); k++) {
        Anim& a = cards_[pile_[k]];
        a.target = pilePose(pile_[k], t.discardCount - int(pile_.size()) + k, a.pileYaw);
    }

    while (int(opp_.size()) < t.oppCount) opp_.push_back(stockPose(t.stockCount, PI));
    if (int(opp_.size()) > t.oppCount) opp_.resize(std::max(0, t.oppCount));
    stockCount_ = t.stockCount;
    discardCount_ = t.discardCount;

    if (instant) {
        for (Anim& a : cards_) a.cur = a.target;
        for (int i = 0; i < int(opp_.size()); i++) opp_[i] = rackPose(1, i, int(opp_.size()));
    }
}

void TableView::update(float dt, int animSpeed, bool cameraInput) {
    camera.update(dt, cameraInput);
    static const float RATE[4] = {4.5f, 8.0f, 14.0f, 0.0f};
    float rate = RATE[std::clamp(animSpeed, 0, 3)];
    float k = rate > 0 ? std::min(1.0f, dt * rate) : 1.0f;
    auto approach = [&](Pose& cur, const Pose& target) {
        cur.c = Vector3Lerp(cur.c, target.c, k);
        cur.tilt = mix(cur.tilt, target.tilt, k);
        cur.yaw = mix(cur.yaw, target.yaw, k);
    };
    for (Anim& a : cards_)
        if (a.shown) approach(a.cur, a.target);
    for (int i = 0; i < int(opp_.size()); i++) approach(opp_[i], rackPose(1, i, int(opp_.size())));
}

// ================================================================ Zeichnen

void TableView::quad(const Pose& p, float w, float h, Rectangle src, Texture2D tex, Color col, bool mirror) {
    float u0 = src.x / tex.width, v0 = src.y / tex.height;
    float u1 = (src.x + src.width) / tex.width, v1 = (src.y + src.height) / tex.height;
    if (mirror) std::swap(u0, u1);
    Vector3 r = Vector3Scale(rightOf(p.yaw), w / 2), u = Vector3Scale(upOf(p.tilt, p.yaw), h / 2);
    Vector3 tl = Vector3Add(Vector3Subtract(p.c, r), u), bl = Vector3Subtract(Vector3Subtract(p.c, r), u);
    Vector3 br = Vector3Subtract(Vector3Add(p.c, r), u), tr = Vector3Add(Vector3Add(p.c, r), u);
    rlSetTexture(tex.id);
    rlBegin(RL_QUADS);
    rlColor4ub(col.r, col.g, col.b, col.a);
    rlNormal3f(0, 1, 0);
    rlTexCoord2f(u0, v0); rlVertex3f(tl.x, tl.y, tl.z);
    rlTexCoord2f(u0, v1); rlVertex3f(bl.x, bl.y, bl.z);
    rlTexCoord2f(u1, v1); rlVertex3f(br.x, br.y, br.z);
    rlTexCoord2f(u1, v0); rlVertex3f(tr.x, tr.y, tr.z);
    rlEnd();
    rlSetTexture(0);
}

// Karte mit zwei Seiten: gezeichnet wird die, auf die die Kamera schaut
void TableView::card(const Pose& p, Rectangle front, Color frontTint, Color backTint) {
    bool f = facing(p);
    Vector3 n = normalOf(p.tilt, p.yaw);
    if (!f) n = Vector3Negate(n);
    // etwas Licht von oben, damit stehende und liegende Karten nicht gleich flach wirken
    float light = 0.84f + 0.16f * std::max(0.0f, Vector3DotProduct(n, Vector3Normalize({0.25f, 1.0f, 0.35f})));
    Color c = f ? frontTint : backTint;
    c = {static_cast<unsigned char>(c.r * light), static_cast<unsigned char>(c.g * light),
         static_cast<unsigned char>(c.b * light), c.a};
    quad(p, CARD_W, CARD_H, f ? front : cell(COL_BACK, ROW_EXTRA), atlas_, c, !f);
}

void TableView::shadow(const Pose& p, float lift) {
    float off = 0.035f + lift * 0.25f;
    Pose s{{p.c.x + off, 0.006f, p.c.z + off * 1.2f}, 0, p.yaw};
    quad(s, CARD_W * 1.16f, CARD_H * 1.12f, {0, 0, float(texShadow_.width), float(texShadow_.height)}, texShadow_,
         {0, 0, 0, static_cast<unsigned char>(90 / (1 + lift * 2))});
}

void TableView::draw(const Table& t, const Rules& rules, const MauMauSettings& s, int hover) {
    const Theme& th = THEMES[std::clamp(s.theme, 0, THEME_COUNT - 1)];
    Color back = BACKS[std::clamp(s.back, 0, BACK_COUNT - 1)].color;
    DrawRectangleGradientV(0, 0, GetScreenWidth(), GetScreenHeight(), th.skyTop, th.skyBottom);
    auto settled = [](const Anim& a) { return Vector3Distance(a.cur.c, a.target.c) < 0.05f; };
    auto faceOf = [](Card c) { return cell(c % 13, c / 13); };

    lit_.setViewPos(camera.cam.position);
    BeginMode3D(camera.cam);
    rlEnableDepthTest();
    lit_.set(true, 0.22f, 24);
    DrawModel(frame_, {0, 0, 0}, 1, th.frame);
    lit_.set(true, th.spec, th.shininess);
    DrawModel(board_, {0, 0, 0}, 1, th.surface);
    lit_.set(true, 0.5f, 48);
    DrawModel(inlay_, {0, 0, 0}, 1, th.inlay);

    // Karten: gegen Brett und Sockel wird die Tiefe geprueft, untereinander gilt die Reihenfolge –
    // erst alles Liegende von unten nach oben, dann das Stehende von hinten nach vorn
    rlDrawRenderBatchActive();
    rlDisableDepthMask();
    rlDisableBackfaceCulling();
    BeginBlendMode(BLEND_ALPHA_PREMULTIPLY);

    if (t.wish >= 0) {  // gewuenschte Farbe im Wunschfeld
        bool red = t.wish == DIAMONDS || t.wish == HEARTS;
        quad({{WISH_X, 0.008f, 0}, 0, 0}, CARD_W * 0.92f, CARD_H * 0.92f, cell(COL_SUIT + t.wish, ROW_EXTRA), atlas_,
             red ? Color{255, 92, 92, 255} : Color{245, 245, 245, 255});
    }
    if (stockCount_ > 0) {
        if (s.shadows) shadow(stockPose(0), stockCount_ * THICK);
        for (int i = 0; i < stockCount_; i++) card(stockPose(i), {}, WHITE, back);
    }
    if (s.shadows && !pile_.empty() && settled(cards_[pile_.front()]))
        shadow(cards_[pile_.front()].cur, discardCount_ * THICK);
    for (Card c : pile_)
        if (settled(cards_[c])) card(cards_[c].cur, faceOf(c), WHITE, back);

    auto drawOwn = [&] {
        if (hand_.empty()) return;
        bool front = facing(cards_[hand_[0]].target);
        for (int k = 0; k < int(hand_.size()); k++) {
            int i = front ? k : int(hand_.size()) - 1 - k;
            Card c = hand_[i];
            Pose p = cards_[c].cur;
            bool dim = s.showPlayable && t.myTurn && !t.canPlay(c, rules);
            if (i == hover && settled(cards_[c])) p.c = Vector3Add(p.c, Vector3Scale(upOf(p.tilt, p.yaw), 0.17f));
            card(p, faceOf(c), dim ? Color{168, 168, 168, 255} : WHITE, back);
        }
    };
    auto drawOpp = [&] {
        if (opp_.empty()) return;
        bool front = facing(rackPose(1, 0, 1));
        for (int k = 0; k < int(opp_.size()); k++)
            card(opp_[front ? k : int(opp_.size()) - 1 - k], cell(COL_UNKNOWN, ROW_EXTRA), WHITE, back);
    };
    if (camera.cam.position.z >= 0) { drawOpp(); drawOwn(); }  // die fernere Hand zuerst
    else { drawOwn(); drawOpp(); }
    // was zur Ablage unterwegs ist, fliegt ueber alles hinweg
    for (Card c : pile_) {
        const Anim& a = cards_[c];
        if (settled(a)) continue;
        if (s.shadows) shadow(a.cur, a.cur.c.y);
        card(a.cur, faceOf(c), WHITE, back);
    }

    rlDrawRenderBatchActive();
    EndBlendMode();
    rlEnableBackfaceCulling();
    rlEnableDepthMask();
    EndMode3D();
}

}  // namespace maumau
