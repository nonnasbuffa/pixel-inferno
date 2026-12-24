// profiles: your character, your name and what you did in all your worlds. main.cpp includes this file.
// the numbers belong to the player. every device counts for itself ("+<device>:<number of the counter> value 0"), a profile is the sum of all
// devices. so two devices can be joined and nothing is lost or counted twice. they are in saves/profile.txt (the original) and also in
// characters.txt, because that file goes online with your account.
// "+w<world>" = what was done in an old world before the game had profiles. this is read only once (oldWorlds).
// other players: supabase/profiles.sql. nobody is online before they click on "put my profile online".
enum { PF_TIME, PF_MOBS, PF_BOSSES, PF_WHICH, PF_BURNED, PF_CHESTS, PF_FLOWN, PF_PLANETS, PF_COUNT }; // saved by number: only add new ones at the end. WHICH and PLANETS = one bit each
struct Prof { std::string name; int head = 0, chars = 1; double v[PF_COUNT] = {}; bool ok = false; };
std::map<std::string, std::array<double, PF_COUNT>> pfAll; bool pfFresh = true; double pfSeen[PF_COUNT] = {}, pfSaved = 0; int pfFrom[PF_COUNT] = {-1, ST_MOBS, -1, -1, ST_BURNED, ST_CHESTS, ST_FLOWN, -1};
bool pfBits(int k){ return k == PF_WHICH || k == PF_PLANETS; }
double pfSane(double v){ return v >= 0 && v < 1e14 ? floor(v) : 0; }
std::string pfMe(){ static std::string s; if (s.empty()){ char b[12]; snprintf(b, 12, "%08x", playerKey()); s = b; } return s; }
void pfWrite(FILE* f){ for (auto& p : pfAll) for (int k = 0; k < PF_COUNT; k++) if (p.second[k] >= 1) fprintf(f, "+%s:%d %.0f 0\n", p.first.c_str(), k, floor(p.second[k])); }
void pfRead(const char* n, double v){ // one line, from this or from another device
    const char* c = strchr(n, ':'); if (n[0] != '+' || !c) return; std::string key(n+1, c); int k = atoi(c+1); bool w = !key.empty() && key[0] == 'w'; if (key.size() != (w ? 9u : 8u) || k < 0 || k >= PF_COUNT) return; for (size_t i = w; i < key.size(); i++) if (!isxdigit((unsigned char)key[i])) return;
    auto it = pfAll.find(key); if (it == pfAll.end()){ if (pfAll.size() >= 400) return; it = pfAll.emplace(key, std::array<double, PF_COUNT>{}).first; } double& o = it->second[k]; v = pfSane(v); if (pfBits(k)) o = (double)((uint64_t)o | (uint64_t)v); else o = w && o > 0 ? std::min(o, v) : std::max(o, v); } // an old world: the smaller number is from before both devices counted
