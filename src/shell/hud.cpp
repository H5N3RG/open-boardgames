#include "hud.hpp"

#include <algorithm>
#include <cmath>

namespace hud {

void playerBox(Slot slot, const Player& p) {
    const float U = gui::u();
    float w = 330 * U, h = 74 * U, x = 18 * U;
    float y = slot == Slot::Top ? 18 * U : GetScreenHeight() - 92 * U;
    gui::box({x, y, w, h}, 1, p.active);
    gui::text(p.name, x + 16 * U, y + 9 * U, 22, p.active ? gui::col::FOCUS : gui::col::TEXT);
    if (!p.side.empty()) {
        Vector2 m = gui::measure(p.side, 26);
        gui::text(p.side, x + w - m.x - 16 * U, y + 7 * U, 26, p.sideColor);
    }
    gui::text(p.detail, x + 16 * U, y + (60 - p.detailSize) * U, p.detailSize, gui::col::DIM);
}

void status(const std::string& text, Color color) {
    const float U = gui::u();
    Vector2 m = gui::measure(text, 24);
    Rectangle r = {(GetScreenWidth() - m.x) / 2 - 22 * U, 18 * U, m.x + 44 * U, m.y + 18 * U};
    gui::box(r);
    gui::text(text, r.x + 22 * U, r.y + 9 * U, 24, color);
}

void moveList(const std::vector<std::string>& plies, float width) {
    const float U = gui::u();
    float w = width * U, x = GetScreenWidth() - w - 18 * U, y = 18 * U;
    int rowsMax = std::max(4, int((GetScreenHeight() - 160 * U) / (26 * U)) - 2);
    int total = int(plies.size() + 1) / 2;
    int first = std::max(0, total - rowsMax);
    int shown = total - first;
    gui::box({x, y, w, (52 + std::max(1, shown) * 26) * U});
    gui::text("Züge", x + 16 * U, y + 10 * U, 22, gui::col::FOCUS);
    for (int i = 0; i < shown; i++) {
        int n = first + i;
        float ry = y + (44 + i * 26) * U;
        gui::text(std::to_string(n + 1) + ".", x + 16 * U, ry, 19, gui::col::DIM);
        gui::text(plies[n * 2], x + 62 * U, ry, 19, gui::col::TEXT);
        if (size_t(n * 2 + 1) < plies.size()) gui::text(plies[n * 2 + 1], x + 0.6f * w, ry, 19, gui::col::TEXT);
    }
    if (total == 0) gui::text("–", x + 16 * U, y + 44 * U, 19, gui::col::DIM);
}

void hint(const std::string& text) {
    const float U = gui::u();
    Vector2 m = gui::measure(text, 16);
    gui::text(text, GetScreenWidth() - m.x - 20 * U, GetScreenHeight() - m.y - 16 * U, 16, {200, 200, 210, 170});
}

Chat chatInput(std::string& text) {
    const float U = gui::u();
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
    float w = std::min(GetScreenWidth() - 40 * U, 760 * U), h = 56 * U;
    Rectangle r = {(GetScreenWidth() - w) / 2, GetScreenHeight() - h - 60 * U, w, h};
    gui::box(r, 1, true);
    std::string line = "Nachricht: " + text + (std::fmod(GetTime(), 1.0) < 0.6 ? "_" : " ");
    gui::text(line, r.x + 18 * U, r.y + (h - gui::measure("Ag", 22).y) / 2, 22, gui::col::TEXT);
    if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER)) return Chat::Sent;
    if (IsKeyPressed(KEY_ESCAPE)) return Chat::Cancelled;
    return Chat::Editing;
}

}  // namespace hud
