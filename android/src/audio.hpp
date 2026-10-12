#pragma once
// Prozedural erzeugte Klangeffekte (keine Audiodateien noetig).

namespace sfx {
enum Id { MOVE, CAPTURE, CHECK, CLICK, FOCUS, GAME_END, NOTIFY, COUNT };
void init();
void shutdown();
void play(Id id);
void setVolume(float v);
}  // namespace sfx
