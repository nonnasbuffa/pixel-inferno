// talking to the internet. windows: net.cpp, android: android/phone.cpp
#pragma once
#include <string>
#include <vector>
struct NetReply { int status = 0; std::string body; }; // status 0 = no connection
NetReply netSend(const char* method, const std::string& url, const std::vector<std::string>& headers, const std::string& body);
std::string netLock(const std::string& s), netUnlock(const std::string& s); // only this windows user on this pc can unlock it again. "" = not possible
