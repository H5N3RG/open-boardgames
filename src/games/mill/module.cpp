#include "shell/i18n.hpp"
// Muehlemodul: Bildschirme, Spielablauf, HUD, Netzwerk- und KI-Anbindung.
#include "module.hpp"

#include <algorithm>
#include <cmath>
#include <random>
#include <sstream>

#include "ai.hpp"
#include "mill.hpp"
#include "protocol.hpp"
#include "raylib.h"
#include "settings.hpp"
#include "shell/audio.hpp"
#include "shell/gui.hpp"
#include "shell/hud.hpp"
#include "shell/lobby.hpp"
#include "shell/platform.hpp"
#include "shell/shell.hpp"
#include "view.hpp"

namespace mill {
namespace {

enum class Screen { Main, NewGame, Lobby, Help, Game };
enum class Popup { None, Pause, GameOver, DrawOffer, Chat };
enum class Mode { Local = 0, Computer = 1, Network = 2 };

// Widget-IDs (muessen unter SHELL_ID_BASE bleiben)
enum {
    B_PLAY = 1, B_NETWORK, B_SETTINGS, B_HELP, B_LEAVE, B_START, B_BACK,
    B_RESUME, B_UNDO, B_DRAW, B_RESIGN, B_FLIP, B_MAINMENU, B_REMATCH, B_VIEW, B_ACCEPT, B_DECLINE,
    C_MODE, C_COLOR, C_LEVEL, C_THEME, C_ANIM,
    T_FLYING, T_SHADOW, T_LEGAL, T_MOVELIST,
};

const float ANIM_DURATION[4] = {0.7f, 0.42f, 0.24f, 0.0f};
const char* SIDE_NAME[2] = {"Weiß", "Schwarz"};

class MillModule : public GameModule {
public:
    bool start(Shell& shell) override;
    void stop() override;
    void update(float dt) override;
    void draw() override;
    std::vector<std::string> settingsTabs() const override { return {i18n::tr("Mühle")}; }
    void buildSettingsTab(int tab, gui::Menu& m) override;
    void debugScene(const std::string& name) override;

private:
    Shell* shell = nullptr;
    MillSettings cfg;
    BoardView view;
    Screen screen = Screen::Main;
    Popup popup = Popup::None;

    // Menue-Hintergrund: Computer spielt gegen sich selbst
    Game demo;
    float demoTimer = 0;

    // laufende Partie
    bool inGame = false;
    Mode mode = Mode::Computer;
    int localSide = SIDE_WHITE;  // Farbe des Menschen (Computer/Netzwerk)
    int aiLevel = 2;
    Game game;
    AiJob aiJob;
    std::string names[2];
    int selected = -1;
    bool dragging = false;
    // Muehle geschlossen, Stein noch nicht gewaehlt: der Zug steht schon auf dem Brett
    bool pending = false;
    int pendFrom = -1, pendTo = -1;
    Marks marks;

    // Netzwerk: Verbindung und Lobby gehoeren der Shell, das Protokoll dem Spiel
    NetLobby lobby;
    bool rematchRequested = false, rematchOffered = false;
    std::string chatText;

    bool blocked() const { return shell->modal(); }  // Dialog der Anwendung liegt darueber
    std::string cfgDir() const { return shell->configDir("mill"); }

    void updateDemo(float dt);
    void startGame(Mode m, int humanSide, bool flying);
    void leaveGame();
    bool humanToMove() const;
    State shownState() const;
    void handleBoardInput();
    void select(int p);
    void choose(int from, int to);
    void doMove(const Move& m, bool fromRemote = false);
    void onGameOver();
    void undoMove();
    void resign();
    void refreshMarks();
    void faceSide(int side) { view.camera.seekYaw(side == SIDE_WHITE ? 0.0f : PI); }
    int bottomSide() const { return std::cos(view.camera.yaw) >= 0 ? SIDE_WHITE : SIDE_BLACK; }

    void handleNetLine(const std::string& line);
    void onNetLost();
    void toast(const std::string& s, Color c = gui::col::TEXT) { shell->toast(s, c); }

