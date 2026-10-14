#include "render3d.hpp"

#include <algorithm>
#include <cmath>
#include <string>

#include "raymath.h"
#include "rlgl.h"

namespace {

// Zwei Shader-Dialekte: Desktop-GL 3.3 und GLSL ES 1.00 (OpenGL ES 2.0, kennt
// kein "#version 330"). Gewaehlt wird zur Laufzeit anhand der GL-Version.
// Desktop-GL 2.1 (aeltere Windows-Rechner) nimmt die ES-Fassung mit
// vorangestelltem "#version 120"; die Genauigkeitsangaben gelten nur unter GL_ES.
const char* VS = R"(#version 330
in vec3 vertexPosition;
in vec2 vertexTexCoord;
in vec3 vertexNormal;
in vec4 vertexColor;
uniform mat4 mvp;
uniform mat4 matModel;
uniform mat4 matNormal;
out vec3 fragPos;
out vec2 fragTexCoord;
out vec3 fragNormal;
out vec4 fragColor;
void main() {
    fragPos = vec3(matModel * vec4(vertexPosition, 1.0));
    fragTexCoord = vertexTexCoord;
    fragColor = vertexColor;
    fragNormal = normalize(vec3(matNormal * vec4(vertexNormal, 0.0)));
    gl_Position = mvp * vec4(vertexPosition, 1.0);
}
)";

const char* FS = R"(#version 330
in vec3 fragPos;
in vec2 fragTexCoord;
in vec3 fragNormal;
in vec4 fragColor;
uniform sampler2D texture0;
uniform vec4 colDiffuse;
uniform vec3 viewPos;
uniform vec3 lightDir;
uniform vec3 ambient;
uniform float lit;
uniform float specStrength;
uniform float shininess;
out vec4 finalColor;
void main() {
    vec4 base = texture(texture0, fragTexCoord) * colDiffuse * fragColor;
    if (lit < 0.5) { finalColor = base; return; }
    vec3 n = normalize(fragNormal);
    vec3 L = normalize(-lightDir);
    vec3 V = normalize(viewPos - fragPos);
    vec3 H = normalize(L + V);
    float diff = max(dot(n, L), 0.0);
    float fill = max(dot(n, normalize(vec3(0.6, 0.35, 0.7))), 0.0) * 0.22;
    float spec = pow(max(dot(n, H), 0.0), shininess) * specStrength;
    float rim = pow(1.0 - max(dot(n, V), 0.0), 3.0) * 0.28;
    // leichte Verdunkelung nahe dem Brett (Kontaktschatten)
    float ao = mix(0.72, 1.0, clamp(abs(fragPos.y) * 3.0, 0.0, 1.0));
    vec3 c = base.rgb * (ambient + diff * 0.78 + fill) * ao + vec3(spec) + rim * vec3(0.55, 0.65, 0.9);
    finalColor = vec4(c, base.a);
}
)";

const char* VS_ES = R"(#ifdef GL_ES
precision highp float;
#endif
attribute vec3 vertexPosition;
attribute vec2 vertexTexCoord;
attribute vec3 vertexNormal;
attribute vec4 vertexColor;
uniform mat4 mvp;
uniform mat4 matModel;
uniform mat4 matNormal;
varying vec3 fragPos;
varying vec2 fragTexCoord;
varying vec3 fragNormal;
varying vec4 fragColor;
void main() {
    fragPos = vec3(matModel * vec4(vertexPosition, 1.0));
    fragTexCoord = vertexTexCoord;
    fragColor = vertexColor;
    fragNormal = normalize(vec3(matNormal * vec4(vertexNormal, 0.0)));
    gl_Position = mvp * vec4(vertexPosition, 1.0);
}
)";

