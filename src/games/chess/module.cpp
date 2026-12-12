#include "shell/i18n.hpp"
// Schachmodul: Bildschirme, Spielablauf, HUD, Netzwerk- und KI-Anbindung.
#include <algorithm>
#include <cctype>
#include <cstring>
#include <cmath>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>

#include "module.hpp"

#include "ai.hpp"
#include "chess.hpp"
#include "protocol.hpp"
#include "raylib.h"
#include "render.hpp"
#include "settings.hpp"
#include "shell/audio.hpp"
#include "shell/gui.hpp"
#include "shell/hud.hpp"
#include "shell/lobby.hpp"
#include "shell/platform.hpp"
#include "shell/shell.hpp"

using namespace chess;
namespace fs = std::filesystem;

namespace {

enum class Screen { Main, NewGame, Lobby, Help, Game };
enum class Popup { None, Pause, Promotion, GameOver, DrawOffer, Chat };
enum class Mode { Local = 0, Computer = 1, Network = 2 };

// Widget-IDs (muessen unter SHELL_ID_BASE bleiben)
enum {
    B_PLAY = 1, B_NETWORK, B_SETTINGS, B_HELP, B_LEAVE, B_START, B_BACK,
    B_RESUME, B_UNDO, B_DRAW, B_RESIGN, B_FLIP, B_MAINMENU, B_SAVE_PGN, B_REMATCH, B_VIEW,
    B_ACCEPT, B_DECLINE,
    C_MODE, C_COLOR, C_LEVEL, C_TIME, C_BOARD, C_PIECES, C_ANIM,
    T_REFLECT, T_SHADOW, T_ROTATE, T_LEGAL, T_COORDS, T_MOVELIST,
    B_PROMO = 100,
};

const float ANIM_DURATION[4] = {0.6f, 0.36f, 0.2f, 0.0f};

std::string formatClock(double s) {
    if (s < 0) s = 0;
    char buf[32];
    if (s < 10) std::snprintf(buf, sizeof buf, "0:%04.1f", s);
    else std::snprintf(buf, sizeof buf, "%d:%02d", int(s) / 60, int(s) % 60);
    return buf;
}

// SAN mit Figurensymbolen statt Buchstaben
std::string figurine(const std::string& san) {
    static const char* glyph[] = {"♚", "♛", "♜", "♝", "♞"};
    static const char letters[] = "KQRBN";
    std::string out;
    for (char c : san) {
        const char* p = std::strchr(letters, c);
        if (p && c) out += glyph[p - letters];
        else out += c;
    }
    return out;
}

const char* pieceGlyph(int type, int color) {
    static const char* w[] = {"", "♙", "♘", "♗", "♖", "♕", "♔"};
    static const char* b[] = {"", "♟", "♞", "♝", "♜", "♛", "♚"};
    return color == SIDE_WHITE ? w[type] : b[type];
}

class ChessModule : public GameModule {
public:
    bool start(Shell& shell) override;
    void stop() override;
    void update(float dt) override;
    void draw() override;
    std::vector<std::string> settingsTabs() const override { return {i18n::tr("Brett"), i18n::tr("Spiel")}; }
    void buildSettingsTab(int tab, gui::Menu& m) override;
    void debugScene(const std::string& name) override;

private:
    Shell* shell = nullptr;
    ChessSettings cfg;
    Scene scene;
    Screen screen = Screen::Main;
    Popup popup = Popup::None;

    // Menue-Hintergrund: Computer spielt gegen sich selbst
    Game demo;
    float demoTimer = 0;

    // laufende Partie
    bool inGame = false;
    Mode mode = Mode::Computer;
    int localColor = SIDE_WHITE;  // Farbe des Menschen (Computer/Netzwerk)
    int aiLevel = 2;
    Game game;
    ai::Job aiJob;
    bool timed = false;
    double clock[2] = {0, 0};
    double increment = 0, baseTime = 0;
    std::string names[2];
    int selected = -1;
    bool dragging = false;
    std::vector<Move> selMoves;
    Move promoFrom;
    Highlights hl;

    // Netzwerk: Verbindung und Lobby gehoeren der Shell, das Protokoll dem Spiel
    NetLobby lobby;
    bool rematchRequested = false, rematchOffered = false;
    std::string chatText;

    // --- Ablauf
    void updateDemo(float dt);
    bool blocked() const { return shell->modal(); }  // Dialog der Anwendung liegt darueber
    AppSettings& app() { return shell->settings(); }

    // --- Partie
    void startGame(Mode m, int humanColor, int tc, int baseMs = -1, int incMs = -1);
    void leaveGame();
    bool humanToMove() const;
    void handleBoardInput();
    void select(int sq);
    void tryMove(int from, int to);
    void doMove(const Move& m, bool fromRemote = false, double remoteClock = -1);
    void onGameOver();
    void undoMove();
    void resign();
    void timeoutFor(int color);
    void refreshHighlights();
    void savePgn();
    int bottomColor() const;

