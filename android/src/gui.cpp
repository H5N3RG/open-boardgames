#include "gui.hpp"

#ifdef __ANDROID__
#include "syskb.hpp"
#endif

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>

#include "audio.hpp"

namespace gui {

namespace {
Font font;
bool fontLoaded = false;
float panelAlpha = 0.62f;
float alphaMul = 1.0f;  // Einblendanimation des aktuell gezeichneten Menues
long frame = 0;
std::vector<Rectangle> uiRects, uiRectsPrev;

struct MenuState {
    int focus = NONE;
    long lastFrame = -10;
    double openTime = 0;
    int dragging = NONE;
#ifdef __ANDROID__
    // Mobiles Drawer-Menue (M3): Zustand pro Menue-Key.
    float drawer = 0;         // 0 geschlossen .. 1 offen (animiert)
    float drawerTarget = 1;
    float scroll = 0;         // vertikaler Scroll-Offset des Inhalts
    float downX = 0, downY = 0;
    bool downOnBg = false;    // Press begann auf Drawer-Hintergrund (Scroll-Geste)
    bool downOnScrim = false;  // Press begann ausserhalb des Drawers
    bool scrolled = false;    // Schwelle ueberschritten -> kein Tap
#endif
};
std::map<std::string, MenuState> states;

Color fade(Color c, float a = 1.0f) {
    c.a = (unsigned char)std::clamp(c.a * a * alphaMul, 0.0f, 255.0f);
    return c;
}

float easeOut(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return 1 - (1 - t) * (1 - t) * (1 - t);
}

bool activateKey() { return IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER); }
}  // namespace

void init(const std::string& fontPath) {
    std::vector<int> cps;
    for (int c = 32; c < 127; c++) cps.push_back(c);
    for (int c = 160; c < 256; c++) cps.push_back(c);
    for (int c : {0x2013, 0x2014, 0x2026, 0x2022, 0x2190, 0x2191, 0x2192, 0x2193, 0x2039, 0x203A,
                  0x25B6, 0x25C0, 0x25CB, 0x25CF, 0x2713, 0x2717, 0x00BD})
        cps.push_back(c);
    for (int c = 0x2654; c <= 0x265F; c++) cps.push_back(c);  // Schachsymbole
    font = LoadFontEx(fontPath.c_str(), 72, cps.data(), (int)cps.size());
    fontLoaded = font.texture.id != 0;
    if (!fontLoaded) font = GetFontDefault();
    GenTextureMipmaps(&font.texture);
    SetTextureFilter(font.texture, TEXTURE_FILTER_TRILINEAR);
}

void shutdown() {
    if (fontLoaded) UnloadFont(font);
}

void beginFrame() {
    frame++;
    uiRectsPrev.swap(uiRects);
    uiRects.clear();
    alphaMul = 1.0f;
}

void setPanelAlpha(float a) { panelAlpha = a; }
#ifdef __ANDROID__
namespace {
float uiScaleMul = 1.0f;  // Portrait-Korrektur: Menue-Skalierung an der Schmalseite
struct ScaleGuard {
    float prev;
    ScaleGuard(float m) : prev(uiScaleMul) { uiScaleMul = m; }
    ~ScaleGuard() { uiScaleMul = prev; }
};
}  // namespace
#endif
float u() {
    float base = std::max(0.5f, GetScreenHeight() / 720.0f);
#ifdef __ANDROID__
    return base * uiScaleMul;
#else
    return base;
#endif
}

Vector2 measure(const std::string& s, float size) { return MeasureTextEx(font, s.c_str(), size * u(), 0); }

void text(const std::string& s, float x, float y, float size, Color c, bool shadow) {
    float sz = size * u();
    if (shadow) {
        float o = std::max(1.0f, sz * 0.06f);
        DrawTextEx(font, s.c_str(), {x + o, y + o}, sz, 0, fade({0, 0, 0, 160}, c.a / 255.0f));
    }
    DrawTextEx(font, s.c_str(), {x, y}, sz, 0, fade(c));
}

void textCentered(const std::string& s, float cx, float y, float size, Color c, bool shadow) {
    text(s, cx - measure(s, size).x / 2, y, size, c, shadow);
}

void textTwoTone(const std::string& s, float x, float y, float size, Color top, Color bottom) {
    float sz = size * u();
    float o = std::max(1.5f, sz * 0.06f);
    DrawTextEx(font, s.c_str(), {x + o, y + o}, sz, 0, fade({0, 0, 0, 170}));
    Vector2 m = measure(s, size);
    int split = int(y + m.y * 0.55f);
    BeginScissorMode(int(x - 4), int(y - 4), int(m.x + 8), split - int(y - 4));
    DrawTextEx(font, s.c_str(), {x, y}, sz, 0, fade(top));
    EndScissorMode();
    BeginScissorMode(int(x - 4), split, int(m.x + 8), int(m.y + 8));
    DrawTextEx(font, s.c_str(), {x, y}, sz, 0, fade(bottom));
    EndScissorMode();
}

void markUiRect(Rectangle r) { uiRects.push_back(r); }

bool mouseOverUi() {
    Vector2 m = GetMousePosition();
    for (auto& r : uiRectsPrev)
        if (CheckCollisionPointRec(m, r)) return true;
    for (auto& r : uiRects)
        if (CheckCollisionPointRec(m, r)) return true;
    return false;
}

