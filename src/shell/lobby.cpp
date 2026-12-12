#include "shell/i18n.hpp"
#include "lobby.hpp"

#include <algorithm>
#include <cstdlib>
#include <sstream>

#include "audio.hpp"
#include "gui.hpp"
#include "platform.hpp"
#include "raylib.h"
#include "shell.hpp"

namespace {
// Widget-IDs der Lobby; die Host-Optionen des Spiels liegen unter SHELL_ID_BASE.
enum { B_HOST = SHELL_ID_BASE + 300, B_JOIN, B_BACK, B_CANCEL, F_NAME, F_PORT, F_HOST };
}  // namespace

void NetLobby::init(Shell& shell, const std::string& menuKey, std::string* lastHost, int* port, Hooks hooks) {
    shell_ = &shell;
    key_ = menuKey;
    lastHost_ = lastHost;
    port_ = port;
    hooks_ = std::move(hooks);
    portStr_ = std::to_string(*port_);
}

void NetLobby::openMenu() { stage_ = Stage::Menu; }

void NetLobby::applyPort() {
    *port_ = std::clamp(std::atoi(portStr_.c_str()), 1, 65535);
    portStr_ = std::to_string(*port_);
    if (hooks_.saveSettings) hooks_.saveSettings();
}

// Solange eine Verbindung besteht oder aufgebaut wird, soll sie einen Wechsel
// in eine andere App ueberstehen: Die Plattform ruft dann an Stelle der
// ruhenden Hauptschleife, die Gegenseite sieht weiter Lebenszeichen.
void NetLobby::holdInBackground() {
    if (conn_.state() == net::Connection::State::Idle) {
        platform::holdConnection(nullptr);
        return;
    }
    platform::holdConnection([this] {
        conn_.poll();
        if (inMatch_) conn_.send("PING");
    });
}

void NetLobby::host() {
    applyPort();
    if (!conn_.host(*port_)) {
        shell_->message(i18n::tr("Fehler"), conn_.error());
        return;
    }
    localAddrs_ = net::Connection::localAddresses();
    timer_ = 0;
    stage_ = Stage::Hosting;
    holdInBackground();
}

void NetLobby::join() {
    applyPort();
    if (!conn_.connect(*lastHost_, *port_)) {
        shell_->message(i18n::tr("Verbindung fehlgeschlagen"), conn_.error());
        return;
    }
    helloSent_ = false;
    timer_ = 0;
    stage_ = Stage::Joining;
    holdInBackground();
}

void NetLobby::matchStarted(const std::string& peerName) {
    peer_ = peerName;
    inMatch_ = true;
    stage_ = Stage::Idle;
}

void NetLobby::sendChat(const std::string& text) {
    if (text.empty()) return;
    conn_.send("CHAT " + text);
    shell_->toast(shell_->settings().playerName + ": " + text, {200, 230, 255, 255});
}

void NetLobby::close() {
    conn_.close();
    holdInBackground();
    inMatch_ = false;
    if (stage_ == Stage::Hosting || stage_ == Stage::Joining) stage_ = Stage::Menu;
}

void NetLobby::fail(const std::string& why) {
    conn_.close();
    holdInBackground();
    if (inMatch_) {
        shell_->toast(why, gui::col::WARN);
        if (hooks_.lost) hooks_.lost();
    } else {
        if (stage_ != Stage::Idle) stage_ = Stage::Menu;
        shell_->message(i18n::tr("Netzwerk"), why);
    }
}

