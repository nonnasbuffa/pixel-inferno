// the iphone version of net.h and phone.h. sdl opens the window and the fingers, raylib draws, this file does the rest
#include "SDL.h"
#include "SDL_syswm.h"
#undef main
#import <UIKit/UIKit.h>
#import <AVFoundation/AVFoundation.h>
#import <Security/Security.h>
#import <CommonCrypto/CommonCrypto.h>
#include <OpenGLES/ES3/gl.h>
#include <unistd.h>
#include <mutex>
#include <string>
#include "../src/net.h"
#include "../src/phone.h"

// ---- start, and what raylib asks (see tools/build_ios.py)
int gameMain(); // main() of src/main.cpp
extern "C" { int SDL_UIKitRunApp(int, char**, int (*)(int, char**)); void (*phonePause)(int what) = nullptr; unsigned int iosScreen = 0; volatile int iosAway = 0; void soundAgain(void); void iosReady(SDL_Window* w); }
static UIWindow* win = nil;
static int run(int, char**){ return gameMain(); }
int main(int argc, char** argv){ return SDL_UIKitRunApp(argc, argv, run); }

static int SDLCALL appEvent(void*, SDL_Event* e){ // must be done at once: when this is over, ios stops the app
    if (e->type == SDL_APP_WILLENTERBACKGROUND){ if (phonePause) phonePause(1); }                          // a call, the control center ...
    if (e->type == SDL_APP_DIDENTERBACKGROUND || e->type == SDL_APP_TERMINATING){ if (phonePause) phonePause(2); glFinish(); iosAway = 1; } // drawing is forbidden from here on
    if (e->type == SDL_APP_WILLENTERFOREGROUND) iosAway = 0;
    if (e->type == SDL_APP_DIDENTERFOREGROUND){ iosAway = 0; [[AVAudioSession sharedInstance] setActive:YES error:nil]; soundAgain(); if (phonePause) phonePause(0); }
    return 1;
}
void iosReady(SDL_Window* w){ // the window is open
    SDL_SysWMinfo i; SDL_VERSION(&i.version); if (SDL_GetWindowWMInfo(w, &i)){ win = i.info.uikit.window; iosScreen = i.info.uikit.framebuffer; }
    SDL_AddEventWatch(appEvent, nullptr); SDL_DisableScreenSaver();
}
void phoneStart(){
    SDL_SetMainReady(); SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight"); SDL_SetHint(SDL_HINT_IOS_HIDE_HOME_INDICATOR, "2"); SDL_SetHint(SDL_HINT_ACCELEROMETER_AS_JOYSTICK, "0"); SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0"); SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "1");
    NSString* d = NSSearchPathForDirectoriesInDomains(NSApplicationSupportDirectory, NSUserDomainMask, YES).firstObject; [[NSFileManager defaultManager] createDirectoryAtPath:d withIntermediateDirectories:YES attributes:nil error:nil]; (void)!chdir(d.fileSystemRepresentation);
}
float phoneEdge(){ if (!win || win.bounds.size.width < 1) return 0; UIEdgeInsets e = win.safeAreaInsets; CGFloat side = MAX(e.left, e.right); int w = 0, h = 0; SDL_GL_GetDrawableSize(SDL_GL_GetCurrentWindow(), &w, &h); return (float)(side*w/win.bounds.size.width); }
void phoneQuit(){} // iphone apps never close themselves

// ---- a window with the keyboard
static std::mutex lockText; static std::string written; static bool hasText = false, asking = false;
void phoneAsk(const char* title, const std::string& text, int kind){
    if (asking || !win.rootViewController) return; asking = true;
    UIAlertController* a = [UIAlertController alertControllerWithTitle:@(title) message:nil preferredStyle:UIAlertControllerStyleAlert]; NSString* old = @(text.c_str());
    [a addTextFieldWithConfigurationHandler:^(UITextField* f){ f.text = old; f.keyboardType = kind == 1 ? UIKeyboardTypeNumberPad : kind == 2 ? UIKeyboardTypeASCIICapable : UIKeyboardTypeEmailAddress; if (kind != 2) f.textContentType = kind == 1 ? UITextContentTypeOneTimeCode : UITextContentTypeEmailAddress;
        f.autocapitalizationType = UITextAutocapitalizationTypeNone; f.autocorrectionType = UITextAutocorrectionTypeNo; f.returnKeyType = UIReturnKeyDone; }];
    __weak UIAlertController* w = a;
    [a addAction:[UIAlertAction actionWithTitle:@"cancel" style:UIAlertActionStyleCancel handler:^(UIAlertAction*){ asking = false; }]];
    UIAlertAction* ok = [UIAlertAction actionWithTitle:@"ok" style:UIAlertActionStyleDefault handler:^(UIAlertAction*){ NSString* s = w.textFields.firstObject.text ?: @""; if (s.length > 100) s = [s substringToIndex:100]; std::lock_guard<std::mutex> g(lockText); written = s.UTF8String ?: ""; hasText = true; asking = false; }];
    [a addAction:ok]; a.preferredAction = ok; [win.rootViewController presentViewController:a animated:YES completion:nil];
#ifdef TEST_TAPS // the test can't use the keyboard, so the text writes itself
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(2.5*NSEC_PER_SEC)), dispatch_get_main_queue(), ^{ std::lock_guard<std::mutex> g(lockText); written = kind == 1 ? "123456" : kind == 2 ? "Fire Land" : "me@test.dev"; hasText = true; asking = false; [a dismissViewControllerAnimated:YES completion:nil]; });
#endif
}
bool phoneAnswer(std::string& text){ std::lock_guard<std::mutex> g(lockText); if (!hasText) return false; text = written; hasText = false; return true; }

