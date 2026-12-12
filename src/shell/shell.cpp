#include "shell/i18n.hpp"
#include "shell.hpp"

#include <algorithm>
#include <csignal>

#include "audio.hpp"
#include "platform.hpp"
#include "rlgl.h"

namespace {

// Widget-IDs der Shell; Spiele nutzen IDs unterhalb von SHELL_ID_BASE.
enum {
    B_SETTINGS = SHELL_ID_BASE, B_QUIT, B_BACK, B_OK,
    T_FULLSCREEN, T_VSYNC, T_MSAA, S_ALPHA, S_VOLUME, C_LANGUAGE,
    B_TAB = SHELL_ID_BASE + 100,   // + Reiterindex
    B_GAME = SHELL_ID_BASE + 200,  // + Spielindex
};

const char* SHELL_TABS[] = {"Anzeige", "Ton"};
const int SHELL_TAB_COUNT = 2;

}  // namespace

// ================================================================ Dienste

std::string Shell::assetDir(const std::string& gameId) const {
    return platform::join(assetRoot_, "games/" + gameId);
}
std::string Shell::configDir(const std::string& gameId) const {
    return platform::configDir() + "/games/" + gameId;
}
std::string Shell::dataDir(const std::string& gameId) const {
    return platform::dataDir() + "/games/" + gameId;
}

void Shell::toast(const std::string& text, Color color) { toasts_.push_back({text, GetTime(), color}); }

void Shell::message(const std::string& title, const std::string& text) {
    msgTitle_ = title;
    msgText_ = text;
    messageOpen_ = true;
}

void Shell::openSettings() {
    settingsOpen_ = true;
    settingsTab_ = 0;
}

void Shell::exitToCollection() { exitRequested_ = true; }

// ================================================================ Ablauf