void pfSave(){ std::error_code ec; fs::create_directories("saves", ec); FILE* f = fopen("saves/profile.new", "w"); if (!f) return; fprintf(f, "profile 1 0\n"); pfWrite(f); bool ok = !ferror(f); ok = fclose(f) == 0 && ok; if (ok) fs::rename("saves/profile.new", "saves/profile.txt", ec); }
void oldWorlds(){ // the first start with profiles: what you already did counts too
    std::error_code ec; for (auto& e : fs::directory_iterator("saves", ec)) try { std::string n = e.path().filename().string(); bool sur = n.rfind("survival_", 0) == 0; if (e.path().extension() != ".sav" || (!sur && n.rfind("limitless_", 0) != 0)) continue; Blob f; std::string z; if (!readAll("saves/" + n, z) || z.size() < 8 || z.compare(0, 4, "PINS")) continue; f.v.assign(z.begin(), z.end()); f.at = 8;
        char key[12]; snprintf(key, 12, "w%s", hashOf(n).substr(8).c_str()); if (pfAll.count(key) || pfAll.size() >= 300) continue; std::array<double, PF_COUNT> a{};
        while (f.at + 8 <= f.v.size()){ std::string tag((const char*)&f.v[f.at], 4); f.at += 4; uint32_t s = f.get<uint32_t>(); if (s > f.v.size() - f.at) break; Blob b; b.v.assign(f.v.begin()+f.at, f.v.begin()+f.at+s); f.at += s;
            if (tag == "BASE"){ b.get<uint32_t>(); a[PF_TIME] = pfSane(b.get<double>()); b.at += 4*6; uint32_t q = b.get<uint32_t>() & ((1u<<NBOSS)-1); if (sur){ a[PF_WHICH] = q; for (; q; q &= q-1) a[PF_BOSSES]++; } }
            if (tag == "SHIP" && sur){ b.get<uint32_t>(); a[PF_PLANETS] = b.get<uint32_t>() & ((1u<<PL_COUNT)-1); } if (tag == "STAT" && sur){ double st[ST_COUNT] = {}; for (double& x : st) if (!b.end()) x = b.get<double>(); for (int k = 0; k < PF_COUNT; k++) if (pfFrom[k] >= 0) a[k] = pfSane(st[pfFrom[k]]); } }
        pfAll[key] = a; } catch (...) {} }
void pfLoad(){ std::string z; if (readAll("saves/profile.txt", z)){ char n[32]; double v; int o, at = 0; const char* p = z.c_str(); while (sscanf(p, "%31s %lf %d%n", n, &v, &o, &at) == 3){ pfRead(n, v); p += at; } } else { oldWorlds(); pfSave(); } }
void pfTick(double dt){ // every frame while you play. it looks how much the counters of the world grew
    double now[PF_COUNT] = {}; for (int k = 0; k < PF_COUNT; k++) if (pfFrom[k] >= 0) now[k] = SV.stat[pfFrom[k]]; now[PF_WHICH] = SV.bosses & ((1u<<NBOSS)-1); now[PF_PLANETS] = SV.landed & ((1u<<PL_COUNT)-1); auto& a = pfAll[pfMe()]; a[PF_TIME] += dt;
    if (!pfFresh && !G.free) for (int k = 0; k < PF_COUNT; k++){ if (pfFrom[k] >= 0 && now[k] > pfSeen[k]) a[k] += now[k] - pfSeen[k]; if (pfBits(k)){ uint64_t neu = (uint64_t)now[k] & ~(uint64_t)pfSeen[k]; a[k] = (double)((uint64_t)a[k] | neu); if (k == PF_WHICH) for (; neu; neu &= neu-1) a[PF_BOSSES]++; } }
    memcpy(pfSeen, now, sizeof now); pfFresh = false; if (clockSec() - pfSaved > 60){ pfSaved = clockSec(); pfSave(); } }
Prof myProf(){ Prof p; p.ok = true; p.name = friendName(); p.head = skin; p.chars = charsOpen(); for (auto& d : pfAll) for (int k = 0; k < PF_COUNT; k++) p.v[k] = pfBits(k) ? (double)((uint64_t)p.v[k] | (uint64_t)d.second[k]) : p.v[k] + floor(d.second[k]); return p; }
std::string playTime(double s){ char b[40]; if (s < 3600) snprintf(b, 40, "%.0f min", floor(s/60)); else if (s < 360000) snprintf(b, 40, "%.0f h %.0f min", floor(s/3600), floor(fmod(s, 3600)/60)); else return fmt(floor(s/3600)) + " h"; return b; }
int bitsOf(double v){ int n = 0; for (uint64_t q = (uint64_t)v; q; q &= q-1) n++; return n; }