    void runMenus();
    void runPopups();
    void drawHud();
};

// ================================================================ Lebenszyklus

bool MillModule::start(Shell& sh) {
    shell = &sh;
    cfg.load(cfgDir());
    NetLobby::Hooks hooks;
    hooks.hostOptions = [this](gui::Menu& m) {
        m.choice(C_COLOR, i18n::tr("Deine Farbe"), {i18n::tr("Weiß (beginnt)"), i18n::tr("Schwarz"), i18n::tr("Zufall")}, &cfg.colorChoice)
            .toggle(T_FLYING, i18n::tr("Springen mit drei Steinen"), &cfg.flying);
    };
    hooks.hello = [this] { return std::string("HELLO ") + PROTOCOL_TAG + " " + shell->settings().playerName; };
    hooks.line = [this](const std::string& line) { handleNetLine(line); };
    hooks.lost = [this] { onNetLost(); };
    hooks.saveSettings = [this] { cfg.save(cfgDir()); };
    lobby.init(*shell, "mill", &cfg.lastHost, &cfg.port, hooks);
    std::string assetDir = shell->assetDir("mill");
    if (!view.init(assetDir)) {
        TraceLog(LOG_ERROR, "Assets nicht gefunden in %s", assetDir.c_str());
        shell->message(i18n::tr("Fehler"), i18n::tr("3D-Modelle nicht gefunden: ") + assetDir);
    }
    view.camera.autoOrbit = true;
    demo.reset();
    return true;
}

void MillModule::stop() {
    if (!shell) return;
    aiJob.cancel();
    lobby.close();
    cfg.save(cfgDir());
    view.shutdown();
}

// ================================================================ Update

void MillModule::update(float dt) {
    lobby.update(dt);
    if (!inGame) updateDemo(dt);

    if (inGame && mode == Mode::Computer && !game.over() && game.st.side != localSide) {
        if (!aiJob.running() && !view.animating()) {
            aiJob.start(game, LEVELS[aiLevel]);
        } else if (aiJob.ready()) {
            Move m = aiJob.take();
            if (!m.isNull()) doMove(m);
        }
    }

    bool active = screen == Screen::Game && popup == Popup::None && !blocked();
    view.update(dt, active);
    if (active) {
        if (IsKeyPressed(KEY_F)) faceSide(bottomSide() ^ 1);
        if (IsKeyPressed(KEY_C)) { view.resetCamera(); faceSide(bottomSide()); }
        if (IsKeyPressed(KEY_M)) cfg.showMoveList = !cfg.showMoveList;
        if (IsKeyPressed(KEY_U) || (IsKeyDown(KEY_LEFT_CONTROL) && IsKeyPressed(KEY_Z))) undoMove();
        if (mode == Mode::Network && inGame && (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_T))) {
            popup = Popup::Chat;
            chatText.clear();
            while (GetCharPressed()) {}
        }
    }
}

void MillModule::updateDemo(float dt) {
    demoTimer += dt;
    if (view.animating() || demoTimer < 1.3f) return;
    demoTimer = 0;
    if (demo.over() || demo.moves.size() > 90) {
        demo.reset();
        view.clearAnimations();
        return;
    }
    Move m = search(demo.st, demo.rules, 2, 30, 60);
    State before = demo.st;
    if (demo.play(m)) view.animate(before, m, 0.7f);
}

// ================================================================ Partie

void MillModule::startGame(Mode m, int humanSide, bool flying) {
    aiJob.cancel();
    mode = m;
    if (humanSide == 2) humanSide = std::random_device{}() & 1;
    localSide = m == Mode::Local ? SIDE_WHITE : humanSide;
    aiLevel = std::clamp(cfg.aiLevel, 0, LEVEL_COUNT - 1);
    Rules rules;
    rules.flying = flying;
    game.reset(rules);
    if (m == Mode::Local) {
        names[SIDE_WHITE] = i18n::tr(SIDE_NAME[SIDE_WHITE]);
        names[SIDE_BLACK] = i18n::tr(SIDE_NAME[SIDE_BLACK]);
    } else if (m == Mode::Computer) {
        names[localSide] = shell->settings().playerName;
        names[localSide ^ 1] = std::string("Computer (") + i18n::tr(LEVELS[aiLevel].name) + ")";
    }
    rematchRequested = rematchOffered = false;
    selected = -1;
    dragging = pending = false;
    marks = Marks{};
    view.clearAnimations();
    view.camera.autoOrbit = false;
    view.resetCamera();
    faceSide(localSide);
    inGame = true;
    screen = Screen::Game;
    popup = Popup::None;
    sfx::play(sfx::NOTIFY);
}

void MillModule::leaveGame() {
    aiJob.cancel();
    if (mode == Mode::Network) lobby.close();
    inGame = false;
    screen = Screen::Main;
    popup = Popup::None;
    view.clearAnimations();
    view.camera.autoOrbit = true;
    view.resetCamera();
}

bool MillModule::humanToMove() const {
    if (!inGame || game.over()) return false;
    return mode == Mode::Local || game.st.side == localSide;  // Computer/Netzwerk: nur die eigene Farbe
}

// Stellung, wie sie gezeigt wird: ein Zug, zu dem noch der Schlag fehlt, steht schon
State MillModule::shownState() const {
    State s = game.st;
    if (!pending) return s;
    if (pendFrom >= 0) {
        s.at[pendFrom] = EMPTY;
    } else {
        s.inHand[s.side]--;
        s.onBoard[s.side]++;
    }
    s.at[pendTo] = s.side;
    return s;
}

void MillModule::refreshMarks() {
    marks.selected = selected;
    marks.targets.clear();
    marks.removable.clear();
    marks.mill.clear();
    marks.lastFrom = marks.lastTo = -1;
    auto markMills = [&](const State& s, int p) {
        for (int k = 0; k < 2; k++) {
            const int8_t* m = MILLS[millsAt(p)[k]];
            if (s.at[m[0]] == s.at[p] && s.at[m[1]] == s.at[p] && s.at[m[2]] == s.at[p])
                marks.mill.insert(marks.mill.end(), m, m + 3);
        }
    };
    if (pending) {
        for (const Move& m : game.legal())
            if (m.from == pendFrom && m.to == pendTo && m.remove >= 0) marks.removable.push_back(m.remove);
        markMills(shownState(), pendTo);
        marks.lastFrom = pendFrom;
        marks.lastTo = pendTo;
        return;
    }
    if (!game.moves.empty()) {
        const Move& last = game.moves.back();
        marks.lastFrom = last.from;
        marks.lastTo = last.to;
        if (last.remove >= 0) markMills(game.st, last.to);
    }
    if (selected >= 0)
        for (const Move& m : game.legal())
            if (m.from == selected &&
                std::find(marks.targets.begin(), marks.targets.end(), m.to) == marks.targets.end())
                marks.targets.push_back(m.to);
}

void MillModule::select(int p) {
    selected = p;
    refreshMarks();
}

void MillModule::handleBoardInput() {
    marks.hover = -1;
    if (popup != Popup::None || blocked() || gui::mouseOverUi()) return;
    if (GetTouchPointCount() >= 2) return;  // Zwei-Finger-Geste = Kamera, kein Zug
    if (!humanToMove() || view.animating()) return;
    State shown = shownState();
    int p = view.pick(GetMousePosition(), shown);
    bool click = IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    auto contains = [](const std::vector<int>& v, int x) { return std::find(v.begin(), v.end(), x) != v.end(); };

    if (pending) {  // Stein des Gegners waehlen
        if (!contains(marks.removable, p)) return;
        marks.hover = p;
        if (click) doMove({int8_t(pendFrom), int8_t(pendTo), int8_t(p)});
        return;
    }
    if (game.st.placing()) {
        if (p < 0 || game.st.at[p] != EMPTY) return;
        marks.hover = p;
        if (click) choose(-1, p);
        return;
    }
    bool own = p >= 0 && game.st.at[p] == game.st.side;
    bool target = contains(marks.targets, p);
    if (own || target) marks.hover = p;
    if (click) {
        if (selected >= 0 && target) {
            choose(selected, p);
        } else if (own && p != selected) {
            select(p);
            dragging = true;
            sfx::play(sfx::FOCUS);
        } else if (p == selected && p >= 0) {
            dragging = true;
        } else {
            select(-1);
        }
    }
    if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT) && dragging) {
        dragging = false;
        if (selected >= 0 && p != selected && target) choose(selected, p);
    }
}

