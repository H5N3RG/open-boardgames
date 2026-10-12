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
#include "shell/net.hpp"
#include "shell/shell.hpp"
#include "view.hpp"

namespace mill {
namespace {

enum class Screen { Main, NewGame, Network, Help, Hosting, Joining, Game };
enum class Popup { None, Pause, GameOver, DrawOffer, Chat };
enum class Mode { Local = 0, Computer = 1, Network = 2 };

// Widget-IDs (muessen unter SHELL_ID_BASE bleiben)
enum {
    B_PLAY = 1, B_NETWORK, B_SETTINGS, B_HELP, B_LEAVE, B_START, B_BACK, B_HOST, B_JOIN, B_CANCEL,
    B_RESUME, B_UNDO, B_DRAW, B_RESIGN, B_FLIP, B_MAINMENU, B_REMATCH, B_VIEW, B_ACCEPT, B_DECLINE,
    C_MODE, C_COLOR, C_LEVEL, C_THEME, C_ANIM,
    T_FLYING, T_SHADOW, T_LEGAL, T_COORDS, T_MOVELIST,
    F_NAME, F_PORT, F_HOST,
};

const float ANIM_DURATION[4] = {0.7f, 0.42f, 0.24f, 0.0f};
const char* SIDE_NAME[2] = {"Weiß", "Schwarz"};

class MillModule : public GameModule {
public:
    bool start(Shell& shell) override;
    void stop() override;
    void update(float dt) override;
    void draw() override;
    std::vector<std::string> settingsTabs() const override { return {"Mühle"}; }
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

    // Netzwerk
    net::Connection conn;
    std::string portStr;
    std::vector<std::string> localAddrs;
    bool helloSent = false;
    double netTimer = 0, lastPing = 0;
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

    void hostGame();
    void joinGame();
    void pollNetwork(float dt);
    void handleNetLine(const std::string& line);
    void netLost(const std::string& why);
    void toast(const std::string& s, Color c = gui::col::TEXT) { shell->toast(s, c); }

