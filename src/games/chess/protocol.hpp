#pragma once
// Netzwerkprotokoll des Schachmoduls. Transport: net::Connection (shell/net.hpp),
// Standard-Port 5555.
//
//   HELLO <version> <name>                      Client -> Host
//   WELCOME <version> <hostfarbe w|b> <basis_ms> <inkrement_ms> <name>
//   MOVE <uci> <restzeit_ms>                    Zug inkl. Uhrstand des Ziehenden
//   RESIGN | DRAW_OFFER | DRAW_ACCEPT | DRAW_DECLINE
//   TIMEOUT <w|b> | REMATCH | CHAT <text> | PING | BYE
//
// Das Versionsfeld ist bei Schach eine blosse Zahl (kompatibel zu chess3d-Clients).
// Andere Spiele der Sammlung senden dort "<spiel>/<version>" (z.B. "mill/1"); der
// Host weist sie mit "ERROR Hier wird Schach gespielt" ab.
//
// Alle Clients (Desktop, Android) muessen dieselbe Version sprechen; bei
// inkompatiblen Aenderungen PROTOCOL_VERSION erhoehen.

namespace chess {
constexpr int PROTOCOL_VERSION = 1;
constexpr int DEFAULT_PORT = 5555;
}  // namespace chess
