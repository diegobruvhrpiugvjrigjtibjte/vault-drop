// The door between the core and Java.
#include <jni.h>

#include <cstdlib>
#include <cstring>
#include <string>

#include "api.h"
#include "files.h"

static JavaVM* vm;
static jclass core;
static jmethodID hear, normal, open_;
static VaultDrop* drop_;

/** The environment of this thread: the threads of the core are tied to Java the first time and freed when they end. */
static JNIEnv* env() {
    struct Tie { bool mine = false; ~Tie() { if (mine) vm->DetachCurrentThread(); } };
    static thread_local Tie tie;
    JNIEnv* e = nullptr;
    if (vm->GetEnv(reinterpret_cast<void**>(&e), JNI_VERSION_1_6) != JNI_OK) { if (vm->AttachCurrentThread(&e, nullptr) != JNI_OK) return nullptr; tie.mine = true; }
    return e;
}
// Texts go through as bytes: the texts of JNI cannot hold every sign (emoji are written in another way).
static jbyteArray bytes(JNIEnv* e, const char* s) { jsize n = jsize(strlen(s)); jbyteArray a = e->NewByteArray(n); if (a) e->SetByteArrayRegion(a, 0, n, reinterpret_cast<const jbyte*>(s)); return a; }
static std::string text(JNIEnv* e, jbyteArray a) { std::string s(size_t(e->GetArrayLength(a)), 0); e->GetByteArrayRegion(a, 0, jsize(s.size()), reinterpret_cast<jbyte*>(&s[0])); return s; }
static jfloatArray floats(JNIEnv* e, const float* v, size_t n) { jfloatArray a = e->NewFloatArray(jsize(n)); if (a) e->SetFloatArrayRegion(a, 0, jsize(n), v); return a; }
static bool calm(JNIEnv* e) { if (!e->ExceptionCheck()) return true; e->ExceptionClear(); return false; }

extern "C" {
JNIEXPORT jint JNI_OnLoad(JavaVM* v, void*) {
    vm = v;
    JNIEnv* e = env();
    core = static_cast<jclass>(e->NewGlobalRef(e->FindClass("com/vaultsemplice/drop/Core")));
    hear = e->GetStaticMethodID(core, "hear", "([B)V");
    normal = e->GetStaticMethodID(core, "normal", "([B)[B");
    open_ = e->GetStaticMethodID(core, "open", "([B)I");
    return JNI_VERSION_1_6;
}
JNIEXPORT jboolean JNICALL Java_com_vaultsemplice_drop_Core_start(JNIEnv* e, jclass, jbyteArray setup) {
    drop::openUri = [](const std::string& uri) -> int {
        JNIEnv* x = env();
        if (!x) return -1;
        jbyteArray a = bytes(x, uri.c_str());
        int fd = x->CallStaticIntMethod(core, open_, a);
        x->DeleteLocalRef(a);
        return calm(x) ? fd : -1;
    };
    drop_ = vd_start(text(e, setup).c_str(), [](const char* json, void*) {
        JNIEnv* x = env();
        if (!x) return;
        jbyteArray a = bytes(x, json);
        x->CallStaticVoidMethod(core, hear, a);
        calm(x);
        x->DeleteLocalRef(a);
    }, nullptr, [](const char* t) -> char* {
        JNIEnv* x = env();
        if (!x) return nullptr;
        jbyteArray a = bytes(x, t);
        auto b = static_cast<jbyteArray>(x->CallStaticObjectMethod(core, normal, a));
        x->DeleteLocalRef(a);
        if (!calm(x) || !b) return nullptr;
        char* out = strdup(text(x, b).c_str());
        x->DeleteLocalRef(b);
        return out;
    });
    return drop_ != nullptr;
}
JNIEXPORT void JNICALL Java_com_vaultsemplice_drop_Core_say(JNIEnv* e, jclass, jbyteArray m) { if (drop_) vd_send(drop_, text(e, m).c_str()); }
JNIEXPORT jfloatArray JNICALL Java_com_vaultsemplice_drop_Core_frame(JNIEnv* e, jclass, jfloat w, jfloat h, jfloat bottom, jboolean dark, jboolean still) {
    size_t n = 0;
    const float* v = drop_ ? vd_frame(drop_, w, h, bottom, dark, still, &n) : nullptr;
    return floats(e, v, v ? n : 0);
}
JNIEXPORT jbyteArray JNICALL Java_com_vaultsemplice_drop_Core_frameText(JNIEnv* e, jclass, jint k) { return bytes(e, drop_ ? vd_frame_text(drop_, k) : ""); }
JNIEXPORT jstring JNICALL Java_com_vaultsemplice_drop_Core_at(JNIEnv* e, jclass, jfloat x, jfloat y) { return e->NewStringUTF(drop_ ? vd_at(drop_, x, y) : ""); }
JNIEXPORT void JNICALL Java_com_vaultsemplice_drop_Core_hover(JNIEnv* e, jclass, jstring id) { const char* s = e->GetStringUTFChars(id, nullptr); if (drop_) vd_hover(drop_, s); e->ReleaseStringUTFChars(id, s); }
JNIEXPORT jstring JNICALL Java_com_vaultsemplice_drop_Core_hold(JNIEnv* e, jclass, jboolean on, jfloat x, jfloat y, jint files) { return e->NewStringUTF(drop_ ? vd_hold(drop_, on, x, y, files) : ""); }
JNIEXPORT jfloatArray JNICALL Java_com_vaultsemplice_drop_Core_icon(JNIEnv* e, jclass, jstring name, jfloat size, jfloat r, jfloat g, jfloat b) {
    const char* s = e->GetStringUTFChars(name, nullptr);
    size_t n = 0;
    const float* v = vd_icon(s, size, r, g, b, &n);
    e->ReleaseStringUTFChars(name, s);
    return floats(e, v, v ? n : 0);
}
JNIEXPORT jbyteArray JNICALL Java_com_vaultsemplice_drop_Core_sound(JNIEnv* e, jclass, jstring kind) {
    const char* s = e->GetStringUTFChars(kind, nullptr);
    size_t n = 0;
    const uint8_t* v = vd_sound(s, &n);
    e->ReleaseStringUTFChars(kind, s);
    jbyteArray a = e->NewByteArray(jsize(n));
    if (a && n) e->SetByteArrayRegion(a, 0, jsize(n), reinterpret_cast<const jbyte*>(v));
    return a;
}
}
