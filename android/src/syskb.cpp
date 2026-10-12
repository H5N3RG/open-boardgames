// Systemtastatur-Bruecke: JNI-Gegenstueck zu ChessActivity.java.
// Design: Java sendet bei jeder Aenderung den VOLLTEXT (nativeOnText),
// die Engine holt ihn pro Frame per syskb::sync() ab. Das vertraegt
// Autokorrektur/Swipe und braucht kein Key-Event-Mapping.
// Absturzhaertung: jede JNI-Sequenz schreibt Breadcrumbs in eine Datei im
// internen Speicher; der naechste Start zeigt die letzte Stelle per
// startupNote() an (kein ADB/Root noetig).
#ifdef __ANDROID__

#include "syskb.hpp"

#include <jni.h>

#include <android_native_app_glue.h>

#include <cstdio>
#include <mutex>
#include <vector>

extern "C" struct android_app* GetAndroidApp(void);

namespace syskb {
namespace detail {
std::mutex mu;
std::string pending;   // letzter Volltext aus Java, noch nicht abgeholt
bool havePending = false;
bool done = false;
bool visible = false;
std::string tag;        // aktuell angezeigtes Feld
std::string lastShown;  // zuletzt an Java uebergebener Text
std::string openedTag;  // wofuer showJava() bereits gerufen wurde
void onText(std::string s) {
    std::lock_guard<std::mutex> l(mu);
    pending = std::move(s);
    havePending = true;
}
void onDone() {
    std::lock_guard<std::mutex> l(mu);
    done = true;
}
}  // namespace detail
namespace {

#define g_mu detail::mu
#define g_pending detail::pending
#define g_havePending detail::havePending
#define g_done detail::done
#define g_visible detail::visible
#define g_tag detail::tag
#define g_lastShown detail::lastShown

void crumb(const char* step) {
    // Best effort, nie crashen lassen.
    struct android_app* app = GetAndroidApp();
    if (!app || !app->activity || !app->activity->internalDataPath) return;
    std::string p = std::string(app->activity->internalDataPath) + "/syskb-breadcrumb.log";
    FILE* f = std::fopen(p.c_str(), "a");
    if (!f) return;
    std::fprintf(f, "%s\n", step);
    std::fclose(f);
    // Log klein halten: bei >200 Zeilen kuerzen.
    f = std::fopen(p.c_str(), "r");
    if (!f) return;
    std::vector<std::string> lines;
    char buf[256];
    while (std::fgets(buf, sizeof buf, f)) lines.emplace_back(buf);
    std::fclose(f);
    if (lines.size() > 200) {
        f = std::fopen(p.c_str(), "w");
        if (!f) return;
        for (size_t i = lines.size() - 200; i < lines.size(); i++) std::fputs(lines[i].c_str(), f);
        std::fclose(f);
    }
}

struct Env {
    JNIEnv* e = nullptr;
    bool attached = false;
    JavaVM* vm = nullptr;
};

bool getEnv(Env& out) {
    struct android_app* app = GetAndroidApp();
    if (!app || !app->activity || !app->activity->vm || !app->activity->clazz) return false;
    out.vm = app->activity->vm;
    jint r = out.vm->GetEnv((void**)&out.e, JNI_VERSION_1_6);
    if (r == JNI_OK) return true;
    if (r == JNI_EDETACHED) {
        if (out.vm->AttachCurrentThread(&out.e, nullptr) == JNI_OK) {
            out.attached = true;
            return true;
        }
    }
    return false;
}

void detach(Env& env) {
    if (env.attached && env.vm) env.vm->DetachCurrentThread();
}

void showJava(const std::string& cur, bool digits, const std::string& hint) {
    crumb("show-enter");
    Env env;
    if (!getEnv(env)) {
        crumb("show-noenv");
        return;
    }
    struct android_app* app = GetAndroidApp();
    jobject act = app->activity->clazz;
    jclass cls = env.e->GetObjectClass(act);
    if (!cls) {
        crumb("show-noclass");
        detach(env);
        return;
    }
    jmethodID mid =
        env.e->GetMethodID(cls, "showKeyboard", "(Ljava/lang/String;ZLjava/lang/String;)V");
    if (!mid) {
        crumb("show-nomethod");
        env.e->DeleteLocalRef(cls);
        detach(env);
        return;
    }
    jstring jcur = env.e->NewStringUTF(cur.c_str());
    jstring jhint = env.e->NewStringUTF(hint.c_str());
    crumb("show-call");
    env.e->CallVoidMethod(act, mid, jcur, digits ? JNI_TRUE : JNI_FALSE, jhint);
    if (env.e->ExceptionCheck()) env.e->ExceptionClear();  // IME-Quirks duerfen nie crashen
    crumb("show-done");
    if (jcur) env.e->DeleteLocalRef(jcur);
    if (jhint) env.e->DeleteLocalRef(jhint);
    env.e->DeleteLocalRef(cls);
    detach(env);
}

void hideJava() {
    crumb("hide-enter");
    Env env;
    if (!getEnv(env)) {
        crumb("hide-noenv");
        return;
    }
    struct android_app* app = GetAndroidApp();
    jobject act = app->activity->clazz;
    jclass cls = env.e->GetObjectClass(act);
    if (!cls) {
        detach(env);
        return;
    }
    jmethodID mid = env.e->GetMethodID(cls, "hideKeyboard", "()V");
    if (mid) {
        env.e->CallVoidMethod(act, mid);
        if (env.e->ExceptionCheck()) env.e->ExceptionClear();
        crumb("hide-done");
    } else {
        crumb("hide-nomethod");
    }
    env.e->DeleteLocalRef(cls);
    detach(env);
}

std::string filter(const std::string& s, int maxLen, bool digits) {
    // UTF-8-zeichenweise filtern (kein Byte-Mittenschneiden).
    std::string out;
    int n = 0;
    for (size_t i = 0; i < s.size() && n < maxLen;) {
        unsigned char c = s[i];
        size_t len = 1;
        if ((c & 0x80) == 0) len = 1;
        else if ((c & 0xE0) == 0xC0) len = 2;
        else if ((c & 0xF0) == 0xE0) len = 3;
        else if ((c & 0xF8) == 0xF0) len = 4;
        if (i + len > s.size()) break;
        std::string ch = s.substr(i, len);
        if (digits && !(len == 1 && ch[0] >= '0' && ch[0] <= '9')) {
            i += len;
            continue;
        }
        out += ch;
        n++;
        i += len;
    }
    return out;
}

}  // namespace

bool sync(const std::string& tag, std::string& field, int maxLen, bool digits,
          const std::string& hint) {
    if (tag.empty()) {
        hide();
        return false;
    }
    {
        std::lock_guard<std::mutex> l(g_mu);
        if (tag != g_tag) {
            g_tag = tag;
            g_havePending = false;
            g_done = false;
            g_lastShown = field;
            g_visible = true;
            // JNI unter Lock vermeiden (Attach kann blockieren) -> merken.
        }
    }
    // Neues Feld: Tastatur einmalig oeffnen.
    if (detail::openedTag != tag) {
        detail::openedTag = tag;
        showJava(field, digits, hint);
    } else if (g_lastShown != field && !g_havePending) {
        // Programmatische Aenderung ohne offene Eingabe nachfuehren.
        g_lastShown = field;
        showJava(field, digits, hint);
    }
    std::string p;
    bool have = false;
    {
        std::lock_guard<std::mutex> l(g_mu);
        if (g_havePending) {
            p = g_pending;
            g_havePending = false;
            have = true;
        }
    }
    if (!have) return false;
    std::string f = filter(p, maxLen, digits);
    g_lastShown = f;
    if (f != field) {
        field = f;
        return true;
    }
    return false;
}

void hide() {
    bool was = false;
    {
        std::lock_guard<std::mutex> l(g_mu);
        was = g_visible;
        g_visible = false;
        g_tag.clear();
        g_havePending = false;
    }
    // static-Merker ausserhalb des Locks zuruecksetzen (Funktions-static).
    detail::openedTag.clear();
    if (was) hideJava();
}

bool donePressed() {
    std::lock_guard<std::mutex> l(g_mu);
    bool d = g_done;
    g_done = false;
    return d;
}

std::string startupNote() {
    struct android_app* app = GetAndroidApp();
    if (!app || !app->activity || !app->activity->internalDataPath) return "";
    std::string p = std::string(app->activity->internalDataPath) + "/syskb-breadcrumb.log";
    FILE* f = std::fopen(p.c_str(), "r");
    if (!f) return "";
    std::vector<std::string> lines;
    char buf[256];
    while (std::fgets(buf, sizeof buf, f)) {
        std::string s = buf;
        while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
        if (!s.empty()) lines.push_back(s);
    }
    std::fclose(f);
    if (lines.empty()) return "";
    // Unsauberer Abbruch: letzte Sitzung endete mitten in einer JNI-Sequenz.
    const std::string& last = lines.back();
    bool dirty = last == "show-enter" || last == "show-call" || last == "hide-enter";
    if (!dirty) return "";
    std::string note = "Tastatur-Status: letzte Aktion '" + last + "' nicht abgeschlossen.";
    // Log rotieren, damit die Meldung nur einmal erscheint.
    std::remove(p.c_str());
    return note;
}

}  // namespace syskb

// JNI-Einstiege zu ChessActivity.nativeOnText/nativeOnDone.
// Namen muessen exakt zur Java-Signatur passen, sonst UnsatisfiedLinkError
// (= bisheriger Crash bei jeder Eingabe).
extern "C" {

JNIEXPORT void JNICALL Java_de_chess3d_ChessActivity_nativeOnText(JNIEnv* env, jobject /*thiz*/,
                                                                  jstring text) {
    if (!env || !text) return;
    const char* u = env->GetStringUTFChars(text, nullptr);
    if (!u) return;
    std::string s(u);
    env->ReleaseStringUTFChars(text, u);
    syskb::detail::onText(std::move(s));
}

JNIEXPORT void JNICALL Java_de_chess3d_ChessActivity_nativeOnDone(JNIEnv* /*env*/,
                                                                  jobject /*thiz*/) {
    syskb::detail::onDone();
}

}  // extern "C"

#else
// Desktop-Stub: wird nie gebaut (Datei liegt nur in android/src).
#endif