const char* FS_ES = R"(#ifdef GL_ES
#ifdef GL_FRAGMENT_PRECISION_HIGH
precision highp float;
#else
precision mediump float;
#endif
#endif
varying vec3 fragPos;
varying vec2 fragTexCoord;
varying vec3 fragNormal;
varying vec4 fragColor;
uniform sampler2D texture0;
uniform vec4 colDiffuse;
uniform vec3 viewPos;
uniform vec3 lightDir;
uniform vec3 ambient;
uniform float lit;
uniform float specStrength;
uniform float shininess;
void main() {
    vec4 base = texture2D(texture0, fragTexCoord) * colDiffuse * fragColor;
    if (lit < 0.5) { gl_FragColor = base; return; }
    vec3 n = normalize(fragNormal);
    vec3 L = normalize(-lightDir);
    vec3 V = normalize(viewPos - fragPos);
    vec3 H = normalize(L + V);
    float diff = max(dot(n, L), 0.0);
    float fill = max(dot(n, normalize(vec3(0.6, 0.35, 0.7))), 0.0) * 0.22;
    float spec = pow(max(dot(n, H), 0.0), shininess) * specStrength;
    float rim = pow(1.0 - max(dot(n, V), 0.0), 3.0) * 0.28;
    // leichte Verdunkelung nahe dem Brett (Kontaktschatten)
    float ao = mix(0.72, 1.0, clamp(abs(fragPos.y) * 3.0, 0.0, 1.0));
    vec3 c = base.rgb * (ambient + diff * 0.78 + fill) * ao + vec3(spec) + rim * vec3(0.55, 0.65, 0.9);
    gl_FragColor = vec4(c, base.a);
}
)";

}  // namespace

void LitShader::load() {
    int gl = rlGetVersion();
    if (gl == RL_OPENGL_ES_20 || gl == RL_OPENGL_ES_30) {
        shader = LoadShaderFromMemory(VS_ES, FS_ES);
    } else if (gl == RL_OPENGL_21) {
        std::string vs = std::string("#version 120\n") + VS_ES, fs = std::string("#version 120\n") + FS_ES;
        shader = LoadShaderFromMemory(vs.c_str(), fs.c_str());
    } else {
        shader = LoadShaderFromMemory(VS, FS);
    }
    shader.locs[SHADER_LOC_MATRIX_MODEL] = GetShaderLocation(shader, "matModel");
    shader.locs[SHADER_LOC_MATRIX_NORMAL] = GetShaderLocation(shader, "matNormal");
    locViewPos_ = GetShaderLocation(shader, "viewPos");
    locLit_ = GetShaderLocation(shader, "lit");
    locSpec_ = GetShaderLocation(shader, "specStrength");
    locShine_ = GetShaderLocation(shader, "shininess");
    Vector3 ld = Vector3Normalize({-0.45f, -1.0f, -0.35f});
    Vector3 amb = {0.34f, 0.34f, 0.38f};
    SetShaderValue(shader, GetShaderLocation(shader, "lightDir"), &ld, SHADER_UNIFORM_VEC3);
    SetShaderValue(shader, GetShaderLocation(shader, "ambient"), &amb, SHADER_UNIFORM_VEC3);
}

void LitShader::unload() { UnloadShader(shader); }

void LitShader::use(Model& m) const {
    for (int i = 0; i < m.materialCount; i++) m.materials[i].shader = shader;
}

void LitShader::setViewPos(Vector3 eye) const { SetShaderValue(shader, locViewPos_, &eye, SHADER_UNIFORM_VEC3); }

void LitShader::set(bool lit, float spec, float shine) const {
    float l = lit ? 1.0f : 0.0f;
    SetShaderValue(shader, locLit_, &l, SHADER_UNIFORM_FLOAT);
    SetShaderValue(shader, locSpec_, &spec, SHADER_UNIFORM_FLOAT);
    SetShaderValue(shader, locShine_, &shine, SHADER_UNIFORM_FLOAT);
}

// Seitenverhaeltnis, unterhalb dessen das Brett nicht mehr in die Bildbreite passt
const float FULL_WIDTH_ASPECT = 1.15f;

OrbitCamera::OrbitCamera() {
    cam.up = {0, 1, 0};
    cam.fovy = 40;
    cam.projection = CAMERA_PERSPECTIVE;
}

void OrbitCamera::seekYaw(float want, bool instant) {
    // kuerzesten Drehweg waehlen
    float d = std::remainder(want - yaw, 2 * PI);
    targetYaw_ = yaw + d;
    seeking_ = true;
    if (instant) yaw = targetYaw_;
}

