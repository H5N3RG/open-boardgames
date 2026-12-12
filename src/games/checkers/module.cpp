#include "shell/i18n.hpp"
// Damemodul: Bildschirme, Spielablauf, HUD, Netzwerk- und KI-Anbindung.
#include "module.hpp"

#include <algorithm>
#include <cmath>
#include <random>
#include <sstream>

#include "ai.hpp"
#include "checkers.hpp"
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

namespace checkers {
namespace {

enum class Screen { Main, NewGame, Lobby, Help, Game };
enum class Popup { None, Pause, GameOver, DrawOffer, Chat };
enum class Mode { Local = 0, Computer = 1, Network = 2 };

// Widget-IDs (muessen unter SHELL_ID_BASE bleiben)
enum {
    B_PLAY = 1, B_NETWORK, B_SETTINGS, B_HELP, B_LEAVE, B_START, B_BACK,
    B_RESUME, B_UNDO, B_DRAW, B_RESIGN, B_FLIP, B_MAINMENU, B_REMATCH, B_VIEW, B_ACCEPT, B_DECLINE,
    C_MODE, C_COLOR, C_LEVEL, C_THEME, C_ANIM,
    T_SHADOW, T_ROTATE, T_LEGAL, T_MOVELIST,
};

const float ANIM_DURATION[4] = {0.6f, 0.36f, 0.2f, 0.0f};
const char* SIDE_NAME[2] = {"Weiß", "Schwarz"};

class CheckersModule : public GameModule {
public:
    bool start(Shell& shell) override;
    void stop() override;
    void update(float dt) override;
    void draw() override;
    std::vector<std::string> settingsTabs() const override { return {i18n::english ? "Checkers" : "Dame"}; }
    void buildSettingsTab(int tab, gui::Menu& m) override;
    void debugScene(const std::string& name) override;

private:
    Shell* shell = nullptr;
    CheckersSettings cfg;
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
    // Auswahl: Startfeld und die bisher gewaehlten Landefelder einer Schlagfolge
    std::vector<int> selPath;
    bool dragging = false;
    Marks marks;

    // Netzwerk: Verbindung und Lobby gehoeren der Shell, das Protokoll dem Spiel
    NetLobby lobby;
    bool rematchRequested = false, rematchOffered = false;
    std::string chatText;

    bool blocked() const { return shell->modal(); }  // Dialog der Anwendung liegt darueber
    std::string cfgDir() const { return shell->configDir("checkers"); }
    void toast(const std::string& s, Color c = gui::col::TEXT) { shell->toast(s, c); }

    void updateDemo(float dt);
    void startGame(Mode m, int humanSide);
    void leaveGame();
    bool humanToMove() const;
    std::vector<Move> candidates() const;
    State shownState() const;
    void handleBoardInput();
    void pickTarget(int sq);
    void doMove(const Move& m, bool fromRemote = false);
    void onGameOver();
    void undoMove();
    void resign();
    void refreshMarks();
    void faceSide(int side) { view.camera.seekYaw(side == SIDE_WHITE ? 0.0f : PI); }
    int bottomSide() const { return std::cos(view.camera.yaw) >= 0 ? SIDE_WHITE : SIDE_BLACK; }

    void handleNetLine(const std::string& line);
    void onNetLost();