    // --- Netzwerk
    void handleNetLine(const std::string& line);
    void onNetLost();

    // --- GUI
    void runMenus();
    void runPopups();
    void drawHud();
    void toast(const std::string& s, Color c = gui::col::TEXT) { shell->toast(s, c); }
    void message(const std::string& title, const std::string& text) { shell->message(title, text); }
};

// ================================================================ Setup

bool ChessModule::start(Shell& sh) {
    shell = &sh;
    cfg.load(shell->configDir("chess"));
    NetLobby::Hooks hooks;
    hooks.hostOptions = [this](gui::Menu& m) {
        std::vector<std::string> tcs;
        for (int i = 0; i < TIME_CONTROL_COUNT; i++) tcs.push_back(i18n::tr(TIME_CONTROLS[i].name));
        m.choice(C_COLOR, i18n::tr("Deine Farbe"), {i18n::tr("Weiß"), i18n::tr("Schwarz"), i18n::tr("Zufall")}, &cfg.colorChoice)
            .choice(C_TIME, i18n::tr("Bedenkzeit"), tcs, &cfg.timeControl);
    };
    hooks.hostSummary = [this] { return std::string(i18n::tr(TIME_CONTROLS[cfg.timeControl].name)); };
    hooks.hello = [this] { return "HELLO " + std::to_string(PROTOCOL_VERSION) + " " + app().playerName; };
    hooks.line = [this](const std::string& line) { handleNetLine(line); };
    hooks.lost = [this] { onNetLost(); };
    hooks.saveSettings = [this] { cfg.save(shell->configDir("chess")); };
    lobby.init(*shell, "chess", &cfg.lastHost, &cfg.port, hooks);
    std::string assetDir = shell->assetDir("chess");
    if (!scene.init(assetDir)) {
        TraceLog(LOG_ERROR, "Assets nicht gefunden in %s", assetDir.c_str());
        message(i18n::tr("Fehler"), i18n::tr("3D-Modelle nicht gefunden: ") + assetDir);
    }
    scene.setOrbit(true);
    demo.reset();
    return true;
}

void ChessModule::stop() {
    if (!shell) return;
    aiJob.cancel();
    lobby.close();
    cfg.save(shell->configDir("chess"));
    scene.shutdown();
}

// ================================================================ Update

void ChessModule::update(float dt) {
    lobby.update(dt);
    if (!inGame) updateDemo(dt);

    if (inGame) {
        // Computerzug
        if (mode == Mode::Computer && !game.over() && game.pos.side != localColor) {
            if (!aiJob.running() && !scene.animating()) {
                int cap = timed ? int(std::max(0.2, clock[game.pos.side] / 30.0) * 1000) : 1 << 30;
                aiJob.start(game, ai::LEVELS[aiLevel], cap);
            } else if (aiJob.ready()) {
                Move m = aiJob.take();
                if (!m.isNull()) doMove(m);
            }
        }
        // Uhren
        bool paused = mode != Mode::Network && (popup != Popup::None || blocked());
        if (timed && !game.over() && !game.moves.empty() && !paused) {
            int s = game.pos.side;
            clock[s] -= dt;
            if (mode != Mode::Network) {
                if (clock[s] <= 0) timeoutFor(s);
            } else if (s == localColor && clock[s] <= 0) {
                lobby.send(std::string("TIMEOUT ") + (s == SIDE_WHITE ? "w" : "b"));
                timeoutFor(s);
            } else if (s != localColor && clock[s] < -3.0) {
                // Gegner meldet sich nicht trotz abgelaufener Zeit
                lobby.send(std::string("TIMEOUT ") + (s == SIDE_WHITE ? "w" : "b"));
                timeoutFor(s);
            }
        }
    }

    bool active = screen == Screen::Game && popup == Popup::None && !blocked();
    scene.update(dt, active);

    if (active) {
        if (IsKeyPressed(KEY_F)) scene.setViewSide(bottomColor() ^ 1);
        if (IsKeyPressed(KEY_C)) { scene.resetCamera(); scene.setViewSide(bottomColor()); }
        if (IsKeyPressed(KEY_M)) cfg.showMoveList = !cfg.showMoveList;
        if (IsKeyPressed(KEY_U) || (IsKeyDown(KEY_LEFT_CONTROL) && IsKeyPressed(KEY_Z))) undoMove();
        if (mode == Mode::Network && (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_T))) {
            popup = Popup::Chat;
            chatText.clear();
            while (GetCharPressed()) {}
        }
    }
}

void ChessModule::updateDemo(float dt) {
    demoTimer += dt;
    if (scene.animating() || demoTimer < 1.4f) return;
    demoTimer = 0;
    if (demo.over() || demo.moves.size() > 160) {
        demo.reset();
        scene.clearAnimations();
        return;
    }
    Move m = ai::search(demo, 2, 40, 45);
    Position before = demo.pos;
    if (demo.play(m)) scene.animateMove(before, m, 0.7f);
}

