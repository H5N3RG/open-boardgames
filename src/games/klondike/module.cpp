// Klondike-Modul: Bildschirme, Spielablauf, Ziehen und Ablegen, HUD.
#include "module.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <random>

#include "klondike.hpp"
#include "raylib.h"
#include "raymath.h"
#include "settings.hpp"
#include "shell/audio.hpp"
#include "shell/gui.hpp"
#include "shell/hud.hpp"
#include "shell/shell.hpp"
#include "view.hpp"

namespace klondike {
namespace {

enum class Screen { Main, NewGame, Help, Game };
enum class Popup { None, Pause, Won };

// Widget-IDs (muessen unter SHELL_ID_BASE bleiben)
enum {
    B_PLAY = 1, B_SETTINGS, B_HELP, B_LEAVE, B_START, B_BACK,
    B_RESUME, B_UNDO, B_NEW, B_RESTART, B_MAINMENU, B_VIEW,
    C_DRAW, C_THEME, C_BACKCOLOR, C_ANIM, T_SHADOW,
};

class KlondikeModule : public GameModule {
public:
    bool start(Shell& shell) override;
    void stop() override;
    void update(float dt) override;
    void draw() override;
    std::vector<std::string> settingsTabs() const override { return {"Klondike"}; }
    void buildSettingsTab(int tab, gui::Menu& m) override;
    void debugScene(const std::string& name) override;

private:
    Shell* shell = nullptr;
    KlondikeSettings cfg;
    TableView view;
    Screen screen = Screen::Main;
    Popup popup = Popup::None;

    Game game;
    bool inGame = false;
    double elapsed = 0;     // Spielzeit, laeuft ab dem ersten Zug
    float autoTimer = 0;    // Takt des automatischen Fertigspielens
    float demoTimer = 0;    // Menue-Hintergrund: Karten werden von selbst gespielt

    // Karten an der Maus
    Drag drag;
    int dragCount = 0;
    Vector2 grabOffset{}, pressAt{};
    bool dragMoved = false;
    bool dragFrozen = false;  // Entwicklerhilfe: gehaltene Karten fuer ein Bild stehen lassen

    bool blocked() const { return shell->modal(); }  // Dialog der Anwendung liegt darueber
    std::string cfgDir() const { return shell->configDir("klondike"); }
    int drawCount() const { return cfg.drawCount == 1 ? 3 : 1; }

    void newGame(uint32_t seed);
    void leaveGame();
    void afterMove(bool toFoundation);
    void drawFromStock();
    void undo();
    void handleInput();
    int dropTarget(Vector2 cardCenter) const;
    void updateDemo(float dt);

