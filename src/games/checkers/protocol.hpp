#pragma once
// Netzwerkprotokoll des Damemoduls. Transport und die gemeinsamen Zeilen
// (PING, CHAT, BYE, ERROR) uebernimmt die Lobby der Shell (shell/lobby.hpp).
//
//   HELLO checkers/<version> <name>                   Client -> Host
//   WELCOME checkers/<version> <hostfarbe w|b> <name>
//   MOVE <zug>                                        Notation wie in der Zugliste: c3-d4, c3xe5xg7
//   RESIGN | DRAW_OFFER | DRAW_ACCEPT | DRAW_DECLINE | REMATCH
//
// Empfangene Zuege werden immer auf Legalitaet geprueft. Alle Clients (Desktop,
// Android) muessen dieselbe Version sprechen; bei inkompatiblen Aenderungen
// (auch an den Spielregeln) die Zahl erhoehen.

namespace checkers {
constexpr const char* PROTOCOL_TAG = "checkers/1";
constexpr int DEFAULT_PORT = 5555;
}  // namespace checkers