// Zug von from nach to: schliesst er eine Muehle, muss erst ein Stein gewaehlt werden
void MillModule::choose(int from, int to) {
    std::vector<Move> cands;
    for (const Move& m : game.legal())
        if (m.from == from && m.to == to) cands.push_back(m);
    if (cands.empty()) return;
    if (cands[0].remove < 0) return doMove(cands[0]);
    State before = game.st;
    pending = true;
    pendFrom = from;
    pendTo = to;
    selected = -1;
    dragging = false;
    view.animate(before, {int8_t(from), int8_t(to), -1}, ANIM_DURATION[std::clamp(cfg.animSpeed, 0, 3)]);
    sfx::play(sfx::CHECK);
    refreshMarks();
}

void MillModule::doMove(const Move& m, bool fromRemote) {
    State before = shownState();
    bool wasPending = pending;
    pending = false;
    if (!game.play(m)) {
        refreshMarks();
        return;
    }
    float dur = ANIM_DURATION[std::clamp(cfg.animSpeed, 0, 3)];
    if (wasPending) {
        // der Stein steht schon; nur noch den genommenen Stein ausblenden
        if (dur > 0) view.fadeOut(before.side ^ 1, m.remove);
    } else {
        view.animate(before, m, dur);
    }
    if (mode == Mode::Network && !fromRemote) lobby.send("MOVE " + toText(m));
    sfx::play(m.remove >= 0 ? sfx::CAPTURE : sfx::MOVE);
    selected = -1;
    dragging = false;
    refreshMarks();
    if (mode == Mode::Local && !game.over()) faceSide(game.st.side);
    if (game.over()) onGameOver();
}