void Shell::initWindow() {
    unsigned flags = FLAG_WINDOW_RESIZABLE;
    if (cfg_.msaa) flags |= FLAG_MSAA_4X_HINT;
    if (!shotFile.empty()) flags |= FLAG_WINDOW_HIDDEN;
    if (cfg_.vsync) flags |= FLAG_VSYNC_HINT;
    SetConfigFlags(flags);
    SetTraceLogLevel(LOG_WARNING);
    if (!platform::windowed()) {
        InitWindow(0, 0, "Open Boardgames");  // das Bild gibt das Geraet vor
        SetExitKey(KEY_NULL);
        return;
    }
    InitWindow(windowWidth, windowHeight, "Open Boardgames");
    SetWindowMinSize(std::min(800, windowWidth), std::min(560, windowHeight));
    SetExitKey(KEY_NULL);
    SetTargetFPS(cfg_.vsync ? 0 : 240);
    Image icon = LoadImage(platform::join(assetRoot_, "icon.png").c_str());
    if (icon.data) {
        ImageFormat(&icon, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
        SetWindowIcon(icon);
        UnloadImage(icon);
    }
    if (cfg_.fullscreen && shotFile.empty()) ToggleBorderlessWindowed();
}

bool Shell::launch(const GameInfo& g) {
    auto module = g.create();
    if (!module || !module->start(*this)) {
        if (module) module->stop();
        message(i18n::tr("Fehler"), std::string(g.id == "checkers" && i18n::english ? "Checkers" : i18n::tr(g.name.c_str())) + i18n::tr(" konnte nicht gestartet werden."));
        return false;
    }
    active_ = std::move(module);
    activeId_ = g.id;
    return true;
}

void Shell::closeGame() {
    if (!active_) return;
    active_->stop();
    active_.reset();
    activeId_.clear();
}

void Shell::run() {
#ifdef SIGPIPE  // Windows kennt das Signal nicht
    std::signal(SIGPIPE, SIG_IGN);
#endif
    cfg_.load();
    assetRoot_ = platform::assetDir();
    initWindow();
    sfx::init();
    sfx::setVolume(cfg_.volume);
    gui::init(platform::join(assetRoot_, "fonts/DejaVuSans-Bold.ttf"));
    gui::setPanelAlpha(cfg_.uiAlpha);

    if (!startGame.empty()) {
        auto it = std::find_if(games_.begin(), games_.end(), [&](const GameInfo& g) { return g.id == startGame; });
        if (it == games_.end()) message(i18n::tr("Fehler"), i18n::tr("Unbekanntes Spiel: ") + startGame);
        else if (launch(*it) && !startScene.empty()) active_->debugScene(startScene);
    }
    if (startScene == "settings") openSettings();

    int frameNo = 0;
    while (!WindowShouldClose() && !quit_) {
        float dt = std::min(GetFrameTime(), 0.1f);
        platform::frame();
        gui::beginFrame();
        // Ein im selben Frame geoeffneter Dialog wird erst ab dem naechsten Frame
        // bedient, sonst wuerde dieselbe Esc-/Enter-Taste ihn sofort wieder schliessen.
        bool settingsBefore = settingsOpen_, messageBefore = messageOpen_;
        if (active_) active_->update(dt);

        BeginDrawing();
        ClearBackground({0, 0, 0, 255});
        if (active_) {
            active_->draw();
        } else {
            drawBackdrop();
            if (!modal()) runCollection();
        }
        if (messageOpen_) {
            if (messageBefore) runMessage();
        } else if (settingsOpen_ && settingsBefore) {
            runSettings();
        }
        drawToasts();
        if (!shotFile.empty() && ++frameNo == shotFrames) {
            rlDrawRenderBatchActive();  // ausstehende 2D-Geometrie zuerst zeichnen
            Image img = LoadImageFromScreen();
            ExportImage(img, shotFile.c_str());
            UnloadImage(img);
            quit_ = true;
        }
        EndDrawing();

        if (exitRequested_) {
            exitRequested_ = false;
            closeGame();
        }
    }
    closeGame();
    cfg_.save();
    gui::shutdown();
    sfx::shutdown();
    CloseWindow();
    platform::shutdown();
}

// ================================================================ Bildschirme

void Shell::drawBackdrop() {
    DrawRectangleGradientV(0, 0, GetScreenWidth(), GetScreenHeight(), {56, 72, 104, 255}, {14, 16, 26, 255});
}

void Shell::runCollection() {
    gui::Menu m("collection");
    m.title("Open Boardgames").label(std::string("Version ") + OBG_VERSION, gui::col::DIM, 18).space(10);
    for (size_t i = 0; i < games_.size(); i++) {
        m.button(B_GAME + int(i), games_[i].id == "checkers" && i18n::english ? "Checkers" : i18n::tr(games_[i].name.c_str()));
        if (!games_[i].tagline.empty()) m.label(i18n::tr(games_[i].tagline), gui::col::DIM, 16);
    }
    m.space(10).button(B_SETTINGS, i18n::tr("Einstellungen")).button(B_QUIT, i18n::tr("Beenden")).width(460);
    int r = m.run();
    if (r >= B_GAME && r < B_GAME + int(games_.size())) launch(games_[r - B_GAME]);
    else if (r == B_SETTINGS) openSettings();
    else if (r == B_QUIT || (r == gui::BACK && platform::touch())) quit_ = true;  // Zurueck-Taste verlaesst die App
}

void Shell::runSettings() {
    std::vector<std::string> tabs;
    for (auto tab : SHELL_TABS) tabs.emplace_back(i18n::tr(tab));
    if (active_)
        for (auto& t : active_->settingsTabs()) tabs.push_back(t);
    settingsTab_ = std::clamp(settingsTab_, 0, int(tabs.size()) - 1);

    gui::Menu m("settings");
    m.title(i18n::tr("Einstellungen"));
    for (int i = 0; i < int(tabs.size()); i++)
        m.button(B_TAB + i, i == settingsTab_ ? "• " + tabs[i] + " •" : tabs[i], true, i > 0, 22);
    m.space(4);
    if (settingsTab_ == 0) {
        m.choice(C_LANGUAGE, i18n::tr("Sprache"), {"System (Auto)", "Deutsch", "English"}, &cfg_.language);
        if (platform::windowed())
            m.toggle(T_FULLSCREEN, i18n::tr("Vollbild"), &cfg_.fullscreen).toggle(T_VSYNC, "V-Sync", &cfg_.vsync);
        m.toggle(T_MSAA, i18n::tr("Kantenglättung"), &cfg_.msaa)
            .slider(S_ALPHA, i18n::tr("Menü-Deckkraft"), &cfg_.uiAlpha, 0.2f, 0.95f, 0.05f);
    } else if (settingsTab_ == 1) {
        m.slider(S_VOLUME, i18n::tr("Lautstärke"), &cfg_.volume, 0.0f, 1.0f, 0.05f);
    } else {
        active_->buildSettingsTab(settingsTab_ - SHELL_TAB_COUNT, m);
    }
    m.space(8).button(B_BACK, i18n::tr("Zurück")).width(720);
    int r = m.run();
    if (r >= B_TAB && r < B_TAB + int(tabs.size())) {
        settingsTab_ = r - B_TAB;
    } else if (r == B_BACK || r == gui::BACK) {
        cfg_.save();
        settingsOpen_ = false;
    } else if (r >= SHELL_ID_BASE) {
        applySetting(r);
    } else if (r != gui::NONE && active_) {
        active_->settingChanged(r);
    }
}

void Shell::applySetting(int id) {
    switch (id) {
        case C_LANGUAGE: i18n::configure(cfg_.language, platform::systemLanguage()); cfg_.save(); break;
        case T_FULLSCREEN: ToggleBorderlessWindowed(); break;
        case T_VSYNC:
            if (cfg_.vsync) { SetWindowState(FLAG_VSYNC_HINT); SetTargetFPS(0); }
            else { ClearWindowState(FLAG_VSYNC_HINT); SetTargetFPS(240); }
            break;
        case T_MSAA: toast(i18n::tr("Kantenglättung wirkt nach einem Neustart"), gui::col::DIM); break;
        case S_ALPHA: gui::setPanelAlpha(cfg_.uiAlpha); break;
        case S_VOLUME: sfx::setVolume(cfg_.volume); sfx::play(sfx::MOVE); break;
        default: break;
    }
}

void Shell::runMessage() {
    gui::Menu m("message");
    m.title(msgTitle_).label(msgText_, gui::col::TEXT, 20).space(8).button(B_OK, "OK").width(480);
    int r = m.run();
    if (r == B_OK || r == gui::BACK) messageOpen_ = false;
}

void Shell::drawToasts() {
    const float U = gui::u();
    double now = GetTime();
    toasts_.erase(std::remove_if(toasts_.begin(), toasts_.end(), [&](const Toast& t) { return now - t.time > 4.0; }),
                  toasts_.end());
    float y = (GetScreenWidth() < 760 * U ? 160 : 80) * U;  // im Hochformat unter der Statuszeile
    for (auto& t : toasts_) {
        float age = float(now - t.time);
        float a = std::min({1.0f, age * 5, (4.0f - age) * 2});
        // lange Meldungen kleiner setzen statt ueber den Bildrand laufen lassen
        float size = std::min(20.0f, 20.0f * (GetScreenWidth() - 60 * U) / gui::measure(t.text, 20).x);
        Vector2 m = gui::measure(t.text, size);
        Rectangle r = {(GetScreenWidth() - m.x) / 2 - 18 * U, y, m.x + 36 * U, m.y + 14 * U};
        gui::box(r, a);
        Color c = t.color;
        c.a = (unsigned char)(255 * a);
        gui::text(t.text, r.x + 18 * U, r.y + 7 * U, size, c);
        y += r.height + 8 * U;
    }
}
