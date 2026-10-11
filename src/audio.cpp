#include "audio.hpp"

#include <cmath>
#include <cstdlib>
#include <functional>
#include <vector>

#include "raylib.h"

namespace sfx {
namespace {
constexpr int RATE = 44100;
Sound sounds[COUNT];
bool ready = false;
float volume = 0.7f;

Sound synth(float seconds, const std::function<float(float)>& fn) {
    int n = int(seconds * RATE);
    std::vector<short> data(n);
    for (int i = 0; i < n; i++) {
        float v = fn(float(i) / RATE);
        data[i] = short(std::fmax(-1.f, std::fmin(1.f, v)) * 32000);
    }
    Wave w{};
    w.frameCount = (unsigned)n;
    w.sampleRate = RATE;
    w.sampleSize = 16;
    w.channels = 1;
    w.data = data.data();
    return LoadSoundFromWave(w);  // kopiert die Daten
}

float noise() { return float(std::rand()) / RAND_MAX * 2.f - 1.f; }
float tone(float f, float t) { return std::sin(6.2831853f * f * t); }

// Holzklotz: gedaempfte tiefe Resonanzen + kurzer Anschlag
float wood(float t, float pitch) {
    float body = 0.55f * tone(190 * pitch, t) * std::exp(-t * 38) +
                 0.30f * tone(420 * pitch, t) * std::exp(-t * 60) +
                 0.15f * tone(910 * pitch, t) * std::exp(-t * 90);
    float click = noise() * std::exp(-t * 400) * 0.35f;
    return body + click;
}
}  // namespace

void init() {
    InitAudioDevice();
    if (!IsAudioDeviceReady()) return;
    sounds[MOVE] = synth(0.18f, [](float t) { return wood(t, 1.0f); });
    sounds[CAPTURE] = synth(0.28f, [](float t) {
        return wood(t, 1.25f) * 0.8f + (t > 0.06f ? wood(t - 0.06f, 0.9f) * 0.8f : 0.f);
    });
    sounds[CHECK] = synth(0.6f, [](float t) {
        return 0.35f * (tone(880, t) + 0.6f * tone(1320, t) + 0.3f * tone(1760, t)) * std::exp(-t * 6) *
               std::fmin(1.f, t * 200);
    });
    sounds[CLICK] = synth(0.06f, [](float t) {
        return 0.4f * tone(1400, t) * std::exp(-t * 80) + noise() * 0.1f * std::exp(-t * 300);
    });
    sounds[FOCUS] = synth(0.04f, [](float t) { return 0.18f * tone(2100, t) * std::exp(-t * 120); });
    sounds[GAME_END] = synth(1.2f, [](float t) {
        const float notes[4] = {523.25f, 659.25f, 783.99f, 1046.5f};
        float v = 0;
        for (int i = 0; i < 4; i++) {
            float s = t - i * 0.12f;
            if (s > 0) v += 0.25f * tone(notes[i], s) * std::exp(-s * 3.5f) * std::fmin(1.f, s * 300);
        }
        return v;
    });
    sounds[NOTIFY] = synth(0.35f, [](float t) {
        float v = 0.3f * tone(988, t) * std::exp(-t * 12);
        if (t > 0.1f) v += 0.3f * tone(1319, t - 0.1f) * std::exp(-(t - 0.1f) * 12);
        return v;
    });
    ready = true;
    setVolume(volume);
}

void shutdown() {
    if (!ready) return;
    for (auto& s : sounds) UnloadSound(s);
    CloseAudioDevice();
    ready = false;
}

void play(Id id) {
    if (ready && volume > 0.001f) PlaySound(sounds[id]);
}

void setVolume(float v) {
    volume = v;
    if (ready) SetMasterVolume(v);
}

}  // namespace sfx