    void runMenus();
    void runPopups();
    void drawHud();
};

std::string clockText(double s) {
    char buf[32];
    std::snprintf(buf, sizeof buf, "%d:%02d", int(s) / 60, int(s) % 60);
    return buf;
}

// ================================================================ Lebenszyklus

bool KlondikeModule::start(Shell& sh) {
    shell = &sh;
    cfg.load(cfgDir());
    std::string assetDir = shell->assetDir("klondike");
    if (!view.init(assetDir)) {
        TraceLog(LOG_ERROR, "Assets nicht gefunden in %s", assetDir.c_str());
        shell->message("Fehler", "Karten oder Tisch nicht gefunden: " + assetDir);
    }
    game.deal(std::random_device{}(), 1);
    view.gatherAt(STOCK);
    view.sync(game.st, game.drawCount);
    return true;
}

void KlondikeModule::stop() {
    if (!shell) return;
    cfg.save(cfgDir());
    view.shutdown();
}

// ================================================================ Update

void KlondikeModule::update(float dt) {
    bool active = inGame && screen == Screen::Game && popup == Popup::None && !blocked();
    if (!inGame) updateDemo(dt);

    if (active && !game.won()) {
        if (game.st.moves > 0) elapsed += dt;
        if (IsKeyPressed(KEY_U) || (IsKeyDown(KEY_LEFT_CONTROL) && IsKeyPressed(KEY_Z))) undo();
        if (IsKeyPressed(KEY_SPACE)) drawFromStock();
        if (IsKeyPressed(KEY_N)) newGame(std::random_device{}());
        // sind alle Karten offen, spielt sich der Rest von selbst
        if (game.canAutoComplete() && !drag.active) {
            autoTimer += dt;
            if (autoTimer > 0.11f) {
                autoTimer = 0;
                if (game.autoStep()) afterMove(true);
            }
        }
    }
    view.sync(game.st, game.drawCount);
    view.update(dt, cfg.animSpeed);
}

// Menue-Hintergrund: einfache Zuege von selbst spielen, bei Stillstand neu geben
void KlondikeModule::updateDemo(float dt) {
    demoTimer += dt;
    if (demoTimer < 0.9f) return;
    demoTimer = 0;
    for (int from = WASTE; from < PILE_COUNT; from++) {
        if (isFoundation(from) || game.st.piles[from].empty()) continue;
        int n = int(game.st.piles[from].size());
        // die laengste offene Folge zuerst versuchen, dann die oberste Karte
        for (int index = 0; index < n; index++) {
            int count = game.movableCount(from, index);
            if (count == 0) continue;
            bool exposes = index > 0 && !game.st.piles[from][index - 1].faceUp;
            int to = game.autoTarget(from, count);
            if (to >= 0 && (isFoundation(to) || exposes || from == WASTE)) {
                game.move(from, count, to);
                return;
            }
        }
    }
    if (game.st.moves > 160 || game.won() || !game.draw()) {
        game.deal(std::random_device{}(), 1);
        view.gatherAt(STOCK);
    }
}

// ================================================================ Partie

void KlondikeModule::newGame(uint32_t seed) {
    game.deal(seed, drawCount());
    view.gatherAt(STOCK);
    view.sync(game.st, game.drawCount);
    elapsed = 0;
    autoTimer = 0;
    drag = Drag{};
    inGame = true;
    screen = Screen::Game;
    popup = Popup::None;
    sfx::play(sfx::NOTIFY);
}

void KlondikeModule::leaveGame() {
    inGame = false;
    drag = Drag{};
    screen = Screen::Main;
    popup = Popup::None;
    game.deal(std::random_device{}(), 1);
    view.gatherAt(STOCK);
}

void KlondikeModule::afterMove(bool toFoundation) {
    sfx::play(toFoundation ? sfx::CAPTURE : sfx::MOVE);
    if (game.won()) {
        popup = Popup::Won;
        sfx::play(sfx::GAME_END);
    }
}

void KlondikeModule::drawFromStock() {
    if (game.draw()) sfx::play(sfx::FOCUS);
}

void KlondikeModule::undo() {
    drag = Drag{};
    if (game.undo()) {
        sfx::play(sfx::CLICK);
        if (popup == Popup::Won) popup = Popup::None;
    }
}

// Stapel, auf den die gehaltenen Karten gelegt wuerden: der naechste passende in Reichweite
int KlondikeModule::dropTarget(Vector2 c) const {
    int best = -1;
    float bestDist = 1e9f;
    for (int to = FOUNDATION; to < PILE_COUNT; to++) {
        if (!game.canMove(drag.pile, dragCount, to)) continue;
        Vector2 p = TableView::cardPos(game.st, game.drawCount, to, int(game.st.piles[to].size()));
        float dx = std::fabs(c.x - p.x), dz = std::fabs(c.y - p.y);
        if (dx > 0.85f || dz > 1.3f) continue;
        float d = dx * dx + dz * dz;
        if (d < bestDist) { bestDist = d; best = to; }
    }
    return best;
}

void KlondikeModule::handleInput() {
    if (dragFrozen) return;
    if (popup != Popup::None || blocked() || game.won()) {
        drag = Drag{};
        return;
    }
    Vector2 mouse = GetMousePosition(), tp;
    if (!view.tablePoint(mouse, tp)) return;

    if (!drag.active && !gui::mouseOverUi()) {
        int pile, index;
        bool onCard = view.hit(game.st, game.drawCount, tp, pile, index);
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && onCard) {
            if (pile == STOCK) {
                drawFromStock();
            } else if (int count = index >= 0 ? game.movableCount(pile, index) : 0; count > 0) {
                Vector2 c = TableView::cardPos(game.st, game.drawCount, pile, index);
                drag.active = true;
                drag.pile = pile;
                drag.index = index;
                drag.pos = c;
                drag.dropPile = -1;
                dragCount = count;
                grabOffset = Vector2Subtract(tp, c);
                pressAt = mouse;
                dragMoved = false;
            }
        }
        // Rechtsklick: oberste Karte direkt auf ihren Zielstapel
        if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT) && onCard && index >= 0 && !isFoundation(pile) && pile != STOCK)
            for (int f = FOUNDATION; f < TABLEAU; f++)
                if (index == int(game.st.piles[pile].size()) - 1 && game.move(pile, 1, f)) {
                    afterMove(true);
                    break;
                }
        return;
    }
    if (!drag.active) return;

    if (Vector2Distance(mouse, pressAt) > 6) dragMoved = true;
    if (dragMoved) {
        drag.pos = Vector2Subtract(tp, grabOffset);
        drag.dropPile = dropTarget(drag.pos);
    }
    if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT) || !IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
        // ohne Ziehen: ein Klick legt die Karten auf das naheliegende Ziel
        int to = dragMoved ? drag.dropPile : game.autoTarget(drag.pile, dragCount);
        int from = drag.pile, count = dragCount;
        drag = Drag{};
        if (to >= 0 && game.move(from, count, to)) afterMove(isFoundation(to));
    }
}

