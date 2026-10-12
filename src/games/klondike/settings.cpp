#include "settings.hpp"

#include "shell/ini.hpp"

namespace klondike {

void KlondikeSettings::load(const std::string& configDir) {
    Ini ini;
    ini.load(configDir + "/settings.ini");
    ini.get("theme", theme);
    ini.get("back", back);
    ini.get("shadows", shadows);
    ini.get("anim_speed", animSpeed);
    ini.get("draw_count", drawCount);
}

void KlondikeSettings::save(const std::string& configDir) const {
    Ini ini;
    ini.set("theme", theme);
    ini.set("back", back);
    ini.set("shadows", shadows);
    ini.set("anim_speed", animSpeed);
    ini.set("draw_count", drawCount);
    ini.save(configDir + "/settings.ini", "Open Boardgames – Klondike");
}

}  // namespace klondike
