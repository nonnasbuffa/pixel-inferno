// fingers. a phone has no mouse and no keyboard, so this file turns fingers into the same things.
// the game never asks raylib directly: it uses mouseAt(), tapped(), keyHit() ... and they work on both.
//   left stick = move, right stick = aim and shoot, everything else = a finger on a button
// the game tells every frame where its buttons are (touchUI): a finger that starts there is never a stick.
#pragma once
#include "raylib.h"
#include <vector>
#include <string>
#include <cstring>
#include <cmath>
#include <algorithm>
#include "phone.h"

enum FingerJob { F_UI, F_MOVE, F_AIM, F_WORLD }; // what a finger does, decided when it touches the screen
struct Finger { int id; Vector2 at, from, last; float age = 0; int job = F_UI; bool moved = false, seen = true; };
struct Touch {
    bool on = PHONE; float edge = 0; int mode = 0; // edge: pixels on the left and right where the camera of the phone is
    // mode: 0 menus, 1 two sticks, 2 a stick and a finger that draws or builds
    std::vector<Finger> f; std::vector<Rectangle> ui, uiNext;
    bool hit = false, tap = false, down = false; Vector2 at{-9999,-9999}; // the finger on the buttons
    bool keys[400] = {}, keysNext[400] = {};
    Vector2 move{0,0}, dir{1,0}, moveBase{0,0}, aimBase{0,0}, moveKnob{0,0}, aimKnob{0,0}, world{0,0}; float pull = 0; // sticks. pull: 0..1
    bool moving = false, aiming = false, fire = false, drawing = false, drawHit = false, erase = false;
    float fling = 0; Vector2 dragFrom{-9999,-9999}; float drag = 0; // moving a list with the finger
} TC;

inline float stickSize(){ return std::min(GetScreenHeight()/680.f, GetScreenWidth()/1300.f)*78; }
inline void touchUI(Rectangle r){ if (TC.on) TC.uiNext.push_back(r); }
inline void tapKey(int k){ if (k > 0 && k < 400) TC.keysNext[k] = true; } // like pressing this key

inline void touchFrame(int mode, float dt){ // once per picture, before everything else
    if (!TC.on) return; TC.mode = mode; TC.ui.swap(TC.uiNext); TC.uiNext.clear(); memcpy(TC.keys, TC.keysNext, sizeof TC.keys); memset(TC.keysNext, 0, sizeof TC.keysNext);
    float sw = (float)GetScreenWidth(), sh = (float)GetScreenHeight(), R = stickSize(), slip = R*0.22f; TC.hit = TC.tap = TC.drawHit = false; TC.drag = 0; Vector2 gone{-9999,-9999};
    for (auto& f : TC.f) f.seen = false;
    for (int k = 0, n = GetTouchPointCount(); k < n; k++){ int id = GetTouchPointId(k); Vector2 p = GetTouchPosition(k); Finger* f = nullptr; for (auto& q : TC.f) if (q.id == id) f = &q;
        if (f){ f->seen = true; f->last = f->at; f->at = p; f->age += dt; if (hypotf(p.x - f->from.x, p.y - f->from.y) > slip) f->moved = true; continue; }
        Finger q; q.id = id; q.at = q.from = q.last = p; bool onUI = mode == 0; for (auto& r : TC.ui) onUI |= CheckCollisionPointRec(p, r); auto busy = [&](int job){ for (auto& o : TC.f) if (o.job == job) return true; return false; };
        bool left = mode == 1 ? p.x < sw*0.45f : p.x < R*3.6f && p.y > sh - R*4;
        q.job = onUI ? F_UI : left ? (busy(F_MOVE) ? F_UI : F_MOVE) : mode == 1 ? (busy(F_AIM) ? F_UI : F_AIM) : (busy(F_WORLD) ? F_UI : F_WORLD);
        if (q.job == F_UI){ TC.hit = true; TC.dragFrom = p; TC.fling = 0; } if (q.job == F_WORLD) TC.drawHit = true; if (q.job == F_MOVE) TC.moveBase = p; if (q.job == F_AIM) TC.aimBase = p; TC.f.push_back(q); }
    TC.down = TC.moving = TC.aiming = TC.drawing = TC.fire = false; TC.move = {0,0}; TC.pull = 0;
    for (auto& f : TC.f){ if (!f.seen){ if (f.job == F_UI && !f.moved){ TC.tap = true; gone = f.at; } continue; }
        if (f.job == F_UI){ TC.down = true; TC.at = f.at; TC.drag += f.last.y - f.at.y; }
        if (f.job == F_WORLD && mode == 2){ TC.drawing = true; TC.world = f.at; }
        if (f.job == F_MOVE || f.job == F_AIM){ Vector2& b = f.job == F_MOVE ? TC.moveBase : TC.aimBase; Vector2 d = { f.at.x - b.x, f.at.y - b.y }; float l = hypotf(d.x, d.y); if (l > R){ b.x += d.x*(1 - R/l); b.y += d.y*(1 - R/l); d = { d.x*R/l, d.y*R/l }; l = R; } // the stick comes along when the finger goes too far
            float q = l/R; if (f.job == F_MOVE){ TC.moveKnob = f.at; if (mode){ TC.moving = true; if (q > 0.12f){ float s = std::min(1.f, q*1.35f)/l; TC.move = { d.x*s, d.y*s }; } } }
            else { TC.aimKnob = f.at; if (mode == 1){ TC.aiming = true; TC.pull = q; if (q > 0.15f) TC.dir = { d.x/l, d.y/l }; TC.fire = q > 0.15f || f.age > 0.18f; } } } }
    for (size_t k = TC.f.size(); k-- > 0; ) if (!TC.f[k].seen) TC.f.erase(TC.f.begin() + k);
    if (TC.hit){ for (auto& f : TC.f) if (f.job == F_UI && f.age == 0) TC.at = f.at; } else if (TC.tap) TC.at = gone; else if (!TC.down) TC.at = {-9999,-9999};
    if (TC.down){ if (dt > 0) TC.fling += (TC.drag/dt - TC.fling)*std::min(1.f, dt*18); } else { TC.drag = TC.fling*dt; TC.fling *= expf(-dt*4.5f); if (fabsf(TC.fling) < 20) TC.fling = 0; }
    if (!TC.aiming && TC.moving && mode == 1){ float l = hypotf(TC.move.x, TC.move.y); if (l > 0.3f) TC.dir = { TC.move.x/l, TC.move.y/l }; } // without the right stick you look where you fly
}
inline float dragIn(Rectangle r){ return TC.on && CheckCollisionPointRec(TC.dragFrom, r) ? TC.drag : 0; } // how far a finger moves this list, in pixels

