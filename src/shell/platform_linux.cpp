#include "platform.hpp"

#include <cstdlib>
#include <filesystem>
#include <vector>

namespace fs = std::filesystem;

namespace platform {

namespace {
const char* APP_DIR = "openboardgames";

std::string xdg(const char* var, const char* homeFallback) {
    if (const char* x = std::getenv(var); x && *x) return std::string(x) + "/" + APP_DIR;
    if (const char* h = std::getenv("HOME"); h && *h) return std::string(h) + "/" + homeFallback + "/" + APP_DIR;
    return ".";
}
}  // namespace

std::string assetDir() {
    std::vector<fs::path> candidates;
    if (const char* e = std::getenv("OBG_DATA")) candidates.emplace_back(e);
    std::error_code ec;
    fs::path exe = fs::read_symlink("/proc/self/exe", ec);
    if (!ec) {
        fs::path d = exe.parent_path();
        candidates.push_back(d / "../share/openboardgames");
        candidates.push_back(d / "assets");
        candidates.push_back(d / "../assets");
    }
    candidates.emplace_back("assets");
    for (auto& c : candidates)
        if (fs::exists(c / "fonts/DejaVuSans-Bold.ttf")) return fs::weakly_canonical(c).string();
    return "assets";
}

std::string configDir() { return xdg("XDG_CONFIG_HOME", ".config"); }
std::string dataDir() { return xdg("XDG_DATA_HOME", ".local/share"); }

std::string legacySettingsFile() {
    std::string f;
    if (const char* x = std::getenv("XDG_CONFIG_HOME"); x && *x) f = std::string(x) + "/chess3d/settings.ini";
    else if (const char* h = std::getenv("HOME"); h && *h) f = std::string(h) + "/.config/chess3d/settings.ini";
    return !f.empty() && fs::exists(f) ? f : "";
}

std::string join(const std::string& dir, const std::string& rest) {
    return dir.empty() ? rest : dir + "/" + rest;
}

}  // namespace platform
