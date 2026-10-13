// Windows: mitgelieferte Daten neben der exe, Einstellungen unter %APPDATA%,
// Spielstaende und Exporte unter "Gespeicherte Spiele".
#include "platform.hpp"

#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <knownfolders.h>
#include <shlobj.h>

#include <cstdlib>
#include <filesystem>
#include <vector>

namespace fs = std::filesystem;

namespace platform {

namespace {
const wchar_t* APP_DIR = L"Open Boardgames";

// Pfade verlassen diese Datei als UTF-8; das Manifest der exe stellt die
// Laufzeitbibliothek darauf ein (packaging/windows/openboardgames.manifest).
std::string utf8(const fs::path& p) {
    std::u8string s = p.u8string();
    return std::string(s.begin(), s.end());
}

fs::path exeDir() {
    std::wstring buf(MAX_PATH, L'\0');
    for (;;) {
        DWORD n = GetModuleFileNameW(nullptr, buf.data(), DWORD(buf.size()));
        if (n == 0) return {};
        if (n < buf.size()) {
            buf.resize(n);
            return fs::path(buf).parent_path();
        }
        buf.resize(buf.size() * 2);  // Pfad laenger als MAX_PATH
    }
}

std::string knownFolder(REFKNOWNFOLDERID id) {
    PWSTR raw = nullptr;
    fs::path dir;
    if (SUCCEEDED(SHGetKnownFolderPath(id, KF_FLAG_CREATE, nullptr, &raw))) dir = fs::path(raw) / APP_DIR;
    CoTaskMemFree(raw);
    return dir.empty() ? "." : utf8(dir);
}
}  // namespace

std::string assetDir() {
    std::vector<fs::path> candidates;
    if (const char* e = std::getenv("OBG_DATA")) candidates.emplace_back(e);
    if (fs::path d = exeDir(); !d.empty()) {
        candidates.push_back(d / L"assets");
        candidates.push_back(d / L".." / L"assets");
    }
    candidates.emplace_back("assets");
    std::error_code ec;
    for (auto& c : candidates)
        if (fs::exists(c / L"fonts" / L"DejaVuSans-Bold.ttf", ec)) return utf8(fs::weakly_canonical(c, ec));
    return "assets";
}

std::string configDir() { return knownFolder(FOLDERID_RoamingAppData); }
std::string dataDir() { return knownFolder(FOLDERID_SavedGames); }

std::string legacySettingsFile() { return ""; }  // die Vorgaengeranwendung gab es unter Windows nicht

std::string join(const std::string& dir, const std::string& rest) {
    return dir.empty() ? rest : dir + "/" + rest;
}

bool touch() { return false; }
float density() { return 0.0f; }
bool windowed() { return true; }

bool textInput(const std::string&, std::string&, int, bool, const std::string&) { return false; }
bool textInputDone() { return false; }
void endTextInput() {}

void frame() {}
void holdConnection(std::function<void()>) {}
void shutdown() {}

}  // namespace platform