// ---- the internet
@interface NoRedirect : NSObject <NSURLSessionTaskDelegate> @end
@implementation NoRedirect
- (void)URLSession:(NSURLSession*)s task:(NSURLSessionTask*)t willPerformHTTPRedirection:(NSHTTPURLResponse*)r newRequest:(NSURLRequest*)q completionHandler:(void (^)(NSURLRequest*))done { done(nil); }
@end
NetReply netSend(const char* method, const std::string& url, const std::vector<std::string>& headers, const std::string& body){ // called from the second thread, it may wait
    __block NetReply r; if (url.rfind("https://", 0) != 0 && url.rfind("http://127.0.0.1:", 0) != 0) return r; // never without encryption (127.0.0.1 is for tests)
    @autoreleasepool {
        static NSURLSession* s = nil; static dispatch_once_t once; dispatch_once(&once, ^{ NSURLSessionConfiguration* c = [NSURLSessionConfiguration ephemeralSessionConfiguration]; c.timeoutIntervalForRequest = 15; c.timeoutIntervalForResource = 40; c.URLCache = nil; c.HTTPShouldSetCookies = NO; s = [NSURLSession sessionWithConfiguration:c delegate:[NoRedirect new] delegateQueue:nil]; });
        NSURL* u = [NSURL URLWithString:@(url.c_str())]; if (!u) return r; NSMutableURLRequest* q = [NSMutableURLRequest requestWithURL:u]; q.HTTPMethod = @(method);
        for (auto& h : headers){ size_t k = h.find(':'); if (k == std::string::npos) continue; size_t b = h.find_first_not_of(' ', k + 1); [q setValue:@(b == std::string::npos ? "" : h.c_str() + b) forHTTPHeaderField:@(h.substr(0, k).c_str())]; }
        if (!body.empty()) q.HTTPBody = [NSData dataWithBytes:body.data() length:body.size()];
        dispatch_semaphore_t wait = dispatch_semaphore_create(0);
        [[s dataTaskWithRequest:q completionHandler:^(NSData* d, NSURLResponse* a, NSError* e){ if (!e && [a isKindOfClass:NSHTTPURLResponse.class] && d.length < 32000000){ r.status = (int)((NSHTTPURLResponse*)a).statusCode; r.body.assign((const char*)d.bytes, d.length); } dispatch_semaphore_signal(wait); }] resume];
        dispatch_semaphore_wait(wait, DISPATCH_TIME_FOREVER);
    }
    return r;
}