void OrbitCamera::update(float dt, bool input) {
    if (input) {
        if (IsMouseButtonDown(MOUSE_BUTTON_RIGHT) || IsMouseButtonDown(MOUSE_BUTTON_MIDDLE)) {
            Vector2 d = GetMouseDelta();
            yaw -= d.x * 0.006f;
            pitch += d.y * 0.004f;
            seeking_ = false;
        }
        // Touchscreen: Zwei-Finger-Ziehen dreht, Auf-/Zuziehen zoomt.
        // Ein-Finger-Eingaben laufen ueber die Maus-Emulation.
        if (GetTouchPointCount() >= 2) {
            Vector2 a = GetTouchPosition(0), b = GetTouchPosition(1);
            if (havePrevTouch_) {
                Vector2 midPrev = {(prevA_.x + prevB_.x) * 0.5f, (prevA_.y + prevB_.y) * 0.5f};
                Vector2 midNow = {(a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f};
                yaw -= (midNow.x - midPrev.x) * 0.008f;
                pitch += (midNow.y - midPrev.y) * 0.006f;
                float dPrev = Vector2Distance(prevA_, prevB_), dNow = Vector2Distance(a, b);
                if (dPrev > 1.0f && dNow > 1.0f) dist *= dPrev / dNow;
                seeking_ = false;
            }
            prevA_ = a;
            prevB_ = b;
            havePrevTouch_ = true;
        } else {
            havePrevTouch_ = false;
        }
        float rot = (IsKeyDown(KEY_LEFT) || IsKeyDown(KEY_A) ? 1.f : 0.f) -
                    (IsKeyDown(KEY_RIGHT) || IsKeyDown(KEY_D) ? 1.f : 0.f);
        if (rot != 0) { yaw += rot * dt * 1.8f; seeking_ = false; }
        float tilt = (IsKeyDown(KEY_UP) || IsKeyDown(KEY_W) ? 1.f : 0.f) -
                     (IsKeyDown(KEY_DOWN) || IsKeyDown(KEY_S) ? 1.f : 0.f);
        pitch += tilt * dt * 1.2f;
        dist *= 1.0f - GetMouseWheelMove() * 0.08f;
        if (IsKeyDown(KEY_PAGE_UP)) dist *= 1.0f - dt;
        if (IsKeyDown(KEY_PAGE_DOWN)) dist *= 1.0f + dt;
    }
    pitch = std::clamp(pitch, minPitch, maxPitch);
    dist = std::clamp(dist, minDist, maxDist);
    if (autoOrbit) {
        yaw += dt * 0.09f;
        seeking_ = false;
    } else if (seeking_) {
        yaw += (targetYaw_ - yaw) * std::min(1.0f, dt * 4.0f);
        if (std::fabs(targetYaw_ - yaw) < 0.001f) seeking_ = false;
    }
    // Schmales Bild (Hochformat): weiter zuruecktreten, damit das Brett in der
    // Breite im Bild bleibt.
    float aspect = float(GetScreenWidth()) / float(std::max(1, GetScreenHeight()));
    float d = dist * std::max(1.0f, FULL_WIDTH_ASPECT / aspect);
    cam.target = target;
    cam.position = {target.x + d * std::cos(pitch) * std::sin(yaw), d * std::sin(pitch),
                    target.z + d * std::cos(pitch) * std::cos(yaw)};
}

Texture2D makeAlphaTexture(int size, const std::function<float(float, float)>& alphaAt) {
    Image img = GenImageColor(size, size, BLANK);
    Color* px = (Color*)img.data;
    for (int y = 0; y < size; y++)
        for (int x = 0; x < size; x++) {
            float u = (x + 0.5f) / size * 2 - 1, v = (y + 0.5f) / size * 2 - 1;
            float a = std::clamp(alphaAt(u, v), 0.0f, 1.0f);
            px[y * size + x] = {255, 255, 255, (unsigned char)(a * 255)};
        }
    Texture2D t = LoadTextureFromImage(img);
    UnloadImage(img);
    GenTextureMipmaps(&t);
    SetTextureFilter(t, TEXTURE_FILTER_TRILINEAR);
    return t;
}

float smoothstep(float e0, float e1, float x) {
    float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}