void box(Rectangle r, float a, bool highlight) {
    float rad = 16 * u();
    float roundness = std::min(1.0f, 2 * rad / std::min(r.width, r.height));
    Color base = {18, 20, 28, (unsigned char)(255 * panelAlpha)};
    DrawRectangleRounded(r, roundness, 10, fade(base, a));
    // weicher Glanz in der oberen Haelfte
    Rectangle sheen = {r.x + rad * 0.6f, r.y + 2, r.width - rad * 1.2f, r.height * 0.45f};
    DrawRectangleGradientV((int)sheen.x, (int)sheen.y, (int)sheen.width, (int)sheen.height,
                           fade({255, 255, 255, 26}, a), fade({255, 255, 255, 0}, a));
    DrawRectangleRoundedLinesEx(r, roundness, 10, 1.5f * u(),
                                fade(highlight ? Color{255, 222, 60, 140} : Color{255, 255, 255, 45}, a));
    markUiRect(r);
}

// ---------------------------------------------------------------- Menu

Menu::Menu(const std::string& key) : key_(key) {}

Menu& Menu::title(const std::string& s) {
    Item it{TITLE};
    it.text = s;
    it.size = 54;
    items_.push_back(it);
    return *this;
}
Menu& Menu::label(const std::string& s, Color c, float size) {
    Item it{LABEL};
    it.text = s;
    it.color = c;
    it.size = size;
    items_.push_back(it);
    return *this;
}
Menu& Menu::button(int id, const std::string& s, bool enabled, bool sameLine, float size) {
    Item it{BUTTON};
    it.id = id;
    it.text = s;
    it.enabled = enabled;
    it.sameLine = sameLine;
    it.size = size;
    items_.push_back(it);
    return *this;
}
Menu& Menu::choice(int id, const std::string& label, const std::vector<std::string>& opts, int* idx) {
    Item it{CHOICE};
    it.id = id;
    it.text = label;
    it.opts = opts;
    it.idx = idx;
    *idx = std::clamp(*idx, 0, (int)opts.size() - 1);
    items_.push_back(it);
    return *this;
}
Menu& Menu::toggle(int id, const std::string& label, bool* v) {
    Item it{TOGGLE};
    it.id = id;
    it.text = label;
    it.flag = v;
    items_.push_back(it);
    return *this;
}
Menu& Menu::slider(int id, const std::string& label, float* v, float mn, float mx, float step) {
    Item it{SLIDER};
    it.id = id;
    it.text = label;
    it.val = v;
    it.mn = mn;
    it.mx = mx;
    it.step = step;
    items_.push_back(it);
    return *this;
}
Menu& Menu::textField(int id, const std::string& label, std::string* s, int maxLen, bool digitsOnly) {
    Item it{TEXT};
    it.id = id;
    it.text = label;
    it.str = s;
    it.maxLen = maxLen;
    it.digits = digitsOnly;
    items_.push_back(it);
    return *this;
}
Menu& Menu::space(float h) {
    Item it{SPACE};
    it.size = h;
    items_.push_back(it);
    return *this;
}
Menu& Menu::focusOn(int id) {
    forceFocus_ = id;
    return *this;
}