    void runMenus();
    void runPopups();
    void drawHud();
};

// ================================================================ Lebenszyklus

bool CheckersModule::start(Shell& sh) {
    shell = &sh;
    cfg.load(cfgDir());
    NetLobby::Hooks hooks;
    hooks.hostOptions = [this](gui::Menu& m) {
        m.choice(C_COLOR, i18n::tr("Deine Farbe"), {i18n::tr("Weiß (beginnt)"), i18n::tr("Schwarz"), i18n::tr("Zufall")}, &cfg.colorChoice);
    };
    hooks.hello = [this] { return std::string("HELLO ") + PROTOCOL_TAG + " " + shell->settings().playerName; };
    hooks.line = [this](const std::string& line) { handleNetLine(line); };
    hooks.lost = [this] { onNetLost(); };
    hooks.saveSettings = [this] { cfg.save(cfgDir()); };
    lobby.init(*shell, "checkers", &cfg.lastHost, &cfg.port, hooks);

    std::string assetDir = shell->assetDir("checkers");
    if (!view.init(assetDir)) {
        TraceLog(LOG_ERROR, "Assets nicht gefunden in %s", assetDir.c_str());
        shell->message(i18n::tr("Fehler"), i18n::tr("3D-Modelle nicht gefunden: ") + assetDir);
    }
    view.camera.autoOrbit = true;
    demo.reset();
    return true;
}

void CheckersModule::stop() {
    if (!shell) return;
    aiJob.cancel();
    lobby.close();
    cfg.save(cfgDir());
    view.shutdown();
}

// ================================================================ Update

void CheckersModule::update(float dt) {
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

void CheckersModule::updateDemo(float dt) {
    demoTimer += dt;
    if (view.animating() || demoTimer < 1.3f) return;
    demoTimer = 0;
    if (demo.over() || demo.moves.size() > 120) {
        demo.reset();
        view.clearAnimations();
        return;
    }
    Move m = search(demo.st, 3, 30, 50);
    State before = demo.st;
    if (demo.play(m)) view.animate(before, demo.moves.back(), 0.6f);
}

// ================================================================ Partie

void CheckersModule::startGame(Mode m, int humanSide) {
    aiJob.cancel();
    mode = m;
    if (humanSide == 2) humanSide = std::random_device{}() & 1;
    localSide = m == Mode::Local ? SIDE_WHITE : humanSide;
    aiLevel = std::clamp(cfg.aiLevel, 0, LEVEL_COUNT - 1);
    game.reset();
    if (m == Mode::Local) {
        names[SIDE_WHITE] = i18n::tr(SIDE_NAME[SIDE_WHITE]);
        names[SIDE_BLACK] = i18n::tr(SIDE_NAME[SIDE_BLACK]);
    } else if (m == Mode::Computer) {
        names[localSide] = shell->settings().playerName;
        names[localSide ^ 1] = std::string("Computer (") + i18n::tr(LEVELS[aiLevel].name) + ")";
    }
    rematchRequested = rematchOffered = false;
    selPath.clear();
    dragging = false;
    view.clearAnimations();
    view.camera.autoOrbit = false;
    view.resetCamera();
    faceSide(localSide);
    inGame = true;
    screen = Screen::Game;
    popup = Popup::None;
    refreshMarks();
    sfx::play(sfx::NOTIFY);
}

void CheckersModule::leaveGame() {
    aiJob.cancel();
    if (mode == Mode::Network) lobby.close();
    inGame = false;
    screen = Screen::Main;
    popup = Popup::None;
    view.clearAnimations();
    view.camera.autoOrbit = true;
    view.resetCamera();
}

bool CheckersModule::humanToMove() const {
    if (!inGame || game.over()) return false;
    return mode == Mode::Local || game.st.side == localSide;  // Computer/Netzwerk: nur die eigene Farbe
}

// Legale Zuege, die mit der bisherigen Auswahl beginnen
std::vector<Move> CheckersModule::candidates() const {
    std::vector<Move> out;
    for (const Move& m : game.legal()) {
        if (m.n < int(selPath.size())) continue;
        bool match = true;
        for (size_t i = 0; i < selPath.size(); i++) match &= m.path[i] == selPath[i];
        if (match) out.push_back(m);
    }
    return out;
}

// Stellung, wie sie gezeigt wird: in einer begonnenen Schlagfolge steht der Stein
// schon auf dem letzten gewaehlten Feld, die geschlagenen Steine stehen noch.
State CheckersModule::shownState() const {
    State s = game.st;
    if (selPath.size() > 1) {
        s.at[selPath.back()] = s.at[selPath[0]];
        s.at[selPath[0]] = EMPTY;
    }
    return s;
}

void CheckersModule::refreshMarks() {
    marks = Marks{};
    if (!game.moves.empty()) {
        marks.lastFrom = game.moves.back().from();
        marks.lastTo = game.moves.back().to();
    }
    if (!humanToMove()) return;
    auto add = [](std::vector<int>& v, int x) {
        if (std::find(v.begin(), v.end(), x) == v.end()) v.push_back(x);
    };
    auto all = game.legal();
    marks.mustCapture = !all.empty() && all[0].nCaptured > 0;
    for (const Move& m : all) add(marks.movable, m.from());
    if (selPath.empty()) return;
    marks.selected = selPath.back();
    auto cands = candidates();
    for (const Move& m : cands) add(marks.targets, m.path[selPath.size()]);
    if (!cands.empty())
        for (size_t i = 0; i + 1 < selPath.size(); i++) marks.captured.push_back(cands[0].captured[i]);
    if (selPath.size() > 1) {
        marks.lastFrom = selPath[0];
        marks.lastTo = -1;
    }
}

void CheckersModule::handleBoardInput() {
    marks.hover = -1;
    if (popup != Popup::None || blocked() || gui::mouseOverUi()) return;
    if (GetTouchPointCount() >= 2) return;  // Zwei-Finger-Geste = Kamera, kein Zug
    if (!humanToMove() || view.animating()) return;
    int sq = view.pick(GetMousePosition(), shownState());
    auto contains = [](const std::vector<int>& v, int x) { return std::find(v.begin(), v.end(), x) != v.end(); };
    bool target = contains(marks.targets, sq);
    // mitten in einer Schlagfolge kann nur noch das naechste Landefeld gewaehlt werden
    bool own = selPath.size() <= 1 && contains(marks.movable, sq);
    if (own || target) marks.hover = sq;

    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        if (target) {
            pickTarget(sq);
        } else if (own && (selPath.empty() || sq != selPath[0])) {
            selPath = {sq};
            dragging = true;
            sfx::play(sfx::FOCUS);
            refreshMarks();
        } else if (own) {
            dragging = true;  // erneutes Klicken: Ziehen erlauben
        } else if (selPath.size() <= 1) {
            selPath.clear();
            refreshMarks();
        }
    }
    if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT) && dragging) {
        dragging = false;
        if (target && !selPath.empty() && sq != selPath.back()) pickTarget(sq);
    }
}

