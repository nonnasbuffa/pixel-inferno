// talking to the internet. windows: net.cpp, android: android/phone.cpp
#pragma once
#include <string>
#include <vector>
struct NetReply { int status = 0; std::string body; }; // status 0 = no connection
NetReply netSend(const char* method, const std::string& url, const std::vector<std::string>& headers, const std::string& body);
std::string netLock(const std::string& s), netUnlock(const std::string& s); // only this windows user on this pc can unlock it again. "" = not possible
// a line that stays open, for playing with friends (a websocket, only text). nothing here waits, so the game can call it every frame
void wsOpen(const std::string& url);   // wss://... (ws://127.0.0.1 is for tests). an old line is closed first
void wsSend(const std::string& text);
bool wsRead(std::string& text);        // the next message, false = nothing new
int wsState();                         // 0 closed, 1 opening, 2 open
void wsClose();
