#include "settings.hpp"

#include "protocol.hpp"
#include "shell/ini.hpp"

namespace checkers {

void CheckersSettings::load(const std::string& configDir) {
    Ini ini;
    ini.load(configDir + "/settings.ini");
    ini.get("theme", theme);
    ini.get("shadows", shadows);
    ini.get("show_legal", showLegal);
    ini.get("show_coords", showCoords);
    ini.get("show_move_list", showMoveList);
    ini.get("auto_rotate", autoRotate);
    ini.get("anim_speed", animSpeed);
    ini.get("mode", mode);
    ini.get("color", colorChoice);
    ini.get("ai_level", aiLevel);
    ini.get("last_host", lastHost);
    ini.get("port", port);
    if (port <= 0 || port > 65535) port = DEFAULT_PORT;
}

void CheckersSettings::save(const std::string& configDir) const {
    Ini ini;
    ini.set("theme", theme);
    ini.set("shadows", shadows);
    ini.set("show_legal", showLegal);
    ini.set("show_coords", showCoords);
    ini.set("show_move_list", showMoveList);
    ini.set("auto_rotate", autoRotate);
    ini.set("anim_speed", animSpeed);
    ini.set("mode", mode);
    ini.set("color", colorChoice);
    ini.set("ai_level", aiLevel);
    ini.set("last_host", lastHost);
    ini.set("port", port);
    ini.save(configDir + "/settings.ini", "Open Boardgames – Dame");
}

}  // namespace checkers