// Naechstes Landefeld gewaehlt: Zug ausfuehren, sobald er eindeutig ist
void CheckersModule::pickTarget(int sq) {
    selPath.push_back(sq);
    dragging = false;
    auto cands = candidates();
    if (cands.empty()) {
        selPath.clear();
    } else if (cands.size() == 1) {
        return doMove(cands[0]);
    } else {
        for (const Move& m : cands)
            if (m.n == int(selPath.size())) return doMove(m);
        sfx::play(sfx::MOVE);  // Zwischenlandung, die Folge verzweigt sich noch
    }
    refreshMarks();
}

void CheckersModule::doMove(const Move& m, bool fromRemote) {
    State before = game.st;
    // bereits von Hand gesetzte Zwischenlandungen nicht noch einmal abspielen
    int fromIndex = fromRemote ? 0 : std::max(0, int(selPath.size()) - 1);
    selPath.clear();
    dragging = false;
    if (!game.play(m)) {
        refreshMarks();
        return;
    }
    const Move& played = game.moves.back();
    view.animate(before, played, ANIM_DURATION[std::clamp(cfg.animSpeed, 0, 3)], fromIndex);
    if (mode == Mode::Network && !fromRemote) lobby.send("MOVE " + toText(played));
    sfx::play(played.promotes ? sfx::CHECK : played.nCaptured ? sfx::CAPTURE : sfx::MOVE);
    refreshMarks();
    if (mode == Mode::Local && cfg.autoRotate && !game.over()) faceSide(game.st.side);
    if (game.over()) onGameOver();
}

