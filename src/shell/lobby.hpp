#pragma once
// Netzwerk-Lobby fuer Zwei-Spieler-Partien: Verbindungsmenue, Warten/Verbinden,
// Verbindungsueberwachung und die bei allen Spielen gleichen Nachrichten.
//
// Die Lobby kuemmert sich um den Weg bis zur stehenden Verbindung und haelt
// sie am Leben. Was die Spiele miteinander reden (Handshake-Inhalt, Zuege,
// Remis, Revanche …), bestimmt jedes Spiel selbst ueber die Hooks.
//
// Von der Lobby selbst behandelte Zeilen (in jedem Spielprotokoll gleich):
//   PING            Lebenszeichen, alle 2 s waehrend der Partie
//   CHAT <text>     wird als Meldung angezeigt
//   BYE             Gegenseite hat das Spiel verlassen
//   ERROR <text>    Gegenseite lehnt ab; Verbindung wird beendet
#include <functional>
#include <string>
#include <vector>

#include "net.hpp"

namespace gui {
class Menu;
}
class Shell;

class NetLobby {
public:
    enum class Stage { Idle, Menu, Hosting, Joining };

    struct Hooks {
        std::function<void(gui::Menu&)> hostOptions;       // eigene Widgets unter "Spiel eroeffnen" (IDs < SHELL_ID_BASE)
        std::function<std::string()> hostSummary;          // optional: Zusatz im Wartebildschirm, z.B. Bedenkzeit
        std::function<std::string()> hello;                // erste Zeile des Beitretenden nach dem Verbinden
        std::function<void(const std::string&)> line;      // jede empfangene Zeile, die die Lobby nicht selbst behandelt
        std::function<void()> lost;                        // Verbindung waehrend der Partie verloren (bereits gemeldet)
        std::function<void()> saveSettings;                // Adresse/Port wurden geaendert
    };

    // lastHost und port gehoeren zu den Einstellungen des Spiels und muessen die Lobby ueberleben.
    void init(Shell& shell, const std::string& menuKey, std::string* lastHost, int* port, Hooks hooks);

    void openMenu();
    bool runScreens();        // zeichnet Menue/Warten/Verbinden; true, sobald "Zurueck" gewaehlt wurde
    void update(float dt);    // jedes Frame
    void host();              // wie die Schaltflaechen im Menue
    void join();

    Stage stage() const { return stage_; }
    bool connected() const { return conn_.state() == net::Connection::State::Connected; }

    // Das Spiel meldet, dass der Handshake geklappt hat und die Partie laeuft.
    void matchStarted(const std::string& peerName);
    const std::string& peerName() const { return peer_; }

    void send(const std::string& line) { conn_.send(line); }
    void sendChat(const std::string& text);
    void fail(const std::string& why);  // Protokollfehler: melden und Verbindung beenden
    void close();                       // Spiel verlassen bzw. abbrechen

private:
    Shell* shell_ = nullptr;
    std::string key_;
    std::string* lastHost_ = nullptr;
    int* port_ = nullptr;
    Hooks hooks_;
    net::Connection conn_;
    Stage stage_ = Stage::Idle;
    bool inMatch_ = false, helloSent_ = false;
    double timer_ = 0, lastPing_ = 0;
    std::string portStr_, peer_;
    std::vector<std::string> localAddrs_;

    void applyPort();
    void holdInBackground();
    void dispatch(const std::string& line);
};
