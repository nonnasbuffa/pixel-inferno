// checks the linux internet code against the real servers: g++ -std=c++17 linux/test_net.cpp src/net_linux.cpp launcher/get_linux.cpp -lpthread -ldl
#include "../src/net.h"
#include "../src/online.h"
#include "../launcher/get.h"
#include <unistd.h>
#include <stdio.h>
static int bad = 0; static void ok(bool b, const char* t){ printf("%s %s\n", b ? "  ok " : " BAD ", t); bad += !b; }
int main(){
    const std::string K = ONLINE_KEY, U = ONLINE_URL; ok(netSend("GET", U + "/auth/v1/settings", {"apikey: " + K}, "").status == 200, "the server for accounts answers"); ok(netSend("POST", U + "/auth/v1/verify", {"apikey: " + K, "Content-Type: application/json"}, "{\"type\":\"email\",\"email\":\"nobody@example.com\",\"token\":\"000000\"}").status == 403, "a wrong code is refused");
    ok(netSend("GET", "http://example.com/", {}, "").status == 0, "never without encryption"); ok(netUnlock(netLock("a\nb")) == "a\nb", "lock and unlock");
    std::string room = "test" + std::to_string(getpid()), hi = "{\"topic\":\"realtime:pinf-" + room + "\",\"event\":\"", big(90000, 'x'); wsOpen("wss" + U.substr(5) + "/realtime/v1/websocket?apikey=" + K + "&vsn=1.0.0"); for (int k = 0; k < 100 && wsState() == 1; k++) usleep(100000); ok(wsState() == 2, "the line opens");
    wsSend(hi + "phx_join\",\"ref\":\"1\",\"join_ref\":\"1\",\"payload\":{\"config\":{\"broadcast\":{\"self\":true,\"ack\":false},\"presence\":{\"key\":\"\"}}}}"); auto wait = [&](const char* what){ std::string t; for (int k = 0; k < 100; k++){ while (wsRead(t)) if (t.find(what) != std::string::npos) return true; usleep(100000); } return false; };
    ok(wait("\"status\":\"ok\""), "joined a room"); wsSend(hi + "broadcast\",\"ref\":\"2\",\"join_ref\":\"1\",\"payload\":{\"type\":\"broadcast\",\"event\":\"m\",\"payload\":{\"d\":\"hello99\"}}}"); ok(wait("hello99"), "a small message comes back"); wsSend(hi + "broadcast\",\"ref\":\"3\",\"join_ref\":\"1\",\"payload\":{\"type\":\"broadcast\",\"event\":\"m\",\"payload\":{\"d\":\"" + big + "end77\"}}}"); ok(wait("end77"), "a big message comes back"); wsClose(); ok(wsState() == 0, "closed");
    std::atomic<long long> got{0}; ok(getFile("https://github.com/nonnasbuffa/pixel-inferno/releases/download/v1.4-beta/pixel-inferno-windows.zip", "/tmp/a.zip", 50000000, got), "a download from github"); printf("       %lld bytes, %s\n", (long long)got, sha256("/tmp/a.zip").c_str()); ok(!getFile("https://example.com/a", "/tmp/b", 1000, got), "other websites are refused");
    if (FILE* f = fopen("/tmp/abc", "wb")){ fputs("abc", f); fclose(f); } ok(sha256("/tmp/abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", "the fingerprint is right"); printf(bad ? "BAD\n" : "all good\n"); return bad; }
