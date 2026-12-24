// linux: the few things we need from libcurl. it is loaded while the game runs, so the game also starts on a pc without it (then only the online things don't work)
#pragma once
#include <dlfcn.h>
#include <mutex>
struct Curl {
    void *lib = 0, *(*init)() = 0, *(*slist)(void*, const char*) = 0; int (*global)(long) = 0, (*set)(void*, int, ...) = 0, (*run)(void*) = 0, (*info)(void*, int, ...) = 0, (*send)(void*, const void*, size_t, size_t*) = 0, (*recv)(void*, void*, size_t, size_t*) = 0; void (*slistFree)(void*) = 0, (*end)(void*) = 0;
    Curl(){ for (const char* n : {"libcurl.so.4", "libcurl-gnutls.so.4", "libcurl-nss.so.4", "libcurl.so"}) if ((lib = dlopen(n, RTLD_NOW | RTLD_LOCAL))) break; if (!lib) return; auto get = [&](auto& f, const char* n){ f = reinterpret_cast<std::remove_reference_t<decltype(f)>>(dlsym(lib, n)); if (!f) lib = 0; };
        void* l = lib; for (int k = 0; k < 1; k++){ get(init, "curl_easy_init"); if (!lib) break; get(slist, "curl_slist_append"); if (!lib) break; get(global, "curl_global_init"); if (!lib) break; get(set, "curl_easy_setopt"); if (!lib) break; get(run, "curl_easy_perform"); if (!lib) break; get(info, "curl_easy_getinfo"); if (!lib) break; get(send, "curl_easy_send"); if (!lib) break; get(recv, "curl_easy_recv"); if (!lib) break; get(slistFree, "curl_slist_free_all"); if (!lib) break; get(end, "curl_easy_cleanup"); } (void)l; if (lib && global(3) != 0) lib = 0; }
};
inline Curl& curl(){ static Curl c; return c; } // c++ makes sure that only one thread opens it
enum { C_WRITEDATA = 10001, C_URL = 10002, C_POSTFIELDS = 10015, C_HTTPHEADER = 10023, C_CUSTOMREQUEST = 10036, C_NOPROXY = 10177, C_WRITEFUNCTION = 20011, C_POSTFIELDSIZE_LARGE = 30120, C_HTTP_VERSION = 84, C_NOSIGNAL = 99, C_CONNECT_ONLY = 141, C_TIMEOUT_MS = 155, C_CONNECTTIMEOUT_MS = 156, C_LOW_SPEED_LIMIT = 19, C_LOW_SPEED_TIME = 20, C_PROTOCOLS = 181, C_INFO_CODE = 0x200002, C_INFO_REDIRECT = 0x10001f, C_INFO_SOCKET = 0x50002c, C_AGAIN = 81 };
