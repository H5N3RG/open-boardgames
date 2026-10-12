#pragma once
// Hintergrund-Service-Brücke (nur Android, nur android/src).
// Hält die Netzwerkpartie bei App-Wechsel am Leben (Foreground-Service
// mit Notification, Termux-Muster) und sendet weiter Heartbeats, solange
// der Main-Loop blockiert ist. Timer regelt die Engine-Karenz in main.cpp.
#include "net.hpp"

namespace bgservice {
// Service + Worker nur bei aktiver Netzwerkpartie (Zustandswechsel löst
// genau einen JNI-Aufruf aus, pro Frame nur Bool-Vergleich).
void setActive(bool want, net::Connection* conn = nullptr);
// Muss jedes Frame aus dem Main-Loop kommen (Stillstand = Hintergrund).
void noteFrame();
// Prozess-Recycling: alten Worker/State beim Start verwerfen, damit ein
// überlebender Prozess sauber neu beginnt (kein Crash auf stale conn).
void reset();
}  // namespace bgservice