// ---- online: everybody can search, but only players who said yes are there
Prof pfFromJson(const Json& j){ Prof p; p.name = cleanUser(j["name"].s); p.ok = !p.name.empty(); p.head = (int)j["head"].num(); if (p.head < 0 || p.head >= NCHAR) p.head = 0; p.chars = std::clamp((int)j["chars"].num(), 1, 9999); static const char* K[PF_COUNT] = {"secs", "mobs", "bosses", "which", "burned", "chests", "flown", "planets"}; for (int k = 0; k < PF_COUNT; k++) p.v[k] = pfSane((double)j[K[k]].num()); return p; }
std::string pfBody(const Prof& p){ std::string b = "{\"p_name\":" + quote(p.name) + ",\"p_head\":" + std::to_string(p.head) + ",\"p_chars\":" + std::to_string(p.chars); static const char* K[PF_COUNT] = {"secs", "mobs", "bosses", "which", "burned", "chests", "flown", "planets"}; for (int k = 0; k < PF_COUNT; k++) b += std::string(",\"p_") + K[k] + "\":" + std::to_string((long long)p.v[k]); return b + "}"; }
int pubState = -1; std::string pubFor, pubSent, pubMsg, findText, findMsg; bool pubBad = false, findBusy = false; std::vector<Prof> found; double pubSync = -1; // pubState: -1 not known yet, 0 not online, 1 online. it belongs to the account pubFor
bool pubWaiting(){ for (auto& r : rpcs) if (r.what != RPC_FIND) return true; return job && job->kind == J_RPC && job->what != RPC_FIND; }
void pubPush(){ Prof p = myProf(); if (p.name.size() < 2) return; std::string b = pfBody(p); if (b != pubSent) rpcs.push_back({RPC_SEND, "/rest/v1/rpc/send_profile", b}); }
void pfOnline(){ // every frame: after your saves went online, your profile goes too
    std::string id = acc.in() ? acc.id : ""; if (id != pubFor){ pubFor = id; pubState = -1; pubSent.clear(); pubMsg.clear(); pubBad = false; pubSync = -1; rpcs.erase(std::remove_if(rpcs.begin(), rpcs.end(), [](const Rpc& r){ return r.what != RPC_FIND; }), rpcs.end()); }
    if (id.empty() || syncLast < 0 || syncLast == pubSync || pubWaiting()) return; pubSync = syncLast; if (pubState < 0) rpcs.push_back({RPC_MINE, "/rest/v1/rpc/my_profile", "{}"}); else if (pubState == 1) pubPush(); }
void rpcResult(Job& j){
    std::string e = j.ok ? "" : j.status == 404 ? "online profiles are not open yet" : j.reply.find("name is taken") != std::string::npos ? "taken" : !j.err.empty() ? j.err : j.status == 0 ? "no connection" : "the server has a problem. try again later"; Json r = parseJson(j.reply);
    if (j.what == RPC_FIND){ findBusy = false; found.clear(); findMsg = e; if (j.ok){ for (auto& q : r.a){ Prof p = pfFromJson(q); if (p.ok && found.size() < 20) found.push_back(p); } if (found.empty()) findMsg = "nobody found"; } return; }
    if (j.acc.id != pubFor) return; pubBad = !j.ok; pubMsg = e; if (e == "taken") pubMsg = "somebody else has this name. choose another one";
    if (j.status == 404 && pubState < 0) pubState = 0; // the owner did not run profiles.sql yet: do not ask again and again
    if (!j.ok) return; if (j.what == RPC_MINE){ pubState = r.a.empty() ? 0 : 1; if (pubState) pubPush(); } if (j.what == RPC_SEND){ pubState = 1; pubSent = j.body; } if (j.what == RPC_HIDE){ pubState = 0; pubSent.clear(); } }
void findNow(){ rpcs.erase(std::remove_if(rpcs.begin(), rpcs.end(), [](const Rpc& r){ return r.what == RPC_FIND; }), rpcs.end()); rpcs.push_back({RPC_FIND, "/rest/v1/rpc/find_profiles", "{\"p_name\":" + quote(findText) + "}"}); findBusy = true; findMsg.clear(); }

