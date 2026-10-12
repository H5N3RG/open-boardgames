#include "ini.hpp"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

bool Ini::load(const std::string& path) {
    std::ifstream in(path);
    if (!in) return false;
    std::string line;
    while (std::getline(in, line)) {
        auto eq = line.find('=');
        if (eq == std::string::npos || line[0] == '#') continue;
        kv_[line.substr(0, eq)] = line.substr(eq + 1);
    }
    return true;
}

bool Ini::save(const std::string& path, const std::string& header) const {
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(path).parent_path(), ec);
    std::ofstream o(path);
    o << "# " << header << "\n";
    for (auto& [k, v] : kv_) o << k << "=" << v << "\n";
    return bool(o);
}

void Ini::get(const char* key, bool& v) const {
    if (auto it = kv_.find(key); it != kv_.end()) v = it->second == "1";
}
void Ini::get(const char* key, int& v) const {
    if (auto it = kv_.find(key); it != kv_.end()) v = std::atoi(it->second.c_str());
}
void Ini::get(const char* key, float& v) const {
    if (auto it = kv_.find(key); it != kv_.end()) v = (float)std::atof(it->second.c_str());
}
void Ini::get(const char* key, std::string& v) const {
    if (auto it = kv_.find(key); it != kv_.end()) v = it->second;
}

void Ini::set(const char* key, bool v) { kv_[key] = v ? "1" : "0"; }
void Ini::set(const char* key, int v) { kv_[key] = std::to_string(v); }
void Ini::set(const char* key, float v) {
    std::ostringstream o;
    o << v;
    kv_[key] = o.str();
}
void Ini::set(const char* key, const std::string& v) { kv_[key] = v; }