bool NetLobby::runScreens() {
    using gui::Menu;
    switch (stage_) {
        case Stage::Idle: break;
        case Stage::Menu: {
            Menu m(key_ + "-network");
            m.title(i18n::tr("Netzwerkspiel"))
                .textField(F_NAME, i18n::tr("Dein Name"), &shell_->settings().playerName, 20)
                .textField(F_PORT, "Port", &portStr_, 5, true)
                .space(6)
                .label(i18n::tr("Spiel eröffnen"), gui::col::FOCUS, 22);
            if (hooks_.hostOptions) hooks_.hostOptions(m);
            m.button(B_HOST, i18n::tr("Als Host warten"))
                .space(6)
                .label(i18n::tr("Einem Spiel beitreten"), gui::col::FOCUS, 22)
                .textField(F_HOST, i18n::tr("Adresse des Hosts"), lastHost_, 40)
                .button(B_JOIN, i18n::tr("Verbinden"))
                .space(6)
                .button(B_BACK, i18n::tr("Zurück"))
                .width(600);
            int r = m.run();
            if (r == B_HOST) host();
            else if (r == B_JOIN) join();
            else if (r == B_BACK || r == gui::BACK) {
                applyPort();
                shell_->settings().save();
                stage_ = Stage::Idle;
                return true;
            }
            break;
        }
        case Stage::Hosting: {
            std::string dots(1 + int(GetTime() * 2) % 3, '.');
            std::string addrs;
            for (auto& a : localAddrs_) addrs += (addrs.empty() ? "" : ",  ") + a;
            if (addrs.empty()) addrs = i18n::tr("keine Netzwerkadresse gefunden");
            std::string info = "Port " + std::to_string(*port_);
            if (hooks_.hostSummary) info += "  ·  " + hooks_.hostSummary();
            Menu m(key_ + "-hosting");
            m.title(i18n::tr("Warte auf Gegner") + dots)
                .label(info)
                .label(i18n::tr("Deine Adresse(n): ") + addrs, gui::col::DIM, 20)
                .label(i18n::tr("Der Port muss in der Firewall freigegeben sein."), gui::col::DIM, 16)
                .space(8)
                .button(B_CANCEL, i18n::tr("Abbrechen"))
                .width(560);
            int r = m.run();
            if (r == B_CANCEL || r == gui::BACK) close();
            break;
        }
        case Stage::Joining: {
            std::string dots(1 + int(GetTime() * 2) % 3, '.');
            Menu m(key_ + "-joining");
            m.title(i18n::tr("Verbinde") + dots)
                .label(*lastHost_ + ":" + std::to_string(*port_))
                .space(8)
                .button(B_CANCEL, i18n::tr("Abbrechen"))
                .width(480);
            int r = m.run();
            if (r == B_CANCEL || r == gui::BACK) close();
            break;
        }
    }
    return false;
}

void NetLobby::update(float dt) {
    using State = net::Connection::State;
    if (conn_.state() == State::Idle) return;
    conn_.poll();
    State st = conn_.state();
    timer_ += dt;

    if (st == State::Failed || st == State::Closed) {
        std::string line;
        while (conn_.nextLine(line)) dispatch(line);  // letzte Nachrichten (z.B. BYE) verarbeiten
        if (conn_.state() != State::Idle) fail(conn_.error().empty() ? i18n::tr("Verbindung beendet") : conn_.error());
        return;
    }
    if (stage_ == Stage::Joining) {
        if (st == State::Connected && !helloSent_) {
            conn_.send(hooks_.hello());
            helloSent_ = true;
        }
        if (timer_ > 12) {
            fail(i18n::tr("Zeitüberschreitung beim Verbinden"));
            return;
        }
    }
    if (st != State::Connected) return;

    std::string line;
    while (conn_.nextLine(line)) dispatch(line);

    if (inMatch_ && connected()) {
        if (GetTime() - lastPing_ > 2.0) {
            conn_.send("PING");
            lastPing_ = GetTime();
        }
        if (conn_.secondsSinceReceive() > 15) fail(i18n::tr("Gegner antwortet nicht mehr"));
    }
}

void NetLobby::dispatch(const std::string& line) {
    std::istringstream in(line);
    std::string cmd, rest;
    in >> cmd;
    std::getline(in, rest);
    if (!rest.empty() && rest[0] == ' ') rest.erase(0, 1);

    if (cmd == "PING") return;
    if (cmd == "ERROR") return fail(i18n::tr("Gegenseite: ") + i18n::tr(rest.substr(0, 80)));
    if (inMatch_ && cmd == "CHAT") {
        shell_->toast(peer_ + ": " + rest.substr(0, 120), {170, 210, 255, 255});
        sfx::play(sfx::NOTIFY);
        return;
    }
    if (inMatch_ && cmd == "BYE") return fail(peer_ + i18n::tr(" hat das Spiel verlassen"));
    if (hooks_.line) hooks_.line(line);
}
