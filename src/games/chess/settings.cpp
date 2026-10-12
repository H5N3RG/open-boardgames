#include "settings.hpp"

#include "protocol.hpp"
#include "shell/ini.hpp"
#include "shell/platform.hpp"

const TimeControl TIME_CONTROLS[] = {
    {"Ohne Uhr", 0, 0},       {"Bullet 1+0", 60, 0},   {"Blitz 3+2", 180, 2},
    {"Blitz 5+0", 300, 0},    {"Schnell 10+5", 600, 5}, {"Schnell 15+10", 900, 10},
    {"Klassisch 30+0", 1800, 0},
};
const int TIME_CONTROL_COUNT = sizeof(TIME_CONTROLS) / sizeof(TIME_CONTROLS[0]);

void ChessSettings::load(const std::string& configDir) {
    Ini ini;
    if (!ini.load(configDir + "/settings.ini")) ini.load(platform::legacySettingsFile());
    ini.get("board_theme", boardTheme);
    ini.get("piece_theme", pieceTheme);
    ini.get("reflections", reflections);
    ini.get("shadows", shadows);
    ini.get("auto_rotate", autoRotate);
    ini.get("show_legal", showLegal);
    ini.get("show_coords", showCoords);
    ini.get("show_move_list", showMoveList);
    ini.get("anim_speed", animSpeed);
    ini.get("mode", mode);
    ini.get("color", colorChoice);
    ini.get("ai_level", aiLevel);
    ini.get("time_control", timeControl);
    ini.get("last_host", lastHost);
    ini.get("port", port);
    if (port <= 0 || port > 65535) port = chess::DEFAULT_PORT;
    if (timeControl < 0 || timeControl >= TIME_CONTROL_COUNT) timeControl = 0;
}

void ChessSettings::save(const std::string& configDir) const {
    Ini ini;
    ini.set("board_theme", boardTheme);
    ini.set("piece_theme", pieceTheme);
    ini.set("reflections", reflections);
    ini.set("shadows", shadows);
    ini.set("auto_rotate", autoRotate);
    ini.set("show_legal", showLegal);
    ini.set("show_coords", showCoords);
    ini.set("show_move_list", showMoveList);
    ini.set("anim_speed", animSpeed);
    ini.set("mode", mode);
    ini.set("color", colorChoice);
    ini.set("ai_level", aiLevel);
    ini.set("time_control", timeControl);
    ini.set("last_host", lastHost);
    ini.set("port", port);
    ini.save(configDir + "/settings.ini", "Open Boardgames – Schach");
}
