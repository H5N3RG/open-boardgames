#include "shell/i18n.hpp"
// Mau-Mau-Modul: Bildschirme, Spielablauf, HUD, Netzwerk- und KI-Anbindung.
#include "module.hpp"

#include <algorithm>
#include <cmath>
#include <random>
#include <sstream>

#include "ai.hpp"
#include "maumau.hpp"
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

namespace maumau {
namespace {

enum class Screen { Main, NewGame, Lobby, Help, Game };
enum class Popup { None, Pause, GameOver, Wish, Chat };
// Computer und Host fuehren die Partie selbst; der Gast sieht nur, was der Host ihm schickt
enum class Mode { Computer, Host, Guest };

// Widget-IDs (muessen unter SHELL_ID_BASE bleiben)
enum {
    B_PLAY = 1, B_NETWORK, B_SETTINGS, B_HELP, B_LEAVE, B_START, B_BACK,
    B_RESUME, B_FLIP, B_MAINMENU, B_REMATCH, B_VIEW, B_SUIT,  // B_SUIT + Farbe: vier IDs
    C_LEVEL = B_SUIT + 4, C_HAND, C_THEME, C_BACKCOLOR, C_ANIM,
    T_JACK, T_SHADOW, T_PLAYABLE,
};

const float AI_DELAY[4] = {1.5f, 1.0f, 0.6f, 0.35f};  // Bedenkpause je Animationstempo

class MauMauModule : public GameModule {
public:
    bool start(Shell& shell) override;
    void stop() override;
    void update(float dt) override;
    void draw() override;
    std::vector<std::string> settingsTabs() const override { return {"Mau-Mau"}; }
    void buildSettingsTab(int tab, gui::Menu& m) override;
    void debugScene(const std::string& name) override;

private:
    Shell* shell = nullptr;
    MauMauSettings cfg;
    TableView view;
    Screen screen = Screen::Main;
    Popup popup = Popup::None;
    std::mt19937 rng{std::random_device{}()};

    bool inGame = false;
    Mode mode = Mode::Computer;
    Rules rules;
    Game game;    // die ganze Partie – nur, wenn diese Seite sie fuehrt (sonst Menue-Hintergrund)
    Table table;  // der Tisch aus eigener Sicht; Anzeige und Bedienung arbeiten nur hiermit
    std::string names[2];  // 0 = ich, 1 = Gegner
    int wins[2] = {0, 0};
    int round = 0;
    int aiLevel = 1;
    float aiTimer = 0, demoTimer = 0;
    int hover = -1;
    Card wishCard = NO_CARD;  // Bube, fuer den gerade eine Farbe gewaehlt wird
    bool awaitingHost = false;  // Gast: Zug gesendet, Antwort steht aus
    bool aborted = false;       // Verbindung waehrend der Runde verloren
    bool autoPlay = false;      // Entwicklerhilfe: der Computer spielt auch die eigene Hand
    float autoTimer = 0;

    // Netzwerk: Verbindung und Lobby gehoeren der Shell, das Protokoll dem Spiel
    NetLobby lobby;
    bool rematchRequested = false, rematchOffered = false;
    std::string chatText;

    bool blocked() const { return shell->modal(); }  // Dialog der Anwendung liegt darueber
    std::string cfgDir() const { return shell->configDir("maumau"); }
    void toast(const std::string& s, Color c = gui::col::TEXT) { shell->toast(s, c); }
    bool net() const { return mode != Mode::Computer; }
    bool leading() const { return mode != Mode::Guest; }
    Rules cfgRules() const { return {5 + std::clamp(cfg.handSize, 0, 2), cfg.jackOnJack}; }

    void updateDemo(float dt);
    void startMatch(Mode m, const Rules& r);
    void dealRound(uint32_t seed);
    void leaveGame();
    void setTable(Table now, bool quiet = false);
    void tableChanged(const Table& before);
    void act(const Move& m);
    void afterLeadingMove();
    void sendState();
    void drawOrPass();
    void requestRematch();
    void updateAutoPlay(float dt);
    void handleInput();

    void handleNetLine(const std::string& line);
    void onNetLost();