void MillModule::onGameOver() {
    aiJob.cancel();
    selected = -1;
    pending = false;
    refreshMarks();
    popup = Popup::GameOver;
    sfx::play(sfx::GAME_END);
}

void MillModule::undoMove() {
    if (!inGame) return;
    if (pending) {  // nur den noch offenen Zug zuruecknehmen
        pending = false;
        view.clearAnimations();
        refreshMarks();
        return;
    }
    if (game.moves.empty() || mode == Mode::Network) return;
    aiJob.cancel();
    game.undo();
    if (mode == Mode::Computer)
        while (game.st.side != localSide && !game.moves.empty()) game.undo();
    view.clearAnimations();
    selected = -1;
    refreshMarks();
    if (mode == Mode::Local) faceSide(game.st.side);
    if (popup == Popup::GameOver) popup = Popup::None;
}

void MillModule::resign() {
    if (game.over()) return;
    int loser = mode == Mode::Local ? game.st.side : localSide;
    if (mode == Mode::Network) lobby.send("RESIGN");
    game.finish(loser == SIDE_WHITE ? Result::BlackWins : Result::WhiteWins, Reason::Resignation);
    onGameOver();
}

// ================================================================ Darstellung & Menues

void MillModule::draw() {
    if (inGame && screen == Screen::Game) handleBoardInput();
    MillSettings shownCfg = cfg;
    Marks m;
    if (inGame) {
        m = marks;
    } else {
        shownCfg.showLegal = false;
        if (!demo.moves.empty()) {
            m.lastFrom = demo.moves.back().from;
            m.lastTo = demo.moves.back().to;
        }
    }
    view.draw(inGame ? shownState() : demo.st, m, shownCfg);

    if (inGame) drawHud();
    if (blocked()) return;
    Popup before = popup;
    if (popup == Popup::None || popup == Popup::Chat) runMenus();
    // ein im selben Frame geoeffnetes Popup erst ab dem naechsten Frame bedienen
    if (popup == before) runPopups();
}

void MillModule::buildSettingsTab(int, gui::Menu& m) {
    std::vector<std::string> themes;
    for (int i = 0; i < THEME_COUNT; i++) themes.push_back(i18n::tr(THEMES[i].name));
    m.choice(C_THEME, i18n::tr("Brett"), themes, &cfg.theme)
        .toggle(T_SHADOW, i18n::tr("Schatten"), &cfg.shadows)
        .toggle(T_LEGAL, i18n::tr("Mögliche Züge zeigen"), &cfg.showLegal)
        .toggle(T_MOVELIST, i18n::tr("Zugliste"), &cfg.showMoveList)
        .choice(C_ANIM, i18n::tr("Animationen"), {i18n::tr("Langsam"), "Normal", i18n::tr("Schnell"), i18n::tr("Aus")}, &cfg.animSpeed);
}

