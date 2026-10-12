#include "settings.hpp"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>

#ifdef __ANDROID__
#include <android_native_app_glue.h>
// Von raylib (rcore_android.c) bereitgestellt, aber nicht im Public-Header.
extern "C" struct android_app* GetAndroidApp(void);
#endif

const TimeControl TIME_CONTROLS[] = {
    {"Ohne Uhr", 0, 0},       {"Bullet 1+0", 60, 0},   {"Blitz 3+2", 180, 2},
    {"Blitz 5+0", 300, 0},    {"Schnell 10+5", 600, 5}, {"Schnell 15+10", 900, 10},
    {"Klassisch 30+0", 1800, 0},
};
const int TIME_CONTROL_COUNT = sizeof(TIME_CONTROLS) / sizeof(TIME_CONTROLS[0]);

std::string Settings::configDir() {
#ifdef __ANDROID__
    // App-interner Speicher, z.B. /data/user/0/de.chess3d/files/chess3d.
    // Kein Dateimanager-Zugriff noetig, keine Berechtigung erforderlich.
    if (struct android_app* app = GetAndroidApp())
        if (app->activity && app->activity->internalDataPath)
            return std::string(app->activity->internalDataPath) + "/chess3d";
    return ".";
#else
    if (const char* x = std::getenv("XDG_CONFIG_HOME"); x && *x) return std::string(x) + "/chess3d";
    if (const char* h = std::getenv("HOME"); h && *h) return std::string(h) + "/.config/chess3d";
    return ".";
#endif
}

void Settings::load() {
    std::ifstream in(configDir() + "/settings.ini");
    std::map<std::string, std::string> kv;
    std::string line;
    while (std::getline(in, line)) {
        auto eq = line.find('=');
        if (eq == std::string::npos || line[0] == '#') continue;
        kv[line.substr(0, eq)] = line.substr(eq + 1);
    }
    auto b = [&](const char* k, bool& v) { if (kv.count(k)) v = kv[k] == "1"; };
    auto i = [&](const char* k, int& v) { if (kv.count(k)) v = std::atoi(kv[k].c_str()); };
    auto f = [&](const char* k, float& v) { if (kv.count(k)) v = (float)std::atof(kv[k].c_str()); };
    auto s = [&](const char* k, std::string& v) { if (kv.count(k)) v = kv[k]; };
    b("fullscreen", fullscreen); b("vsync", vsync); b("msaa", msaa);
    i("board_theme", boardTheme); i("piece_theme", pieceTheme);
    b("reflections", reflections); b("shadows", shadows); f("ui_alpha", uiAlpha);
    b("auto_rotate", autoRotate); b("show_legal", showLegal); b("show_coords", showCoords);
    b("show_move_list", showMoveList); i("anim_speed", animSpeed); f("volume", volume);
    i("mode", mode); i("color", colorChoice); i("ai_level", aiLevel); i("time_control", timeControl);
    s("name", playerName); s("last_host", lastHost); i("port", port);
    if (playerName.empty()) playerName = "Spieler";
    if (port <= 0 || port > 65535) port = 5555;
    if (timeControl < 0 || timeControl >= TIME_CONTROL_COUNT) timeControl = 0;
}

void Settings::save() const {
    std::error_code ec;
    std::filesystem::create_directories(configDir(), ec);
    std::ofstream o(configDir() + "/settings.ini");
    o << "# chess3d Einstellungen\n"
      << "fullscreen=" << fullscreen << "\nvsync=" << vsync << "\nmsaa=" << msaa
      << "\nboard_theme=" << boardTheme << "\npiece_theme=" << pieceTheme
      << "\nreflections=" << reflections << "\nshadows=" << shadows << "\nui_alpha=" << uiAlpha
      << "\nauto_rotate=" << autoRotate << "\nshow_legal=" << showLegal
      << "\nshow_coords=" << showCoords << "\nshow_move_list=" << showMoveList
      << "\nanim_speed=" << animSpeed << "\nvolume=" << volume << "\nmode=" << mode
      << "\ncolor=" << colorChoice << "\nai_level=" << aiLevel << "\ntime_control=" << timeControl
      << "\nname=" << playerName << "\nlast_host=" << lastHost << "\nport=" << port << "\n";
}