// ---- the page
void profCard(const Prof& p, int head, float x, float y){ // 900 x 400. head = what they look like, also an own drawing
    const Color soft = {216,190,176,255}; const float T = (float)GetTime(); panel({x, y, 900, 400}); const float cx = x + 145, cy = y + 152 + sinf(T*2.2f)*4, s = 14; BeginBlendMode(BLEND_ADDITIVE); DrawCircleGradient((int)cx, (int)cy, 150, Color{255,130,40,70}, Color{0,0,0,0}); EndBlendMode(); drawHead(head, {cx - 6.5f*s, cy - 6.5f*s}, s, s, 0, 0, 4, fmodf(T, 3.4f) < 0.12f, 0);
    std::string n = p.name.empty() ? "no name yet" : p.name; float f = std::min(34.f, 34*250.f/std::max(1.f, (float)tw(n.c_str(), 34))); center(n.c_str(), cx, y + 262, f, ACC, true); center(artOf(head).name, cx, y + 304, 18, soft);
    const std::pair<const char*, std::string> A[8] = {{"play time", playTime(p.v[PF_TIME])}, {"monsters burned", fmt(p.v[PF_MOBS])}, {"bosses beaten", fmt(p.v[PF_BOSSES])}, {"characters", std::to_string(p.chars) + " / " + std::to_string(NCHAR)}, {"pixels burned", fmt(p.v[PF_BURNED])}, {"chests opened", fmt(p.v[PF_CHESTS])}, {"pixels flown", fmt(p.v[PF_FLOWN])}, {"planets visited", std::to_string(bitsOf((double)((uint64_t)p.v[PF_PLANETS] & ~1ull))) + " / " + std::to_string(PL_COUNT-1)}};
    for (int k = 0; k < 8; k++){ Rectangle r = {x + 290 + (k%2)*296, y + 22 + (k/2)*64, 286, 56}; DrawRectangleRounded(r, 0.2f, 6, Color{255,255,255,12}); txtR(A[k].first, r.x + 14, r.y + 19, 17, soft); txt(A[k].second.c_str(), r.x + r.width - 14 - tw(A[k].second.c_str(), 24), r.y + 16, 24, RAYWHITE); }
    for (int k = 0; k < NBOSS; k++){ bool on = (uint64_t)p.v[PF_WHICH]>>k & 1; std::string b = BOSS_NAME[k]; if (b.rfind("the ", 0) == 0) b = b.substr(4); Rectangle r = {x + 290 + (k%4)*147, y + 290 + (k/4)*44, 141, 36}; DrawRectangleRounded(r, 0.3f, 6, on ? Color{150,60,16,200} : Color{255,255,255,8}); center(b.c_str(), r.x + r.width/2, r.y + 10, 16, on ? Color{255,226,150,255} : Color{120,102,98,255}); } }