// ================================================================ Partie

void ChessModule::startGame(Mode m, int humanColor, int tc, int baseMs, int incMs) {
    aiJob.cancel();
    mode = m;
    if (humanColor == 2) humanColor = std::random_device{}() & 1;
    localColor = humanColor;
    aiLevel = std::clamp(cfg.aiLevel, 0, ai::LEVEL_COUNT - 1);
    game.reset();
    if (baseMs < 0) {
        baseMs = TIME_CONTROLS[tc].baseSec * 1000;
        incMs = TIME_CONTROLS[tc].incSec * 1000;
    }
    timed = baseMs > 0;
    clock[0] = clock[1] = baseTime = baseMs / 1000.0;
    increment = incMs / 1000.0;
    if (m == Mode::Local) {
        names[SIDE_WHITE] = i18n::tr("Weiß");
        names[SIDE_BLACK] = i18n::tr("Schwarz");
        localColor = SIDE_WHITE;
    } else if (m == Mode::Computer) {
        names[localColor] = app().playerName;
        names[localColor ^ 1] = std::string("Computer (") + i18n::tr(ai::LEVELS[aiLevel].name) + ")";
    }
    selected = -1;
    dragging = false;
    selMoves.clear();
    hl = Highlights{};
    rematchRequested = rematchOffered = false;
    scene.clearAnimations();
    scene.setOrbit(false);
    scene.resetCamera();
    scene.setViewSide(localColor);
    inGame = true;
    screen = Screen::Game;
    popup = Popup::None;
    sfx::play(sfx::NOTIFY);
}

void ChessModule::leaveGame() {
    aiJob.cancel();
    if (mode == Mode::Network) lobby.close();
    inGame = false;
    screen = Screen::Main;
    popup = Popup::None;
    scene.clearAnimations();
    scene.setOrbit(true);
    scene.resetCamera();
}

int ChessModule::bottomColor() const {
    // Seite, die der Kamera zugewandt ist
    return scene.facingColor();
}

bool ChessModule::humanToMove() const {
    if (!inGame || game.over()) return false;
    if (mode == Mode::Local) return true;
    return game.pos.side == localColor;
}

void ChessModule::refreshHighlights() {
    hl.selected = selected;
    hl.targets = selMoves;
    hl.lastFrom = hl.lastTo = -1;
    if (!game.moves.empty()) {
        hl.lastFrom = game.moves.back().from;
        hl.lastTo = game.moves.back().to;
    }
    hl.checkSq = game.pos.inCheck() ? game.pos.kingSq[game.pos.side] : -1;
}

void ChessModule::select(int sq) {
    selected = sq;
    selMoves.clear();
    if (sq >= 0)
        for (const Move& m : game.legal())
            if (m.from == sq) selMoves.push_back(m);
    refreshHighlights();
}

void ChessModule::handleBoardInput() {
    hl.hover = -1;
    if (popup != Popup::None || blocked() || gui::mouseOverUi()) return;
    if (GetTouchPointCount() >= 2) return;  // Zwei-Finger-Geste = Kamera, kein Zug
    int sq = scene.pickSquare(GetMousePosition(), game.pos);
    if (!humanToMove()) {
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) select(-1);
        return;
    }
    auto isTarget = [&](int s) {
        return std::any_of(selMoves.begin(), selMoves.end(), [&](const Move& m) { return m.to == s; });
    };
    auto own = [&](int s) { return s >= 0 && game.pos.board[s] && colorOf(game.pos.board[s]) == game.pos.side; };
    if (own(sq) || isTarget(sq)) hl.hover = sq;

    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        if (selected >= 0 && isTarget(sq)) {
            tryMove(selected, sq);
        } else if (own(sq) && sq != selected) {
            select(sq);
            dragging = true;
            sfx::play(sfx::FOCUS);
        } else if (sq == selected) {
            dragging = true;  // erneutes Klicken: Drag erlauben, beim Loslassen ggf. abwaehlen
        } else {
            select(-1);
        }
    }
    if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT) && dragging) {
        dragging = false;
        if (selected >= 0 && sq != selected && isTarget(sq)) tryMove(selected, sq);
    }
}

void ChessModule::tryMove(int from, int to) {
    std::vector<Move> cands;
    for (const Move& m : selMoves)
        if (m.from == from && m.to == to) cands.push_back(m);
    if (cands.empty()) return;
    if (cands.size() > 1) {  // Umwandlung: Figur waehlen
        promoFrom = cands[0];
        popup = Popup::Promotion;
        return;
    }
    doMove(cands[0]);
}