    void runMenus();
    void runPopups();
    void drawHud();
};

// ================================================================ Lebenszyklus

bool MillModule::start(Shell& sh) {
    shell = &sh;
    cfg.load(cfgDir());
    portStr = std::to_string(cfg.port);
    std::string assetDir = shell->assetDir("mill");
    if (!view.init(assetDir)) {
        TraceLog(LOG_ERROR, "Assets nicht gefunden in %s", assetDir.c_str());
        shell->message("Fehler", "3D-Modelle nicht gefunden: " + assetDir);
    }
    view.camera.autoOrbit = true;
    demo.reset();
    return true;
}

void MillModule::stop() {
    if (!shell) return;
    aiJob.cancel();
    conn.close();
    cfg.save(cfgDir());
    view.shutdown();
}

// ================================================================ Update

void MillModule::update(float dt) {
    pollNetwork(dt);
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
        names[SIDE_WHITE] = SIDE_NAME[SIDE_WHITE];
        names[SIDE_BLACK] = SIDE_NAME[SIDE_BLACK];
    } else if (m == Mode::Computer) {
        names[localSide] = shell->settings().playerName;
        names[localSide ^ 1] = std::string("Computer (") + LEVELS[aiLevel].name + ")";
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
    if (mode == Mode::Network) conn.close();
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
    if (mode == Mode::Network && !fromRemote) conn.send("MOVE " + toText(m));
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
    if (mode == Mode::Network) conn.send("RESIGN");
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
    for (int i = 0; i < THEME_COUNT; i++) themes.push_back(THEMES[i].name);
    m.choice(C_THEME, "Brett", themes, &cfg.theme)
        .toggle(T_SHADOW, "Schatten", &cfg.shadows)
        .toggle(T_LEGAL, "Mögliche Züge zeigen", &cfg.showLegal)
        .toggle(T_COORDS, "Koordinaten", &cfg.showCoords)
        .toggle(T_MOVELIST, "Zugliste", &cfg.showMoveList)
        .choice(C_ANIM, "Animationen", {"Langsam", "Normal", "Schnell", "Aus"}, &cfg.animSpeed);
}

void MillModule::runMenus() {
    using gui::Menu;
    switch (screen) {
        case Screen::Main: {
            Menu m("mill-main");
            m.title("Mühle")
                .space(10)
                .button(B_PLAY, "Spielen")
                .button(B_NETWORK, "Netzwerkspiel")
                .button(B_SETTINGS, "Einstellungen")
                .button(B_HELP, "Regeln & Steuerung")
                .button(B_LEAVE, "Zurück zur Sammlung")
                .width(420);
            switch (m.run()) {
                case B_PLAY: screen = Screen::NewGame; break;
                case B_NETWORK: screen = Screen::Network; break;
                case B_SETTINGS: shell->openSettings(); break;
                case B_HELP: screen = Screen::Help; break;
                case B_LEAVE:
                case gui::BACK: shell->exitToCollection(); break;
            }
            break;
        }
        case Screen::NewGame: {
            std::vector<std::string> levels;
            for (int i = 0; i < LEVEL_COUNT; i++) levels.push_back(LEVELS[i].name);
            Menu m("mill-newgame");
            m.title("Neues Spiel")
                .choice(C_MODE, "Spielmodus", {"Zwei Spieler (lokal)", "Gegen Computer"}, &cfg.mode);
            if (cfg.mode == 1) {
                m.choice(C_COLOR, "Deine Farbe", {"Weiß (beginnt)", "Schwarz", "Zufall"}, &cfg.colorChoice)
                    .choice(C_LEVEL, "Spielstärke", levels, &cfg.aiLevel);
            }
            m.toggle(T_FLYING, "Springen mit drei Steinen", &cfg.flying)
                .space(8)
                .button(B_START, "Partie starten")
                .button(B_BACK, "Zurück")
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
            m.title("Regeln & Steuerung")
                .label("Setzen: abwechselnd je neun Steine auf freie Punkte legen", gui::col::TEXT, 20)
                .label("Ziehen: einen Stein entlang einer Linie zum Nachbarpunkt schieben", gui::col::TEXT, 20)
                .label("Mühle: drei eigene Steine in einer Linie – ein gegnerischer Stein", gui::col::TEXT, 20)
                .label("wird genommen (aus einer Mühle nur, wenn es keinen anderen gibt)", gui::col::TEXT, 20)
                .label("Springen: mit nur noch drei Steinen auf jeden freien Punkt", gui::col::TEXT, 20)
                .label("Verloren hat, wer weniger als drei Steine hat oder nicht ziehen kann", gui::col::TEXT, 20)
                .space(6)
                .label("Linksklick: Punkt oder Stein wählen, Stein auch ziehen", gui::col::DIM, 18)
                .label("Rechte Maustaste, Pfeiltasten, WASD: Kamera    Mausrad: Zoom", gui::col::DIM, 18)
                .label("F: Brett drehen    C: Kamera zurück    M: Zugliste    U: Zug zurück", gui::col::DIM, 18)
                .space(8)
                .button(B_BACK, "Zurück")
                .width(760);
            int r = m.run();
            if (r == B_BACK || r == gui::BACK) screen = Screen::Main;
            break;
        }
        case Screen::Network: {
            Menu m("mill-network");
            m.title("Netzwerkspiel")
                .textField(F_NAME, "Dein Name", &shell->settings().playerName, 20)
                .textField(F_PORT, "Port", &portStr, 5, true)
                .space(6)
                .label("Spiel eröffnen", gui::col::FOCUS, 22)
                .choice(C_COLOR, "Deine Farbe", {"Weiß (beginnt)", "Schwarz", "Zufall"}, &cfg.colorChoice)
                .toggle(T_FLYING, "Springen mit drei Steinen", &cfg.flying)
                .button(B_HOST, "Als Host warten")
                .space(6)
                .label("Einem Spiel beitreten", gui::col::FOCUS, 22)
                .textField(F_HOST, "Adresse des Hosts", &cfg.lastHost, 40)
                .button(B_JOIN, "Verbinden")
                .space(6)
                .button(B_BACK, "Zurück")
                .width(600);
            int r = m.run();
            if (r == B_HOST) hostGame();
            else if (r == B_JOIN) joinGame();
            else if (r == B_BACK || r == gui::BACK) {
                cfg.save(cfgDir());
                shell->settings().save();
                screen = Screen::Main;
            }
            break;
        }
        case Screen::Hosting: {
            std::string dots(1 + int(GetTime() * 2) % 3, '.');
            std::string addrs;
            for (auto& a : localAddrs) addrs += (addrs.empty() ? "" : ",  ") + a;
            if (addrs.empty()) addrs = "keine Netzwerkadresse gefunden";
            Menu m("mill-hosting");
            m.title("Warte auf Gegner" + dots)
                .label("Port " + std::to_string(cfg.port))
                .label("Deine Adresse(n): " + addrs, gui::col::DIM, 20)
                .label("Der Port muss in der Firewall freigegeben sein.", gui::col::DIM, 16)
                .space(8)
                .button(B_CANCEL, "Abbrechen")
                .width(560);
            int r = m.run();
            if (r == B_CANCEL || r == gui::BACK) { conn.close(); screen = Screen::Network; }
            break;
        }
        case Screen::Joining: {
            std::string dots(1 + int(GetTime() * 2) % 3, '.');
            Menu m("mill-joining");
            m.title("Verbinde" + dots)
                .label(cfg.lastHost + ":" + std::to_string(cfg.port))
                .space(8)
                .button(B_CANCEL, "Abbrechen")
                .width(480);
            int r = m.run();
            if (r == B_CANCEL || r == gui::BACK) { conn.close(); screen = Screen::Network; }
            break;
        }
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
            m.title("Pause")
                .button(B_RESUME, "Weiterspielen")
                .button(B_UNDO, "Zug zurücknehmen", pending || (!net && !game.moves.empty()))
                .button(B_DRAW, net ? "Unentschieden anbieten" : "Unentschieden vereinbaren",
                        !game.over() && mode != Mode::Computer)
                .button(B_RESIGN, "Aufgeben", !game.over())
                .button(B_FLIP, "Brett drehen")
                .button(B_SETTINGS, "Einstellungen")
                .button(B_MAINMENU, net ? "Spiel verlassen" : "Hauptmenü")
                .width(460);
            switch (m.run()) {
                case B_RESUME:
                case gui::BACK: popup = Popup::None; break;
                case B_UNDO: popup = Popup::None; undoMove(); break;
                case B_DRAW:
                    popup = Popup::None;
                    if (net) {
                        conn.send("DRAW_OFFER");
                        toast("Unentschieden angeboten", gui::col::DIM);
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
            std::string sub = resultText(game.result);
            Color subColor = gui::col::TEXT;
            if (mode != Mode::Local && game.result != Result::Draw) {
                bool won = (game.result == Result::WhiteWins) == (localSide == SIDE_WHITE);
                sub = won ? "Du hast gewonnen!" : "Du hast verloren.";
                subColor = won ? gui::col::GOOD : gui::col::WARN;
            }
            bool net = mode == Mode::Network;
            bool connected = conn.state() == net::Connection::State::Connected;
            std::string rematch = !net ? "Neue Partie" : rematchOffered ? "Revanche annehmen"
                                : rematchRequested ? "Revanche angefragt…" : "Revanche anbieten";
            Menu m("mill-gameover");
            m.title(std::string(reasonText(game.reason)) + "!")
                .label(sub, subColor, 30)
                .label(std::to_string((game.moves.size() + 1) / 2) + " Züge", gui::col::DIM, 18)
                .space(8)
                .button(B_REMATCH, rematch, !net || (connected && !rematchRequested))
                .button(B_VIEW, "Brett ansehen")
                .button(B_MAINMENU, "Hauptmenü")
                .width(520);
            switch (m.run()) {
                case B_REMATCH:
                    if (!net) {
                        startGame(mode, localSide, game.rules.flying);
                    } else {
                        conn.send("REMATCH");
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
            m.title("Unentschieden?")
                .label(names[localSide ^ 1] + " bietet Unentschieden an.")
                .space(8)
                .button(B_ACCEPT, "Annehmen")
                .button(B_DECLINE, "Ablehnen", true, true)
                .width(480);
            int r = m.run();
            if (r == B_ACCEPT) {
                conn.send("DRAW_ACCEPT");
                game.finish(Result::Draw, Reason::Agreement);
                onGameOver();
            } else if (r == B_DECLINE || r == gui::BACK) {
                conn.send("DRAW_DECLINE");
                popup = Popup::None;
            }
            break;
        }
        case Popup::Chat: {
            const float U = gui::u();
            int ch;
            while ((ch = GetCharPressed()) > 0)
                if (chatText.size() < 120 && ch >= 32) {
                    int len;
                    const char* utf8 = CodepointToUTF8(ch, &len);
                    chatText.append(utf8, len);
                }
            if ((IsKeyPressed(KEY_BACKSPACE) || IsKeyPressedRepeat(KEY_BACKSPACE)) && !chatText.empty()) {
                size_t p = chatText.size() - 1;
                while (p > 0 && (chatText[p] & 0xC0) == 0x80) p--;
                chatText.erase(p);
            }
            float w = std::min(GetScreenWidth() - 40 * U, 760 * U), h = 56 * U;
            Rectangle r = {(GetScreenWidth() - w) / 2, GetScreenHeight() - h - 60 * U, w, h};
            gui::box(r, 1, true);
            std::string line = "Nachricht: " + chatText + (std::fmod(GetTime(), 1.0) < 0.6 ? "_" : " ");
            gui::text(line, r.x + 18 * U, r.y + (h - gui::measure("Ag", 22).y) / 2, 22, gui::col::TEXT);
            if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER)) {
                if (!chatText.empty()) {
                    conn.send("CHAT " + chatText);
                    toast(shell->settings().playerName + ": " + chatText, {200, 230, 255, 255});
                }
                popup = Popup::None;
            } else if (IsKeyPressed(KEY_ESCAPE)) {
                popup = Popup::None;
            }
            break;
        }
    }
}

// ================================================================ Netzwerk

void MillModule::hostGame() {
    cfg.port = std::clamp(std::atoi(portStr.c_str()), 1, 65535);
    portStr = std::to_string(cfg.port);
    cfg.save(cfgDir());
    if (!conn.host(cfg.port)) {
        shell->message("Fehler", conn.error());
        return;
    }
    localAddrs = net::Connection::localAddresses();
    helloSent = false;
    netTimer = 0;
    screen = Screen::Hosting;
}

void MillModule::joinGame() {
    cfg.port = std::clamp(std::atoi(portStr.c_str()), 1, 65535);
    portStr = std::to_string(cfg.port);
    cfg.save(cfgDir());
    if (!conn.connect(cfg.lastHost, cfg.port)) {
        shell->message("Verbindung fehlgeschlagen", conn.error());
        return;
    }
    helloSent = false;
    netTimer = 0;
    screen = Screen::Joining;
}

void MillModule::netLost(const std::string& why) {
    conn.close();
    if (inGame && mode == Mode::Network) {
        if (!game.over()) {
            game.finish(localSide == SIDE_WHITE ? Result::WhiteWins : Result::BlackWins, Reason::Abandoned);
            onGameOver();
        }
        toast(why, gui::col::WARN);
        rematchOffered = rematchRequested = false;
    } else {
        screen = Screen::Network;
        shell->message("Netzwerk", why);
    }
}

void MillModule::pollNetwork(float dt) {
    using State = net::Connection::State;
    if (conn.state() == State::Idle) return;
    conn.poll();
    State st = conn.state();
    netTimer += dt;

    if (st == State::Failed || st == State::Closed) {
        std::string line;
        while (conn.nextLine(line)) handleNetLine(line);  // letzte Nachrichten (z.B. BYE) verarbeiten
        if (conn.state() != State::Idle) netLost(conn.error().empty() ? "Verbindung beendet" : conn.error());
        return;
    }
    if (screen == Screen::Joining) {
        if (st == State::Connected && !helloSent) {
            conn.send(std::string("HELLO ") + PROTOCOL_TAG + " " + shell->settings().playerName);
            helloSent = true;
        }
        if (netTimer > 12) {
            netLost("Zeitüberschreitung beim Verbinden");
            return;
        }
    }
    if (st != State::Connected) return;

    std::string line;
    while (conn.nextLine(line)) handleNetLine(line);

    if (inGame && mode == Mode::Network && conn.state() == State::Connected) {
        if (GetTime() - lastPing > 2.0) {
            conn.send("PING");
            lastPing = GetTime();
        }
        if (conn.secondsSinceReceive() > 15) netLost("Gegner antwortet nicht mehr");
    }
}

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

    if (screen == Screen::Hosting && cmd == "HELLO") {
        std::string tag;
        in >> tag;
        std::string name = rest(40);
        if (tag != PROTOCOL_TAG) {
            // anderes Spiel der Sammlung (Schach sendet nur eine Zahl) oder andere Version
            bool otherGame = tag.rfind("mill/", 0) != 0;
            conn.send(otherGame ? "ERROR Hier wird Mühle gespielt" : "ERROR Inkompatible Version");
            netLost(otherGame ? "Der Gegner wollte ein anderes Spiel spielen" : "Gegner nutzt eine inkompatible Version");
            return;
        }
        int hostSide = cfg.colorChoice == 2 ? int(std::random_device{}() & 1) : cfg.colorChoice;
        conn.send(std::string("WELCOME ") + PROTOCOL_TAG + " " + (hostSide == SIDE_WHITE ? "w" : "b") + " " +
                  (cfg.flying ? "1" : "0") + " " + shell->settings().playerName);
        startGame(Mode::Network, hostSide, cfg.flying);
        names[localSide] = shell->settings().playerName;
        names[localSide ^ 1] = name.empty() ? "Gast" : name;
        return;
    }
    if (screen == Screen::Joining && cmd == "WELCOME") {
        std::string tag, hostColor;
        int flying = 1;
        in >> tag >> hostColor >> flying;
        std::string name = rest(40);
        if (tag != PROTOCOL_TAG) {
            netLost(tag.rfind("mill/", 0) == 0 ? "Host nutzt eine inkompatible Version"
                                              : "Der Host spielt ein anderes Spiel");
            return;
        }
        startGame(Mode::Network, hostColor == "b" ? SIDE_WHITE : SIDE_BLACK, flying != 0);
        names[localSide] = shell->settings().playerName;
        names[localSide ^ 1] = name.empty() ? "Host" : name;
        return;
    }
    if (cmd == "ERROR") {
        netLost("Gegenseite: " + rest(80));
        return;
    }
    if (!inGame || mode != Mode::Network) return;

    if (cmd == "MOVE") {
        std::string text;
        in >> text;
        if (game.over() || game.st.side == localSide) return;
        auto m = game.parse(text);
        if (!m) {
            conn.send("ERROR Ungültiger Zug");
            netLost("Ungültiger Zug vom Gegner empfangen");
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
        toast(names[localSide ^ 1] + " lehnt das Unentschieden ab", gui::col::DIM);
    } else if (cmd == "REMATCH") {
        if (rematchRequested) {
            startGame(Mode::Network, localSide ^ 1, game.rules.flying);
        } else {
            rematchOffered = true;
            toast(names[localSide ^ 1] + " möchte eine Revanche", gui::col::FOCUS);
            sfx::play(sfx::NOTIFY);
        }
    } else if (cmd == "CHAT") {
        toast(names[localSide ^ 1] + ": " + rest(120), {170, 210, 255, 255});
        sfx::play(sfx::NOTIFY);
    } else if (cmd == "BYE") {
        netLost(names[localSide ^ 1] + " hat das Spiel verlassen");
    }
}

void MillModule::drawHud() {
    const float U = gui::u();
    const int W = GetScreenWidth(), H = GetScreenHeight();
    const State st = shownState();
    int bottom = bottomSide();

    // Spielerkaesten: unten die zugewandte Farbe, oben die andere
    auto playerBox = [&](int side, float y) {
        float w = 330 * U, h = 74 * U, x = 18 * U;
        bool active = !game.over() && game.st.side == side;
        gui::box({x, y, w, h}, 1, active);
        std::string name = std::string(side == SIDE_WHITE ? "○ " : "● ") + names[side];
        gui::text(name, x + 16 * U, y + 9 * U, 22, active ? gui::col::FOCUS : gui::col::TEXT);
        std::string info = "Brett: " + std::to_string(st.onBoard[side]);
        if (st.inHand[side] > 0) info = "Hand: " + std::to_string(st.inHand[side]) + "   ·   " + info;
        int lost = STONES - st.onBoard[side] - st.inHand[side];
        if (lost > 0) info += "   ·   verloren: " + std::to_string(lost);
        gui::text(info, x + 16 * U, y + 42 * U, 18, gui::col::DIM);
    };
    playerBox(bottom ^ 1, 18 * U);
    playerBox(bottom, H - 92 * U);

    // Status in der Mitte oben
    std::string status;
    Color sc = gui::col::TEXT;
    int s = game.st.side;
    if (game.over()) {
        status = std::string(resultText(game.result)) + " – " + reasonText(game.reason);
        sc = gui::col::FOCUS;
    } else if (mode == Mode::Computer && s != localSide) {
        status = "Computer denkt nach" + std::string(1 + int(GetTime() * 3) % 3, '.');
    } else if (mode == Mode::Network && s != localSide) {
        status = names[localSide ^ 1] + " ist am Zug";
    } else if (pending) {
        status = "Mühle! Nimm einen Stein";
        sc = gui::col::FOCUS;
    } else {
        const char* what = game.st.placing() ? "setzt" : game.st.flying(game.rules) ? "springt" : "zieht";
        status = mode == Mode::Local ? std::string(SIDE_NAME[s]) + " " + what
                                     : std::string("Du ") + (game.st.placing() ? "setzt" : game.st.flying(game.rules) ? "springst" : "ziehst");
    }
    Vector2 sm = gui::measure(status, 24);
    Rectangle sr = {(W - sm.x) / 2 - 22 * U, 18 * U, sm.x + 44 * U, sm.y + 18 * U};
    gui::box(sr);
    gui::text(status, sr.x + 22 * U, sr.y + 9 * U, 24, sc);

    // Zugliste rechts
    if (cfg.showMoveList) {
        float w = 280 * U, x = W - w - 18 * U, y = 18 * U;
        int rowsMax = std::max(4, int((H - 160 * U) / (26 * U)) - 2);
        int total = int(game.notation.size() + 1) / 2;
        int first = std::max(0, total - rowsMax);
        int shown = total - first;
        float h = (52 + std::max(1, shown) * 26) * U;
        gui::box({x, y, w, h});
        gui::text("Züge", x + 16 * U, y + 10 * U, 22, gui::col::FOCUS);
        for (int i = 0; i < shown; i++) {
            int n = first + i;
            float ry = y + (44 + i * 26) * U;
            gui::text(std::to_string(n + 1) + ".", x + 16 * U, ry, 18, gui::col::DIM);
            gui::text(game.notation[n * 2], x + 58 * U, ry, 18, gui::col::TEXT);
            if (size_t(n * 2 + 1) < game.notation.size())
                gui::text(game.notation[n * 2 + 1], x + 166 * U, ry, 18, gui::col::TEXT);
        }
        if (total == 0) gui::text("–", x + 16 * U, y + 44 * U, 18, gui::col::DIM);
    }

    std::string hint = "Esc: Menü   ·   Rechte Maustaste: Kamera";
    if (mode == Mode::Network) hint += "   ·   Enter: Chat";
    Vector2 hm = gui::measure(hint, 16);
    gui::text(hint, W - hm.x - 20 * U, H - hm.y - 16 * U, 16, {200, 200, 210, 170});
}

void MillModule::debugScene(const std::string& s) {
    auto play = [&](std::initializer_list<const char*> texts) {
        for (const char* t : texts)
            if (auto m = game.parse(t)) doMove(*m);
        view.clearAnimations();
    };
    if (s == "newgame") screen = Screen::NewGame;
    else if (s == "help") screen = Screen::Help;
    else if (s == "network") screen = Screen::Network;
    else if (s == "host") hostGame();
    else if (s == "join") joinGame();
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
