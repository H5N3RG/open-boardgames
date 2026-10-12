#pragma once
// Sofortmodus-GUI im Stil von Neverball: halbtransparente, abgerundete Popups,
// gelb hervorgehobener Fokus, bedienbar mit Maus und Tastatur.
#include <string>
#include <vector>

#include "raylib.h"

namespace gui {

constexpr int BACK = -2;  // Rueckgabewert bei Escape
constexpr int NONE = -1;

namespace col {
const Color TEXT = {240, 240, 240, 255};
const Color DIM = {165, 170, 180, 255};
const Color FOCUS = {255, 222, 60, 255};
const Color TITLE_TOP = {255, 236, 80, 255};
const Color TITLE_BOTTOM = {255, 150, 30, 255};
const Color WARN = {255, 90, 80, 255};
const Color GOOD = {120, 230, 120, 255};
}  // namespace col

void init(const std::string& fontPath);
void shutdown();
void beginFrame();
void setPanelAlpha(float a);  // Grunddeckkraft der Panels (Einstellung)
float u();                    // Skalierungseinheit (1.0 bei 720p)
Vector2 measure(const std::string& s, float size);
void text(const std::string& s, float x, float y, float size, Color c, bool shadow = true);
void textCentered(const std::string& s, float cx, float y, float size, Color c, bool shadow = true);
void textTwoTone(const std::string& s, float x, float y, float size, Color top, Color bottom);
void box(Rectangle r, float alphaMul = 1.0f, bool highlight = false);
bool mouseOverUi();  // Maus ueber einem Panel des letzten Frames
void markUiRect(Rectangle r);

enum class Anchor { Center, Top, Bottom };

class Menu {
public:
    explicit Menu(const std::string& key);
    Menu& title(const std::string& s);
    Menu& label(const std::string& s, Color c = col::TEXT, float size = 22);
    Menu& button(int id, const std::string& s, bool enabled = true, bool sameLine = false, float size = 26);
    Menu& choice(int id, const std::string& label, const std::vector<std::string>& opts, int* idx);
    Menu& toggle(int id, const std::string& label, bool* v);
    Menu& slider(int id, const std::string& label, float* v, float mn, float mx, float step);
    Menu& textField(int id, const std::string& label, std::string* s, int maxLen, bool digitsOnly = false);
    Menu& space(float h = 12);
    Menu& width(float w) { minWidth_ = w; return *this; }
    Menu& anchor(Anchor a) { anchor_ = a; return *this; }
    Menu& focusOn(int id);
    int run();  // zeichnet und verarbeitet Eingaben; liefert aktivierte ID, BACK oder NONE
#ifdef __ANDROID__
    int runMobile();  // randloses Fullscreen-Drawer-Menue (M3), nur Android-Variante
#endif

private:
    enum Kind { TITLE, LABEL, BUTTON, CHOICE, TOGGLE, SLIDER, TEXT, SPACE };
    struct Item {
        Kind kind;
        int id = NONE;
        std::string text;
        std::vector<std::string> opts;
        int* idx = nullptr;
        bool* flag = nullptr;
        float* val = nullptr;
        float mn = 0, mx = 1, step = 0.1f;
        std::string* str = nullptr;
        int maxLen = 0;
        bool digits = false;
        bool enabled = true;
        bool sameLine = false;
        float size = 22;
        Color color = col::TEXT;
        Rectangle rect{};
    };
    std::string key_;
    std::vector<Item> items_;
    float minWidth_ = 0;
    Anchor anchor_ = Anchor::Center;
    int forceFocus_ = NONE;
    bool selectable(const Item& it) const {
        return it.enabled && (it.kind == BUTTON || it.kind == CHOICE || it.kind == TOGGLE ||
                              it.kind == SLIDER || it.kind == TEXT);
    }
};

}  // namespace gui