void ChessModule::doMove(const Move& m, bool fromRemote, double remoteClock) {
    Position before = game.pos;
    int mover = before.side;
    if (!game.play(m)) return;
    Move played = game.moves.back();
    scene.animateMove(before, played, ANIM_DURATION[std::clamp(cfg.animSpeed, 0, 3)]);
    if (timed) {
        clock[mover] += increment;
        if (fromRemote && remoteClock >= 0) clock[mover] = remoteClock;
    }
    if (mode == Mode::Network && !fromRemote) {
        char buf[64];
        std::snprintf(buf, sizeof buf, "MOVE %s %lld", toUci(played).c_str(),
                      timed ? (long long)(clock[mover] * 1000) : -1LL);
        lobby.send(buf);
    }
    if (game.pos.inCheck()) sfx::play(sfx::CHECK);
    else if (played.flags & CAPTURE) sfx::play(sfx::CAPTURE);
    else sfx::play(sfx::MOVE);
    selected = -1;
    selMoves.clear();
    dragging = false;
    refreshHighlights();
    if (mode == Mode::Local && cfg.autoRotate && !game.over()) scene.setViewSide(game.pos.side);
    if (game.over()) onGameOver();
}

void ChessModule::onGameOver() {
    aiJob.cancel();
    selected = -1;
    selMoves.clear();
    refreshHighlights();
    popup = Popup::GameOver;
    sfx::play(sfx::GAME_END);
}

void ChessModule::undoMove() {
    if (!inGame || mode == Mode::Network || game.moves.empty()) return;
    aiJob.cancel();
    game.undo();
    if (mode == Mode::Computer)
        while (game.pos.side != localColor && !game.moves.empty()) game.undo();
    scene.clearAnimations();
    selected = -1;
    selMoves.clear();
    refreshHighlights();
    if (mode == Mode::Local && cfg.autoRotate) scene.setViewSide(game.pos.side);
    if (popup == Popup::GameOver) popup = Popup::None;
}

void ChessModule::resign() {
    if (game.over()) return;
    int loser = mode == Mode::Local ? game.pos.side : localColor;
    if (mode == Mode::Network) lobby.send("RESIGN");
    game.finish(loser == SIDE_WHITE ? Result::BlackWins : Result::WhiteWins, Reason::Resignation);
    onGameOver();
}

void ChessModule::timeoutFor(int color) {
    if (game.over()) return;
    // Gegner ohne Mattmaterial: Remis
    int other = color ^ 1;
    bool hasMaterial = false;
    for (int sq = 0; sq < 64; sq++) {
        int p = game.pos.board[sq];
        if (p && colorOf(p) == other && typeOf(p) != KING) hasMaterial = true;
    }
    clock[color] = 0;
    if (hasMaterial) game.finish(color == SIDE_WHITE ? Result::BlackWins : Result::WhiteWins, Reason::Timeout);
    else game.finish(Result::Draw, Reason::Timeout);
    onGameOver();
}

void ChessModule::savePgn() {
    fs::path dir = fs::path(shell->dataDir("chess")) / "partien";
    std::error_code ec;
    fs::create_directories(dir, ec);
    char name[64];
    std::time_t now = std::time(nullptr);
    std::strftime(name, sizeof name, "partie-%Y%m%d-%H%M%S.pgn", std::localtime(&now));
    fs::path file = (dir / name).make_preferred();  // Trennzeichen der Plattform, der Pfad wird angezeigt
    std::ofstream o(file);
    o << game.pgn(names[SIDE_WHITE], names[SIDE_BLACK]);
    if (o) toast(i18n::tr("Gespeichert: ") + file.string(), gui::col::GOOD);
    else toast(i18n::tr("Speichern fehlgeschlagen"), gui::col::WARN);
}

// ================================================================ Netzwerk

// Verbindung waehrend der Partie verloren; die Lobby hat es bereits gemeldet
void ChessModule::onNetLost() {
    if (!game.over()) {
        game.finish(localColor == SIDE_WHITE ? Result::WhiteWins : Result::BlackWins, Reason::Abandoned);
        onGameOver();
    }
    rematchOffered = rematchRequested = false;
}