int Menu::run() {
#ifdef __ANDROID__
    return runMobile();
#else
    const float U = u();
    MenuState& st = states[key_];
    bool opened = st.lastFrame < frame - 1;
    st.lastFrame = frame;
    if (opened) {
        st.openTime = GetTime();
        st.dragging = NONE;
    }
    if (forceFocus_ != NONE && opened) st.focus = forceFocus_;

    // --- Zeilen bilden
    std::vector<std::vector<int>> rows;
    for (int i = 0; i < (int)items_.size(); i++) {
        if (items_[i].sameLine && !rows.empty()) rows.back().push_back(i);
        else rows.push_back({i});
    }

    // --- Masse bestimmen
    const float pad = 26 * U, gap = 10 * U, ctrlH = 44 * U;
    float labelCol = 0, ctrlCol = 230 * U, inner = 0;
    for (auto& it : items_) {
        if (it.kind == CHOICE) {
            for (auto& o : it.opts) ctrlCol = std::max(ctrlCol, measure(o, 22).x + 90 * U);
        }
        if (it.kind == CHOICE || it.kind == TOGGLE || it.kind == SLIDER || it.kind == TEXT)
            labelCol = std::max(labelCol, measure(it.text, 22).x);
        if (it.kind == TEXT) ctrlCol = std::max(ctrlCol, measure(std::string(std::min(it.maxLen, 22), 'W'), 20).x * 0.75f);
    }
    if (labelCol > 0) inner = labelCol + 28 * U + ctrlCol;
    std::vector<float> rowH(rows.size());
    for (size_t r = 0; r < rows.size(); r++) {
        float w = 0, h = 0;
        for (int i : rows[r]) {
            Item& it = items_[i];
            switch (it.kind) {
                case TITLE: h = std::max(h, 70 * U); w += measure(it.text, it.size).x + 30 * U; break;
                case LABEL: h = std::max(h, it.size * 1.4f * U); w += measure(it.text, it.size).x + 10 * U; break;
                case BUTTON: h = std::max(h, std::max(46.0f, it.size * 1.8f) * U);
                             w += measure(it.text, it.size).x + 56 * U; break;
                case SPACE: h = std::max(h, it.size * U); break;
                default: h = std::max(h, ctrlH + 6 * U);
            }
        }
        w += gap * (rows[r].size() - 1);
        inner = std::max(inner, w);
        rowH[r] = h;
    }
    inner = std::max(inner, minWidth_ * U - 2 * pad);
    float totalH = 2 * pad;
    for (size_t r = 0; r < rows.size(); r++) totalH += rowH[r] + (r ? gap : 0);
    float panelW = inner + 2 * pad;

    float anim = easeOut(float(GetTime() - st.openTime) / 0.22f);
    alphaMul = anim;
    float px = (GetScreenWidth() - panelW) / 2;
    float py = anchor_ == Anchor::Top ? 36 * U
             : anchor_ == Anchor::Bottom ? GetScreenHeight() - totalH - 36 * U
             : (GetScreenHeight() - totalH) / 2;
    py += (1 - anim) * 28 * U;

    // --- Rechtecke berechnen
    float y = py + pad;
    for (size_t r = 0; r < rows.size(); r++) {
        int n = (int)rows[r].size();
        float w = (inner - gap * (n - 1)) / n;
        for (int k = 0; k < n; k++) {
            Item& it = items_[rows[r][k]];
            it.rect = {px + pad + k * (w + gap), y, w, rowH[r]};
            if (it.kind == CHOICE || it.kind == TOGGLE || it.kind == SLIDER || it.kind == TEXT)
                it.rect = {px + pad + inner - ctrlCol, y + 3 * U, ctrlCol, ctrlH};
        }
        y += rowH[r] + gap;
    }

    // --- Fokus / Eingabe
    std::vector<int> sel;
    std::vector<int> rowOf(items_.size(), 0);
    for (size_t r = 0; r < rows.size(); r++)
        for (int i : rows[r]) rowOf[i] = (int)r;
    for (int i = 0; i < (int)items_.size(); i++)
        if (selectable(items_[i])) sel.push_back(i);
    auto indexOfId = [&](int id) {
        for (int i : sel)
            if (items_[i].id == id) return i;
        return -1;
    };
    int fi = indexOfId(st.focus);
    if (fi < 0 && !sel.empty()) {
        fi = sel.front();
        st.focus = items_[fi].id;
    }
    int prevFocus = st.focus;
    int result = NONE;

    Vector2 mouse = GetMousePosition();
    Vector2 md = GetMouseDelta();
    bool mouseMoved = std::fabs(md.x) + std::fabs(md.y) > 0.5f;
    bool clicked = IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    int hovered = -1;
    for (int i : sel)
        if (CheckCollisionPointRec(mouse, items_[i].rect)) hovered = i;
    if (hovered >= 0 && (mouseMoved || clicked)) {
        fi = hovered;
        st.focus = items_[fi].id;
    }

    bool editingText = fi >= 0 && items_[fi].kind == TEXT;
    if (!sel.empty() && fi >= 0) {
        auto pos = std::find(sel.begin(), sel.end(), fi) - sel.begin();
        auto moveRow = [&](int dir) {
            int r = rowOf[fi];
            for (int step = 1; step <= (int)rows.size(); step++) {
                int rr = ((r + dir * step) % (int)rows.size() + (int)rows.size()) % (int)rows.size();
                for (int i : rows[rr])
                    if (selectable(items_[i])) { fi = i; return; }
            }
        };
        if (IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_TAB)) moveRow(+1);
        if (IsKeyPressed(KEY_UP)) moveRow(-1);
        Item& it = items_[fi];
        bool left = IsKeyPressed(KEY_LEFT) || IsKeyPressedRepeat(KEY_LEFT);
        bool right = IsKeyPressed(KEY_RIGHT) || IsKeyPressedRepeat(KEY_RIGHT);
        if (it.kind == BUTTON && (left || right)) {
            int ni = (int)pos + (right ? 1 : -1);
            if (ni >= 0 && ni < (int)sel.size() && rowOf[sel[ni]] == rowOf[fi]) fi = sel[ni];
        }
        st.focus = items_[fi].id;
        Item& f = items_[fi];
        switch (f.kind) {
            case BUTTON:
                if (activateKey() || (!editingText && IsKeyPressed(KEY_SPACE)) ||
                    (clicked && hovered == fi))
                    result = f.id;
                break;
            case CHOICE: {
                int n = (int)f.opts.size();
                bool clickL = clicked && hovered == fi && mouse.x < f.rect.x + f.rect.width * 0.35f;
                bool clickR = clicked && hovered == fi && !clickL;
                if (left || clickL) { *f.idx = (*f.idx + n - 1) % n; result = f.id; }
                if (right || clickR || activateKey()) { *f.idx = (*f.idx + 1) % n; result = f.id; }
                break;
            }
            case TOGGLE:
                if (left || right || activateKey() || IsKeyPressed(KEY_SPACE) || (clicked && hovered == fi)) {
                    *f.flag = !*f.flag;
                    result = f.id;
                }
                break;
            case SLIDER: {
                float old = *f.val;
                if (left) *f.val -= f.step;
                if (right) *f.val += f.step;
                if (clicked && hovered == fi) st.dragging = f.id;
                if (st.dragging == f.id && IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
                    float t = (mouse.x - f.rect.x - 12 * U) / (f.rect.width - 24 * U);
                    *f.val = f.mn + std::clamp(t, 0.0f, 1.0f) * (f.mx - f.mn);
                    *f.val = std::round(*f.val / f.step) * f.step;
                }
                *f.val = std::clamp(*f.val, f.mn, f.mx);
                if (*f.val != old) result = f.id;
                break;
            }
            case TEXT: {
#ifdef __ANDROID__
                // Systemtastatur (Vollabgleich): Java liefert den kompletten
                // Text, physische Tasten bleiben als Ergaenzung aktiv.
                std::string tag = key_ + "#" + std::to_string(f.id);
                if (syskb::sync(tag, *f.str, f.maxLen, f.digits, f.text)) result = f.id;
                if (syskb::donePressed()) {
                    moveRow(+1);
                    st.focus = items_[fi].id;
                }
#endif
                int ch;
                while ((ch = GetCharPressed()) > 0) {
                    if ((int)f.str->size() >= f.maxLen) continue;
                    if (f.digits && (ch < '0' || ch > '9')) continue;
                    if (ch < 32) continue;
                    int len = 0;
                    const char* utf8 = CodepointToUTF8(ch, &len);
                    f.str->append(utf8, len);
                    result = f.id;
                }
                if ((IsKeyPressed(KEY_BACKSPACE) || IsKeyPressedRepeat(KEY_BACKSPACE)) && !f.str->empty()) {
                    // UTF-8-sicher ein Zeichen loeschen
                    size_t p = f.str->size() - 1;
                    while (p > 0 && ((*f.str)[p] & 0xC0) == 0x80) p--;
                    f.str->erase(p);
                    result = f.id;
                }
                if (activateKey()) moveRow(+1), st.focus = items_[fi].id;
                break;
            }
            default: break;
        }
    }
    if (!IsMouseButtonDown(MOUSE_BUTTON_LEFT)) st.dragging = NONE;
    if (IsKeyPressed(KEY_ESCAPE)) result = BACK;