void CheckersModule::onGameOver() {
    aiJob.cancel();
    selPath.clear();
    refreshMarks();
    popup = Popup::GameOver;
    sfx::play(sfx::GAME_END);
}

void CheckersModule::undoMove() {
    if (!inGame) return;
    if (selPath.size() > 1) {  // nur die begonnene Schlagfolge zuruecknehmen
        selPath.clear();
        refreshMarks();
        return;
    }
    if (game.moves.empty() || mode == Mode::Network) return;
    aiJob.cancel();
    game.undo();
    if (mode == Mode::Computer)
        while (game.st.side != localSide && !game.moves.empty()) game.undo();
    view.clearAnimations();
    selPath.clear();
    refreshMarks();
    if (mode == Mode::Local && cfg.autoRotate) faceSide(game.st.side);
    if (popup == Popup::GameOver) popup = Popup::None;
}

void CheckersModule::resign() {
    if (game.over()) return;
    int loser = mode == Mode::Local ? game.st.side : localSide;
    if (mode == Mode::Network) lobby.send("RESIGN");
    game.finish(loser == SIDE_WHITE ? Result::BlackWins : Result::WhiteWins, Reason::Resignation);
    onGameOver();
}

// ================================================================ Netzwerk

// Verbindung waehrend der Partie verloren; die Lobby hat es bereits gemeldet
void CheckersModule::onNetLost() {
    if (!game.over()) {
        game.finish(localSide == SIDE_WHITE ? Result::WhiteWins : Result::BlackWins, Reason::Abandoned);
        onGameOver();
    }
    rematchOffered = rematchRequested = false;
}

// Zeilen, die die Lobby nicht selbst behandelt (PING, CHAT, BYE, ERROR)
void CheckersModule::handleNetLine(const std::string& line) {
    std::istringstream in(line);
    std::string cmd;
    in >> cmd;
    auto name = [&] {
        std::string r;
        std::getline(in, r);
        if (!r.empty() && r[0] == ' ') r.erase(0, 1);
        return r.substr(0, 40);
    };
    auto otherGame = [](const std::string& tag) { return tag.rfind("checkers/", 0) != 0; };

    if (lobby.stage() == NetLobby::Stage::Hosting && cmd == "HELLO") {
        std::string tag;
        in >> tag;
        std::string peer = name();
        if (tag != PROTOCOL_TAG) {
            lobby.send(otherGame(tag) ? "ERROR Hier wird Dame gespielt" : "ERROR Inkompatible Version");
            lobby.fail(otherGame(tag) ? i18n::tr("Der Gegner wollte ein anderes Spiel spielen")
                                      : i18n::tr("Gegner nutzt eine inkompatible Version"));
            return;
        }
        int hostSide = cfg.colorChoice == 2 ? int(std::random_device{}() & 1) : cfg.colorChoice;
        lobby.send(std::string("WELCOME ") + PROTOCOL_TAG + " " + (hostSide == SIDE_WHITE ? "w" : "b") + " " +
                   shell->settings().playerName);
        startGame(Mode::Network, hostSide);
        names[localSide] = shell->settings().playerName;
        names[localSide ^ 1] = peer.empty() ? i18n::tr("Gast") : peer;
        lobby.matchStarted(names[localSide ^ 1]);
        return;
    }
    if (lobby.stage() == NetLobby::Stage::Joining && cmd == "WELCOME") {
        std::string tag, hostColor;
        in >> tag >> hostColor;
        std::string peer = name();
        if (tag != PROTOCOL_TAG) {
            lobby.fail(otherGame(tag) ? i18n::tr("Der Host spielt ein anderes Spiel") : i18n::tr("Host nutzt eine inkompatible Version"));
            return;
        }
        startGame(Mode::Network, hostColor == "b" ? SIDE_WHITE : SIDE_BLACK);
        names[localSide] = shell->settings().playerName;
        names[localSide ^ 1] = peer.empty() ? "Host" : peer;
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
            startGame(Mode::Network, localSide ^ 1);
        } else {
            rematchOffered = true;
            toast(names[localSide ^ 1] + i18n::tr(" möchte eine Revanche"), gui::col::FOCUS);
            sfx::play(sfx::NOTIFY);
        }
    }
}