// Zeilen, die die Lobby nicht selbst behandelt (PING, CHAT, BYE, ERROR)
void ChessModule::handleNetLine(const std::string& line) {
    std::istringstream in(line);
    std::string cmd;
    in >> cmd;
    auto rest = [&]() {
        std::string r;
        std::getline(in, r);
        if (!r.empty() && r[0] == ' ') r.erase(0, 1);
        return r.substr(0, 40);
    };

    if (lobby.stage() == NetLobby::Stage::Hosting && cmd == "HELLO") {
        // Schach sendet nur die Versionszahl; andere Spiele der Sammlung "<spiel>/<version>"
        std::string tag;
        in >> tag;
        std::string name = rest();
        bool numeric = !tag.empty() && std::all_of(tag.begin(), tag.end(), [](unsigned char c) { return std::isdigit(c); });
        if (!numeric || std::atoi(tag.c_str()) != PROTOCOL_VERSION) {
            lobby.send(numeric ? "ERROR Inkompatible Version" : "ERROR Hier wird Schach gespielt");
            lobby.fail(numeric ? i18n::tr("Gegner nutzt eine inkompatible Version") : i18n::tr("Der Gegner wollte ein anderes Spiel spielen"));
            return;
        }
        int hostColor = cfg.colorChoice == 2 ? int(std::random_device{}() & 1) : cfg.colorChoice;
        const TimeControl& tc = TIME_CONTROLS[cfg.timeControl];
        lobby.send("WELCOME " + std::to_string(PROTOCOL_VERSION) + " " + (hostColor == SIDE_WHITE ? "w" : "b") +
                  " " + std::to_string(tc.baseSec * 1000) + " " + std::to_string(tc.incSec * 1000) + " " +
                  app().playerName);
        startGame(Mode::Network, hostColor, 0, tc.baseSec * 1000, tc.incSec * 1000);
        names[localColor] = app().playerName;
        names[localColor ^ 1] = name.empty() ? i18n::tr("Gast") : name;
        lobby.matchStarted(names[localColor ^ 1]);
        return;
    }
    if (lobby.stage() == NetLobby::Stage::Joining && cmd == "WELCOME") {
        int ver = 0, base = 0, inc = 0;
        std::string hc;
        in >> ver >> hc >> base >> inc;
        std::string name = rest();
        if (ver != PROTOCOL_VERSION) {
            lobby.fail(i18n::tr("Host nutzt eine inkompatible Version"));
            return;
        }
        int hostColor = hc == "b" ? SIDE_BLACK : SIDE_WHITE;
        startGame(Mode::Network, hostColor ^ 1, 0, base, inc);
        names[localColor] = app().playerName;
        names[localColor ^ 1] = name.empty() ? "Host" : name;
        lobby.matchStarted(names[localColor ^ 1]);
        return;
    }
    if (!inGame || mode != Mode::Network) return;

    if (cmd == "MOVE") {
        std::string uci;
        long long ms = -1;
        in >> uci >> ms;
        if (game.over() || game.pos.side == localColor) return;
        auto m = game.parseUci(uci);
        if (!m) {
            lobby.send("ERROR Ungültiger Zug");
            lobby.fail(i18n::tr("Ungültiger Zug vom Gegner empfangen"));
            return;
        }
        doMove(*m, true, ms >= 0 ? ms / 1000.0 : -1);
    } else if (cmd == "RESIGN") {
        if (!game.over()) {
            game.finish(localColor == SIDE_WHITE ? Result::WhiteWins : Result::BlackWins, Reason::Resignation);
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
        toast(names[localColor ^ 1] + i18n::tr(" lehnt das Remis ab"), gui::col::DIM);
    } else if (cmd == "TIMEOUT") {
        std::string c;
        in >> c;
        timeoutFor(c == "w" ? SIDE_WHITE : SIDE_BLACK);
    } else if (cmd == "REMATCH") {
        if (rematchRequested) {
            startGame(Mode::Network, localColor ^ 1, 0, int(baseTime * 1000), int(increment * 1000));
        } else {
            rematchOffered = true;
            toast(names[localColor ^ 1] + i18n::tr(" möchte eine Revanche"), gui::col::FOCUS);
            sfx::play(sfx::NOTIFY);
        }
    }
}

// ================================================================ Darstellung & Menues

void ChessModule::draw() {
    const Position& shown = inGame ? game.pos : demo.pos;
    if (inGame && screen == Screen::Game) handleBoardInput();
    Highlights h = inGame ? hl : Highlights{};
    if (!inGame && !demo.moves.empty()) {
        h.lastFrom = demo.moves.back().from;
        h.lastTo = demo.moves.back().to;
    }
    if (inGame) {
        h.hover = hl.hover;
    }
    ChessSettings view = cfg;
    if (!inGame) view.showLegal = false;
    scene.draw(shown, h, view);

    if (inGame) drawHud();
    if (blocked()) return;
    Popup before = popup;
    if (popup == Popup::None || popup == Popup::Chat) runMenus();
    // ein im selben Frame geoeffnetes Popup erst ab dem naechsten Frame bedienen,
    // sonst wuerde dieselbe Esc-/Enter-Taste es sofort wieder schliessen
    if (popup == before) runPopups();
}

void ChessModule::buildSettingsTab(int tab, gui::Menu& m) {
    if (tab == 0) {
        std::vector<std::string> boards, pieces;
        for (int i = 0; i < BOARD_THEME_COUNT; i++) boards.push_back(i18n::tr(BOARD_THEMES[i].name));
        for (int i = 0; i < PIECE_THEME_COUNT; i++) pieces.push_back(i18n::tr(PIECE_THEMES[i].name));
        m.choice(C_BOARD, i18n::tr("Brett"), boards, &cfg.boardTheme)
            .choice(C_PIECES, i18n::tr("Figuren"), pieces, &cfg.pieceTheme)
            .toggle(T_REFLECT, i18n::tr("Spiegelungen"), &cfg.reflections)
            .toggle(T_SHADOW, i18n::tr("Schatten"), &cfg.shadows);
    } else {
        m.toggle(T_ROTATE, i18n::tr("Brett zum Spieler drehen"), &cfg.autoRotate)
            .toggle(T_LEGAL, i18n::tr("Mögliche Züge zeigen"), &cfg.showLegal)
            .toggle(T_COORDS, i18n::tr("Koordinaten"), &cfg.showCoords)
            .toggle(T_MOVELIST, i18n::tr("Zugliste"), &cfg.showMoveList)
            .choice(C_ANIM, i18n::tr("Animationen"), {i18n::tr("Langsam"), "Normal", i18n::tr("Schnell"), i18n::tr("Aus")}, &cfg.animSpeed);
    }
}

void ChessModule::runMenus() {
    using gui::Menu;
    switch (screen) {
        case Screen::Main: {
            Menu m("main");
            m.title(i18n::tr("Schach"))
                .space(10)
                .button(B_PLAY, i18n::tr("Spielen"))
                .button(B_NETWORK, i18n::tr("Netzwerkspiel"))
                .button(B_SETTINGS, i18n::tr("Einstellungen"))
                .button(B_HELP, i18n::tr("Steuerung"))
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
            std::vector<std::string> levels, tcs;
            for (int i = 0; i < ai::LEVEL_COUNT; i++) levels.push_back(i18n::tr(ai::LEVELS[i].name));
            for (int i = 0; i < TIME_CONTROL_COUNT; i++) tcs.push_back(i18n::tr(TIME_CONTROLS[i].name));
            int modeIdx = cfg.mode;
            Menu m("newgame");
            m.title(i18n::tr("Neues Spiel"))
                .choice(C_MODE, i18n::tr("Spielmodus"), {i18n::tr("Zwei Spieler (lokal)"), i18n::tr("Gegen Computer")}, &modeIdx);
            if (modeIdx == 1) {
                m.choice(C_COLOR, i18n::tr("Deine Farbe"), {i18n::tr("Weiß"), i18n::tr("Schwarz"), i18n::tr("Zufall")}, &cfg.colorChoice)
                    .choice(C_LEVEL, i18n::tr("Spielstärke"), levels, &cfg.aiLevel);
            }
            m.choice(C_TIME, i18n::tr("Bedenkzeit"), tcs, &cfg.timeControl)
                .space(8)
                .button(B_START, i18n::tr("Partie starten"))
                .button(B_BACK, i18n::tr("Zurück"))
                .width(560);
            int r = m.run();
            cfg.mode = modeIdx;
            if (r == B_START) {
                cfg.save(shell->configDir("chess"));
                startGame(cfg.mode == 0 ? Mode::Local : Mode::Computer, cfg.mode == 0 ? SIDE_WHITE : cfg.colorChoice,
                          cfg.timeControl);
            } else if (r == B_BACK || r == gui::BACK) {
                screen = Screen::Main;
            }
            break;
        }
        case Screen::Lobby:
            if (lobby.runScreens()) screen = Screen::Main;
            break;
        case Screen::Help: {
            Menu m("help");
            m.title(i18n::tr("Steuerung"));
            if (platform::touch()) {
                m.label(i18n::tr("Figur antippen, dann das Zielfeld – oder die Figur ziehen"), gui::col::TEXT, 20)
                    .label(i18n::tr("Zug zurücknehmen und Brett drehen: im Menü"), gui::col::TEXT, 20);
                hud::touchHelp(m);
            } else {
                m.label(i18n::tr("Linksklick: Figur wählen, dann Zielfeld klicken"), gui::col::TEXT, 20)
                    .label(i18n::tr("…oder Figur mit gedrückter Maustaste ziehen"), gui::col::TEXT, 20)
                    .label(i18n::tr("Rechte/mittlere Maustaste, Pfeiltasten, WASD: Kamera drehen"), gui::col::TEXT, 20)
                    .label(i18n::tr("Mausrad / Bild↑↓: Zoomen    C: Kamera zurücksetzen"), gui::col::TEXT, 20)
                    .label(i18n::tr("F: Brett drehen    M: Zugliste ein/aus"), gui::col::TEXT, 20)
                    .label(i18n::tr("U oder Strg+Z: Zug zurücknehmen (lokal & gegen Computer)"), gui::col::TEXT, 20)
                    .label(i18n::tr("Enter / T: Chat im Netzwerkspiel    Esc: Menü"), gui::col::TEXT, 20);
            }
            m.space(6)
                .label(i18n::tr("Netzwerk: Ein Spieler eröffnet (Host), der andere verbindet sich"), gui::col::DIM, 18)
                .label(i18n::tr("mit dessen IP-Adresse. Standard-Port ist 5555 (TCP)."), gui::col::DIM, 18)
                .space(8)
                .button(B_BACK, i18n::tr("Zurück"))
                .width(700);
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

void ChessModule::runPopups() {
    using gui::Menu;
    switch (popup) {
        case Popup::None: break;
        case Popup::Pause: {
            bool net = mode == Mode::Network;
            Menu m("pause");
            m.title(i18n::tr("Pause"))
                .button(B_RESUME, i18n::tr("Weiterspielen"))
                .button(B_UNDO, i18n::tr("Zug zurücknehmen"), !net && !game.moves.empty())
                .button(B_DRAW, net ? i18n::tr("Remis anbieten") : i18n::tr("Remis vereinbaren"), !game.over() && mode != Mode::Computer)
                .button(B_RESIGN, i18n::tr("Aufgeben"), !game.over())
                .button(B_FLIP, i18n::tr("Brett drehen"))
                .button(B_SAVE_PGN, i18n::tr("Partie speichern (PGN)"), !game.moves.empty())
                .button(B_SETTINGS, i18n::tr("Einstellungen"))
                .button(B_MAINMENU, net ? i18n::tr("Spiel verlassen") : i18n::tr("Hauptmenü"))
                .width(440);
            switch (m.run()) {
                case B_RESUME:
                case gui::BACK: popup = Popup::None; break;
                case B_UNDO: popup = Popup::None; undoMove(); break;
                case B_DRAW:
                    popup = Popup::None;
                    if (net) {
                        lobby.send("DRAW_OFFER");
                        toast(i18n::tr("Remis angeboten"), gui::col::DIM);
                    } else {
                        game.finish(Result::Draw, Reason::Agreement);
                        onGameOver();
                    }
                    break;
                case B_RESIGN: popup = Popup::None; resign(); break;
                case B_FLIP: popup = Popup::None; scene.setViewSide(bottomColor() ^ 1); break;
                case B_SAVE_PGN: savePgn(); break;
                case B_SETTINGS: shell->openSettings(); break;  // Pause bleibt darunter offen
                case B_MAINMENU: leaveGame(); break;
            }
            break;
        }
        case Popup::Promotion: {
            int color = game.pos.side;
            Menu m("promo");
            m.title(i18n::tr("Umwandlung"));
            const int types[4] = {QUEEN, ROOK, BISHOP, KNIGHT};
            const char* label[4] = {i18n::tr("Dame"), i18n::tr("Turm"), i18n::tr("Läufer"), i18n::tr("Springer")};
            for (int i = 0; i < 4; i++)
                m.button(B_PROMO + types[i], std::string(pieceGlyph(types[i], color)) + " " + label[i], true, i > 0, 24);
            m.width(700);
            int r = m.run();
            if (r >= B_PROMO) {
                Move mv = promoFrom;
                mv.promo = int8_t(r - B_PROMO);
                popup = Popup::None;
                doMove(mv);
            } else if (r == gui::BACK) {
                popup = Popup::None;
                select(-1);
            }
            break;
        }
        case Popup::GameOver: {
            std::string headline = i18n::tr(reasonText(game.reason));
            std::string sub = i18n::tr(resultText(game.result));
            Color subColor = gui::col::TEXT;
            if (mode != Mode::Local && game.result != Result::Draw) {
                bool won = (game.result == Result::WhiteWins) == (localColor == SIDE_WHITE);
                sub = won ? i18n::tr("Du hast gewonnen!") : i18n::tr("Du hast verloren.");
                subColor = won ? gui::col::GOOD : gui::col::WARN;
            }
            bool net = mode == Mode::Network;
            bool connected = lobby.connected();
            std::string rematch = !net ? i18n::tr("Neue Partie") : rematchOffered ? i18n::tr("Revanche annehmen")
                                : rematchRequested ? i18n::tr("Revanche angefragt…") : i18n::tr("Revanche anbieten");
            Menu m("gameover");
            m.title(headline + "!")
                .label(sub, subColor, 30)
                .label(std::to_string((game.moves.size() + 1) / 2) + i18n::tr(" Züge"), gui::col::DIM, 18)
                .space(8)
                .button(B_REMATCH, rematch, !net || (connected && !rematchRequested))
                .button(B_VIEW, i18n::tr("Brett ansehen"))
                .button(B_SAVE_PGN, i18n::tr("Partie speichern (PGN)"))
                .button(B_MAINMENU, i18n::tr("Hauptmenü"))
                .width(480);
            switch (m.run()) {
                case B_REMATCH:
                    if (!net) {
                        startGame(mode, mode == Mode::Computer ? localColor : SIDE_WHITE, 0, int(baseTime * 1000),
                                  int(increment * 1000));
                    } else {
                        lobby.send("REMATCH");
                        if (rematchOffered)
                            startGame(Mode::Network, localColor ^ 1, 0, int(baseTime * 1000), int(increment * 1000));
                        else
                            rematchRequested = true;
                    }
                    break;
                case B_VIEW:
                case gui::BACK: popup = Popup::None; break;
                case B_SAVE_PGN: savePgn(); break;
                case B_MAINMENU: leaveGame(); break;
            }
            break;
        }
        case Popup::DrawOffer: {
            Menu m("drawoffer");
            m.title(i18n::tr("Remisangebot"))
                .label(names[localColor ^ 1] + i18n::tr(" bietet Remis an."))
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

void ChessModule::drawHud() {
    int bottom = bottomColor();

    // Spielerkaesten: unten die zugewandte Farbe, oben die andere
    auto playerBox = [&](int color, hud::Slot slot) {
        hud::Player p;
        p.name = std::string(color == SIDE_WHITE ? "○ " : "● ") + names[color];
        p.active = !game.over() && game.pos.side == color;
        if (timed) {
            p.side = formatClock(clock[color]);
            p.sideColor = clock[color] < 20 ? gui::col::WARN : p.active ? gui::col::FOCUS : gui::col::TEXT;
        }
        // von dieser Farbe geschlagene Figuren des Gegners
        for (int t : game.capturedOf(color ^ 1)) p.detail += pieceGlyph(t, color ^ 1);
        int bal = game.materialBalance() * (color == SIDE_WHITE ? 1 : -1);
        if (bal > 0) p.detail += "  +" + std::to_string(bal);
        hud::playerBox(slot, p);
    };
    playerBox(bottom ^ 1, hud::Slot::Top);
    playerBox(bottom, hud::Slot::Bottom);

    std::string status;
    Color sc = gui::col::TEXT;
    if (game.over()) {
        status = std::string(i18n::tr(resultText(game.result))) + " – " + i18n::tr(reasonText(game.reason));
        sc = gui::col::FOCUS;
    } else if (mode == Mode::Computer && game.pos.side != localColor) {
        status = i18n::tr("Computer denkt nach") + std::string(1 + int(GetTime() * 3) % 3, '.');
    } else if (mode == Mode::Network && game.pos.side != localColor) {
        status = names[localColor ^ 1] + i18n::tr(" ist am Zug");
    } else {
        status = mode == Mode::Local ? std::string(game.pos.side == SIDE_WHITE ? i18n::tr("Weiß") : i18n::tr("Schwarz")) + i18n::tr(" am Zug")
                                     : i18n::tr("Du bist am Zug");
    }
    if (!game.over() && game.pos.inCheck()) {
        status += i18n::tr("  –  Schach!");
        sc = gui::col::WARN;
    }
    hud::status(status, sc);

    if (cfg.showMoveList) {
        std::vector<std::string> plies;
        for (const std::string& san : game.san) plies.push_back(figurine(san));
        hud::moveList(plies);
    }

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

void ChessModule::debugScene(const std::string& s) {
    auto play = [&](std::initializer_list<const char*> ucis) {
        for (const char* u : ucis)
            if (auto m = game.parseUci(u)) doMove(*m);
        scene.clearAnimations();
    };
    if (s == "newgame") screen = Screen::NewGame;
    else if (s == "network" || s == "host" || s == "join") {
        lobby.openMenu();
        screen = Screen::Lobby;
        if (s == "host") lobby.host();
        if (s == "join") lobby.join();
    }
    else if (s == "help") screen = Screen::Help;
    else if (s == "closeup") {
        startGame(Mode::Local, SIDE_WHITE, 0);
        cfg.showMoveList = false;
        scene.setView(0.32f, 7.5f);
    } else if (s == "game" || s == "pause" || s == "black") {
        startGame(Mode::Computer, s == "black" ? SIDE_BLACK : SIDE_WHITE, 4);
        aiJob.cancel();
        mode = Mode::Local;
        play({"e2e4", "e7e5", "g1f3", "b8c6", "f1c4", "g8f6", "d2d3", "f8c5", "c2c3", "d7d6"});
        mode = Mode::Computer;
        select(makeSquare(2, 3));  // Laeufer c4
        if (s == "pause") popup = Popup::Pause;
    } else if (s == "mate") {
        startGame(Mode::Local, SIDE_WHITE, 0);
        play({"e2e4", "e7e5", "f1c4", "b8c6", "d1h5", "g8f6", "h5f7"});
    } else if (s == "promo") {
        startGame(Mode::Local, SIDE_WHITE, 0);
        game.pos.setFen("8/1P6/8/8/8/2k5/8/4K3 w - - 0 1");
        game.hashes = {game.pos.hash};
        select(makeSquare(1, 6));
        tryMove(makeSquare(1, 6), makeSquare(1, 7));
    }
}

}  // namespace

namespace chess {
GameInfo gameInfo() {
    return {"chess", "Schach", "3D-Brett · Computergegner · Netzwerkspiel",
            [] { return std::unique_ptr<GameModule>(new ChessModule); }};
}
}  // namespace chess
