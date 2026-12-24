// the linux version of get.h
#include "get.h"
#include "../src/curl.h"
#include <vector>
#include <filesystem>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <sys/wait.h>
static bool goodHost(const std::string& h){ auto ends = [&](const char* e){ std::string x = e; return h.size() > x.size() && h.compare(h.size()-x.size(), x.size(), x) == 0; }; return h == "github.com" || ends(".github.com") || ends(".githubusercontent.com"); }
struct Into { FILE* f; long long most; std::atomic<long long>* got; };
static size_t take(char* d, size_t a, size_t b, void* to){ Into& i = *(Into*)to; *i.got += a*b; return *i.got > i.most ? 0 : fwrite(d, 1, a*b, i.f); }
bool getFile(const std::string& first, const std::string& path, long long most, std::atomic<long long>& got){
    Curl& c = curl(); if (!c.lib) return false; std::string url = first; for (int step = 0; step < 6; step++){ // github sends us to another address first. we look at every address ourselves
        bool safe = url.rfind("https://", 0) == 0, local = url.rfind("http://127.0.0.1:", 0) == 0; if (!safe && !(local && first.rfind("http://127.0.0.1:", 0) == 0)) return false; size_t a = url.find("//") + 2, b = url.find('/', a); if (b == std::string::npos) return false; std::string host = url.substr(a, b-a); if (safe && !goodHost(host)) return false;
        FILE* f = fopen(path.c_str(), "wb"); if (!f) return false; got = 0; Into i{f, most, &got}; void* q = c.init(); if (!q){ fclose(f); return false; } void* l = c.slist(0, "User-Agent: pixel-inferno"); c.set(q, C_URL, url.c_str()); c.set(q, C_HTTPHEADER, l); c.set(q, C_NOSIGNAL, 1L); c.set(q, C_PROTOCOLS, safe ? 2L : 1L); if (local) c.set(q, C_NOPROXY, "*"); c.set(q, C_CONNECTTIMEOUT_MS, 8000L); c.set(q, C_LOW_SPEED_LIMIT, 1L); c.set(q, C_LOW_SPEED_TIME, 20L); c.set(q, C_WRITEFUNCTION, take); c.set(q, C_WRITEDATA, &i);
        bool ok = c.run(q) == 0; long st = 0; char* to = 0; std::string next; c.info(q, C_INFO_CODE, &st); c.info(q, C_INFO_REDIRECT, &to); if (ok && st >= 301 && st <= 308 && to) next = to; ok = fclose(f) == 0 && ok; c.slistFree(l); c.end(q); if (next.empty()) return ok && st == 200; url = next; }
    return false;
}
std::string sha256(const std::string& path){
    static const uint32_t K[64] = {0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
        0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
    FILE* f = fopen(path.c_str(), "rb"); if (!f) return ""; std::vector<uint8_t> d; uint8_t t[65536]; size_t n; while ((n = fread(t, 1, sizeof t, f)) > 0) d.insert(d.end(), t, t+n); fclose(f); uint64_t bits = (uint64_t)d.size()*8; d.push_back(0x80); while (d.size()%64 != 56) d.push_back(0); for (int k = 7; k >= 0; k--) d.push_back((uint8_t)(bits >> k*8));
    uint32_t h[8] = {0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19}; auto r = [](uint32_t x, int s){ return x>>s | x<<(32-s); };
    for (size_t p = 0; p < d.size(); p += 64){ uint32_t w[64]; for (int k = 0; k < 16; k++) w[k] = (uint32_t)d[p+k*4]<<24 | d[p+k*4+1]<<16 | d[p+k*4+2]<<8 | d[p+k*4+3]; for (int k = 16; k < 64; k++) w[k] = w[k-16] + (r(w[k-15],7)^r(w[k-15],18)^w[k-15]>>3) + w[k-7] + (r(w[k-2],17)^r(w[k-2],19)^w[k-2]>>10); uint32_t v[8]; memcpy(v, h, 32);
        for (int k = 0; k < 64; k++){ uint32_t a = v[7] + (r(v[4],6)^r(v[4],11)^r(v[4],25)) + ((v[4]&v[5])^(~v[4]&v[6])) + K[k] + w[k], b = (r(v[0],2)^r(v[0],13)^r(v[0],22)) + ((v[0]&v[1])^(v[0]&v[2])^(v[1]&v[2])); memmove(v+1, v, 28); v[4] += a; v[0] = a + b; } for (int k = 0; k < 8; k++) h[k] += v[k]; }
    char o[65]; for (int k = 0; k < 8; k++) snprintf(o + k*8, 9, "%08x", h[k]); return o;
}
static pid_t game = 0;
static pid_t start(const char* prog, const char* arg, const std::string& folder, const std::string& home, bool setHome){ pid_t p = fork(); if (p) return p; setsid(); if (!folder.empty() && chdir(folder.c_str())) _exit(127); if (setHome){ if (home.empty()) unsetenv("PIXEL_HOME"); else setenv("PIXEL_HOME", home.c_str(), 1); } execlp(prog, prog, arg, (char*)0); _exit(127); }
bool runGame(const std::string& exe, const std::string& folder, const std::string& home){ namespace fs = std::filesystem; std::error_code ec; std::string e = fs::absolute(exe, ec).lexically_normal().string(), d = fs::absolute(folder, ec).lexically_normal().string(), h = home.empty() ? "" : fs::absolute(home, ec).lexically_normal().string(); if (!fs::exists(e, ec)) return false; game = start(e.c_str(), 0, d, h, true); return game > 0; }
bool gameRuns(){ if (game <= 0) return false; int st; if (waitpid(game, &st, WNOHANG) == 0) return true; game = 0; return false; }
void openFolder(const std::string& path){ std::error_code ec; start("xdg-open", std::filesystem::absolute(path, ec).string().c_str(), "", "", false); }
