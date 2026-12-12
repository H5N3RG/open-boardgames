// Android: Dateien im App-Speicher, Bildschirmtastatur und Hintergrunddienst.
// Gegenstueck auf der Java-Seite: android/app/src/main/java/de/openboardgames/.
#include "platform.hpp"

#include <android/configuration.h>
#include <android/looper.h>
#include <android_native_app_glue.h>
#include <jni.h>
#include <unistd.h>

#include <atomic>
#include <chrono>
#include <mutex>
#include <thread>

extern "C" struct android_app* GetAndroidApp(void);  // raylib

namespace platform {

namespace {

ANativeActivity* activity() {
    android_app* app = GetAndroidApp();
    return app ? app->activity : nullptr;
}

// ---- Aufrufe in die Activity (MainActivity.java)

// JNI-Umgebung des aufrufenden Threads; haengt ihn fuer die Dauer des Aufrufs an.
struct Jni {
    JavaVM* vm = nullptr;
    JNIEnv* env = nullptr;
    jobject self = nullptr;
    bool attached = false;

    Jni() {
        ANativeActivity* a = activity();
        if (!a || !a->vm || !a->clazz) return;
        vm = a->vm;
        self = a->clazz;
        if (vm->GetEnv((void**)&env, JNI_VERSION_1_6) == JNI_OK) return;
        if (vm->AttachCurrentThread(&env, nullptr) == JNI_OK) attached = true;
        else env = nullptr;
    }
    ~Jni() {
        if (attached) vm->DetachCurrentThread();
    }

