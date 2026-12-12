// Windows: mitgelieferte Daten neben der exe, Einstellungen unter %APPDATA%,
// Spielstaende und Exporte unter "Gespeicherte Spiele" (XP: "Eigene Dateien").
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

// Vor Windows 10 1903 wirkt das Manifest nicht, und Dateifunktionen lesen
// UTF-8 falsch. Ein Pfad mit Umlauten (etwa im Benutzernamen) weicht dann auf
// seinen kurzen 8.3-Namen aus, der nur aus ASCII besteht.
fs::path portable(const fs::path& p) {
    const std::wstring& wide = p.native();
    bool ascii = true;
    for (wchar_t c : wide) ascii = ascii && c < 0x80;
    if (ascii || GetACP() == CP_UTF8) return p;
    DWORD n = GetShortPathNameW(wide.c_str(), nullptr, 0);
    if (n == 0) return p;
    std::wstring shortName(n, L'\0');
    n = GetShortPathNameW(wide.c_str(), shortName.data(), n);
    if (n == 0 || n >= shortName.size()) return p;
    shortName.resize(n);
    return shortName;
}

fs::path exeDir() {
    std::wstring buf(MAX_PATH, L'\0');
    for (;;) {
        DWORD n = GetModuleFileNameW(nullptr, buf.data(), DWORD(buf.size()));
        if (n == 0) return {};
        if (n < buf.size()) {
            buf.resize(n);
            return portable(fs::path(buf).parent_path());
        }
        buf.resize(buf.size() * 2);  // Pfad laenger als MAX_PATH
    }
}

// Ordner des Nutzers; SHGetKnownFolderPath gibt es erst ab Vista, unter XP
// springt SHGetFolderPathW mit dem alten Ordnerkennzeichen ein.
std::string knownFolder(REFKNOWNFOLDERID id, int xpFolder) {
    using KnownFolderPath = HRESULT(WINAPI*)(REFKNOWNFOLDERID, DWORD, HANDLE, PWSTR*);
    static const auto known = reinterpret_cast<KnownFolderPath>(
        reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"shell32.dll"), "SHGetKnownFolderPath")));
    fs::path base;
    if (known) {
        PWSTR raw = nullptr;
        if (SUCCEEDED(known(id, KF_FLAG_CREATE, nullptr, &raw))) base = raw;
        CoTaskMemFree(raw);
    } else {
        wchar_t buf[MAX_PATH];
        if (SUCCEEDED(SHGetFolderPathW(nullptr, xpFolder | CSIDL_FLAG_CREATE, nullptr, SHGFP_TYPE_CURRENT, buf))) base = buf;
    }
    return base.empty() ? "." : utf8(portable(base) / APP_DIR);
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

std::string configDir() { return knownFolder(FOLDERID_RoamingAppData, CSIDL_APPDATA); }
std::string dataDir() { return knownFolder(FOLDERID_SavedGames, CSIDL_PERSONAL); }  // XP: Eigene Dateien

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

std::string systemLanguage() {
    return PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_GERMAN ? "de" : "en";
}

}  // namespace platform
