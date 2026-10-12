#pragma once
// Nicht-blockierende TCP-Verbindung mit zeilenbasiertem Protokoll.
//
// Protokoll (eine Nachricht pro Zeile, UTF-8):
//   HELLO <version> <name>                      Client -> Host
//   WELCOME <version> <hostfarbe w|b> <basis_ms> <inkrement_ms> <name>
//   MOVE <uci> <restzeit_ms>                    Zug inkl. Uhrstand des Ziehenden
//   RESIGN | DRAW_OFFER | DRAW_ACCEPT | DRAW_DECLINE
//   TIMEOUT <w|b> | REMATCH | CHAT <text> | PING | BYE
#include <deque>
#include <string>
#include <vector>
#ifdef __ANDROID__
#include <mutex>  // Herzschlag-Thread (bgservice): drahtneutral, nur Serialisierung
#endif

namespace net {

constexpr int PROTOCOL_VERSION = 1;

class Connection {
public:
    enum class State { Idle, Listening, Connecting, Connected, Closed, Failed };

    ~Connection() { close(); }
    bool host(int port);
    bool connect(const std::string& host, int port);
    void poll();  // jedes Frame aufrufen
    void send(const std::string& line);
    bool nextLine(std::string& out);
    void close();

    State state() const { return state_; }
    const std::string& error() const { return error_; }
    const std::string& peer() const { return peer_; }
    double secondsSinceReceive() const;

    static std::vector<std::string> localAddresses();

private:
    int listenFd_ = -1, fd_ = -1;
    State state_ = State::Idle;
    std::string error_, peer_, inbuf_, outbuf_;
    std::deque<std::string> lines_;
    double lastRecv_ = 0;
    void fail(const std::string& msg);
    void flush();
#ifdef __ANDROID__
    // Serialisiert Main-Thread gegen Herzschlag-Thread. flush()/fail() sind
    // interne Helfer und setzen gehaltenen Lock voraus (kein Doppel-Lock!).
    // Rekursiv, da host()/connect() intern close() rufen.
    mutable std::recursive_mutex mu_;
#endif
};

}  // namespace net
