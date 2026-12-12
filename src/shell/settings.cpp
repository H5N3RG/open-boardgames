#include "settings.hpp"

#include "ini.hpp"
#include "i18n.hpp"
#include <algorithm>
#include "platform.hpp"

namespace {
std::string file() { return platform::configDir() + "/settings.ini"; }
}  // namespace

void AppSettings::load() {
    Ini ini;
    if (!ini.load(file())) ini.load(platform::legacySettingsFile());
    ini.get("language", language);
    language = std::clamp(language, 0, 2);
    i18n::configure(language, platform::systemLanguage());
    playerName = i18n::tr("Spieler");
    ini.get("fullscreen", fullscreen);
    ini.get("vsync", vsync);
    ini.get("msaa", msaa);
    ini.get("ui_alpha", uiAlpha);
    ini.get("volume", volume);
    ini.get("name", playerName);
    if (playerName.empty()) playerName = i18n::tr("Spieler");
}

void AppSettings::save() const {
    Ini ini;
    ini.set("language", language);
    ini.set("fullscreen", fullscreen);
    ini.set("vsync", vsync);
    ini.set("msaa", msaa);
    ini.set("ui_alpha", uiAlpha);
    ini.set("volume", volume);
    ini.set("name", playerName);
    ini.save(file(), "Open Boardgames – Einstellungen");
}