// ================================================================ Darstellung & Menues

void KlondikeModule::draw() {
    if (inGame && screen == Screen::Game) handleInput();
    view.draw(game.st, game.drawCount, drag, cfg);

    if (inGame) drawHud();
    if (blocked()) return;
    Popup before = popup;
    if (popup == Popup::None) runMenus();
    // ein im selben Frame geoeffnetes Popup erst ab dem naechsten Frame bedienen
    if (popup == before) runPopups();
}

void KlondikeModule::buildSettingsTab(int, gui::Menu& m) {
    std::vector<std::string> themes, backs;
    for (int i = 0; i < THEME_COUNT; i++) themes.push_back(THEMES[i].name);
    for (int i = 0; i < BACK_COUNT; i++) backs.push_back(BACKS[i].name);
    m.choice(C_THEME, "Tisch", themes, &cfg.theme)
        .choice(C_BACKCOLOR, "Kartenrücken", backs, &cfg.back)
        .toggle(T_SHADOW, "Schatten", &cfg.shadows)
        .choice(C_ANIM, "Animationen", {"Langsam", "Normal", "Schnell", "Aus"}, &cfg.animSpeed);
}

void KlondikeModule::runMenus() {
    using gui::Menu;
    switch (screen) {
        case Screen::Main: {
            Menu m("klondike-main");
            m.title("Klondike")
                .label("Solitär", gui::col::DIM, 18)
                .space(10)
                .button(B_PLAY, "Spielen")
                .button(B_SETTINGS, "Einstellungen")
                .button(B_HELP, "Regeln & Steuerung")
                .button(B_LEAVE, "Zurück zur Sammlung")
                .width(420);
            switch (m.run()) {
                case B_PLAY: screen = Screen::NewGame; break;
                case B_SETTINGS: shell->openSettings(); break;
                case B_HELP: screen = Screen::Help; break;
                case B_LEAVE:
                case gui::BACK: shell->exitToCollection(); break;
            }
            break;
        }
        case Screen::NewGame: {
            Menu m("klondike-newgame");
            m.title("Neues Spiel")
                .choice(C_DRAW, "Vom Talon ziehen", {"Eine Karte", "Drei Karten"}, &cfg.drawCount)
                .space(8)
                .button(B_START, "Karten geben")
                .button(B_BACK, "Zurück")
                .width(600);
            int r = m.run();
            if (r == B_START) {
                cfg.save(cfgDir());
                newGame(std::random_device{}());
            } else if (r == B_BACK || r == gui::BACK) {
                screen = Screen::Main;
            }
            break;
        }
        case Screen::Help: {
            Menu m("klondike-help");
            m.title("Regeln & Steuerung")
                .label("Ziel: alle Karten nach Farben vom Ass bis zum König ablegen", gui::col::TEXT, 20)
                .label("Auf den Spielstapeln absteigend und abwechselnd rot und schwarz anlegen", gui::col::TEXT, 20)
                .label("Offene Folgen dürfen zusammen umgelegt werden", gui::col::TEXT, 20)
                .label("Auf einen leeren Spielstapel darf nur ein König", gui::col::TEXT, 20)
                .label("Ist der Talon leer, wird die Ablage umgedreht und neu durchgespielt", gui::col::TEXT, 20)
                .space(6)
                .label("Karte ziehen und ablegen – oder anklicken: sie geht zum passenden Stapel", gui::col::DIM, 18)
                .label("Rechtsklick: Karte direkt auf ihren Zielstapel", gui::col::DIM, 18)
                .label("Talon anklicken oder Leertaste: Karte ziehen", gui::col::DIM, 18)
                .label("U oder Strg+Z: Zug zurück    N: neu geben    Esc: Menü", gui::col::DIM, 18)
                .space(8)
                .button(B_BACK, "Zurück")
                .width(820);
            int r = m.run();
            if (r == B_BACK || r == gui::BACK) screen = Screen::Main;
            break;
        }
        case Screen::Game:
            if (IsKeyPressed(KEY_ESCAPE)) popup = game.won() ? Popup::Won : Popup::Pause;
            break;
    }
}