// ---- the line that stays open for playing with friends
@interface Line : NSObject <NSURLSessionWebSocketDelegate> { @public std::mutex m; std::vector<std::string> in; size_t at; int state; } @property (strong) NSURLSession* s; @property (strong) NSURLSessionWebSocketTask* t; - (void)read; - (void)stop:(BOOL)now; @end
@implementation Line
- (void)read { __weak Line* w = self; [self.t receiveMessageWithCompletionHandler:^(NSURLSessionWebSocketMessage* q, NSError* e){ Line* l = w; if (!l) return; if (e || !q){ [l stop:YES]; return; } { std::lock_guard<std::mutex> g(l->m); if (l->in.size() - l->at < 4000){ if (q.type == NSURLSessionWebSocketMessageTypeString) l->in.push_back(q.string.UTF8String ?: ""); else l->in.push_back(std::string((const char*)q.data.bytes, q.data.length)); } } [l read]; }]; }
- (void)stop:(BOOL)now { { std::lock_guard<std::mutex> g(m); state = 0; } if (now) [self.s invalidateAndCancel]; else { NSURLSessionWebSocketTask* t = self.t; NSURLSession* s = self.s; dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(0.4*NSEC_PER_SEC)), dispatch_get_global_queue(0, 0), ^{ [t cancelWithCloseCode:NSURLSessionWebSocketCloseCodeNormalClosure reason:nil]; [s finishTasksAndInvalidate]; }); } } // the last words still go out
- (void)URLSession:(NSURLSession*)s webSocketTask:(NSURLSessionWebSocketTask*)t didOpenWithProtocol:(NSString*)p { std::lock_guard<std::mutex> g(m); if (state == 1) state = 2; }
- (void)URLSession:(NSURLSession*)s webSocketTask:(NSURLSessionWebSocketTask*)t didCloseWithCode:(NSURLSessionWebSocketCloseCode)c reason:(NSData*)r { std::lock_guard<std::mutex> g(m); state = 0; }
- (void)URLSession:(NSURLSession*)s task:(NSURLSessionTask*)t didCompleteWithError:(NSError*)e { std::lock_guard<std::mutex> g(m); state = 0; }
@end
static Line* line = nil;
void wsClose(){ @autoreleasepool { if (line) [line stop:NO]; line = nil; } }
void wsOpen(const std::string& url){ wsClose(); if (url.rfind("wss://", 0) != 0 && url.rfind("ws://127.0.0.1:", 0) != 0) return; @autoreleasepool { NSURL* u = [NSURL URLWithString:@(url.c_str())]; if (!u) return; Line* l = [Line new]; l->state = 1; l->at = 0; NSURLSessionConfiguration* c = [NSURLSessionConfiguration ephemeralSessionConfiguration]; c.timeoutIntervalForRequest = 70; l.s = [NSURLSession sessionWithConfiguration:c delegate:l delegateQueue:nil]; l.t = [l.s webSocketTaskWithURL:u]; l.t.maximumMessageSize = 2000000; line = l; [l.t resume]; [l read]; } }
int wsState(){ if (!line) return 0; std::lock_guard<std::mutex> g(line->m); return line->state; }
void wsSend(const std::string& text){ if (wsState() != 2) return; @autoreleasepool { Line* l = line; NSString* s = [[NSString alloc] initWithBytes:text.data() length:text.size() encoding:NSUTF8StringEncoding]; if (s) [l.t sendMessage:[[NSURLSessionWebSocketMessage alloc] initWithString:s] completionHandler:^(NSError* e){ if (e){ std::lock_guard<std::mutex> g(l->m); l->state = 0; } }]; } }
bool wsRead(std::string& text){ if (!line) return false; std::lock_guard<std::mutex> g(line->m); if (line->at >= line->in.size()){ line->in.clear(); line->at = 0; return false; } text = std::move(line->in[line->at++]); return true; }

// ---- the sign in is locked with a key that stays in the keychain of this iphone
static bool secret(uint8_t out[64], bool make){
    NSDictionary* find = @{ (__bridge id)kSecClass: (__bridge id)kSecClassGenericPassword, (__bridge id)kSecAttrService: @"pixel inferno", (__bridge id)kSecAttrAccount: @"signin" };
    NSMutableDictionary* q = [find mutableCopy]; q[(__bridge id)kSecReturnData] = @YES; CFTypeRef got = nullptr; OSStatus st = SecItemCopyMatching((__bridge CFDictionaryRef)q, &got);
    if (st == errSecSuccess){ NSData* d = CFBridgingRelease(got); if (d.length != 64) return false; memcpy(out, d.bytes, 64); return true; }
    if (!make || st != errSecItemNotFound){ NSLog(@"keychain: %d", (int)st); return false; } if (SecRandomCopyBytes(kSecRandomDefault, 64, out) != errSecSuccess) return false;
    NSMutableDictionary* n = [find mutableCopy]; n[(__bridge id)kSecValueData] = [NSData dataWithBytes:out length:64]; n[(__bridge id)kSecAttrAccessible] = (__bridge id)kSecAttrAccessibleAfterFirstUnlockThisDeviceOnly; st = SecItemAdd((__bridge CFDictionaryRef)n, nullptr); if (st) NSLog(@"keychain: %d", (int)st); return st == errSecSuccess;
}
std::string netLock(const std::string& s){ // 16 random bytes, the locked text (aes), 32 bytes that show if somebody changed it (hmac)
    uint8_t k[64], iv[16]; if (s.empty() || !secret(k, true) || SecRandomCopyBytes(kSecRandomDefault, 16, iv) != errSecSuccess) return ""; std::string r((char*)iv, 16); std::vector<uint8_t> o(s.size() + 32); size_t n = 0;
    if (CCCrypt(kCCEncrypt, kCCAlgorithmAES, kCCOptionPKCS7Padding, k, 32, iv, s.data(), s.size(), o.data(), o.size(), &n) != kCCSuccess) return ""; r.append((char*)o.data(), n); uint8_t m[32]; CCHmac(kCCHmacAlgSHA256, k + 32, 32, r.data(), r.size(), m); r.append((char*)m, 32); return r;
}
std::string netUnlock(const std::string& s){
    uint8_t k[64], m[32]; if (s.size() < 64 || !secret(k, false)) return ""; size_t n = s.size() - 32, got = 0; CCHmac(kCCHmacAlgSHA256, k + 32, 32, s.data(), n, m); uint8_t bad = 0; for (int i = 0; i < 32; i++) bad |= m[i] ^ (uint8_t)s[n + i]; if (bad) return "";
    std::vector<uint8_t> o(n); if (CCCrypt(kCCDecrypt, kCCAlgorithmAES, kCCOptionPKCS7Padding, k, 32, s.data(), s.data() + 16, n - 16, o.data(), o.size(), &got) != kCCSuccess) return ""; return std::string((char*)o.data(), got);
}
