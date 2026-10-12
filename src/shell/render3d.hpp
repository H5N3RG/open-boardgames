#pragma once
// Gemeinsame 3D-Helfer fuer Spiele mit raeumlicher Darstellung: beleuchteter
// Shader, Orbit-Kamera und prozedurale Markierungs-Texturen. Was ein Spiel
// damit zeichnet, bleibt seine Sache.
#include <functional>

#include "raylib.h"

// Blinn-Phong mit Fuelllicht, Randlicht und Kontaktschatten nahe y = 0.
// Laeuft unter Desktop-GL 3.3 und OpenGL ES 2.0 (Auswahl zur Laufzeit).
struct LitShader {
    Shader shader{};

    void load();
    void unload();
    void use(Model& m) const;                // Shader allen Materialien des Modells zuweisen
    void setViewPos(Vector3 eye) const;      // einmal pro Frame
    void set(bool lit, float spec = 0.3f, float shine = 32.f) const;  // lit = false: nur Farbe/Textur

private:
    int locViewPos_ = -1, locLit_ = -1, locSpec_ = -1, locShine_ = -1;
};

// Kamera, die um einen Punkt kreist. Maus (rechte/mittlere Taste, Rad),
// Tastatur (Pfeile/WASD, Bild auf/ab) und Zwei-Finger-Gesten.
struct OrbitCamera {
    Camera3D cam{};
    float yaw = 0, pitch = 0.92f, dist = 14.5f;
    float minPitch = 0.2f, maxPitch = 1.5f, minDist = 6.5f, maxDist = 24.0f;
    Vector3 target = {0, -0.3f, 0};
    bool autoOrbit = false;  // langsame Dauerdrehung (Menue-Hintergrund)

    OrbitCamera();
    void seekYaw(float want, bool instant = false);  // auf kuerzestem Weg hindrehen
    void update(float dt, bool input);

private:
    float targetYaw_ = 0;
    bool seeking_ = false;
    bool havePrevTouch_ = false;
    Vector2 prevA_{}, prevB_{};
};

// Weisse Textur, deren Deckkraft alphaAt(u, v) mit u, v in [-1, 1] liefert.
Texture2D makeAlphaTexture(int size, const std::function<float(float, float)>& alphaAt);
float smoothstep(float e0, float e1, float x);