void MillModule::runMenus() {
    using gui::Menu;
    switch (screen) {
        case Screen::Main: {
            Menu m("mill-main");
            m.title(i18n::tr("Mühle"))
                .space(10)
                .button(B_PLAY, i18n::tr("Spielen"))
                .button(B_NETWORK, i18n::tr("Netzwerkspiel"))
                .button(B_SETTINGS, i18n::tr("Einstellungen"))
                .button(B_HELP, i18n::tr("Regeln & Steuerung"))
                .button(B_LEAVE, i18n::tr("Zurück zur Sammlung"))
                .width(420);
            switch (m.run()) {
                case B_PLAY: screen = Screen::NewGame; break;
                case B_NETWORK:
                    lobby.openMenu();
                    screen = Screen::Lobby;
                    break;
                case B_SETTINGS: shell->openSettings(); break;
                case B_HELP: screen = Screen::Help; break;
                case B_LEAVE:
                case gui::BACK: shell->exitToCollection(); break;
            }
            break;
        }
        case Screen::NewGame: {
            std::vector<std::string> levels;
            for (int i = 0; i < LEVEL_COUNT; i++) levels.push_back(i18n::tr(LEVELS[i].name));
            Menu m("mill-newgame");
            m.title(i18n::tr("Neues Spiel"))
                .choice(C_MODE, i18n::tr("Spielmodus"), {i18n::tr("Zwei Spieler (lokal)"), i18n::tr("Gegen Computer")}, &cfg.mode);
            if (cfg.mode == 1) {
                m.choice(C_COLOR, i18n::tr("Deine Farbe"), {i18n::tr("Weiß (beginnt)"), i18n::tr("Schwarz"), i18n::tr("Zufall")}, &cfg.colorChoice)
                    .choice(C_LEVEL, i18n::tr("Spielstärke"), levels, &cfg.aiLevel);
            }
            m.toggle(T_FLYING, i18n::tr("Springen mit drei Steinen"), &cfg.flying)
                .space(8)
                .button(B_START, i18n::tr("Partie starten"))
                .button(B_BACK, i18n::tr("Zurück"))
                .width(600);
            int r = m.run();
            if (r == B_START) {
                cfg.save(cfgDir());
                startGame(cfg.mode == 0 ? Mode::Local : Mode::Computer, cfg.colorChoice, cfg.flying);
            } else if (r == B_BACK || r == gui::BACK) {
                screen = Screen::Main;
            }
            break;
        }
        case Screen::Help: {
            Menu m("mill-help");
            m.title(i18n::tr("Regeln & Steuerung"))
                .label(i18n::tr("Setzen: abwechselnd je neun Steine auf freie Punkte legen"), gui::col::TEXT, 20)
                .label(i18n::tr("Ziehen: einen Stein entlang einer Linie zum Nachbarpunkt schieben"), gui::col::TEXT, 20)
                .label(i18n::tr("Mühle: drei eigene Steine in einer Linie – ein gegnerischer Stein"), gui::col::TEXT, 20)
                .label(i18n::tr("wird genommen (aus einer Mühle nur, wenn es keinen anderen gibt)"), gui::col::TEXT, 20)
                .label(i18n::tr("Springen: mit nur noch drei Steinen auf jeden freien Punkt"), gui::col::TEXT, 20)
                .label(i18n::tr("Verloren hat, wer weniger als drei Steine hat oder nicht ziehen kann"), gui::col::TEXT, 20)
                .space(6);
            if (platform::touch()) {
                m.label(i18n::tr("Punkt oder Stein antippen, Stein auch ziehen"), gui::col::DIM, 18);
                hud::touchHelp(m);
            } else {
                m.label(i18n::tr("Linksklick: Punkt oder Stein wählen, Stein auch ziehen"), gui::col::DIM, 18)
                    .label(i18n::tr("Rechte Maustaste, Pfeiltasten, WASD: Kamera    Mausrad: Zoom"), gui::col::DIM, 18)
                    .label(i18n::tr("F: Brett drehen    C: Kamera zurück    M: Zugliste    U: Zug zurück"), gui::col::DIM, 18);
            }
            m.space(8)
                .button(B_BACK, i18n::tr("Zurück"))
                .width(760);
            int r = m.run();
            if (r == B_BACK || r == gui::BACK) screen = Screen::Main;
            break;
        }
        case Screen::Lobby:
            if (lobby.runScreens()) screen = Screen::Main;
            break;
        case Screen::Game:
            if (popup == Popup::None && IsKeyPressed(KEY_ESCAPE))
                popup = game.over() ? Popup::GameOver : Popup::Pause;
            break;
    }
}