// ---- what the game asks
inline Vector2 mouseAt(){ return TC.on ? TC.at : GetMousePosition(); }                     // the mouse, or the finger on the menus
inline bool nobody(Vector2 m){ return m.x < -5000; }                                      // no finger on the screen
inline bool tapped(){ return TC.on ? TC.tap : IsMouseButtonPressed(MOUSE_BUTTON_LEFT); }    // a click. fingers click when they leave, so you can also move a list
inline bool pressedNow(){ return TC.on ? TC.hit : IsMouseButtonPressed(MOUSE_BUTTON_LEFT); } // the first moment, for things you drag
inline bool mouseHeld(){ return TC.on ? TC.down : IsMouseButtonDown(MOUSE_BUTTON_LEFT); }
inline bool aimHeld(){ return TC.on ? TC.fire || TC.drawing : IsMouseButtonDown(MOUSE_BUTTON_LEFT); } // shoot, draw, build
inline bool rightHeld(){ return TC.on ? TC.drawing && TC.erase : IsMouseButtonDown(MOUSE_BUTTON_RIGHT); }
inline bool rightHit(){ return TC.on ? TC.drawHit && TC.erase : IsMouseButtonPressed(MOUSE_BUTTON_RIGHT); }
inline float wheel(){ return TC.on ? 0 : GetMouseWheelMove(); }
inline bool keyHit(int k){ return IsKeyPressed(k) || (TC.on && ((k > 0 && k < 400 && TC.keys[k]) || (k == KEY_ESCAPE && IsKeyPressed(KEY_BACK)))); }

// ---- words about keys and the mouse are different on a phone
inline const char* say(const char* pc, const char* phone){ return TC.on ? phone : pc; }
inline const char* says(const char* s){
    static const char* W2[][2] = {
        {"aim with the mouse, hold left click", "pull the right stick to shoot"}, {"press e", "tap craft"}, {"press b or right click", "tap build and choose the forge"},
        {"press e next to your forge", "tap craft next to your forge"}, {"press e. without it you drown in the sea", "tap craft. without it you drown in the sea"},
        {"open the map (m) and move the mouse over the land", "open the map and hold a finger on the land"},
        {"a new campfire. you come back here, and you can travel to it (m)", "a new campfire. you come back here, and you can travel to it on the map"},
        {"no bombs. craft some  (e)", "no bombs. craft some"}, {"no chilis. craft some  (e)", "no chilis. craft some"}, {"you can't swim for long! craft a boat  (e)", "you can't swim for long! craft a boat"},
        {"press r next to it. it has 6 parts", "tap rocket next to it. it has 6 parts"}, {"press r next to your rocket. flying is free now", "tap fly next to your rocket. flying is free now"}, {"q to throw", "boom!"}, {"f to eat, +50 health", "+50 health"}, {"craft the claim wand and mark an area (v)", "craft the claim wand, then tap build and the wand"}, {"protects what you build (v)", "protects what you build"}, {"click to play", "tap to play"}, {"click to skip", "tap to skip"}, {"press c to see it", "tap menu, then characters"},
        {"click a campfire to travel there. move the mouse over the land to see what is there", "tap a campfire to travel there. hold a finger on the land to see what is there"},
        {"tip: the big things need a forge next to you (b to build)", "tip: the big things need a forge next to you"} };
    if (TC.on) for (auto& w : W2) if (!strcmp(s, w[0])) return w[1]; return s;
}
