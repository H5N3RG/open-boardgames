#pragma once
// Netzwerkprotokoll des Mau-Mau-Moduls. Transport und die gemeinsamen Zeilen
// (PING, CHAT, BYE, ERROR) uebernimmt die Lobby der Shell (shell/lobby.hpp).
//
// Anders als bei den Brettspielen gibt es verdeckte Karten. Deshalb fuehrt nur
// der Host die Partie: Er mischt, gibt und prueft. Der Gast erfaehrt allein,
// was er am Tisch saehe – die eigene Hand, die oberste Ablagekarte und die
// Anzahl der Karten des Gegners.
//
//   HELLO maumau/<version> <name>                        Gast -> Host
//   WELCOME maumau/<version> <handgroesse> <bube-auf-bube 0|1> <name>
//   DEAL                                                 Host -> Gast: neue Runde, Tisch leeren
//   STATE <amzug 0|1> <gezogen 0|1> <ziehen> <wunsch -|c|d|h|s> <talon> <ablage> <oben>
//         <gegnerkarten> <sieger -|0|1> <n> <karte>...   Host -> Gast, aus Sicht des Gastes
//   PLAY <karte> [farbe] | DRAW | PASS                   Gast -> Host
//   REMATCH                                              beide; sobald beide wollen, gibt der Host neu
//
// Karten: Farbe c d h s (Kreuz, Karo, Herz, Pik) + Wert 7 8 9 10 J Q K A, z.B. h7, sJ.
// Alle Clients (Desktop, Android) muessen dieselbe Version sprechen; bei
// inkompatiblen Aenderungen (auch an den Spielregeln) die Zahl erhoehen.

namespace maumau {
constexpr const char* PROTOCOL_TAG = "maumau/1";
constexpr int DEFAULT_PORT = 5555;
}  // namespace maumau