void MillModule::runPopups() {
    using gui::Menu;
    switch (popup) {
        case Popup::None: break;
        case Popup::Pause: {
            bool net = mode == Mode::Network;
            Menu m("mill-pause");
            m.title(i18n::tr("Pause"))
                .button(B_RESUME, i18n::tr("Weiterspielen"))
                .button(B_UNDO, i18n::tr("Zug zurücknehmen"), pending || (!net && !game.moves.empty()))
                .button(B_DRAW, net ? i18n::tr("Unentschieden anbieten") : i18n::tr("Unentschieden vereinbaren"),
                        !game.over() && mode != Mode::Computer)
                .button(B_RESIGN, i18n::tr("Aufgeben"), !game.over())
                .button(B_FLIP, i18n::tr("Brett drehen"))
                .button(B_SETTINGS, i18n::tr("Einstellungen"))
                .button(B_MAINMENU, net ? i18n::tr("Spiel verlassen") : i18n::tr("Hauptmenü"))
                .width(460);
            switch (m.run()) {
                case B_RESUME:
                case gui::BACK: popup = Popup::None; break;
                case B_UNDO: popup = Popup::None; undoMove(); break;
                case B_DRAW:
                    popup = Popup::None;
                    if (net) {
                        lobby.send("DRAW_OFFER");
                        toast(i18n::tr("Unentschieden angeboten"), gui::col::DIM);
                    } else {
                        game.finish(Result::Draw, Reason::Agreement);
                        onGameOver();
                    }
                    break;
                case B_RESIGN: popup = Popup::None; resign(); break;
                case B_FLIP: popup = Popup::None; faceSide(bottomSide() ^ 1); break;
                case B_SETTINGS: shell->openSettings(); break;  // Pause bleibt darunter offen
                case B_MAINMENU: leaveGame(); break;
            }
            break;
        }
        case Popup::GameOver: {
            std::string sub = i18n::tr(resultText(game.result));
            Color subColor = gui::col::TEXT;
            if (mode != Mode::Local && game.result != Result::Draw) {
                bool won = (game.result == Result::WhiteWins) == (localSide == SIDE_WHITE);
                sub = won ? i18n::tr("Du hast gewonnen!") : i18n::tr("Du hast verloren.");
                subColor = won ? gui::col::GOOD : gui::col::WARN;
            }
            bool net = mode == Mode::Network;
            bool connected = lobby.connected();
            std::string rematch = !net ? i18n::tr("Neue Partie") : rematchOffered ? i18n::tr("Revanche annehmen")
                                : rematchRequested ? i18n::tr("Revanche angefragt…") : i18n::tr("Revanche anbieten");
            Menu m("mill-gameover");
            m.title(std::string(i18n::tr(reasonText(game.reason))) + "!")
                .label(sub, subColor, 30)
                .label(std::to_string((game.moves.size() + 1) / 2) + i18n::tr(" Züge"), gui::col::DIM, 18)
                .space(8)
                .button(B_REMATCH, rematch, !net || (connected && !rematchRequested))
                .button(B_VIEW, i18n::tr("Brett ansehen"))
                .button(B_MAINMENU, i18n::tr("Hauptmenü"))
                .width(520);
            switch (m.run()) {
                case B_REMATCH:
                    if (!net) {
                        startGame(mode, localSide, game.rules.flying);
                    } else {
                        lobby.send("REMATCH");
                        if (rematchOffered) startGame(Mode::Network, localSide ^ 1, game.rules.flying);  // Farbwechsel
                        else rematchRequested = true;
                    }
                    break;
                case B_VIEW:
                case gui::BACK: popup = Popup::None; break;
                case B_MAINMENU: leaveGame(); break;
            }
            break;
        }
        case Popup::DrawOffer: {
            Menu m("mill-drawoffer");
            m.title(i18n::tr("Unentschieden?"))
                .label(names[localSide ^ 1] + i18n::tr(" bietet Unentschieden an."))
                .space(8)
                .button(B_ACCEPT, i18n::tr("Annehmen"))
                .button(B_DECLINE, i18n::tr("Ablehnen"), true, true)
                .width(480);
            int r = m.run();
            if (r == B_ACCEPT) {
                lobby.send("DRAW_ACCEPT");
                game.finish(Result::Draw, Reason::Agreement);
                onGameOver();
            } else if (r == B_DECLINE || r == gui::BACK) {
                lobby.send("DRAW_DECLINE");
                popup = Popup::None;
            }
            break;
        }
        case Popup::Chat:
            switch (hud::chatInput(chatText)) {
                case hud::Chat::Sent: lobby.sendChat(chatText); [[fallthrough]];
                case hud::Chat::Cancelled: popup = Popup::None; break;
                case hud::Chat::Editing: break;
            }
            break;
    }
}

// ================================================================ Netzwerk

// Verbindung waehrend der Partie verloren; die Lobby hat es bereits gemeldet
void MillModule::onNetLost() {
    if (!game.over()) {
        game.finish(localSide == SIDE_WHITE ? Result::WhiteWins : Result::BlackWins, Reason::Abandoned);
        onGameOver();
    }
    rematchOffered = rematchRequested = false;
}