#ifdef __ANDROID__
    // Kein Textfeld fokussiert (oder Menue verlassen) -> Tastatur zu.
    bool textFocused = fi >= 0 && items_[fi].kind == TEXT && result != BACK;
    if (!textFocused && !sel.empty()) syskb::hide();
    if (result == BACK) syskb::hide();
#endif
    if (st.focus != prevFocus && !opened) sfx::play(sfx::FOCUS);
    if (result != NONE && result != BACK) {
        auto k = items_[indexOfId(result) >= 0 ? indexOfId(result) : 0].kind;
        if (k == BUTTON || k == CHOICE || k == TOGGLE) sfx::play(sfx::CLICK);
    }

    // --- Zeichnen
    box({px, py, panelW, totalH});
    float t = (float)GetTime();
    for (auto& it : items_) {
        bool focused = selectable(it) && it.id == st.focus;
        Rectangle r = it.rect;
        switch (it.kind) {
            case TITLE: {
                Vector2 m = measure(it.text, it.size);
                textTwoTone(it.text, r.x + (r.width - m.x) / 2, r.y + (r.height - m.y) / 2, it.size,
                            col::TITLE_TOP, col::TITLE_BOTTOM);
                break;
            }
            case LABEL: {
                Vector2 m = measure(it.text, it.size);
                text(it.text, r.x + (r.width - m.x) / 2, r.y + (r.height - m.y) / 2, it.size, it.color);
                break;
            }
            case BUTTON: {
                Color fill = focused ? Color{255, 255, 255, 60} : Color{255, 255, 255, 20};
                float rr = std::min(1.0f, 20 * U / r.height);
                DrawRectangleRounded(r, rr, 8, fade(fill));
                if (focused) DrawRectangleRoundedLinesEx(r, rr, 8, 2 * U, fade({255, 222, 60, 170}));
                float sz = it.size * (focused ? 1.0f + 0.04f * std::sin(t * 7) : 1.0f);
                Vector2 m = measure(it.text, sz);
                Color c = !it.enabled ? col::DIM : focused ? col::FOCUS : col::TEXT;
                if (!it.enabled) c.a = 140;
                text(it.text, r.x + (r.width - m.x) / 2, r.y + (r.height - m.y) / 2, sz, c);
                break;
            }
            case CHOICE:
            case TOGGLE:
            case SLIDER:
            case TEXT: {
                Vector2 lm = measure(it.text, 22);
                text(it.text, px + pad, r.y + (r.height - lm.y) / 2, 22, focused ? col::FOCUS : col::TEXT);
                Color fill = it.kind == TEXT ? Color{0, 0, 0, 90}
                           : focused ? Color{255, 255, 255, 50} : Color{255, 255, 255, 18};
                float rr = std::min(1.0f, 18 * U / r.height);
                DrawRectangleRounded(r, rr, 8, fade(fill));
                DrawRectangleRoundedLinesEx(r, rr, 8, 1.5f * U,
                                            fade(focused ? Color{255, 222, 60, 170} : Color{255, 255, 255, 40}));
                if (it.kind == CHOICE || it.kind == TOGGLE) {
                    std::string v = it.kind == CHOICE ? it.opts[*it.idx] : (*it.flag ? "An" : "Aus");
                    Color vc = it.kind == TOGGLE ? (*it.flag ? col::GOOD : col::DIM) : col::TEXT;
                    Vector2 vm = measure(v, 22);
                    text(v, r.x + (r.width - vm.x) / 2, r.y + (r.height - vm.y) / 2, 22, vc);
                    Color ac = focused ? col::FOCUS : col::DIM;
                    Vector2 am = measure("◀", 16);
                    text("◀", r.x + 12 * U, r.y + (r.height - am.y) / 2, 16, ac);
                    text("▶", r.x + r.width - 12 * U - am.x, r.y + (r.height - am.y) / 2, 16, ac);
                } else if (it.kind == SLIDER) {
                    float frac = (*it.val - it.mn) / (it.mx - it.mn);
                    Rectangle track = {r.x + 12 * U, r.y + r.height / 2 - 4 * U, r.width - 24 * U, 8 * U};
                    DrawRectangleRounded(track, 1, 6, fade({0, 0, 0, 120}));
                    Rectangle fillR = track;
                    fillR.width *= frac;
                    DrawRectangleRounded(fillR, 1, 6, fade(focused ? Color{255, 200, 50, 230} : Color{200, 200, 210, 200}));
                    DrawCircleV({track.x + track.width * frac, track.y + track.height / 2}, 9 * U,
                                fade(focused ? col::FOCUS : col::TEXT));
                    char buf[16];
                    std::snprintf(buf, sizeof buf, "%d%%", int(std::round(frac * 100)));
                    Vector2 vm = measure(buf, 16);
                    text(buf, r.x + r.width - vm.x - 14 * U, r.y + 2 * U, 16, col::DIM);
                } else {
                    std::string s = *it.str;
                    float sz = 22;
                    Vector2 vm = measure(s, sz);
                    float tx = r.x + 14 * U;
                    text(s, tx, r.y + (r.height - measure("Ag", sz).y) / 2, sz, col::TEXT);
                    if (focused && std::fmod(t, 1.0f) < 0.6f)
                        DrawRectangle(int(tx + vm.x + 2 * U), int(r.y + 10 * U), int(2 * U), int(r.height - 20 * U),
                                      fade(col::FOCUS));
                }
                break;
            }
            default: break;
        }
    }
    alphaMul = 1.0f;
    return result;
