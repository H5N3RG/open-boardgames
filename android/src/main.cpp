// 3D Schach – Hauptprogramm: Bildschirme, Spielablauf, HUD, Netzwerk- und KI-Anbindung.
#include <algorithm>
#include <cstring>
#include <cmath>
#include <csignal>
#include <ctime>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>
#include <unistd.h>

#include "ai.hpp"
#include "audio.hpp"
#include "chess.hpp"
#include "gui.hpp"
#include "net.hpp"
#include "raylib.h"
#include "render.hpp"
#include "rlgl.h"
#include "settings.hpp"
#ifdef __ANDROID__
#include "bgservice.hpp"
#include "syskb.hpp"
#endif

using namespace chess;
namespace fs = std::filesystem;

namespace {

enum class Screen { Main, NewGame, Network, Settings, Help, Hosting, Joining, Game };
enum class Popup { None, Pause, Promotion, GameOver, DrawOffer, Message, Chat };
enum class Mode { Local = 0, Computer = 1, Network = 2 };

// Button-IDs
enum {
    B_PLAY = 1, B_NETWORK, B_SETTINGS, B_HELP, B_QUIT, B_START, B_BACK, B_HOST, B_JOIN, B_CANCEL,
    B_RESUME, B_UNDO, B_DRAW, B_RESIGN, B_FLIP, B_MAINMENU, B_SAVE_PGN, B_REMATCH, B_VIEW,
    B_ACCEPT, B_DECLINE, B_OK, B_TAB0, B_TAB1, B_TAB2,
    C_MODE, C_COLOR, C_LEVEL, C_TIME, C_BOARD, C_PIECES, C_ANIM,
    T_FULLSCREEN, T_VSYNC, T_MSAA, T_REFLECT, T_SHADOW, T_ROTATE, T_LEGAL, T_COORDS, T_MOVELIST,
    S_ALPHA, S_VOLUME, F_NAME, F_PORT, F_HOST,
    B_PROMO = 100,
};

const float ANIM_DURATION[4] = {0.6f, 0.36f, 0.2f, 0.0f};

std::string findAssetDir() {
#ifdef __ANDROID__
    // APK-Assets werden von raylib ueber den AAssetManager mit relativen
    // Pfaden ("models/king.glb") geladen; assetJoin() haengt sie ohne '/' an.
    return "";
#else
    std::vector<fs::path> candidates;
    if (const char* e = std::getenv("CHESS3D_DATA")) candidates.emplace_back(e);
    std::error_code ec;
    fs::path exe = fs::read_symlink("/proc/self/exe", ec);
    if (!ec) {
        fs::path d = exe.parent_path();
        candidates.push_back(d / "../share/chess3d");
        candidates.push_back(d / "assets");
        candidates.push_back(d / "../assets");
    }
    candidates.emplace_back("assets");
    for (auto& c : candidates)
        if (fs::exists(c / "models/king.glb")) return fs::weakly_canonical(c).string();
    return "assets";
#endif
}

// Wie findAssetDir, aber ohne fuehrenden '/' bei leerem dir (Android).
std::string assetJoin(const std::string& dir, const std::string& rest) {
    return dir.empty() ? rest : dir + "/" + rest;
}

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

struct Toast {
    std::string text;
    double time;
    Color color;
};

class App {
public:
    void run();
    // Entwicklerhilfe: Szene aufbauen, Screenshot speichern, beenden
    std::string shotFile, shotScene;
    int shotFrames = 90;

private:
    Settings cfg;
    Scene scene;
    std::string assetDir;
    Screen screen = Screen::Main;
    Screen settingsReturn = Screen::Main;
    Popup popup = Popup::None;
    Popup popupBeforeSettings = Popup::None;
    std::string msgTitle, msgText;
    int settingsTab = 0;
    bool quit = false;
    std::vector<Toast> toasts;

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

    // Netzwerk
    net::Connection conn;
    std::string portStr;
    std::vector<std::string> localAddrs;
    bool helloSent = false;
    double netTimer = 0, lastPing = 0;
#ifdef __ANDROID__
    double bgGraceUntil = 0;  // Stall-Watchdog-Karenz nach Hintergrundphase
    bool inBgGrace() const { return GetTime() < bgGraceUntil; }
#endif
    bool rematchRequested = false, rematchOffered = false;
    std::string chatText;

    // --- Ablauf
    void initWindow();
    void update(float dt);
    void drawFrame();
    void updateDemo(float dt);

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
    void hostGame();
    void joinGame();
    void pollNetwork(float dt);
    void handleNetLine(const std::string& line);
    void netLost(const std::string& why);