// ================================================================ Darstellung & Menues

void CheckersModule::draw() {
    if (inGame && screen == Screen::Game) handleBoardInput();
    CheckersSettings shownCfg = cfg;
    Marks m;
    if (inGame) {
        m = marks;
    } else {
        shownCfg.showLegal = false;
        if (!demo.moves.empty()) {
            m.lastFrom = demo.moves.back().from();
            m.lastTo = demo.moves.back().to();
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

void CheckersModule::buildSettingsTab(int, gui::Menu& m) {
    std::vector<std::string> themes;
    for (int i = 0; i < THEME_COUNT; i++) themes.push_back(i18n::tr(THEMES[i].name));
    m.choice(C_THEME, i18n::tr("Brett"), themes, &cfg.theme)
        .toggle(T_SHADOW, i18n::tr("Schatten"), &cfg.shadows)
        .toggle(T_ROTATE, i18n::tr("Brett zum Spieler drehen"), &cfg.autoRotate)
        .toggle(T_LEGAL, i18n::tr("Mögliche Züge zeigen"), &cfg.showLegal)
        .toggle(T_MOVELIST, i18n::tr("Zugliste"), &cfg.showMoveList)
        .choice(C_ANIM, i18n::tr("Animationen"), {i18n::tr("Langsam"), "Normal", i18n::tr("Schnell"), i18n::tr("Aus")}, &cfg.animSpeed);
}

void CheckersModule::runMenus() {
    using gui::Menu;
    switch (screen) {
        case Screen::Main: {
            Menu m("checkers-main");
            m.title((i18n::english ? "Checkers" : "Dame"))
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
            Menu m("checkers-newgame");
            m.title(i18n::tr("Neues Spiel"))
                .choice(C_MODE, i18n::tr("Spielmodus"), {i18n::tr("Zwei Spieler (lokal)"), i18n::tr("Gegen Computer")}, &cfg.mode);
            if (cfg.mode == 1) {
                m.choice(C_COLOR, i18n::tr("Deine Farbe"), {i18n::tr("Weiß (beginnt)"), i18n::tr("Schwarz"), i18n::tr("Zufall")}, &cfg.colorChoice)
                    .choice(C_LEVEL, i18n::tr("Spielstärke"), levels, &cfg.aiLevel);
            }
            m.space(8).button(B_START, i18n::tr("Partie starten")).button(B_BACK, i18n::tr("Zurück")).width(600);
            int r = m.run();
            if (r == B_START) {
                cfg.save(cfgDir());
                startGame(cfg.mode == 0 ? Mode::Local : Mode::Computer, cfg.colorChoice);
            } else if (r == B_BACK || r == gui::BACK) {
                screen = Screen::Main;
            }
            break;
        }
        case Screen::Lobby:
            if (lobby.runScreens()) screen = Screen::Main;
            break;
        case Screen::Help: {
            Menu m("checkers-help");
            m.title(i18n::tr("Regeln & Steuerung"))
                .label(i18n::tr("Gespielt wird auf den dunklen Feldern, Weiß beginnt"), gui::col::TEXT, 20)
                .label(i18n::tr("Steine ziehen ein Feld diagonal vorwärts und schlagen nur vorwärts"), gui::col::TEXT, 20)
                .label(i18n::tr("Schlagzwang: Wer schlagen kann, muss schlagen – und die Folge beenden"), gui::col::TEXT, 20)
                .label(i18n::tr("Auf der letzten Reihe wird der Stein zur Dame, der Zug endet dort"), gui::col::TEXT, 20)
                .label(i18n::tr("Die Dame zieht und schlägt diagonal beliebig weit"), gui::col::TEXT, 20)
                .label(i18n::tr("Verloren hat, wer keinen Zug mehr hat"), gui::col::TEXT, 20)
                .space(6);
            if (platform::touch()) {
                m.label(i18n::tr("Stein antippen, dann Zielfeld – oder Stein ziehen"), gui::col::DIM, 18)
                    .label(i18n::tr("Mehrfachschlag mit Auswahl: die Landefelder nacheinander antippen"), gui::col::DIM, 18);
                hud::touchHelp(m);
            } else {
                m.label(i18n::tr("Linksklick: Stein wählen, dann Zielfeld – oder Stein ziehen"), gui::col::DIM, 18)
                    .label(i18n::tr("Mehrfachschlag mit Auswahl: die Landefelder nacheinander anklicken"), gui::col::DIM, 18)
                    .label(i18n::tr("Rechte Maustaste, Pfeiltasten, WASD: Kamera    Mausrad: Zoom"), gui::col::DIM, 18)
                    .label(i18n::tr("F: Brett drehen    C: Kamera zurück    M: Zugliste    U: Zug zurück"), gui::col::DIM, 18);
            }
            m.space(8)
                .button(B_BACK, i18n::tr("Zurück"))
                .width(780);
            int r = m.run();
            if (r == B_BACK || r == gui::BACK) screen = Screen::Main;
            break;
        }
        case Screen::Game:
            if (popup == Popup::None && IsKeyPressed(KEY_ESCAPE))
                popup = game.over() ? Popup::GameOver : Popup::Pause;
            break;
    }
}

void CheckersModule::runPopups() {
    using gui::Menu;
    switch (popup) {
        case Popup::None: break;
        case Popup::Pause: {
            bool net = mode == Mode::Network;
            Menu m("checkers-pause");
            m.title(i18n::tr("Pause"))
                .button(B_RESUME, i18n::tr("Weiterspielen"))
                .button(B_UNDO, i18n::tr("Zug zurücknehmen"), selPath.size() > 1 || (!net && !game.moves.empty()))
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
            std::string rematch = !net ? i18n::tr("Neue Partie") : rematchOffered ? i18n::tr("Revanche annehmen")
                                : rematchRequested ? i18n::tr("Revanche angefragt…") : i18n::tr("Revanche anbieten");
            Menu m("checkers-gameover");
            m.title(std::string(i18n::tr(reasonText(game.reason))) + "!")
                .label(sub, subColor, 30)
                .label(std::to_string((game.moves.size() + 1) / 2) + i18n::tr(" Züge"), gui::col::DIM, 18)
                .space(8)
                .button(B_REMATCH, rematch, !net || (lobby.connected() && !rematchRequested))
                .button(B_VIEW, i18n::tr("Brett ansehen"))
                .button(B_MAINMENU, i18n::tr("Hauptmenü"))
                .width(560);
            switch (m.run()) {
                case B_REMATCH:
                    if (!net) {
                        startGame(mode, localSide);
                    } else {
                        lobby.send("REMATCH");
                        if (rematchOffered) startGame(Mode::Network, localSide ^ 1);  // Farbwechsel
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
            Menu m("checkers-drawoffer");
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

void CheckersModule::drawHud() {
    int bottom = bottomSide();

    // Spielerkaesten: unten die zugewandte Farbe, oben die andere
    auto playerBox = [&](int side, hud::Slot slot) {
        hud::Player p;
        p.name = std::string(side == SIDE_WHITE ? "○ " : "● ") + names[side];
        p.active = !game.over() && game.st.side == side;
        int kings = game.st.count(side, KING);
        p.detail = i18n::tr("Steine: ") + std::to_string(game.st.count(side));
        if (kings > 0) p.detail += i18n::tr("   ·   Damen: ") + std::to_string(kings);
        p.detailSize = 18;
        hud::playerBox(slot, p);
    };
    playerBox(bottom ^ 1, hud::Slot::Top);
    playerBox(bottom, hud::Slot::Bottom);

    std::string status;
    Color sc = gui::col::TEXT;
    int s = game.st.side;
    if (game.over()) {
        status = std::string(i18n::tr(resultText(game.result))) + " – " + i18n::tr(reasonText(game.reason));
        sc = gui::col::FOCUS;
    } else if (mode == Mode::Computer && s != localSide) {
        status = i18n::tr("Computer denkt nach") + std::string(1 + int(GetTime() * 3) % 3, '.');
    } else if (mode == Mode::Network && s != localSide) {
        status = names[localSide ^ 1] + i18n::tr(" ist am Zug");
    } else {
        status = mode == Mode::Local ? std::string(i18n::tr(SIDE_NAME[s])) + i18n::tr(" am Zug") : i18n::tr("Du bist am Zug");
        if (selPath.size() > 1) {
            status = i18n::tr("Schlagfolge: wähle das nächste Feld");
            sc = gui::col::FOCUS;
        } else if (marks.mustCapture) {
            status += i18n::tr("  –  Schlagzwang!");
            sc = gui::col::WARN;
        }
    }
    hud::status(status, sc);

    if (cfg.showMoveList) hud::moveList(game.notation, 300);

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

void CheckersModule::debugScene(const std::string& s) {
    auto play = [&](std::initializer_list<const char*> texts) {
        for (const char* t : texts)
            if (auto m = game.parse(t)) doMove(*m, true);
        view.clearAnimations();
    };
    auto setup = [&](std::initializer_list<const char*> white, std::initializer_list<const char*> black) {
        startGame(Mode::Local, SIDE_WHITE);
        game.st.at.fill(EMPTY);
        auto put = [&](const char* t, int sgn) {
            std::string n = t;
            bool king = n[0] == 'K';
            if (king) n.erase(0, 1);
            game.st.at[squareByName(n)] = int8_t(sgn * (king ? KING : MAN));
        };
        for (const char* t : white) put(t, 1);
        for (const char* t : black) put(t, -1);
        refreshMarks();
    };
    if (s == "newgame") screen = Screen::NewGame;
    else if (s == "help") screen = Screen::Help;
    else if (s == "network" || s == "host" || s == "join") {
        lobby.openMenu();
        screen = Screen::Lobby;
        if (s == "host") lobby.host();
        if (s == "join") lobby.join();
    } else if (s == "game" || s == "pause" || s == "closeup") {
        startGame(Mode::Local, SIDE_WHITE);
        play({"c3-d4", "f6-e5", "d4xf6", "g7xe5", "e3-f4", "e5xg3", "h2xf4", "b6-a5", "b2-c3", "h6-g5"});
        if (s == "pause") popup = Popup::Pause;
        if (s == "closeup") { view.camera.pitch = 0.4f; view.camera.dist = 8.5f; }
        view.camera.seekYaw(0, true);
    } else if (s == "kings") {
        // Damen, Schlagzwang mit verzweigter Folge, gefuellte Ablagen
        setup({"Kb2", "a1", "e1", "Kh4"}, {"d4", "c7", "e7", "g7", "Ka7", "h8"});
        selPath = {squareByName("b2")};
        refreshMarks();
        view.camera.seekYaw(0, true);
    }
}

}  // namespace

GameInfo gameInfo() {
    return {"checkers", "Dame", "3D-Brett · Computergegner · Netzwerkspiel",
            [] { return std::unique_ptr<GameModule>(new CheckersModule); }};
}

}  // namespace checkers
