#pragma once
// Kleine key=value-Datei fuer Einstellungen (Shell und Spiele).
#include <map>
#include <string>

class Ini {
public:
    bool load(const std::string& path);
    bool save(const std::string& path, const std::string& header) const;  // legt das Verzeichnis an

    // Lesen: Wert bleibt unveraendert, wenn der Schluessel fehlt
    void get(const char* key, bool& v) const;
    void get(const char* key, int& v) const;
    void get(const char* key, float& v) const;
    void get(const char* key, std::string& v) const;

    void set(const char* key, bool v);
    void set(const char* key, int v);
    void set(const char* key, float v);
    void set(const char* key, const std::string& v);

private:
    std::map<std::string, std::string> kv_;
};