int profTab = 0, profPick = -1;
void openProfile(){ profTab = 0; profPick = -1; findText.clear(); go(S_PROFILE); sfx(SX_WHOOSH, 0.35f, 8); }
void drawProfilePage(){ // main menu -> profiles
    pageBack(); const float k = std::min(bigK(), std::min(GetScreenHeight()/640.f, GetScreenWidth()/960.f)); UiZoom z(k); const float sw = GetScreenWidth()/uiK, sh = GetScreenHeight()/uiK, x = sw/2 - 450, y = std::max(82.f, sh/2 - 238); const Color soft = {216,190,176,255};
    const bool one = profTab && profPick >= 0 && profPick < (int)found.size(); if (button({sw/2 - 250, y - 66, 240, 50}, profTab ? "my profile" : "> my profile <", true, 21)) profTab = 0; if (button({sw/2 + 10, y - 66, 240, 50}, profTab ? "> find players <" : "find players", !onlineUrl.empty(), 21)){ if (!profTab || one){ profPick = -1; if (!profTab) findNow(); profTab = 1; } }
    if (!profTab){ profCard(myProf(), myHead(), x, y); float by = y + 412; const char* l = 0; Color lc = soft;
        if (onlineUrl.empty()) l = "";
        else if (!acc.in()){ l = "sign in, then other players can find you"; if (button({x + 640, by, 260, 52}, "sign in", true, 21)) go(S_ACCOUNT); }
        else if (myName().empty()){ l = "choose a name, then other players can find you"; if (button({x + 640, by, 260, 52}, "choose a name", true, 21)){ wantName = true; go(S_ACCOUNT); } }
        else { bool busy = pubWaiting(); l = busy ? "one moment ..." : pubBad ? pubMsg.c_str() : pubState == 1 ? "everybody can find you and see this page" : "only you and friends in your lobby can see this"; if (pubBad && !busy) lc = {255,130,100,255}; else if (pubState == 1) lc = {150,230,130,255};
            if (pubState == 1){ if (button({x + 640, by, 260, 52}, "hide my profile", !busy, 21)) rpcs.push_back({RPC_HIDE, "/rest/v1/rpc/hide_profile", "{}"}); } else if (button({x + 640, by, 260, 52}, "put my profile online", !busy, 21)){ pubSent.clear(); pubPush(); } if (pubBad && !busy && pubMsg.find("name") != std::string::npos && button({x + 440, by, 190, 52}, "change name", true, 20)){ wantName = true; go(S_ACCOUNT); } }
        txtR(l, x + 8, by + 17, 18, lc); }
    else if (one) profCard(found[profPick], found[profPick].head, x, y);
    else { panel({x, y, 900, 400}); std::string old = findText; bool en = field({x + 24, y + 20, 640, 54}, findText, "name of a player", 16, 3, 24); static double typed = 0; if (old != findText) typed = GetTime() + 0.6; if (button({x + 680, y + 20, 196, 54}, findBusy ? "searching ..." : "search", !findBusy, 21) || en || (typed > 0 && GetTime() > typed)){ typed = 0; findNow(); }
        const float ly = y + 88, lh = 296, row = 58; static float roll = 0, want = 0; const float most = std::max(0.f, found.size()*row - lh); want = std::clamp(want - wheel()*70 + dragIn({x*uiK, ly*uiK, 900*uiK, lh*uiK})/uiK, 0.f, most); if (findBusy) want = 0; roll += (want - roll)*approach(14, uiDt); Vector2 m = mouseUi(); if (!findMsg.empty()) center(findMsg.c_str(), sw/2, ly + 90, 21, soft); else if (found.empty()) center("searching ...", sw/2, ly + 90, 21, soft);
        BeginScissorMode((int)(x*uiK), (int)(ly*uiK), (int)(900*uiK), (int)(lh*uiK)); for (int i = 0; i < (int)found.size(); i++){ const Prof& p = found[i]; Rectangle r = {x + 24, ly + i*row - roll, 852, 52}; if (r.y > ly + lh || r.y + 52 < ly) continue; bool hov = m.y > ly && m.y < ly + lh && CheckCollisionPointRec(m, r); DrawRectangleRounded(r, 0.25f, 6, hov ? Color{255,150,60,50} : Color{255,255,255,12}); drawHead(p.head, {r.x + 10, r.y + 6}, 3, 3, 0, 0, hov ? 4 : 0, false, 0); txt(p.name.c_str(), r.x + 66, r.y + 14, 24, hov ? ACC : RAYWHITE);
            std::string t = playTime(p.v[PF_TIME]) + "    " + fmt(p.v[PF_BOSSES]) + (p.v[PF_BOSSES] == 1 ? " boss    " : " bosses    ") + fmt(p.v[PF_MOBS]) + " monsters"; txtR(t.c_str(), r.x + r.width - 18 - MeasureTextEx(fReg, t.c_str(), 18, 0.36f).x, r.y + 17, 18, soft); if (hov && tapped()){ profPick = i; sfx(SX_TICK, 0.6f); } } EndScissorMode(); }
    if (button({sw/2 - 100, y + 412 + (profTab ? 0 : 62), 200, 48}, "back") || keyHit(KEY_ESCAPE)){ if (one) profPick = -1; else go(S_MENU); }
}
void drawProfileChip(float u, float e){ int sh = GetScreenHeight(); if (button({252*u - (1-e)*440*u, sh - 80*u, 220*u, 60*u}, "profiles", true, std::max(12, (int)(22*u)))) openProfile(); }
