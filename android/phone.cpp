// the android version of net.h and phone.h. the real work is done in Game.java
#include <jni.h>
#include <unistd.h>
#include <android_native_app_glue.h>
#include "../src/net.h"
#include "../src/phone.h"
extern "C" struct android_app* GetAndroidApp(void);
struct Env { // java, for the thread that is asking
    JavaVM* vm; JNIEnv* e = nullptr; bool mine = false; jobject game; jclass cls = nullptr;
    Env(){ ANativeActivity* a = GetAndroidApp()->activity; vm = a->vm; game = a->clazz; if (vm->GetEnv((void**)&e, JNI_VERSION_1_6) != JNI_OK) mine = vm->AttachCurrentThread(&e, nullptr) == JNI_OK; e->PushLocalFrame(64); cls = e->GetObjectClass(game); }
    ~Env(){ if (e->ExceptionCheck()) e->ExceptionClear(); e->PopLocalFrame(nullptr); if (mine) vm->DetachCurrentThread(); }
    jbyteArray bytes(const std::string& s){ jbyteArray b = e->NewByteArray((jsize)s.size()); if (b) e->SetByteArrayRegion(b, 0, (jsize)s.size(), (const jbyte*)s.data()); return b; }
    bool text(jobject o, std::string& s){ if (e->ExceptionCheck()){ e->ExceptionClear(); return false; } if (!o) return false; jbyteArray b = (jbyteArray)o; s.resize(e->GetArrayLength(b)); if (!s.empty()) e->GetByteArrayRegion(b, 0, (jsize)s.size(), (jbyte*)&s[0]); return true; }
};
NetReply netSend(const char* method, const std::string& url, const std::vector<std::string>& headers, const std::string& body){
    NetReply r; if (url.rfind("https://", 0) != 0 && url.rfind("http://127.0.0.1:", 0) != 0) return r; // never without encryption (127.0.0.1 is for tests)
    Env j; jobjectArray h = j.e->NewObjectArray((jsize)headers.size(), j.e->FindClass("java/lang/String"), nullptr); for (size_t k = 0; k < headers.size(); k++){ jstring s = j.e->NewStringUTF(headers[k].c_str()); j.e->SetObjectArrayElement(h, (jsize)k, s); j.e->DeleteLocalRef(s); }
    jbyteArray b = j.bytes(body); if (!b) return r; jmethodID m = j.e->GetStaticMethodID(j.cls, "send", "(Ljava/lang/String;Ljava/lang/String;[Ljava/lang/String;[B)[B"); std::string s;
    if (m && j.text(j.e->CallStaticObjectMethod(j.cls, m, j.e->NewStringUTF(method), j.e->NewStringUTF(url.c_str()), h, b), s) && s.size() >= 3){ r.status = atoi(s.substr(0, 3).c_str()); r.body = s.substr(3); } return r;
}
void wsOpen(const std::string& url){ Env j; jmethodID m = j.e->GetStaticMethodID(j.cls, "lineOpen", "(Ljava/lang/String;)V"); if (m) j.e->CallStaticVoidMethod(j.cls, m, j.e->NewStringUTF(url.c_str())); }
void wsSend(const std::string& text){ Env j; jmethodID m = j.e->GetStaticMethodID(j.cls, "lineSend", "([B)V"); jbyteArray b = j.bytes(text); if (m && b) j.e->CallStaticVoidMethod(j.cls, m, b); }
bool wsRead(std::string& text){ Env j; jmethodID m = j.e->GetStaticMethodID(j.cls, "lineRead", "()[B"); return m && j.text(j.e->CallStaticObjectMethod(j.cls, m), text); }
int wsState(){ Env j; jmethodID m = j.e->GetStaticMethodID(j.cls, "lineState", "()I"); return m ? j.e->CallStaticIntMethod(j.cls, m) : 0; }
void wsClose(){ Env j; jmethodID m = j.e->GetStaticMethodID(j.cls, "lineClose", "()V"); if (m) j.e->CallStaticVoidMethod(j.cls, m); }
static std::string lockIt(const std::string& s, bool close){ if (s.empty()) return ""; Env j; std::string r; jmethodID m = j.e->GetStaticMethodID(j.cls, "lock", "([BZ)[B"); return m && j.text(j.e->CallStaticObjectMethod(j.cls, m, j.bytes(s), (jboolean)close), r) ? r : ""; }
std::string netLock(const std::string& s){ return lockIt(s, true); }
std::string netUnlock(const std::string& s){ return lockIt(s, false); }
void phoneStart(){ (void)!chdir(GetAndroidApp()->activity->internalDataPath); }
void phoneAsk(const char* title, const std::string& text, int kind){ Env j; jmethodID m = j.e->GetMethodID(j.cls, "ask", "(Ljava/lang/String;Ljava/lang/String;I)V"); if (m) j.e->CallVoidMethod(j.game, m, j.e->NewStringUTF(title), j.e->NewStringUTF(text.c_str()), (jint)kind); }
bool phoneAnswer(std::string& text){ // the text can have letters that are not ascii, the game drops them later
    Env j; jmethodID m = j.e->GetMethodID(j.cls, "answer", "()Ljava/lang/String;"); jstring s = m ? (jstring)j.e->CallObjectMethod(j.game, m) : nullptr; if (!s) return false; const char* c = j.e->GetStringUTFChars(s, nullptr); text = c ? c : ""; if (c) j.e->ReleaseStringUTFChars(s, c); return true;
}
void phoneQuit(){ { Env j; jmethodID m = j.e->GetMethodID(j.cls, "quit", "()V"); if (m) j.e->CallVoidMethod(j.game, m); } usleep(400000); }
