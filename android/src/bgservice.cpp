// Brücke zu ChessActivity.startGameService/stopGameService (vgl. syskb.cpp)
// plus Herzschlag-Worker: Solange der Main-Loop steht (Hintergrund),
// pollt/sendet der Worker PINGs, damit Peer und NAT die Session nicht
// für tot erklären. Spielzustand fasst nur der Main-Thread an:
// Empfangenes puffert poll() in lines_, verarbeitet wird nach Rückkehr.
#ifdef __ANDROID__

#include "bgservice.hpp"

#include <jni.h>

#include <atomic>
#include <chrono>
#include <thread>

#include <android_native_app_glue.h>

extern "C" struct android_app* GetAndroidApp(void);

namespace bgservice {
namespace {
bool active = false;
net::Connection* conn = nullptr;
std::thread worker;
std::atomic<bool> run{false};
std::atomic<double> lastFrame{0.0};

double wallNow() {
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}

void call(const char* method) {
    struct android_app* app = GetAndroidApp();
    if (!app || !app->activity || !app->activity->vm || !app->activity->clazz) return;
    JavaVM* vm = app->activity->vm;
    JNIEnv* env = nullptr;
    bool attached = false;
    if (vm->GetEnv((void**)&env, JNI_VERSION_1_6) != JNI_OK) {
        if (vm->AttachCurrentThread(&env, nullptr) != JNI_OK) return;
        attached = true;
    }
    jclass cls = env->GetObjectClass(app->activity->clazz);
    if (cls) {
        jmethodID mid = env->GetMethodID(cls, method, "()V");
        if (mid) {
            env->CallVoidMethod(app->activity->clazz, mid);
            if (env->ExceptionCheck()) env->ExceptionClear();
        }
        env->DeleteLocalRef(cls);
    }
    if (attached) vm->DetachCurrentThread();
}

void workerMain() {
    while (run.load()) {
        for (int i = 0; i < 50 && run.load(); i++)
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        if (!run.load()) break;
        if (wallNow() - lastFrame.load() < 8.0) continue;  // Main-Loop lebt
        if (conn) {
            conn->poll();  // puffert Eingehendes, erkennt Trennung
            conn->send("PING");
        }
    }
}
}  // namespace

void noteFrame() { lastFrame.store(wallNow()); }

void reset() {
    if (active) {
        run.store(false);
        if (worker.joinable()) worker.join();
        active = false;
    }
    conn = nullptr;
    noteFrame();
}

void setActive(bool want, net::Connection* c) {
    if (want && active && c == conn) return;
    if (!want && !active) return;
    if (active) {
        run.store(false);
        if (worker.joinable()) worker.join();
        call("stopGameService");
        active = false;
        conn = nullptr;
    }
    if (want && c) {
        conn = c;
        noteFrame();
        run.store(true);
        worker = std::thread(workerMain);
        call("startGameService");
        active = true;
    }
}

}  // namespace bgservice

#else
#endif