    void runMenus();
    void runPopups();
    void drawHud();
};

std::string localizedCardName(Card c) {
    auto name = cardName(c);
    auto split = name.find(' ');
    if (split == std::string::npos) return name;
    return i18n::tr(name.substr(0, split)) + " " + i18n::tr(name.substr(split + 1));
}
std::string suitLabel(int suit) { return std::string(SUIT_SYMBOL[suit]) + " " + i18n::tr(SUIT_NAME[suit]); }

// Hand nach Farbe und Wert ordnen (Ass hoch)
void sortHand(std::vector<Card>& hand) {
    auto key = [](Card c) { return suitOf(c) * 20 + (rankOf(c) == ACE ? 14 : rankOf(c)); };
    std::sort(hand.begin(), hand.end(), [&](Card a, Card b) { return key(a) < key(b); });
}

// ================================================================ Lebenszyklus

bool MauMauModule::start(Shell& sh) {
    shell = &sh;
    cfg.load(cfgDir());
    NetLobby::Hooks hooks;
    hooks.hostOptions = [this](gui::Menu& m) {
        m.choice(C_HAND, i18n::tr("Handkarten"), {i18n::tr("5 Karten"), i18n::tr("6 Karten"), i18n::tr("7 Karten")}, &cfg.handSize)
            .toggle(T_JACK, i18n::tr("Bube auf Bube"), &cfg.jackOnJack);
    };
    hooks.hello = [this] { return std::string("HELLO ") + PROTOCOL_TAG + " " + shell->settings().playerName; };
    hooks.line = [this](const std::string& line) { handleNetLine(line); };
    hooks.lost = [this] { onNetLost(); };
    hooks.saveSettings = [this] { cfg.save(cfgDir()); };
    lobby.init(*shell, "maumau", &cfg.lastHost, &cfg.port, hooks);

    std::string assetDir = shell->assetDir("maumau");
    if (!view.init(assetDir)) {
        TraceLog(LOG_ERROR, "Assets nicht gefunden in %s", assetDir.c_str());
        shell->message(i18n::tr("Fehler"), i18n::tr("Karten oder Tisch nicht gefunden: ") + assetDir);
    }
    view.camera.autoOrbit = true;
    game.deal(rng(), Rules{}, 0);
    table = game.view(0);
    sortHand(table.hand);
    return true;
}

void MauMauModule::stop() {
    if (!shell) return;
    lobby.close();
    cfg.save(cfgDir());
    view.shutdown();
}

// ================================================================ Update

void MauMauModule::update(float dt) {
    lobby.update(dt);
    if (!inGame) {
        updateDemo(dt);
    } else if (mode == Mode::Computer && !game.over() && game.turn == 1) {
        aiTimer += dt;
        if (aiTimer >= AI_DELAY[std::clamp(cfg.animSpeed, 0, 3)]) {
            aiTimer = 0;
            if (game.play(chooseMove(game.view(1), game.rules, aiLevel, rng))) afterLeadingMove();
        }
    } else {
        aiTimer = 0;
    }
    if (autoPlay) updateAutoPlay(dt);
    bool active = screen == Screen::Game && popup == Popup::None && !blocked();
    view.sync(table);
    view.update(dt, cfg.animSpeed, active);
    if (active) {
        if (IsKeyPressed(KEY_F)) view.camera.seekYaw(std::cos(view.camera.yaw) >= 0 ? PI : 0.0f);
        if (IsKeyPressed(KEY_C)) { view.resetCamera(); view.camera.seekYaw(0); }
        if (IsKeyPressed(KEY_SPACE)) drawOrPass();
        if (net() && (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_T))) {
            popup = Popup::Chat;
            chatText.clear();
            while (GetCharPressed()) {}
        }
    }
}

// Menue-Hintergrund: zwei Computer spielen, bei Rundenende wird neu gegeben
void MauMauModule::updateDemo(float dt) {
    demoTimer += dt;
    if (demoTimer < (game.over() ? 3.0f : 1.1f)) return;
    demoTimer = 0;
    if (game.over()) {
        game.deal(rng(), Rules{}, int(rng() & 1));
        view.reset();
    } else {
        game.play(chooseMove(game.view(game.turn), game.rules, 1, rng));
    }
    table = game.view(0);
    sortHand(table.hand);
}

// ================================================================ Partie

void MauMauModule::startMatch(Mode m, const Rules& r) {
    mode = m;
    rules = r;
    aiLevel = std::clamp(cfg.aiLevel, 0, LEVEL_COUNT - 1);
    names[0] = shell->settings().playerName;
    if (m == Mode::Computer) names[1] = std::string("Computer (") + i18n::tr(LEVEL_NAMES[aiLevel]) + ")";
    wins[0] = wins[1] = 0;
    round = 0;
    inGame = true;
    screen = Screen::Game;
    view.camera.autoOrbit = false;
    view.resetCamera();
    view.camera.seekYaw(0);
    if (leading()) {
        dealRound(rng());
    } else {  // der Host gibt; bis dahin ist der Tisch leer
        view.reset();
        table = Table{};
        popup = Popup::None;
    }
}

// Neue Runde; wer anfaengt, wechselt von Runde zu Runde
void MauMauModule::dealRound(uint32_t seed) {
    game.deal(seed, rules, round & 1);
    round++;
    rematchRequested = rematchOffered = false;
    aborted = awaitingHost = false;
    aiTimer = 0;
    wishCard = NO_CARD;
    popup = Popup::None;
    view.reset();
    setTable(game.view(0), true);
    if (mode == Mode::Host) {
        lobby.send("DEAL");
        sendState();
    }
    sfx::play(sfx::NOTIFY);
}

void MauMauModule::leaveGame() {
    if (net()) lobby.close();
    inGame = false;
    screen = Screen::Main;
    popup = Popup::None;
    view.camera.autoOrbit = true;
    view.resetCamera();
    game.deal(rng(), Rules{}, 0);
    view.reset();
    table = game.view(0);
    sortHand(table.hand);
    demoTimer = 0;
}

void MauMauModule::setTable(Table now, bool quiet) {
    sortHand(now.hand);
    Table before = std::move(table);
    table = std::move(now);
    awaitingHost = false;
    if (!quiet) tableChanged(before);
}

// Aus dem Vergleich zweier Tischzustaende ablesen, was passiert ist: Toene und Meldungen
void MauMauModule::tableChanged(const Table& before) {
    bool mine = before.myTurn;  // gehandelt hat, wer vorher am Zug war
    const std::string& who = names[mine ? 0 : 1];
    if (table.top != before.top && before.top != NO_CARD) {
        int rank = rankOf(table.top);
        sfx::play(rank == SEVEN ? sfx::CAPTURE : sfx::MOVE);
        if (!table.over()) {
            if (rank == EIGHT) toast(mine ? names[1] + i18n::tr(" setzt aus") : i18n::tr("Acht: du setzt aus"), gui::col::DIM);
            if (rank == JACK && table.wish >= 0 && !mine)
                toast(who + i18n::tr(" wünscht sich ") + suitLabel(table.wish), gui::col::FOCUS);
            if ((mine ? int(table.hand.size()) : table.oppCount) == 1) {
                toast(mine ? "Mau!" : who + ": Mau!", gui::col::FOCUS);
                sfx::play(sfx::CHECK);
            }
        }
    } else {
        int drawn = mine ? int(table.hand.size()) - int(before.hand.size()) : table.oppCount - before.oppCount;
        if (drawn > 0) sfx::play(sfx::FOCUS);
        if (drawn > 1) toast(mine ? i18n::tr("Du ziehst ") + std::to_string(drawn) + i18n::tr(" Karten")
                                  : who + i18n::tr(" zieht ") + std::to_string(drawn) + i18n::tr(" Karten"), gui::col::DIM);
    }
    if (table.over() && !before.over()) {
        wins[table.winner]++;
        popup = Popup::GameOver;
        sfx::play(sfx::GAME_END);
    }
}

// Eigener Zug: selbst ausfuehren oder an den Host schicken
void MauMauModule::act(const Move& m) {
    if (!table.myTurn || awaitingHost) return;
    if (leading()) {
        if (game.play(m)) afterLeadingMove();
        return;
    }
    if (m.type == Move::PLAY) {
        std::string line = "PLAY " + cardCode(m.card);
        if (rankOf(m.card) == JACK) line += std::string(" ") + SUIT_CODE[std::clamp(m.wish, 0, 3)];
        lobby.send(line);
    } else {
        lobby.send(m.type == Move::DRAW ? "DRAW" : "PASS");
    }
    awaitingHost = true;
}

void MauMauModule::afterLeadingMove() {
    setTable(game.view(0));
    if (mode == Mode::Host) sendState();
}

// Dem Gast seinen Tisch schicken (Format siehe protocol.hpp)
void MauMauModule::sendState() {
    Table t = game.view(1);
    std::ostringstream out;
    out << "STATE " << (t.myTurn ? 1 : 0) << ' ' << (t.drew ? 1 : 0) << ' ' << t.pending << ' '
        << (t.wish >= 0 ? std::string(1, SUIT_CODE[t.wish]) : "-") << ' ' << t.stockCount << ' ' << t.discardCount << ' '
        << (t.top == NO_CARD ? "-" : cardCode(t.top)) << ' ' << t.oppCount << ' '
        << (t.winner < 0 ? "-" : std::to_string(t.winner)) << ' ' << t.hand.size();
    for (Card c : t.hand) out << ' ' << cardCode(c);
    lobby.send(out.str());
}

void MauMauModule::drawOrPass() {
    if (!table.myTurn) return;
    if (table.canDraw()) act({Move::DRAW, NO_CARD, -1});
    else if (table.canPass()) act({Move::PASS, NO_CARD, -1});
}

// Neue Runde: gegen den Computer sofort, im Netz erst, wenn beide wollen – dann gibt der Host
void MauMauModule::requestRematch() {
    if (!net()) {
        dealRound(rng());
        return;
    }
    lobby.send("REMATCH");
    if (rematchOffered && mode == Mode::Host) dealRound(rng());
    else rematchRequested = true;
}

// Entwicklerhilfe fuer Netzwerktests ohne Maus: eigene Zuege und neue Runden von selbst
void MauMauModule::updateAutoPlay(float dt) {
    autoTimer += dt;
    if (!inGame || autoTimer < 0.12f) return;
    autoTimer = 0;
    if (table.over()) {
        if (popup == Popup::GameOver && !rematchRequested && round < 9) requestRematch();
    } else if (table.myTurn && !awaitingHost) {
        act(chooseMove(table, rules, 2, rng));
    }
}

void MauMauModule::handleInput() {
    hover = -1;
    if (popup != Popup::None || blocked() || !table.myTurn || awaitingHost || gui::mouseOverUi()) return;
    if (IsMouseButtonDown(MOUSE_BUTTON_RIGHT) || IsMouseButtonDown(MOUSE_BUTTON_MIDDLE)) return;  // Kamera wird gedreht
    if (GetTouchPointCount() >= 2) return;  // Zwei-Finger-Geste = Kamera, kein Zug
    Vector2 mouse = GetMousePosition();
    hover = view.handAt(mouse);
    if (!IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) return;
    if (hover >= 0) {
        Card c = table.hand[hover];
        if (!table.canPlay(c, rules)) {
            toast(table.pending > 0 ? i18n::tr("Auf die Sieben passt nur eine Sieben") : localizedCardName(c) + i18n::tr(" passt nicht"), gui::col::DIM);
        } else if (rankOf(c) == JACK && table.hand.size() > 1) {
            wishCard = c;
            popup = Popup::Wish;
        } else {
            act({Move::PLAY, c, rankOf(c) == JACK ? suitOf(c) : -1});
        }
    } else if (view.stockAt(mouse)) {
        drawOrPass();
    }
}

// ================================================================ Netzwerk

// Verbindung waehrend der Partie verloren; die Lobby hat es bereits gemeldet
void MauMauModule::onNetLost() {
    if (inGame && !table.over()) {
        aborted = true;
        table.myTurn = false;
        popup = Popup::GameOver;
    }
    rematchOffered = rematchRequested = false;
}

// Zeilen, die die Lobby nicht selbst behandelt (PING, CHAT, BYE, ERROR)
void MauMauModule::handleNetLine(const std::string& line) {
    std::istringstream in(line);
    std::string cmd;
    in >> cmd;
    auto name = [&] {
        std::string r;
        std::getline(in, r);
        if (!r.empty() && r[0] == ' ') r.erase(0, 1);
        return r.substr(0, 40);
    };
    auto otherGame = [](const std::string& tag) { return tag.rfind("maumau/", 0) != 0; };
    auto suitByCode = [](const std::string& s) {
        for (int i = 0; i < 4; i++)
            if (s.size() == 1 && s[0] == SUIT_CODE[i]) return i;
        return -1;
    };

    if (lobby.stage() == NetLobby::Stage::Hosting && cmd == "HELLO") {
        std::string tag;
        in >> tag;
        std::string peer = name();
        if (tag != PROTOCOL_TAG) {
            lobby.send(otherGame(tag) ? "ERROR Hier wird Mau-Mau gespielt" : "ERROR Inkompatible Version");
            lobby.fail(otherGame(tag) ? i18n::tr("Der Gegner wollte ein anderes Spiel spielen")
                                      : i18n::tr("Gegner nutzt eine inkompatible Version"));
            return;
        }
        Rules r = cfgRules();
        lobby.send(std::string("WELCOME ") + PROTOCOL_TAG + " " + std::to_string(r.handSize) + " " +
                   (r.jackOnJack ? "1" : "0") + " " + shell->settings().playerName);
        names[1] = peer.empty() ? i18n::tr("Gast") : peer;
        startMatch(Mode::Host, r);
        lobby.matchStarted(names[1]);
        return;
    }
    if (lobby.stage() == NetLobby::Stage::Joining && cmd == "WELCOME") {
        std::string tag;
        int handSize = 5, jack = 0;
        in >> tag >> handSize >> jack;
        std::string peer = name();
        if (tag != PROTOCOL_TAG || !in) {
            lobby.fail(otherGame(tag) ? i18n::tr("Der Host spielt ein anderes Spiel") : i18n::tr("Host nutzt eine inkompatible Version"));
            return;
        }
        names[1] = peer.empty() ? "Host" : peer;
        startMatch(Mode::Guest, {std::clamp(handSize, 3, 8), jack != 0});
        lobby.matchStarted(names[1]);
        return;
    }
    if (!inGame || !net()) return;

    if (cmd == "REMATCH") {
        if (rematchRequested) {
            if (mode == Mode::Host) dealRound(rng());  // der Gast wartet auf DEAL
        } else {
            rematchOffered = true;
            toast(names[1] + i18n::tr(" möchte noch eine Runde"), gui::col::FOCUS);
            sfx::play(sfx::NOTIFY);
        }
    } else if (mode == Mode::Guest && cmd == "DEAL") {
        round++;
        rematchRequested = rematchOffered = false;
        aborted = awaitingHost = false;
        wishCard = NO_CARD;
        popup = Popup::None;
        view.reset();
        table = Table{};
        sfx::play(sfx::NOTIFY);
    } else if (mode == Mode::Guest && cmd == "STATE") {
        Table t;
        int myTurn = 0, drew = 0, n = 0;
        std::string wish, top, winner;
        in >> myTurn >> drew >> t.pending >> wish >> t.stockCount >> t.discardCount >> top >> t.oppCount >> winner >> n;
        bool ok = bool(in) && n >= 0 && n <= DECK_SIZE && t.oppCount >= 0 && t.oppCount <= DECK_SIZE;
        for (int i = 0; i < n && ok; i++) {
            std::string code;
            in >> code;
            auto c = parseCard(code);
            ok = bool(c);
            if (c) t.hand.push_back(*c);
        }
        auto topCard = parseCard(top);
        int wishSuit = wish == "-" ? -1 : suitByCode(wish);
        int winnerSeat = winner == "-" ? -1 : winner == "0" ? 0 : winner == "1" ? 1 : -2;
        t.top = topCard.value_or(NO_CARD);
        t.wish = wishSuit;
        t.winner = winnerSeat;
        if (!ok || !topCard || (wish != "-" && wishSuit < 0) || winnerSeat < -1 ||
            !validNetworkState(t, myTurn, drew)) {
            lobby.send("ERROR Unlesbarer Spielstand");
            lobby.fail(i18n::tr("Unlesbaren Spielstand vom Host empfangen"));
            return;
        }
        t.myTurn = myTurn != 0;
        t.drew = drew != 0;
        setTable(std::move(t), table.top == NO_CARD);  // der erste Stand einer Runde ist das Geben
    } else if (mode == Mode::Host && (cmd == "PLAY" || cmd == "DRAW" || cmd == "PASS")) {
        Move m{cmd == "PLAY" ? Move::PLAY : cmd == "DRAW" ? Move::DRAW : Move::PASS, NO_CARD, -1};
        if (cmd == "PLAY") {
            std::string code, wish;
            in >> code >> wish;
            m.card = parseCard(code).value_or(NO_CARD);
            m.wish = suitByCode(wish);
            // die letzte Karte braucht keinen Wunsch mehr
            if (m.card != NO_CARD && rankOf(m.card) == JACK && m.wish < 0) m.wish = suitOf(m.card);
        }
        if (game.over()) return;  // hat sich mit dem Rundenende gekreuzt
        if (game.turn != 1 || !game.play(m)) {
            lobby.send("ERROR Ungültiger Zug");
            lobby.fail(i18n::tr("Ungültiger Zug vom Gegner empfangen"));
            return;
        }
        afterLeadingMove();
    }
}

// ================================================================ Darstellung & Menues

void MauMauModule::draw() {
    if (inGame && screen == Screen::Game) handleInput();
    else hover = -1;
    MauMauSettings shown = cfg;
    if (!inGame) shown.showPlayable = false;
    view.draw(table, inGame ? rules : game.rules, shown, hover);

    if (inGame) drawHud();
    if (blocked()) return;
    Popup before = popup;
    if (popup == Popup::None || popup == Popup::Chat) runMenus();
    // ein im selben Frame geoeffnetes Popup erst ab dem naechsten Frame bedienen
    if (popup == before) runPopups();
}

void MauMauModule::buildSettingsTab(int, gui::Menu& m) {
    std::vector<std::string> themes, backs;
    for (int i = 0; i < THEME_COUNT; i++) themes.push_back(i18n::tr(THEMES[i].name));
    for (int i = 0; i < BACK_COUNT; i++) backs.push_back(i18n::tr(BACKS[i].name));
    m.choice(C_THEME, i18n::tr("Tisch"), themes, &cfg.theme)
        .choice(C_BACKCOLOR, i18n::tr("Kartenrücken"), backs, &cfg.back)
        .toggle(T_SHADOW, i18n::tr("Schatten"), &cfg.shadows)
        .toggle(T_PLAYABLE, i18n::tr("Spielbare Karten hervorheben"), &cfg.showPlayable)
        .choice(C_ANIM, i18n::tr("Animationen"), {i18n::tr("Langsam"), "Normal", i18n::tr("Schnell"), i18n::tr("Aus")}, &cfg.animSpeed);
}

void MauMauModule::runMenus() {
    using gui::Menu;
    switch (screen) {
        case Screen::Main: {
            Menu m("maumau-main");
            m.title("Mau-Mau")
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
            for (int i = 0; i < LEVEL_COUNT; i++) levels.push_back(i18n::tr(LEVEL_NAMES[i]));
            Menu m("maumau-newgame");
            m.title(i18n::tr("Neues Spiel"))
                .choice(C_LEVEL, i18n::tr("Computergegner"), levels, &cfg.aiLevel)
                .choice(C_HAND, i18n::tr("Handkarten"), {i18n::tr("5 Karten"), i18n::tr("6 Karten"), i18n::tr("7 Karten")}, &cfg.handSize)
                .toggle(T_JACK, i18n::tr("Bube auf Bube"), &cfg.jackOnJack)
                .space(8)
                .button(B_START, i18n::tr("Karten geben"))
                .button(B_BACK, i18n::tr("Zurück"))
                .width(600);
            int r = m.run();
            if (r == B_START) {
                cfg.save(cfgDir());
                startMatch(Mode::Computer, cfgRules());
            } else if (r == B_BACK || r == gui::BACK) {
                screen = Screen::Main;
            }
            break;
        }
        case Screen::Lobby:
            if (lobby.runScreens()) screen = Screen::Main;
            break;
        case Screen::Help: {
            Menu m("maumau-help");
            m.title(i18n::tr("Regeln & Steuerung"))
                .label(i18n::tr("Wer zuerst alle Karten abgelegt hat, gewinnt die Runde"), gui::col::TEXT, 20)
                .label(i18n::tr("Gelegt wird Farbe auf Farbe oder Wert auf Wert"), gui::col::TEXT, 20)
                .label(i18n::tr("Sieben: der Nächste zieht zwei – oder legt selbst eine Sieben und reicht weiter"), gui::col::TEXT, 20)
                .label(i18n::tr("Acht: der Nächste setzt aus"), gui::col::TEXT, 20)
                .label(i18n::tr("Bube: passt auf alles außer auf einen Buben und wünscht eine Farbe"), gui::col::TEXT, 20)
                .label(i18n::tr("Wer nicht legen kann, zieht eine Karte; passt sie, darf sie gleich gelegt werden"), gui::col::TEXT, 20)
                .label(i18n::tr("Strafkarten ziehen beendet den Zug"), gui::col::TEXT, 20)
                .space(6);
            if (platform::touch()) {
                m.label(i18n::tr("Handkarte antippen: legen"), gui::col::DIM, 18)
                    .label(i18n::tr("Talon antippen: ziehen bzw. nach dem Ziehen weitergeben"), gui::col::DIM, 18);
                hud::touchHelp(m);
            } else {
                m.label(i18n::tr("Handkarte anklicken: legen"), gui::col::DIM, 18)
                    .label(i18n::tr("Talon anklicken oder Leertaste: ziehen bzw. nach dem Ziehen weitergeben"), gui::col::DIM, 18)
                    .label(i18n::tr("Rechte Maustaste, Pfeiltasten, WASD: Kamera    Mausrad: Zoom"), gui::col::DIM, 18)
                    .label(i18n::tr("F: Brett drehen    C: Kamera zurück    Esc: Menü    Enter: Chat (Netzwerk)"), gui::col::DIM, 18);
            }
            m.space(8)
                .button(B_BACK, i18n::tr("Zurück"))
                .width(860);
            int r = m.run();
            if (r == B_BACK || r == gui::BACK) screen = Screen::Main;
            break;
        }
        case Screen::Game:
            if (popup == Popup::None && IsKeyPressed(KEY_ESCAPE))
                popup = table.over() || aborted ? Popup::GameOver : Popup::Pause;
            break;
    }
}

void MauMauModule::runPopups() {
    using gui::Menu;
    switch (popup) {
        case Popup::None: break;
        case Popup::Pause: {
            Menu m("maumau-pause");
            m.title(i18n::tr("Pause"))
                .button(B_RESUME, i18n::tr("Weiterspielen"))
                .button(B_FLIP, i18n::tr("Brett drehen"))
                .button(B_SETTINGS, i18n::tr("Einstellungen"))
                .button(B_MAINMENU, net() ? i18n::tr("Spiel verlassen") : i18n::tr("Hauptmenü"))
                .width(460);
            switch (m.run()) {
                case B_RESUME:
                case gui::BACK: popup = Popup::None; break;
                case B_FLIP:
                    popup = Popup::None;
                    view.camera.seekYaw(std::cos(view.camera.yaw) >= 0 ? PI : 0.0f);
                    break;
                case B_SETTINGS: shell->openSettings(); break;  // Pause bleibt darunter offen
                case B_MAINMENU: leaveGame(); break;
            }
            break;
        }
        case Popup::GameOver: {
            bool won = table.winner == 0;
            std::string rematch = !net() ? i18n::tr("Neue Runde") : rematchOffered ? i18n::tr("Neue Runde annehmen")
                                : rematchRequested ? i18n::tr("Neue Runde angefragt…") : i18n::tr("Neue Runde anbieten");
            Menu m("maumau-gameover");
            if (aborted) {
                m.title(i18n::tr("Runde abgebrochen")).label(i18n::tr("Die Verbindung ist getrennt."), gui::col::WARN, 26);
            } else {
                m.title(won ? i18n::tr("Gewonnen!") : i18n::tr("Verloren"))
                    .label(won ? i18n::tr("Du hast alle Karten abgelegt.") : names[1] + i18n::tr(" hat alle Karten abgelegt."),
                           won ? gui::col::GOOD : gui::col::WARN, 26);
            }
            m.label(i18n::tr("Stand  ") + std::to_string(wins[0]) + " : " + std::to_string(wins[1]), gui::col::DIM, 20)
                .space(8)
                .button(B_REMATCH, rematch, !net() || (lobby.connected() && !rematchRequested && !aborted))
                .button(B_VIEW, i18n::tr("Tisch ansehen"))
                .button(B_MAINMENU, i18n::tr("Hauptmenü"))
                .width(560);
            switch (m.run()) {
                case B_REMATCH: requestRematch(); break;
                case B_VIEW:
                case gui::BACK: popup = Popup::None; break;
                case B_MAINMENU: leaveGame(); break;
            }
            break;
        }
        case Popup::Wish: {
            Menu m("maumau-wish");
            m.title(i18n::tr("Farbe wünschen"));
            for (int suit : {HEARTS, DIAMONDS, SPADES, CLUBS}) m.button(B_SUIT + suit, suitLabel(suit));
            m.width(380);
            int r = m.run();
            if (r >= B_SUIT && r < B_SUIT + 4) {
                popup = Popup::None;
                act({Move::PLAY, wishCard, r - B_SUIT});
            } else if (r == gui::BACK) {
                popup = Popup::None;  // Bube bleibt auf der Hand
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

void MauMauModule::drawHud() {
    bool running = !table.over() && !aborted && table.top != NO_CARD;
    auto playerBox = [&](int who, hud::Slot slot) {
        hud::Player p;
        p.name = names[who];
        p.active = running && table.myTurn == (who == 0);
        int cards = who == 0 ? int(table.hand.size()) : table.oppCount;
        p.detail = i18n::tr("Karten: ") + std::to_string(cards) + i18n::tr("   ·   Siege: ") + std::to_string(wins[who]);
        p.detailSize = 18;
        hud::playerBox(slot, p);
    };
    playerBox(1, hud::Slot::Top);
    playerBox(0, hud::Slot::Bottom);

    std::string status;
    Color sc = gui::col::TEXT;
    std::string wish = table.wish >= 0 ? i18n::tr("gewünscht ist ") + suitLabel(table.wish) : "";
    if (aborted) {
        status = i18n::tr("Runde abgebrochen");
        sc = gui::col::WARN;
    } else if (table.over()) {
        status = table.winner == 0 ? i18n::tr("Du hast gewonnen!") : names[1] + i18n::tr(" hat gewonnen");
        sc = gui::col::FOCUS;
    } else if (table.top == NO_CARD) {
        status = i18n::tr("Karten werden gegeben …");
    } else if (!table.myTurn) {
        status = mode == Mode::Computer ? i18n::tr("Computer überlegt") + std::string(1 + int(GetTime() * 3) % 3, '.')
                                        : names[1] + i18n::tr(" ist am Zug");
        if (table.pending > 0) status = names[1] + i18n::tr(" muss ") + std::to_string(table.pending) + i18n::tr(" Karten ziehen");
    } else if (table.pending > 0) {
        status = i18n::tr("Zieh ") + std::to_string(table.pending) + i18n::tr(" Karten – oder leg eine Sieben");
        sc = gui::col::WARN;
    } else if (table.drew) {
        status = i18n::tr("Gezogen: Karte legen oder weitergeben");
        sc = gui::col::FOCUS;
    } else {
        status = i18n::tr("Du bist am Zug");
        if (!wish.empty()) {
            status += "  –  " + wish;
            sc = gui::col::FOCUS;
        }
    }
    hud::status(status, sc);

    std::string hint = i18n::tr("Esc: Menü   ·   Rechte Maustaste: Kamera   ·   Talon oder Leertaste: ");
    hint += table.myTurn && table.canPass() ? i18n::tr("weitergeben") : i18n::tr("ziehen");
    if (net()) hint += i18n::tr("   ·   Enter: Chat");
    hud::Action tap = hud::controls(hint, net());
    if (popup == Popup::None && !blocked()) {
        if (tap == hud::Action::Menu) {
            popup = table.over() || aborted ? Popup::GameOver : Popup::Pause;
        } else if (tap == hud::Action::Chat) {
            popup = Popup::Chat;
            chatText.clear();
        }
    }
}

void MauMauModule::debugScene(const std::string& s) {
    // Runde mit festem Blatt; beide Seiten spielen ein Stueck weit von selbst
    auto playRound = [&](uint32_t seed, int steps, bool stopOnMyTurn = true) {
        cfg.aiLevel = 1;
        startMatch(Mode::Computer, Rules{});
        round = 0;
        dealRound(seed);
        for (int n = 0; n < steps && !game.over(); n++)
            game.play(chooseMove(game.view(game.turn), game.rules, 2, rng));
        while (stopOnMyTurn && !game.over() && game.turn != 0)
            game.play(chooseMove(game.view(1), game.rules, 2, rng));
        setTable(game.view(0), true);
        view.sync(table, true);
        view.camera.seekYaw(0, true);
    };
    if (s == "newgame") screen = Screen::NewGame;
    else if (s == "help") screen = Screen::Help;
    else if (s == "network" || s == "host" || s == "join" || s == "autohost" || s == "autojoin") {
        lobby.openMenu();
        screen = Screen::Lobby;
        autoPlay = s.rfind("auto", 0) == 0;  // beide Seiten spielen von selbst, mehrere Runden
        if (s == "host" || s == "autohost") lobby.host();
        if (s == "join" || s == "autojoin") lobby.join();
    } else if (s == "deal") {
        playRound(2024, 0, false);
        view.reset();
    } else if (s == "game" || s == "pause" || s == "wish" || s == "behind" || s == "side" || s == "closeup") {
        rng.seed(7);
        playRound(2024, 6);
        if (s == "behind") view.camera.seekYaw(PI, true);  // Blick vom Platz des Gegners
        if (s == "side") { view.camera.seekYaw(1.1f, true); view.camera.pitch = 0.5f; }
        if (s == "closeup") { view.camera.pitch = 0.4f; view.camera.dist = 9.0f; }
        if (s == "pause") popup = Popup::Pause;
        if (s == "wish") {
            table.wish = HEARTS;
            popup = Popup::Wish;
        }
    } else if (s == "many") {  // volle Hand auf beiden Seiten, offene Sieben
        playRound(2024, 0);
        while (game.hands[0].size() < 14) game.hands[0].push_back(game.stock.back()), game.stock.pop_back();
        while (game.hands[1].size() < 11) game.hands[1].push_back(game.stock.back()), game.stock.pop_back();
        Card seven = makeCard(SPADES, SEVEN);
        for (auto* v : {&game.hands[0], &game.hands[1], &game.stock, &game.discard})
            v->erase(std::remove(v->begin(), v->end(), seven), v->end());
        game.discard.push_back(seven);
        game.pending = 2;
        game.turn = 0;
        setTable(game.view(0), true);
        view.sync(table, true);
    } else if (s == "won") {
        playRound(2024, 4);
        game.hands[0].clear();
        game.winner = 0;
        setTable(game.view(0), true);
        view.sync(table, true);
        wins[0] = 2;
        wins[1] = 1;
        popup = Popup::GameOver;
    }
}

}  // namespace

GameInfo gameInfo() {
    return {"maumau", "Mau-Mau", "Kartentisch · Computergegner · Netzwerkspiel",
            [] { return std::unique_ptr<GameModule>(new MauMauModule); }};
}

}  // namespace maumau
