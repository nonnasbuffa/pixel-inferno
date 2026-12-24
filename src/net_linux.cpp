// the linux version of net.h, with libcurl
#include "net.h"
#include "curl.h"
#include <string.h>
#include <sys/stat.h>
#include <poll.h>
#include <thread>
#include <deque>
#include <memory>
#include <atomic>
#include <random>
static size_t take(char* d, size_t a, size_t b, void* to){ auto& s = *(std::string*)to; if (s.size() + a*b > 32000000) return 0; s.append(d, a*b); return a*b; }
NetReply netSend(const char* method, const std::string& url, const std::vector<std::string>& headers, const std::string& body){
    NetReply r; bool safe = url.rfind("https://", 0) == 0, local = url.rfind("http://127.0.0.1:", 0) == 0; Curl& c = curl(); if ((!safe && !local) || !c.lib) return r; // never without encryption (127.0.0.1 is this pc, for tests)
    void* q = c.init(); if (!q) return r; void* l = c.slist(0, "User-Agent: pixel-inferno"); l = c.slist(l, "Expect:"); for (auto& h : headers) l = c.slist(l, h.c_str()); // it never follows a redirect: the sign in must not travel to another address
    c.set(q, C_URL, url.c_str()); c.set(q, C_HTTPHEADER, l); c.set(q, C_NOSIGNAL, 1L); c.set(q, C_PROTOCOLS, safe ? 2L : 1L); if (local) c.set(q, C_NOPROXY, "*"); c.set(q, C_CONNECTTIMEOUT_MS, 6000L); c.set(q, C_LOW_SPEED_LIMIT, 1L); c.set(q, C_LOW_SPEED_TIME, 15L); c.set(q, C_WRITEFUNCTION, take); c.set(q, C_WRITEDATA, &r.body); if (!body.empty()){ c.set(q, C_POSTFIELDSIZE_LARGE, (long long)body.size()); c.set(q, C_POSTFIELDS, body.data()); } c.set(q, C_CUSTOMREQUEST, method);
    long st = 0; if (c.run(q) == 0) c.info(q, C_INFO_CODE, &st); else r.body.clear(); r.status = (int)st; c.slistFree(l); c.end(q); return r;
}
// linux has no lock that works on every distro without extra programs. so the sign in is a file that only this user can read (like browsers and git do it)
std::string netLock(const std::string& s){ umask(077); return s.empty() ? "" : "linux1\n" + s; }
std::string netUnlock(const std::string& s){ return s.rfind("linux1\n", 0) == 0 ? s.substr(7) : ""; }
// ---- the line that stays open: a small websocket. libcurl makes the safe connection, the rest is here
struct Line { std::atomic<int> state{1}; std::atomic<bool> stop{false}; std::mutex m; std::deque<std::string> in, out; };
static std::shared_ptr<Line> line;
static void lineRun(std::shared_ptr<Line> l, std::string url){
    struct End { Line& l; ~End(){ l.state = 0; l.stop = true; } } end{*l}; bool safe = url.rfind("wss://", 0) == 0, local = url.rfind("ws://127.0.0.1:", 0) == 0; Curl& c = curl(); if ((!safe && !local) || !c.lib) return; size_t a = url.find("//") + 2, b = url.find('/', a); if (b == std::string::npos) return; const std::string host = url.substr(a, b-a), path = url.substr(b); if (path.find_first_of("\r\n ") != std::string::npos) return;
    void* q = c.init(); if (!q) return; struct Free { Curl& c; void* q; ~Free(){ c.end(q); } } fr{c, q}; const std::string base = (safe ? "https://" : "http://") + host + "/"; c.set(q, C_URL, base.c_str()); c.set(q, C_NOSIGNAL, 1L); c.set(q, C_CONNECT_ONLY, 1L); c.set(q, C_HTTP_VERSION, 2L); c.set(q, C_CONNECTTIMEOUT_MS, 8000L); if (local) c.set(q, C_NOPROXY, "*"); if (c.run(q) != 0 || l->stop) return; int fd = -1; c.info(q, C_INFO_SOCKET, &fd); if (fd < 0) return;
    auto wait = [&](short what, int ms){ pollfd p{fd, what, 0}; poll(&p, 1, ms); }; std::random_device rd; std::string buf; double quiet = 0; char tmp[65536];
    auto sendAll = [&](const std::string& s){ for (size_t k = 0; k < s.size();){ size_t n = 0; int e = c.send(q, s.data()+k, s.size()-k, &n); k += n; if (e == C_AGAIN){ if (l->stop) return false; wait(POLLOUT, 50); } else if (e) return false; } return true; };
    auto more = [&]{ size_t n = 0; int e = c.recv(q, tmp, sizeof tmp, &n); if (e == C_AGAIN) return 0; if (e || !n) return -1; buf.append(tmp, n); return 1; };
    auto frame = [&](int op, const std::string& t){ std::string f(1, (char)(128 | op)); size_t n = t.size(); if (n < 126) f += (char)(128 | n); else if (n < 65536){ f += (char)(128 | 126); f += (char)(n>>8); f += (char)n; } else { f += (char)(128 | 127); for (int k = 7; k >= 0; k--) f += (char)((unsigned long long)n >> k*8); } unsigned m = rd(); char key[4]; memcpy(key, &m, 4); f.append(key, 4); size_t at = f.size(); f += t; for (size_t k = 0; k < n; k++) f[at+k] ^= key[k&3]; return sendAll(f); };
    std::string key; static const char* B = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"; for (int k = 0; k < 21; k++) key += B[rd()&63]; key += "A=="; // 16 random bytes as text
    if (!sendAll("GET " + path + " HTTP/1.1\r\nHost: " + host + "\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Version: 13\r\nSec-WebSocket-Key: " + key + "\r\nUser-Agent: pixel-inferno\r\n\r\n")) return;
    size_t head; while ((head = buf.find("\r\n\r\n")) == std::string::npos){ int e = more(); if (e < 0 || l->stop || quiet > 10 || buf.size() > 20000) return; if (!e){ wait(POLLIN, 50); quiet += 0.05; } } if (buf.rfind("HTTP/1.1 101", 0) != 0) return; buf.erase(0, head+4); l->state = 2; std::string all; quiet = 0;
    for (;;){
        for (;;){ std::string t; { std::lock_guard<std::mutex> g(l->m); if (l->out.empty()) break; t = std::move(l->out.front()); l->out.pop_front(); } if (!frame(1, t)) return; } if (l->stop){ frame(8, "\x03\xe8"); return; }
        int e = more(); if (e < 0) return; if (!e){ wait(POLLIN, 12); quiet += 0.012; if (quiet > 70) return; continue; } quiet = 0;
        for (;;){ if (buf.size() < 2) break; const unsigned char* u = (const unsigned char*)buf.data(); size_t n = u[1] & 127, p = 2; if (u[1] & 128) return; if (n == 126){ if (buf.size() < 4) break; n = u[2]<<8 | u[3]; p = 4; } else if (n == 127){ if (buf.size() < 10) break; n = 0; for (int k = 2; k < 10; k++) n = n<<8 | u[k]; p = 10; } if (n > 2000000) return; if (buf.size() < p + n) break;
            int op = u[0] & 15; bool fin = u[0] & 128; std::string t = buf.substr(p, n); buf.erase(0, p+n); if (op == 8) return; if (op == 9){ if (!frame(10, t)) return; continue; } if (op > 2) continue; all += t; if (all.size() > 2000000) return; if (fin){ std::lock_guard<std::mutex> g(l->m); if (l->in.size() < 4000) l->in.push_back(std::move(all)); all.clear(); } } }
}
void wsOpen(const std::string& url){ wsClose(); line = std::make_shared<Line>(); std::thread(lineRun, line, url).detach(); }
void wsSend(const std::string& text){ if (!line || line->state != 2) return; std::lock_guard<std::mutex> g(line->m); if (line->out.size() < 2000) line->out.push_back(text); }
bool wsRead(std::string& text){ if (!line) return false; std::lock_guard<std::mutex> g(line->m); if (line->in.empty()) return false; text = std::move(line->in.front()); line->in.pop_front(); return true; }
int wsState(){ return line ? line->state.load() : 0; }
void wsClose(){ if (!line) return; line->stop = true; line.reset(); } // the thread sends what is left, says goodbye and ends
