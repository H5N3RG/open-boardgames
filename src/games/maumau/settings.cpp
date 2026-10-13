#include "settings.hpp"

#include "protocol.hpp"
#include "shell/ini.hpp"

namespace maumau {

void MauMauSettings::load(const std::string& configDir) {
    Ini ini;
    ini.load(configDir + "/settings.ini");
    ini.get("theme", theme);
    ini.get("back", back);
    ini.get("shadows", shadows);
    ini.get("show_playable", showPlayable);
    ini.get("anim_speed", animSpeed);
    ini.get("ai_level", aiLevel);
    ini.get("hand_size", handSize);
    ini.get("jack_on_jack", jackOnJack);
    ini.get("last_host", lastHost);
    ini.get("port", port);
    if (port <= 0 || port > 65535) port = DEFAULT_PORT;
}

void MauMauSettings::save(const std::string& configDir) const {
    Ini ini;
    ini.set("theme", theme);
    ini.set("back", back);
    ini.set("shadows", shadows);
    ini.set("show_playable", showPlayable);
    ini.set("anim_speed", animSpeed);
    ini.set("ai_level", aiLevel);
    ini.set("hand_size", handSize);
    ini.set("jack_on_jack", jackOnJack);
    ini.set("last_host", lastHost);
    ini.set("port", port);
    ini.save(configDir + "/settings.ini", "Open Boardgames – Mau-Mau");
}

}  // namespace maumau
