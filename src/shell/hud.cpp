#include "shell/i18n.hpp"
#include "hud.hpp"

#include <algorithm>
#include <cmath>

#include "platform.hpp"

namespace hud {

namespace {
const float BUTTON = 56;  // Kantenlaenge der Touch-Schaltflaechen
Action pending = Action::None;

// Spielerkasten, Status und Zugliste passen nicht nebeneinander
bool narrow() { return GetScreenWidth() < 760 * gui::u(); }

float playerBoxWidth() {
    const float U = gui::u();
    return std::min(330 * U, GetScreenWidth() - (36 + 2 * BUTTON + 20) * U);
}

// Text, der breiter als maxWidth waere, entsprechend kleiner setzen
float fitSize(const std::string& text, float size, float maxWidth) {
    float w = gui::measure(text, size).x;
    return w > maxWidth ? size * maxWidth / w : size;
}

bool touchButton(Rectangle r) {
    gui::box(r);
    return IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(GetMousePosition(), r);
}
}  // namespace

void playerBox(Slot slot, const Player& p) {
    const float U = gui::u();
    float w = playerBoxWidth(), h = 74 * U, x = 18 * U;
    float y = slot == Slot::Top ? 18 * U : GetScreenHeight() - 92 * U;
    gui::box({x, y, w, h}, 1, p.active);
    float nameRoom = w - 32 * U - (p.side.empty() ? 0 : gui::measure(p.side, 26).x + 12 * U);
    gui::text(p.name, x + 16 * U, y + 9 * U, fitSize(p.name, 22, nameRoom), p.active ? gui::col::FOCUS : gui::col::TEXT);
    if (!p.side.empty()) {
        Vector2 m = gui::measure(p.side, 26);
        gui::text(p.side, x + w - m.x - 16 * U, y + 7 * U, 26, p.sideColor);
    }
    float detailSize = fitSize(p.detail, p.detailSize, w - 32 * U);
    gui::text(p.detail, x + 16 * U, y + (60 - detailSize) * U, detailSize, gui::col::DIM);
}

void status(const std::string& text, Color color) {
    const float U = gui::u();
    float size = fitSize(text, 24, GetScreenWidth() - 80 * U);
    Vector2 m = gui::measure(text, size);
    Rectangle r = {(GetScreenWidth() - m.x) / 2 - 22 * U, (narrow() ? 100 : 18) * U, m.x + 44 * U, m.y + 18 * U};
    gui::box(r);
    gui::text(text, r.x + 22 * U, r.y + 9 * U, size, color);
}

void moveList(const std::vector<std::string>& plies, float width) {
    const float U = gui::u();
    float w = width * U, x = GetScreenWidth() - w - 18 * U, y = (narrow() ? 152 : 18) * U;
    int rowsMax = narrow() ? 3 : std::max(4, int((GetScreenHeight() - 160 * U) / (26 * U)) - 2);
    int total = int(plies.size() + 1) / 2;
    int first = std::max(0, total - rowsMax);
    int shown = total - first;
    gui::box({x, y, w, (52 + std::max(1, shown) * 26) * U});
    gui::text(i18n::tr("Züge"), x + 16 * U, y + 10 * U, 22, gui::col::FOCUS);
    for (int i = 0; i < shown; i++) {
        int n = first + i;
        float ry = y + (44 + i * 26) * U;
        gui::text(std::to_string(n + 1) + ".", x + 16 * U, ry, 19, gui::col::DIM);
        gui::text(plies[n * 2], x + 62 * U, ry, 19, gui::col::TEXT);
        if (size_t(n * 2 + 1) < plies.size()) gui::text(plies[n * 2 + 1], x + 0.6f * w, ry, 19, gui::col::TEXT);
    }
    if (total == 0) gui::text("–", x + 16 * U, y + 44 * U, 19, gui::col::DIM);
}

Action controls(const std::string& keys, bool chat) {
    const float U = gui::u();
    if (!platform::touch()) {
        Vector2 m = gui::measure(keys, 16);
        gui::text(keys, GetScreenWidth() - m.x - 20 * U, GetScreenHeight() - m.y - 16 * U, 16, {200, 200, 210, 170});
        return Action::None;
    }
    Action now = pending;
    pending = Action::None;
    float b = BUTTON * U;
    Rectangle r = {GetScreenWidth() - 18 * U - b, GetScreenHeight() - 18 * U - b, b, b};
    if (touchButton(r)) pending = Action::Menu;
    for (int i = -1; i <= 1; i++)  // drei Balken
        DrawRectangleRounded({r.x + b * 0.28f, r.y + b * (0.5f + i * 0.17f) - 2 * U, b * 0.44f, 4 * U}, 1, 4, gui::col::TEXT);
    if (chat) {
        r.x -= b + 10 * U;
        if (touchButton(r)) pending = Action::Chat;
        // Sprechblase
        Rectangle bubble = {r.x + b * 0.24f, r.y + b * 0.27f, b * 0.52f, b * 0.36f};
        DrawRectangleRounded(bubble, 0.5f, 6, gui::col::TEXT);
        DrawTriangle({bubble.x + b * 0.10f, bubble.y + bubble.height - U}, {bubble.x + b * 0.08f, bubble.y + bubble.height + b * 0.13f},
                     {bubble.x + b * 0.26f, bubble.y + bubble.height - U}, gui::col::TEXT);
    }
    return now;
}

void touchHelp(gui::Menu& menu) {
    menu.label(i18n::tr("Zwei Finger ziehen: Kamera drehen    Auf- und zuziehen: Zoom"), gui::col::DIM, 18)
        .label(i18n::tr("Schaltfläche unten rechts oder Zurück: Menü"), gui::col::DIM, 18);
}

Chat chatInput(std::string& text) {
    const float U = gui::u();
    const bool touch = platform::touch();
    float w = std::min(GetScreenWidth() - 40 * U, 760 * U), h = 56 * U;
    // die Bildschirmtastatur verdeckt die untere Bildhaelfte
    Rectangle r = {(GetScreenWidth() - w) / 2, touch ? 160 * U : GetScreenHeight() - h - 60 * U, w, h};
    Chat state = Chat::Editing;
    if (touch) {
        platform::textInput("chat", text, 120, false, i18n::tr("Nachricht"));
        if (platform::textInputDone()) state = text.empty() ? Chat::Cancelled : Chat::Sent;
        else if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && !CheckCollisionPointRec(GetMousePosition(), r))
            state = Chat::Cancelled;
    }
    int ch;
    while ((ch = GetCharPressed()) > 0)
        if (text.size() < 120 && ch >= 32) {
            int len;
            const char* utf8 = CodepointToUTF8(ch, &len);
            text.append(utf8, len);
        }
    if ((IsKeyPressed(KEY_BACKSPACE) || IsKeyPressedRepeat(KEY_BACKSPACE)) && !text.empty()) {
        size_t p = text.size() - 1;
        while (p > 0 && (text[p] & 0xC0) == 0x80) p--;
        text.erase(p);
    }
    gui::box(r, 1, true);
    std::string line = i18n::tr("Nachricht: ") + text + (std::fmod(GetTime(), 1.0) < 0.6 ? "_" : " ");
    float size = fitSize(line, 22, w - 36 * U);
    gui::text(line, r.x + 18 * U, r.y + (h - gui::measure("Ag", size).y) / 2, size, gui::col::TEXT);
    if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER)) state = Chat::Sent;
    if (IsKeyPressed(KEY_ESCAPE)) state = Chat::Cancelled;
    if (touch && state != Chat::Editing) platform::endTextInput();
    return state;
}

}  // namespace hud
