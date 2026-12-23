// things only a phone has. on windows they do nothing. android: android/phone.cpp, iphone: ios/phone.mm
#pragma once
#include <string>
#ifdef PLATFORM_IOS
const bool IPHONE = true;
#else
const bool IPHONE = false;
#endif
#if defined(PLATFORM_ANDROID) || defined(PLATFORM_IOS)
const bool PHONE = true;
void phoneStart();                                                              // go to the folder of the app, saves/ is there
void phoneAsk(const char* title, const std::string& text, bool digits);         // opens a small window with the keyboard
bool phoneAnswer(std::string& text);                                            // true = something was written in that window
void phoneQuit();
extern "C" { extern void (*phonePause)(int what); }                             // called by raylib. 0 back again, 1 another window is on top, 2 the app goes away
#else
const bool PHONE = false;
inline void phoneStart(){}
inline void phoneAsk(const char*, const std::string&, bool){}
inline bool phoneAnswer(std::string&){ return false; }
inline void phoneQuit(){}
#endif
#ifdef PLATFORM_IOS
float phoneEdge();                                                              // how many pixels the camera (notch) takes on the left and on the right
#else
inline float phoneEdge(){ return 0; }
#endif