void KlondikeModule::runPopups() {
    using gui::Menu;
    switch (popup) {
        case Popup::None: break;
        case Popup::Pause: {
            Menu m("klondike-pause");
            m.title("Pause")
                .button(B_RESUME, "Weiterspielen")
                .button(B_UNDO, "Zug zurücknehmen", game.canUndo())
                .button(B_RESTART, "Dieses Blatt neu beginnen", game.canUndo())
                .button(B_NEW, "Neu geben")
                .button(B_SETTINGS, "Einstellungen")
                .button(B_MAINMENU, "Hauptmenü")
                .width(480);
            switch (m.run()) {
                case B_RESUME:
                case gui::BACK: popup = Popup::None; break;
                case B_UNDO: popup = Popup::None; undo(); break;
                case B_RESTART: newGame(game.seed); break;
                case B_NEW: newGame(std::random_device{}()); break;
                case B_SETTINGS: shell->openSettings(); break;  // Pause bleibt darunter offen
                case B_MAINMENU: leaveGame(); break;
            }
            break;
        }
        case Popup::Won: {
            Menu m("klondike-won");
            m.title("Gewonnen!")
                .label(std::to_string(game.st.score) + " Punkte", gui::col::GOOD, 30)
                .label(std::to_string(game.st.moves) + " Züge  ·  " + clockText(elapsed), gui::col::DIM, 18)
                .space(8)
                .button(B_NEW, "Neu geben")
                .button(B_VIEW, "Tisch ansehen")
                .button(B_MAINMENU, "Hauptmenü")
                .width(480);
            switch (m.run()) {
                case B_NEW: newGame(std::random_device{}()); break;
                case B_VIEW:
                case gui::BACK: popup = Popup::None; break;
                case B_MAINMENU: leaveGame(); break;
            }
            break;
        }
    }
}

void KlondikeModule::drawHud() {
    std::string status = std::to_string(game.st.score) + " Punkte   ·   " + std::to_string(game.st.moves) +
                         " Züge   ·   " + clockText(elapsed);
    Color sc = gui::col::TEXT;
    if (game.won()) {
        status = "Gewonnen!   ·   " + status;
        sc = gui::col::FOCUS;
    } else if (game.canAutoComplete()) {
        status = "Alles offen – der Rest legt sich von selbst";
        sc = gui::col::FOCUS;
    }
    hud::status(status, sc);
    hud::hint("Esc: Menü   ·   U: Zug zurück   ·   Leertaste: Karte ziehen   ·   Rechtsklick: ablegen");
}

void KlondikeModule::debugScene(const std::string& s) {
    // ein Stueck weit von selbst spielen, damit ein Mittelspiel zu sehen ist
    auto autoplay = [&](int steps) {
        for (int n = 0; n < steps; n++) {
            bool moved = false;
            for (int from = WASTE; from < PILE_COUNT && !moved; from++) {
                if (isFoundation(from)) continue;
                for (int index = 0; index < int(game.st.piles[from].size()) && !moved; index++) {
                    int count = game.movableCount(from, index);
                    bool exposes = index > 0 && !game.st.piles[from][index - 1].faceUp;
                    int to = count ? game.autoTarget(from, count) : -1;
                    if (to >= 0 && (isFoundation(to) || exposes || from == WASTE)) moved = game.move(from, count, to);
                }
            }
            if (!moved && !game.draw()) break;
        }
        view.sync(game.st, game.drawCount, true);
    };
    if (s == "newgame") screen = Screen::NewGame;
    else if (s == "help") screen = Screen::Help;
    else if (s == "deal" || s == "game" || s == "pause" || s == "draw3" || s == "drag") {
        cfg.drawCount = s == "draw3" ? 1 : 0;
        newGame(2024);
        if (s == "deal") { view.sync(game.st, game.drawCount, true); return; }
        autoplay(s == "draw3" ? 14 : s == "drag" ? 18 : 45);
        elapsed = 83;
        if (s == "pause") popup = Popup::Pause;
        if (s == "drag") {  // eine offene Folge in der Hand, ueber einem passenden Stapel
            for (int from = TABLEAU; from < PILE_COUNT && !drag.active; from++)
                for (int index = 0; index < int(game.st.piles[from].size()) && !drag.active; index++) {
                    int count = game.movableCount(from, index);
                    for (int to = TABLEAU; to < PILE_COUNT && count && !drag.active; to++)
                        if (game.canMove(from, count, to) && !game.st.piles[to].empty()) {
                            Vector2 p = TableView::cardPos(game.st, game.drawCount, to, int(game.st.piles[to].size()));
                            drag = {true, from, index, {p.x + 0.25f, p.y + 0.1f}, to};
                            dragCount = count;
                            dragFrozen = true;
                        }
                }
        }
    } else if (s == "won") {
        newGame(2024);
        for (auto& p : game.st.piles) p.clear();
        for (int suit = 0; suit < 4; suit++)
            for (int rank = 1; rank <= 13; rank++) game.st.piles[FOUNDATION + suit].push_back({int8_t(rank), int8_t(suit), true});
        game.st.score = 735;
        game.st.moves = 128;
        elapsed = 312;
        view.sync(game.st, game.drawCount, true);
        popup = Popup::Won;
    }
}

}  // namespace

GameInfo gameInfo() {
    return {"klondike", "Klondike", "Solitär · Kartentisch · eine oder drei Karten ziehen",
            [] { return std::unique_ptr<GameModule>(new KlondikeModule); }};
}

}  // namespace klondike