    // --- GUI
    void runMenus();
    void runPopups();
    void drawHud();
#ifdef __ANDROID__
    Rectangle hudBurgerRect() const;  // Menue-Knopf waehrend der Partie (HUD)
    void drawBurgerButton(Rectangle r);  // ☰-Knopf im Popup-Stil
    void drawHudPortrait(float Uh);   // kompakter HUD im Hochformat
#endif
    void drawToasts();
    void toast(const std::string& s, Color c = gui::col::TEXT) { toasts.push_back({s, GetTime(), c}); }
    void message(const std::string& title, const std::string& text) {
        msgTitle = title;
        msgText = text;
        popup = Popup::Message;
    }
    void applyDisplaySettings(int changed);
    void setupShotScene();
};

// ================================================================ Setup

void App::initWindow() {
    unsigned flags = 0;
#ifndef __ANDROID__
    flags |= FLAG_WINDOW_RESIZABLE;
#endif
    if (cfg.msaa) flags |= FLAG_MSAA_4X_HINT;
    if (!shotFile.empty()) flags |= FLAG_WINDOW_HIDDEN;
    if (cfg.vsync) flags |= FLAG_VSYNC_HINT;
    SetConfigFlags(flags);
    SetTraceLogLevel(LOG_WARNING);
    InitWindow(1280, 800, "3D Schach");
#ifndef __ANDROID__
    SetWindowMinSize(800, 560);
    SetExitKey(KEY_NULL);
    SetTargetFPS(cfg.vsync ? 0 : 240);
    Image icon = LoadImage(assetJoin(assetDir, "icon.png").c_str());
    if (icon.data) {
        ImageFormat(&icon, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
        SetWindowIcon(icon);
        UnloadImage(icon);
    }
    if (cfg.fullscreen && shotFile.empty()) ToggleBorderlessWindowed();
#else
    // Android: Fenstergroesse kommt vom System (Vollbild); kein Icon, kein
    // Borderless-Umschalten. ExitKey bleibt Standard (Zurueck-Taste frisst raylib).
    SetTargetFPS(cfg.vsync ? 0 : 240);
#endif
}

void App::run() {
    std::signal(SIGPIPE, SIG_IGN);
    cfg.load();
#ifdef __ANDROID__
    bgservice::reset();  // kein stale Worker/Service aus vorheriger Instanz
#endif
    portStr = std::to_string(cfg.port);
    assetDir = findAssetDir();
    initWindow();
    sfx::init();
    sfx::setVolume(cfg.volume);
    gui::init(assetJoin(assetDir, "fonts/DejaVuSans-Bold.ttf"));
    gui::setPanelAlpha(cfg.uiAlpha);
#ifdef __ANDROID__
    if (std::string note = syskb::startupNote(); !note.empty()) toast(note, {255, 200, 90, 255});
#endif
    if (!scene.init(assetDir)) {
        TraceLog(LOG_ERROR, "Assets nicht gefunden in %s", assetDir.c_str());
        message("Fehler", "3D-Modelle nicht gefunden: " + assetDir);
    }
    scene.setOrbit(true);
    demo.reset();
    if (!shotFile.empty()) setupShotScene();

    int frameNo = 0;
    while (!WindowShouldClose() && !quit) {
        float dt = std::min(GetFrameTime(), 0.1f);
        gui::beginFrame();
        update(dt);
        BeginDrawing();
        ClearBackground({0, 0, 0, 255});
        drawFrame();
        if (!shotFile.empty() && ++frameNo == shotFrames) {
            rlDrawRenderBatchActive();  // ausstehende 2D-Geometrie zuerst zeichnen
            Image img = LoadImageFromScreen();
            ExportImage(img, shotFile.c_str());
            UnloadImage(img);
            quit = true;
        }
        EndDrawing();
    }
    aiJob.cancel();
    conn.close();
#ifdef __ANDROID__
    bgservice::setActive(false);
#endif
    cfg.save();
    scene.shutdown();
    gui::shutdown();
    sfx::shutdown();
    CloseWindow();
}

// ================================================================ Update

void App::update(float dt) {
#ifdef __ANDROID__
    // Hintergrund-Karenz: Raylib blockiert im Hintergrund (keine Frames);
    // bei Rückkehr (>5s Wandzeit-Lücke) bekommen Stall-Watchdogs 12s zum
    // Resync (PING kommt ca. alle 2s), statt die Partie sofort zu beenden.
    // Uhren sind von sich aus sicher (dt gedeckelt, MOVE resynct Stand).
    {
        using wclock = std::chrono::steady_clock;
        static auto lastWall = wclock::now();
        auto now = wclock::now();
        double gap = std::chrono::duration<double>(now - lastWall).count();
        lastWall = now;
        if (gap > 5.0 && mode == Mode::Network && conn.state() == net::Connection::State::Connected) {
            bgGraceUntil = GetTime() + 12.0;
            toast("Zurück im Spiel – Verbindung wird geprüft …", {200, 230, 255, 255});
        }
    }
#endif
    pollNetwork(dt);
#ifdef __ANDROID__
    // Service nur bei aktiver Netzwerkpartie (inkl. Lobby-Aufbau);
    // sonst laeuft keine Notification.
    bgservice::noteFrame();
    bgservice::setActive(mode == Mode::Network &&
                         (inGame || screen == Screen::Hosting || screen == Screen::Joining) &&
                         conn.state() != net::Connection::State::Idle,
                         &conn);
#endif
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
        bool paused = mode != Mode::Network && popup != Popup::None;
        if (timed && !game.over() && !game.moves.empty() && !paused) {
            int s = game.pos.side;
            clock[s] -= dt;
            if (mode != Mode::Network) {
                if (clock[s] <= 0) timeoutFor(s);
            } else if (s == localColor && clock[s] <= 0) {
                conn.send(std::string("TIMEOUT ") + (s == SIDE_WHITE ? "w" : "b"));
                timeoutFor(s);
            } else if (s != localColor && clock[s] < -3.0) {
                // Gegner meldet sich nicht trotz abgelaufener Zeit
                conn.send(std::string("TIMEOUT ") + (s == SIDE_WHITE ? "w" : "b"));
                timeoutFor(s);
            }
        }
    }

    bool camInput = screen == Screen::Game && popup == Popup::None;
    scene.update(dt, camInput);

    if (screen == Screen::Game && popup == Popup::None) {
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

void App::updateDemo(float dt) {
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

void App::startGame(Mode m, int humanColor, int tc, int baseMs, int incMs) {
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
        names[SIDE_WHITE] = "Weiß";
        names[SIDE_BLACK] = "Schwarz";
        localColor = SIDE_WHITE;
    } else if (m == Mode::Computer) {
        names[localColor] = cfg.playerName;
        names[localColor ^ 1] = std::string("Computer (") + ai::LEVELS[aiLevel].name + ")";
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

void App::leaveGame() {
    aiJob.cancel();
    if (mode == Mode::Network) conn.close();
    inGame = false;
    screen = Screen::Main;
    popup = Popup::None;
    scene.clearAnimations();
    scene.setOrbit(true);
    scene.resetCamera();
}

int App::bottomColor() const {
    // Seite, die der Kamera zugewandt ist
    return scene.facingColor();
}

bool App::humanToMove() const {
    if (!inGame || game.over()) return false;
    if (mode == Mode::Local) return true;
    return game.pos.side == localColor;
}

void App::refreshHighlights() {
    hl.selected = selected;
    hl.targets = selMoves;
    hl.lastFrom = hl.lastTo = -1;
    if (!game.moves.empty()) {
        hl.lastFrom = game.moves.back().from;
        hl.lastTo = game.moves.back().to;
    }
    hl.checkSq = game.pos.inCheck() ? game.pos.kingSq[game.pos.side] : -1;
}

void App::select(int sq) {
    selected = sq;
    selMoves.clear();
    if (sq >= 0)
        for (const Move& m : game.legal())
            if (m.from == sq) selMoves.push_back(m);
    refreshHighlights();
}

void App::handleBoardInput() {
    hl.hover = -1;
    if (popup != Popup::None || gui::mouseOverUi()) return;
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

void App::tryMove(int from, int to) {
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

void App::doMove(const Move& m, bool fromRemote, double remoteClock) {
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
        conn.send(buf);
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

void App::onGameOver() {
    aiJob.cancel();
    selected = -1;
    selMoves.clear();
    refreshHighlights();
    popup = Popup::GameOver;
    sfx::play(sfx::GAME_END);
}

void App::undoMove() {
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

void App::resign() {
    if (game.over()) return;
    int loser = mode == Mode::Local ? game.pos.side : localColor;
    if (mode == Mode::Network) conn.send("RESIGN");
    game.finish(loser == SIDE_WHITE ? Result::BlackWins : Result::WhiteWins, Reason::Resignation);
    onGameOver();
}

void App::timeoutFor(int color) {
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

void App::savePgn() {
#ifdef __ANDROID__
    // Kein HOME auf Android: interner Speicher (siehe Settings::configDir).
    fs::path dir = fs::path(Settings::configDir()) / "partien";
#else
    const char* home = std::getenv("HOME");
    fs::path dir = fs::path(home ? home : ".") / "chess3d-partien";
#endif
    std::error_code ec;
    fs::create_directories(dir, ec);
    char name[64];
    std::time_t now = std::time(nullptr);
    std::strftime(name, sizeof name, "partie-%Y%m%d-%H%M%S.pgn", std::localtime(&now));
    std::ofstream o(dir / name);
    o << game.pgn(names[SIDE_WHITE], names[SIDE_BLACK]);
    if (o) toast("Gespeichert: " + (dir / name).string(), gui::col::GOOD);
    else toast("Speichern fehlgeschlagen", gui::col::WARN);
}

// ================================================================ Netzwerk

void App::hostGame() {
    cfg.port = std::clamp(std::atoi(portStr.c_str()), 1, 65535);
    portStr = std::to_string(cfg.port);
    cfg.save();
    if (!conn.host(cfg.port)) {
        message("Fehler", conn.error());
        return;
    }
    localAddrs = net::Connection::localAddresses();
    helloSent = false;
    netTimer = 0;
    screen = Screen::Hosting;
}

void App::joinGame() {
    cfg.port = std::clamp(std::atoi(portStr.c_str()), 1, 65535);
    portStr = std::to_string(cfg.port);
    cfg.save();
    if (!conn.connect(cfg.lastHost, cfg.port)) {
        message("Verbindung fehlgeschlagen", conn.error());
        return;
    }
    helloSent = false;
    netTimer = 0;
    screen = Screen::Joining;
}

void App::netLost(const std::string& why) {
    conn.close();
    if (inGame && mode == Mode::Network) {
        if (!game.over()) {
            game.finish(localColor == SIDE_WHITE ? Result::WhiteWins : Result::BlackWins, Reason::Abandoned);
            onGameOver();
        }
        toast(why, gui::col::WARN);
        rematchOffered = rematchRequested = false;
    } else {
        screen = Screen::Network;
        message("Netzwerk", why);
    }
}

void App::pollNetwork(float dt) {
    auto st = conn.state();
    if (st == net::Connection::State::Idle) return;
    conn.poll();
    st = conn.state();
    netTimer += dt;

    if (st == net::Connection::State::Failed || st == net::Connection::State::Closed) {
        std::string line;
        while (conn.nextLine(line)) handleNetLine(line);  // letzte Nachrichten (z.B. BYE) verarbeiten
        if (conn.state() != net::Connection::State::Idle)
            netLost(conn.error().empty() ? "Verbindung beendet" : conn.error());
        return;
    }
    if (screen == Screen::Joining) {
        if (st == net::Connection::State::Connected && !helloSent) {
            conn.send("HELLO " + std::to_string(net::PROTOCOL_VERSION) + " " + cfg.playerName);
            helloSent = true;
        }
        if (netTimer > 12) {
#ifdef __ANDROID__
            if (inBgGrace()) return;  // gerade zurückgekehrt: Resync abwarten
#endif
            netLost("Zeitüberschreitung beim Verbinden");
            return;
        }
    }
    if (st != net::Connection::State::Connected) return;

    std::string line;
    while (conn.nextLine(line)) handleNetLine(line);

    if (inGame && mode == Mode::Network && conn.state() == net::Connection::State::Connected) {
        if (GetTime() - lastPing > 2.0) {
            conn.send("PING");
            lastPing = GetTime();
        }
        // Hintergrund-Karenz: direkt nach App-Rückkehr nicht sofort aufgeben.
        if (conn.secondsSinceReceive() > 15
#ifdef __ANDROID__
            && !inBgGrace()
#endif
        )
            netLost("Gegner antwortet nicht mehr");
    }
}

void App::handleNetLine(const std::string& line) {
    std::istringstream in(line);
    std::string cmd;
    in >> cmd;
    auto rest = [&]() {
        std::string r;
        std::getline(in, r);
        if (!r.empty() && r[0] == ' ') r.erase(0, 1);
        return r.substr(0, 40);
    };

    if (screen == Screen::Hosting && cmd == "HELLO") {
        int ver = 0;
        in >> ver;
        std::string name = rest();
        if (ver != net::PROTOCOL_VERSION) {
            conn.send("ERROR Inkompatible Version");
            netLost("Gegner nutzt eine inkompatible Version");
            return;
        }
        int hostColor = cfg.colorChoice == 2 ? int(std::random_device{}() & 1) : cfg.colorChoice;
        const TimeControl& tc = TIME_CONTROLS[cfg.timeControl];
        conn.send("WELCOME " + std::to_string(net::PROTOCOL_VERSION) + " " + (hostColor == SIDE_WHITE ? "w" : "b") +
                  " " + std::to_string(tc.baseSec * 1000) + " " + std::to_string(tc.incSec * 1000) + " " +
                  cfg.playerName);
        startGame(Mode::Network, hostColor, 0, tc.baseSec * 1000, tc.incSec * 1000);
        names[localColor] = cfg.playerName;
        names[localColor ^ 1] = name.empty() ? "Gast" : name;
        return;
    }
    if (screen == Screen::Joining && cmd == "WELCOME") {
        int ver = 0, base = 0, inc = 0;
        std::string hc;
        in >> ver >> hc >> base >> inc;
        std::string name = rest();
        if (ver != net::PROTOCOL_VERSION) {
            netLost("Host nutzt eine inkompatible Version");
            return;
        }
        int hostColor = hc == "b" ? SIDE_BLACK : SIDE_WHITE;
        startGame(Mode::Network, hostColor ^ 1, 0, base, inc);
        names[localColor] = cfg.playerName;
        names[localColor ^ 1] = name.empty() ? "Host" : name;
        return;
    }
    if (cmd == "ERROR") {
        netLost("Gegenseite: " + rest());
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
            conn.send("ERROR Ungültiger Zug");
            netLost("Ungültiger Zug vom Gegner empfangen");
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
        toast(names[localColor ^ 1] + " lehnt das Remis ab", gui::col::DIM);
    } else if (cmd == "TIMEOUT") {
        std::string c;
        in >> c;
        timeoutFor(c == "w" ? SIDE_WHITE : SIDE_BLACK);
    } else if (cmd == "REMATCH") {
        if (rematchRequested) {
            startGame(Mode::Network, localColor ^ 1, 0, int(baseTime * 1000), int(increment * 1000));
        } else {
            rematchOffered = true;
            toast(names[localColor ^ 1] + " möchte eine Revanche", gui::col::FOCUS);
            sfx::play(sfx::NOTIFY);
        }
    } else if (cmd == "CHAT") {
        toast(names[localColor ^ 1] + ": " + rest(), {170, 210, 255, 255});
        sfx::play(sfx::NOTIFY);
    } else if (cmd == "BYE") {
        netLost(names[localColor ^ 1] + " hat das Spiel verlassen");
    }
}

// ================================================================ Darstellung & Menues

void App::drawFrame() {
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
    Settings view = cfg;
    if (!inGame) view.showLegal = false;
    scene.draw(shown, h, view);

    if (inGame) drawHud();
    Popup before = popup;
    if (popup == Popup::None || popup == Popup::Chat) runMenus();
    // ein im selben Frame geoeffnetes Popup erst ab dem naechsten Frame bedienen,
    // sonst wuerde dieselbe Esc-/Enter-Taste es sofort wieder schliessen
    if (popup == before) runPopups();
    drawToasts();
}

void App::applyDisplaySettings(int changed) {
    switch (changed) {
        case T_FULLSCREEN: ToggleBorderlessWindowed(); break;
        case T_VSYNC:
            if (cfg.vsync) { SetWindowState(FLAG_VSYNC_HINT); SetTargetFPS(0); }
            else { ClearWindowState(FLAG_VSYNC_HINT); SetTargetFPS(240); }
            break;
        case T_MSAA: toast("Kantenglättung wirkt nach einem Neustart", gui::col::DIM); break;
        case S_ALPHA: gui::setPanelAlpha(cfg.uiAlpha); break;
        case S_VOLUME: sfx::setVolume(cfg.volume); sfx::play(sfx::MOVE); break;
        default: break;
    }
}

void App::runMenus() {
    using gui::Menu;
    switch (screen) {
        case Screen::Main: {
            Menu m("main");
            m.title("3D Schach")
                .label(std::string("Version ") + CHESS3D_VERSION, gui::col::DIM, 18)
                .space(10)
                .button(B_PLAY, "Spielen")
                .button(B_NETWORK, "Netzwerkspiel")
                .button(B_SETTINGS, "Einstellungen")
                .button(B_HELP, "Steuerung")
                .button(B_QUIT, "Beenden")
                .width(420);
            switch (m.run()) {
                case B_PLAY: screen = Screen::NewGame; break;
                case B_NETWORK: screen = Screen::Network; break;
                case B_SETTINGS: settingsReturn = Screen::Main; screen = Screen::Settings; break;
                case B_HELP: screen = Screen::Help; break;
                case B_QUIT: quit = true; break;
                case gui::BACK: break;
            }
            break;
        }
        case Screen::NewGame: {
            std::vector<std::string> levels, tcs;
            for (int i = 0; i < ai::LEVEL_COUNT; i++) levels.push_back(ai::LEVELS[i].name);
            for (int i = 0; i < TIME_CONTROL_COUNT; i++) tcs.push_back(TIME_CONTROLS[i].name);
            int modeIdx = cfg.mode;
            Menu m("newgame");
            m.title("Neues Spiel")
                .choice(C_MODE, "Spielmodus", {"Zwei Spieler (lokal)", "Gegen Computer"}, &modeIdx);
            if (modeIdx == 1) {
                m.choice(C_COLOR, "Deine Farbe", {"Weiß", "Schwarz", "Zufall"}, &cfg.colorChoice)
                    .choice(C_LEVEL, "Spielstärke", levels, &cfg.aiLevel);
            }
            m.choice(C_TIME, "Bedenkzeit", tcs, &cfg.timeControl)
                .space(8)
                .button(B_START, "Partie starten")
                .button(B_BACK, "Zurück")
                .width(560);
            int r = m.run();
            cfg.mode = modeIdx;
            if (r == B_START) {
                cfg.save();
                startGame(cfg.mode == 0 ? Mode::Local : Mode::Computer, cfg.mode == 0 ? SIDE_WHITE : cfg.colorChoice,
                          cfg.timeControl);
            } else if (r == B_BACK || r == gui::BACK) {
                screen = Screen::Main;
            }
            break;
        }
        case Screen::Network: {
            std::vector<std::string> tcs;
            for (int i = 0; i < TIME_CONTROL_COUNT; i++) tcs.push_back(TIME_CONTROLS[i].name);
            Menu m("network");
            m.title("Netzwerkspiel")
                .textField(F_NAME, "Dein Name", &cfg.playerName, 20)
                .textField(F_PORT, "Port", &portStr, 5, true)
                .space(6)
                .label("Spiel eröffnen", gui::col::FOCUS, 22)
                .choice(C_COLOR, "Deine Farbe", {"Weiß", "Schwarz", "Zufall"}, &cfg.colorChoice)
                .choice(C_TIME, "Bedenkzeit", tcs, &cfg.timeControl)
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
            else if (r == B_BACK || r == gui::BACK) { cfg.save(); screen = Screen::Main; }
            break;
        }
        case Screen::Hosting: {
            std::string dots(1 + int(GetTime() * 2) % 3, '.');
            std::string addrs;
            for (auto& a : localAddrs) addrs += (addrs.empty() ? "" : ",  ") + a;
            if (addrs.empty()) addrs = "keine Netzwerkadresse gefunden";
            Menu m("hosting");
            m.title("Warte auf Gegner" + dots)
                .label("Port " + std::to_string(cfg.port) + "  ·  " + TIME_CONTROLS[cfg.timeControl].name)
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
            Menu m("joining");
            m.title("Verbinde" + dots)
                .label(cfg.lastHost + ":" + std::to_string(cfg.port))
                .space(8)
                .button(B_CANCEL, "Abbrechen")
                .width(480);
            int r = m.run();
            if (r == B_CANCEL || r == gui::BACK) { conn.close(); screen = Screen::Network; }
            break;
        }
        case Screen::Settings: {
            std::vector<std::string> boards, pieces;
            for (int i = 0; i < BOARD_THEME_COUNT; i++) boards.push_back(BOARD_THEMES[i].name);
            for (int i = 0; i < PIECE_THEME_COUNT; i++) pieces.push_back(PIECE_THEMES[i].name);
            const char* tabs[] = {"Grafik", "Spiel", "Ton"};
            Menu m("settings");
            m.title("Einstellungen");
            for (int i = 0; i < 3; i++)
                m.button(B_TAB0 + i, i == settingsTab ? std::string("• ") + tabs[i] + " •" : tabs[i],
                         true, i > 0, 22);
            m.space(4);
            if (settingsTab == 0) {
                m.toggle(T_FULLSCREEN, "Vollbild", &cfg.fullscreen)
                    .toggle(T_VSYNC, "V-Sync", &cfg.vsync)
                    .toggle(T_MSAA, "Kantenglättung", &cfg.msaa)
                    .choice(C_BOARD, "Brett", boards, &cfg.boardTheme)
                    .choice(C_PIECES, "Figuren", pieces, &cfg.pieceTheme)
                    .toggle(T_REFLECT, "Spiegelungen", &cfg.reflections)
                    .toggle(T_SHADOW, "Schatten", &cfg.shadows)
                    .slider(S_ALPHA, "Menü-Deckkraft", &cfg.uiAlpha, 0.2f, 0.95f, 0.05f);
            } else if (settingsTab == 1) {
                m.toggle(T_ROTATE, "Brett zum Spieler drehen", &cfg.autoRotate)
                    .toggle(T_LEGAL, "Mögliche Züge zeigen", &cfg.showLegal)
                    .toggle(T_COORDS, "Koordinaten", &cfg.showCoords)
                    .toggle(T_MOVELIST, "Zugliste", &cfg.showMoveList)
                    .choice(C_ANIM, "Animationen", {"Langsam", "Normal", "Schnell", "Aus"}, &cfg.animSpeed);
            } else {
                m.slider(S_VOLUME, "Lautstärke", &cfg.volume, 0.0f, 1.0f, 0.05f);
            }
            m.space(8).button(B_BACK, "Zurück").width(640);
            int r = m.run();
            if (r >= B_TAB0 && r <= B_TAB2) settingsTab = r - B_TAB0;
            else if (r == B_BACK || r == gui::BACK) {
                cfg.save();
                screen = settingsReturn;
                if (screen == Screen::Game) popup = popupBeforeSettings;
            } else if (r != gui::NONE) {
                applyDisplaySettings(r);
            }
            break;
        }
        case Screen::Help: {
            Menu m("help");
            m.title("Steuerung")
                .label("Linksklick: Figur wählen, dann Zielfeld klicken", gui::col::TEXT, 20)
                .label("…oder Figur mit gedrückter Maustaste ziehen", gui::col::TEXT, 20)
                .label("Rechte/mittlere Maustaste, Pfeiltasten, WASD: Kamera drehen", gui::col::TEXT, 20)
                .label("Mausrad / Bild↑↓: Zoomen    C: Kamera zurücksetzen", gui::col::TEXT, 20)
                .label("F: Brett drehen    M: Zugliste ein/aus", gui::col::TEXT, 20)
                .label("U oder Strg+Z: Zug zurücknehmen (lokal & gegen Computer)", gui::col::TEXT, 20)
                .label("Enter / T: Chat im Netzwerkspiel    Esc: Menü", gui::col::TEXT, 20)
                .space(6)
                .label("Netzwerk: Ein Spieler eröffnet (Host), der andere verbindet sich", gui::col::DIM, 18)
                .label("mit dessen IP-Adresse. Standard-Port ist 5555 (TCP).", gui::col::DIM, 18)
                .space(8)
                .button(B_BACK, "Zurück")
                .width(700);
            int r = m.run();
            if (r == B_BACK || r == gui::BACK) screen = Screen::Main;
            break;
        }
        case Screen::Game:
            if (popup == Popup::None && IsKeyPressed(KEY_ESCAPE))
                popup = game.over() ? Popup::GameOver : Popup::Pause;
#ifdef __ANDROID__
            // Menue-Knopf (Touch) + System-Zurueck (Back-als-ESC-Patch):
            // waehrend der Partie erreichbares Pause-Menue.
            if (popup == Popup::None && IsMouseButtonPressed(MOUSE_BUTTON_LEFT) &&
                CheckCollisionPointRec(GetMousePosition(), hudBurgerRect()))
                popup = game.over() ? Popup::GameOver : Popup::Pause;
#endif
            break;
    }
}

void App::runPopups() {
    using gui::Menu;
    switch (popup) {
        case Popup::None: break;
        case Popup::Pause: {
            bool net = mode == Mode::Network;
            Menu m("pause");
            m.title("Pause")
                .button(B_RESUME, "Weiterspielen")
                .button(B_UNDO, "Zug zurücknehmen", !net && !game.moves.empty())
                .button(B_DRAW, net ? "Remis anbieten" : "Remis vereinbaren", !game.over() && mode != Mode::Computer)
                .button(B_RESIGN, "Aufgeben", !game.over())
                .button(B_FLIP, "Brett drehen")
                .button(B_SAVE_PGN, "Partie speichern (PGN)", !game.moves.empty())
                .button(B_SETTINGS, "Einstellungen")
                .button(B_MAINMENU, net ? "Spiel verlassen" : "Hauptmenü")
                .width(440);
            switch (m.run()) {
                case B_RESUME:
                case gui::BACK: popup = Popup::None; break;
                case B_UNDO: popup = Popup::None; undoMove(); break;
                case B_DRAW:
                    popup = Popup::None;
                    if (net) {
                        conn.send("DRAW_OFFER");
                        toast("Remis angeboten", gui::col::DIM);
                    } else {
                        game.finish(Result::Draw, Reason::Agreement);
                        onGameOver();
                    }
                    break;
                case B_RESIGN: popup = Popup::None; resign(); break;
                case B_FLIP: popup = Popup::None; scene.setViewSide(bottomColor() ^ 1); break;
                case B_SAVE_PGN: savePgn(); break;
                case B_SETTINGS:
                    popupBeforeSettings = Popup::Pause;
                    popup = Popup::None;
                    settingsReturn = Screen::Game;
                    screen = Screen::Settings;
                    break;
                case B_MAINMENU: leaveGame(); break;
            }
            break;
        }
        case Popup::Promotion: {
            int color = game.pos.side;
            Menu m("promo");
            m.title("Umwandlung");
            const int types[4] = {QUEEN, ROOK, BISHOP, KNIGHT};
            const char* label[4] = {"Dame", "Turm", "Läufer", "Springer"};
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
            std::string headline = reasonText(game.reason);
            std::string sub = resultText(game.result);
            Color subColor = gui::col::TEXT;
            if (mode != Mode::Local && game.result != Result::Draw) {
                bool won = (game.result == Result::WhiteWins) == (localColor == SIDE_WHITE);
                sub = won ? "Du hast gewonnen!" : "Du hast verloren.";
                subColor = won ? gui::col::GOOD : gui::col::WARN;
            }
            bool net = mode == Mode::Network;
            bool connected = conn.state() == net::Connection::State::Connected;
            std::string rematch = !net ? "Neue Partie" : rematchOffered ? "Revanche annehmen"
                                : rematchRequested ? "Revanche angefragt…" : "Revanche anbieten";
            Menu m("gameover");
            m.title(headline + "!")
                .label(sub, subColor, 30)
                .label(std::to_string((game.moves.size() + 1) / 2) + " Züge", gui::col::DIM, 18)
                .space(8)
                .button(B_REMATCH, rematch, !net || (connected && !rematchRequested))
                .button(B_VIEW, "Brett ansehen")
                .button(B_SAVE_PGN, "Partie speichern (PGN)")
                .button(B_MAINMENU, "Hauptmenü")
                .width(480);
            switch (m.run()) {
                case B_REMATCH:
                    if (!net) {
                        startGame(mode, mode == Mode::Computer ? localColor : SIDE_WHITE, 0, int(baseTime * 1000),
                                  int(increment * 1000));
                    } else {
                        conn.send("REMATCH");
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
            m.title("Remisangebot")
                .label(names[localColor ^ 1] + " bietet Remis an.")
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
        case Popup::Message: {
            Menu m("message");
            m.title(msgTitle).label(msgText, gui::col::TEXT, 20).space(8).button(B_OK, "OK").width(480);
            int r = m.run();
            if (r == B_OK || r == gui::BACK) popup = Popup::None;
            break;
        }
        case Popup::Chat: {
            const float U = gui::u();
#ifdef __ANDROID__
            syskb::sync("chat", chatText, 120, false, "Nachricht");
            if (syskb::donePressed() && !chatText.empty()) {
                conn.send("CHAT " + chatText);
                toast(cfg.playerName + ": " + chatText, {200, 230, 255, 255});
                popup = Popup::None;
                syskb::hide();
                break;
            }
#endif
            int ch;
            while ((ch = GetCharPressed()) > 0)
                if (chatText.size() < 120 && ch >= 32) {
                    int len;
                    const char* s = CodepointToUTF8(ch, &len);
                    chatText.append(s, len);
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
                    toast(cfg.playerName + ": " + chatText, {200, 230, 255, 255});
                }
                popup = Popup::None;
#ifdef __ANDROID__
                syskb::hide();
#endif
            } else if (IsKeyPressed(KEY_ESCAPE)) {
                popup = Popup::None;
#ifdef __ANDROID__
                syskb::hide();
#endif
            }
            break;
        }
    }
}

void App::drawHud() {
    const float U = gui::u();
    const int W = GetScreenWidth(), H = GetScreenHeight();
#ifdef __ANDROID__
    // Hochformat: U (hoehenbasiert) wuerde Boxen ueber den Rand treiben;
    // kompakter breitenbasierter Layout stattdessen.
    if (H > W) {
        drawHudPortrait(std::max((float)W / 720.0f, 1.0f));
        return;
    }
#endif
    int bottom = bottomColor();

    // Spielerkaesten: unten die zugewandte Farbe, oben die andere
    auto playerBox = [&](int color, float y) {
        float w = 330 * U, h = 74 * U, x = 18 * U;
        bool active = !game.over() && game.pos.side == color;
        gui::box({x, y, w, h}, 1, active);
        std::string name = std::string(color == SIDE_WHITE ? "○ " : "● ") + names[color];
        gui::text(name, x + 16 * U, y + 9 * U, 22, active ? gui::col::FOCUS : gui::col::TEXT);
        if (timed) {
            std::string c = formatClock(clock[color]);
            Color cc = clock[color] < 20 ? gui::col::WARN : active ? gui::col::FOCUS : gui::col::TEXT;
            Vector2 cm = gui::measure(c, 26);
            gui::text(c, x + w - cm.x - 16 * U, y + 7 * U, 26, cc);
        }
        // von dieser Farbe geschlagene Figuren des Gegners
        std::string caps;
        for (int t : game.capturedOf(color ^ 1)) caps += pieceGlyph(t, color ^ 1);
        int bal = game.materialBalance() * (color == SIDE_WHITE ? 1 : -1);
        if (bal > 0) caps += "  +" + std::to_string(bal);
        gui::text(caps, x + 16 * U, y + 40 * U, 20, gui::col::DIM);
    };
    playerBox(bottom ^ 1, 18 * U);
    playerBox(bottom, H - 92 * U);

    // Status in der Mitte oben
    std::string status;
    Color sc = gui::col::TEXT;
    if (game.over()) {
        status = std::string(resultText(game.result)) + " – " + reasonText(game.reason);
        sc = gui::col::FOCUS;
    } else if (mode == Mode::Computer && game.pos.side != localColor) {
        status = "Computer denkt nach" + std::string(1 + int(GetTime() * 3) % 3, '.');
    } else if (mode == Mode::Network && game.pos.side != localColor) {
        status = names[localColor ^ 1] + " ist am Zug";
    } else {
        status = mode == Mode::Local ? std::string(game.pos.side == SIDE_WHITE ? "Weiß" : "Schwarz") + " am Zug"
                                     : "Du bist am Zug";
    }
    if (!game.over() && game.pos.inCheck()) {
        status += "  –  Schach!";
        sc = gui::col::WARN;
    }
    Vector2 sm = gui::measure(status, 24);
    Rectangle sr = {(W - sm.x) / 2 - 22 * U, 18 * U, sm.x + 44 * U, sm.y + 18 * U};
    gui::box(sr);
    gui::text(status, sr.x + 22 * U, sr.y + 9 * U, 24, sc);

    // Zugliste rechts
    if (cfg.showMoveList) {
        float w = 250 * U, x = W - w - 18 * U, y = 18 * U;
#ifdef __ANDROID__
        // Platz fuer den Menue-Knopf oben rechts lassen.
        y = hudBurgerRect().y + hudBurgerRect().height + 8 * U;
#endif
        int rowsMax = std::max(4, int((H - 160 * U) / (26 * U)) - 2);
        int total = int(game.san.size() + 1) / 2;
        int first = std::max(0, total - rowsMax);
        int shown = total - first;
        float h = (52 + std::max(1, shown) * 26) * U;
        gui::box({x, y, w, h});
        gui::text("Züge", x + 16 * U, y + 10 * U, 22, gui::col::FOCUS);
        for (int i = 0; i < shown; i++) {
            int n = first + i;
            float ry = y + (44 + i * 26) * U;
            gui::text(std::to_string(n + 1) + ".", x + 16 * U, ry, 19, gui::col::DIM);
            gui::text(figurine(game.san[n * 2]), x + 62 * U, ry, 19, gui::col::TEXT);
            if (size_t(n * 2 + 1) < game.san.size())
                gui::text(figurine(game.san[n * 2 + 1]), x + 150 * U, ry, 19, gui::col::TEXT);
        }
        if (total == 0) gui::text("–", x + 16 * U, y + 44 * U, 19, gui::col::DIM);
    }

    // Hinweis unten rechts entfaellt mobil (Desktop-Tastenkuerzel "Esc"/"Rechte
    // Maustaste" gibt es auf Touch-Geraeten nicht); stattdessen Menue-Knopf.
#ifdef __ANDROID__
    drawBurgerButton(hudBurgerRect());
#endif
}

#ifdef __ANDROID__
Rectangle App::hudBurgerRect() const {
    const int W = GetScreenWidth(), H = GetScreenHeight();
    // Querformat: bisherige Skalierung; Hochformat: breitenbasiert mit Untergrenze.
    float s = H > W ? std::max((float)W / 720.0f, 1.0f) : gui::u();
    float b = 52 * s, pad = 12 * s;
    return {W - pad - b, pad, b, b};
}

void App::drawBurgerButton(Rectangle r) {
    gui::box(r, 1, false);  // markiert sich fuer mouseOverUi (Brett bleibt ruhig)
    float bw = r.width * 0.46f, bh = std::max(2.0f, r.width * 0.055f);
    float cx = r.x + r.width / 2, cy = r.y + r.height / 2;
    for (int i = -1; i <= 1; i++)
        DrawRectangleRounded({cx - bw / 2, cy + i * r.height * 0.16f - bh / 2, bw, bh}, 1, 4,
                             gui::col::TEXT);
}

// Kompakter HUD fuers Hochformat: einzeilige Spielerboxen in voller Breite,
// Status und Zuege darunter, keine Ueberlappung, nichts laeuft ueber den Rand.
void App::drawHudPortrait(float Uh) {
    const int W = GetScreenWidth(), H = GetScreenHeight();
    int bottom = bottomColor();
    float pad = 12 * Uh;
    float topH = 52 * Uh;
    Rectangle burger = hudBurgerRect();

    auto compactBox = [&](int color, Rectangle r) {
        bool active = !game.over() && game.pos.side == color;
        gui::box(r, 1, active);
        std::string name = std::string(color == SIDE_WHITE ? "○ " : "● ") + names[color];
        int bal = game.materialBalance() * (color == SIDE_WHITE ? 1 : -1);
        if (bal > 0) name += "  (+" + std::to_string(bal) + ")";
        Color nc = active ? gui::col::FOCUS : gui::col::TEXT;
        Vector2 nm = gui::measure(name, 20);
        gui::text(name, r.x + 12 * Uh, r.y + (r.height - nm.y) / 2, 20, nc);
        if (timed) {
            std::string c = formatClock(clock[color]);
            Color cc = clock[color] < 20 ? gui::col::WARN : nc;
            Vector2 cm = gui::measure(c, 22);
            gui::text(c, r.x + r.width - cm.x - 12 * Uh, r.y + (r.height - cm.y) / 2, 22, cc);
        }
    };
    compactBox(bottom ^ 1, {pad, pad, W - 2 * pad - burger.width - 8 * Uh, topH});

    // Status zentriert unter der Kopfzeile
    std::string status;
    Color sc = gui::col::TEXT;
    if (game.over()) {
        status = std::string(resultText(game.result)) + " – " + reasonText(game.reason);
        sc = gui::col::FOCUS;
    } else if (mode == Mode::Computer && game.pos.side != localColor) {
        status = "Computer denkt nach" + std::string(1 + int(GetTime() * 3) % 3, '.');
    } else if (mode == Mode::Network && game.pos.side != localColor) {
        status = names[localColor ^ 1] + " ist am Zug";
    } else {
        status = mode == Mode::Local ? std::string(game.pos.side == SIDE_WHITE ? "Weiß" : "Schwarz") + " am Zug"
                                     : "Du bist am Zug";
    }
    if (!game.over() && game.pos.inCheck()) {
        status += "  –  Schach!";
        sc = gui::col::WARN;
    }
    Vector2 sm = gui::measure(status, 22);
    float sw = std::min(sm.x + 44 * Uh, (float)W - 2 * pad);
    float sy = pad + topH + 8 * Uh;
    Rectangle sr = {(W - sw) / 2, sy, sw, sm.y + 14 * Uh};
    gui::box(sr);
    gui::text(status, (W - sm.x) / 2, sr.y + 7 * Uh, 22, sc);

    // Zugliste vollbreit darunter, maximal 4 Reihen
    float my = sr.y + sr.height + 8 * Uh;
    if (cfg.showMoveList) {
        float x = pad, w = W - 2 * pad;
        int rowsMax = 4;
        int total = int(game.san.size() + 1) / 2;
        int first = std::max(0, total - rowsMax);
        int shown = total - first;
        float h = (52 + std::max(1, shown) * 26) * Uh;
        gui::box({x, my, w, h});
        gui::text("Züge", x + 16 * Uh, my + 10 * Uh, 22, gui::col::FOCUS);
        for (int i = 0; i < shown; i++) {
            int n = first + i;
            float ry = my + (44 + i * 26) * Uh;
            gui::text(std::to_string(n + 1) + ".", x + 16 * Uh, ry, 19, gui::col::DIM);
            gui::text(figurine(game.san[n * 2]), x + 62 * Uh, ry, 19, gui::col::TEXT);
            if (size_t(n * 2 + 1) < game.san.size())
                gui::text(figurine(game.san[n * 2 + 1]), x + 150 * Uh, ry, 19, gui::col::TEXT);
        }
        if (total == 0) gui::text("–", x + 16 * Uh, my + 44 * Uh, 19, gui::col::DIM);
    }

    compactBox(bottom, {pad, H - pad - topH, W - 2 * pad, topH});
    drawBurgerButton(burger);
}
#endif

void App::drawToasts() {
    const float U = gui::u();
    double now = GetTime();
    toasts.erase(std::remove_if(toasts.begin(), toasts.end(), [&](const Toast& t) { return now - t.time > 4.0; }),
                 toasts.end());
    float y = 80 * U;
    for (auto& t : toasts) {
        float age = float(now - t.time);
        float a = std::min({1.0f, age * 5, (4.0f - age) * 2});
        Vector2 m = gui::measure(t.text, 20);
        Rectangle r = {(GetScreenWidth() - m.x) / 2 - 18 * U, y, m.x + 36 * U, m.y + 14 * U};
        gui::box(r, a);
        Color c = t.color;
        c.a = (unsigned char)(255 * a);
        gui::text(t.text, r.x + 18 * U, r.y + 7 * U, 20, c);
        y += r.height + 8 * U;
    }
}

void App::setupShotScene() {
    auto play = [&](std::initializer_list<const char*> ucis) {
        for (const char* u : ucis)
            if (auto m = game.parseUci(u)) doMove(*m);
        scene.clearAnimations();
    };
    const std::string& s = shotScene;
    if (s == "newgame") screen = Screen::NewGame;
    else if (s == "settings") screen = Screen::Settings;
    else if (s == "network") screen = Screen::Network;
    else if (s == "help") screen = Screen::Help;
    else if (s == "closeup") {
        startGame(Mode::Local, SIDE_WHITE, 0);
        cfg.showMoveList = false;
        scene.setView(0.32f, 7.5f);
    } else if (s == "host") hostGame();
    else if (s == "join") joinGame();
    else if (s == "game" || s == "pause" || s == "black") {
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

int main(int argc, char** argv) {
    App app;
    for (int i = 1; i + 1 < argc; i++) {
        std::string a = argv[i];
        if (a == "--shot") app.shotFile = argv[++i];
        else if (a == "--scene") app.shotScene = argv[++i];
        else if (a == "--frames") app.shotFrames = std::max(2, std::atoi(argv[++i]));
    }
    app.run();
    return 0;
}
