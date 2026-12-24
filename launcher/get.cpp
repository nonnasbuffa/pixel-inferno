#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <winhttp.h>
#include <wincrypt.h>
#include <shellapi.h>
#include <vector>
#include <filesystem>
#include "get.h"
#ifdef _MSC_VER
#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "shell32.lib")
#endif
static std::wstring wide(const std::string& s){ return std::wstring(s.begin(), s.end()); } // only used for ascii
static bool goodHost(const std::string& h){ auto ends = [&](const char* e){ std::string x = e; return h.size() > x.size() && h.compare(h.size()-x.size(), x.size(), x) == 0; }; return h == "github.com" || ends(".github.com") || ends(".githubusercontent.com"); }
bool getFile(const std::string& first, const std::string& path, long long most, std::atomic<long long>& got){
    std::string url = first; for (int step = 0; step < 6; step++){ // github sends us to another address first. we look at every address ourselves
        bool safe = url.rfind("https://", 0) == 0, local = url.rfind("http://127.0.0.1:", 0) == 0; if (!safe && !(local && first.rfind("http://127.0.0.1:", 0) == 0)) return false; size_t a = url.find("//") + 2, b = url.find('/', a); if (b == std::string::npos) return false; std::string host = url.substr(a, b-a); int port = safe ? 443 : 80; size_t c = host.find(':'); if (c != std::string::npos){ port = atoi(host.c_str()+c+1); host = host.substr(0, c); } if (safe && !goodHost(host)) return false;
        HINTERNET s = WinHttpOpen(L"pixel-inferno", local ? WINHTTP_ACCESS_TYPE_NO_PROXY : WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, 0, 0, 0), h = 0, q = 0; if (!s) return false; WinHttpSetTimeouts(s, 8000, 8000, 20000, 20000); bool ok = false; std::string next;
        if ((h = WinHttpConnect(s, wide(host).c_str(), (INTERNET_PORT)port, 0)) && (q = WinHttpOpenRequest(h, L"GET", wide(url.substr(b)).c_str(), 0, 0, 0, safe ? WINHTTP_FLAG_SECURE : 0))){ DWORD off = WINHTTP_DISABLE_REDIRECTS | WINHTTP_DISABLE_COOKIES; WinHttpSetOption(q, WINHTTP_OPTION_DISABLE_FEATURE, &off, sizeof off);
            if (WinHttpSendRequest(q, 0, 0, 0, 0, 0, 0) && WinHttpReceiveResponse(q, 0)){ DWORD st = 0, len = sizeof st; WinHttpQueryHeaders(q, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, 0, &st, &len, 0);
                if (st >= 301 && st <= 308){ wchar_t w[4096]; len = sizeof w - 2; if (WinHttpQueryHeaders(q, WINHTTP_QUERY_LOCATION, 0, w, &len, 0)) for (DWORD k = 0; k < len/2; k++) next += (char)w[k]; }
                else if (st == 200){ FILE* f = fopen(path.c_str(), "wb"); ok = f != 0; got = 0; std::vector<char> buf(65536); while (ok){ DWORD n = 0; if (!WinHttpReadData(q, buf.data(), (DWORD)buf.size(), &n)){ ok = false; break; } if (!n) break; ok = fwrite(buf.data(), 1, n, f) == n; got += n; if (got > most) ok = false; } if (f) ok = fclose(f) == 0 && ok; } } }
        if (q) WinHttpCloseHandle(q); if (h) WinHttpCloseHandle(h); WinHttpCloseHandle(s); if (next.empty()) return ok; url = next; }
    return false;
}
std::string sha256(const std::string& path){
    HCRYPTPROV p = 0; HCRYPTHASH h = 0; std::string r; FILE* f = fopen(path.c_str(), "rb"); if (!f) return r; if (CryptAcquireContextW(&p, 0, 0, PROV_RSA_AES, CRYPT_VERIFYCONTEXT) && CryptCreateHash(p, CALG_SHA_256, 0, 0, &h)){ std::vector<BYTE> b(65536); size_t n; bool ok = true; while ((n = fread(b.data(), 1, b.size(), f)) > 0) ok = ok && CryptHashData(h, b.data(), (DWORD)n, 0); BYTE o[32]; DWORD len = 32; if (ok && CryptGetHashParam(h, HP_HASHVAL, o, &len, 0)) for (BYTE c : o){ char t[3]; snprintf(t, 3, "%02x", c); r += t; } }
    if (h) CryptDestroyHash(h); if (p) CryptReleaseContext(p, 0); fclose(f); return r;
}
static HANDLE game = 0;
bool runGame(const std::string& exe, const std::string& folder, const std::string& home){
    namespace fs = std::filesystem; std::error_code ec; std::wstring e = fs::absolute(exe, ec).wstring(), d = fs::absolute(folder, ec).wstring(), cmd = L"\"" + e + L"\""; SetEnvironmentVariableW(L"PIXEL_HOME", home.empty() ? nullptr : fs::absolute(home, ec).wstring().c_str());
    STARTUPINFOW si = { sizeof si }; PROCESS_INFORMATION pi = {}; if (!CreateProcessW(e.c_str(), &cmd[0], 0, 0, FALSE, 0, 0, d.c_str(), &si, &pi)) return false; CloseHandle(pi.hThread); if (game) CloseHandle(game); game = pi.hProcess; return true;
}
bool gameRuns(){ if (!game) return false; if (WaitForSingleObject(game, 0) == WAIT_TIMEOUT) return true; CloseHandle(game); game = 0; return false; }
void openFolder(const std::string& path){ std::error_code ec; ShellExecuteW(0, L"open", std::filesystem::absolute(path, ec).wstring().c_str(), 0, 0, SW_SHOWNORMAL); }
