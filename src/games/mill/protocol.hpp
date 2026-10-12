#pragma once
// Netzwerkprotokoll des Muehlemoduls. Transport: net::Connection (shell/net.hpp),
// eine Nachricht pro Zeile, Standard-Port 5555 (wie die ganze Sammlung).
//
//   HELLO mill/<version> <name>                       Client -> Host
//   WELCOME mill/<version> <hostfarbe w|b> <springen 0|1> <name>
//   MOVE <zug>                                        Notation wie in der Zugliste: d2, d2-d3, d2-d3xa1
//   RESIGN | DRAW_OFFER | DRAW_ACCEPT | DRAW_DECLINE
//   REMATCH | CHAT <text> | PING | BYE | ERROR <text>
//
// Das Spiel steht im Versionsfeld ("mill/1"). Schach sendet dort aus
// Kompatibilitaet mit aelteren Clients nur die Zahl; so erkennen beide Seiten
// sofort, wenn sich zwei verschiedene Spiele verbinden. Empfangene Zuege werden
// immer auf Legalitaet geprueft. Alle Clients (Desktop, Android) muessen
// dieselbe Version sprechen; bei inkompatiblen Aenderungen die Zahl erhoehen.

namespace mill {
constexpr const char* PROTOCOL_TAG = "mill/1";
constexpr int DEFAULT_PORT = 5555;
}  // namespace mill
