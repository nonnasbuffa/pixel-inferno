// what the launcher needs from the system. windows: get.cpp (apart, because windows.h and raylib.h use the same names), linux: get_linux.cpp
#pragma once
#include <string>
#include <atomic>
bool getFile(const std::string& url, const std::string& path, long long most, std::atomic<long long>& got); // downloads a file. only from github (127.0.0.1 is for tests)
std::string sha256(const std::string& path);                                                                // the fingerprint of a file, "" = did not work
bool runGame(const std::string& exe, const std::string& folder, const std::string& home);                   // starts a game. home = where saves and mods are, "" = its own folder
bool gameRuns();                                                                                             // is a game that we started still open?
void openFolder(const std::string& path);