#endif
}  // Menu::run

#ifdef __ANDROID__
// Randloses Fullscreen-Drawer-Menue (M3): kein zentriertes Popup, nur
// transparenter Hintergrund im Popup-Stil; Inhalt faehrt per Hamburger-Icon
// in der TopBar vom linken Rand ein. Skalierung an der Schmalseite, damit
// im Hochformat nichts ueber den Rand laeuft; Ueberlaenge scrollt.
int Menu::runMobile() {
    const int W = GetScreenWidth(), H = GetScreenHeight();
    // Skalierung an der Schmalseite, aber nie kleiner als 720p-Referenz:
    // U<1 machte auf kleinen Displays alles unlesbar (kein Hartcodieren,
    // alle Groessen leiten sich von U ab).
    float baseU = std::max(0.5f, (float)H / 720.0f);
    float wantU = std::max((float)std::min(W, H) / 720.0f, 1.0f);
    ScaleGuard scaleGuard(wantU / baseU);
    const float U = u();  // effektiv: max(Schmalseite, 720) / 720
    MenuState& st = states[key_];
    bool opened = st.lastFrame < frame - 1;
    st.lastFrame = frame;
    if (opened) {
        st.openTime = GetTime();
        st.dragging = NONE;
        st.drawer = 0;  // beim Oeffnen von links einfahren
        st.drawerTarget = 1;
        st.scroll = 0;
        st.downOnBg = st.downOnScrim = st.scrolled = false;
    }
    if (forceFocus_ != NONE && opened) st.focus = forceFocus_;

    // Titel merken (wandert in die TopBar), TITLE-Zeilen entfallen im Drawer.
    std::string titleStr;
    for (auto& it : items_)
        if (it.kind == TITLE && titleStr.empty()) titleStr = it.text;

    // --- Zeilen bilden (ohne TITLE)
    std::vector<std::vector<int>> rows;
    for (int i = 0; i < (int)items_.size(); i++) {
        if (items_[i].kind == TITLE) continue;
        if (items_[i].sameLine && !rows.empty()) rows.back().push_back(i);
        else rows.push_back({i});
    }

    // --- Masse bestimmen (wie Desktop, aber im Drawer-Massstab)
    const float pad = 20 * U, gap = 10 * U, ctrlH = 48 * U;
    const float tb = 84 * U;  // TopBar mit Hamburger (+50 %: antippbar)
    float dw = std::min((float)W, std::max(560.0f * U, minWidth_ * U));
    float labelCol = 0, ctrlCol = 230 * U, inner = 0;
    for (auto& it : items_) {
        if (it.kind == TITLE) continue;
        if (it.kind == CHOICE) {
            for (auto& o : it.opts) ctrlCol = std::max(ctrlCol, measure(o, 22).x + 90 * U);
        }
        if (it.kind == CHOICE || it.kind == TOGGLE || it.kind == SLIDER || it.kind == TEXT)
            labelCol = std::max(labelCol, measure(it.text, 22).x);
        if (it.kind == TEXT) ctrlCol = std::max(ctrlCol, measure(std::string(std::min(it.maxLen, 22), 'W'), 20).x * 0.75f);
    }
    if (labelCol > 0) inner = labelCol + 28 * U + ctrlCol;
    // Passt Label+Control nicht nebeneinander (kleines Display), wird
    // gestapelt: Label oben, Control in voller Breite darunter.
    bool stacked = labelCol > 0 && inner > dw - 2 * pad;
    inner = dw - 2 * pad;
    if (stacked) ctrlCol = inner;
    const float labH = 36 * U;  // Labelzeile im Stapelmodus
    std::vector<float> rowH(rows.size());
    for (size_t r = 0; r < rows.size(); r++) {
        float w = 0, h = 0;
        for (int i : rows[r]) {
            Item& it = items_[i];
            switch (it.kind) {
                case LABEL: h = std::max(h, it.size * 1.4f * U); w += measure(it.text, it.size).x + 10 * U; break;
                case BUTTON: h = std::max(h, std::max(48.0f, it.size * 1.8f) * U);
                             w += measure(it.text, it.size).x + 56 * U; break;
                case SPACE: h = std::max(h, it.size * U); break;
                default: h = std::max(h, ctrlH + 6 * U + (stacked ? labH : 0));
            }
        }
        w += gap * (rows[r].size() - 1);
        // inner bleibt Drawer-Breite (randlos, nie ueber den Rand);
        // zu lange Button-Texte werden zentriert, ggf. per Scissor geclippt.
        (void)w;
        rowH[r] = h;
    }
    float totalH = 2 * pad;
    for (size_t r = 0; r < rows.size(); r++) totalH += rowH[r] + (r ? gap : 0);

    // --- Drawer-Animation + Scroll
    float dt = std::min(GetFrameTime(), 0.05f);
    st.drawer += (st.drawerTarget - st.drawer) * std::min(1.0f, dt * 12);
    if (std::fabs(st.drawerTarget - st.drawer) < 0.002f) st.drawer = st.drawerTarget;
    float dx = -dw * (1 - easeOut(st.drawer));  // 0 = offen
    float availH = (float)H - tb;
    float maxScroll = std::max(0.0f, totalH - availH + 16 * U);
    st.scroll = std::clamp(st.scroll, 0.0f, maxScroll);
    st.scroll -= GetMouseWheelMove() * 40 * U;
    st.scroll = std::clamp(st.scroll, 0.0f, maxScroll);

    float px = dx;
    float py = tb - st.scroll;

    // --- Rechtecke berechnen (Drawer-lokal)
    float y = py + pad;
    for (size_t r = 0; r < rows.size(); r++) {
        int n = (int)rows[r].size();
        float w = n ? (inner - gap * (n - 1)) / n : inner;
        for (int k = 0; k < n; k++) {
            Item& it = items_[rows[r][k]];
            it.rect = {px + pad + k * (w + gap), y, w, rowH[r]};
            if (it.kind == CHOICE || it.kind == TOGGLE || it.kind == SLIDER || it.kind == TEXT) {
                if (stacked)
                    it.rect = {px + pad, y + labH, inner, ctrlH};  // Label oben, Box vollbreit
                else
                    it.rect = {px + pad + inner - ctrlCol, y + 3 * U, ctrlCol, ctrlH};
            }
        }
        y += rowH[r] + gap;
    }

    // --- Fokus / Eingabe
    std::vector<int> sel;
    std::vector<int> rowOf(items_.size(), 0);
    for (size_t r = 0; r < rows.size(); r++)
        for (int i : rows[r]) rowOf[i] = (int)r;
    for (int i = 0; i < (int)items_.size(); i++)
        if (selectable(items_[i])) sel.push_back(i);
    auto indexOfId = [&](int id) {
        for (int i : sel)
            if (items_[i].id == id) return i;
        return -1;
    };
    int fi = indexOfId(st.focus);
    if (fi < 0 && !sel.empty()) {
        fi = sel.front();
        st.focus = items_[fi].id;
    }
    int prevFocus = st.focus;
    int result = NONE;

    Vector2 mouse = GetMousePosition();
    Vector2 md = GetMouseDelta();
    bool mouseMoved = std::fabs(md.x) + std::fabs(md.y) > 0.5f;
    bool pressed = IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    bool released = IsMouseButtonReleased(MOUSE_BUTTON_LEFT);
    bool down = IsMouseButtonDown(MOUSE_BUTTON_LEFT);
    bool drawerOpen = st.drawer > 0.5f;

    Rectangle burger = {12 * U, (tb - 60 * U) / 2, 64 * U, 60 * U};
    bool onBurger = CheckCollisionPointRec(mouse, burger);
    if (pressed && onBurger) {
        st.drawerTarget = drawerOpen ? 0 : 1;
        drawerOpen = st.drawerTarget == 1;
        if (drawerOpen) sfx::play(sfx::CLICK);
        else syskb::hide();
    }

    int hovered = -1;
    if (drawerOpen) {
        for (int i : sel)
            if (CheckCollisionPointRec(mouse, items_[i].rect)) hovered = i;
        if (hovered >= 0 && (mouseMoved || pressed)) {
            fi = hovered;
            st.focus = items_[fi].id;
        }
    }

    // Scroll-Geste: Press auf Drawer-Hintergrund (kein Control, kein Slider-Drag)
    if (pressed) {
        st.downX = mouse.x;
        st.downY = mouse.y;
        st.scrolled = false;
        st.downOnScrim = drawerOpen && mouse.y > tb && mouse.x > dx + dw;
        st.downOnBg = drawerOpen && !st.downOnScrim && mouse.y > tb && hovered < 0 && !onBurger;
    }
    if (down && st.downOnBg && st.dragging == NONE) {
        float dy = mouse.y - st.downY;
        if (std::fabs(mouse.x - st.downX) + std::fabs(dy) > 10 * U) st.scrolled = true;
        if (st.scrolled) {
            st.scroll = std::clamp(st.scroll - md.y, 0.0f, maxScroll);
            hovered = -1;
        }
    }
    if (released) {
        if (st.downOnScrim && !st.scrolled && drawerOpen) {
            st.drawerTarget = 0;  // Tap neben den Drawer -> schliessen
            syskb::hide();
        }
        st.downOnBg = st.downOnScrim = false;
    }

    bool editingText = drawerOpen && fi >= 0 && items_[fi].kind == TEXT;
    if (drawerOpen && !sel.empty() && fi >= 0 && !st.scrolled) {
        auto pos = std::find(sel.begin(), sel.end(), fi) - sel.begin();
        auto moveRow = [&](int dir) {
            int r = rowOf[fi];
            for (int step = 1; step <= (int)rows.size(); step++) {
                int rr = ((r + dir * step) % (int)rows.size() + (int)rows.size()) % (int)rows.size();
                for (int i : rows[rr])
                    if (selectable(items_[i])) { fi = i; return; }
            }
        };
        if (IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_TAB)) moveRow(+1);
        if (IsKeyPressed(KEY_UP)) moveRow(-1);
        Item& it = items_[fi];
        bool left = IsKeyPressed(KEY_LEFT) || IsKeyPressedRepeat(KEY_LEFT);
        bool right = IsKeyPressed(KEY_RIGHT) || IsKeyPressedRepeat(KEY_RIGHT);
        if (it.kind == BUTTON && (left || right)) {
            int ni = (int)pos + (right ? 1 : -1);
            if (ni >= 0 && ni < (int)sel.size() && rowOf[sel[ni]] == rowOf[fi]) fi = sel[ni];
        }
        st.focus = items_[fi].id;
        Item& f = items_[fi];
        switch (f.kind) {
            case BUTTON:
                if (activateKey() || (!editingText && IsKeyPressed(KEY_SPACE)) ||
                    (pressed && hovered == fi))
                    result = f.id;
                break;
            case CHOICE: {
                int n = (int)f.opts.size();
                bool clickL = pressed && hovered == fi && mouse.x < f.rect.x + f.rect.width * 0.35f;
                bool clickR = pressed && hovered == fi && !clickL;
                if (left || clickL) { *f.idx = (*f.idx + n - 1) % n; result = f.id; }
                if (right || clickR || activateKey()) { *f.idx = (*f.idx + 1) % n; result = f.id; }
                break;
            }
            case TOGGLE:
                if (left || right || activateKey() || IsKeyPressed(KEY_SPACE) || (pressed && hovered == fi)) {
                    *f.flag = !*f.flag;
                    result = f.id;
                }
                break;
            case SLIDER: {
                float old = *f.val;
                if (left) *f.val -= f.step;
                if (right) *f.val += f.step;
                if (pressed && hovered == fi) st.dragging = f.id;
                if (st.dragging == f.id && down) {
                    float t = (mouse.x - f.rect.x - 12 * U) / (f.rect.width - 24 * U);
                    *f.val = f.mn + std::clamp(t, 0.0f, 1.0f) * (f.mx - f.mn);
                    *f.val = std::round(*f.val / f.step) * f.step;
                }
                *f.val = std::clamp(*f.val, f.mn, f.mx);
                if (*f.val != old) result = f.id;
                break;
            }
            case TEXT: {
                std::string tag = key_ + "#" + std::to_string(f.id);
                if (syskb::sync(tag, *f.str, f.maxLen, f.digits, f.text)) result = f.id;
                if (syskb::donePressed()) {
                    moveRow(+1);
                    st.focus = items_[fi].id;
                }
                int ch;
                while ((ch = GetCharPressed()) > 0) {
                    if ((int)f.str->size() >= f.maxLen) continue;
                    if (f.digits && (ch < '0' || ch > '9')) continue;
                    if (ch < 32) continue;
                    int len = 0;
                    const char* utf8 = CodepointToUTF8(ch, &len);
                    f.str->append(utf8, len);
                    result = f.id;
                }
                if ((IsKeyPressed(KEY_BACKSPACE) || IsKeyPressedRepeat(KEY_BACKSPACE)) && !f.str->empty()) {
                    size_t p = f.str->size() - 1;
                    while (p > 0 && ((*f.str)[p] & 0xC0) == 0x80) p--;
                    f.str->erase(p);
                    result = f.id;
                }
                if (activateKey()) moveRow(+1), st.focus = items_[fi].id;
                break;
            }
            default: break;
        }
    }
    if (!down) st.dragging = NONE;
    if (IsKeyPressed(KEY_ESCAPE)) result = BACK;
    if (result == BACK && st.drawerTarget == 1) {
        // Erst Drawer schliessen statt Menue zu verlassen.
        st.drawerTarget = 0;
        syskb::hide();
        result = NONE;
    }