// Zeilen, die die Lobby nicht selbst behandelt (PING, CHAT, BYE, ERROR)
void MillModule::handleNetLine(const std::string& line) {
    std::istringstream in(line);
    std::string cmd;
    in >> cmd;
    auto rest = [&](size_t maxLen) {
        std::string r;
        std::getline(in, r);
        if (!r.empty() && r[0] == ' ') r.erase(0, 1);
        return r.substr(0, maxLen);
    };

    if (lobby.stage() == NetLobby::Stage::Hosting && cmd == "HELLO") {
        std::string tag;
        in >> tag;
        std::string name = rest(40);
        if (tag != PROTOCOL_TAG) {
            // anderes Spiel der Sammlung (Schach sendet nur eine Zahl) oder andere Version
            bool otherGame = tag.rfind("mill/", 0) != 0;
            lobby.send(otherGame ? "ERROR Hier wird Mühle gespielt" : "ERROR Inkompatible Version");
            lobby.fail(otherGame ? i18n::tr("Der Gegner wollte ein anderes Spiel spielen") : i18n::tr("Gegner nutzt eine inkompatible Version"));
            return;
        }
        int hostSide = cfg.colorChoice == 2 ? int(std::random_device{}() & 1) : cfg.colorChoice;
        lobby.send(std::string("WELCOME ") + PROTOCOL_TAG + " " + (hostSide == SIDE_WHITE ? "w" : "b") + " " +
                  (cfg.flying ? "1" : "0") + " " + shell->settings().playerName);
        startGame(Mode::Network, hostSide, cfg.flying);
        names[localSide] = shell->settings().playerName;
        names[localSide ^ 1] = name.empty() ? i18n::tr("Gast") : name;
        lobby.matchStarted(names[localSide ^ 1]);
        return;
    }
    if (lobby.stage() == NetLobby::Stage::Joining && cmd == "WELCOME") {
        std::string tag, hostColor;
        int flying = 1;
        in >> tag >> hostColor >> flying;
        std::string name = rest(40);
        if (tag != PROTOCOL_TAG) {
            lobby.fail(tag.rfind("mill/", 0) == 0 ? i18n::tr("Host nutzt eine inkompatible Version")
                                              : i18n::tr("Der Host spielt ein anderes Spiel"));
            return;
        }
        startGame(Mode::Network, hostColor == "b" ? SIDE_WHITE : SIDE_BLACK, flying != 0);
        names[localSide] = shell->settings().playerName;
        names[localSide ^ 1] = name.empty() ? "Host" : name;
        lobby.matchStarted(names[localSide ^ 1]);
        return;
    }
    if (!inGame || mode != Mode::Network) return;

    if (cmd == "MOVE") {
        std::string text;
        in >> text;
        if (game.over() || game.st.side == localSide) return;
        auto m = game.parse(text);
        if (!m) {
            lobby.send("ERROR Ungültiger Zug");
            lobby.fail(i18n::tr("Ungültiger Zug vom Gegner empfangen"));
            return;
        }
        doMove(*m, true);
    } else if (cmd == "RESIGN") {
        if (!game.over()) {
            game.finish(localSide == SIDE_WHITE ? Result::WhiteWins : Result::BlackWins, Reason::Resignation);
            onGameOver();
        }
    } else if (cmd == "DRAW_OFFER") {
        if (!game.over()) {
            popup = Popup::DrawOffer;
            sfx::play(sfx::NOTIFY);
        }
    } else if (cmd == "DRAW_ACCEPT") {
        if (!game.over()) {
            game.finish(Result::Draw, Reason::Agreement);
            onGameOver();
        }
    } else if (cmd == "DRAW_DECLINE") {
        toast(names[localSide ^ 1] + i18n::tr(" lehnt das Unentschieden ab"), gui::col::DIM);
    } else if (cmd == "REMATCH") {
        if (rematchRequested) {
            startGame(Mode::Network, localSide ^ 1, game.rules.flying);
        } else {
            rematchOffered = true;
            toast(names[localSide ^ 1] + i18n::tr(" möchte eine Revanche"), gui::col::FOCUS);
            sfx::play(sfx::NOTIFY);
        }
    }
}