    jmethodID method(const char* name, const char* signature) {
        if (!env) return nullptr;
        jclass cls = env->GetObjectClass(self);
        jmethodID id = env->GetMethodID(cls, name, signature);
        env->DeleteLocalRef(cls);
        if (env->ExceptionCheck()) env->ExceptionClear();
        return id;
    }
    void done() {
        if (env->ExceptionCheck()) env->ExceptionClear();  // Eigenheiten der Tastatur-App duerfen nie abstuerzen lassen
    }
};

void callActivity(const char* name) {
    Jni jni;
    if (jmethodID id = jni.method(name, "()V")) {
        jni.env->CallVoidMethod(jni.self, id);
        jni.done();
    }
}

// ---- Bildschirmtastatur
//
// Die Activity haelt ein unsichtbares Eingabefeld als Ziel der Tastatur und
// meldet bei jeder Aenderung dessen ganzen Inhalt. Der Abgleich ganzer Texte
// vertraegt Autokorrektur und Wischeingabe, ohne Tastencodes zu uebersetzen.

std::mutex inputMutex;  // schuetzt, was der UI-Thread der Activity schreibt
std::string inputPending;
bool inputHavePending = false, inputDone = false;
std::string inputTag, inputShown;  // nur Hauptschleife

void showKeyboard(const std::string& text, int maxLen, bool digitsOnly, const std::string& hint) {
    Jni jni;
    jmethodID id = jni.method("showKeyboard", "(Ljava/lang/String;IZLjava/lang/String;)V");
    if (!id) return;
    jstring jtext = jni.env->NewStringUTF(text.c_str());
    jstring jhint = jni.env->NewStringUTF(hint.c_str());
    jni.env->CallVoidMethod(jni.self, id, jtext, jint(maxLen), jboolean(digitsOnly), jhint);
    jni.done();
    jni.env->DeleteLocalRef(jtext);
    jni.env->DeleteLocalRef(jhint);
}

// Auf maxLen Zeichen (nicht Bytes) kuerzen und bei Bedarf nur Ziffern durchlassen
std::string clip(const std::string& s, int maxLen, bool digitsOnly) {
    std::string out;
    int count = 0;
    for (size_t i = 0; i < s.size() && count < maxLen;) {
        unsigned char c = s[i];
        size_t len = c < 0x80 ? 1 : (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : 4;
        if (i + len > s.size()) break;
        if (!digitsOnly || (c >= '0' && c <= '9')) {
            out.append(s, i, len);
            count++;
        }
        i += len;
    }
    return out;
}

// ---- Verbindung im Hintergrund halten

std::mutex holdMutex;  // schuetzt heartbeat und trennt ihn von der Hauptschleife
std::function<void()> heartbeat;
double lastFrame = 0;
bool serviceRunning = false, watcherStarted = false;

double now() {
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}

// Ruht die Hauptschleife (App im Hintergrund), uebernimmt dieser Thread die
// Lebenszeichen. Er laeuft ab der ersten Netzwerknutzung bis zum Prozessende.
void watch() {
    for (;;) {
        std::this_thread::sleep_for(std::chrono::seconds(1));
        std::lock_guard<std::mutex> lock(holdMutex);
        if (!heartbeat || now() - lastFrame < 4.0) continue;
        heartbeat();
        lastFrame = now();  // naechstes Lebenszeichen in vier Sekunden
    }
}

}  // namespace

// ================================================================ Orte

// Mitgelieferte Daten liegen im APK und werden von raylib ueber den
// AssetManager gelesen: Pfade relativ, ohne fuehrenden '/'.
std::string assetDir() { return ""; }

std::string configDir() {
    ANativeActivity* a = activity();
    return std::string(a && a->internalDataPath ? a->internalDataPath : ".") + "/config";
}

// Spielstaende und Exporte dorthin, wo der Nutzer sie mit einem Dateimanager
// erreicht (Android/data/<Paket>/files), sonst in den internen Speicher.
std::string dataDir() {
    ANativeActivity* a = activity();
    if (a && a->externalDataPath) return a->externalDataPath;
    return std::string(a && a->internalDataPath ? a->internalDataPath : ".") + "/data";
}

std::string legacySettingsFile() { return ""; }

std::string join(const std::string& dir, const std::string& rest) {
    return dir.empty() ? rest : dir + "/" + rest;
}

// ================================================================ Bedienung

bool touch() { return true; }
bool windowed() { return false; }

float density() {
    android_app* app = GetAndroidApp();
    int dpi = app && app->config ? AConfiguration_getDensity(app->config) : 0;
    if (dpi <= 0 || dpi >= ACONFIGURATION_DENSITY_ANY) return 2.0f;
    return dpi / 160.0f;
}

bool textInput(const std::string& tag, std::string& field, int maxLen, bool digitsOnly, const std::string& hint) {
    bool pending;
    std::string text;
    {
        std::lock_guard<std::mutex> lock(inputMutex);
        if (tag != inputTag) inputHavePending = inputDone = false;  // Reste des vorigen Felds
        pending = inputHavePending;
        text = inputPending;
        inputHavePending = false;
    }
    if (tag != inputTag || (!pending && field != inputShown)) {
        // neues Feld, oder das Spiel hat den Inhalt selbst geaendert
        inputTag = tag;
        inputShown = field;
        showKeyboard(field, maxLen, digitsOnly, hint);
        return false;
    }
    if (!pending) return false;
    inputShown = clip(text, maxLen, digitsOnly);
    if (inputShown == field) return false;
    field = inputShown;
    return true;
}

bool textInputDone() {
    std::lock_guard<std::mutex> lock(inputMutex);
    bool done = inputDone;
    inputDone = false;
    return done;
}

void endTextInput() {
    if (inputTag.empty()) return;
    inputTag.clear();
    inputShown.clear();
    callActivity("hideKeyboard");
}

// ================================================================ Lebenszyklus

void frame() {
    std::lock_guard<std::mutex> lock(holdMutex);  // wartet ein laufendes Lebenszeichen ab
    lastFrame = now();
}

void holdConnection(std::function<void()> beat) {
    bool want = bool(beat);
    {
        std::lock_guard<std::mutex> lock(holdMutex);
        heartbeat = std::move(beat);
        lastFrame = now();
    }
    if (want && !watcherStarted) {
        watcherStarted = true;
        std::thread(watch).detach();
    }
    if (want == serviceRunning) return;
    serviceRunning = want;
    // Vordergrunddienst: ohne ihn friert Android den Prozess im Hintergrund ein
    callActivity(want ? "startGameService" : "stopGameService");
}

// Der Prozess soll mit der Activity enden. Bliebe er liegen, traefe ein
// spaeterer Start auf den alten Zustand von raylib und der Anwendung.
void shutdown() {
    holdConnection(nullptr);
    android_app* app = GetAndroidApp();
    if (app) {
        ANativeActivity_finish(app->activity);
        double deadline = now() + 2.0;
        while (!app->destroyRequested && now() < deadline) {
            android_poll_source* source = nullptr;
            if (ALooper_pollOnce(50, nullptr, nullptr, (void**)&source) >= 0 && source) source->process(app, source);
        }
    }
    _exit(0);
}

std::string systemLanguage() {
    Jni jni;
    auto id = jni.method("systemLanguage", "()Ljava/lang/String;");
    if (!id) return {};
    auto value = static_cast<jstring>(jni.env->CallObjectMethod(jni.self, id));
    if (jni.env->ExceptionCheck()) { jni.done(); return {}; }
    if (!value) return {};
    const char* chars = jni.env->GetStringUTFChars(value, nullptr);
    std::string result = chars ? chars : "";
    if (chars) jni.env->ReleaseStringUTFChars(value, chars);
    jni.env->DeleteLocalRef(value);
    jni.done();
    return result;
}

}  // namespace platform

// Rueckmeldungen der Activity (UI-Thread)
extern "C" {

JNIEXPORT void JNICALL Java_de_openboardgames_MainActivity_nativeOnText(JNIEnv* env, jobject, jstring text) {
    if (!text) return;
    const char* utf = env->GetStringUTFChars(text, nullptr);
    if (!utf) return;
    std::lock_guard<std::mutex> lock(platform::inputMutex);
    platform::inputPending = utf;
    platform::inputHavePending = true;
    env->ReleaseStringUTFChars(text, utf);
}

JNIEXPORT void JNICALL Java_de_openboardgames_MainActivity_nativeOnDone(JNIEnv*, jobject) {
    std::lock_guard<std::mutex> lock(platform::inputMutex);
    platform::inputDone = true;
}

}  // extern "C"