#ifdef __ANDROID__
    bool textFocused = drawerOpen && fi >= 0 && items_[fi].kind == TEXT && result != BACK;
    if (!textFocused) syskb::hide();
#endif
    if (st.focus != prevFocus && !opened) sfx::play(sfx::FOCUS);
    if (result != NONE && result != BACK) {
        auto k = items_[indexOfId(result) >= 0 ? indexOfId(result) : 0].kind;
        if (k == BUTTON || k == CHOICE || k == TOGGLE) sfx::play(sfx::CLICK);
    }

    // --- Zeichnen: nur transparenter Hintergrund, kein Popup-Kasten
    float t = (float)GetTime();
    DrawRectangle(0, 0, W, H, {0, 0, 0, 130});
    if (st.drawer > 0.01f) {
        float edge = dx + dw;
        if (edge < W) DrawRectangle((int)edge, (int)tb, W - (int)edge, H - (int)tb, {0, 0, 0, 110});
        // Drawerflaeche im Popup-Stil (flach, randlos, volle Hoehe)
        DrawRectangle((int)std::floor(dx), (int)tb, (int)dw + 1, H - (int)tb, {18, 20, 28, 235});
        DrawLineEx({edge, tb}, {edge, (float)H}, 1.5f * U, {255, 255, 255, 40});
        // Clipping: Inhalt laeuft nicht in TopBar/ausserhalb
        BeginScissorMode((int)std::floor(dx), (int)tb, (int)dw + 1, H - (int)tb);
        for (auto& it : items_) {
            if (it.kind == TITLE) continue;
            bool focused = selectable(it) && it.id == st.focus;
            Rectangle r = it.rect;
            if (r.y > H || r.y + r.height < tb) continue;
            switch (it.kind) {
                case LABEL: {
                    Vector2 m = measure(it.text, it.size);
                    text(it.text, r.x + (r.width - m.x) / 2, r.y + (r.height - m.y) / 2, it.size, it.color);
                    break;
                }
                case BUTTON: {
                    Color fill = focused ? Color{255, 255, 255, 60} : Color{255, 255, 255, 20};
                    float rr = std::min(1.0f, 20 * U / r.height);
                    DrawRectangleRounded(r, rr, 8, fade(fill));
                    if (focused) DrawRectangleRoundedLinesEx(r, rr, 8, 2 * U, fade({255, 222, 60, 170}));
                    float sz = it.size * (focused ? 1.0f + 0.04f * std::sin(t * 7) : 1.0f);
                    Vector2 m = measure(it.text, sz);
                    Color c = !it.enabled ? col::DIM : focused ? col::FOCUS : col::TEXT;
                    if (!it.enabled) c.a = 140;
                    text(it.text, r.x + (r.width - m.x) / 2, r.y + (r.height - m.y) / 2, sz, c);
                    break;
                }
                case CHOICE:
                case TOGGLE:
                case SLIDER:
                case TEXT: {
                    Vector2 lm = measure(it.text, 22);
                    // Stapelmodus: Label in eigener Zeile ueber der Box, sonst links daneben.
                    float ly = stacked ? r.y - labH + (labH - lm.y) / 2 : r.y + (r.height - lm.y) / 2;
                    text(it.text, px + pad, ly, 22, focused ? col::FOCUS : col::TEXT);
                    Color fill = it.kind == TEXT ? Color{0, 0, 0, 90}
                               : focused ? Color{255, 255, 255, 50} : Color{255, 255, 255, 18};
                    float rr = std::min(1.0f, 18 * U / r.height);
                    DrawRectangleRounded(r, rr, 8, fade(fill));
                    DrawRectangleRoundedLinesEx(r, rr, 8, 1.5f * U,
                                                fade(focused ? Color{255, 222, 60, 170} : Color{255, 255, 255, 40}));
                    if (it.kind == CHOICE || it.kind == TOGGLE) {
                        std::string v = it.kind == CHOICE ? it.opts[*it.idx] : (*it.flag ? "An" : "Aus");
                        Color vc = it.kind == TOGGLE ? (*it.flag ? col::GOOD : col::DIM) : col::TEXT;
                        Vector2 vm = measure(v, 22);
                        text(v, r.x + (r.width - vm.x) / 2, r.y + (r.height - vm.y) / 2, 22, vc);
                        Color ac = focused ? col::FOCUS : col::DIM;
                        Vector2 am = measure("◀", 16);
                        text("◀", r.x + 12 * U, r.y + (r.height - am.y) / 2, 16, ac);
                        text("▶", r.x + r.width - 12 * U - am.x, r.y + (r.height - am.y) / 2, 16, ac);
                    } else if (it.kind == SLIDER) {
                        float frac = (*it.val - it.mn) / (it.mx - it.mn);
                        Rectangle track = {r.x + 12 * U, r.y + r.height / 2 - 4 * U, r.width - 24 * U, 8 * U};
                        DrawRectangleRounded(track, 1, 6, fade({0, 0, 0, 120}));
                        Rectangle fillR = track;
                        fillR.width *= frac;
                        DrawRectangleRounded(fillR, 1, 6, fade(focused ? Color{255, 200, 50, 230} : Color{200, 200, 210, 200}));
                        DrawCircleV({track.x + track.width * frac, track.y + track.height / 2}, 9 * U,
                                    fade(focused ? col::FOCUS : col::TEXT));
                        char buf[16];
                        std::snprintf(buf, sizeof buf, "%d%%", int(std::round(frac * 100)));
                        Vector2 vm = measure(buf, 16);
                        text(buf, r.x + r.width - vm.x - 14 * U, r.y + 2 * U, 16, col::DIM);
                    } else {
                        std::string s = *it.str;
                        float sz = 22;
                        Vector2 vm = measure(s, sz);
                        float tx = r.x + 14 * U;
                        // Langer Text: Anfang wegschieben, Ende (Cursor) sichtbar halten.
                        float maxX = r.x + r.width - 10 * U;
                        if (tx + vm.x > maxX) tx = std::min(tx, maxX - vm.x);
                        text(s, tx, r.y + (r.height - measure("Ag", sz).y) / 2, sz, col::TEXT);
                        if (focused && std::fmod(t, 1.0f) < 0.6f)
                            DrawRectangle(int(tx + vm.x + 2 * U), int(r.y + 10 * U), int(2 * U), int(r.height - 20 * U),
                                          fade(col::FOCUS));
                    }
                    break;
                }
                default: break;
            }
        }
        EndScissorMode();
        markUiRect({dx, tb, dw, (float)H - tb});
    }
    // --- TopBar mit Hamburger (immer sichtbar, M3-Nav-Icon)
    DrawRectangle(0, 0, W, (int)tb, {18, 20, 28, 245});
    DrawLine(0, (int)tb, W, (int)tb, {255, 255, 255, 40});
    {
        float bw = 30 * U, bh = 3.0f * U, cx = burger.x + burger.width / 2;
        float cy = burger.y + burger.height / 2;
        Color bc = onBurger ? col::FOCUS : col::TEXT;
        for (int i = -1; i <= 1; i++)
            DrawRectangleRounded({cx - bw / 2, cy + i * 9.5f * U - bh / 2, bw, bh}, 1, 4, fade(bc));
        markUiRect({0, 0, (float)W, tb});
    }
    if (!titleStr.empty()) {
        float tx = burger.x + burger.width + 12 * U;
        Vector2 tm = measure(titleStr, 26);
        text(titleStr, tx, (tb - tm.y) / 2, 26, col::TEXT);
    }
    // Scroll-Hinweis
    if (maxScroll > 1 && drawerOpen) {
        float frac = st.scroll / maxScroll;
        float sh = availH * availH / totalH;
        sh = std::max(sh, 30 * U);
        float sy = tb + frac * (availH - sh);
        DrawRectangleRounded({dx + dw - 6 * U, sy, 4 * U, sh}, 1, 4, {255, 255, 255, 70});
    }
    alphaMul = 1.0f;
    return result;
}
#endif  // __ANDROID__

}  // namespace gui
