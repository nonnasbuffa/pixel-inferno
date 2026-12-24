// the windows version of net.h. it is not in main.cpp because windows.h and raylib.h use the same names
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <winhttp.h>
#include <wincrypt.h>
#include "net.h"
#ifdef _MSC_VER
#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "crypt32.lib")
#endif
static std::wstring wide(const std::string& s){ int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), 0, 0); std::wstring w(n, 0); MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n); return w; }
NetReply netSend(const char* method, const std::string& url, const std::vector<std::string>& headers, const std::string& body){
    NetReply r; bool safe = url.rfind("https://", 0) == 0, local = url.rfind("http://127.0.0.1:", 0) == 0; if (!safe && !local) return r; // never without encryption (127.0.0.1 is this pc, for tests)
    size_t a = url.find("//") + 2, b = url.find('/', a); if (b == std::string::npos) return r; std::string host = url.substr(a, b-a); int port = safe ? 443 : 80; size_t c = host.find(':'); if (c != std::string::npos){ port = atoi(host.c_str()+c+1); host = host.substr(0, c); }
    HINTERNET s = WinHttpOpen(L"pixel-inferno", local ? WINHTTP_ACCESS_TYPE_NO_PROXY : WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, 0, 0, 0), h = 0, q = 0; if (!s) return r; WinHttpSetTimeouts(s, 6000, 6000, 15000, 15000);
    if ((h = WinHttpConnect(s, wide(host).c_str(), (INTERNET_PORT)port, 0)) && (q = WinHttpOpenRequest(h, wide(method).c_str(), wide(url.substr(b)).c_str(), 0, 0, 0, safe ? WINHTTP_FLAG_SECURE : 0))){
        DWORD off = WINHTTP_DISABLE_REDIRECTS | WINHTTP_DISABLE_COOKIES; WinHttpSetOption(q, WINHTTP_OPTION_DISABLE_FEATURE, &off, sizeof off); // the sign in must never travel to another address
        for (auto& l : headers) WinHttpAddRequestHeaders(q, wide(l).c_str(), (DWORD)-1, WINHTTP_ADDREQ_FLAG_ADD | WINHTTP_ADDREQ_FLAG_REPLACE);
        if (WinHttpSendRequest(q, 0, 0, body.empty() ? 0 : (void*)body.data(), (DWORD)body.size(), (DWORD)body.size(), 0) && WinHttpReceiveResponse(q, 0)){
            DWORD st = 0, len = sizeof st; WinHttpQueryHeaders(q, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, 0, &st, &len, 0); bool ok = true; std::vector<char> buf(65536);
            for (;;){ DWORD n = 0; if (!WinHttpReadData(q, buf.data(), (DWORD)buf.size(), &n)){ ok = false; break; } if (!n) break; r.body.append(buf.data(), n); if (r.body.size() > 32000000){ ok = false; break; } }
            if (ok) r.status = (int)st; else r.body.clear(); } }
    if (q) WinHttpCloseHandle(q); if (h) WinHttpCloseHandle(h); WinHttpCloseHandle(s); return r;
}
static std::string dpapi(const std::string& s, bool lock){
    if (s.empty()) return ""; DATA_BLOB in = { (DWORD)s.size(), (BYTE*)s.data() }, out = {}; if (!(lock ? CryptProtectData(&in, L"pixel inferno", 0, 0, 0, CRYPTPROTECT_UI_FORBIDDEN, &out) : CryptUnprotectData(&in, 0, 0, 0, 0, CRYPTPROTECT_UI_FORBIDDEN, &out))) return "";
    std::string r((char*)out.pbData, out.cbData); SecureZeroMemory(out.pbData, out.cbData); LocalFree(out.pbData); return r;
}
std::string netLock(const std::string& s){ return dpapi(s, true); }
std::string netUnlock(const std::string& s){ return dpapi(s, false); }
// ---- the line that stays open: one thread opens it and reads, one thread sends
#include <thread>
#include <mutex>
#include <deque>
#include <memory>
#include <atomic>
#include <condition_variable>
struct Line { std::atomic<int> state{1}; std::atomic<bool> stop{false}; std::mutex m; std::condition_variable cv; std::deque<std::string> in, out; HINTERNET s = 0, h = 0, q = 0, ws = 0; };
static std::shared_ptr<Line> line;
static void lineEnd(Line& l){ std::lock_guard<std::mutex> g(l.m); l.state = 0; l.stop = true; for (HINTERNET* x : {&l.ws, &l.q, &l.h, &l.s}) if (*x){ WinHttpCloseHandle(*x); *x = 0; } l.cv.notify_all(); }
static void lineRun(std::shared_ptr<Line> l, std::string url){
    bool safe = url.rfind("wss://", 0) == 0, local = url.rfind("ws://127.0.0.1:", 0) == 0; if (!safe && !local){ lineEnd(*l); return; }
    size_t a = url.find("//") + 2, b = url.find('/', a); if (b == std::string::npos){ lineEnd(*l); return; } std::string host = url.substr(a, b-a); int port = safe ? 443 : 80; size_t c = host.find(':'); if (c != std::string::npos){ port = atoi(host.c_str()+c+1); host = host.substr(0, c); }
    HINTERNET s = WinHttpOpen(L"pixel-inferno", local ? WINHTTP_ACCESS_TYPE_NO_PROXY : WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, 0, 0, 0), h = 0, q = 0, ws = 0; if (!s){ lineEnd(*l); return; } WinHttpSetTimeouts(s, 6000, 6000, 15000, 70000);
    if ((h = WinHttpConnect(s, wide(host).c_str(), (INTERNET_PORT)port, 0)) && (q = WinHttpOpenRequest(h, L"GET", wide(url.substr(b)).c_str(), 0, 0, 0, safe ? WINHTTP_FLAG_SECURE : 0)) && WinHttpSetOption(q, WINHTTP_OPTION_UPGRADE_TO_WEB_SOCKET, 0, 0) && WinHttpSendRequest(q, 0, 0, 0, 0, 0, 0) && WinHttpReceiveResponse(q, 0)) ws = WinHttpWebSocketCompleteUpgrade(q, 0);
    { std::lock_guard<std::mutex> g(l->m); l->s = s; l->h = h; l->q = q; l->ws = ws; } if (!ws || l->stop){ lineEnd(*l); return; } l->state = 2;
    std::thread send([l, ws]{ for (;;){ std::string t; { std::unique_lock<std::mutex> g(l->m); l->cv.wait(g, [&]{ return l->stop || !l->out.empty(); }); if (l->stop) return; t = std::move(l->out.front()); l->out.pop_front(); } if (WinHttpWebSocketSend(ws, WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE, (void*)t.data(), (DWORD)t.size()) != NO_ERROR){ l->stop = true; l->state = 0; return; } } });
    std::string all; std::vector<char> buf(65536);
    while (!l->stop){ DWORD n = 0; WINHTTP_WEB_SOCKET_BUFFER_TYPE t; if (WinHttpWebSocketReceive(ws, buf.data(), (DWORD)buf.size(), &n, &t) != NO_ERROR || t == WINHTTP_WEB_SOCKET_CLOSE_BUFFER_TYPE) break; all.append(buf.data(), n); if (all.size() > 2000000) break;
        if (t == WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE || t == WINHTTP_WEB_SOCKET_BINARY_MESSAGE_BUFFER_TYPE){ std::lock_guard<std::mutex> g(l->m); if (l->in.size() < 4000) l->in.push_back(std::move(all)); all.clear(); } }
    { std::lock_guard<std::mutex> g(l->m); l->stop = true; } l->cv.notify_all(); lineEnd(*l); send.join();
}
void wsOpen(const std::string& url){ wsClose(); line = std::make_shared<Line>(); std::thread(lineRun, line, url).detach(); }
void wsSend(const std::string& text){ if (!line || line->state != 2) return; std::lock_guard<std::mutex> g(line->m); if (line->out.size() < 2000) line->out.push_back(text); line->cv.notify_all(); }
bool wsRead(std::string& text){ if (!line) return false; std::lock_guard<std::mutex> g(line->m); if (line->in.empty()) return false; text = std::move(line->in.front()); line->in.pop_front(); return true; }
int wsState(){ return line ? line->state.load() : 0; }
void wsClose(){ if (!line) return; auto l = line; line.reset(); for (int k = 0; k < 20 && l->state == 2; k++){ { std::lock_guard<std::mutex> g(l->m); if (l->out.empty()) break; } Sleep(5); } { std::lock_guard<std::mutex> g(l->m); l->stop = true; l->state = 0; if (l->ws){ WinHttpCloseHandle(l->ws); l->ws = 0; } } l->cv.notify_all(); } // the last words (goodbye) still go out