void MillModule::drawHud() {
    const State st = shownState();
    int bottom = bottomSide();

    // Spielerkaesten: unten die zugewandte Farbe, oben die andere
    auto playerBox = [&](int side, hud::Slot slot) {
        hud::Player p;
        p.name = std::string(side == SIDE_WHITE ? "○ " : "● ") + names[side];
        p.active = !game.over() && game.st.side == side;
        p.detail = i18n::tr("Brett: ") + std::to_string(st.onBoard[side]);
        if (st.inHand[side] > 0) p.detail = i18n::tr("Hand: ") + std::to_string(st.inHand[side]) + "   ·   " + p.detail;
        int lost = STONES - st.onBoard[side] - st.inHand[side];
        if (lost > 0) p.detail += i18n::tr("   ·   verloren: ") + std::to_string(lost);
        p.detailSize = 18;
        hud::playerBox(slot, p);
    };
    playerBox(bottom ^ 1, hud::Slot::Top);
    playerBox(bottom, hud::Slot::Bottom);

    std::string status;
    Color sc = gui::col::TEXT;
    int s = game.st.side;
    bool fly = game.st.flying(game.rules);
    if (game.over()) {
        status = std::string(i18n::tr(resultText(game.result))) + " – " + i18n::tr(reasonText(game.reason));
        sc = gui::col::FOCUS;
    } else if (mode == Mode::Computer && s != localSide) {
        status = i18n::tr("Computer denkt nach") + std::string(1 + int(GetTime() * 3) % 3, '.');
    } else if (mode == Mode::Network && s != localSide) {
        status = names[localSide ^ 1] + i18n::tr(" ist am Zug");
    } else if (pending) {
        status = i18n::tr("Mühle! Nimm einen Stein");
        sc = gui::col::FOCUS;
    } else if (mode == Mode::Local) {
        status = std::string(i18n::tr(SIDE_NAME[s])) + (game.st.placing() ? i18n::tr(" setzt") : fly ? i18n::tr(" springt") : i18n::tr(" zieht"));
    } else {
        status = game.st.placing() ? i18n::tr("Du setzt") : fly ? i18n::tr("Du springst") : i18n::tr("Du ziehst");
    }
    hud::status(status, sc);

    if (cfg.showMoveList) hud::moveList(game.notation, 280);

    std::string hint = i18n::tr("Esc: Menü   ·   Rechte Maustaste: Kamera");
    if (mode == Mode::Network) hint += i18n::tr("   ·   Enter: Chat");
    hud::Action tap = hud::controls(hint, mode == Mode::Network);
    if (popup == Popup::None && !blocked()) {
        if (tap == hud::Action::Menu) {
            popup = game.over() ? Popup::GameOver : Popup::Pause;
        } else if (tap == hud::Action::Chat) {
            popup = Popup::Chat;
            chatText.clear();
        }
    }
}

void MillModule::debugScene(const std::string& s) {
    auto play = [&](std::initializer_list<const char*> texts) {
        for (const char* t : texts)
            if (auto m = game.parse(t)) doMove(*m);
        view.clearAnimations();
    };
    if (s == "newgame") screen = Screen::NewGame;
    else if (s == "help") screen = Screen::Help;
    else if (s == "network" || s == "host" || s == "join") {
        lobby.openMenu();
        screen = Screen::Lobby;
        if (s == "host") lobby.host();
        if (s == "join") lobby.join();
    }
    else if (s == "game" || s == "pause" || s == "mill" || s == "closeup") {
        startGame(Mode::Local, SIDE_WHITE, true);
        play({"d7", "d6", "a4", "b4", "g7", "a7", "d1", "f4", "g1", "g4", "c3", "e3"});
        if (s == "pause") popup = Popup::Pause;
        if (s == "mill") { choose(-1, pointByName("a1")); view.clearAnimations(); }
        if (s == "closeup") { view.camera.pitch = 0.42f; view.camera.dist = 9.0f; }
        view.camera.seekYaw(0, true);
    } else if (s == "moving") {
        startGame(Mode::Local, SIDE_WHITE, true);
        play({"a7", "d7", "g7", "g4", "g1", "d1", "a1", "a4", "b6", "d6", "f6", "f4", "f2", "d2", "b2", "b4", "c5", "e5"});
        select(pointByName("c5"));
        view.camera.seekYaw(0, true);
    }
}

}  // namespace

GameInfo gameInfo() {
    return {"mill", "Mühle", "3D-Brett · Computergegner · Netzwerkspiel",
            [] { return std::unique_ptr<GameModule>(new MillModule); }};
}

}  // namespace mill
