// pixel inferno
// modes: survival, sandbox: limitless
//
// what is where in this file:
//   1. rules      materials, weapons, the world, saving
//   2. physics    flame gas, heat, burning, embers, floating chunks, the player
//   3. effects    shaders and everything that draws the world
//   4. ui         buttons, panels, menus, hud
//   5. sound      every sound is made by math, there are no sound files
//   6. survival   the pixel earth, collecting, monsters, bosses, crafting, building, the map, goals
//   7. online     sign in with an email, worlds and characters saved online (net.cpp talks to the internet)
//   8. main       splash and game loop
// touch.h = fingers (phone), phone.h = what only a phone can do
#include "raylib.h"
#include "rlgl.h"
#include <vector>
#include <string>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <cctype>
#include <algorithm>
#include <filesystem>
#include <unordered_map>
#include <atomic>
#include <memory>
#include <chrono>
#include <map>
#include <thread>
#include <ctime>
#include "assets.h"
#include "net.h"
#include "online.h"
#include "touch.h"
namespace fs = std::filesystem;

// ---------------- small helpers ----------------
static inline Vector2 operator+(Vector2 a, Vector2 b){ return { a.x+b.x, a.y+b.y }; }
static inline Vector2 operator-(Vector2 a, Vector2 b){ return { a.x-b.x, a.y-b.y }; }
static inline Vector2 operator*(Vector2 a, float k){ return { a.x*k, a.y*k }; }
static inline float dot(Vector2 a, Vector2 b){ return a.x*b.x + a.y*b.y; }
static inline float len(Vector2 a){ return sqrtf(a.x*a.x + a.y*a.y); }
static inline Vector2 norm(Vector2 a){ float l = len(a); return l > 1e-5f ? Vector2{ a.x/l, a.y/l } : Vector2{ 0, 0 }; }
static inline float clamp01(float v){ return v < 0 ? 0 : (v > 1 ? 1 : v); }
static inline float mixf(float a, float b, float t){ return a + (b-a)*t; }
static inline float approach(float rate, float dt){ return 1 - expf(-rate*dt); } // smoothing that looks the same at any fps
static inline float easeOut(float t){ t = clamp01(t); return 1 - (1-t)*(1-t)*(1-t); }

static inline uint32_t hash32(uint32_t x){ x^=x>>16; x*=0x7feb352d; x^=x>>15; x*=0x846ca68b; x^=x>>16; return x; }
static uint32_t rngState = 0x9E3779B9u;
static inline uint32_t rnd32(){ rngState ^= rngState<<13; rngState ^= rngState>>17; rngState ^= rngState<<5; return rngState; }
static inline float frand(){ return (rnd32() >> 8) * (1.f/16777216.f); } // 0..1
static inline float frandS(){ return frand()*2 - 1; }                     // -1..1
static inline Vector2 rndDir(){ float a = frand()*6.2832f; return { cosf(a), sinf(a) }; }

// ---------------- materials ----------------
enum Mat : uint8_t { M_EMPTY, M_GRASS, M_LEAF, M_WOOD, M_ICE, M_SAND, M_ROCK, M_STONE, M_ORE, M_SHINY, M_METAL, M_CRYSTAL, M_WATER,
    M_PINE, M_JLEAF, M_ACACIA, M_BLOSSOM, M_PALM, M_CACTUS, M_SHROOM,                                        // survival: plants
    M_SNOW, M_GRANITE, M_BASALT, M_OBSIDIAN, M_BLACKICE, M_COAL, M_COPPER, M_IRON, M_GOLD, M_TITAN,          // the ground and what hides in it
    M_PLANK, M_BRICK, M_CONCRETE, M_MARBLE, M_GLASS, M_CRATE, M_CHEST, M_ALTAR, M_LAMP, M_CAMP, M_FORGE,     // buildings. the last three glow
    M_GOO, M_FUR, M_BONE, M_FROST, M_MAGMA, M_VOID,                                                          // monsters
    M_LOG, M_HEARTH, M_KILN,
    M_BIRCH, M_PINEWOOD, M_ACAWOOD, M_PALMWOOD, M_CHERRY, M_BAMBOO, M_MAPLEWOOD, M_REDWOOD, M_ROSEWOOD, M_EBONY, M_BAOBAB, M_MANGWOOD, M_BIRCHLEAF, M_MAPLERED, M_MAPLEGOLD, M_REDLEAF, M_ROSELEAF, M_EBONYLEAF, M_BAMBOOLEAF, M_MANGLEAF, M_FERN, M_LAVENDER, M_TULIPS, M_HEATHER, M_BLOSSOM2, M_CORAL, M_CORAL2,
    M_SALT, M_EMERALD, M_RUBY, M_SAPPHIRE, M_DIAMOND, M_JADE, M_AMBER, M_OPAL, M_AMETHYST, M_SULFUR, M_SILVER, M_LAPIS, M_URANIUM, M_METEORITE, M_PEARL, M_REDROCK, M_TORII,  // the trees of the world, precious stones, red rock and painted wood
    M_MERCROCK, M_VENUSROCK, M_MARSROCK, M_SUNCRUST, M_GRAPHITE, M_COREIRON, M_ACID, M_METALSNOW, M_RUST, M_OLIVINE, M_DRYICE, M_AMMONIA, M_HYDROGEN, M_METALH, M_HELIUM, M_RINGICE, M_METHANE, M_SUPERICE, M_NITROGEN, M_BLUEDIAMOND, M_PLASMA, M_STARCORE,
    M_TIN, M_QUARTZ, M_GARNET, M_FLUORITE, M_MALACHITE, M_TURQUOISE, M_TOPAZ, M_ONYX, M_MOONSTONE, M_COBALT, M_PLATINUM, M_TANZANITE, M_PYELLOW, M_PCREAM, M_PWHITE, M_PPINK, M_PRED, M_PORANGE, M_PTERRA, M_PBLUE, M_PSKY, M_PGREEN, M_PVIOLET, M_PSLATE, M_PDARK, M_PGOLD, // the painted houses of the cities
    M_COUNT };  // the other planets and the sun
//                                                                      // campfires, lamps and forges: nothing can burn them. new materials always go at the end: saves store the numbers
struct MatInfo { const char* name; Color col; int hp; int tier; int value; float flam; float dens; int cond; int cool; };
// tier = weakest weapon tier that can damage it. flam = chance per second to catch fire from a burning neighbour
// dens = weight of one pixel. cond = how fast heat spreads inside it. cool = how fast it cools down
MatInfo MATS[M_COUNT] = {
    {"empty",   {0,0,0,0},          0, 0, 0,  0.f,  0.0f,  0,  0},
    {"grass",   {70,160,60,255},    2, 0, 1,  3.0f, 0.4f, 10, 12},
    {"leaves",  {40,120,45,255},    3, 0, 1,  2.2f, 0.3f, 10, 12},
    {"wood",    {120,80,45,255},    8, 0, 2,  1.2f, 0.7f, 14, 10},
    {"ice",     {170,220,240,255},  5, 0, 1,  0.f,  0.9f, 60, 40},
    {"sand",    {200,180,120,255},  8, 1, 1,  0.f,  1.2f, 22, 13},
    {"rock",    {95,95,105,255},   10, 1, 1,  0.f,  1.5f, 30, 10},
    {"stone",   {70,70,80,255},    22, 2, 3,  0.f,  1.8f, 34,  9},
    {"ore",     {150,110,70,255},  26, 2, 12, 0.f,  2.2f, 46,  8},
    {"shiny",   {250,210,80,255},  30, 2, 60, 0.f,  2.6f, 60,  8},
    {"metal",   {150,160,175,255}, 45, 3, 20, 0.f,  3.0f, 90,  6},
    {"crystal", {170,90,230,255},  60, 3, 120,0.f,  1.7f, 40, 10},
    {"water",   {50,100,200,255},  80, 4, 0,  0.f,  1.0f, 40, 60},
    // plants
    {"pine",    {30,94,56,255},     3, 0, 1,  2.4f, 0.3f, 10, 12},
    {"jungle leaves",{34,134,44,255},3,0, 1,  1.5f, 0.3f, 10, 14},
    {"acacia",  {156,160,54,255},   3, 0, 1,  2.6f, 0.3f, 10, 12},
    {"blossom", {244,162,198,255},  3, 0, 1,  2.2f, 0.3f, 10, 12},
    {"palm",    {74,164,62,255},    3, 0, 1,  2.0f, 0.3f, 10, 12},
    {"cactus",  {66,144,74,255},    5, 0, 1,  0.8f, 0.6f, 10, 14},
    {"glow shroom",{104,236,222,255},3,0, 1,  1.0f, 0.3f, 10, 12},
    // ground
    {"snow",    {234,241,250,255},  3, 0, 1,  0.f,  0.4f, 50, 40},
    {"granite", {116,88,98,255},   58, 3, 3,  0.f,  2.0f, 36,  9},
    {"basalt",  {58,54,66,255},    24, 2, 2,  0.f,  2.0f, 34,  9},
    {"obsidian",{44,30,66,255},    64, 3, 9,  0.f,  2.0f, 36,  8},
    {"black ice",{34,46,96,255},  120, 4, 20, 0.f,  2.0f, 30, 40},
    {"coal",    {40,40,48,255},    12, 1, 4,  0.5f, 1.2f, 26,  8},
    {"copper",  {212,120,66,255},  15, 1, 6,  0.f,  2.4f, 80,  7},
    {"iron",    {206,184,168,255}, 30, 2, 12, 0.f,  2.8f, 80,  7},
    {"gold",    {252,206,58,255},  26, 2, 40, 0.f,  3.4f, 90,  6},
    {"titanium",{146,206,226,255}, 66, 3, 60, 0.f,  2.6f, 70,  7},
    // buildings
    {"planks",  {172,120,68,255},   9, 0, 2,  0.9f, 0.7f, 14, 10},
    {"brick",   {168,80,64,255},   22, 2, 2,  0.f,  1.6f, 26, 10},
    {"concrete",{150,150,158,255}, 28, 2, 2,  0.f,  1.8f, 28, 10},
    {"marble",  {228,224,216,255}, 30, 2, 3,  0.f,  1.8f, 30, 10},
    {"glass",   {168,218,236,255},  5, 1, 2,  0.f,  1.2f, 40, 12},
    {"crate",   {196,138,72,255},   6, 0, 2,  1.2f, 0.6f, 14, 10},
    {"chest",   {224,156,44,255},  14, 0, 9,  0.f,  0.9f, 20, 10},
    {"altar",   {134,70,210,255}, 255, 9, 0,  0.f,  3.0f, 10, 30},
    {"lamp",    {255,226,140,255}, 20, 9, 0,  0.f,  1.0f,  0, 60},
    {"campfire",{255,150,50,255},  20, 9, 0,  0.f,  1.0f,  0, 60},
    {"forge",   {255,112,36,255},  20, 9, 0,  0.f,  1.0f,  0, 60},
    // monsters
    {"goo",     {92,204,92,255},   12, 0, 2,  0.f,  0.5f, 16, 14},
    {"fur",     {96,72,100,255},    9, 0, 2,  1.0f, 0.5f, 14, 12},
    {"bone",    {136,130,140,255}, 26, 1, 3,  0.f,  1.2f, 26, 10},
    {"frost",   {152,214,244,255}, 24, 1, 3,  0.f,  0.8f, 26, 30},
    {"magma",   {228,90,32,255},   46, 2, 5,  0.f,  1.6f, 30,  6},
    {"void",    {78,56,132,255},  100, 3, 9,  0.f,  1.6f, 24, 16},
    {"log",     {128,82,46,255},   20, 9, 0,  0.f,  1.0f,  0, 60},
    {"hearth",  {78,72,84,255},    20, 9, 0,  0.f,  1.0f,  0, 60},
    {"kiln",    {160,82,64,255},   20, 9, 0,  0.f,  1.0f,  0, 60},
    // the woods of the world, their leaves and flowers
    {"birch wood",{226,220,204,255},8,0, 2,  1.2f, 0.7f, 14, 10},
    {"pine wood",{142,94,54,255},8,0, 2,  1.2f, 0.7f, 14, 10},
    {"acacia wood",{196,104,56,255},9,0, 2,  1.2f, 0.7f, 14, 10},
    {"palm wood",{178,142,92,255},7,0, 2,  1.2f, 0.7f, 14, 10},
    {"cherry wood",{150,72,78,255},9,0, 2,  1.2f, 0.7f, 14, 10},
    {"bamboo",{142,186,70,255},5,0, 2,  1.2f, 0.7f, 14, 10},
    {"maple wood",{172,112,74,255},10,0, 2,  1.2f, 0.7f, 14, 10},
    {"redwood",{158,66,40,255},14,0, 2,  1.2f, 0.7f, 14, 10},
    {"rosewood",{116,34,46,255},13,0, 2,  1.2f, 0.7f, 14, 10},
    {"ebony",{48,38,46,255},16,0, 2,  1.2f, 0.7f, 14, 10},
    {"baobab wood",{168,136,110,255},12,0, 2,  1.2f, 0.7f, 14, 10},
    {"mangrove wood",{112,92,62,255},9,0, 2,  1.2f, 0.7f, 14, 10},
    {"birch leaves",{168,196,74,255},3,0, 1,  2.2f, 0.3f, 10, 12},
    {"red leaves",{214,66,40,255},3,0, 1,  2.2f, 0.3f, 10, 12},
    {"golden leaves",{238,158,42,255},3,0, 1,  2.2f, 0.3f, 10, 12},
    {"redwood needles",{46,96,62,255},3,0, 1,  2.2f, 0.3f, 10, 12},
    {"rosewood leaves",{72,132,66,255},3,0, 1,  2.2f, 0.3f, 10, 12},
    {"ebony leaves",{28,92,58,255},3,0, 1,  2.2f, 0.3f, 10, 12},
    {"bamboo leaves",{110,176,62,255},3,0, 1,  2.2f, 0.3f, 10, 12},
    {"mangrove leaves",{88,128,58,255},3,0, 1,  2.2f, 0.3f, 10, 12},
    {"fern",{70,154,84,255},3,0, 1,  2.2f, 0.3f, 10, 12},
    {"lavender",{150,112,214,255},3,0, 1,  2.2f, 0.3f, 10, 12},
    {"tulips",{236,72,80,255},3,0, 1,  2.2f, 0.3f, 10, 12},
    {"heather",{170,92,150,255},3,0, 1,  2.2f, 0.3f, 10, 12},
    {"pale blossom",{252,206,224,255},3,0, 1,  2.2f, 0.3f, 10, 12},
    {"coral",{255,122,116,255},3,0, 1,  0.6f, 0.3f, 10, 12},
    {"blue coral",{110,140,240,255},3,0, 1,  0.6f, 0.3f, 10, 12},
    // precious stones. each one hides in its own part of the earth (GEMS)
    {"pink salt",{248,172,166,255},16,1,60, 0.f,  2.0f, 46,  9},
    {"emerald",{44,204,112,255},46,3,60, 0.f,  2.0f, 46,  9},
    {"ruby",{232,38,72,255},46,3,60, 0.f,  2.0f, 46,  9},
    {"sapphire",{48,96,236,255},46,3,60, 0.f,  2.0f, 46,  9},
    {"diamond",{206,246,255,255},70,3,60, 0.f,  2.0f, 46,  9},
    {"jade",{92,186,130,255},28,2,60, 0.f,  2.0f, 46,  9},
    {"amber",{248,164,40,255},12,1,60, 0.f,  2.0f, 46,  9},
    {"opal",{214,226,240,255},34,3,60, 0.f,  2.0f, 46,  9},
    {"amethyst",{166,92,232,255},28,2,60, 0.f,  2.0f, 46,  9},
    {"sulfur",{236,226,64,255},10,1,60, 0.f,  2.0f, 46,  9},
    {"silver",{214,222,234,255},28,2,60, 0.f,  2.0f, 46,  9},
    {"lapis",{38,70,184,255},26,2,60, 0.f,  2.0f, 46,  9},
    {"uranium",{140,240,60,255},60,3,60, 0.f,  2.0f, 46,  9},
    {"meteorite",{104,86,110,255},52,3,60, 0.f,  2.0f, 46,  9},
    {"pearl shell",{246,232,236,255},8,0,60, 0.f,  2.0f, 46,  9},
    {"red rock",{188,96,62,255},14,1, 2,  0.f,  1.4f, 24, 10},
    {"painted wood",{214,58,40,255},9,0, 2,  0.9f,  1.4f, 24, 10},
    // space: first the plain rocks, then what each planet is known for
    {"mercury rock",{142,130,124,255},20,1, 2, 0.f,  1.8f, 30,  9},
    {"venus rock",{172,108,56,255},   20,1, 2, 0.f,  1.8f, 30,  9},
    {"mars rock",{164,82,52,255},     20,1, 2, 0.f,  1.8f, 30,  9},
    {"sun crust",{122,40,20,255},     34,2, 2, 0.f,  1.8f, 60,  4},
    {"graphite",{66,68,82,255},       34,2,60, 0.f,  1.6f, 46,  9},
    {"core iron",{226,164,128,255},   62,3,60, 0.f,  3.0f, 80,  7},
    {"acid crystal",{204,226,54,255}, 14,1,60, 0.f,  1.2f, 40, 10},
    {"metal snow",{206,206,220,255},  32,2,60, 0.f,  2.6f, 80,  8},
    {"mars rust",{222,92,38,255},     16,1,60, 0.f,  2.0f, 40,  9},
    {"olivine",{152,200,66,255},      42,2,60, 0.f,  2.0f, 40,  9},
    {"dry ice",{228,240,248,255},     10,1,60, 0.f,  1.0f, 50, 24},
    {"ammonia ice",{240,216,176,255}, 14,1,60, 0.f,  0.9f, 46, 16},
    {"frozen hydrogen",{250,176,206,255},8,1,60, 1.6f, 0.4f, 24, 12},
    {"metallic hydrogen",{176,200,240,255},88,3,60, 0.f, 2.8f, 90,  6},
    {"helium ice",{255,226,128,255},  10,1,60, 0.f,  0.4f, 46, 14},
    {"ring ice",{214,206,190,255},    16,1,60, 0.f,  1.0f, 46, 16},
    {"methane ice",{104,222,216,255}, 12,1,60, 1.1f, 0.8f, 24, 14},
    {"superionic ice",{84,70,136,255},84,3,60, 0.f,  2.4f, 60,  7},
    {"nitrogen ice",{140,176,250,255},14,1,60, 0.f,  0.9f, 46, 18},
    {"neptune diamond",{74,128,255,255},84,3,60, 0.f, 2.4f, 46, 9},
    {"sun plasma",{255,170,40,255},   44,3,60, 0.f,  1.0f, 90,  3},
    {"star core",{255,248,206,255},  110,3,60, 0.f,  3.4f, 90,  3},
    {"tin",{196,206,206,255},18,1,8,0.f,2.0f,46,9},
    {"quartz",{250,240,248,255},20,1,10,0.f,2.0f,46,9},
    {"garnet",{168,30,52,255},22,1,14,0.f,2.0f,46,9},
    {"fluorite",{150,120,250,255},22,1,16,0.f,2.0f,46,9},
    {"malachite",{18,150,98,255},28,2,20,0.f,2.0f,46,9},
    {"turquoise",{64,214,204,255},30,2,24,0.f,2.0f,46,9},
    {"topaz",{255,184,70,255},32,2,28,0.f,2.0f,46,9},
    {"onyx",{44,40,56,255},36,2,30,0.f,2.0f,46,9},
    {"moonstone",{196,216,255,255},34,2,32,0.f,2.0f,46,9},
    {"cobalt",{44,84,200,255},40,3,44,0.f,2.0f,46,9},
    {"platinum",{226,232,244,255},50,3,70,0.f,2.0f,46,9},
    {"tanzanite",{92,74,226,255},48,3,80,0.f,2.0f,46,9},
    {"yellow house",{244,204,92,255},13,1,2,0.f,1.5f,26,10},
    {"cream house",{236,220,186,255},13,1,2,0.f,1.5f,26,10},
    {"white house",{244,242,236,255},13,1,2,0.f,1.5f,26,10},
    {"pink house",{240,164,172,255},13,1,2,0.f,1.5f,26,10},
    {"red house",{196,58,52,255},13,1,2,0.f,1.5f,26,10},
    {"orange house",{236,144,70,255},13,1,2,0.f,1.5f,26,10},
    {"terracotta house",{188,92,60,255},13,1,2,0.f,1.5f,26,10},
    {"blue house",{58,96,186,255},13,1,2,0.f,1.5f,26,10},
    {"sky blue house",{132,196,232,255},13,1,2,0.f,1.5f,26,10},
    {"green house",{84,146,96,255},13,1,2,0.f,1.5f,26,10},
    {"violet house",{146,104,190,255},13,1,2,0.f,1.5f,26,10},
    {"slate house",{108,118,140,255},13,1,2,0.f,1.5f,26,10},
    {"dark house",{54,52,64,255},13,1,2,0.f,1.5f,26,10},
    {"golden house",{230,180,62,255},13,1,2,0.f,1.5f,26,10},
};
bool isTrunk(int m){ return m == M_WOOD || (m >= M_BIRCH && m <= M_MANGWOOD); }
bool isCoral(int m){ return m == M_CORAL || m == M_CORAL2; }
bool isPlant(int m){ return m == M_LEAF || m == M_GRASS || m == M_WOOD || (m >= M_PINE && m <= M_SHROOM) || (m >= M_BIRCH && m <= M_CORAL2); }
bool isLeaf(int m){ return m == M_LEAF || (m >= M_PINE && m <= M_PALM) || (m >= M_BIRCHLEAF && m <= M_BLOSSOM2); }
bool isJewel(int m){ return (m >= M_SALT && m <= M_PEARL) || (m >= M_GRAPHITE && m <= M_TANZANITE); } // the rare stones of the earth and the treasures of space


// ---------------- survival: the ground you fly over ----------------
// the earth has two layers: the ground (floor) and everything that stands on it (the normal pixels). floors from FL_CAVE on are inside mountains
enum Floor : uint8_t { FL_NONE, FL_DEEP, FL_SEA, FL_SHALLOW, FL_REEF, FL_BEACH, FL_GRASS, FL_FOREST, FL_JUNGLE, FL_SAVANNA, FL_STEPPE, FL_TUNDRA, FL_FLOWER1, FL_FLOWER2, FL_FLOWER3, FL_PETAL, FL_AUTUMN, FL_BIRCHG, FL_BAMBOOG, FL_REDWOODG, FL_HEATH, FL_LAVENDER, FL_TULIPR, FL_TULIPY, FL_TULIPP, FL_FERNG, FL_SWAMP,
    FL_SNOW, FL_ICE, FL_DUNE, FL_REDSAND, FL_GRAVEL, FL_SALT, FL_BADLAND, FL_BLACKSAND, FL_MUD,
    FL_ROAD, FL_LINE, FL_TILE, FL_PLANK, FL_CARPET, FL_ASH, FL_CAVE, FL_CAVEICE, FL_CAVEHOT, FL_POOL, FL_LAVA, // new floors always go at the end: saves store the numbers
    FL_MERC, FL_MERCD, FL_VENUS, FL_VENUSD, FL_ACID, FL_MARS, FL_MARSD, FL_DRYICE, FL_JUP1, FL_JUP2, FL_JUP3, FL_JUPRED, FL_SAT1, FL_SAT2, FL_RING, FL_URA1, FL_URA2, FL_NEP1, FL_NEP2, FL_NEP3, FL_SUN, FL_SUN2, FL_SUNSPOT, FL_COBBLE, FL_CREAMT, FL_PITCH, FL_PITCH2, FL_COUNT }; // the other planets
enum FloorKind : uint8_t { FK_DEEP = 10, FK_SEA = 20, FK_SHALLOW = 30, FK_LAVA = 40, FK_GLITTER = 50, FK_GRASS = 60, FK_GAS = 70, FK_PLASMA = 80, FK_FIRE = 100, FK_PLAIN = 255 }; // tells the shader what moves. FK_FIRE..+100 = burning grass
struct FloorInfo { Color col; int vary; uint8_t kind; };
FloorInfo FLOORS[FL_COUNT] = {
    {{8,9,16,255},0,FK_PLAIN}, {{22,62,120,255},3,FK_DEEP}, {{36,92,158,255},4,FK_SEA}, {{66,146,190,255},5,FK_SHALLOW}, {{70,186,196,255},8,FK_SHALLOW}, {{226,206,150,255},12,FK_PLAIN},
    {{98,166,72,255},13,FK_GRASS}, {{66,126,60,255},14,FK_GRASS}, {{44,118,48,255},16,FK_GRASS}, {{190,172,84,255},14,FK_GRASS}, {{164,170,90,255},14,FK_GRASS}, {{132,134,106,255},14,FK_GRASS},
    {{246,226,96,255},8,FK_GRASS}, {{238,110,120,255},8,FK_GRASS}, {{186,140,240,255},8,FK_GRASS},
    {{240,168,198,255},16,FK_GRASS}, {{204,122,52,255},20,FK_GRASS}, {{134,170,80,255},13,FK_GRASS}, {{112,142,66,255},14,FK_GRASS}, {{98,84,56,255},15,FK_GRASS}, {{140,104,122,255},18,FK_GRASS}, {{152,122,190,255},12,FK_GRASS}, {{226,64,72,255},14,FK_GRASS}, {{246,206,66,255},12,FK_GRASS}, {{228,120,186,255},14,FK_GRASS}, {{58,132,82,255},15,FK_GRASS}, {{82,104,62,255},14,FK_GRASS},
    {{230,238,248,255},7,FK_GLITTER}, {{176,216,238,255},9,FK_GLITTER}, {{224,190,124,255},12,FK_PLAIN}, {{200,108,62,255},14,FK_PLAIN}, {{134,130,126,255},20,FK_PLAIN}, {{240,228,226,255},8,FK_GLITTER}, {{204,124,80,255},14,FK_PLAIN}, {{58,56,66,255},12,FK_PLAIN}, {{96,80,58,255},12,FK_PLAIN},
    {{70,72,82,255},7,FK_PLAIN}, {{222,214,170,255},6,FK_PLAIN}, {{166,164,166,255},9,FK_PLAIN}, {{146,100,58,255},12,FK_PLAIN}, {{152,52,58,255},8,FK_PLAIN}, {{44,38,40,255},12,FK_PLAIN},
    {{62,56,60,255},12,FK_PLAIN}, {{84,100,130,255},12,FK_PLAIN}, {{66,44,46,255},12,FK_PLAIN}, {{40,104,122,255},6,FK_SHALLOW}, {{255,120,30,255},10,FK_LAVA},
    {{150,138,130,255},16,FK_PLAIN}, {{112,102,100,255},16,FK_PLAIN}, {{206,144,64,255},14,FK_PLAIN}, {{152,92,44,255},14,FK_PLAIN}, {{190,204,48,255},8,FK_SHALLOW}, {{202,100,58,255},14,FK_PLAIN}, {{140,68,46,255},14,FK_PLAIN}, {{232,238,246,255},7,FK_GLITTER},
    {{224,200,164,255},6,FK_GAS}, {{182,122,80,255},6,FK_GAS}, {{240,230,210,255},6,FK_GAS}, {{204,80,50,255},6,FK_GAS}, {{234,210,152,255},5,FK_GAS}, {{204,172,112,255},5,FK_GAS}, {{60,54,66,255},8,FK_GAS},
    {{152,222,228,255},4,FK_GAS}, {{116,194,208,255},4,FK_GAS}, {{58,100,218,255},5,FK_GAS}, {{36,66,168,255},5,FK_GAS}, {{160,194,248,255},5,FK_GAS}, {{255,150,30,255},8,FK_PLASMA}, {{255,196,60,255},8,FK_PLASMA}, {{132,40,14,255},8,FK_PLASMA},
    {{128,120,116,255},14,FK_PLAIN}, {{206,196,176,255},8,FK_PLAIN}, {{74,168,70,255},5,FK_PLAIN}, {{92,188,84,255},5,FK_PLAIN},
};
static inline bool grassy(int f){ return f >= FL_GRASS && f <= FL_SWAMP; }
static inline bool watery(int f){ return f >= FL_DEEP && f <= FL_REEF; }
static inline bool caveFloor(int f){ return f >= FL_CAVE && f <= FL_LAVA; }

// ---------------- survival: what you collect ----------------
enum Res { R_WOOD, R_FIBER, R_STONE, R_GLASS, R_COAL, R_COPPER, R_IRON, R_GOLD, R_CRYSTAL, R_TITAN, R_OBSIDIAN, R_ICE, R_SCRAP, R_EMBER, R_CROWN, R_FROST, R_MAGMA, R_ZERO,
    R_BIRCH, R_PINE, R_ACACIA, R_PALM, R_CHERRY, R_BAMBOO, R_MAPLE, R_REDWOOD, R_ROSEWOOD, R_EBONY, R_BAOBAB, R_MANGROVE, R_SALT, R_EMERALD, R_RUBY, R_SAPPHIRE, R_DIAMOND, R_JADE, R_AMBER, R_OPAL, R_AMETHYST, R_SULFUR, R_SILVER, R_LAPIS, R_URANIUM, R_METEORITE, R_PEARL, R_CORAL,
    R_GRAPHITE, R_COREIRON, R_ACID, R_METALSNOW, R_RUST, R_OLIVINE, R_DRYICE, R_AMMONIA, R_HYDROGEN, R_METALH, R_HELIUM, R_RINGICE, R_METHANE, R_SUPERICE, R_NITROGEN, R_BLUEDIAMOND, R_PLASMA, R_STARCORE,
    R_TIN, R_QUARTZ, R_GARNET, R_FLUORITE, R_MALACHITE, R_TURQUOISE, R_TOPAZ, R_ONYX, R_MOONSTONE, R_COBALT, R_PLATINUM, R_TANZANITE, R_SILK, R_STING, R_INK, R_SCALE, R_COUNT }; // new ones always go at the end: saves store them in this order
const int R_OLD = R_ZERO + 1; bool isWoodRes(int r){ return r == R_WOOD || (r >= R_BIRCH && r <= R_MANGROVE); }
struct ResInfo { const char* name; Color col; const char* where; }; // where = the help text in the crafting menu
const ResInfo RES[R_COUNT] = { {"wood",{188,128,74,255},"every normal tree. birch, pine, acacia and palm count too"}, {"fiber",{126,200,90,255},"leaves, bushes, cactus"}, {"stone",{160,160,176,255},"mountains, city houses"}, {"glass",{180,230,244,255},"city windows, desert sand"}, {"coal",{104,104,122,255},"all mountains"}, {"copper",{236,142,84,255},"small mountains, like the alps"}, {"iron",{222,206,196,255},"big mountains: rockies, urals, andes"}, {"gold",{255,214,74,255},"big mountains: rockies, andes, himalaya"}, {"crystal",{206,134,255,255},"deep in the andes and the himalaya"}, {"titanium",{150,216,240,255},"himalaya, some in the andes"}, {"obsidian",{134,96,190,255},"volcanos"}, {"ice",{176,226,250,255},"snow and ice, far north or south"}, {"scrap",{196,170,130,255},"crates in cabins and cities"}, {"ember dust",{255,130,60,255},"cave monsters, chests"},
    {"slime crown",{130,240,110,255},"beat the slime king"}, {"frost core",{130,220,255,255},"beat the frost worm"}, {"magma heart",{255,96,40,255},"beat the magma heart"}, {"zero shard",{190,150,255,255},"beat absolute zero"},
    {"birch wood",{226,220,204,255},"white trees: finland, baltic lands, russia"}, {"pine wood",{142,94,54,255},"dark needle trees: canada, siberia, scandinavia"}, {"acacia wood",{196,104,56,255},"flat trees: african savanna"}, {"palm wood",{178,142,92,255},"warm beaches"}, {"cherry wood",{150,72,78,255},"sakura woods: japan and korea"}, {"bamboo",{142,186,70,255},"bamboo woods: china, taiwan"}, {"maple wood",{172,112,74,255},"autumn woods: east of canada"}, {"redwood",{158,66,40,255},"giant trees: north of california"}, {"rosewood",{196,66,84,255},"south india, madagascar, east of brazil"}, {"ebony",{122,104,126,255},"black trees: cameroon, sri lanka"}, {"baobab wood",{168,136,110,255},"fat trees: madagascar, mozambique, senegal"}, {"mangrove wood",{112,92,62,255},"swamps: bangladesh, florida, borneo"}, {"pink himalayan salt",{248,172,166,255},"only in and around the himalaya"}, {"emerald",{44,204,112,255},"colombia, zambia, brazil"}, {"ruby",{232,38,72,255},"burma, mozambique"}, {"sapphire",{48,96,236,255},"sri lanka, madagascar, east australia, kashmir"}, {"diamond",{206,246,255,255},"south africa, yakutia, north of canada"}, {"jade",{92,186,130,255},"taklamakan, burma, new zealand, guatemala"}, {"amber",{248,164,40,255},"the baltic coast, dominican republic"}, {"opal",{214,226,240,255},"the outback of australia"}, {"amethyst",{166,92,232,255},"uruguay, ural, korea"}, {"sulfur",{236,226,64,255},"volcanos, java, sicily, iceland"}, {"silver",{214,222,234,255},"mexico, bolivia, saxony, nevada"}, {"lapis",{84,120,236,255},"afghanistan, north of chile"}, {"uranium",{140,240,60,255},"niger, kazakhstan, namibia, canada"}, {"meteorite",{176,150,186,255},"antarctica, arizona, tunguska, meteors that fall"}, {"pearl",{246,232,236,255},"shells in warm shallow seas: persian gulf, japan, polynesia"}, {"coral",{255,122,116,255},"coral reefs: australia, caribbean, red sea"},
    {"graphite",{132,136,160,255},"mercury: its dark ground is full of it"}, {"core iron",{226,164,128,255},"mercury: deep in the rock. the planet is one big ball of iron"}, {"sulfuric acid",{204,226,54,255},"venus: it rains acid there"}, {"metal snow",{206,206,220,255},"venus: metal falls like snow on its mountains"}, {"mars rust",{222,92,38,255},"mars: rust makes the planet red"}, {"olivine",{152,200,66,255},"mars: green stones in the rock"}, {"dry ice",{228,240,248,255},"mars: at the north pole and the south pole"},
    {"ammonia ice",{240,216,176,255},"jupiter: its clouds are made of it"}, {"hydrogen",{250,176,206,255},"jupiter, saturn, uranus. it burns very well"}, {"metallic hydrogen",{176,200,240,255},"jupiter: deep inside, pressed until it is metal"}, {"helium",{255,226,128,255},"saturn, jupiter and the sun"}, {"ring ice",{214,206,190,255},"saturn: the rings, all around the middle of the planet"}, {"methane ice",{104,222,216,255},"uranus and neptune: it makes them blue"}, {"superionic ice",{140,120,220,255},"uranus: deep inside. hot, black ice"}, {"nitrogen ice",{140,176,250,255},"neptune: from its frozen moon triton"}, {"neptune diamond",{74,128,255,255},"neptune: it rains diamonds there"}, {"sun plasma",{255,170,40,255},"the sun: loops of fire"}, {"star core",{255,248,206,255},"the sun: deep in the hard crust"},
    {"tin",{206,220,220,255},"saxony, cornwall, malaysia, bolivia"}, {"quartz",{250,232,246,255},"the alps, arkansas, brazil"}, {"garnet",{214,48,70,255},"bohemia, norway, new york, india"}, {"fluorite",{166,138,255,255},"the black forest, england, mongolia"}, {"malachite",{34,184,118,255},"congo, ural, arizona"}, {"turquoise",{72,226,214,255},"persia, sinai, new mexico, tibet"}, {"topaz",{255,190,78,255},"brazil, saxony, japan"}, {"onyx",{112,104,140,255},"mexico, arabia, west of india"}, {"moonstone",{204,222,255,255},"sri lanka, norway, australia"}, {"cobalt",{70,116,240,255},"congo, morocco, finland"}, {"platinum",{232,238,250,255},"south africa, ural, colombia"}, {"tanzanite",{122,104,250,255},"tanzania. nowhere else on the earth"},
    {"spider silk",{236,236,250,255},"beat the spider queen"}, {"golden sting",{255,196,60,255},"beat the scorpion king"}, {"kraken ink",{96,70,200,255},"beat the kraken"}, {"dragon scale",{255,90,60,255},"beat the fire dragon"} };
struct Drop { int8_t res; float amount; }; // what one burned pixel gives you
const Drop DROPS[M_COUNT] = { {-1,0},{R_FIBER,.25f},{R_FIBER,.25f},{R_WOOD,1},{R_ICE,.5f},{R_GLASS,.35f},{R_STONE,.25f},{R_STONE,.3f},{R_COPPER,1},{R_GOLD,3},{R_IRON,1},{R_CRYSTAL,1},{-1,0},
    {R_FIBER,.25f},{R_FIBER,.3f},{R_FIBER,.25f},{R_FIBER,.3f},{R_FIBER,.3f},{R_FIBER,.6f},{R_FIBER,2},
    {R_ICE,.2f},{R_STONE,.35f},{R_STONE,.3f},{R_OBSIDIAN,1},{R_ICE,2},{R_COAL,1},{R_COPPER,1},{R_IRON,1},{R_GOLD,1},{R_TITAN,1},
    {R_WOOD,.6f},{R_STONE,.3f},{R_STONE,.3f},{R_STONE,.3f},{R_GLASS,1},{R_SCRAP,.34f},{-1,0},{-1,0},{-1,0},{-1,0},{-1,0},
    {R_EMBER,.05f},{R_EMBER,.05f},{R_EMBER,.06f},{R_EMBER,.07f},{R_EMBER,.08f},{R_EMBER,.10f}, {-1,0},{-1,0},{-1,0},
    {R_BIRCH,1},{R_PINE,1},{R_ACACIA,1},{R_PALM,3},{R_CHERRY,1},{R_BAMBOO,1},{R_MAPLE,1},{R_REDWOOD,1},{R_ROSEWOOD,1},{R_EBONY,1},{R_BAOBAB,1},{R_MANGROVE,1},
    {R_FIBER,.3f},{R_FIBER,.3f},{R_FIBER,.3f},{R_FIBER,.3f},{R_FIBER,.3f},{R_FIBER,.3f},{R_FIBER,.3f},{R_FIBER,.3f},{R_FIBER,.3f},{R_FIBER,.3f},{R_FIBER,.3f},{R_FIBER,.3f},{R_FIBER,.3f},{R_CORAL,.5f},{R_CORAL,.5f},
    {R_SALT,1},{R_EMERALD,1},{R_RUBY,1},{R_SAPPHIRE,1},{R_DIAMOND,1},{R_JADE,1},{R_AMBER,1},{R_OPAL,1},{R_AMETHYST,1},{R_SULFUR,1},{R_SILVER,1},{R_LAPIS,1},{R_URANIUM,1},{R_METEORITE,1},{R_PEARL,3},{R_STONE,0.3f},{R_CHERRY,0.6f},
    {R_STONE,0.35f},{R_STONE,0.35f},{R_STONE,0.35f},{R_EMBER,0.04f},{R_GRAPHITE,1},{R_COREIRON,1},{R_ACID,1},{R_METALSNOW,1},{R_RUST,1},{R_OLIVINE,1},{R_DRYICE,1},{R_AMMONIA,1},{R_HYDROGEN,1},{R_METALH,1},{R_HELIUM,1},{R_RINGICE,1},{R_METHANE,1},{R_SUPERICE,1},{R_NITROGEN,1},{R_BLUEDIAMOND,1},{R_PLASMA,1},{R_STARCORE,1},
    {R_TIN,1},{R_QUARTZ,1},{R_GARNET,1},{R_FLUORITE,1},{R_MALACHITE,1},{R_TURQUOISE,1},{R_TOPAZ,1},{R_ONYX,1},{R_MOONSTONE,1},{R_COBALT,1},{R_PLATINUM,1},{R_TANZANITE,1},
    {R_STONE,.3f},{R_STONE,.3f},{R_STONE,.3f},{R_STONE,.3f},{R_STONE,.3f},{R_STONE,.3f},{R_STONE,.3f},{R_STONE,.3f},{R_STONE,.3f},{R_STONE,.3f},{R_STONE,.3f},{R_STONE,.3f},{R_STONE,.3f},{R_STONE,.3f} };

// ---------------- survival: building ----------------
enum Block { BL_WOOD, BL_STONE, BL_BRICK, BL_GLASS, BL_METAL, BL_PLANKF, BL_TILEF, BL_LAMP, BL_FIRE, BL_FORGE, BL_COUNT };
struct Cost { int res, n; };
struct BlockInfo { const char* name; const char* desc; Cost cost[3]; bool floor; };
const BlockInfo BLOCKS[BL_COUNT] = {
    {"wood wall","burns, be careful",{{R_WOOD,16}},false}, {"stone wall","does not burn",{{R_STONE,20}},false}, {"brick wall","does not burn, looks nice",{{R_STONE,18},{R_COAL,4}},false}, {"glass","lets the light in",{{R_GLASS,12}},false}, {"iron wall","very strong",{{R_IRON,16}},false},
    {"wood floor","",{{R_WOOD,8}},true}, {"stone floor","",{{R_STONE,8}},true}, {"lamp","bright light, keeps monsters away",{{R_GLASS,10},{R_COAL,15},{R_COPPER,10}},false},
    {"campfire","heals you, you come back here, travel between campfires on the map",{{R_WOOD,200},{R_STONE,100}},false}, {"forge","needed for the big weapons",{{R_STONE,500},{R_COAL,200},{R_COPPER,200}},false} };
const int TS = 8; // blocks are 8 x 8 pixels
// one pixel of a block. floors give a floor number instead of a material
uint8_t tileCell(int b, int x, int y){
    int e = std::min({x, y, 7-x, 7-y}); float dx = x-3.5f, dy = y-3.5f, r = sqrtf(dx*dx+dy*dy);
    switch (b){
        case BL_WOOD: return M_PLANK; case BL_STONE: return M_STONE; case BL_BRICK: return M_BRICK; case BL_GLASS: return M_GLASS; case BL_METAL: return M_IRON; case BL_PLANKF: return FL_PLANK; case BL_TILEF: return FL_TILE;
        case BL_LAMP: return e >= 3 ? M_LAMP : (e == 2 ? M_HEARTH : M_EMPTY);
        case BL_FIRE: return r > 4.3f ? M_EMPTY : (r > 3.0f ? M_HEARTH : (r < 1.5f ? M_CAMP : M_LOG));
        case BL_FORGE: return e == 0 ? M_HEARTH : (e >= 2 && y >= 3 ? M_FORGE : M_KILN);
    }
    return M_EMPTY;
}

// ---------------- weapons ----------------
// the second row of numbers is how the fire itself behaves:
//   rate = flame puffs per second, life = seconds a puff lives, r0/r1 = puff size at the start/end
//   power = damage per second of the whole flame, turb = how wild it moves, push = force on floating chunks
//   recoil = how hard it pushes the player back, shake = screen shake, pal = fire colors (0 orange, 1 blue, 2 pink)
//   shot = seconds between two shots (0 = a steady flame). kind = how it works, "special weapons" in part 2
//   id = the number in the save files: never change it, a new weapon gets a new one. shine = how bright one puff is
// all weapons are in ONE list, from the worst to the best. you can put a new one anywhere: only WEAPONS, the names below, WEAPON_COST and drawGunAt have to fit
float fallR(int w); enum Kind : uint8_t { K_FLAME, K_SHOTGUN, K_SWORD, K_NAPALM, K_TORNADO, K_BIRD, K_BOLT, K_DISC, K_WAVE, K_ORBIT, K_BEAM, K_DRAGON, K_METEOR, K_HOLE, K_SUN, K_WHIP, K_YOYO, K_DRILL, K_BALL, K_TURRET, K_ZAP };
struct Weapon { const char* name; int tier; float range, spread, heat; Color flame;
    float rate, life, r0, r1, power, turb, push, recoil, shake; int pal; float muzzle, shot; uint8_t kind; int id; float good, shine; const char* tag; }; // good = how much it burns when you use it well (for the fever), tag = short name
enum { WP_LIGHTER, WP_SPARKLER, WP_TORCH, WP_CANDLE, WP_SPRAY, WP_WHIP, WP_BOTTLE, WP_CLASSIC, WP_YOYO, WP_DRILL, WP_BOW, WP_BALL, WP_SAKURA, WP_SHOTGUN, WP_BEES, WP_DISC, WP_SPRINKLER, 
    WP_INDUSTRIAL, WP_FLUOR, WP_SWORD, WP_COIL, WP_FIREWORK, WP_NAPALM, WP_GARNET, WP_HAMMER, WP_TOPAZ, WP_MINIGUN, WP_DISCO, WP_ORBS, WP_MOONBALL, WP_PLASMA, WP_PLATDRILL, WP_TORNADO, 
    WP_SILKWHIP, WP_PHOENIX, WP_BEAM, WP_ONYXDISC, WP_DRAGON, WP_THUNDER, WP_FROST, WP_METEOR, WP_INFERNO, WP_PHANTOM, WP_MAGMA, WP_REACTOR, WP_STORM, WP_SCALE, WP_RAINBOW, WP_FLOCK, 
    WP_HOLE, WP_NOVA, WP_SUN, WP_MARS, WP_RINGS, WP_NEPTUNE, WP_BANG, WP_MOD1, WP_MOD2, WP_MOD3, WP_MOD4, WP_MOD5, WP_MOD6, WP_MOD7, WP_MOD8, NW };
Weapon WEAPONS[] = {
    {"lighter",                0,  45, 0.10f,  10.f, {255,170,60,255},
        90,  0.42f, 0.9f, 5.0f,   320,  60, 0.05f, 0.0f, 0.00f, 0, 8.5f, 0,      K_FLAME, 0, 50, 1, "lighter"},
    {"sparkler",0,38,0.60f,12.f,{255,236,150,255},
        110,0.30f,0.7f,3.6f,460,60,0.05f,0.0f,0.00f,7,9.5f,0,K_FLAME,35,55,1,"sparkler"},
    {"torch",                  0,  40, 0.42f,  14.f, {255,160,60,255},
        130, 0.40f, 1.4f, 7.0f,   620,  70, 0.10f, 0.0f, 0.00f, 0, 11.f, 0,      K_FLAME, 10, 60, 1, "torch"},
    {"birthday candle",0,120,0.10f,13.f,{255,190,120,255},
        12,0.22f,1.0f,3.4f,430,40,0.10f,0.0f,0.00f,0,12.f,0.16f,K_BOLT,36,70,1,"candle"},
    {"spray can",              0,  72, 0.13f,  12.f, {255,190,90,255},
        170, 0.52f, 1.1f, 8.0f,  1100,  80, 0.20f, 0.6f, 0.05f, 0, 11.f, 0,      K_FLAME, 11, 80, 1, "spray"},
    {"fire whip",0,58,0.00f,15.f,{255,140,60,255},
        120,0.22f,1.4f,3.2f,1500,40,0.50f,0.0f,0.00f,0,8.f,0.34f,K_WHIP,37,85,1,"whip"},
    {"bottle rocket",0,170,0.06f,18.f,{255,120,90,255},
        20,0.40f,1.6f,6.0f,2100,60,0.60f,0.0f,0.00f,0,12.f,0.60f,K_BOLT,38,90,1,"bottle"},
    {"classic flamethrower",   1,  95, 0.16f,  25.f, {255,130,40,255},
        210, 0.62f, 1.8f, 12.f,  3000,  85, 0.45f, 2.5f, 0.15f, 0, 13.5f, 0,     K_FLAME, 1, 110, 1, "classic"},
    {"fire yo-yo",1,120,0.00f,27.f,{255,110,80,255},
        150,0.26f,1.4f,4.0f,2900,40,0.50f,0.0f,0.00f,0,8.f,0,K_YOYO,39,110,1,"yo-yo"},
    {"hot drill",1,24,0.00f,28.f,{255,150,70,255},
        110,0.18f,1.2f,3.0f,4200,30,0.80f,0.0f,0.05f,0,14.f,0,K_DRILL,40,115,1,"drill"},
    {"ember bow",              1, 230, 0.02f,  28.f, {255,150,50,255},
        24,  0.40f, 1.6f, 6.0f,  4300,  70, 0.60f, 0.0f, 0.00f, 0, 12.f, 0.42f,  K_BOLT, 12, 110, 1, "bow"},
    {"lava ball",1,320,0.05f,30.f,{255,100,30,255},
        90,0.30f,2.2f,5.0f,13000,50,0.80f,0.0f,0.00f,0,12.f,0.70f,K_BALL,41,125,1,"lava ball"},
    {"sakura blower",          1, 104, 0.36f,  32.f, {255,150,196,255},
        230, 0.80f, 1.9f, 13.f,  4600, 120, 0.55f, 2.5f, 0.12f, 4, 14.f, 0,      K_FLAME, 13, 140, 0.5f, "sakura"},
    {"dragon shotgun",         1, 105, 0.62f,  30.f, {255,110,30,255},
        190, 0.50f, 2.2f, 12.f,  8600,  90, 1.30f, 0.0f, 0.00f, 0, 14.0f, 0.55f, K_SHOTGUN, 5, 150, 0.8f, "shotgun"},
    {"fire bees",1,240,0.80f,33.f,{255,206,60,255},
        50,0.26f,1.2f,4.0f,7400,50,0.50f,0.0f,0.00f,7,12.f,0.50f,K_BIRD,42,155,1,"bees"},
    {"fire boomerang",         1, 130, 0.00f,  36.f, {255,140,40,255},
        120, 0.30f, 1.6f, 4.6f,  3500,  40, 0.70f, 0.0f, 0.00f, 0, 10.f, 0.62f,  K_DISC, 14, 170, 1, "boomerang"},
    {"fire sprinkler",1,140,0.10f,40.f,{255,170,80,255},
        190,0.46f,1.6f,8.0f,24000,60,0.50f,0.0f,0.00f,0,13.f,1.30f,K_TURRET,43,190,1,"sprinkler"},
    {"industrial flamethrower",2, 120, 0.24f,  60.f, {255,100,30,255},
        280, 0.72f, 2.6f, 17.f, 14500, 110, 0.60f, 6.0f, 0.24f, 0, 14.5f, 0,     K_FLAME, 2, 380, 0.8f, "industrial"},
    {"fluorite flamethrower",2,126,0.20f,61.f,{170,140,255,255},
        280,0.74f,2.4f,16.f,15800,120,0.60f,5.0f,0.22f,5,14.5f,0,K_FLAME,44,385,0.7f,"fluorite"},
    {"flame sword",            2,  46, 0.00f,  62.f, {255,190,70,255},
        260, 0.24f, 1.5f, 3.4f, 17500,  40, 0.70f, 0.0f, 0.04f, 0, 8.0f, 0,      K_SWORD, 6, 400, 1, "sword"},
    {"spark coil",2,96,0.30f,63.f,{150,200,255,255},
        40,0.20f,1.2f,3.4f,20000,40,0.30f,0.0f,0.03f,1,13.f,0.07f,K_ZAP,45,405,1,"coil"},
    {"firework launcher",      2, 190, 0.05f,  64.f, {255,120,200,255},
        40,  0.45f, 2.0f, 9.0f, 26000,  80, 0.90f, 0.0f, 0.00f, 0, 14.f, 0.52f,  K_BOLT, 15, 400, 1, "firework"},
    {"napalm launcher",        2, 130, 0.12f,  66.f, {255,84,30,255},
        26,  0.45f, 1.6f, 4.6f, 24000,  60, 0.20f, 0.0f, 0.00f, 0, 14.5f, 0.28f, K_NAPALM, 7, 420, 1, "napalm"},
    {"garnet shotgun",2,120,0.55f,68.f,{255,70,90,255},
        240,0.50f,2.4f,13.f,38000,95,1.50f,0.0f,0.00f,2,14.f,0.50f,K_SHOTGUN,46,430,0.7f,"garnet"},
    {"magma hammer",           2,  84, 1.05f,  70.f, {255,96,30,255},
        60,  0.42f, 2.6f, 8.0f, 19000,  70, 1.60f, 0.0f, 0.00f, 0, 9.0f, 0.80f,  K_WAVE, 16, 440, 1, "hammer"},
    {"topaz laser",2,190,0.00f,72.f,{255,196,90,255},
        90,0.18f,1.1f,3.2f,24000,30,0.25f,0.5f,0.04f,7,13.f,0,K_BEAM,47,445,1,"topaz"},
    {"ember minigun",          2, 170, 0.11f,  76.f, {255,170,60,255},
        9,   0.26f, 1.4f, 4.4f, 33000,  60, 0.35f, 0.9f, 0.10f, 0, 15.f, 0.055f, K_BOLT, 17, 460, 1, "minigun"},
    {"disco ball",2,170,0.10f,78.f,{255,130,240,255},
        330,0.55f,1.7f,9.0f,120000,70,0.50f,0.0f,0.00f,8,13.f,1.40f,K_TURRET,48,470,1,"disco"},
    {"jade fire orbs",         3,  78, 0.00f, 110.f, {110,240,150,255},
        230, 0.26f, 1.8f, 4.6f, 33000,  40, 0.50f, 0.0f, 0.03f, 3, 10.f, 0,      K_ORBIT, 18, 480, 1, "jade orbs"},
    {"moon ball",3,400,0.05f,115.f,{190,220,255,255},
        140,0.34f,2.6f,6.5f,190000,50,1.00f,0.0f,0.00f,6,13.f,0.60f,K_BALL,49,500,1,"moon ball"},
    {"plasma torch",           3, 150, 0.05f, 140.f, {120,200,255,255},
        300, 0.42f, 1.7f, 7.5f, 42000,  45, 0.45f, 4.0f, 0.18f, 1, 15.0f, 0,     K_FLAME, 3, 620, 0.72f, "plasma"},
    {"platinum drill",3,30,0.00f,142.f,{230,240,255,255},
        200,0.20f,1.6f,4.0f,52000,30,1.00f,0.0f,0.08f,1,15.f,0,K_DRILL,50,630,1,"plat drill"},
    {"tornado gun",            3, 200, 0.00f, 145.f, {110,190,255,255},
        460, 0.34f, 1.8f, 5.5f, 40000,  50, 0.30f, 0.0f, 0.00f, 1, 15.0f, 1.4f,  K_TORNADO, 8, 640, 1, "tornado"},
    {"spider whip",3,92,0.00f,147.f,{220,200,255,255},
        220,0.24f,1.8f,4.0f,14000,40,0.90f,0.0f,0.00f,5,9.f,0.26f,K_WHIP,51,645,1,"spider whip"},
    {"phoenix launcher",       3, 260, 0.50f, 150.f, {255,170,50,255},
        60,  0.40f, 1.8f, 7.0f, 76000,  70, 0.80f, 0.0f, 0.00f, 0, 15.0f, 0.36f, K_BIRD, 9, 640, 1, "phoenix"},
    {"sun lens",               3, 260, 0.00f, 155.f, {255,226,120,255},
        120, 0.18f, 1.2f, 3.6f, 48000,  30, 0.30f, 1.0f, 0.06f, 7, 13.f, 0,      K_BEAM, 19, 660, 1, "sun lens"},
    {"onyx boomerang",3,210,0.00f,158.f,{190,130,255,255},
        240,0.32f,2.0f,5.6f,26000,40,0.90f,0.0f,0.00f,5,11.f,0.50f,K_DISC,52,680,1,"onyx disc"},
    {"jade dragon",            3, 300, 0.10f, 165.f, {80,235,130,255},
        150, 0.42f, 2.6f, 7.5f, 66000,  70, 0.70f, 0.0f, 0.00f, 3, 15.f, 1.1f,   K_DRAGON, 20, 700, 1, "dragon"},
    {"thunder coil",3,150,0.34f,168.f,{120,170,255,255},
        90,0.22f,1.6f,4.4f,64000,40,0.40f,0.0f,0.06f,1,14.f,0.05f,K_ZAP,53,720,1,"thunder"},
    {"frostfire thrower",      3, 172, 0.20f, 175.f, {130,240,240,255},
        320, 0.74f, 2.6f, 17.f, 56000, 120, 0.80f, 8.0f, 0.24f, 6, 15.f, 0,      K_FLAME, 21, 760, 0.55f, "frostfire"},
    {"meteor staff",           3, 300, 0.10f, 185.f, {200,130,255,255},
        90,  0.50f, 2.6f, 10.f, 150000,  80, 1.20f, 0.0f, 0.00f, 5, 14.f, 0.85f,  K_METEOR, 22, 800, 1, "meteor"},
    {"inferno cannon",         4, 190, 0.28f, 300.f, {255,60,200,255},
        340, 0.80f, 3.4f, 23.f, 76000, 150, 0.95f, 14.f, 0.36f, 2, 15.5f, 0,     K_FLAME, 4, 1400, 0.5f, "inferno"},
    {"phantom flamethrower",4,200,0.24f,305.f,{190,120,255,255},
        340,0.86f,3.4f,22.f,88000,190,0.90f,12.f,0.30f,5,15.5f,0,K_FLAME,54,1420,0.5f,"phantom"},
    {"magma cannon",           4, 190, 0.10f, 310.f, {255,90,20,255},
        60,  0.55f, 2.6f, 9.0f, 150000, 70, 0.40f, 0.0f, 0.00f, 0, 16.f, 0.14f,  K_NAPALM, 23, 1450, 1, "magma"},
    {"atomic flamethrower",    4, 200, 0.24f, 320.f, {170,255,70,255},
        350, 0.84f, 3.4f, 23.f, 104000,160, 0.95f, 14.f, 0.36f, 3, 16.f, 0,      K_FLAME, 24, 1500, 0.5f, "atomic"},
    {"storm bringer",          4, 330, 0.00f, 330.f, {190,130,255,255},
        640, 0.36f, 2.2f, 7.0f, 175000, 60, 0.30f, 0.0f, 0.00f, 5, 16.f, 1.5f,   K_TORNADO, 25, 1600, 1, "storm"},
    {"dragon breath cannon",4,300,0.16f,335.f,{255,110,50,255},
        200,0.50f,3.2f,10.f,165000,80,0.80f,0.0f,0.00f,0,16.f,0.80f,K_DRAGON,55,1650,1,"dragon cannon"},
    {"rainbow flamethrower",   4, 215, 0.26f, 340.f, {255,120,220,255},
        360, 0.88f, 3.6f, 24.f, 138000,170, 1.00f, 14.f, 0.36f, 8, 16.f, 0,      K_FLAME, 26, 1700, 0.5f, "rainbow"},
    {"phoenix flock",          4, 280, 0.90f, 350.f, {255,214,90,255},
        70,  0.44f, 2.0f, 8.0f, 230000, 70, 0.90f, 0.0f, 0.00f, 7, 16.f, 0.42f,  K_BIRD, 27, 1800, 1, "flock"},
    {"black hole gun",         4, 260, 0.00f, 360.f, {150,90,255,255},
        420, 0.40f, 1.8f, 5.0f, 300000, 40, 0.30f, 0.0f, 0.00f, 5, 16.f, 2.2f,   K_HOLE, 28, 1900, 1, "black hole"},
    {"supernova staff",        4, 400, 0.10f, 380.f, {255,240,190,255},
        160, 0.60f, 3.4f, 14.f, 420000, 90, 1.60f, 0.0f, 0.00f, 7, 15.f, 0.72f,   K_METEOR, 29, 2000, 1, "supernova"},
    {"the sun",                4, 400, 0.00f, 420.f, {255,216,80,255},
        420, 0.50f, 3.4f, 11.f, 520000, 60, 0.60f, 0.0f, 0.10f, 7, 13.f, 0,      K_SUN, 30, 2200, 1, "the sun"},
    // made of things from other planets
    {"red planet",             4, 420, 0.10f, 430.f, {255,110,60,255},
        170, 0.60f, 3.4f, 14.f, 1150000, 90, 1.60f, 0.0f, 0.00f, 0, 15.f, 0.48f,   K_METEOR, 31, 2300, 1, "red planet"},
    {"saturn rings",           4, 110, 0.00f, 440.f, {255,226,150,255},
        220, 0.30f, 2.6f, 7.0f, 640000, 40, 0.60f, 0.0f, 0.04f, 7, 11.f, 0,      K_ORBIT, 32, 2400, 1, "saturn"},
    {"neptune lens",           4, 340, 0.00f, 450.f, {90,160,255,255},
        200, 0.20f, 1.8f, 5.0f, 700000, 30, 0.40f, 1.0f, 0.08f, 1, 14.f, 0,      K_BEAM, 33, 2500, 1, "neptune"},
    {"big bang",               4, 420, 0.00f, 480.f, {255,250,220,255},
        460, 0.55f, 3.8f, 12.f, 1300000, 60, 0.70f, 0.0f, 0.12f, 8, 13.f, 0,      K_SUN, 34, 2700, 1, "big bang"},
    // empty places for the weapons of mods (part 9). without a name = not there
    {"",0,45,0.10f,10.f,{255,170,60,255}, 90,0.42f,0.9f,5.0f,320,60,0.05f,0.0f,0.00f,0,8.5f,0,K_FLAME,56,50,1,""},
    {"",0,45,0.10f,10.f,{255,170,60,255}, 90,0.42f,0.9f,5.0f,320,60,0.05f,0.0f,0.00f,0,8.5f,0,K_FLAME,57,50,1,""},
    {"",0,45,0.10f,10.f,{255,170,60,255}, 90,0.42f,0.9f,5.0f,320,60,0.05f,0.0f,0.00f,0,8.5f,0,K_FLAME,58,50,1,""},
    {"",0,45,0.10f,10.f,{255,170,60,255}, 90,0.42f,0.9f,5.0f,320,60,0.05f,0.0f,0.00f,0,8.5f,0,K_FLAME,59,50,1,""},
    {"",0,45,0.10f,10.f,{255,170,60,255}, 90,0.42f,0.9f,5.0f,320,60,0.05f,0.0f,0.00f,0,8.5f,0,K_FLAME,60,50,1,""},
    {"",0,45,0.10f,10.f,{255,170,60,255}, 90,0.42f,0.9f,5.0f,320,60,0.05f,0.0f,0.00f,0,8.5f,0,K_FLAME,61,50,1,""},
    {"",0,45,0.10f,10.f,{255,170,60,255}, 90,0.42f,0.9f,5.0f,320,60,0.05f,0.0f,0.00f,0,8.5f,0,K_FLAME,62,50,1,""},
    {"",0,45,0.10f,10.f,{255,170,60,255}, 90,0.42f,0.9f,5.0f,320,60,0.05f,0.0f,0.00f,0,8.5f,0,K_FLAME,63,50,1,""},
};
static_assert(sizeof WEAPONS/sizeof *WEAPONS == NW, "every weapon needs a line and a name");
float fallR(int w){ return w == WP_MARS ? 62.f : (w == WP_NOVA ? 52.f : 30.f); } // how big the hole is when something falls out of the sky
const float TIER_POWER[5] = {320, 3000, 14500, 37000, 76000}; const int TIER_WEAPON[5] = {WP_LIGHTER, WP_CLASSIC, WP_INDUSTRIAL, WP_PLASMA, WP_INFERNO}; // the big steps: the first good weapon of every level
inline bool isWep(int k){ return k >= 0 && k < NW && WEAPONS[k].name[0]; } int allWeps(){ int n = 0; for (int k = 0; k < NW; k++) n += isWep(k); return n; } // the places for mods can be empty
int byId(int id){ for (int k = 0; k < NW; k++) if (WEAPONS[k].id == id) return k; return 0; } // from the number in a save file to the place in the list
const char* GAME_VERSION = "1.6"; // the launcher and the main menu show it
struct Rules { float speed = 1, health = 1, loot = 1, reach = 1, light = 1, swim = 1, monsters = 1, heat = 1, draw = 0; } RULE; // mods can change these (mods.h)
const int NU = 3; // G.upg: 0 fuel tank, 1 coolant, 2 not used anymore (but old limitless files have it)

// ---------------- world ----------------
const int W = 1024, H = 1024;
enum Mode { MODE_SURVIVAL, MODE_OLD, MODE_LIMITLESS }; // number 1 was the old sandbox mode with coins. the numbers are in the save files, so they stay the same
const char* MODE_NAME[] = {"survival", "", "sandbox: limitless"};
const char* MODE_PREFIX[] = {"survival_", "sandbox_", "limitless_"};

// a grid of pixels. the world is one big grid, every floating chunk is a small one
struct Grid {
    int w = 0, h = 0;
    std::vector<uint8_t> mat, hp, burn, temp, tone; // burn = fire ticks left, temp = 0 cold .. 255 white hot, tone = random shade
    std::vector<Color> skin;                        // only monsters: every pixel has its own color
    std::vector<Color> pix;                         // what the gpu sees. alpha: 0 = empty, 1..255 = solid, and how hot it is
    std::vector<int> burning, hot;                  // only these pixels need updates
    Texture2D tex{};
    int x0 = 1<<30, y0 = 1<<30, x1 = -1, y1 = -1;   // changed area that still has to go to the gpu
};
// the brain of a monster (survival). kind 0 = no monster, just a loose piece
struct Mob { uint8_t kind = 0, lvl = 0, spawn = 0; int part = 0, full = 0, step = 0; float t = 0, cd = 0, flash = 0, hop = 0, ang = 0; Vector2 safe{0,0}; uint16_t net = 0; int netLeft = 0; double netT = -100; }; // net: its number for friends in the lobby
// a piece that broke off and floats around freely
struct Chunk : Grid {
    Vector2 pos{0,0}, vel{0,0}, com{0,0};  // com = center of mass inside the grid, pos = where that point is in the world
    float ang = 0, av = 0, c = 1, s = 0;   // rotation, spin speed, cos and sin of the rotation
    float mass = 1, inertia = 1, rad = 1;
    std::vector<Vector2> edge;             // border pixels, used for collisions
    bool changed = false;
    float age = 0;
    Mob mob;
};

struct Game {
    Mode mode = MODE_LIMITLESS;
    bool free = false; // limitless on the whole earth: it runs like survival (mode = MODE_SURVIVAL), but everything is free and nothing can hurt you
    std::string savePath, worldName;
    Grid map;
    std::vector<Chunk> chunks;
    int level = 1;
    bool owned[NW] = {};
    int equipped = WP_CLASSIC;
    int slot[10] = {0,-1,-1,-1,-1,-1,-1,-1,-1,-1}; // which weapon is on the keys 1..9 and 0
    int upg[NU] = {};
    long long totalSolid = 0, destroyed = 0;
    Vector2 pos{W/2.f, H/2.f}, vel{0,0};
    float heat = 0; bool overheated = false;
    float autosave = 0;
    // limitless
    int tool = 0; // 0 flame, 1 draw, 2 erase
    int brushMat = M_WOOD; int brush = 6;
} G;
bool limitless(){ return G.mode == MODE_LIMITLESS || G.free; } // MODE_LIMITLESS alone = an old limitless world: a box of 1024 x 1024 pixels
int slotOf(int w){ for (int k = 0; k < 10; k++) if (G.slot[k] == w) return k; return -1; } // which number key has this weapon, or -1
void newSlot(int w){ // a new weapon gets a key. all full: it takes the place of the worst one
    if (slotOf(w) >= 0) return; bool sorted = true; int worst = 0, full = 0; for (int k = 0; k < 10; k++){ if (G.slot[k] < 0) continue; full++; if (k && G.slot[k-1] > G.slot[k]) sorted = false; if (G.slot[k] < G.slot[worst]) worst = k; } int at = worst; if (full < 10) for (at = 0; G.slot[at] >= 0;) at++; G.slot[at] = w;
    if (sorted) std::sort(G.slot, G.slot + 10, [](int a, int b){ return (a < 0 ? 999 : a) < (b < 0 ? 999 : b); }); // worst to best, like in the list
}
void bestSlots(){ static const int LIM[10] = {WP_CLASSIC, WP_SAKURA, WP_SHOTGUN, WP_INDUSTRIAL, WP_PLASMA, WP_DRAGON, WP_INFERNO, WP_RAINBOW, WP_SUN, WP_BANG}; for (int k = 0; k < 10; k++) G.slot[k] = limitless() ? LIM[k] : -1; if (!limitless()) for (int k = 0; k < NW; k++) if (G.owned[k] && isWep(k)) newSlot(k); }
std::vector<int> cuts;  // pixels destroyed since the last check for loose pieces
std::vector<int> gems;  // pixels that twinkle

// ---------------- doors to the sound (section 5) and survival (section 6), so the physics can call them ----------------
enum Sfx : uint8_t { SX_TICK, SX_NO, SX_PICK, SX_VEIN, SX_COOL, SX_FEVER, SX_CHEST, SX_CRATE, SX_CRACK, SX_CLINK, SX_SOFT, SX_METAL, SX_ROCK, SX_BOOM, SX_FALL, SX_HURT, SX_DIE, SX_GOAL, SX_POP, SX_THUD, SX_SLIME, SX_WHOOSH, SX_DASH, SX_ANVIL, SX_WIN, SX_ROAR, SX_FOUND, SX_OVER, SX_EAT, SX_COUNT };
void sfx(int id, float vol = 1, float step = 0);                                       // play a sound
void survivalPixel(Grid& g, Chunk* b, int i, int m, Vector2 p, Vector2 push);          // a pixel was destroyed
void gainRes(int r, int n, Vector2 at);                                                // something arrived in your bag
void markPiece(int i);                                                                 // this place changed and has to be saved
struct Special { uint8_t wep; Vector2 p, v; float age, life, energy; bool stuck; Vector2 home{0,0}; std::vector<Vector2> tail; }; std::vector<Special> specials; // flying napalm, tornados and fire birds
void scorchGround(Vector2 p, float r, int power);                                      // set grass on fire
int mobDamage(Chunk& b, int dmg, int wep);
bool saveSurvival(); bool loadSurvival(const std::string& path); void newSurvival();
void survivalMenus(float dt); bool survivalUI(Vector2 mouse); bool survivalKeys(Vector2& in, bool press); void survivalUpdate(float dt); void settle();
void drawSurvival(); void survivalScreen(float dt); void uploadGround();
float wildT = 99; float wild(Vector2 p);                                               // how easily the fire jumps to the next plant
float feverT = 0, dashT = 0, slowT = 0; Vector2 dashDir{0,0}; int altarHit = -1; int mapKind = 0; bool craftOpen = false, mapOpen = false, buildOn = false, coolFire = false; bool inBoat = false, drowned = false, byWater = false, cleanWin = false; int fightHits = 0; long long painted = 0; float playerSpeed = 1; // shared with survival. coolFire = the reward for the last boss: no overheating

// claimed areas (the claim wand): nothing can burn there. one byte for every 8 x 8 pixels of the window. 1 = mine, 2 = from somebody else
uint8_t safeGrid[(W/8)*(H/8)] = {}; bool anySafe = false; int safeHit = -1;
static inline int safeOf(int i){ return anySafe ? safeGrid[(i/W/8)*(W/8) + (i%W)/8] : 0; }
static inline bool solidW(int x, int y){ return (unsigned)x < (unsigned)W && (unsigned)y < (unsigned)H && G.map.mat[y*W+x]; }

void touch(Grid& g, int x, int y){ g.x0 = std::min(g.x0, x); g.y0 = std::min(g.y0, y); g.x1 = std::max(g.x1, x); g.y1 = std::max(g.y1, y); }
// work out the color of one pixel again. damaged pixels look burned
void paintCell(Grid& g, int i){
    int m = g.mat[i];
    if (!m) g.pix[i] = {0,0,0,0};
    else {
        Color c = g.skin.empty() ? MATS[m].col : g.skin[i]; int v = g.tone[i] - 15;
        float k = 0.42f + 0.58f*std::min(1.f, g.hp[i]/(float)MATS[m].hp);
        if (g.burn[i]) k *= 0.45f;
        auto cl = [&](int x){ return (unsigned char)std::clamp((int)((x+v)*k), 0, 255); };
        g.pix[i] = { cl(c.r), cl(c.g), cl(c.b), (unsigned char)(1 + g.temp[i]*254/255) };
    }
    touch(g, i % g.w, i / g.w);
}
uint8_t toneFor(int m, uint32_t i){
    int v = hash32(i) % 30;
    if ((m == M_SHINY || m == M_CRYSTAL || m == M_GOLD || m == M_TITAN || m == M_OBSIDIAN) && hash32(i*7) % 9 == 0) v += 50;
    return (uint8_t)v;
}
void clearCell(Grid& g, int i){ g.mat[i] = M_EMPTY; g.hp[i] = g.burn[i] = g.temp[i] = 0; g.pix[i] = {0,0,0,0}; touch(g, i % g.w, i / g.w); }
bool isGem(int m, int i){ return m == M_SHINY || (isJewel(m) && hash32(i) % (m == M_DIAMOND || m == M_OPAL ? 4 : 8) == 0) || (m == M_CRYSTAL && hash32(i) % 6 == 0) || (m == M_ORE && hash32(i) % 24 == 0) || ((m == M_GOLD || m == M_TITAN || m == M_CHEST) && hash32(i) % 7 == 0) || ((m == M_COPPER || m == M_IRON || m == M_OBSIDIAN) && hash32(i) % 26 == 0); }
void setCell(int i, int m){
    bool wasSolid = G.map.mat[i] != M_EMPTY;
    G.map.mat[i] = m; G.map.hp[i] = MATS[m].hp; G.map.burn[i] = 0; G.map.temp[i] = 0; G.map.tone[i] = toneFor(m, i);
    paintCell(G.map, i);
    if (isGem(m, i)) gems.push_back(i);
    if (G.mode == MODE_LIMITLESS && !wasSolid && m) G.totalSolid++;
    if (G.mode == MODE_SURVIVAL) markPiece(i);
}
void freeChunks(){ for (auto& b : G.chunks) if (b.tex.id) UnloadTexture(b.tex); G.chunks.clear(); }

// value noise for blobs
float vnoise(float x, float y, uint32_t seed){
    int xi = (int)floorf(x), yi = (int)floorf(y); float fx = x-xi, fy = y-yi;
    auto r=[&](int a,int b){ return (hash32(a*73856093u ^ b*19349663u ^ seed) & 0xffff) / 65535.f; };
    float a=r(xi,yi), b=r(xi+1,yi), c=r(xi,yi+1), d=r(xi+1,yi+1);
    fx = fx*fx*(3-2*fx); fy = fy*fy*(3-2*fy);
    return a+(b-a)*fx + (c-a)*fy + (a-b-c+d)*fx*fy;
}
void blob(float cx, float cy, float rad, uint32_t seed, bool forest, int lvl){
    int r = (int)(rad*1.4f);
    for (int y = (int)cy-r; y <= cy+r; y++) for (int x = (int)cx-r; x <= cx+r; x++){
        if (x<0||y<0||x>=W||y>=H) continue;
        float dx=x-cx, dy=y-cy, d=sqrtf(dx*dx+dy*dy), ang=atan2f(dy,dx);
        float edge = rad*(0.75f + 0.45f*vnoise(cosf(ang)*3+5, sinf(ang)*3+5, seed));
        if (d > edge) continue;
        int i = y*W+x; float depth = 1 - d/edge;
        int m;
        if (forest){
            float n = vnoise(x*0.08f, y*0.08f, seed+9);
            m = n > 0.62f ? M_WOOD : (n > 0.45f ? M_LEAF : M_GRASS);
            if (depth < 0.08f) m = M_SAND;
        } else {
            m = M_ROCK;
            if (lvl >= 2 && depth > 0.45f) m = M_STONE;
            if (lvl >= 4 && depth > 0.75f) m = M_METAL;
            float n = vnoise(x*0.12f, y*0.12f, seed+3);
            if (n > 0.80f) m = M_ORE;
            if ((hash32(i ^ seed) % 900) == 0) m = M_SHINY;
            if (lvl >= 3 && n < 0.06f) m = M_CRYSTAL;
        }
        G.map.mat[i] = m;
    }
}
void generate(){
    G.map.mat.assign(W*H, M_EMPTY); freeChunks();
    uint32_t seed = (uint32_t)GetRandomValue(1, 1<<30);
    blob(W*0.35f, H*0.5f, 120, seed, true, 1);
    blob(W*0.70f, H*0.45f, 100, seed+1, false, 3);
    // rock is solid now, so the player always starts in a free bubble
    int R = 12;
    for (int y = -R-8; y <= R+8; y++) for (int x = -R-8; x <= R+8; x++){
        int px = (int)G.pos.x + x, py = (int)G.pos.y + y; if (px<0||py<0||px>=W||py>=H) continue;
        float d = sqrtf((float)(x*x+y*y)), a = atan2f((float)y, (float)x);
        if (d < R*(0.85f + 0.3f*vnoise(cosf(a)*2+9, sinf(a)*2+9, seed+77))) G.map.mat[py*W+px] = M_EMPTY;
    }
}
void rebuildDerived(){
    Grid& g = G.map; g.w = W; g.h = H;
    g.hp.assign(W*H, 0); g.burn.assign(W*H, 0); g.temp.assign(W*H, 0); g.tone.assign(W*H, 0); g.pix.assign(W*H, {0,0,0,0});
    g.burning.clear(); g.hot.clear(); cuts.clear(); gems.clear();
    long long solid = 0;
    for (int i = 0; i < W*H; i++){ int m = g.mat[i]; if (!m) continue;
        g.hp[i] = MATS[m].hp; g.tone[i] = toneFor(m, i); paintCell(g, i); solid++; if (isGem(m, i)) gems.push_back(i); }
    if (G.totalSolid == 0) G.totalSolid = solid;
    if (!g.tex.id){
        Image img = { g.pix.data(), W, H, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8 };
        g.tex = LoadTextureFromImage(img); SetTextureFilter(g.tex, TEXTURE_FILTER_POINT); SetTextureWrap(g.tex, TEXTURE_WRAP_CLAMP);
    } else UpdateTexture(g.tex, g.pix.data());
    g.x0 = g.y0 = 1<<30; g.x1 = g.y1 = -1;
}

// ---------------- saving ----------------
const uint32_t MAGIC = 0x50494E46; // PINF
static inline int chunkCell(const Chunk& b, Vector2 p);
// floating chunks are put back into the map before saving, so the save format stays the same
std::vector<uint8_t> mapWithChunks(){
    std::vector<uint8_t> m = G.map.mat;
    for (auto& b : G.chunks){
        int r = (int)b.rad + 2;
        for (int y = (int)b.pos.y - r; y <= b.pos.y + r; y++) for (int x = (int)b.pos.x - r; x <= b.pos.x + r; x++){
            if (x<0||y<0||x>=W||y>=H||m[y*W+x]) continue;
            int i = chunkCell(b, {x+0.5f, y+0.5f}); if (i >= 0) m[y*W+x] = b.mat[i];
        }
    }
    return m;
}
bool swapSave(){ // first everything goes into a new file, then the files are swapped: a crash can never destroy the old one
    std::string tmp = G.savePath + ".new"; std::error_code ec; fs::rename(tmp, G.savePath, ec); if (ec){ fs::remove(G.savePath, ec); fs::rename(tmp, G.savePath, ec); } return !ec;
}
bool saveGame(){
    if (G.mode == MODE_SURVIVAL) return saveSurvival();
    FILE* f = fopen((G.savePath + ".new").c_str(), "wb"); if (!f) return false;
    std::vector<uint8_t> map = mapWithChunks(); long long gone = G.destroyed;
    uint32_t ver = 1; int mode = G.mode;
    fwrite(&MAGIC,4,1,f); fwrite(&ver,4,1,f); fwrite(&mode,4,1,f);
    const char old[16] = {1}; fwrite(old,1,16,f); // here was the level, the coins and the gems of the old sandbox
    const char all[5] = {1,1,1,1,1}; fwrite(all,1,5,f); fwrite(&WEAPONS[G.equipped].id,4,1,f); // the number (id) of the weapon, not its place in the list
    fwrite(G.upg,4,NU,f);
    fwrite(&G.totalSolid,8,1,f); fwrite(&gone,8,1,f); fwrite(&G.pos,sizeof(Vector2),1,f);
    // run-length encoded map
    int i = 0;
    while (i < W*H){ uint8_t m = map[i]; uint32_t run = 1; while (i+run < (uint32_t)(W*H) && map[i+run]==m) run++; fwrite(&m,1,1,f); fwrite(&run,4,1,f); i += run; }
    bool ok = !ferror(f); ok = fclose(f) == 0 && ok; return ok && swapSave();
}
void resetEffects();
void unstick();
bool loadGame(const std::string& path){
    FILE* f = fopen(path.c_str(), "rb"); if (!f) return false;
    uint32_t magic, ver; int mode;
    if (fread(&magic,4,1,f)!=1 || magic != MAGIC){ fclose(f); return loadSurvival(path); } // survival worlds have their own kind of file
    fread(&ver,4,1,f); fread(&mode,4,1,f); if (mode != MODE_LIMITLESS){ fclose(f); return false; } G.mode = MODE_LIMITLESS; G.free = false; // an old box
    char old[16]; fread(old,1,16,f);
    char all[5]; fread(all,1,5,f); for (bool& o : G.owned) o = true; int id = 0; fread(&id,4,1,f); G.equipped = byId(id); bestSlots(); fread(G.upg,4,NU,f);
    fread(&G.totalSolid,8,1,f); fread(&G.destroyed,8,1,f); fread(&G.pos,sizeof(Vector2),1,f);
    freeChunks(); G.map.mat.assign(W*H, 0); int i = 0;
    while (i < W*H){ uint8_t m; uint32_t run; if (fread(&m,1,1,f)!=1 || fread(&run,4,1,f)!=1) break; if (m >= M_COUNT) m = 0; for (uint32_t k=0;k<run && i<W*H;k++) G.map.mat[i++] = m; }
    fclose(f);
    G.savePath = path; G.worldName = fs::path(path).stem().string().substr(strlen(MODE_PREFIX[G.mode]));
    rebuildDerived(); G.vel = {0,0}; G.heat = 0; G.overheated = false; G.tool = 0;
    unstick(); resetEffects();
    return true;
}
bool oldBox(const std::string& path){ uint32_t q = 0; FILE* f = fopen(path.c_str(), "rb"); if (!f) return false; bool ok = fread(&q, 4, 1, f) == 1 && q == MAGIC; fclose(f); return ok; } // a limitless world from before the whole earth
void newGame(Mode m, const std::string& name){
    freeChunks(); Texture2D old = G.map.tex; G = Game(); G.map.tex = old; G.mode = m; G.worldName = name;
    G.savePath = "saves/" + std::string(MODE_PREFIX[m]) + name + ".sav";
    G.free = m == MODE_LIMITLESS; G.mode = MODE_SURVIVAL; newSurvival(); saveGame();
}
// "world 2" comes before "world 10"
bool nameBefore(const std::string& a, const std::string& b){
    size_t i = 0, j = 0;
    while (i < a.size() && j < b.size()){
        if (isdigit((unsigned char)a[i]) && isdigit((unsigned char)b[j])){
            size_t i2 = i, j2 = j; while (i2 < a.size() && isdigit((unsigned char)a[i2])) i2++; while (j2 < b.size() && isdigit((unsigned char)b[j2])) j2++;
            unsigned long long x = strtoull(a.c_str()+i, 0, 10), y = strtoull(b.c_str()+j, 0, 10);
            if (x != y) return x < y; i = i2; j = j2;
        } else { if (a[i] != b[j]) return a[i] < b[j]; i++; j++; }
    }
    return a.size() - i < b.size() - j;
}
std::vector<std::string> listSaves(Mode m){
    std::vector<std::string> v; fs::create_directories("saves");
    for (auto& e : fs::directory_iterator("saves")){
        try { auto n = e.path().filename().string(); if (n.rfind(MODE_PREFIX[m],0)==0 && e.path().extension()==".sav") v.push_back(e.path().string()); } catch (...) {} // skips files with a name windows can't spell
    }
    std::sort(v.begin(), v.end(), nameBefore); return v;
}

// ================ 2. physics ================
struct Spring { float x = 0, v = 0; void step(float target, float stiff, float damp, float dt){ v += ((target-x)*stiff - v*damp)*dt; x += v*dt; } };
static const int DX8[8] = {1,-1,0,0,1,1,-1,-1}, DY8[8] = {0,0,1,-1,1,-1,1,-1}; // the first 4 are the direct neighbours
static const Vector2 DIR8[8] = { {1,0},{-1,0},{0,1},{0,-1},{.7071f,.7071f},{.7071f,-.7071f},{-.7071f,.7071f},{-.7071f,-.7071f} };

float gameTime = 0;
struct View { Vector2 p{W/2.f, H/2.f}; float zoom = 4, want = 4, shake = 0; Vector2 half{240,140}; } C; // the camera. half = half of the part of the world you can see
void jolt(float k){ C.shake = std::min(1.f, C.shake + k); }

// everything about the player that is only for looks
struct Ghost { Vector2 p; float age; };
struct PlayerAnim {
    Spring squash, tilt, kick, pop;
    float gun = 0, lastGun = 0; Vector2 lastNozzle{0,0};
    float blink = 3, blinkLen = 0.12f, firing = 0, bumpT = 0, pickup = 0, bob = 0, hurt = 0, happy = 0;
    bool fire = false, buried = false;
    std::vector<Ghost> trail; Vector2 lastGhost{0,0};
} A;

std::string fmt(double v);
// ---------------- bits: single pixels that fly around ----------------
enum BitKind : uint8_t { B_HOT, B_CHIP, B_SPARK, B_LOOT, B_DROP, B_ASH };
struct Bit { Vector2 p, v; float age, life, size, heat; Color c; uint8_t kind, pal; };
const size_t MAX_BITS = 9000;
std::vector<Bit> bits = []{ std::vector<Bit> v; v.reserve(MAX_BITS); return v; }(); // full size from the start: it must never move in memory
void addBit(BitKind kind, Vector2 p, Vector2 v, float life, float size, Color c = WHITE, float heat = 1, uint8_t pal = 0){
    if (bits.size() >= MAX_BITS) return;
    if (kind != B_LOOT && (fabsf(p.x-C.p.x) > C.half.x + 40 || fabsf(p.y-C.p.y) > C.half.y + 40)) return; // nobody would see it
    bits.push_back({p, v, 0, life, size, heat, c, kind, pal});
}

// ---------------- puffs: soft balls of burning gas, smoke and steam ----------------
enum PuffKind : uint8_t { P_FLAME, P_FIRE, P_SMOKE, P_STEAM }; // flame = from the weapon, fire = from burning pixels (only looks)
struct Puff { Vector2 p, v; float age, life, r0, r1, r, drag, power, power0, amp, seed; uint8_t kind, pal, wep; uint8_t friendly = 0; }; // friendly: the fire of a friend. it only burns my monsters, never the land (the friend's game does that)
const size_t MAX_PUFFS = 5000;
std::vector<Puff> puffs = []{ std::vector<Puff> v; v.reserve(MAX_PUFFS); return v; }(); // same here
void addPuff(PuffKind kind, Vector2 p, Vector2 v, float life, float r0, float r1, float drag, float amp, uint8_t pal = 0){
    if (puffs.size() >= MAX_PUFFS) return;
    puffs.push_back({p, v, 0, life, r0, r1, r0, drag, 0, 1, amp, frand()*100, kind, pal, 0});
}

// ---------------- gas grid ----------------
// all flame puffs add their weight and speed to a coarse grid. from it we get pressure (crowded puffs push
// each other apart, so fire spreads along walls) and wind (fire blows embers around)
const int GC = 8, GPAD = 128, GN = (W + 2*GPAD)/GC + 2;
std::vector<float> gasM(GN*GN), gasX(GN*GN), gasY(GN*GN);
struct GasSpot { int i; float a, b, c, d; };
static inline GasSpot gasSpot(Vector2 p){
    float x = std::clamp((p.x+GPAD)/GC, 0.f, GN-1.01f), y = std::clamp((p.y+GPAD)/GC, 0.f, GN-1.01f);
    int xi = (int)x, yi = (int)y; float fx = x-xi, fy = y-yi;
    return { yi*GN+xi, (1-fx)*(1-fy), fx*(1-fy), (1-fx)*fy, fx*fy };
}
static inline float gasRead(const std::vector<float>& f, const GasSpot& s){ return f[s.i]*s.a + f[s.i+1]*s.b + f[s.i+GN]*s.c + f[s.i+GN+1]*s.d; }
static inline void gasWrite(std::vector<float>& f, const GasSpot& s, float v){ f[s.i]+=v*s.a; f[s.i+1]+=v*s.b; f[s.i+GN]+=v*s.c; f[s.i+GN+1]+=v*s.d; }
void buildGas(){
    std::fill(gasM.begin(), gasM.end(), 0.f); std::fill(gasX.begin(), gasX.end(), 0.f); std::fill(gasY.begin(), gasY.end(), 0.f);
    for (auto& p : puffs){ if (p.kind != P_FLAME) continue;
        GasSpot s = gasSpot(p.p); float m = std::min(3.f, p.r*p.r*0.03f);
        gasWrite(gasM, s, m); gasWrite(gasX, s, m*p.v.x); gasWrite(gasY, s, m*p.v.y); }
}

// ---------------- chunk helpers ----------------
static inline Vector2 toWorld(const Chunk& b, float lx, float ly){ float x = lx-b.com.x, y = ly-b.com.y; return { b.pos.x + x*b.c - y*b.s, b.pos.y + x*b.s + y*b.c }; }
static inline Vector2 toLocal(const Chunk& b, Vector2 p){ float x = p.x-b.pos.x, y = p.y-b.pos.y; return { b.com.x + x*b.c + y*b.s, b.com.y - x*b.s + y*b.c }; }
static inline int chunkCell(const Chunk& b, Vector2 p){
    Vector2 l = toLocal(b, p); int x = (int)floorf(l.x), y = (int)floorf(l.y);
    if (x<0||y<0||x>=b.w||y>=b.h) return -1;
    int i = y*b.w+x; return b.mat[i] ? i : -1;
}
static inline Vector2 cellPos(const Grid& g, const Chunk* b, int i){ float x = i%g.w + 0.5f, y = i/g.w + 0.5f; return b ? toWorld(*b, x, y) : Vector2{x, y}; }
// is something solid at this place? who = the chunk that is there, if it is a chunk
static inline bool solidAt(Vector2 p, Chunk** who = nullptr){
    if (solidW((int)floorf(p.x), (int)floorf(p.y))) return true;
    for (auto& b : G.chunks){ Vector2 d = p - b.pos; if (dot(d,d) < b.rad*b.rad && chunkCell(b, p) >= 0){ if (who) *who = &b; return true; } }
    return false;
}
void shove(Chunk& b, Vector2 at, Vector2 j){ // a push at one point also makes it spin
    b.vel = b.vel + j*(1/b.mass); Vector2 r = at - b.pos; b.av += (r.x*j.y - r.y*j.x)/b.inertia;
}

// ---------------- destroying pixels ----------------
void debris(Vector2 p, int m, Vector2 push, uint8_t pal, Color look){
    Vector2 v = push*(0.3f + 0.7f*frand());
    if (G.mode == MODE_SURVIVAL && ((m >= M_GOO && m <= M_VOID) || isJewel(m) || (m >= M_COAL && m <= M_TITAN) || m == M_SHINY || m == M_CRYSTAL || m == M_OBSIDIAN || m == M_GLASS || m == M_CHEST || m == M_BLACKICE)){ // monsters and treasures burst into pixels of their own color
        if (frand() < 0.7f) addBit(B_CHIP, p, v + rndDir()*(14 + 46*frand()), 0.35f + 0.5f*frand(), 0.9f, look); if (frand() < 0.3f) addBit(B_HOT, p, v + rndDir()*(6 + 20*frand()), 0.6f + 0.8f*frand(), 0.8f, WHITE, 1, pal); return; }
    if (isPlant(m) || m == M_TORII) m = M_WOOD; // all plants burn the same way
    switch (m){
        case M_GRASS: case M_LEAF: case M_WOOD: case M_PINE: case M_JLEAF: case M_ACACIA: case M_BLOSSOM: case M_PALM: case M_CACTUS: case M_SHROOM: case M_PLANK: case M_CRATE:
            if (frand() < 0.65f) addBit(B_HOT, p, v + rndDir()*(4 + 16*frand()), 0.5f + frand()*0.8f, 0.8f, WHITE, 0.75f, pal);
            if (frand() < 0.30f) addBit(B_ASH, p, v*0.5f + rndDir()*(3 + 8*frand()), 1.2f + frand()*1.4f, 0.9f, Color{74,70,76,255});
            break;
        case M_SNOW: if (frand() < 0.5f) addBit(B_DROP, p, v*0.6f + rndDir()*(6 + 20*frand()), 0.4f + frand()*0.4f, 0.8f, Color{214,238,252,255}); if (frand() < 0.04f) addPuff(P_STEAM, p, rndDir()*6 + Vector2{0,-9}, 0.6f + frand()*0.6f, 1.5f, 5, 1.0f, 0.4f); break;
        case M_ICE:
            addBit(B_DROP, p, v*0.6f + rndDir()*(6 + 26*frand()), 0.4f + frand()*0.5f, 0.8f, Color{150,215,250,255});
            if (frand() < 0.10f) addPuff(P_STEAM, p, rndDir()*6 + Vector2{0,-9}, 0.7f + frand()*0.7f, 1.5f, 6, 1.0f, 0.5f);
            break;
        case M_WATER:
            if (frand() < 0.5f) addBit(B_DROP, p, v*0.6f + rndDir()*(10 + 30*frand()), 0.3f + frand()*0.4f, 0.8f, Color{90,150,240,255});
            if (frand() < 0.22f) addPuff(P_STEAM, p, rndDir()*8 + Vector2{0,-12}, 0.8f + frand()*0.8f, 2, 9, 1.0f, 0.6f);
            break;
        case M_SHINY: case M_CRYSTAL: case M_METAL: case M_ORE:
            if (m == M_SHINY || frand() < (m == M_ORE ? 0.35f : 0.6f)){ Color c = MATS[m].col; int k = (int)(frand()*40);
                addBit(B_LOOT, p, v*0.5f + rndDir()*(18 + 34*frand()), 6, m == M_SHINY ? 1.5f : 1.15f, Color{(unsigned char)std::min(255,c.r+k), (unsigned char)std::min(255,c.g+k), (unsigned char)std::min(255,c.b+k), 255}); }
            if (frand() < 0.5f) addBit(B_HOT, p, v + rndDir()*(6 + 20*frand()), 0.9f + frand()*1.1f, 0.9f, WHITE, 1, pal);
            break;
        default:
            addBit(B_HOT, p, v + rndDir()*(3 + 20*frand()*frand()), 0.7f + frand()*1.2f, 0.7f + 0.4f*frand(), WHITE, 0.8f + 0.3f*frand(), pal);
    }
}
void destroyCell(Grid& g, Chunk* b, int i, Vector2 push, uint8_t pal){
    int m = g.mat[i]; if (!m || (!b && safeOf(i))) return; // claimed: nothing breaks here
    Vector2 p = cellPos(g, b, i);
    if (G.mode == MODE_SURVIVAL) survivalPixel(g, b, i, m, p, push);
    if (G.mode != MODE_SURVIVAL){ static float last = 0; if (fabsf(gameTime - last) > 0.035f){ last = gameTime; sfx(isPlant(m) ? SX_CRACK : (m == M_ICE || m == M_CRYSTAL ? SX_CLINK : (m == M_WATER ? SX_SOFT : (m >= M_ORE ? SX_METAL : SX_ROCK))), 0.42f); } }
    G.destroyed++;
    debris(p, m, push, pal, g.skin.empty() ? MATS[m].col : g.skin[i]);
    clearCell(g, i);
    if (b) b->changed = true; else cuts.push_back(i);
}
static inline void showHeat(Grid& g, int i){ g.pix[i].a = (unsigned char)(1 + g.temp[i]*254/255); touch(g, i % g.w, i / g.w); }
void heatCell(Grid& g, int i, int add, int cap){
    int t = g.temp[i]; if (t >= cap || add <= 0) return;
    if (!t) g.hot.push_back(i);
    g.temp[i] = (uint8_t)std::min(cap, t + add);
}
void ignite(Grid& g, int i){
    if (g.burn[i] || MATS[g.mat[i]].flam <= 0 || (&g == &G.map && safeOf(i))) return;
    g.burn[i] = (uint8_t)(28 + rnd32()%48); g.burning.push_back(i); paintCell(g, i);
}
struct Hard { int mat = 0; float hard = 0, soft = 0, t = 0, wait = 0; } tooHard; // are you burning something that is too hard for your weapon?
void hurtCell(Grid& g, Chunk* b, int i, int dmg, int tier, Vector2 push, uint8_t pal){
    int m = g.mat[i]; if (!m) return; if (!b && safeOf(i)){ safeHit = i; return; }
    if (m == M_ICE || m == M_SNOW){ destroyCell(g, b, i, push, pal); return; } // ice melts instantly
    if (m == M_ALTAR && !b) altarHit = i; if (b && b->mob.kind) dmg = mobDamage(*b, dmg, tier);
    if (MATS[m].tier > tier){ heatCell(g, i, 5, 110); showHeat(g, i); if (MATS[m].tier < 9){ tooHard.mat = m; tooHard.hard += 1; } return; } // too hard: it only gets warm
    tooHard.soft += 1;
    heatCell(g, i, dmg*225/MATS[m].hp + (int)(rnd32()%4), 255);
    if (MATS[m].flam > 0 && frand() < 0.22f*dmg) ignite(g, i);
    int h = g.hp[i] - dmg;
    if (h <= 0) destroyCell(g, b, i, push, pal);
    else { g.hp[i] = (uint8_t)h; paintCell(g, i); }
}
// spread some burning energy over the pixels around a point. returns false if nothing there can burn
bool scorch(Vector2 at, float rad, float energy, int tier, Vector2 push, uint8_t pal){
    struct Spot { Grid* g; Chunk* b; int i; float w; };
    static Spot list[400]; int n = 0; float sum = 0; bool soft = false;
    auto scan = [&](Grid& g, Chunk* b, Vector2 c){
        for (int y = std::max(0,(int)floorf(c.y-rad)); y <= std::min(g.h-1,(int)(c.y+rad)); y++)
        for (int x = std::max(0,(int)floorf(c.x-rad)); x <= std::min(g.w-1,(int)(c.x+rad)); x++){
            int i = y*g.w+x; if (!g.mat[i] || n >= 400) continue;
            float dx = x+0.5f-c.x, dy = y+0.5f-c.y, d2 = dx*dx+dy*dy; if (d2 > rad*rad) continue;
            float w = (1 - d2/(rad*rad + 0.6f))*(0.25f + 0.05f*std::min<int>(g.tone[i], 30)); if // some pixels are weaker, so holes open just ahead of the fire
                (MATS[g.mat[i]].tier <= tier && (b || !safeOf(i))) soft = true;
            list[n++] = {&g, b, i, w}; sum += w;
        }
    };
    scan(G.map, nullptr, at);
    for (auto& b : G.chunks) if (len(b.pos - at) < b.rad + rad) scan(b, &b, toLocal(b, at));
    if (!n) return false;
    for (int k = 0; k < n; k++){ Spot& s = list[k]; hurtCell(*s.g, s.b, s.i, (int)(energy*s.w/sum + frand()), tier, push, pal); }
    return soft;
}

// ---------------- flames ----------------
Vector2 gunBase(bool back = false){ return G.pos + Vector2{0, 1.6f} + Vector2{cosf(A.gun), sinf(A.gun)}*(back || G.equipped == WP_LIGHTER ? 0.f : 1.9f); } // the hands hold the gun a bit below the face, and far enough away that it never covers his smile
Vector2 nozzle(){ return gunBase() + Vector2{cosf(A.gun), sinf(A.gun)}*(WEAPONS[G.equipped].muzzle - A.kick.x); }
void emitFlame(float dt, int burst = 0){ // burst: this many puffs at once
    Weapon w = WEAPONS[G.equipped]; if (feverT > 0){ w.range *= 1.25f; w.r1 *= 1.3f; w.power *= 1.7f; w.spread *= 1.15f; } static float acc = 0; acc += w.rate*dt; // the fever makes every flame bigger
    int n = burst ? burst : (int)acc; if (n <= 0) return; if (burst) acc = 0; else acc -= n;
    Vector2 n1 = nozzle(), n0 = A.lastNozzle; float turn = remainderf(A.gun - A.lastGun, 6.28318f);
    float drag = 2.0f/w.life, speed = w.range*drag/(1 - expf(-drag*w.life)); // fast at the start, slows down, ends at "range"
    float roar = 0.82f + 0.36f*vnoise(gameTime*11, 3.7f, 5);
    for (int k = 0; k < n; k++){
        float t = (k + frand())/n, back = (1-t)*dt; // spread the puffs over the whole step, so fast turns stay smooth
        float a = A.lastGun + turn*t + (frandS()+frandS())*0.5f*w.spread, s = speed*(0.84f + 0.32f*frand());
        Vector2 v = Vector2{cosf(a), sinf(a)}*s + G.vel*0.5f;
        if (puffs.size() >= MAX_PUFFS) return;
        Puff p; p.p = n0 + (n1-n0)*t + v*back; p.v = v; p.age = back; p.life = w.life*(0.8f + 0.4f*frand()); p.r0 = w.r0; p.r1 = w.r1*(0.75f + 0.5f*frand()); p.r = p.r0;
        p.drag = drag; p.power = p.power0 = w.power/w.rate; p.amp = roar*speed/(w.rate*1.067f); p.seed = frand()*100; p.kind = P_FLAME; p.pal = (uint8_t)w.pal; p.wep = (uint8_t)G.equipped;
        // never start inside or behind a wall
        Vector2 q = G.pos, d = p.p - G.pos; int steps = (int)len(d) + 1; bool blocked = false;
        for (int j = 1; j <= steps; j++){ Vector2 o = G.pos + d*(j/(float)steps); if (solidAt(o)){ blocked = true; break; } q = o; }
        if (blocked) p.p = q;
        puffs.push_back(p);
    }
    if (frand() < dt*14) addBit(B_SPARK, n1, Vector2{cosf(A.gun + frandS()*0.5f), sinf(A.gun + frandS()*0.5f)}*(90 + 120*frand()), 0.2f + 0.25f*frand(), 0.5f, WHITE, 1, (uint8_t)w.pal);
}
struct Contact { bool hit; Vector2 at, n; Chunk* b; int count; };
// feel around a point in 8 directions. n = the way out
Contact probe(Vector2 p, float r){
    Contact c{false, p, {0,0}, nullptr, 0};
    for (int k = 0; k < 8; k++){
        Vector2 q = p + DIR8[k]*r; Chunk* hb = nullptr; if (!solidAt(q, &hb)) continue;
        c.n = c.n - DIR8[k]; c.count++;
        if (rnd32() % c.count == 0){ c.at = q; c.b = hb; } // pick one of the touched points
    }
    c.hit = c.count > 0; c.n = norm(c.n); return c;
}
void stepPuffs(float dt){
    for (size_t k = 0; k < puffs.size();){
        Puff& p = puffs[k]; p.age += dt;
        float q = p.age/p.life; if (q >= 1){ puffs[k] = puffs.back(); puffs.pop_back(); continue; }
        p.r = p.r0 + (p.r1-p.r0)*sqrtf(q);
        p.v = p.v*expf(-p.drag*dt);
        if (p.kind != P_FLAME){ // fire, smoke and steam just drift up and get blown around
            GasSpot s = gasSpot(p.p); float m = gasRead(gasM, s);
            if (m > 0.05f){ Vector2 wind = { gasRead(gasX, s)/m, gasRead(gasY, s)/m }; p.v = p.v + (wind*0.5f - p.v)*std::min(1.f, 3*dt*std::min(1.f, m)); }
            float t = gameTime*1.7f; p.v.x += (vnoise(p.p.x*0.07f, p.p.y*0.07f + t, 11) - 0.5f)*90*dt; p.v.y -= (p.kind == P_FIRE ? 26 : 9)*dt;
            p.p = p.p + p.v*dt; k++; continue;
        }
        const Weapon& w = WEAPONS[p.wep]; if (G.mode == MODE_SURVIVAL && !p.friendly && frand() < dt*5) scorchGround(p.p, p.r*0.7f, 3);
        // pressure and drag from the other puffs
        GasSpot s = gasSpot(p.p); float m = gasRead(gasM, s) + 1e-4f; const float e = GC*0.75f;
        Vector2 wind = { gasRead(gasX, s)/m, gasRead(gasY, s)/m };
        Vector2 grad = { gasRead(gasM, gasSpot({p.p.x+e,p.p.y})) - gasRead(gasM, gasSpot({p.p.x-e,p.p.y})), gasRead(gasM, gasSpot({p.p.x,p.p.y+e})) - gasRead(gasM, gasSpot({p.p.x,p.p.y-e})) };
        float g = len(grad); if (g > 6) grad = grad*(6/g);
        p.v = p.v + (wind - p.v)*std::min(1.f, 2.2f*dt) - grad*(70*dt);
        // swirls (curl noise: it turns the gas without squeezing it)
        { float f = 0.045f, t = gameTime*2.3f, x = p.p.x*f, y = p.p.y*f + t, h = 0.35f;
          float a = vnoise(x, y, 7), bx = vnoise(x+h, y, 7), by = vnoise(x, y+h, 7); float amp = w.turb*(0.25f + 2.2f*q)*dt/h;
          p.v.x += (by-a)*amp*2.2f; p.v.y -= (bx-a)*amp*2.2f; }
        // move in small steps so fast flames never jump through thin walls
        float dist = len(p.v)*dt; int n = std::clamp((int)ceilf(dist/1.2f), 1, 10); Vector2 st = p.v*(dt/n); bool stopped = false;
        for (int j = 0; j < n; j++){ Vector2 o = p.p + st; if (solidAt(o)){ stopped = true; break; } p.p = o; }
        Contact c = probe(p.p, std::max(0.9f, p.r*0.38f)); if (!c.hit && stopped) c = probe(p.p, 1.6f);
        if (c.hit){
            float into = -dot(p.v, c.n); Vector2 dir = norm(p.v);
            if (into > 0){ // the wall stops the gas and turns it sideways
                p.v = p.v + c.n*(into*1.06f); Vector2 side = { -c.n.y, c.n.x };
                p.v = p.v + side*(frandS()*into*0.42f);
                if (c.b) shove(*c.b, c.at, c.n*(-into*w.push));
            }
            p.v = p.v*expf(-1.6f*dt); p.p = p.p + c.n*(std::min(0.5f, p.r*0.05f)*dt*120);
            if (c.count >= 7) p.age += 3*dt;
            if (p.power > 0 && (!p.friendly || (c.b && c.b->mob.kind))){
                float use = std::min(p.power, p.power0*dt/0.11f);
                bool soft = scorch(c.at - c.n*0.6f, 1.25f + p.r*0.2f, use, w.tier, c.n*(10 + std::min(60.f, into*0.12f)) + dir*4, p.pal);
                p.power -= soft ? use : use*0.5f;
                if (!soft && frand() < dt*9) for (int j = 0; j < 2; j++) // too hard: sparks bounce off
                    addBit(B_SPARK, c.at + c.n, (c.n + rndDir()*0.8f)*(50 + 90*frand()), 0.18f + 0.3f*frand(), 0.5f, WHITE, 1, p.pal);
            }
        }
        k++;
    }
}

// ---------------- special weapons ----------------
float shotWait = 0, shotHeat = 0, swordPhase = 0, swordOff = 0, bladeLen = 0; Vector2 mouseW{W/2.f, H/2.f}; // mouseW = where the mouse is in the world, shotWait = time until the next shot, shotHeat = heat of the last shots, swordOff = where the blade is, compared to where you aim
void addFlame(int wep, Vector2 p, Vector2 v, float life, float r0, float r1, float power, float amp){ // one puff of real fire
    if (puffs.size() >= MAX_PUFFS || solidAt(p)) return; Puff q; q.p = p; q.v = v; q.age = 0; q.life = life; q.r0 = q.r = r0; q.r1 = r1; q.drag = 2/life; q.power = q.power0 = power; q.amp = amp; q.seed = frand()*100; q.kind = P_FLAME; q.pal = (uint8_t)WEAPONS[wep].pal; q.wep = (uint8_t)wep; puffs.push_back(q);
}
Vector2 freeTip(){ Vector2 q = G.pos, d = nozzle() - G.pos; int n = (int)len(d) + 1; for (int j = 1; j <= n; j++){ Vector2 o = G.pos + d*(j/(float)n); if (solidAt(o)) break; q = o; } return q; } // the end of the gun, but never inside a wall
void blast(int wep, Vector2 p, float rad, float energy, Vector2 push = {0,0}){ // burns everything in a circle: many small hot spots next to each other
    const Weapon& w = WEAPONS[wep]; int n = std::clamp((int)(rad*rad/26), 1, 90); float off = frand()*6.28f, e = energy/n; if (G.mode == MODE_SURVIVAL) for (int k = 0; k < n*2; k++) scorchGround(p, rad*0.7f, 2);
    for (int k = 0; k < n; k++){ float r = n == 1 ? 0 : rad*0.86f*sqrtf((k + 0.5f)/n), a = off + k*2.39996f; Vector2 d = {cosf(a), sinf(a)}; scorch(p + d*r, std::min(rad, 5.6f), e, w.tier, d*(60 + rad*2) + push, (uint8_t)w.pal); }
}
void fireBurst(int wep, Vector2 p, float rad, float energy, int n, float speed){ // a hit: hot pixels and a cloud of fire that burns a bit more
    const Weapon& w = WEAPONS[wep]; for (int k = 0; k < n; k++){ Vector2 d = rndDir(); addFlame(wep, p + d*(rad*0.4f*frand()), d*(speed*(0.35f + 0.75f*frand())), w.life*(0.7f + 0.6f*frand()), w.r0, w.r1*(0.7f + 0.5f*frand()), energy/n, 0.5f); }
    for (int k = 0; k < n/3 + 2; k++) addBit(B_HOT, p, rndDir()*(40 + speed*frand()), 0.4f + 0.6f*frand(), 0.8f, WHITE, 1, (uint8_t)w.pal);
}
struct Zap { Vector2 p[7]; int n; float age; uint8_t pal; }; std::vector<Zap> zaps; Vector2 yoP{0,0}; float yoOut = 0; bool drillIn = false; // the lightning of the coils, where the yo-yo is, the drill touches something
Vector2 whipAt(const Special& b, float s){ const float q = b.age/b.life, L = WEAPONS[b.wep].range*std::min(1.f, q*2.6f)*(q > 0.75f ? (1-q)*4 : 1.f); float a = atan2f(b.v.y, b.v.x) + (0.9f - 2.1f*q)*(len(b.v) > 1.5f ? 1.f : -1.f)*(1 - 0.35f*s) + 0.5f*sinf(s*5 - q*13)*(1-q); return G.pos + Vector2{cosf(a), sinf(a)}*(6 + L*s); } // a point on the whip, s = 0 hand, 1 end
struct Ripple { Vector2 p; float r, most, w; Color c; }; std::vector<Ripple> ripples; // rings of light from hammers, meteors and black holes
Vector2 sunAtP{0,0}; float sunR = 0, orbR = 0, orbA = 0, beamLen = 0;
void shoot(){ // one shot of a weapon that does not make a steady flame
    int k = G.equipped; const Weapon& w = WEAPONS[k]; Vector2 dir = {cosf(A.gun), sinf(A.gun)}, tip = freeTip(); float energy = w.power*w.shot*(feverT > 0 ? 1.7f : 1.f); shotHeat += w.shot;
    if (w.kind == K_SHOTGUN){
        emitFlame(0.03f, (int)(w.rate*w.shot)); G.vel = G.vel - dir*70; A.kick.v += 120; A.squash.v += 3; jolt(0.24f); sfx(SX_THUD, 1, -5); sfx(SX_BOOM, 0.22f);
        for (int j = 0; j < 22; j++){ float a = A.gun + frandS()*0.42f; addBit(B_HOT, tip, Vector2{cosf(a), sinf(a)}*(120 + 230*frand()), 0.4f + 0.6f*frand(), 0.8f); }
        return; }
    if (w.kind == K_WAVE){ // the hammer hits the ground: a wave of fire runs away from you
        A.kick.v += 90; A.squash.v += 6; jolt(0.42f); sfx(SX_THUD, 1, -9); sfx(SX_BOOM, 0.35f, 3); specials.push_back({(uint8_t)k, G.pos + dir*8, dir, 0, 0.44f, energy, false}); ripples.push_back({G.pos + dir*8, 4, w.range*1.1f, 5, w.flame}); return; }
    if (specials.size() > 90) return; float a = A.gun + frandS()*w.spread; Vector2 to = {cosf(a), sinf(a)};
    auto add = [&](Vector2 p, Vector2 v, float life, float e){ specials.push_back({(uint8_t)k, p, v, 0, life, e, false}); specials.back().home = mouseW; };
    switch (w.kind){
        case K_NAPALM: add(tip, to*(w.range*1.55f + 30*frand()) + G.vel*0.4f, 4.4f, energy); A.kick.v += 42; sfx(SX_POP, 0.30f, -8); break;
        case K_TORNADO: add(tip, dir*90 + G.vel*0.3f, 3.6f, energy); A.kick.v += 60; jolt(0.12f); sfx(SX_WHOOSH, 0.9f, -4); break;
        case K_BIRD: { int n = w.spread > 0.7f ? 3 : 1; for (int j = 0; j < n; j++){ float b = a + (n > 1 ? (j-1)*0.7f : 0); add(tip, Vector2{cosf(b), sinf(b)}*150.f, 2.4f, energy/n); } A.kick.v += 55; sfx(SX_WHOOSH, 0.45f, 9); } break;
        case K_BOLT: { bool small = w.shot < 0.2f; add(tip, to*(small ? 380.f : (k == WP_FIREWORK ? 230.f : 420.f)), w.range/(small ? 380.f : (k == WP_FIREWORK ? 230.f : 420.f)), energy); A.kick.v += small ? 14 : 46; sfx(small ? SX_POP : SX_WHOOSH, small ? 0.22f : 0.4f, small ? 4 + 3*frand() : 10); } break;
        case K_DISC: add(tip, dir*300, 2.6f, energy); A.kick.v += 30; sfx(SX_WHOOSH, 0.5f, 6); break;
        case K_DRAGON: if (k == WP_SCALE){ energy *= 0.5f; float b = a + 0.9f; add(tip, Vector2{cosf(b), sinf(b)}*170.f, 2.6f, energy); specials.back().tail.assign(1, tip); b = a - 0.9f; to = {cosf(b), sinf(b)}; } add(tip, to*170, 2.6f, energy); specials.back().tail.assign(1, tip); A.kick.v += 70; jolt(0.10f); sfx(SX_WHOOSH, 0.9f, -7); break;
        case K_METEOR: add(mouseW + rndDir()*(fallR(k) > 40 ? 0 : 6*frand()), {0,0}, fallR(k) > 40 ? 0.75f : 0.55f, energy); A.kick.v += 34; sfx(SX_FALL, 0.45f, 6); break;
        case K_WHIP: { static float side = 1; side = -side; add(G.pos, dir*(side > 0 ? 2.f : 1.f), std::min(0.30f, w.shot*0.95f), energy); A.kick.v += 26; sfx(SX_WHOOSH, 0.45f, 8); } break;
        case K_BALL: add(tip, to*(w.tier > 2 ? 250.f : 200.f) + G.vel*0.3f, w.tier > 2 ? 4.6f : 3.6f, energy); A.kick.v += 50; sfx(SX_POP, 0.5f, -10); break;
        case K_TURRET: { int n = 0; for (auto& q : specials) n += q.wep == k; if (n >= 4) for (auto& q : specials) if (q.wep == k){ q.age = q.life; break; } add(tip, norm(mouseW - tip)*std::min(260.f, len(mouseW - tip)*3.2f), 5.2f, energy); A.kick.v += 34; sfx(SX_POP, 0.5f, -3); } break; // never more than four
        case K_HOLE: add(tip, dir*150, 2.6f, energy); A.kick.v += 90; jolt(0.2f); sfx(SX_WHOOSH, 1, -12); break;
    }
}
void stepSword(float dt){ // the blade swings left and right as long as you hold the button
    const Weapon& w = WEAPONS[WP_SWORD]; const float SPEED = 13; float before = swordOff, big = feverT > 0 ? 1.35f : 1.f; bool mid = false;
    if (A.fire){ float o = swordPhase; swordPhase += dt*SPEED; mid = floorf(o/PI) != floorf(swordPhase/PI); swordOff += (1.25f*sinf(swordPhase) - swordOff)*approach(40, dt); } else { swordPhase = 0; swordOff -= swordOff*approach(12, dt); }
    float ang = A.gun + swordOff, spin = (swordOff - before)/dt, L = (A.fire ? w.range : 25.f)*big, room = L; Vector2 base = gunBase(), d = {cosf(ang), sinf(ang)}, side = {-d.y, d.x}; if (G.overheated || (limitless() && G.tool != 0)){ bladeLen -= bladeLen*approach(14, dt); return; }
    int hits = 0; for (float r = 5; r < L; r += 1.5f){ Vector2 q = base + d*r; if (!solidAt(q)) continue; if (!hits) room = r; if (!A.fire || ++hits > 2) break; // it cuts the first things it touches
        scorch(q, 2.8f, w.power*0.40f*dt*big*(feverT > 0 ? 1.7f : 1.f), w.tier, d*30 + side*(spin*3), (uint8_t)w.pal); if (hits == 1 && frand() < dt*60) addBit(B_SPARK, q - d*2, (side*(spin > 0 ? 1.f : -1.f) - d*0.4f + rndDir()*0.6f)*(60 + 110*frand()), 0.2f + 0.25f*frand(), 0.55f); }
    bladeLen += (std::min(L, room + 2) - bladeLen)*approach(30, dt); static float acc = 0; acc += dt*(A.fire ? w.rate*1.5f : 150.f); for (; acc > 1; acc -= 1){ float r = 8 + (L-8)*frand(); if (r > room - 1) continue; float thin = 1.15f - 0.75f*r/L; addFlame(WP_SWORD, base + d*r + rndDir()*(0.7f*thin), side*(spin*r*0.16f) + d*14 + G.vel*0.9f, (A.fire ? 0.20f : 0.13f)*(0.7f + 0.6f*frand()), 1.7f*thin, 2.6f*thin, 0, A.fire ? 0.62f : 0.5f); }
    if (mid){ sfx(SX_WHOOSH, 0.5f, 6 + 3*frand()); float e = w.power*0.35f*PI/SPEED*big/26; for (int k = 0; k < 26; k++){ float a = A.gun + (k/12.5f - 1)*0.75f; Vector2 v = {cosf(a), sinf(a)}, at = base + v*12; Vector2 to = at - G.pos; bool wall = false; for (int j = 1; j < 8 && !wall; j++) wall = solidAt(G.pos + to*(j/7.f)); if (!wall) addFlame(WP_SWORD, at, v*(290 + 20*frand()) + G.vel*0.6f, 0.36f + 0.08f*frand(), 2.2f, 5.5f, e, 0.62f); } } // every swing also throws a wave of fire
}
void birdBurst(const Special& b, Vector2 at){ // a fire bird hits something
    const Weapon& w = WEAPONS[b.wep]; blast(b.wep, at, w.tier > 3 ? 22.f : w.tier < 2 ? 9.f : 18.f, b.energy*0.9f, norm(b.v)*70); jolt(0.07f); sfx(SX_THUD, 0.55f, -2); sfx(SX_CRACK, 0.5f);
    for (int k = 0; k < 30; k++){ Vector2 d = rndDir(); addFlame(b.wep, b.p + d*(2*frand()), d*(50 + 130*frand()), 0.28f + 0.2f*frand(), 2.2f, 7.5f, b.energy*0.45f/30, 0.5f); } for (int k = 0; k < 9; k++) addBit(B_HOT, b.p, rndDir()*(50 + 120*frand()), 0.5f + 0.7f*frand(), 0.9f, WHITE, 1, (uint8_t)w.pal);
}
void pull(Vector2 p, float reach, float in, float around, float dt){ for (auto& c : G.chunks){ Vector2 to = p - c.pos; float l = len(to); if (l > reach || c.rad > 24) continue; to = norm(to); float f = (1 - l/reach)*dt; c.vel = c.vel + (to*in + Vector2{to.y, -to.x}*around)*f; c.av += 9*f; } } // loose pieces and monsters
void stepHeld(float dt){ // the weapons that burn as long as you hold the button: orbs, sun lens, the sun
    const int k = G.equipped; const Weapon& w = WEAPONS[k]; float boost = feverT > 0 ? 1.7f : 1.f; bool on = A.fire;
    orbR += (((w.kind == K_ORBIT && on) ? std::clamp(len(mouseW - G.pos), 15.f, w.range) : 0) - orbR)*approach(on ? 9 : 14, dt); orbA += dt*(7.5f - orbR*0.035f);
    if (w.kind == K_ORBIT && orbR > 8) for (int j = 0; j < 5; j++){ float a = orbA + j*1.25664f; Vector2 d = {cosf(a), sinf(a)}, p = G.pos + d*orbR, side = {-d.y, d.x}; if (frand() < dt*w.rate) addFlame(k, p + rndDir()*1.5f, side*(orbR*1.6f) + rndDir()*16 + G.vel*0.7f, w.life*(0.6f + 0.7f*frand()), w.r0, w.r1, 0, 0.5f);
        if (k == WP_RINGS && on){ for (int s = -2; s <= 2; s++) for (float in : {1.f, 0.7f, 1.25f}){ float a2 = a + s*0.24f; Vector2 q = G.pos + Vector2{cosf(a2), sinf(a2)}*(orbR*in); if (solidAt(q)) scorch(q, 2.8f, w.power*boost*dt*0.072f, w.tier, side*70 + d*30, (uint8_t)w.pal); if (frand() < dt*30) addFlame(k, q, side*(orbR*1.2f), w.life, w.r0, w.r1*0.7f, 0, 0.45f); } continue; }
        if (on) for (int s = -1; s <= 1; s++){ Vector2 q = p + side*(s*2.6f); if (!solidAt(q)) continue; scorch(q, 7.f, w.power*boost*dt*1.0f, w.tier, side*60 + d*20, (uint8_t)w.pal); break; } }
    beamLen += ((w.kind == K_BEAM && on ? w.range : 0) - beamLen)*approach(on ? 14 : 20, dt);
    if (w.kind == K_BEAM && on){ Vector2 o = freeTip(), d = {cosf(A.gun), sinf(A.gun)}; float r = 0; while (r < beamLen && !solidAt(o + d*r)) r += 1; bool hit = r < beamLen; beamLen = std::min(beamLen, r + 1); Vector2 at = o + d*(r + 0.6f);
        if (hit && k == WP_NEPTUNE) for (int j = 0; j < 7; j++) if (solidAt(at + d*(j*7.f))) scorch(at + d*(j*7.f), 6.5f, w.power*boost*dt*0.255f, w.tier, d*70, (uint8_t)w.pal); // it goes through walls
        if (hit){ scorch(at + d, 3.4f, w.power*boost*dt*0.9f, w.tier, d*50, (uint8_t)w.pal); if (frand() < dt*w.rate) addFlame(k, at - d*1.5f, rndDir()*50 - d*30, w.life*(0.7f + 0.7f*frand()), w.r0, w.r1, w.power*0.1f/w.rate, 0.6f); if (frand() < dt*50) addBit(B_SPARK, at - d, (rndDir() - d)*(50 + 110*frand()), 0.2f + 0.3f*frand(), 0.55f, WHITE, 1, (uint8_t)w.pal); }
        if (frand() < dt*40) addBit(B_HOT, o + d*(r*frand()), rndDir()*12, 0.3f + 0.4f*frand(), 0.6f, WHITE, 0.9f, (uint8_t)w.pal); }
    if (w.kind == K_YOYO && !G.overheated){ // flies to the mouse and spins there. let go: it comes back
        Vector2 to = (on ? mouseW : G.pos) - yoP, from = yoP - G.pos; if (yoOut <= 0){ yoP = freeTip(); if (on){ yoOut = 1; sfx(SX_WHOOSH, 0.4f, 9); } } else {
            float l = len(to); if (on && len(mouseW - G.pos) > w.range) to = G.pos + norm(mouseW - G.pos)*w.range - yoP, l = len(to); bool in = false; for (int j = 0; j < 5; j++){ Vector2 d = j ? DIR8[(j-1)*2]*4.4f : Vector2{0,0}; if (!solidAt(yoP + d)) continue; in = true; if (on) scorch(yoP + d, 4.6f, w.power*boost*dt, w.tier, Vector2{-d.y, d.x}*14 + norm(from)*20, (uint8_t)w.pal); break; }
            if (l > 0.3f) yoP = yoP + to*(std::min((in && on ? 110.f : 300.f)*dt, l*approach(on ? 14 : 22, dt))/l); if (!on && len(G.pos - yoP) < 8){ yoOut = 0; A.kick.v -= 14; sfx(SX_TICK, 0.5f); }
            for (int j = 0; j < 2; j++) if (frand() < dt*w.rate){ float a = gameTime*30 + j*3.1416f; Vector2 d = {cosf(a), sinf(a)}; addFlame(k, yoP + d*3.4f, Vector2{-d.y, d.x}*62, w.life*(0.6f + 0.6f*frand()), w.r0, w.r1, 0, 0.6f); } if (in && on && frand() < dt*50) addBit(B_SPARK, yoP, rndDir()*(60 + 90*frand()), 0.2f + 0.2f*frand(), 0.55f, WHITE, 1, (uint8_t)w.pal); } } else yoOut = 0;
    drillIn = false; if (w.kind == K_DRILL && on){ // burns what is right in front of you, very fast
        Vector2 d = {cosf(A.gun), sinf(A.gun)}, side = {-d.y, d.x}, o = gunBase(); int hits = 0; for (int s = -2; s <= 2 && hits < 3; s++){ int e = (s + (int)(gameTime*37))%5 - 2; for (float r = 4; r < w.range; r += 1.6f){ Vector2 q = o + d*r + side*(e*2.9f*std::min(1.f, 0.5f + r/w.range)); if (!solidAt(q)) continue; hits++; scorch(q, 3.6f, w.power*boost*dt*0.36f, w.tier, side*(e*30.f) - d*50, (uint8_t)w.pal); break; } } drillIn = hits > 0;
        if (frand() < dt*w.rate){ Vector2 q = freeTip() + rndDir()*1.5f; addFlame(k, q, side*(frandS()*60) - d*(drillIn ? 40.f : -30.f), w.life*(0.6f + 0.7f*frand()), w.r0, w.r1, 0, 0.6f); } if (drillIn){ jolt(dt*0.7f); if (frand() < dt*80) addBit(B_SPARK, freeTip(), side*(frandS()*140) - d*(60*frand()), 0.2f + 0.25f*frand(), 0.55f, WHITE, 1, (uint8_t)w.pal); static float tick = 0; tick += dt; if (tick > 0.09f){ tick = 0; sfx(SX_TICK, 0.25f, -6 + 3*frand()); } } }
    if (w.kind == K_ZAP && on){ static float wait = 0; wait -= dt; if (wait <= 0){ wait = std::max(-dt, wait) + w.shot; Zap z; z.n = 0; z.age = 0; z.pal = (uint8_t)w.pal; Vector2 at = freeTip(); z.p[z.n++] = at; float a = A.gun + frandS()*w.spread, r = 0; Vector2 d = {cosf(a), sinf(a)}; Chunk* prey = nullptr; float best = w.range; for (auto& c : G.chunks) if (c.mob.kind){ Vector2 t = c.pos - at; float l = len(t); if (l < best && dot(norm(t), Vector2{cosf(A.gun), sinf(A.gun)}) > 0.8f){ best = l; prey = &c; } } if (prey){ d = norm(prey->pos + rndDir()*(prey->rad*0.5f) - at); } // monsters pull the lightning
            while (r < w.range && !solidAt(at + d*r)) r += 1; bool hit = r < w.range; Vector2 p = at + d*r; z.p[z.n++] = p; const int jumps = w.tier > 2 ? 5 : 3; float e = w.power*boost*w.shot/(jumps + 1)*1.15f; if (hit){ scorch(p + d, 4.2f, e*1.1f, w.tier, d*60, (uint8_t)w.pal); for (int j = 0; j < jumps; j++){ Vector2 q = p; bool ok = false; for (int t = 0; t < 14 && !ok; t++){ q = p + rndDir()*(7 + 17*frand()); ok = solidAt(q) && (!solidAt(q + DIR8[rnd32()&7]*2.5f) || t > 9); } if (!ok) break; scorch(q, 4.2f, e, w.tier, rndDir()*60, (uint8_t)w.pal); p = q; z.p[z.n++] = p; if (frand() < 0.5f) addBit(B_SPARK, p, rndDir()*(60 + 80*frand()), 0.25f, 0.55f, WHITE, 1, (uint8_t)w.pal); } }
            for (int j = 1; j < z.n; j++) if (frand() < 0.6f) addFlame(k, z.p[j], rndDir()*30, w.life, w.r0, w.r1, 0, 0.6f); zaps.push_back(z); if (frand() < 0.4f) sfx(SX_CRACK, 0.18f, 10 + 5*frand()); } } else if (w.kind != K_ZAP && zaps.size() > 40) zaps.clear();
    for (size_t j = 0; j < zaps.size();){ if ((zaps[j].age += dt) > 0.11f){ zaps[j] = zaps.back(); zaps.pop_back(); } else j++; }
    bool sun = w.kind == K_SUN && on; if (sun && sunR < 0.5f) sunAtP = freeTip(); if (sunR > 6 && !sun){ blast(k, sunAtP, sunR*1.3f, w.power*0.25f*sunR/24, {0,0}); fireBurst(k, sunAtP, sunR, w.power*0.1f, 60, 190); ripples.push_back({sunAtP, sunR, 90, 8, w.flame}); jolt(0.35f); sfx(SX_BOOM, 0.6f); sunR = 0; }
    if (!sun){ sunR = 0; return; } const bool bang = k == WP_BANG; sunR += ((bang ? 39.f : 29.f)*(feverT > 0 ? 1.25f : 1.f) - sunR)*approach(1.6f, dt); Vector2 to = mouseW - sunAtP; float l = len(to); if (l > 0.5f) sunAtP = sunAtP + to*(std::min(210*dt, l*approach(7, dt))/l); // it rolls to your mouse and nothing can stop it
    int hits = 0; for (int j = 0; j < (bang ? 44 : 26) && hits < (bang ? 16 : 9); j++){ Vector2 q = sunAtP + rndDir()*(sunR + 3 - 6*frand()); if (!solidAt(q)) continue; hits++; scorch(q, 5, w.power*boost*dt*0.111f, w.tier, norm(q - sunAtP)*70, (uint8_t)w.pal); } pull(sunAtP, 110, 150, 120, dt);
    for (float n = dt*w.rate; n > frand(); n -= 1){ Vector2 d = rndDir(); addFlame(k, sunAtP + d*(sunR*sqrtf(frand())*0.9f), d*(14 + 26*frand()) + Vector2{-d.y, d.x}*34, w.life*(0.5f + 0.6f*frand()), w.r0*1.5f, w.r1*(0.3f + 0.7f*sunR/24), 0, 0.42f); } if (frand() < dt*16){ Vector2 d = rndDir(); for (int j = 0; j < 7; j++) addFlame(k, sunAtP + d*sunR, d*(60 + 14*j) + Vector2{-d.y, d.x}*(40 - j*9), 0.4f, 2, 4, 0, 0.5f); } if (G.mode == MODE_SURVIVAL && frand() < dt*30) scorchGround(sunAtP, sunR, 3);
}
void stepSpecials(float dt){
    for (size_t k = 0; k < specials.size();){
        Special& b = specials[k]; b.age += dt; const Weapon& w = WEAPONS[b.wep]; const float big = w.kind == K_NAPALM ? w.r1/4.6f : (w.kind == K_TORNADO ? w.range/200 : 1); bool gone = b.age > b.life; float left = b.life - b.age;
        if (w.kind == K_NAPALM){ // flies, sticks to the first thing and slowly eats its way in
            if (!b.stuck){ b.v = b.v*expf(-1.5f*dt); int n = (int)ceilf(len(b.v)*dt/0.8f) + 1; for (int j = 0; j < n; j++){ Vector2 o = b.p + b.v*(dt/n); if (solidAt(o)){ b.stuck = true; if (big > 1.5f) blast(b.wep, o, 14, b.energy*0.45f, norm(b.v)*50); sfx(SX_SLIME, 0.35f, 4); for (int i = 0; i < 5; i++) addBit(B_HOT, b.p, rndDir()*(20 + 40*frand()), 0.4f, 0.8f); break; } b.p = o; } if (b.age > 1.2f) b.stuck = true; }
            else { Contact c = probe(b.p, 2.2f); if (!c.hit) c = probe(b.p, 6); if (c.hit){ Vector2 to = c.at - b.p; scorch(c.at, 3.4f*big, b.energy*0.75f*dt/3.4f, w.tier, norm(to)*-22, (uint8_t)w.pal); Vector2 o = b.p + norm(to)*(26*dt); if (!solidAt(o)) b.p = o; } }
            float grow = std::min(1.f, left*2); if (frand() < dt*(b.stuck ? w.rate : 60.f)) addFlame(b.wep, b.p + rndDir()*(b.stuck ? 1.6f : 0.6f), b.stuck ? rndDir()*(10 + 16*frand()) + Vector2{0,-14} : b.v*0.2f, w.life*(0.7f + 0.6f*frand()), w.r0, w.r1*grow, b.stuck ? b.energy*0.25f/(3.4f*w.rate) : 0, 0.55f);
            if (b.stuck && frand() < dt*5) addPuff(P_SMOKE, b.p, rndDir()*4 + Vector2{0,-12}, 0.8f + 0.5f*frand(), 2, 6, 1, 0.4f); if (G.mode == MODE_SURVIVAL && b.stuck && frand() < dt*8) scorchGround(b.p, 5, 3);
        }
        if (w.kind == K_TORNADO){ // walks to your mouse and pulls everything around
            float R = 16*big*std::min({1.f, b.age*3 + 0.2f, left*2.2f + 0.05f}); Vector2 want = mouseW - b.p; b.v = b.v + (norm(want)*std::min(85.f, len(want)*4) - b.v)*approach(3.2f, dt); Vector2 o = b.p + b.v*dt; if (!solidAt(o)) b.p = o; else if (!solidAt({o.x, b.p.y})) b.p.x = o.x; else if (!solidAt({b.p.x, o.y})) b.p.y = o.y;
            for (int j = 0, hits = 0; j < (big > 1.2f ? 12 : 7); j++){ Vector2 q = b.p + rndDir()*((R + 2)*sqrtf(frand())); if (!solidAt(q)) continue; Vector2 in = norm(b.p - q); scorch(q, big > 1.2f ? 4.f : 2.8f, b.energy*dt/(big > 1.2f ? 9.6f : 3.2f), w.tier, Vector2{-in.y, in.x}*70 + in*30, (uint8_t)w.pal); if (++hits >= (big > 1.2f ? 3 : 1)) break; }
            pull(b.p, 75*big, 260, 300, dt);
            static float acc = 0; acc += dt*w.rate; for (; acc > 1; acc -= 1){ float u = frand(), r = R*(0.1f + 1.15f*u), a = (rnd32()%3)*2.0944f + b.age*9 - u*2.9f + frandS()*0.10f; // three arms that turn
                Vector2 d = {cosf(a), sinf(a)}; addFlame(b.wep, b.p + d*r, Vector2{-d.y, d.x}*(50 + 6.5f*r) - d*(20 + r) + b.v, w.life*(0.25f + 0.3f*frand()), w.r0*(1.3f - 0.4f*u), w.r1*0.62f*(0.4f + 0.6f*R/(14*big)), 0, 0.72f); }
            if (frand() < dt*30){ Vector2 d = rndDir(); addBit(B_HOT, b.p + d*R, Vector2{-d.y, d.x}*(90 + 50*frand()), 0.5f + 0.4f*frand(), 0.8f, WHITE, 1, (uint8_t)w.pal); }
        }
        if (w.kind == K_BIRD){ // hunts the closest monster. without monsters it flies to your mouse
            Vector2 goal = mouseW; float best = 170; bool prey = false; for (auto& c : G.chunks) if (c.mob.kind){ float l = len(c.pos - b.p) - c.rad; if (l < best){ best = l; goal = c.pos; prey = true; } }
            if (!prey && len(goal - b.p) < 9) b.stuck = true; float a = atan2f(b.v.y, b.v.x), sp = 110 + 130*std::min(1.f, b.age*2.2f); if (prey || !b.stuck) a += std::clamp(remainderf(atan2f(goal.y - b.p.y, goal.x - b.p.x) - a, 6.28318f), -7.5f*dt, 7.5f*dt); b.v = Vector2{cosf(a), sinf(a)}*sp;
            int n = (int)ceilf(sp*dt/0.8f); Vector2 hit = b.p; for (int j = 0; j < n && !gone; j++){ Vector2 o = b.p + b.v*(dt/n); if (solidAt(o)){ hit = o; gone = true; } else b.p = o; }
            if (frand() < dt*70) addFlame(b.wep, b.p - norm(b.v)*3 + rndDir(), b.v*0.12f + rndDir()*8, 0.24f + 0.2f*frand(), 2.4f, 0.9f, 0, 0.7f); if (frand() < dt*22) addBit(B_HOT, b.p, rndDir()*14 - b.v*0.1f, 0.5f + 0.5f*frand(), 0.7f);
            if (gone) birdBurst(b, hit);
        }
        if (w.kind == K_BOLT){ // arrows, embers and rockets
            const bool rocket = b.wep == WP_FIREWORK, small = w.shot < 0.2f; if (rocket){ float a = atan2f(b.v.y, b.v.x) + 5*dt*sinf(b.age*22); b.v = Vector2{cosf(a), sinf(a)}*len(b.v)*(1 + 0.8f*dt); if (len(b.p - b.home) < 7) gone = true; }
            int n = (int)ceilf(len(b.v)*dt/0.9f); bool hit = false; for (int j = 0; j < n && !hit; j++){ Vector2 o = b.p + b.v*(dt/n); if (solidAt(o)) hit = true; b.p = o; }
            if (frand() < dt*(small ? 50 : 130)) addFlame(b.wep, b.p - norm(b.v)*2, b.v*0.08f + rndDir()*9, 0.16f + 0.14f*frand(), small ? 1.2f : 1.7f, 0.8f, 0, 0.7f); if (rocket && frand() < dt*60) addBit(B_SPARK, b.p, rndDir()*30 - b.v*0.3f, 0.3f, 0.5f, Color{255,240,180,255}, 0);
            if (hit || (gone && !small)){ gone = true; if (small){ blast(b.wep, b.p, 5.6f, b.energy*0.9f, norm(b.v)*60); fireBurst(b.wep, b.p, 2, b.energy*0.3f, 4, 60); } else if (!rocket){ blast(b.wep, b.p, 9.5f, b.energy*0.9f, norm(b.v)*60); fireBurst(b.wep, b.p, 4, b.energy*0.35f, 16, 90); sfx(SX_THUD, 0.4f, 4); }
                else { blast(b.wep, b.p, 20, b.energy); fireBurst(b.wep, b.p, 8, b.energy*0.2f, 26, 150); jolt(0.14f); sfx(SX_BOOM, 0.35f, 7); sfx(SX_CRACK, 0.8f, 5); static const Color C[6] = {{255,90,90,255},{255,214,80,255},{120,240,120,255},{110,200,255,255},{230,130,255,255},{255,255,255,255}}; int c1 = rnd32()%6, c2 = rnd32()%6; // a flower of sparks in two colors
                    ripples.push_back({b.p, 2, 30, 3, C[c1]}); for (int j = 0; j < 84; j++){ float a = j*0.0748f, q = j%2 ? 1.f : 0.55f; addBit(B_CHIP, b.p, Vector2{cosf(a), sinf(a)}*(150*q + 14*frand()), 0.55f + 0.35f*frand(), 1.1f, C[j%2 ? c1 : c2]); } } }
        }
        if (w.kind == K_DISC){ // flies away, turns around and comes back. it saws through everything on its way
            if (!b.stuck){ b.v = b.v - norm(b.v)*(330*dt); if (len(b.v) < 40 || len(b.p - G.pos) > w.range) b.stuck = true; } else { Vector2 to = G.pos - b.p; b.v = b.v + (norm(to)*300 - b.v)*approach(6, dt); if (len(to) < 9){ gone = true; A.kick.v -= 20; A.squash.v += 1; sfx(SX_TICK, 0.5f); } }
            bool in = false; for (int j = 0; j < 5; j++){ Vector2 q = b.p + (j ? DIR8[(j-1)*2]*4.f : Vector2{0,0}); if (!solidAt(q)) continue; in = true; scorch(q, 4.4f, b.energy*dt*1.5f, w.tier, b.v*0.25f, (uint8_t)w.pal); break; } b.p = b.p + b.v*(dt*(in ? 0.36f : 1.f));
            for (int j = 0; j < 3; j++) if (frand() < dt*w.rate){ float a = b.age*26 + j*2.0944f; Vector2 d = {cosf(a), sinf(a)}; addFlame(b.wep, b.p + d*4, Vector2{-d.y, d.x}*70, w.life*(0.6f + 0.6f*frand()), w.r0, w.r1, b.energy*0.004f, 0.6f); }
        }
        if (w.kind == K_WAVE){ // the burning wave of the hammer
            float q = b.age/b.life, r = 6 + (w.range - 6)*sqrtf(q), a0 = atan2f(b.v.y, b.v.x); static Vector2 at[40]; int hits = 0; for (int j = 0; j < 40; j++){ float a = a0 + (j/19.5f - 1)*w.spread; Vector2 p = b.p + Vector2{cosf(a), sinf(a)}*(r + 3*frandS()); if (solidAt(p)) at[hits++] = p; else if (frand() < dt*46) addFlame(b.wep, p, Vector2{cosf(a), sinf(a)}*(60 + 90*(1-q)), w.life*(0.6f + 0.6f*frand()), w.r0, w.r1, 0, 0.6f); }
            for (int j = 0; j < hits; j++) if (hits <= 8 || rnd32()%hits < 8) scorch(at[j], 4.6f, b.energy*dt*1.25f/(b.life*std::min(hits, 8)), w.tier, norm(at[j] - b.p)*110, (uint8_t)w.pal); if (G.mode == MODE_SURVIVAL && frand() < dt*60) scorchGround(b.p + b.v*r, 14, 3);
        }
        if (w.kind == K_DRAGON){ // a dragon of fire that flies through the rock to your mouse
            float a = atan2f(b.v.y, b.v.x); Vector2 to = mouseW - b.p; if (len(to) > 14) a += std::clamp(remainderf(atan2f(to.y, to.x) - a, 6.28318f), -4.6f*dt, 4.6f*dt); a += sinf(b.age*9)*2.2f*dt; bool in = solidAt(b.p); float sp = in ? 95.f : 185.f; b.v = Vector2{cosf(a), sinf(a)}*sp; b.p = b.p + b.v*dt;
            if (b.tail.empty() || len(b.tail.back() - b.p) > 3.2f){ b.tail.push_back(b.p); if (b.tail.size() > 17) b.tail.erase(b.tail.begin()); } if (in || solidAt(b.p + norm(b.v)*5)) scorch(b.p + norm(b.v)*3, 6.4f, b.energy*dt/1.7f, w.tier, b.v*0.4f, (uint8_t)w.pal);
            for (int j = 0; j < 2; j++) if (frand() < dt*w.rate){ Vector2 q = b.tail[rnd32()%b.tail.size()]; addFlame(b.wep, q + rndDir()*2, rndDir()*22, w.life*(0.5f + 0.6f*frand()), w.r0, w.r1*0.7f, 0, 0.5f); } if (frand() < dt*40) addFlame(b.wep, b.p + norm(b.v)*6, b.v + rndDir()*30, 0.3f, 2, 5, b.energy*0.004f, 0.6f);
            if (gone){ blast(b.wep, b.p, 11, b.energy*0.2f); fireBurst(b.wep, b.p, 5, b.energy*0.1f, 26, 120); sfx(SX_THUD, 0.5f); }
        }
        if (w.kind == K_METEOR){ // falls out of the sky on your mouse
            const bool nova = fallR(b.wep) > 40; Vector2 at = b.p + Vector2{0.5f,-1}*(left*340); if (frand() < dt*260) addFlame(b.wep, at + rndDir()*3, rndDir()*14 + Vector2{20,-40}, 0.3f + 0.3f*frand(), nova ? 5.f : 3.6f, 1.4f, 0, 0.6f);
            if (gone){ float R = fallR(b.wep); blast(b.wep, b.p, R, b.energy*0.95f); fireBurst(b.wep, b.p, R*0.6f, b.energy*0.12f, nova ? 120 : 48, nova ? 260.f : 150.f); ripples.push_back({b.p, 4, R*2.6f, nova ? 10.f : 6.f, w.flame}); if (nova) ripples.push_back({b.p, 2, R*4, 5, WHITE}); jolt(nova ? 0.6f : 0.3f); sfx(SX_BOOM, nova ? 0.9f : 0.5f, nova ? -4.f : 3.f); }
        }
        if (w.kind == K_WHIP){ // the whip swings from one side to the other. the end is the hottest part
            const bool late = b.age > b.life*0.42f; if (late && !b.stuck){ b.stuck = true; Vector2 e = whipAt(b, 1); sfx(SX_CRACK, 0.7f, 4); for (int j = 0; j < 8; j++) addBit(B_SPARK, e, rndDir()*(70 + 100*frand()), 0.25f, 0.6f, WHITE, 1, (uint8_t)w.pal); if (!solidAt(e)) addFlame(b.wep, e, rndDir()*10, w.life*1.4f, 3, 8, 0, 0.8f); ripples.push_back({e, 1, 14, 2, w.flame}); }
            for (int j = 0, hits = 0; j < 9 && hits < 4; j++){ float s = 1 - ((j + frand())/9.f)*0.85f; Vector2 q = whipAt(b, s); if (!solidAt(q)) continue; hits++; scorch(q, 4.8f, b.energy*dt/b.life*0.62f, w.tier, norm(q - G.pos)*90, (uint8_t)w.pal); }
            for (int j = 0; j < 2; j++) if (frand() < dt*w.rate*2){ Vector2 q = whipAt(b, 0.25f + 0.75f*frand()); addFlame(b.wep, q, rndDir()*18, w.life*(0.6f + 0.6f*frand()), w.r0, w.r1, 0, 0.6f); }
        }
        if (w.kind == K_BALL){ // jumps from wall to wall, every hit burns a hole
            const float R = w.tier > 2 ? 4.2f : 3.2f; int n = (int)ceilf(len(b.v)*dt/0.9f); for (int j = 0; j < n; j++){ Vector2 o = b.p + b.v*(dt/n); Contact c = probe(o, R); if (!c.hit){ b.p = o; continue; } Vector2 no = len(c.n) > 0.1f ? c.n : norm(b.v)*-1.f; float into = dot(b.v, no); b.v = b.v - no*(2*std::min(into, 0.f)) + rndDir()*14; b.v = norm(b.v)*(w.tier > 2 ? 250.f : 200.f); b.p = b.p + no*0.8f; b.tail.push_back(b.p); // tail = where it hit
                blast(b.wep, c.at - no*2, w.tier > 2 ? 11.f : 8.f, b.energy*0.21f, no*50); fireBurst(b.wep, b.p, 3, b.energy*0.02f, 9, 90); sfx(SX_THUD, 0.45f, 2 + b.tail.size()*1.5f); jolt(0.04f); if (b.tail.size() >= 6) gone = true; break; }
            if (frand() < dt*w.rate) addFlame(b.wep, b.p - norm(b.v)*2, b.v*0.1f + rndDir()*10, w.life*(0.6f + 0.6f*frand()), w.r0, w.r1*0.5f, 0, 0.6f); if (gone){ fireBurst(b.wep, b.p, 5, b.energy*0.05f, 20, 130); blast(b.wep, b.p, 11, b.energy*0.12f); sfx(SX_THUD, 0.5f); }
        }
        if (w.kind == K_TURRET){ // lands and sprays fire in a circle
            if (!b.stuck){ b.v = b.v*expf(-3.2f*dt); Vector2 o = b.p + b.v*dt; if (solidAt(o) || len(b.v) < 24 || b.age > 0.9f){ b.stuck = true; sfx(SX_THUD, 0.4f, 6); } else b.p = o; }
            else { const int arms = w.pal == 8 ? 5 : 3; static float acc = 0; acc += dt*w.rate; const float q = std::min({1.f, left*2, (b.age - 0.2f)*2}); for (; acc > 1; acc -= 1){ float a = b.age*(arms > 3 ? 3.4f : 5.f) + (rnd32()%arms)*6.2832f/arms + frandS()*0.10f; Vector2 d = {cosf(a), sinf(a)}; addFlame(b.wep, b.p + d*3, d*(w.range*1.15f/w.life*(0.6f + 0.3f*frand())*std::max(0.f, q)), w.life*(0.7f + 0.5f*frand()), w.r0, w.r1, b.energy*0.95f/(5*w.rate*WEAPONS[b.wep].shot)*(1.3f), 0.6f); } }
        }
        if (w.kind == K_HOLE){ // eats everything around it, then it explodes
            Vector2 to = mouseW - b.p; b.v = b.v + (norm(to)*std::min(110.f, len(to)*4) - b.v)*approach(3.4f, dt); b.p = b.p + b.v*dt; float R = 29*std::min(1.f, b.age*1.7f); pull(b.p, 170, 520, 260, dt);
            for (int j = 0, hits = 0; j < 16 && hits < 5; j++){ Vector2 q = b.p + rndDir()*((R + 3)*sqrtf(frand())); if (!solidAt(q)) continue; hits++; Vector2 in = norm(b.p - q); scorch(q, 4.6f, b.energy*0.75f*dt/(5*b.life), w.tier, in*170 + Vector2{-in.y, in.x}*90, (uint8_t)w.pal); }
            for (float c = dt*w.rate; c > frand(); c -= 1){ float a = frand()*6.2832f, r = R*(0.7f + 0.9f*frand()); Vector2 d = {cosf(a), sinf(a)}; addFlame(b.wep, b.p + d*r, Vector2{-d.y, d.x}*(110 + 60*frand()) - d*(80 + 50*frand()) + b.v, w.life*(0.5f + 0.5f*frand()), w.r0, w.r1*0.55f, 0, 0.6f); }
            if (gone){ blast(b.wep, b.p, 34, b.energy*0.45f); fireBurst(b.wep, b.p, 12, b.energy*0.1f, 90, 280); ripples.push_back({b.p, 4, 110, 10, w.flame}); ripples.push_back({b.p, 2, 60, 6, WHITE}); jolt(0.6f); sfx(SX_BOOM, 0.9f, -3); }
        }
        if (gone){ if (k + 1 < specials.size()) specials[k] = std::move(specials.back()); specials.pop_back(); } else k++;
    }
    for (size_t k = 0; k < ripples.size();){ Ripple& r = ripples[k]; r.r += (r.most*1.15f - r.r)*approach(7, dt); if (r.r > r.most){ ripples[k] = ripples.back(); ripples.pop_back(); } else k++; }
}
void stepWeapon(float dt){ // everything your weapon does in one small step
    const Weapon& w = WEAPONS[G.equipped]; shotWait = std::max(-0.01f, shotWait - dt); if (G.equipped == WP_SWORD) stepSword(dt); else swordOff = 0;
    if (A.fire && w.shot > 0){ if (shotWait <= 0){ shotWait += w.shot; shoot(); } } else if (A.fire && w.kind == K_FLAME) emitFlame(dt); stepHeld(dt); stepSpecials(dt);
}
void stepBits(float dt){
    for (size_t k = 0; k < bits.size();){
        Bit& b = bits[k]; b.age += dt;
        bool gone = b.age >= b.life;
        if (b.kind == B_LOOT && b.age > 0.22f){ // valuable pixels fly to the player
            Vector2 d = G.pos - b.p; float l = len(d), pull = std::min(1.f, (b.age-0.22f)*1.6f);
            b.v = b.v + (norm(d)*(120 + 260*pull) - b.v)*std::min(1.f, dt*(2 + 9*pull));
            if (l < 6){ if (b.pal){ gainRes(b.pal-1, (int)b.heat, b.p); b.pal = 0; } if (b.size > 1.4f) A.pickup = 1; A.squash.v = std::min(A.squash.v + 0.4f, 3.f); gone = true; for (int j = 0; j < 2; j++) addBit(B_SPARK, b.p, rndDir()*(30 + 40*frand()), 0.2f, 0.45f, b.c, 0); }
        }
        if (gone){ if (b.kind == B_LOOT && b.pal) gainRes(b.pal-1, (int)b.heat, b.p); bits[k] = bits.back(); bits.pop_back(); continue; }
        if (b.kind != B_LOOT){
            float drag = b.kind == B_SPARK ? 2.5f : (b.kind == B_ASH ? 1.6f : 1.9f); b.v = b.v*expf(-drag*dt);
            GasSpot s = gasSpot(b.p); float m = gasRead(gasM, s);
            if (m > 0.05f && b.kind != B_SPARK){ Vector2 wind = { gasRead(gasX, s)/m, gasRead(gasY, s)/m }; b.v = b.v + (wind*0.35f - b.v)*std::min(1.f, 2.4f*dt*std::min(1.f, m)); }
            if (b.kind == B_HOT || b.kind == B_ASH){ float t = gameTime*0.9f; b.v.x += (vnoise(b.p.x*0.06f, b.p.y*0.06f + t, 21) - 0.5f)*46*dt; b.v.y += (vnoise(b.p.x*0.06f + t, b.p.y*0.06f, 22) - 0.5f)*46*dt; }
        }
        // bounce off solid pixels, but let bits that start inside get out
        Vector2 o = b.p + b.v*dt; int x = (int)floorf(b.p.x), y = (int)floorf(b.p.y), ox = (int)floorf(o.x), oy = (int)floorf(o.y);
        if (b.kind != B_LOOT && (ox != x || oy != y) && solidW(ox, oy) && !solidW(x, y)){
            bool bx = solidW(ox, y), by = solidW(x, oy); if (!bx && !by) bx = by = true;
            if (bx) b.v.x *= -0.45f; if (by) b.v.y *= -0.45f; b.v = b.v*0.85f;
        } else b.p = o;
        k++;
    }
}

// ---------------- heat and burning ----------------
void heatTick(Grid& g, Chunk* b){ // 40 times per second
    static std::vector<int> fresh; fresh.clear(); size_t n = 0;
    for (size_t k = 0; k < g.hot.size(); k++){
        int i = g.hot[k], t = g.temp[i], m = g.mat[i]; if (!m || !t || (!b && safeOf(i))){ g.temp[i] = 0; continue; }
        const MatInfo& mi = MATS[m];
        if (t > 40){ int x = i % g.w, y = i / g.w;
            for (int d = 0; d < 4; d++){ int nx = x+DX8[d], ny = y+DY8[d]; if (nx<0||ny<0||nx>=g.w||ny>=g.h) continue;
                int j = ny*g.w+nx; if (!g.mat[j] || (!b && safeOf(j))) continue; int q = ((t - g.temp[j] - 20)*mi.cond) >> 8; if (q <= 0) continue;
                if (!g.temp[j]) fresh.push_back(j);
                g.temp[j] = (uint8_t)(g.temp[j] + q); t -= q; showHeat(g, j); } }
        if ((m == M_ICE || m == M_SNOW) && t > 70){ destroyCell(g, b, i, {0,0}, 0); continue; }
        if (mi.flam > 0 && t > 130 && frand() < 0.05f) ignite(g, i);
        t -= 1 + ((t*mi.cool) >> 8);
        g.temp[i] = (uint8_t)std::max(0, t); showHeat(g, i); if (t > 0) g.hot[n++] = i;
    }
    g.hot.resize(n); g.hot.insert(g.hot.end(), fresh.begin(), fresh.end());
}
void fireTick(Grid& g, Chunk* b){ // 30 times per second
    if (g.burning.empty()) return;
    const float dt = 1/30.f; static std::vector<int> next; next.clear();
    float n = (float)g.burning.size(), puffChance = std::min(1500.f, 40 + n*0.9f)*dt/n, smokeChance = std::min(50.f, 5 + n*0.03f)*dt/n;
    for (size_t k = 0; k < g.burning.size(); k++){
        int i = g.burning[k]; if (!g.mat[i] || !g.burn[i]){ g.burn[i] = 0; continue; }
        int x = i % g.w, y = i / g.w; bool wet = false;
        for (int d = 0; d < 4; d++){ int nx = x+DX8[d], ny = y+DY8[d]; if (nx<0||ny<0||nx>=g.w||ny>=g.h) continue; if (g.mat[ny*g.w+nx] == M_WATER) wet = true; }
        if (wet){ g.burn[i] = 0; paintCell(g, i); if (frand() < 0.3f) addPuff(P_STEAM, cellPos(g,b,i), {frandS()*4,-10}, 0.6f + frand()*0.6f, 1.5f, 5, 1, 0.5f); continue; }
        if (--g.burn[i] == 0){ destroyCell(g, b, i, {0,-6}, 0); continue; }
        float run = 1; if (G.mode == MODE_SURVIVAL){ float w = wild(cellPos(g, b, i)); run = 0.12f + 0.88f*w; if (!b && frand() < 0.03f*w) scorchGround(cellPos(g, b, i), 4, 4 + rnd32()%3); } // burning trees set the grass on fire, and the grass the next tree
        for (int d = 0; d < 4; d++){ int nx = x+DX8[d], ny = y+DY8[d]; if (nx<0||ny<0||nx>=g.w||ny>=g.h) continue;
            int j = ny*g.w+nx; float fl = MATS[g.mat[j]].flam; if (fl > 0 && !g.burn[j] && frand() < fl*dt*run) ignite(g, j); }
        if (!g.temp[i]) g.hot.push_back(i);
        g.temp[i] = (uint8_t)(120 + rnd32()%90); showHeat(g, i);
        if (frand() < puffChance) addPuff(P_FIRE, cellPos(g,b,i), {frandS()*8, -8 - 14*frand()}, 0.35f + 0.45f*frand(), 2.2f, 5.f, 0.8f, 0.21f);
        if (frand() < smokeChance) addPuff(P_SMOKE, cellPos(g,b,i), {frandS()*6, -16 - 8*frand()}, 1.4f + 1.4f*frand(), 2, 9, 0.5f, 0.5f);
        if (frand() < puffChance*0.12f) addBit(B_HOT, cellPos(g,b,i), {frandS()*14, -14 - 20*frand()}, 0.8f + frand()*1.2f, 0.7f, WHITE, 0.8f);
        next.push_back(i);
    }
    g.burning.swap(next);
}

// ---------------- floating chunks ----------------
const int ISLAND_MAX = 4000; const size_t MAX_CHUNKS = 40; // bigger pieces stay where they are
bool measure(Chunk& b){ // weight, center and border. false = nothing left
    float m = 0, x = 0, y = 0;
    for (int i = 0; i < b.w*b.h; i++) if (b.mat[i]){ float d = MATS[b.mat[i]].dens; m += d; x += d*(i%b.w + 0.5f); y += d*(i/b.w + 0.5f); }
    if (m <= 0) return false;
    Vector2 nc = {x/m, y/m}, d = nc - b.com, wd = { d.x*b.c - d.y*b.s, d.x*b.s + d.y*b.c };
    b.pos = b.pos + wd; b.vel = b.vel + Vector2{-b.av*wd.y, b.av*wd.x}; b.com = nc; b.mass = m; b.inertia = 0; b.rad = 0; b.edge.clear();
    for (int i = 0; i < b.w*b.h; i++) if (b.mat[i]){
        int cx = i%b.w, cy = i/b.w; Vector2 r = Vector2{cx+0.5f, cy+0.5f} - nc; float r2 = dot(r,r);
        b.inertia += MATS[b.mat[i]].dens*(r2 + 0.17f); b.rad = std::max(b.rad, sqrtf(r2) + 0.75f);
        bool border = cx==0||cy==0||cx==b.w-1||cy==b.h-1; for (int k = 0; k < 4 && !border; k++) border = !b.mat[(cy+DY8[k])*b.w + cx+DX8[k]];
        if (border) b.edge.push_back({cx+0.5f, cy+0.5f});
    }
    return true;
}
void sizeChunk(Chunk& b, int w, int h){ b.w = w; b.h = h; for (auto* v : {&b.mat,&b.hp,&b.burn,&b.temp,&b.tone}) v->assign(w*h, 0); b.pix.assign(w*h, {0,0,0,0}); }
// move one pixel from one grid to another without counting it as destroyed
void moveCell(Grid& from, int i, Grid& to, int j){
    to.mat[j] = from.mat[i]; to.hp[j] = from.hp[i]; to.burn[j] = from.burn[i]; to.temp[j] = from.temp[i]; to.tone[j] = from.tone[i];
    if (to.temp[j]) to.hot.push_back(j); if (to.burn[j]) to.burning.push_back(j);
    paintCell(to, j); clearCell(from, i);
}
void birth(Chunk& b, Vector2 kick){
    b.vel = b.vel + kick + rndDir()*(2 + 3*frand()); b.av += frandS()*0.35f;
    int n = std::min(26, (int)b.edge.size()/3); for (int k = 0; k < n; k++){ Vector2 e = b.edge[rnd32()%b.edge.size()], p = toWorld(b, e.x, e.y); int m = b.mat[(int)e.y*b.w + (int)e.x];
        Color c = MATS[m].col; addBit(B_CHIP, p, norm(p-b.pos)*(6 + 14*frand()) + rndDir()*6, 0.5f + 0.6f*frand(), 0.8f, Color{(unsigned char)(c.r*0.7f),(unsigned char)(c.g*0.7f),(unsigned char)(c.b*0.7f),255}); }
    if (b.mass > 300) jolt(0.12f);
}
void popCells(Grid& g, Chunk* b, const std::vector<int>& cells){ for (int i : cells) destroyCell(g, b, i, {0,0}, 0); }
// after pixels were destroyed: is there a piece that is not connected to anything big anymore?
void findLoosePieces(){
    static std::vector<uint32_t> mark(W*H, 0); static uint32_t id = 1; static std::vector<int> q, todo;
    if (cuts.empty()) return;
    todo.swap(cuts); cuts.clear(); uint32_t first = id + 1; Grid& g = G.map; int work = 0;
    for (size_t k = 0; k < todo.size(); k++){
        if (work > 16000){ cuts.insert(cuts.end(), todo.begin()+k, todo.end()); break; } // continue next time
        int cx = todo[k] % W, cy = todo[k] / W;
        for (int d = 0; d < 8; d++){
            if (!solidW(cx+DX8[d], cy+DY8[d])) continue; int start = (cy+DY8[d])*W + cx+DX8[d]; if (mark[start] >= first) continue;
            id++; q.clear(); q.push_back(start); mark[start] = id; bool big = false, onFire = false;
            for (size_t a = 0; a < q.size() && !big; a++){
                int i = q[a], x = i % W, y = i / W; if (g.burn[i]) onFire = true; if (safeOf(i)){ big = true; break; } // claimed things never fall off
                for (int e = 0; e < 8; e++){ if (!solidW(x+DX8[e], y+DY8[e])) continue; int j = (y+DY8[e])*W + x+DX8[e]; if (mark[j] == id) continue;
                    if (mark[j] >= first){ big = true; break; } // touches a piece we already know is big
                    mark[j] = id; q.push_back(j); }
                if ((int)q.size() > ISLAND_MAX) big = true;
            }
            work += (int)q.size(); if (big || onFire) continue;
            if (q.size() <= 4){ popCells(g, nullptr, q); continue; }
            if (G.chunks.size() >= MAX_CHUNKS) continue;
            int x0 = W, y0 = H, x1 = 0, y1 = 0; for (int i : q){ x0 = std::min(x0, i%W); x1 = std::max(x1, i%W); y0 = std::min(y0, i/W); y1 = std::max(y1, i/W); }
            Chunk b; sizeChunk(b, x1-x0+3, y1-y0+3); b.pos = {x0-1.f, y0-1.f};
            for (int i : q) moveCell(g, i, b, (i/W-y0+1)*b.w + i%W-x0+1);
            measure(b); birth(b, norm(b.pos - Vector2{cx+0.5f, cy+0.5f})*3); G.chunks.push_back(std::move(b));
        }
    }
    todo.clear();
}
// damaged chunks can break into smaller ones
void splitChunks(){
    std::vector<Chunk> born; std::vector<std::vector<int>> parts; std::vector<uint8_t> seen;
    for (size_t k = 0; k < G.chunks.size();){
        Chunk& b = G.chunks[k]; if (!b.changed){ k++; continue; } b.changed = false;
        parts.clear(); seen.assign(b.w*b.h, 0);
        for (int i = 0; i < b.w*b.h; i++){ if (!b.mat[i] || seen[i]) continue;
            parts.emplace_back(); auto& q = parts.back(); q.push_back(i); seen[i] = 1;
            for (size_t a = 0; a < q.size(); a++){ int x = q[a]%b.w, y = q[a]/b.w;
                for (int e = 0; e < 8; e++){ int nx = x+DX8[e], ny = y+DY8[e]; if (nx<0||ny<0||nx>=b.w||ny>=b.h) continue; int j = ny*b.w+nx; if (b.mat[j] && !seen[j]){ seen[j] = 1; q.push_back(j); } } } }
        std::sort(parts.begin(), parts.end(), [](const std::vector<int>& a, const std::vector<int>& c){ return a.size() > c.size(); });
        for (size_t p = 0; p < parts.size(); p++){
            if (parts[p].size() <= 4 || (p > 0 && b.mob.kind)){ popCells(b, &b, parts[p]); continue; } // parts that fall off a monster burst
            if (p == 0) continue;
            Chunk n; sizeChunk(n, b.w, b.h); n.pos = b.pos; n.vel = b.vel; n.com = b.com; n.ang = b.ang; n.av = b.av; n.c = b.c; n.s = b.s;
            for (int i : parts[p]) moveCell(b, i, n, i);
            measure(n); birth(n, norm(n.pos - b.pos)*4); born.push_back(std::move(n));
        }
        b.changed = false;
        if (!measure(b)){ if (b.tex.id) UnloadTexture(b.tex); if (k+1 < G.chunks.size()) G.chunks[k] = std::move(G.chunks.back()); G.chunks.pop_back(); continue; }
        k++;
    }
    for (auto& b : born) G.chunks.push_back(std::move(b));
}
static inline bool blocks(int x, int y){ return solidW(x, y) && !(G.mode == MODE_SURVIVAL && isPlant(G.map.mat[y*W+x])); } // in survival you fly over trees
Vector2 wallNormal(int x, int y){ // points away from the solid side of the map
    float nx = 0, ny = 0; for (int oy = -2; oy <= 2; oy++) for (int ox = -2; ox <= 2; ox++) if (solidW(x+ox, y+oy)){ nx -= ox; ny -= oy; }
    return norm({nx, ny});
}
// stop b from moving into something at point p. n points towards b. o = the other chunk, or null for the map
float collide(Chunk& b, Chunk* o, Vector2 p, Vector2 n){
    Vector2 r = p - b.pos, v = b.vel + Vector2{-b.av*r.y, b.av*r.x}, ro{0,0};
    if (o){ ro = p - o->pos; v = v - o->vel - Vector2{-o->av*ro.y, o->av*ro.x}; }
    float vn = dot(v, n); if (vn >= 0) return 0;
    auto soft = [&](Vector2 d){ float a = r.x*d.y - r.y*d.x, s = 1/b.mass + a*a/b.inertia; if (o){ float e = ro.x*d.y - ro.y*d.x; s += 1/o->mass + e*e/o->inertia; } return s; };
    float j = -1.3f*vn/soft(n); Vector2 t = {-n.y, n.x}; float jt = std::clamp(-dot(v, t)/soft(t), -0.35f*j, 0.35f*j);
    Vector2 J = n*j + t*jt; shove(b, p, J); if (o) shove(*o, p, J*-1.f);
    return -vn;
}
void stepChunks(float dt){
    for (size_t k = 0; k < G.chunks.size(); k++){
        Chunk& b = G.chunks[k]; b.age += dt;
        bool mob = b.mob.kind != 0, ghost = b.mob.kind >= 7; // bosses and void eyes move through everything
        b.vel = b.vel*expf(-0.5f*dt); b.av *= expf(-0.7f*dt); float sp = len(b.vel); if (sp > 150 && !mob) b.vel = b.vel*(150/sp); b.av = std::clamp(b.av, -5.f, 5.f); if (mob){ b.av = 0; b.ang = b.mob.ang; }
        b.pos = b.pos + b.vel*dt; b.ang += b.av*dt; b.c = cosf(b.ang); b.s = sinf(b.ang); if (ghost) continue;
        // against the map and the end of the world
        Vector2 at{0,0}, n{0,0}; int hits = 0;
        for (auto& e : b.edge){ Vector2 p = toWorld(b, e.x, e.y); int x = (int)floorf(p.x), y = (int)floorf(p.y); Vector2 q;
            if (x < 0) q = {1,0}; else if (y < 0) q = {0,1}; else if (x >= W) q = {-1,0}; else if (y >= H) q = {0,-1};
            else if (blocks(x, y)) q = wallNormal(x, y); else continue;
            at = at + p; n = n + q; hits++; }
        if (hits){ at = at*(1.f/hits); n = norm(n); float v = collide(b, nullptr, at, n); b.pos = b.pos + n*(std::min(0.5f, 0.06f + 0.02f*hits)*dt*120);
            if (v > 14){ int c = std::min(12, (int)(v*0.3f)); for (int i = 0; i < c; i++) addBit(B_CHIP, at + rndDir()*2, n*(8 + 18*frand()) + rndDir()*12, 0.4f + 0.5f*frand(), 0.7f, Color{120,118,126,255}); if (b.mass > 150) jolt(std::min(0.25f, v*b.mass*0.00001f)); } }
        // against the other chunks
        for (size_t j = k+1; j < G.chunks.size(); j++){
            Chunk& o = G.chunks[j]; float R = b.rad + o.rad; Vector2 d = b.pos - o.pos; if (dot(d,d) > R*R || o.mob.kind >= 7) continue;
            bool swap = b.edge.size() > o.edge.size(); Chunk &s = swap ? o : b, &l = swap ? b : o; at = {0,0}; hits = 0;
            for (auto& e : s.edge){ Vector2 p = toWorld(s, e.x, e.y); if (chunkCell(l, p) >= 0){ at = at + p; hits++; } }
            if (!hits) continue; at = at*(1.f/hits); n = norm(s.pos - l.pos);
            // direction out of the bigger one, from the pixels around the contact
            { Vector2 c = toLocal(l, at), g{0,0}; int cx = (int)floorf(c.x), cy = (int)floorf(c.y); for (int oy = -3; oy <= 3; oy++) for (int ox = -3; ox <= 3; ox++){ int x = cx+ox, y = cy+oy; if (x>=0&&y>=0&&x<l.w&&y<l.h&&l.mat[y*l.w+x]) g = g - Vector2{(float)ox,(float)oy}; }
              if (len(g) > 2){ g = norm(g); n = norm(n*0.4f + Vector2{g.x*l.c - g.y*l.s, g.x*l.s + g.y*l.c}); } }
            collide(s, &l, at, n); float sum = s.mass + l.mass, out = std::min(0.5f, 0.06f + 0.03f*hits)*dt*120; s.pos = s.pos + n*(out*l.mass/sum); l.pos = l.pos - n*(out*s.mass/sum);
        }
    }
}

// ---------------- the player ----------------
const float PR = 5.4f; // player radius
int solidAround(Vector2 p, float r){ int n = 0; for (int y = (int)floorf(p.y-r); y <= p.y+r; y++) for (int x = (int)floorf(p.x-r); x <= p.x+r; x++){ float dx = x+0.5f-p.x, dy = y+0.5f-p.y; if (dx*dx+dy*dy < r*r && blocks(x,y)) n++; } return n; }
void unstick(){ // old saves can have the player inside rock: move to the closest free place
    if (solidAround(G.pos, PR) < 12) return;
    for (float r = 3; r < W; r += 3) for (int k = 0; k < 24; k++){ float a = k*0.2618f; Vector2 p = G.pos + Vector2{cosf(a), sinf(a)}*r;
        if (p.x > 8 && p.y > 8 && p.x < W-8 && p.y < H-8 && !solidAround(p, PR+1)){ G.pos = p; return; } }
}
void bump(float v, Vector2 n){
    if (A.bumpT > 0) return; A.bumpT = 0.12f; A.squash.v += std::min(9.f, v*0.075f); jolt(std::min(0.22f, v*0.0014f));
    for (int k = 0; k < 7; k++) addBit(B_CHIP, G.pos - n*PR + rndDir()*2, n*(10 + 20*frand()) + rndDir()*16, 0.3f + 0.35f*frand(), 0.7f, Color{140,138,146,255});
}
void playerWalls(){
    Vector2 push{0,0}; float deep = 0; int n = 0;
    for (int y = (int)floorf(G.pos.y-PR); y <= G.pos.y+PR; y++) for (int x = (int)floorf(G.pos.x-PR); x <= G.pos.x+PR; x++){
        if (!blocks(x, y)) continue;
        Vector2 d = G.pos - Vector2{ std::clamp(G.pos.x, (float)x, x+1.f), std::clamp(G.pos.y, (float)y, y+1.f) }; float l = len(d); if (l >= PR) continue;
        n++; if (l > 0.01f){ push = push + d*((PR-l)/l); deep = std::max(deep, PR-l); }
    }
    A.buried = n > 60; if (!n || A.buried) return; // inside solid stuff (you painted over yourself): move slowly, but never get stuck
    Vector2 nn = norm(push); G.pos = G.pos + nn*std::min(deep, 0.8f);
    float v = dot(G.vel, nn); if (v < 0){ if (v < -45) bump(-v, nn); G.vel = G.vel - nn*v; }
}
void playerChunks(float dt){
    const float PM = 420; // how heavy the player is, compared to pixels
    for (auto& b : G.chunks){ if (len(b.pos - G.pos) > b.rad + PR) continue;
        if (b.mob.kind && chunkCell(b, G.pos) >= 0){ // a monster is right on top of you: you slip out to the closest side
            Vector2 o = G.pos - b.pos; o = len(o) < 0.5f ? rndDir() : norm(o); float me = b.mob.kind >= 8 ? 1.f : b.mass/(b.mass + PM); G.pos = G.pos + o*(170*dt*me); b.pos = b.pos - o*(170*dt*(1-me)); float v = dot(G.vel - b.vel, o); if (v < 0) G.vel = G.vel - o*(v*approach(20, dt)); continue; }
        Vector2 push{0,0}, at{0,0}; float deep = 0; int n = 0;
        for (auto& e : b.edge){ Vector2 p = toWorld(b, e.x, e.y), d = G.pos - p; float l = len(d); if (l >= PR+0.5f || l < 0.01f) continue; push = push + d*((PR+0.5f-l)/l); deep = std::max(deep, PR+0.5f-l); at = at + p; n++; }
        if (!n) continue;
        at = at*(1.f/n); Vector2 nn = norm(push), r = at - b.pos; bool boss = b.mob.kind >= 8; float share = boss ? 1.f : b.mass/(b.mass + PM); // nobody pushes a boss around
        G.pos = G.pos + nn*(std::min(deep, 0.9f)*share); b.pos = b.pos - nn*(std::min(deep, 0.9f)*(1-share));
        float v = dot(G.vel - b.vel - Vector2{-b.av*r.y, b.av*r.x}, nn); if (v >= 0) continue;
        float a = r.x*nn.y - r.y*nn.x, j = -1.1f*v/(1/PM + 1/b.mass + a*a/b.inertia); if (v < -45) bump(-v, nn);
        G.vel = G.vel + nn*(j/PM); if (!boss) shove(b, at, nn*-j);
    }
}
void stepPlayer(float dt, Vector2 in){
    float speed = A.buried ? 40.f : 120.f*playerSpeed; Vector2 want = in*speed;
    if (A.fire && len(in) > 0) want = want - Vector2{cosf(A.gun), sinf(A.gun)}*(WEAPONS[G.equipped].recoil*1.5f);
    G.vel = G.vel + (want - G.vel)*approach(14, dt); if (dashT > 0) G.vel = dashDir*430;
    int n = std::max(1, (int)ceilf(len(G.vel)*dt/0.7f));
    for (int k = 0; k < n; k++){ G.pos = G.pos + G.vel*(dt/n); playerWalls(); }
    playerChunks(dt);
    G.pos.x = std::clamp(G.pos.x, 0.f, (float)W); G.pos.y = std::clamp(G.pos.y, 0.f, (float)H);
}

// ---------------- limitless: painting ----------------
void glowNew(int i); // this pixel gives light
void paint(Vector2 wp, bool erase){
    int cx=(int)floorf(wp.x), cy=(int)floorf(wp.y), r=G.brush;
    for (int y=cy-r;y<=cy+r;y++) for (int x=cx-r;x<=cx+r;x++){
        if (x<0||y<0||x>=W||y>=H||(x-cx)*(x-cx)+(y-cy)*(y-cy)>r*r) continue;
        int i=y*W+x; if (safeOf(i) == 2) continue; if (erase){ if (G.map.mat[i]){ clearCell(G.map, i); if (G.mode == MODE_SURVIVAL) markPiece(i); } } else if (G.map.mat[i]!=G.brushMat){ setCell(i, G.brushMat); painted++; if (G.free && G.brushMat == M_CRYSTAL) glowNew(i); }
    }
    if (erase) for (auto& b : G.chunks) if (len(b.pos - wp) < b.rad + r) for (int i = 0; i < b.w*b.h; i++) if (b.mat[i] && len(cellPos(b, &b, i) - wp) <= r){ clearCell(b, i); b.changed = true; }
}

// ---------------- a new world burns into view ----------------
struct WorldReveal { float reveal = 9999; Vector2 at{0,0}; } Clr;
void toastSay(const std::string& s, float time);
void stepReveal(float dt){ if (Clr.reveal < 9999){ Clr.reveal += dt*(260 + Clr.reveal*1.6f); if (Clr.reveal > 1800) Clr.reveal = 9999; } }
void resetEffects(){
    puffs.clear(); bits.clear(); specials.clear(); ripples.clear(); sunR = orbR = beamLen = 0; A = PlayerAnim(); Clr = WorldReveal();
    C.p = G.pos; C.shake = 0; C.want = (TC.on ? 6.f : 5.f)*GetScreenHeight()/1080.f; C.zoom = C.want*1.5f; A.lastGhost = G.pos; A.lastNozzle = G.pos;
    Clr.at = G.pos; Clr.reveal = 0; // the world burns into view
}

// ================ 3. effects ================
Font fUI, fReg, fTitle; Texture2D logoTex;
static inline Color lerpC(Color a, Color b, float t){ return { (unsigned char)(a.r+(b.r-a.r)*t), (unsigned char)(a.g+(b.g-a.g)*t), (unsigned char)(a.b+(b.b-a.b)*t), (unsigned char)(a.a+(b.a-a.a)*t) }; }
static inline Color fade(Color c, float a){ c.a = (unsigned char)(c.a*clamp01(a)); return c; }
void ellipseF(Vector2 c, float rx, float ry, Color col){
    const int N = 24; for (int k=0;k<N;k++){ float a0 = k*6.2832f/N, a1 = (k+1)*6.2832f/N;
        DrawTriangle(c, {c.x+cosf(a1)*rx, c.y+sinf(a1)*ry}, {c.x+cosf(a0)*rx, c.y+sinf(a0)*ry}, col); }
}

// fire colors from cold to white hot. one row per weapon color (orange, blue, pink)
const int NPAL = 9;
const int NPALS = 9; // 0 fire, 1 plasma, 2 inferno, 3 jade, 4 sakura, 5 void, 6 frost, 7 sun, 8 rainbow (its colors move, see renderEffects)
Color PAL[NPALS][NPAL] = {
    {{40,12,26,255},{92,20,30,255},{154,34,26,255},{216,58,16,255},{247,104,18,255},{255,156,32,255},{255,204,66,255},{255,236,142,255},{255,251,228,255}},
    {{12,14,48,255},{18,34,100,255},{20,66,172,255},{26,114,234,255},{48,164,255,255},{104,206,255,255},{164,230,255,255},{212,246,255,255},{246,254,255,255}},
    {{36,8,42,255},{82,12,80,255},{144,18,122,255},{208,28,150,255},{248,56,158,255},{255,108,166,255},{255,164,188,255},{255,214,220,255},{255,246,244,255}},
    {{10,34,22,255},{14,74,38,255},{22,124,52,255},{48,178,66,255},{96,226,86,255},{160,250,118,255},{206,255,160,255},{234,255,206,255},{252,255,242,255}},
    {{70,18,46,255},{132,38,82,255},{194,68,122,255},{236,108,160,255},{255,148,190,255},{255,182,212,255},{255,210,228,255},{255,234,242,255},{255,250,252,255}},
    {{24,10,52,255},{50,20,104,255},{88,36,168,255},{130,58,224,255},{172,96,255,255},{204,144,255,255},{228,188,255,255},{242,220,255,255},{255,250,255,255}},
    {{8,34,60,255},{12,72,108,255},{18,122,156,255},{46,176,198,255},{98,220,226,255},{158,244,240,255},{202,252,250,255},{230,255,255,255},{255,255,255,255}},
    {{92,40,8,255},{156,82,10,255},{212,130,14,255},{248,178,30,255},{255,210,66,255},{255,232,118,255},{255,244,170,255},{255,250,214,255},{255,255,250,255}},
    {{120,40,200,255},{60,80,240,255},{40,170,240,255},{50,220,150,255},{170,240,70,255},{255,226,70,255},{255,160,70,255},{255,130,170,255},{255,255,255,255}},
};
int firePal[2] = {1, 2}; // the fire picture has 3 channels: normal fire, and two more colors that change with the weapon
const float PSTEP[NPAL] = {0.05f, 0.11f, 0.19f, 0.30f, 0.44f, 0.62f, 0.86f, 1.18f, 1.64f}; // how much heat each color needs
Color hotColor(float t, int pal){ return PAL[pal][std::clamp((int)(t*NPAL), 0, NPAL-1)]; } // t: 0..1

// the fire: all puffs are added up in a small picture (one dot = one world pixel), then heat becomes color bands
const char* FLAME_FS = R"(
in vec2 fragTexCoord; in vec4 fragColor; out vec4 finalColor;
uniform sampler2D texture0; uniform vec2 org; uniform float dens; uniform float time; uniform vec3 Q1[9]; uniform vec3 Q2[9];
float h21(vec2 p){ p = fract(p*vec2(123.34, 456.21)); p += dot(p, p+45.32); return fract(p.x*p.y); }
float vn(vec2 p){ vec2 i = floor(p), f = fract(p); f = f*f*(3.0-2.0*f); return mix(mix(h21(i), h21(i+vec2(1,0)), f.x), mix(h21(i+vec2(0,1)), h21(i+vec2(1,1)), f.x), f.y); }
void main(){
    vec3 h = texture(texture0, fragTexCoord).rgb; float s = h.r+h.g+h.b;
    if (s < 0.03) discard;
    vec2 w = org + floor(vec2(fragTexCoord.x, 1.0-fragTexCoord.y)*vec2(textureSize(texture0, 0)))/dens;
    float n = 0.6*vn(w*0.15 + vec2(time*2.0, -time*3.6)) + 0.4*vn(w*0.42 + vec2(-time*4.2, time*2.4));
    float v = 2.0*(1.0 - exp(-s*0.62))*(0.58 + 0.74*n + 0.13*h21(w + floor(time*15.0)*7.0)); // very hot places are squeezed, so they keep some color
    int b = -1; for (int i = 0; i < 9; i++) if (v > STEPS[i]) b = i;
    if (b < 0) discard;
    vec3 c = (h.r*P0[b] + h.g*Q1[b] + h.b*Q2[b])/s;
    finalColor = vec4(c, b == 0 ? 0.55 : (b == 1 ? 0.88 : 1.0));
}
)";
// solid pixels: small bevel, light from the player and from the fire, and glowing heat
const char* TERRAIN_FS = R"(
in vec2 fragTexCoord; in vec4 fragColor; out vec4 finalColor;
uniform sampler2D texture0; uniform sampler2D lightTex;
uniform vec2 res; uniform vec2 lamp; uniform float time; uniform vec3 reveal;
bool solid(vec2 o){ return texture(texture0, fragTexCoord + o/vec2(textureSize(texture0, 0))).a > 0.002; }
void main(){
    vec4 c = texture(texture0, fragTexCoord); if (c.a < 0.002) discard;
    float t = (c.a*255.0 - 1.0)/254.0; vec2 cell = floor(fragTexCoord*vec2(textureSize(texture0, 0)));
    vec3 burnIn = vec3(0.0);
    if (fragColor.r > 0.5 && reveal.z < 9000.0){ float d = distance(cell, reveal.xy) + 14.0*fract(sin(dot(cell, vec2(12.99, 78.23)))*43758.5); if (d > reveal.z) discard; burnIn = vec3(1.0, 0.45, 0.1)*smoothstep(60.0, 0.0, reveal.z - d); }
    float e = 1.0; if (!solid(vec2(0,-1))) e += 0.26; else if (!solid(vec2(-1,0))) e += 0.12; if (!solid(vec2(0,1))) e -= 0.24; else if (!solid(vec2(1,0))) e -= 0.12;
    float far = distance(gl_FragCoord.xy, lamp)/res.x;
    vec3 fire = texture(lightTex, gl_FragCoord.xy/res).rgb; fire = fire/(1.0 + fire*1.35);
    vec3 col = c.rgb*e*(mix(1.12, 0.36, smoothstep(0.04, 0.62, far)) + fire*1.75) + fire*0.05;
    float f = t*(0.93 + 0.07*sin(time*9.0 + cell.x*1.7 + cell.y*2.3));
    int b = int(clamp(f*9.0, 0.0, 8.0));
    if (f > 0.07) col = mix(col, P0[b]*(e*0.35 + 0.65), clamp(f*1.75 - 0.05, 0.0, 0.95));
    finalColor = vec4(col + burnIn, 1.0);
}
)";
struct Effects {
    RenderTexture2D flame{}, light{}; int sw = 0, sh = 0;
    Shader flameS{}, terrainS{}; int fOrg, fDens, fTime, tLight, tRes, tLamp, tTime, tReveal;
    Texture2D soft{}, smoke{};
    Camera2D cam{}; Rectangle view{};     // camera and visible part of the world for this frame
    float dens = 1; Vector2 org{0,0}; int tw = 1, th = 1; // the part of the flame picture in use
} FX;

RenderTexture2D floatTarget(int w, int h, int filter){ // a picture that can store values brighter than white
    RenderTexture2D t{}; t.id = rlLoadFramebuffer();
    if (t.id){
        rlEnableFramebuffer(t.id);
        t.texture = { rlLoadTexture(nullptr, w, h, RL_PIXELFORMAT_UNCOMPRESSED_R16G16B16A16, 1), w, h, 1, PIXELFORMAT_UNCOMPRESSED_R16G16B16A16 };
        rlFramebufferAttach(t.id, t.texture.id, RL_ATTACHMENT_COLOR_CHANNEL0, RL_ATTACHMENT_TEXTURE2D, 0);
        bool ok = t.texture.id && rlFramebufferComplete(t.id); rlDisableFramebuffer();
        if (!ok){ rlUnloadTexture(t.texture.id); rlUnloadFramebuffer(t.id); t = LoadRenderTexture(w, h); }
    } else t = LoadRenderTexture(w, h);
    SetTextureFilter(t.texture, filter); SetTextureWrap(t.texture, TEXTURE_WRAP_CLAMP); return t;
}
std::string shaderHead(){ // the fire colors, for every shader
    std::string head = PHONE ? "#version 300 es\nprecision highp float; precision highp int; precision highp sampler2D;\n" : "#version 330\n";
    for (int p = 0; p < 3; p++){ head += TextFormat("const vec3 P%d[9] = vec3[9](", p); for (int k = 0; k < NPAL; k++) head += TextFormat("%svec3(%.4f,%.4f,%.4f)", k ? "," : "", PAL[p][k].r/255.f, PAL[p][k].g/255.f, PAL[p][k].b/255.f); head += ");\n"; }
    head += "const float STEPS[9] = float[9]("; for (int k = 0; k < NPAL; k++) head += TextFormat("%s%.3f", k ? "," : "", PSTEP[k]); head += ");\n"; return head;
}
void freeEarthShaders();
void fireShaders(){ // again when a mod changes the fire
    if (FX.flameS.id){ UnloadShader(FX.flameS); UnloadShader(FX.terrainS); freeEarthShaders(); }
    std::string head = shaderHead(); FX.flameS = LoadShaderFromMemory(nullptr, (head + FLAME_FS).c_str()); FX.terrainS = LoadShaderFromMemory(nullptr, (head + TERRAIN_FS).c_str());
    FX.fOrg = GetShaderLocation(FX.flameS, "org"); FX.fDens = GetShaderLocation(FX.flameS, "dens"); FX.fTime = GetShaderLocation(FX.flameS, "time");
    FX.tLight = GetShaderLocation(FX.terrainS, "lightTex"); FX.tRes = GetShaderLocation(FX.terrainS, "res"); FX.tLamp = GetShaderLocation(FX.terrainS, "lamp"); FX.tTime = GetShaderLocation(FX.terrainS, "time"); FX.tReveal = GetShaderLocation(FX.terrainS, "reveal");
}
void initEffects(){
    fireShaders();
    auto make = [](int w, int h, auto f, int filter){ std::vector<Color> px(w*h); for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) px[y*w+x] = f(x, y);
        Image im = { px.data(), w, h, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8 }; Texture2D t = LoadTextureFromImage(im); SetTextureFilter(t, filter); SetTextureWrap(t, TEXTURE_WRAP_CLAMP); return t; };
    // a soft round spot
    FX.soft = make(64, 64, [](int x, int y){ float dx = (x-31.5f)/31.5f, dy = (y-31.5f)/31.5f, q = std::max(0.f, 1 - dx*dx - dy*dy); unsigned char v = (unsigned char)(255*q*q); return Color{v,v,v,v}; }, TEXTURE_FILTER_BILINEAR);
    // four lumpy pixel clouds side by side
    FX.smoke = make(64, 16, [](int x, int y){ int f = x/16; float dx = (x%16-7.5f)/7.5f, dy = (y-7.5f)/7.5f, d = sqrtf(dx*dx+dy*dy) + (vnoise(x*0.45f, y*0.45f, 40+f)-0.5f)*0.55f; return Color{255,255,255,(unsigned char)(d < 0.62f ? 255 : (d < 0.86f ? 130 : 0))}; }, TEXTURE_FILTER_POINT);
    // pixel coin
}
void ensureTargets(){
    int sw = GetScreenWidth(), sh = GetScreenHeight(); if (sw == FX.sw && sh == FX.sh) return;
    if (FX.flame.id){ UnloadRenderTexture(FX.flame); UnloadRenderTexture(FX.light); }
    if (FX.sh){ float k = sh/(float)FX.sh; C.zoom *= k; C.want *= k; } // same view after f11
    FX.sw = sw; FX.sh = sh; FX.flame = floatTarget(sw/2+16, sh/2+16, TEXTURE_FILTER_POINT); FX.light = floatTarget(std::max(16,sw/8), std::max(16,sh/8), TEXTURE_FILTER_BILINEAR);
}
void updateCam(){
    int sw = GetScreenWidth(), sh = GetScreenHeight(); float s = C.shake*C.shake*sh*0.028f;
    FX.cam = { {sw/2.f + (vnoise(gameTime*27, 1.5f, 31)-0.5f)*2*s, sh/2.f + (vnoise(gameTime*27, 8.5f, 32)-0.5f)*2*s}, C.p, 0, C.zoom };
    Vector2 a = GetScreenToWorld2D({0,0}, FX.cam), b = GetScreenToWorld2D({(float)sw,(float)sh}, FX.cam); FX.view = { a.x, a.y, b.x-a.x, b.y-a.y }; C.half = { FX.view.width/2, FX.view.height/2 };
}
static inline bool inView(Vector2 p, float r){ return p.x > FX.view.x-r && p.y > FX.view.y-r && p.x < FX.view.x+FX.view.width+r && p.y < FX.view.y+FX.view.height+r; }

// send only the changed pixels of a grid to the gpu
void uploadGrid(Grid& g){
    if (!g.tex.id){ Image im = { g.pix.data(), g.w, g.h, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8 }; g.tex = LoadTextureFromImage(im); SetTextureFilter(g.tex, TEXTURE_FILTER_POINT); SetTextureWrap(g.tex, TEXTURE_WRAP_CLAMP); }
    else if (g.x1 >= g.x0){
        static std::vector<Color> tmp; int w = g.x1-g.x0+1, h = g.y1-g.y0+1; tmp.resize((size_t)w*h);
        for (int y = 0; y < h; y++) memcpy(&tmp[(size_t)y*w], &g.pix[(size_t)(g.y0+y)*g.w + g.x0], w*sizeof(Color));
        UpdateTextureRec(g.tex, {(float)g.x0,(float)g.y0,(float)w,(float)h}, tmp.data());
    }
    g.x0 = g.y0 = 1<<30; g.x1 = g.y1 = -1;
}
// how bright a puff is right now. free flying fire keeps a fixed look, fire that piles up at a wall adds up to white
float puffHeat(const Puff& p){
    float q = p.age/p.life, f = 1-q;
    if (p.kind == P_FIRE) return p.amp*f*std::min(1.f, q*7);
    if (p.kind != P_FLAME) return 0; if (WEAPONS[p.wep].kind >= K_SWORD) return p.amp*powf(f, 0.62f)*std::min(1.f, 0.4f + q*6);
    const Weapon& w = WEAPONS[p.wep]; float e = expf(-p.drag*p.age), side = w.range*(1-e)/(1-expf(-p.drag*w.life))*w.spread/p.r;
    return p.amp*e/p.r*sqrtf(1 + side*side*1.2f)*powf(f, 0.62f)*1.35f*w.shine;
}
void softSpot(Vector2 p, float rx, float ry, float deg, Color c){ DrawTexturePro(FX.soft, {0,0,64,64}, {p.x, p.y, rx*2, ry*2}, {rx, ry}, deg, c); }
void addBlend(){ rlSetBlendFactors(1 /*GL_ONE*/, 1 /*GL_ONE*/, 0x8006 /*GL_FUNC_ADD*/); BeginBlendMode(BLEND_CUSTOM); }

// draw the fire and the light map. call this before BeginDrawing
void renderEffects(){
    ensureTargets(); updateCam();
    uploadGrid(G.map); for (auto& b : G.chunks) uploadGrid(b); if (G.mode == MODE_SURVIVAL) uploadGround();
    float z = C.zoom*1080/FX.sh, d = z >= 8 ? 2.f : (z >= 2.4f ? 1.f : (z >= 1.2f ? 0.5f : 0.25f)); while (C.zoom/d < 2.05f) d *= 0.5f; // one fire dot is always a few screen dots big
    FX.dens = d; FX.org = { floorf(FX.view.x*d)/d, floorf(FX.view.y*d)/d };
    FX.tw = std::min(FX.flame.texture.width, (int)ceilf((FX.view.x+FX.view.width-FX.org.x)*d)+1); FX.th = std::min(FX.flame.texture.height, (int)ceilf((FX.view.y+FX.view.height-FX.org.y)*d)+1);
    for (int k = 0; k < NPAL-1; k++){ Color c = ColorFromHSV(fmodf(gameTime*150 + k*42, 360), 0.85f - k*0.06f, 0.55f + 0.45f*std::min(1.f, k/3.f)); PAL[8][k] = c; } // the rainbow moves
    { bool used[NPALS] = {}; for (auto& p : puffs) if (p.kind == P_FLAME || p.kind == P_FIRE) used[p.pal] = true; for (int c = 1; c < NPALS; c++) if (used[c] && firePal[0] != c && firePal[1] != c){ if (!used[firePal[0]]) firePal[0] = c; else firePal[1] = c; } }
    BeginTextureMode(FX.flame); ClearBackground(BLANK); addBlend();
    for (auto& p : puffs){
        float a = puffHeat(p); if (a <= 0.002f || !inView(p.p, p.r*2)) continue;
        unsigned char v = (unsigned char)std::min(255.f, a*255 + 0.5f); float sp = len(p.v), st = 1 + std::min(0.9f, sp*0.0026f), r = p.r*d*1.2f; // fast puffs are longer
        softSpot((p.p-FX.org)*d, r*st, r/sqrtf(st), atan2f(p.v.y, p.v.x)*RAD2DEG, Color{ (unsigned char)(p.pal == 0 ? v : 0), (unsigned char)(p.pal && p.pal == firePal[0] ? v : 0), (unsigned char)(p.pal && p.pal != firePal[0] ? v : 0), v });
    }
    EndBlendMode(); EndTextureMode();
    // light map: big soft spots, very small picture
    Camera2D lc = FX.cam; float s = FX.light.texture.width/(float)FX.sw; lc.offset = lc.offset*s; lc.zoom *= s;
    BeginTextureMode(FX.light); ClearBackground(BLANK); BeginMode2D(lc); addBlend();
    auto glow = [](Vector2 p, float r, Color c, float k){ if (inView(p, r)) softSpot(p, r, r, 0, Color{(unsigned char)std::min(255.f,c.r*k),(unsigned char)std::min(255.f,c.g*k),(unsigned char)std::min(255.f,c.b*k),255}); };
    for (auto& p : puffs){ float a = puffHeat(p); if (a <= 0.004f) continue; glow(p.p, p.r*2.4f + 20, PAL[p.pal][p.kind == P_FIRE ? 4 : 5], std::min(0.3f, a*p.r*0.016f)); }
    { size_t st = 1 + bits.size()/500; for (size_t k = 0; k < bits.size(); k += st) if (bits[k].kind == B_HOT) glow(bits[k].p, 11, PAL[bits[k].pal][4], 0.035f*st*(1-bits[k].age/bits[k].life)); }
    { auto& h = G.map.hot; size_t st = 1 + h.size()/300; for (size_t k = 0; k < h.size(); k += st){ float t = G.map.temp[h[k]]/255.f; glow({h[k]%W+0.5f, h[k]/W+0.5f}, 15, PAL[0][4], 0.022f*st*t*t); } }
    EndBlendMode(); EndMode2D(); EndTextureMode();
}

// ---------------- draw the world ----------------
void star4(Vector2 p, float s, Color c){ // little pixel sparkle
    DrawRectangleRec({p.x-s, p.y-s*0.18f, s*2, s*0.36f}, c); DrawRectangleRec({p.x-s*0.18f, p.y-s, s*0.36f, s*2}, c); DrawRectangleRec({p.x-s*0.42f, p.y-s*0.42f, s*0.84f, s*0.84f}, c);
}
void drawStars(){ // three layers that move at different speeds
    const float move[3] = {0.25f, 0.45f, 0.7f};
    for (int l = 0; l < 3; l++){
        Vector2 o = C.p*(1-move[l]); const float T = 46; int x0 = (int)floorf((FX.view.x-o.x)/T), x1 = (int)floorf((FX.view.x+FX.view.width-o.x)/T), y0 = (int)floorf((FX.view.y-o.y)/T), y1 = (int)floorf((FX.view.y+FX.view.height-o.y)/T);
        for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++){ uint32_t h = hash32(x*7919u ^ hash32(y*104729u + l*31)); if (h % 3 == 0) continue;
            Vector2 p = { o.x + (x + (h>>8&255)/256.f)*T, o.y + (y + (h>>16&255)/256.f)*T }; float tw = 0.65f + 0.35f*sinf(gameTime*(0.8f + (h&7)*0.3f) + h%100), s = 0.3f + 0.22f*l;
            DrawRectangleRec({p.x, p.y, s, s}, Color{170,176,226,(unsigned char)((70+50*l)*tw)}); }
    }
}
void drawGems(){ // twinkling pixels
    for (size_t k = 0; k < gems.size();){
        int i = gems[k], m = G.map.mat[i]; if (m != M_SHINY && m != M_CRYSTAL && m != M_ORE && !(m >= M_COPPER && m <= M_TITAN) && m != M_OBSIDIAN && m != M_CHEST){ gems[k] = gems.back(); gems.pop_back(); continue; } k++;
        Vector2 p = {i%W+0.5f, i/W+0.5f}; if (!inView(p, 3) || Clr.reveal < 9000) continue;
        float t = gameTime*0.32f + (hash32(i)&1023)/1024.f; t -= floorf(t); if (t > 0.14f) continue; float s = sinf(t/0.14f*3.1416f);
        star4(p, (m == M_ORE || m == M_COPPER || m == M_IRON || m == M_OBSIDIAN ? 1.0f : 1.9f)*s, m == M_CRYSTAL || m == M_OBSIDIAN ? Color{240,205,255,235} : (m == M_TITAN ? Color{215,245,255,235} : Color{255,250,215,235}));
    }
}
void drawGrids(){
    BeginShaderMode(FX.terrainS);
    float res[2] = {(float)FX.sw, (float)FX.sh}; Vector2 l = GetWorldToScreen2D(G.pos, FX.cam); float lamp[2] = {l.x, FX.sh - l.y}, rev[3] = {Clr.at.x, Clr.at.y, Clr.reveal};
    SetShaderValue(FX.terrainS, FX.tRes, res, SHADER_UNIFORM_VEC2); SetShaderValue(FX.terrainS, FX.tLamp, lamp, SHADER_UNIFORM_VEC2); SetShaderValue(FX.terrainS, FX.tTime, &gameTime, SHADER_UNIFORM_FLOAT); SetShaderValue(FX.terrainS, FX.tReveal, rev, SHADER_UNIFORM_VEC3);
    SetShaderValueTexture(FX.terrainS, FX.tLight, FX.light.texture);
    DrawTexture(G.map.tex, 0, 0, WHITE);
    for (auto& b : G.chunks) if (inView(b.pos, b.rad+2)) DrawTexturePro(b.tex, {0,0,(float)b.w,(float)b.h}, {b.pos.x, b.pos.y, (float)b.w, (float)b.h}, b.com, b.ang*RAD2DEG, Color{0,255,255,255});
    EndShaderMode(); drawGems();
}
void drawFlames(){
    for (auto& p : puffs){ if ((p.kind != P_SMOKE && p.kind != P_STEAM) || !inView(p.p, p.r)) continue;
        float q = p.age/p.life, a = p.amp*std::min(1.f, q*6)*(1-q); int f = (int)p.seed & 3; Color c = p.kind == P_SMOKE ? lerpC(Color{70,58,60,255}, Color{40,40,50,255}, q) : Color{206,226,240,255};
        DrawTexturePro(FX.smoke, {f*16.f,0,16,16}, {p.p.x-p.r, p.p.y-p.r, p.r*2, p.r*2}, {0,0}, 0, fade(c, a)); }
    BeginShaderMode(FX.flameS); float o[2] = {FX.org.x, FX.org.y};
    SetShaderValue(FX.flameS, FX.fOrg, o, SHADER_UNIFORM_VEC2); SetShaderValue(FX.flameS, FX.fDens, &FX.dens, SHADER_UNIFORM_FLOAT); SetShaderValue(FX.flameS, FX.fTime, &gameTime, SHADER_UNIFORM_FLOAT);
    static int lQ[2] = {GetShaderLocation(FX.flameS, "Q1"), GetShaderLocation(FX.flameS, "Q2")}; for (int s = 0; s < 2; s++){ float q[NPAL*3]; for (int k = 0; k < NPAL; k++){ Color c = PAL[firePal[s]][k]; q[k*3] = c.r/255.f; q[k*3+1] = c.g/255.f; q[k*3+2] = c.b/255.f; } SetShaderValueV(FX.flameS, lQ[s], q, SHADER_UNIFORM_VEC3, NPAL); }
    DrawTexturePro(FX.flame.texture, {0, (float)FX.flame.texture.height-FX.th, (float)FX.tw, -(float)FX.th}, {FX.org.x, FX.org.y, FX.tw/FX.dens, FX.th/FX.dens}, {0,0}, 0, WHITE);
    EndShaderMode();
}
void drawBits(){
    for (auto& b : bits){
        if (!inView(b.p, 3)) continue; float q = b.age/b.life, s = b.size; Color c = b.c;
        switch (b.kind){
            case B_HOT: { float t = b.heat*powf(1-q, 0.8f); c = hotColor(0.12f + t*0.88f, b.pal); if (t < 0.12f) c.a = (unsigned char)(255*t/0.12f); break; } // cools down from white to dark red
            case B_SPARK: { Color h = b.heat > 0 ? hotColor(1 - q*0.7f, b.pal) : c; DrawLineEx(b.p, b.p - b.v*0.022f, s, fade(h, 1-q*q)); continue; }
            case B_LOOT: DrawLineEx(b.p, b.p - b.v*0.03f, s*0.6f, fade(c, 0.35f)); DrawRectangleRec({b.p.x-s/2, b.p.y-s/2, s, s}, c); DrawRectangleRec({b.p.x-s/2, b.p.y-s/2, s*0.5f, s*0.5f}, Color{255,255,255,200}); continue;
            default: c.a = (unsigned char)(c.a*std::min(1.f, (1-q)*2.2f));
        }
        DrawRectangleRec({b.p.x-s/2, b.p.y-s/2, s, s}, c);
    }
}

// ---------------- draw the player ----------------
// draws a weapon anywhere: in the hands of the player, or as a picture in a menu (icon)
void drawGunAt(int w, Vector2 c, float ang, float pop, bool backOnly, bool icon){
    float t = icon ? (float)GetTime() : gameTime, deg = ang*RAD2DEG, firing = icon ? 0.f : A.firing; bool flip = cosf(ang) < 0;
    float hot = icon ? 0 : clamp01(std::max(G.heat*1.1f - 0.1f, firing*0.35f)); Color out = {24,22,32,255}, steel = {92,100,122,255}, dark = {54,58,74,255}, muz = lerpC(Color{124,128,146,255}, Color{255,110,40,255}, hot), fl = WEAPONS[w].flame;
    auto R = [](float x, float y, float ww, float hh, Color col){ DrawRectangleRec({x,y,ww,hh}, col); };
    auto B = [&](float x, float y, float ww, float hh, Color col){ R(x-0.45f, y-0.45f, ww+0.9f, hh+0.9f, out); R(x, y, ww, hh, col); R(x, y, ww, hh*0.3f, Color{255,255,255,46}); };
    auto pixDiscAt = [&](float x, float y, float r, Color col){ int n = (int)ceilf(r); for (int q = -n; q < n; q++){ float ww = sqrtf(std::max(0.f, r*r - (q+0.5f)*(q+0.5f))); if (ww > 0.3f) R(x - ww, y + q, 2*ww, 1.05f, col); } };
    rlDrawRenderBatchActive(); rlDisableBackfaceCulling(); // mirrored drawing would be culled
    rlPushMatrix(); rlTranslatef(c.x, c.y, 0); rlRotatef(deg, 0, 0, 1); rlScalef(pop, flip ? -pop : pop, 1);
    if (backOnly){ // fuel tank on the back
        const int kd = WEAPONS[w].kind; if (w > WP_SPRAY && (kd == K_FLAME || kd == K_SHOTGUN || kd == K_NAPALM || kd == K_TORNADO || w == WP_PHOENIX || w == WP_MINIGUN)){ float sway = std::clamp(-A.tilt.x*1.5f, -1.f, 1.f); Color tank = w == WP_CLASSIC ? Color{206,52,44,255} : (w == WP_INDUSTRIAL ? Color{232,166,34,255} : (w == WP_PLASMA ? Color{52,132,214,255} : (w == WP_INFERNO ? Color{150,34,128,255} : (w == WP_SHOTGUN ? Color{150,40,30,255} : (w == WP_NAPALM ? Color{96,120,52,255} : (w == WP_TORNADO ? Color{60,170,190,255} : lerpC(fl, Color{40,30,50,255}, 0.28f))))))); if (w == WP_RAINBOW) tank = hotColor(0.35f, 8); float hh = WEAPONS[w].tier >= 2 ? 7.4f : 6.f;
            B(-9.4f + sway, -hh/2 - 1.4f, 4.4f, hh, tank); R(-8.9f + sway, -hh/2 - 0.6f, 1.0f, hh - 1.8f, Color{255,255,255,70}); B(-8.2f + sway, -hh/2 - 2.6f, 2.0f, 1.0f, steel);
            if (WEAPONS[w].tier >= 3) R(-7.2f + sway, -1.6f, 1.2f, 1.2f, fade(WHITE, 0.55f + 0.45f*sinf(t*6))); }
    } else {
        if (!icon) rlTranslatef(-A.kick.x, firing*0.18f*sinf(t*70), 0);
        switch (w){
            case WP_LIGHTER: B(6.2f, -1.7f, 2.6f, 3.6f, Color{186,192,206,255}); R(6.2f, -0.6f, 2.6f, 0.4f, Color{120,126,140,255}); B(8.5f, -1.0f, 0.9f, 1.8f, muz); break;
            case WP_CLASSIC: B(3.4f, -1.4f, 5.6f, 2.8f, dark); R(4.3f, -0.4f, 3.4f, 0.9f, fl); B(9.2f, -0.8f, 3.2f, 1.6f, steel); B(12.0f, -1.25f, 1.6f, 2.5f, muz); break;
            case WP_INDUSTRIAL: B(3.0f, -1.9f, 6.6f, 3.8f, Color{214,150,30,255}); for (int k = 0; k < 3; k++) R(3.8f + k*2, -1.9f, 0.9f, 3.8f, out); B(9.6f, -1.8f, 3.4f, 1.4f, steel); B(9.6f, 0.4f, 3.4f, 1.4f, steel); B(12.8f, -2.2f, 1.8f, 4.4f, muz); break;
            case WP_PLASMA: B(3.0f, -1.5f, 6.2f, 3.0f, Color{214,224,240,255}); R(4.0f, -0.35f, 4.2f, 0.8f, Color{40,120,220,255}); B(9.2f, -0.7f, 5.2f, 1.4f, Color{70,96,150,255});
                for (int k = 0; k < 3; k++){ float g = 0.5f + 0.5f*sinf(t*(8 + 16*firing) - k*1.3f); B(9.8f + k*1.6f, -1.4f, 0.7f, 2.8f, lerpC(Color{40,110,220,255}, Color{190,240,255,255}, g)); } break;
            case WP_SHOTGUN: B(2.6f, -1.2f, 4.8f, 3.0f, Color{122,70,34,255}); B(7.0f, -1.9f, 6.4f, 1.6f, steel); B(7.0f, 0.2f, 6.4f, 1.6f, steel); B(8.4f, -2.2f, 2.4f, 4.4f, Color{150,40,30,255}); B(13.0f, -2.3f, 1.2f, 4.6f, muz); break; // two barrels
            case WP_SWORD: B(3.0f, -0.8f, 4.4f, 1.8f, Color{96,52,30,255}); B(7.4f, -3.0f, 1.5f, 6.2f, Color{232,176,60,255});
                if (icon) for (int k = 0; k < 6; k++){ float g = 0.35f + 0.2f*sinf(t*9 - k*0.9f), hh = 3.4f - k*0.42f; R(9 + k*1.5f, 0.1f - hh/2, 1.6f, hh, hotColor(0.52f + g*0.3f, 0)); R(9 + k*1.5f, 0.1f - hh*0.2f, 1.6f, hh*0.4f, hotColor(0.93f, 0)); }
                else if (bladeLen > 10) for (float x = 9; x < bladeLen; x += 1){ float q = (x-9)/(bladeLen-9), hh = (4.4f + 0.9f*sinf(t*31 - x*0.8f) + 0.6f*sinf(t*47 + x*1.7f))*(q > 0.8f ? 1 - (q-0.8f)*3.6f : 1); R(x, 0.1f - hh/2, 1.1f, hh, hotColor(0.50f, 0)); R(x, 0.1f - hh*0.34f, 1.1f, hh*0.68f, hotColor(0.72f, 0)); R(x, 0.1f - hh*0.16f, 1.1f, hh*0.32f, hotColor(0.97f, 0)); } break;
            case WP_NAPALM: B(2.8f, -1.6f, 5.0f, 3.2f, Color{84,104,48,255}); B(7.8f, -2.5f, 3.4f, 5.0f, Color{112,136,62,255}); R(8.8f, -1.6f, 1.2f, 3.2f, lerpC(Color{220,70,20,255}, Color{255,200,80,255}, 0.5f + 0.5f*sinf(t*5))); B(11.2f, -2.0f, 3.0f, 4.0f, dark); B(13.8f, -2.4f, 1.0f, 4.8f, muz); break; // a drum full of sticky fire
            case WP_TORNADO: B(2.8f, -1.6f, 5.2f, 3.2f, Color{206,226,232,255}); for (int k = 0; k < 4; k++){ float g = 0.5f + 0.5f*sinf(t*(7 + 18*firing) + k*1.6f), hh = 2.2f + k*1.3f; B(8.2f + k*1.7f, -hh/2, 1.2f, hh, lerpC(Color{40,120,190,255}, Color{170,240,255,255}, g)); } break; // a funnel
            case WP_PHOENIX: B(2.6f, -1.7f, 6.0f, 3.4f, Color{200,60,24,255}); R(3.8f, -0.5f, 3.6f, 1.0f, Color{255,214,90,255}); B(8.6f, -2.2f, 4.0f, 4.4f, Color{244,150,34,255}); B(12.6f, -1.5f, 2.2f, 1.4f, Color{255,214,90,255}); B(12.6f, 0.4f, 1.5f, 1.2f, Color{255,190,60,255}); R(10.0f, -1.4f, 1.1f, 1.1f, out); for (int k = 0; k < 3; k++) R(8.6f - k*1.3f, -3.4f + k*0.3f, 1.0f, 1.3f, hotColor(0.6f + 0.2f*sinf(t*8 + k), 0)); break; // the head of a bird
            case WP_TORCH: B(3.4f, -0.8f, 7.0f, 1.8f, Color{122,74,36,255}); B(9.8f, -1.8f, 3.0f, 3.8f, Color{212,190,150,255}); R(10.4f, -1.2f, 0.8f, 2.6f, Color{150,120,84,255}); for (int k = 0; k < 4; k++){ float hh = 3.6f - k*0.7f + 0.5f*sinf(t*13 + k); R(12.4f + k*1.0f, 0.1f - hh/2, 1.1f, hh, hotColor(0.5f + k*0.12f, 0)); } break;
            case WP_SPRAY: B(4.0f, -1.8f, 6.4f, 3.8f, Color{70,150,210,255}); R(5.2f, -1.8f, 1.6f, 3.8f, Color{255,220,80,255}); B(10.3f, -1.2f, 1.3f, 2.6f, steel); B(11.5f, -0.7f, 1.2f, 1.4f, Color{240,240,248,255}); break;
            case WP_BOW: for (int k = -4; k <= 4; k++) B(10.2f - k*k*0.26f, k*1.35f - 0.6f, 1.5f, 1.5f, abs(k) == 4 ? Color{240,190,80,255} : Color{226,216,194,255}); R(5.8f, -5.6f, 0.4f, 11.4f, Color{250,240,220,200}); if (icon || shotWait <= 0.12f){ R(4.6f, -0.3f, 8.6f, 0.8f, Color{150,96,50,255}); R(12.6f, -0.9f, 2.0f, 2.0f, hotColor(0.7f + 0.15f*sinf(t*12), 0)); } break;
            case WP_SAKURA: B(3.0f, -1.6f, 5.8f, 3.2f, Color{150,72,78,255}); R(4.0f, -0.4f, 3.8f, 0.8f, Color{255,200,222,255}); for (int k = 0; k < 4; k++){ float hh = 2.2f + k*1.2f; B(8.8f + k*1.3f, -hh/2, 1.1f, hh, k%2 ? Color{255,176,206,255} : Color{246,128,174,255}); } R(5.2f, -2.6f, 1.2f, 1.2f, Color{255,190,216,255}); break;
            case WP_DISC: for (int k = 0; k < 7; k++){ B(6.0f + k*0.9f, -4.6f + k*0.9f, 2.2f, 1.6f, k < 2 ? Color{255,190,60,255} : Color{206,84,40,255}); B(6.0f + k*0.9f, 3.4f - k*0.9f, 2.2f, 1.6f, k < 2 ? Color{255,190,60,255} : Color{230,110,46,255}); } break;
            case WP_FIREWORK: B(2.8f, -1.7f, 5.0f, 3.4f, Color{60,60,110,255}); B(7.8f, -2.3f, 6.0f, 4.6f, Color{230,60,80,255}); for (int k = 0; k < 3; k++) R(8.6f + k*1.9f, -2.3f, 0.9f, 4.6f, Color{255,240,220,255}); B(13.7f, -1.4f, 1.6f, 2.8f, Color{255,214,80,255}); break;
            case WP_HAMMER: B(2.6f, -0.7f, 8.0f, 1.6f, Color{128,56,36,255}); B(10.0f, -4.8f, 4.6f, 9.8f, Color{70,62,74,255}); for (int k = 0; k < 3; k++) R(10.8f + k*1.2f, -3.8f + k*2.4f, 1.0f, 2.6f, hotColor(0.45f + 0.2f*sinf(t*4 + k), 0)); R(10.0f, -0.6f, 4.6f, 0.7f, hotColor(0.62f, 0)); break;
            case WP_MINIGUN: { B(2.6f, -2.0f, 5.6f, 4.0f, Color{96,100,116,255}); R(3.8f, -0.6f, 3.0f, 1.2f, Color{255,190,70,255}); float a = t*(2 + 30*firing); for (int k = 0; k < 3; k++){ float y = sinf(a + k*2.0944f)*1.7f; B(8.2f, y - 0.5f, 6.2f, 1.1f, lerpC(dark, Color{170,176,192,255}, 0.5f + 0.5f*cosf(a + k*2.0944f))); } B(9.4f, -2.4f, 1.0f, 4.9f, Color{232,176,60,255}); B(13.8f, -2.3f, 1.0f, 4.7f, muz); } break;
            case WP_ORBS: B(2.6f, -0.7f, 8.0f, 1.5f, Color{142,186,70,255}); R(5.0f, -0.7f, 0.6f, 1.5f, Color{96,130,44,255}); R(8.0f, -0.7f, 0.6f, 1.5f, Color{96,130,44,255}); for (int k = 0; k < 3; k++){ float a = t*4 + k*2.0944f; B(12.2f + 1.9f*cosf(a), 1.9f*sinf(a) - 0.7f, 1.6f, 1.6f, hotColor(0.6f + 0.1f*k, 3)); } break;
            case WP_BEAM: B(2.6f, -1.3f, 6.6f, 2.8f, Color{236,160,150,255}); R(3.6f, -0.3f, 4.6f, 0.8f, Color{255,226,220,255}); B(9.2f, -3.6f, 1.4f, 7.4f, Color{255,206,70,255}); B(10.6f, -2.6f, 1.8f, 5.4f, lerpC(Color{150,220,255,255}, WHITE, 0.4f + 0.4f*sinf(t*5))); break;
            case WP_DRAGON: B(2.6f, -1.5f, 6.0f, 3.0f, Color{38,140,84,255}); for (int k = 0; k < 3; k++) R(3.4f + k*1.8f, -2.3f, 1.0f, 1.0f, Color{255,206,70,255}); B(8.4f, -2.8f, 4.4f, 5.2f, Color{60,184,110,255}); B(12.6f, -2.0f, 2.6f, 1.8f, Color{80,210,130,255}); B(12.6f, 0.6f, 2.2f, 1.3f, Color{44,150,90,255}); R(10.2f, -1.8f, 1.2f, 1.2f, Color{255,240,120,255}); B(8.0f, -4.6f, 1.0f, 2.0f, Color{255,206,70,255}); R(13.0f, -0.2f, 1.6f, 0.8f, hotColor(0.6f + 0.2f*sinf(t*9), 3)); break;
            case WP_FROST: B(2.8f, -2.0f, 6.8f, 4.0f, Color{226,240,250,255}); R(4.0f, -0.7f, 4.6f, 1.5f, hotColor(0.55f + 0.2f*sinf(t*4), 6)); B(9.6f, -1.7f, 3.2f, 3.4f, Color{120,176,210,255}); B(12.6f, -2.7f, 1.8f, 5.4f, Color{190,244,255,255}); B(10.2f, -3.4f, 1.0f, 1.8f, Color{190,244,255,255}); B(10.2f, 1.7f, 1.0f, 1.8f, Color{190,244,255,255}); break;
            case WP_METEOR: B(2.0f, -0.7f, 8.8f, 1.5f, Color{62,50,58,255}); B(10.2f, -2.8f, 1.2f, 5.8f, Color{120,80,180,255}); B(11.4f, -1.9f, 3.8f, 4.0f, Color{104,84,104,255}); R(12.2f, -1.0f, 1.2f, 1.2f, hotColor(0.7f + 0.2f*sinf(t*6), 5)); R(13.6f, 0.6f, 0.9f, 0.9f, hotColor(0.5f, 5)); break;
            case WP_MAGMA: B(2.6f, -2.2f, 5.6f, 4.4f, Color{52,42,54,255}); for (int k = 0; k < 3; k++) R(3.4f + k*1.7f, -1.4f + (k%2)*1.2f, 1.0f, 1.6f, hotColor(0.5f + 0.2f*sinf(t*4 + k), 0)); B(8.2f, -2.9f, 5.0f, 5.8f, Color{76,60,70,255}); R(9.0f, -0.6f, 3.6f, 1.3f, hotColor(0.6f, 0)); B(13.0f, -3.4f, 2.0f, 6.8f, lerpC(Color{110,60,50,255}, Color{255,130,40,255}, hot)); break;
            case WP_REACTOR: B(2.4f, -2.5f, 7.8f, 5.0f, Color{70,78,70,255}); B(4.0f, -1.5f, 4.4f, 3.0f, hotColor(0.5f + 0.25f*sinf(t*(5 + 14*firing)), 3)); R(5.0f, -1.5f, 0.6f, 3.0f, out); R(7.0f, -1.5f, 0.6f, 3.0f, out); B(10.2f, -1.9f, 3.0f, 3.8f, Color{232,200,40,255}); R(11.0f, -1.9f, 0.7f, 3.8f, out); B(12.9f, -2.9f, 2.5f, 5.8f, muz); break;
            case WP_STORM: B(2.8f, -1.8f, 5.4f, 3.6f, Color{86,62,132,255}); for (int k = 0; k < 5; k++){ float g = 0.5f + 0.5f*sinf(t*(9 + 18*firing) + k*1.6f), hh = 2.2f + k*1.5f; B(8.0f + k*1.5f, -hh/2, 1.1f, hh, lerpC(Color{88,36,168,255}, Color{228,188,255,255}, g)); } break;
            case WP_RAINBOW: B(2.4f, -2.3f, 7.6f, 4.6f, Color{244,240,250,255}); for (int k = 0; k < 6; k++) R(3.2f + k*1.05f, -1.4f, 1.06f, 2.8f, ColorFromHSV(fmodf(k*55 + t*160, 360), 0.7f, 1)); B(10.0f, -1.9f, 3.0f, 3.8f, Color{255,206,70,255}); B(12.8f, -2.9f, 2.6f, 5.8f, ColorFromHSV(fmodf(t*160, 360), 0.45f, 1)); B(6.2f, -4.6f, 1.0f, 2.2f, Color{255,190,220,255}); break;
            case WP_FLOCK: B(2.4f, -1.9f, 6.4f, 3.8f, Color{196,66,84,255}); R(3.6f, -0.6f, 4.2f, 1.2f, Color{255,226,120,255}); for (int k = -1; k <= 1; k++){ B(8.8f, k*2.5f - 1.0f, 3.6f, 2.0f, Color{255,190,60,255}); B(12.3f, k*2.5f - 0.6f, 1.8f, 1.1f, Color{255,240,170,255}); R(10.2f, k*2.5f - 0.7f, 0.8f, 0.8f, out); } break;
            case WP_HOLE: B(2.4f, -2.1f, 6.0f, 4.2f, Color{40,34,60,255}); R(3.6f, -0.5f, 3.6f, 1.0f, hotColor(0.6f, 5)); B(8.4f, -3.8f, 5.6f, 1.6f, Color{84,70,120,255}); B(8.4f, 2.2f, 5.6f, 1.6f, Color{84,70,120,255}); R(9.6f, -1.7f, 3.6f, 3.6f, hotColor(0.6f + 0.2f*sinf(t*8), 5)); R(10.3f, -1.0f, 2.2f, 2.2f, Color{6,2,14,255}); break;
            case WP_NOVA: { B(1.6f, -0.7f, 9.0f, 1.5f, Color{196,66,84,255}); R(4.0f, -0.7f, 0.7f, 1.5f, Color{255,214,90,255}); float g = 1 + 0.18f*sinf(t*6); for (int k = 0; k < 8; k++){ float a = k*0.7854f + t*0.8f, r = (k%2 ? 2.6f : 4.0f)*g; R(12.8f + cosf(a)*r - 0.5f, sinf(a)*r - 0.5f, 1.1f, 1.1f, hotColor(0.6f, 7)); } B(11.2f, -1.6f, 3.2f, 3.2f, hotColor(0.92f, 7)); } break;
            case WP_SUN: { B(2.0f, -0.8f, 6.6f, 1.7f, Color{255,214,90,255}); B(8.4f, -3.6f, 1.3f, 7.3f, Color{255,190,60,255}); for (int k = 0; k < 8; k++){ float a = k*0.7854f + t*1.2f, r = 4.0f + 0.5f*sinf(t*5 + k); R(13.0f + cosf(a)*r - 0.6f, sinf(a)*r - 0.6f, 1.3f, 1.3f, hotColor(0.5f, 0)); } B(10.6f, -2.4f, 4.8f, 4.8f, hotColor(0.72f, 7)); R(11.6f, -1.4f, 2.8f, 2.8f, hotColor(0.95f, 7)); } break;
            case WP_MARS: { B(1.6f, -0.7f, 9.0f, 1.5f, Color{96,100,116,255}); R(4.0f, -0.7f, 0.7f, 1.5f, Color{255,150,90,255}); B(10.4f, -2.2f, 5.4f, 4.4f, Color{206,92,52,255}); B(11.4f, -3.0f, 3.4f, 6.0f, Color{206,92,52,255}); R(11.6f, -1.6f, 1.6f, 1.2f, Color{140,58,38,255}); R(13.6f, 0.4f, 1.4f, 1.4f, Color{140,58,38,255}); R(12.2f, -2.8f, 1.8f, 0.7f, Color{240,240,250,255}); } break;
            case WP_RINGS: { B(1.6f, -0.7f, 8.0f, 1.5f, Color{150,112,66,255}); float w2 = 6.4f + 0.3f*sinf(t*4); B(12.2f - w2, -0.6f, 2*w2, 1.3f, Color{255,240,196,255}); B(10.0f, -2.4f, 4.6f, 4.8f, Color{236,206,140,255}); R(10.0f, -1.2f, 4.6f, 0.9f, Color{200,164,102,255}); R(12.2f - w2, 0.3f, 2*w2, 0.9f, Color{216,196,150,255}); } break;
            case WP_NEPTUNE: B(2.6f, -1.5f, 6.6f, 3.2f, Color{38,66,168,255}); R(3.6f, -0.4f, 4.6f, 0.9f, Color{150,190,255,255}); B(9.2f, -4.0f, 1.4f, 8.2f, Color{170,200,250,255}); B(10.6f, -2.9f, 2.4f, 6.0f, lerpC(Color{70,120,255,255}, WHITE, 0.35f + 0.35f*sinf(t*6))); R(5.0f, -2.6f, 2.0f, 1.0f, Color{74,128,255,255}); break;
            case WP_BANG: { B(2.0f, -0.8f, 6.6f, 1.7f, Color{70,60,110,255}); B(8.0f, -4.0f, 1.3f, 8.1f, Color{120,100,190,255}); for (int k = 0; k < 12; k++){ float a = k*0.5236f - t*1.6f, r = 3.4f + 1.6f*(0.5f + 0.5f*sinf(t*4 + k*2.1f)); R(13.0f + cosf(a)*r - 0.6f, sinf(a)*r - 0.6f, 1.2f, 1.2f, ColorFromHSV(fmodf(k*30 + t*120, 360), 0.6f, 1)); } B(11.0f, -2.0f, 4.0f, 4.0f, Color{255,250,230,255}); R(12.0f, -1.0f, 2.0f, 2.0f, WHITE); } break;
            case WP_SPARKLER: B(3.0f, -0.4f, 8.4f, 0.9f, Color{170,176,192,255}); for (int k = 0; k < 7; k++){ float a = k*0.8976f + t*3, r = 1.6f + 1.4f*(0.5f + 0.5f*sinf(t*17 + k*2.3f)); R(12.0f + cosf(a)*r - 0.4f, sinf(a)*r - 0.4f, 0.9f, 0.9f, Color{255,240,150,255}); } R(11.3f, -0.8f, 1.6f, 1.6f, WHITE); break;
            case WP_CANDLE: for (int k = 0; k < 5; k++) B(3.0f + k*1.7f, -1.3f, 1.7f, 2.6f, k%2 ? Color{255,250,244,255} : Color{255,120,150,255}); R(11.5f, -0.3f, 1.2f, 0.6f, out); { float hh = 2.6f + 0.5f*sinf(t*13); R(12.4f, -hh/2, 1.2f, hh, hotColor(0.6f, 0)); R(13.6f, -hh/4, 1.1f, hh/2, hotColor(0.85f, 0)); } break;
            case WP_WHIP: case WP_SILKWHIP: { bool sp = w == WP_SILKWHIP; B(2.8f, -1.0f, 5.4f, 2.0f, sp ? Color{58,48,76,255} : Color{122,74,36,255}); R(4.0f, -1.0f, 0.7f, 2.0f, fl); R(6.0f, -1.0f, 0.7f, 2.0f, fl); for (int k = 0; k < 12; k++){ float a = 2.6f + k*0.52f; R(11.0f + cosf(a)*(3.6f - k*0.18f) - 0.6f, 0.4f + sinf(a)*(3.6f - k*0.18f) - 0.6f, 1.4f, 1.4f, sp ? lerpC(Color{240,240,255,255}, fl, k/12.f) : hotColor(0.45f + k*0.035f, 0)); } } break;
            case WP_BOTTLE: B(2.8f, -1.7f, 6.4f, 3.4f, Color{66,150,96,255}); B(9.2f, -0.9f, 2.4f, 1.8f, Color{66,150,96,255}); R(4.0f, -1.2f, 3.0f, 0.8f, Color{190,240,204,255}); R(9.4f, -0.3f, 3.0f, 0.6f, Color{150,96,50,255}); B(12.0f, -1.1f, 3.2f, 2.2f, Color{230,60,80,255}); break;
            case WP_YOYO: { R(3.0f, -0.3f, 5.0f, 0.6f, Color{255,236,200,255}); pixDiscAt(10.8f, 0, 4.3f, out); pixDiscAt(10.8f, 0, 3.6f, Color{214,50,52,255}); pixDiscAt(10.8f, 0, 2.2f, hotColor(0.65f + 0.1f*sinf(t*6), 0)); pixDiscAt(10.8f, 0, 0.9f, Color{120,20,24,255}); } break;
            case WP_DRILL: case WP_PLATDRILL: { bool pl = w == WP_PLATDRILL; B(2.8f, -2.3f, 5.6f, 4.6f, pl ? Color{70,110,200,255} : Color{232,150,40,255}); R(4.0f, -0.6f, 3.0f, 1.2f, out); B(8.4f, -1.6f, 1.4f, 3.2f, dark); for (int k = 0; k < 5; k++){ float hh = 4.2f - k*0.8f; B(9.8f + k*1.2f, -hh/2, 1.2f, hh, (k + (int)(t*(3 + 22*firing)))%2 ? (pl ? Color{236,242,252,255} : Color{190,196,208,255}) : (pl ? Color{160,180,214,255} : Color{120,126,140,255})); } } break;
            case WP_BALL: case WP_MOONBALL: { bool mo = w == WP_MOONBALL; B(2.6f, -1.8f, 6.0f, 3.6f, mo ? Color{84,96,140,255} : Color{90,60,54,255}); B(8.6f, -2.8f, 5.0f, 5.6f, mo ? Color{120,136,186,255} : Color{120,72,54,255}); pixDiscAt(13.2f, 0, 2.4f, mo ? Color{226,236,252,255} : hotColor(0.6f + 0.1f*sinf(t*5), 0)); R(12.6f, -0.9f, 0.9f, 0.9f, mo ? Color{160,176,210,255} : Color{90,30,24,255}); } break;
            case WP_BEES: { B(2.8f, -1.0f, 3.6f, 2.0f, Color{122,74,36,255}); for (int k = 0; k < 4; k++){ static const float HH[4] = {4.0f, 6.2f, 6.2f, 4.2f}; B(6.4f + k*1.8f, -HH[k]/2, 1.8f, HH[k], k%2 ? Color{230,160,40,255} : Color{255,206,70,255}); } R(11.6f, -0.8f, 1.7f, 1.7f, Color{70,40,14,255}); float a = t*3; R(14.5f + 1.2f*cosf(a), 2.0f*sinf(a*1.3f) - 0.5f, 1.4f, 1.0f, Color{255,220,60,255}); } break;
            case WP_SPRINKLER: B(2.8f, -0.8f, 5.0f, 1.6f, steel); B(7.6f, -2.4f, 4.6f, 4.8f, Color{196,206,214,255}); for (int k = 0; k < 3; k++){ float a = t*4 + k*2.0944f; R(9.9f + 3.2f*cosf(a) - 0.7f, 3.2f*sinf(a) - 0.7f, 1.5f, 1.5f, Color{255,140,40,255}); } R(9.0f, -0.9f, 1.8f, 1.8f, out); break;
            case WP_FLUOR: B(3.0f, -1.7f, 6.2f, 3.4f, Color{96,72,190,255}); R(4.0f, -0.5f, 4.2f, 1.0f, Color{206,190,255,255}); B(9.2f, -1.2f, 2.8f, 2.4f, steel); B(12.0f, -2.1f, 1.0f, 1.7f, Color{186,160,255,255}); B(12.0f, 0.4f, 1.0f, 1.7f, Color{186,160,255,255}); B(12.8f, -1.6f, 1.6f, 3.2f, muz); break;
            case WP_COIL: case WP_THUNDER: { bool th = w == WP_THUNDER; B(2.8f, -1.6f, 5.0f, 3.2f, th ? Color{40,70,170,255} : Color{170,96,50,255}); for (int k = 0; k < 4; k++) B(7.8f + k*1.3f, -2.5f + k*0.3f, 0.8f, 5.0f - k*0.6f, th ? Color{90,140,250,255} : Color{236,142,84,255}); pixDiscAt(14.0f, 0, 1.7f, lerpC(Color{120,190,255,255}, WHITE, 0.5f + 0.5f*sinf(t*19))); if (sinf(t*23) > 0.2f){ R(15.2f, -1.6f, 1.2f, 0.6f, WHITE); R(15.4f, 1.0f, 1.4f, 0.6f, Color{170,220,255,255}); } } break;
            case WP_GARNET: B(2.6f, -1.3f, 4.6f, 3.0f, Color{90,24,34,255}); for (int k = -1; k <= 1; k++) B(7.0f, k*1.9f - 0.7f, 6.0f, 1.4f, k ? Color{170,34,54,255} : Color{214,60,80,255}); B(8.6f, -3.0f, 1.8f, 6.0f, Color{120,20,40,255}); B(12.8f, -3.0f, 1.2f, 6.0f, muz); break;
            case WP_TOPAZ: B(2.6f, -1.3f, 6.2f, 2.6f, Color{150,96,30,255}); R(3.6f, -0.3f, 4.2f, 0.6f, Color{255,226,130,255}); B(8.8f, -1.9f, 2.4f, 3.8f, Color{255,184,70,255}); B(11.2f, -1.1f, 2.4f, 2.2f, lerpC(Color{255,206,110,255}, WHITE, 0.4f + 0.4f*sinf(t*6))); break;
            case WP_DISCO: B(2.6f, -0.8f, 4.4f, 1.6f, Color{60,50,80,255}); pixDiscAt(10.8f, 0, 4.5f, out); for (int y = -3; y <= 3; y++) for (int x = -3; x <= 3; x++) if (x*x + y*y < 14) R(10.3f + x*1.05f, y*1.05f - 0.5f, 1, 1, ColorFromHSV(fmodf((x*47 + y*83 + 720)*3 + t*160, 360), (x + y)&1 ? 0.25f : 0.7f, 1)); break;
            case WP_ONYXDISC: for (int k = 0; k < 7; k++){ B(6.0f + k*0.9f, -4.6f + k*0.9f, 2.2f, 1.6f, k < 2 ? Color{190,130,255,255} : Color{44,40,60,255}); B(6.0f + k*0.9f, 3.4f - k*0.9f, 2.2f, 1.6f, k < 2 ? Color{190,130,255,255} : Color{64,56,86,255}); } break;
            case WP_PHANTOM: { B(2.4f, -2.2f, 7.4f, 4.4f, Color{58,42,96,255}); R(3.6f, -0.9f, 5.0f, 1.8f, hotColor(0.45f + 0.2f*sinf(t*4), 5)); B(9.8f, -2.6f, 3.4f, 5.2f, Color{226,220,250,255}); R(10.6f, -1.4f, 1.0f, 1.2f, out); R(10.6f, 0.3f, 1.0f, 1.2f, out); B(13.0f, -2.0f, 1.8f, 4.0f, muz); } break; // a ghost looks at you
            case WP_SCALE: { B(2.4f, -2.2f, 6.2f, 4.4f, Color{120,24,24,255}); for (int k = 0; k < 6; k++) R(3.0f + (k%3)*1.8f, -1.5f + (k/3)*1.6f, 1.2f, 1.1f, Color{236,84,50,255}); for (int e = 0; e < 2; e++){ float y = e ? 0.5f : -3.1f; B(8.6f, y, 5.0f, 2.6f, Color{206,52,40,255}); R(11.2f, y + 0.5f, 1.0f, 0.9f, Color{255,240,120,255}); R(13.4f, y + 0.9f, 1.6f, 0.9f, hotColor(0.65f + 0.2f*sinf(t*9 + e), 0)); } R(8.2f, -4.4f, 1.0f, 1.6f, Color{255,206,70,255}); R(8.2f, 2.9f, 1.0f, 1.6f, Color{255,206,70,255}); } break;
            case WP_MOD1: case WP_MOD2: case WP_MOD3: case WP_MOD4: case WP_MOD5: case WP_MOD6: case WP_MOD7: case WP_MOD8: { const int kd = WEAPONS[w].kind; Color a = lerpC(fl, BLACK, 0.35f), b2 = lerpC(fl, WHITE, 0.35f); if (kd == K_ORBIT || kd == K_METEOR || kd == K_SUN || kd == K_HOLE || kd == K_YOYO || kd == K_TURRET){ B(2.0f, -0.7f, 7.0f, 1.5f, a); pixDiscAt(12.0f, 0, 4.0f, out); pixDiscAt(12.0f, 0, 3.4f, fl); pixDiscAt(12.0f, 0, 1.8f, b2); } else { B(2.8f, -1.9f, 6.6f, 3.8f, a); R(3.8f, -0.6f, 4.6f, 1.2f, b2); B(9.4f, -1.2f, 3.4f, 2.4f, steel); B(12.6f, -2.2f, 1.9f, 4.4f, fl); } } break; // the weapon of a mod
            default: B(2.4f, -2.5f, 7.6f, 5.0f, Color{58,26,62,255}); R(3.6f, -1.1f, 5.0f, 2.2f, lerpC(Color{190,30,130,255}, Color{255,190,225,255}, 0.5f + 0.5f*sinf(t*(5 + 20*firing)))); B(10.0f, -1.9f, 3.0f, 3.8f, Color{96,44,96,255}); B(12.8f, -2.9f, 2.6f, 5.8f, lerpC(Color{150,60,130,255}, Color{255,120,190,255}, hot)); break;
        }
        for (float hx : {w == WP_LIGHTER ? 5.4f : 4.2f, w == WP_LIGHTER || w == WP_TORCH || w == WP_SPRAY || w == WP_DISC || w == WP_ONYXDISC || w == WP_YOYO || w == WP_SPARKLER || w == WP_CANDLE || w == WP_WHIP || w == WP_SILKWHIP || w == WP_DISCO ? 99.f : 8.6f}) if (hx < 50 && !icon){ R(hx-1.5f, 0.5f, 3, 3, Color{122,72,6,255}); R(hx-1, 1, 2, 2, Color{255,206,40,255}); } // hands
    }
    rlPopMatrix(); rlDrawRenderBatchActive(); rlEnableBackfaceCulling();
}
void drawGun(bool backOnly){ drawGunAt(G.equipped, gunBase(backOnly) + Vector2{0, A.bob}, A.gun + (backOnly ? 0.f : swordOff), 1 + A.pop.x, backOnly, false); }
void pixDisc(Vector2 p, float r, Color c){ int n = (int)ceilf(r); for (int y = -n; y < n; y++){ float w = sqrtf(std::max(0.f, r*r - (y+0.5f)*(y+0.5f))); if (w > 0.3f) DrawRectangleRec({floorf(p.x - w + 0.5f), floorf(p.y) + y, roundf(2*w), 1}, c); } }
void drawSpecials(){ // the parts that are not fire: drops of napalm, birds, arrows, the laser ...
    const Weapon& hand = WEAPONS[G.equipped]; const float T = gameTime;
    for (auto& r : ripples){ float a = clamp01(1.15f - r.r/r.most); if (a > 0) DrawRing(r.p, std::max(0.f, r.r - r.w*a), r.r, 0, 360, 48, fade(r.c, a*0.8f)); }
    if (hand.kind == K_ORBIT && orbR > 8) for (int j = 0; j < 5; j++){ float a = orbA + j*1.25664f; Vector2 p = G.pos + Vector2{cosf(a), sinf(a)}*orbR; const int c = hand.pal; const float k = G.equipped == WP_RINGS ? 1.7f : 1.f; pixDisc(p, 3.4f*k, hotColor(0.45f, c)); pixDisc(p, 2.3f*k, hotColor(0.7f, c)); pixDisc(p, 1.2f*k, hotColor(0.95f, c)); }
    if (G.equipped == WP_RINGS && orbR > 8) for (int k = 0; k < 3; k++) DrawRing(G.pos, orbR*(0.7f + k*0.275f) - 1.2f, orbR*(0.7f + k*0.275f) + 1.2f, 0, 360, 64, fade(hotColor(0.6f + 0.12f*k, 7), 0.55f));
    if (hand.kind == K_BEAM && beamLen > 1){ Vector2 o = freeTip(); float g = 1 + 0.14f*sinf(T*60) + 0.10f*sinf(T*37), deg = A.gun*RAD2DEG; const float wide[4] = {6.4f, 4.2f, 2.4f, 1.1f}, col[4] = {0.30f, 0.52f, 0.74f, 0.97f}; for (int k = 0; k < 4; k++) DrawRectanglePro({o.x, o.y, beamLen, wide[k]*g}, {0, wide[k]*g/2}, deg, fade(hotColor(col[k], hand.pal), k ? 0.92f : 0.45f)); for (float x = fmodf(T*160, 13); x < beamLen; x += 13) DrawRectanglePro({o.x + cosf(A.gun)*x, o.y + sinf(A.gun)*x, 4, 2.6f}, {2, 1.3f}, deg, hotColor(0.97f, hand.pal)); if (beamLen < hand.range - 2) pixDisc(o + Vector2{cosf(A.gun), sinf(A.gun)}*beamLen, 3.6f*g, hotColor(0.9f, hand.pal)); }
    for (auto& z : zaps){ float a = clamp01(1 - z.age/0.11f); for (int j = 0; j + 1 < z.n; j++){ Vector2 p = z.p[j], q = z.p[j+1], d = q - p; int n = std::max(1, (int)(len(d)/6)); Vector2 s = norm(Vector2{-d.y, d.x}), o = p; uint32_t h = hash32((uint32_t)(z.p[1].x*31 + z.p[1].y*17) + j*77 + (int)(z.age*40)); for (int e = 1; e <= n; e++){ h = hash32(h); Vector2 t = p + d*(e/(float)n) + s*(e < n ? ((h&255)/255.f - 0.5f)*6 : 0.f); DrawLineEx(o, t, 2.6f, fade(hotColor(0.45f, z.pal), a*0.8f)); DrawLineEx(o, t, 1.1f, fade(hotColor(0.95f, z.pal), a)); o = t; } } }
    if (hand.kind == K_YOYO && yoOut > 0){ Vector2 a = nozzle(), d = yoP - a; int n = (int)(len(d)/2.4f); for (int j = 0; j <= n; j++){ Vector2 q = a + d*(j/(float)std::max(1, n)) + Vector2{0, 3.f*sinf(3.1416f*j/std::max(1, n))}; DrawRectangleRec({q.x - 0.4f, q.y - 0.4f, 0.9f, 0.9f}, Color{255,236,200,200}); } pixDisc(yoP, 4.4f, Color{180,40,40,255}); pixDisc(yoP, 3.2f, hotColor(0.6f, hand.pal)); float r = T*24; DrawRectanglePro({yoP.x, yoP.y, 6, 1.4f}, {3, 0.7f}, r*RAD2DEG, Color{255,240,190,255}); pixDisc(yoP, 1.2f, Color{120,20,24,255}); }
    if (hand.kind == K_SUN && sunR > 1){ pixDisc(sunAtP, sunR, hotColor(0.50f, 7)); pixDisc(sunAtP, sunR*0.84f, hotColor(0.66f, 7)); pixDisc(sunAtP, sunR*0.62f, hotColor(0.80f, 7)); for (int k = 0; k < 7; k++){ float a = k*0.9f + T*(0.4f + k*0.07f), r = sunR*(0.35f + 0.07f*k); pixDisc(sunAtP + Vector2{cosf(a), sinf(a)}*r, sunR*0.10f, hotColor(k%2 ? 0.55f : 0.95f, 7)); } }
    for (auto& b : specials){ if (!inView(b.p, 20)) continue;
        const Weapon& w = WEAPONS[b.wep]; if (w.kind == K_NAPALM){ float s = (w.r1 > 6 ? 1.7f : 1.f)*(b.stuck ? 2.3f + 0.4f*sinf(b.age*9 + b.p.x) : 1.9f)*std::min(1.f, (b.life - b.age)*1.6f); DrawRectangleRec({b.p.x - s, b.p.y - s*0.7f, s*2, s*1.4f}, Color{120,30,14,255}); DrawRectangleRec({b.p.x - s*0.7f, b.p.y - s, s*1.4f, s*2}, Color{120,30,14,255}); DrawRectangleRec({b.p.x - s*0.6f, b.p.y - s*0.6f, s*1.2f, s*1.2f}, hotColor(0.62f + 0.12f*sinf(b.age*14), 0)); }
        if (w.kind == K_BIRD){ float f = sinf(b.age*26), in = std::min(1.f, 0.3f + b.age*4); rlDrawRenderBatchActive(); rlDisableBackfaceCulling(); rlPushMatrix(); rlTranslatef(b.p.x, b.p.y, 0); rlRotatef(atan2f(b.v.y, b.v.x)*RAD2DEG, 0, 0, 1); in *= 1.45f; if (b.wep == WP_BEES){ in *= 0.62f; rlScalef(in, in, 1); auto Q = [](float x, float y, float w, float h, Color c){ DrawRectangleRec({x, y, w, h}, c); }; float z = sinf(b.age*70)*1.2f; Q(-2.4f, -5 - z, 4, 3.4f, Color{230,246,255,210}); Q(-2.4f, 1.6f + z, 4, 3.4f, Color{230,246,255,210}); Q(-4.6f, -2.4f, 9, 4.8f, Color{255,206,50,255}); Q(-2.6f, -2.4f, 1.7f, 4.8f, Color{50,34,14,255}); Q(0.8f, -2.4f, 1.7f, 4.8f, Color{50,34,14,255}); Q(4, -1.7f, 2.6f, 3.4f, Color{50,34,14,255}); Q(-6.6f, -0.5f, 2.2f, 1, Color{255,120,30,255}); rlPopMatrix(); rlDrawRenderBatchActive(); rlEnableBackfaceCulling(); continue; } rlScalef(in, in, 1);
            auto R = [](float x, float y, float w, float h, Color c){ DrawRectangleRec({x, y, w, h}, c); }; const Color red = {222,64,20,255}, ora = {255,140,30,255}, yel = {255,222,110,255};
            for (int side = -1; side <= 1; side += 2) for (int k = 0; k < 4; k++){ float y = side*(1.2f + k*1.5f*(0.72f + 0.28f*f)), x = 0.6f - k*0.9f - f*k*0.35f; R(x - 1.6f, y - 0.8f, 3.4f - k*0.4f, 1.7f, k < 2 ? ora : red); } // wings
            for (int k = -1; k <= 1; k++) R(-6.5f + abs(k)*0.8f, k*1.3f - 0.5f + f*0.2f*k, 4, 1, k ? red : ora); R(-3, -1.3f, 6, 2.6f, ora); R(-2, -0.7f, 5.4f, 1.4f, yel); R(3, -1, 2, 2, yel); R(5, -0.4f, 1.2f, 0.8f, Color{255,250,230,255}); R(3.6f, -0.9f, 0.6f, 0.6f, Color{60,16,8,255}); R(3.6f, 0.3f, 0.6f, 0.6f, Color{60,16,8,255});
            rlPopMatrix(); rlDrawRenderBatchActive(); rlEnableBackfaceCulling(); } }
    for (auto& b : specials){ const Weapon& w = WEAPONS[b.wep]; if (w.kind != K_METEOR && !inView(b.p, 60)) continue; Vector2 d = norm(b.v); float deg = atan2f(b.v.y, b.v.x)*RAD2DEG;
        if (w.kind == K_BOLT){ if (w.shot < 0.2f){ DrawRectanglePro({b.p.x, b.p.y, 5, 1.8f}, {4, 0.9f}, deg, hotColor(0.66f, 0)); DrawRectanglePro({b.p.x, b.p.y, 2.4f, 1.2f}, {1.6f, 0.6f}, deg, hotColor(0.97f, 0)); } else if (b.wep == WP_FIREWORK || b.wep == WP_BOTTLE){ DrawRectanglePro({b.p.x, b.p.y, 7, 3}, {6, 1.5f}, deg, Color{230,60,80,255}); DrawRectanglePro({b.p.x, b.p.y, 2, 3}, {3.4f, 1.5f}, deg, Color{255,240,220,255}); DrawRectanglePro({b.p.x, b.p.y, 2.2f, 1.8f}, {0, 0.9f}, deg, Color{255,214,80,255}); }
            else { DrawRectanglePro({b.p.x, b.p.y, 9, 1}, {9, 0.5f}, deg, Color{150,96,50,255}); DrawRectanglePro({b.p.x, b.p.y, 3, 2.6f}, {1, 1.3f}, deg, hotColor(0.8f, 0)); DrawRectanglePro({b.p.x, b.p.y, 2, 2.4f}, {9, 1.2f}, deg, RAYWHITE); } }
        if (w.kind == K_WHIP){ Vector2 o = whipAt(b, 0); for (int k = 1; k <= 16; k++){ Vector2 q = whipAt(b, k/16.f); DrawLineEx(o, q, 2.6f - k*0.09f, hotColor(0.42f + k*0.03f, w.pal)); if (k%2) DrawRectangleRec({q.x-0.6f, q.y-0.6f, 1.2f, 1.2f}, hotColor(0.95f, w.pal)); o = q; } }
        if (w.kind == K_BALL){ const float r = w.tier > 2 ? 4.6f : 3.4f; pixDisc(b.p, r, w.tier > 2 ? Color{168,184,214,255} : Color{84,34,30,255}); pixDisc(b.p, r*0.72f, w.tier > 2 ? Color{226,236,252,255} : hotColor(0.55f + 0.1f*sinf(b.age*20), w.pal)); float a = b.age*9; for (int k = 0; k < 3; k++){ Vector2 q = b.p + Vector2{cosf(a + k*2.1f), sinf(a + k*2.1f)}*(r*0.42f); DrawRectangleRec({q.x-0.6f, q.y-0.6f, 1.4f, 1.4f}, w.tier > 2 ? Color{150,166,200,255} : Color{60,24,24,255}); } }
        if (w.kind == K_TURRET){ if (w.pal == 8){ for (int y = -3; y <= 3; y++) for (int x = -3; x <= 3; x++) if (x*x + y*y < 13) DrawRectangleRec({b.p.x + x - 0.5f, b.p.y + y - 0.5f, 1, 1}, ColorFromHSV(fmodf((x*47 + y*83)*3 + b.age*400, 360), (x + y)&1 ? 0.35f : 0.75f, 1)); } else { pixDisc(b.p, 3.8f, Color{60,64,80,255}); pixDisc(b.p, 2.6f, Color{170,178,196,255}); for (int k = 0; k < 3; k++){ float a = b.age*5 + k*2.0944f; Vector2 q = b.p + Vector2{cosf(a), sinf(a)}*3.6f; DrawRectangleRec({q.x-0.9f, q.y-0.9f, 1.8f, 1.8f}, Color{255,150,50,255}); } } }
        if (w.kind == K_DISC) for (int k = 0; k < 3; k++) for (int q = 1; q <= 5; q++){ float a = b.age*26 + k*2.0944f + q*0.13f; Vector2 p = b.p + Vector2{cosf(a), sinf(a)}*(float)q; DrawRectangleRec({p.x-0.9f, p.y-0.9f, 1.8f, 1.8f}, hotColor(q < 3 ? 0.9f : 0.62f, w.pal)); }
        if (w.kind == K_DRAGON){ int n = (int)b.tail.size(); for (int k = 0; k < n; k++){ float f = (k+1)/(float)n, r = 1.2f + 3.4f*f; Vector2 q = b.tail[k], s = k ? norm(q - b.tail[k-1]) : d; s = {-s.y, s.x}; pixDisc(q, r, k%2 ? Color{38,140,84,255} : Color{60,184,110,255}); pixDisc(q, r*0.45f, hotColor(0.8f, 3)); if (k%3 == 0) for (int e = -1; e <= 1; e += 2) DrawRectangleRec({q.x + s.x*e*r - 0.8f, q.y + s.y*e*r - 0.8f, 1.6f, 1.6f}, Color{255,206,70,255}); }
            Vector2 s = {-d.y, d.x}; pixDisc(b.p, 5.2f, Color{38,140,84,255}); pixDisc(b.p + d*3.4f, 3.6f, Color{80,210,130,255}); for (int e = -1; e <= 1; e += 2){ Vector2 q = b.p + s*(e*2.3f) + d*1.6f; DrawRectangleRec({q.x-0.9f, q.y-0.9f, 1.8f, 1.8f}, Color{255,250,140,255}); for (int k = 0; k < 4; k++){ q = b.p + s*(e*(3.2f + k*0.7f)) - d*(1.f + k*1.7f); DrawRectangleRec({q.x-0.7f, q.y-0.7f, 1.5f, 1.5f}, Color{255,206,70,255}); q = b.p + d*(5.f - k*0.8f) + s*(e*(3.6f + k*1.4f + sinf(b.age*14 + k)*0.7f)); DrawRectangleRec({q.x-0.4f, q.y-0.4f, 0.9f, 0.9f}, Color{255,226,130,255}); } } }
        if (w.kind == K_METEOR){ float left = b.life - b.age, R = fallR(b.wep), q = b.age/b.life; Vector2 at = b.p + Vector2{0.5f,-1}*(left*340); DrawRing(b.p, R*(1.5f - 0.5f*q) - 1.4f, R*(1.5f - 0.5f*q), 0, 360, 40, fade(w.flame, 0.25f + 0.5f*q)); pixDisc(b.p, R*0.5f*q, Color{0,0,0,70}); float r = b.wep == WP_MARS ? 10.f : b.wep == WP_NOVA ? 7.f : 5.f; pixDisc(at, r, b.wep == WP_NOVA ? hotColor(0.7f, 7) : b.wep == WP_MARS ? Color{214,96,54,255} : Color{104,84,104,255}); if (b.wep == WP_MARS){ pixDisc(at + Vector2{4,-4}, 3, Color{146,58,38,255}); pixDisc(at + Vector2{5,3}, 2, Color{146,58,38,255}); } pixDisc(at + Vector2{-1,1.5f}, r*0.6f, hotColor(0.9f, w.pal)); }
        if (w.kind == K_HOLE){ float R = 13*std::min(1.f, b.age*1.7f)*(1 + 0.06f*sinf(b.age*30)); DrawRing(b.p, R, R + 2.6f, 0, 360, 40, hotColor(0.75f + 0.15f*sinf(b.age*20), 5)); pixDisc(b.p, R + 0.6f, Color{5,2,12,255}); }
    }
}
// ---------------- the characters. every achievement gives you a new one ----------------
// a character is a head of 13 x 13 pixels in the colors o (outline) w (shine) y (skin) s (shadow), plus some pixels on top: hats, horns, ears ...
// the face (eyes, closed mouth) is drawn over it while the game runs, so all of them can look around, blink and be happy
struct CharArt { const char* name; Color o, w, y, s; uint8_t shape, eyes; Color ink; }; // shape: 0 round, 1 box, 2 slime. eyes: 0 normal, 1 sunglasses, 2 alien, 3 one big eye
const Color INK = {52,28,8,255}, INKD = {24,16,26,255};
CharArt CHARS[] = {
    {"smiley",{122,72,6,255},{255,246,170,255},{255,212,40,255},{238,162,20,255},0,0,INK}, {"flamey",{140,34,10,255},{255,226,120,255},{255,140,30,255},{232,84,20,255},0,0,INK}, {"lumberjack",{104,58,34,255},{255,230,200,255},{246,196,150,255},{220,156,112,255},0,0,INK},
    {"crate",{74,42,18,255},{226,176,112,255},{194,136,74,255},{152,100,50,255},1,0,INKD}, {"firefighter",{122,72,6,255},{255,246,190,255},{255,218,90,255},{236,170,50,255},0,0,INK}, {"rocky",{56,58,68,255},{196,200,210,255},{146,150,162,255},{108,112,126,255},0,0,INKD},
    {"builder",{104,58,34,255},{255,226,180,255},{240,184,128,255},{208,144,92,255},0,0,INK}, {"batty",{36,20,58,255},{150,116,196,255},{98,68,146,255},{70,46,110,255},0,0,{255,120,130,255}}, {"chili",{96,10,14,255},{255,170,150,255},{232,46,40,255},{178,24,30,255},0,0,{44,6,10,255}},
    {"treasure",{70,36,12,255},{214,142,70,255},{170,98,42,255},{128,68,28,255},1,0,INKD}, {"sailor",{122,72,6,255},{255,240,200,255},{255,214,150,255},{232,170,110,255},0,0,INK}, {"fishy",{14,60,110,255},{190,240,255,255},{70,170,236,255},{36,120,200,255},0,0,{8,26,54,255}},
    {"slime",{20,84,40,255},{210,255,190,255},{96,212,92,255},{52,150,66,255},2,0,{14,44,24,255}}, {"snowman",{110,140,176,255},{255,255,255,255},{240,247,255,255},{190,212,236,255},0,0,INKD}, {"magma",{20,14,20,255},{98,84,96,255},{62,50,60,255},{42,32,42,255},0,0,{255,196,70,255}},
    {"zero",{30,26,84,255},{170,190,255,255},{84,84,190,255},{56,52,146,255},0,3,{40,20,90,255}}, {"robot",{40,46,58,255},{226,234,244,255},{160,172,190,255},{112,124,144,255},1,0,{90,240,255,255}}, {"sparky",{10,54,130,255},{230,250,255,255},{80,190,255,255},{40,130,236,255},0,0,{6,26,70,255}},
    {"devil",{92,4,40,255},{255,176,206,255},{240,50,104,255},{186,24,78,255},0,0,{50,2,24,255}}, {"tourist",{122,72,6,255},{255,246,170,255},{255,212,40,255},{238,162,20,255},0,1,INK}, {"globe",{10,42,96,255},{170,220,255,255},{50,130,220,255},{30,94,180,255},0,0,{8,20,46,255}},
    {"alien",{24,80,40,255},{226,255,190,255},{136,226,110,255},{88,176,84,255},0,2,{10,16,20,255}}, {"pharaoh",{104,58,14,255},{255,226,160,255},{226,164,92,255},{186,124,62,255},0,0,INK}, {"santa",{122,60,40,255},{255,236,214,255},{255,206,170,255},{232,160,126,255},0,0,INK},
    {"wizard",{104,58,60,255},{255,232,220,255},{240,196,176,255},{206,150,136,255},0,0,INKD}, {"astronaut",{84,96,124,255},{255,255,255,255},{236,240,250,255},{182,192,214,255},0,0,INK}, {"asteroid",{44,34,66,255},{180,166,206,255},{124,108,152,255},{88,74,116,255},0,0,{250,240,255,255}},
    {"coin",{132,66,6,255},{255,252,190,255},{255,204,50,255},{222,140,20,255},0,0,{110,50,4,255}}, {"painter",{70,40,70,255},{255,255,255,255},{250,240,230,255},{220,200,190,255},0,0,INKD}, {"ninja",{10,10,18,255},{70,72,92,255},{40,42,58,255},{26,26,40,255},0,0,INKD}, {"phoenix",{170,60,10,255},{255,255,255,255},{255,240,170,255},{255,190,70,255},0,0,{120,30,10,255}},
    {"samurai",{60,16,20,255},{255,226,196,255},{246,204,160,255},{214,160,116,255},0,0,INKD}, {"panda",{24,22,32,255},{255,255,255,255},{246,246,250,255},{206,206,220,255},0,0,INKD}, {"beaver",{70,38,18,255},{214,150,96,255},{170,108,62,255},{130,78,42,255},0,0,INKD}, {"treant",{46,30,18,255},{170,124,80,255},{128,86,50,255},{94,60,34,255},1,0,{130,255,120,255}}, {"viking",{104,58,34,255},{255,230,204,255},{248,204,160,255},{220,158,118,255},0,0,INKD}, {"cowboy",{104,58,34,255},{255,224,184,255},{238,184,130,255},{204,142,92,255},0,0,INKD}, {"gemmy",{20,70,130,255},{235,255,255,255},{120,224,250,255},{60,164,220,255},0,0,INKD}, {"leprechaun",{104,58,34,255},{255,234,210,255},{250,212,170,255},{224,166,122,255},0,0,INKD}, {"salty",{150,80,84,255},{255,240,238,255},{250,190,184,255},{224,146,144,255},1,0,INKD}, {"diamond",{60,110,160,255},{255,255,255,255},{214,244,255,255},{156,206,240,255},0,1,INKD}, {"dragon",{14,64,38,255},{190,255,190,255},{66,190,110,255},{38,140,84,255},0,0,{255,240,110,255}}, {"explorer",{104,58,34,255},{255,230,190,255},{244,192,138,255},{212,148,98,255},0,0,INKD}, {"atlas",{24,60,40,255},{200,250,210,255},{96,190,130,255},{56,140,96,255},0,0,INKD}, {"knight",{44,48,62,255},{240,244,252,255},{178,188,208,255},{126,136,160,255},0,0,{90,240,255,255}}, {"king",{122,72,6,255},{255,246,170,255},{255,212,40,255},{238,162,20,255},0,0,INKD}, {"sun",{190,90,10,255},{255,255,240,255},{255,236,120,255},{255,190,50,255},0,1,INKD}, {"ghost",{90,96,140,255},{255,255,255,255},{226,232,252,255},{178,188,226,255},2,0,INKD}, {"frog",{24,72,24,255},{214,250,150,255},{122,200,70,255},{78,150,48,255},0,0,INKD}, {"bee",{60,40,10,255},{255,250,180,255},{255,214,50,255},{236,166,26,255},0,0,INKD}, {"octopus",{86,24,70,255},{255,196,230,255},{226,96,160,255},{178,60,124,255},0,0,INKD}, {"toxic",{40,70,14,255},{240,255,170,255},{176,236,60,255},{124,184,36,255},0,0,INKD}, {"bomber",{14,14,20,255},{120,124,140,255},{58,60,74,255},{36,38,50,255},0,0,{255,250,240,255}}, {"crab",{110,24,14,255},{255,190,160,255},{240,90,54,255},{196,56,34,255},0,0,INKD}, {"unicorn",{130,96,150,255},{255,255,255,255},{250,240,255,255},{220,204,238,255},0,0,{80,40,110,255}}, {"golem",{50,54,60,255},{190,196,204,255},{138,146,158,255},{98,106,120,255},1,0,{110,240,190,255}}, {"ufo",{54,60,84,255},{230,240,252,255},{164,176,202,255},{116,128,160,255},2,2,INKD}, {"skeleton",{60,58,66,255},{255,255,255,255},{238,236,226,255},{196,192,180,255},0,0,INKD},
    {"pathfinder",{104,58,34,255},{255,234,204,255},{244,196,140,255},{212,152,98,255},0,0,INKD}, {"rocketeer",{70,78,104,255},{255,246,214,255},{255,212,92,255},{228,160,48,255},0,0,INKD}, {"martian",{24,70,30,255},{214,255,170,255},{120,214,80,255},{70,158,56,255},2,0,INKD}, {"ringo",{110,78,40,255},{255,244,210,255},{238,206,140,255},{198,156,92,255},0,0,INKD}, {"sunny",{170,64,8,255},{255,252,214,255},{255,206,50,255},{250,140,26,255},0,0,INKD}, {"cosmo",{20,14,50,255},{150,110,230,255},{70,46,140,255},{42,26,94,255},0,0,{200,255,255,255}},
    {"webby",{20,14,30,255},{120,90,150,255},{74,50,98,255},{48,32,68,255},0,0,{255,90,110,255}}, {"stinger",{84,30,10,255},{255,206,130,255},{226,130,54,255},{176,88,30,255},0,0,INKD}, {"inky",{60,14,60,255},{255,180,220,255},{214,84,150,255},{160,52,116,255},2,0,INKD}, {"draco",{88,12,18,255},{255,170,110,255},{222,56,42,255},{166,30,34,255},0,0,{255,230,110,255}},
    {"champion",{122,72,6,255},{255,250,200,255},{255,216,60,255},{236,160,24,255},0,0,INK}, {"tinkerer",{58,64,84,255},{255,228,196,255},{242,188,140,255},{204,146,102,255},0,0,INKD}, {"mayor",{104,58,34,255},{255,232,204,255},{244,198,152,255},{212,154,110,255},0,0,INKD}, {"buddy",{14,66,120,255},{210,246,255,255},{110,200,255,255},{66,150,224,255},0,0,INKD}, {"glitch",{12,14,22,255},{170,255,190,255},{38,60,54,255},{24,38,38,255},1,0,{90,255,140,255}},
};
const int NCHAR = (int)(sizeof CHARS/sizeof *CHARS), CHW = 21; int skin = 0; Texture2D charTex{}; // skin = the character you play with. 21 x 21 pixels for each: the head starts at 4,7
/* your own drawing (the mod "draw your own skin", skin.h). it works like one more character: drawHead(DRAWN, ...). place 0 is yours, 1 to 4 are from friends */
const int DRAWN = 1000; struct Drawn { Color px[CHW*CHW] = {}; CharArt art = {"my skin",{122,72,6,255},{255,250,200,255},{255,206,70,255},{236,150,30,255},0,0,INK}; Texture2D tex{}; bool have = false, fresh = true; } drawn[5]; bool wearDrawn = false; // have = there is enough on it to see it
const CharArt& artOf(int c){ return c >= DRAWN ? drawn[c-DRAWN].art : CHARS[c]; }
int myHead(){ return RULE.draw > 0 && wearDrawn && drawn[0].have ? DRAWN : skin; } // what you look like now
const char* SHAPES[3][13] = {
    { "....ooooo....", "..oowwyyyoo..", ".oywwyyyyyyo.", ".oywyyyyyyyo.", "oyyyyyyyyyyyo", "oyyyyyyyyyyyo", "oyyyyyyyyyyyo", "oyyyyyyyyyyso", "oyyyyyyyyyyso", ".oyyyyyyyyso.", ".osyyyyyssso.", "..oosssssoo..", "....ooooo...." },
    { "ooooooooooooo", "owwwyyyyyyyyo", "owwyyyyyyyyyo", "owyyyyyyyyyyo", "oyyyyyyyyyyyo", "oyyyyyyyyyyyo", "oyyyyyyyyyyyo", "oyyyyyyyyyyyo", "oyyyyyyyyyyso", "oyyyyyyyyyyso", "oyyyyyyyyysso", "ossssssssssso", "ooooooooooooo" },
    { ".............", "....ooooo....", "..oowwyyyoo..", ".oywwyyyyyyo.", ".oywyyyyyyyo.", "oyyyyyyyyyyyo", "oyyyyyyyyyyyo", "oyyyyyyyyyyyo", "oyyyyyyyyyyso", "oyyyyyyyyyyso", "oyyyyyyyyysso", "ossssssssssso", ".ooooooooooo." } };
template<class P, class I> void charExtra(int c, P p, I in){ // p = pixels anywhere, in = only inside of the head. both: x, y, width, height, color
    const Color red = {214,40,44,255}, dred = {150,20,30,255}, white = {250,250,255,255}, gold = {255,206,60,255}, dgold = {196,128,20,255}, black = {34,30,44,255}, org = {255,140,30,255}, yel = {255,226,100,255}, brown = {112,62,30,255};
    switch (c){
        case 1: p(3,-2,7,3,org); p(5,-5,3,4,org); p(6,-6,1,1,org); p(2,-1,1,2,org); p(10,-3,1,3,org); p(6,-3,1,4,yel); p(4,-1,5,1,yel); break;
        case 2: p(2,-2,9,3,red); p(1,0,11,2,dred); p(5,-4,3,2,white); in(0,8,3,5,brown); in(10,8,3,5,brown); in(0,10,13,3,brown); break;
        case 3: in(1,2,11,1,{124,80,38,255}); in(1,10,11,1,{124,80,38,255}); p(1,1,1,1,black); p(11,1,1,1,black); p(1,11,1,1,black); p(11,11,1,1,black); break;
        case 4: p(3,-3,7,2,red); p(2,-1,9,2,red); p(0,1,13,1,dred); p(5,-2,3,3,gold); p(6,-1,1,1,dgold); break;
        case 5: in(2,1,4,1,{104,170,70,255}); in(6,0,5,2,{104,170,70,255}); p(4,0,5,1,{76,134,54,255}); in(10,6,2,1,{108,112,126,255}); in(1,9,2,1,{108,112,126,255}); in(6,11,3,1,{84,88,100,255}); break;
        case 6: p(3,-3,7,2,{255,170,30,255}); p(2,-1,9,2,{255,170,30,255}); p(0,1,13,1,{206,116,10,255}); p(6,-4,1,4,{255,214,110,255}); break;
        case 7: p(0,-2,2,4,{36,20,58,255}); p(1,-1,2,2,{98,68,146,255}); p(11,-2,2,4,{36,20,58,255}); p(10,-1,2,2,{98,68,146,255}); p(-4,4,4,3,{70,46,110,255}); p(-4,7,1,2,{70,46,110,255}); p(-2,7,1,2,{70,46,110,255}); p(13,4,4,3,{70,46,110,255}); p(16,7,1,2,{70,46,110,255}); p(14,7,1,2,{70,46,110,255}); break;
        case 8: p(3,-1,7,2,{70,150,50,255}); p(2,0,2,2,{70,150,50,255}); p(9,0,2,2,{70,150,50,255}); p(6,-4,1,3,{70,150,50,255}); p(7,-5,2,1,{100,186,70,255}); break;
        case 9: p(0,0,2,2,gold); p(11,0,2,2,gold); p(0,11,2,2,gold); p(11,11,2,2,gold); in(1,2,11,1,dgold); p(5,0,3,3,gold); p(6,1,1,1,black); break;
        case 10: p(2,-4,9,3,white); p(1,-3,11,2,white); p(1,-1,11,2,{30,60,130,255}); p(6,-3,1,2,{30,60,130,255}); in(1,11,11,1,{30,60,130,255}); p(5,12,3,1,red); break;
        case 11: p(5,-2,4,3,{36,120,200,255}); p(6,-3,3,1,{36,120,200,255}); p(-4,3,2,7,{36,120,200,255}); p(-2,5,2,3,{36,120,200,255}); p(13,6,2,3,{36,120,200,255}); p(14,-2,2,2,{190,240,255,255}); p(15,-6,1,1,{190,240,255,255}); break;
        case 12: p(3,-2,7,4,gold); p(3,-4,1,2,gold); p(6,-4,1,2,gold); p(9,-4,1,2,gold); p(3,1,7,1,dgold); p(6,-1,1,1,red); break;
        case 13: p(3,-6,7,6,black); p(1,0,11,1,black); p(3,-2,7,1,red); in(0,11,13,1,red); p(9,11,2,3,red); break;
        case 14: in(2,2,3,1,org); in(4,1,1,2,org); in(10,6,1,3,org); in(9,10,2,1,org); in(1,8,1,2,yel); in(5,11,2,1,yel); p(4,-1,2,2,{20,14,20,255}); p(8,-2,2,3,{20,14,20,255}); p(8,-3,1,1,org); p(4,-2,1,1,org); break;
        case 15: { Color ice = {180,226,255,255}; p(6,-4,1,4,ice); p(5,-2,3,2,ice); p(-3,6,3,1,ice); p(13,6,3,1,ice); p(6,13,1,1,ice); p(0,0,2,2,ice); p(11,0,2,2,ice); p(0,11,2,2,ice); p(11,11,2,2,ice); } break;
        case 16: p(6,-4,1,4,{112,124,144,255}); p(5,-6,3,2,red); p(-1,5,1,4,{40,46,58,255}); p(13,5,1,4,{40,46,58,255}); p(1,3,11,8,{18,26,44,255}); break;
        case 17: p(7,-7,2,2,yel); p(6,-5,2,2,yel); p(5,-3,4,1,yel); p(7,-2,1,2,yel); p(6,0,1,1,yel); p(-3,4,2,1,yel); p(-2,6,2,1,yel); p(14,4,2,1,yel); p(13,6,2,1,yel); break;
        case 18: p(1,-2,2,4,black); p(0,-4,2,3,black); p(10,-2,2,4,black); p(11,-4,2,3,black); p(13,10,2,1,{186,24,78,255}); p(15,7,1,4,{186,24,78,255}); p(14,6,3,1,{186,24,78,255}); break;
        case 19: p(3,-3,7,3,{240,214,150,255}); p(3,-1,7,1,red); p(0,0,13,2,{214,180,110,255}); break;
        case 20: { Color land = {90,190,80,255}; in(1,3,3,3,land); in(2,2,5,1,land); in(8,2,4,3,land); in(9,5,3,2,land); in(10,8,2,2,land); in(3,10,3,2,land); in(4,1,5,1,white); in(4,11,5,1,white); } break;
        case 21: p(3,-4,1,5,{88,176,84,255}); p(9,-4,1,5,{88,176,84,255}); p(2,-6,2,2,{255,240,120,255}); p(9,-6,2,2,{255,240,120,255}); break;
        case 22: { Color blue = {36,84,190,255}; p(2,-2,9,4,blue); p(-1,1,3,11,blue); p(11,1,3,11,blue); for (int k = 0; k < 4; k++){ p(-1,2+k*3,3,1,gold); p(11,2+k*3,3,1,gold); } p(4,-2,1,4,gold); p(8,-2,1,4,gold); p(6,-4,1,4,gold); p(6,-4,1,1,red); p(6,12,1,2,gold); } break;
        case 23: p(2,-2,9,3,red); p(4,-4,7,2,red); p(7,-5,5,1,red); p(12,-5,2,3,white); p(1,0,11,2,white); in(0,8,3,5,white); in(10,8,3,5,white); in(0,10,13,3,white); p(4,12,5,1,white); break;
        case 24: { Color vio = {106,60,190,255}; p(-1,0,15,1,{74,36,146,255}); p(2,-2,9,2,vio); p(4,-4,6,2,vio); p(6,-6,4,2,vio); p(8,-7,3,1,vio); p(4,-1,1,1,yel); p(7,-3,1,1,yel); p(9,-1,1,1,yel); in(0,10,13,3,{220,220,232,255}); } break;
        case 25: p(-3,4,3,7,{140,152,178,255}); in(2,3,9,8,{44,80,140,255}); in(2,4,9,6,{255,212,40,255}); in(2,3,3,1,{150,190,240,255}); p(10,-2,1,3,{140,152,178,255}); p(10,-3,1,1,red); break;
        case 26: { Color cy = {120,236,255,255}, vi = {214,130,255,255}; p(3,-3,2,4,cy); p(6,-5,2,6,vi); p(9,-2,2,3,cy); p(3,-3,1,2,white); p(6,-5,1,3,white); in(1,8,2,2,{88,74,116,255}); in(10,4,2,2,{88,74,116,255}); in(5,11,3,1,{70,56,96,255}); } break;
        case 27: in(4,2,5,1,dgold); in(2,3,1,1,dgold); in(1,4,1,5,dgold); in(11,4,1,5,dgold); in(4,11,5,1,dgold); p(12,-3,1,5,white); p(10,-1,5,1,white); break;
        case 28: { static const Color rb[6] = {{255,96,96,255},{255,170,70,255},{255,232,90,255},{120,220,110,255},{100,180,255,255},{190,130,250,255}}; for (int k = 0; k < 6; k++) in(0,1+k*2,13,2,rb[k]); p(2,-2,8,3,black); p(1,-1,9,2,black); p(6,-3,1,1,black); } break;
        case 29: in(0,3,13,4,{246,196,150,255}); in(0,2,13,1,red); p(13,2,2,1,red); p(14,3,2,1,red); p(15,4,1,2,red); break;
        case 30: p(5,-6,2,6,org); p(3,-4,2,4,{255,90,40,255}); p(8,-5,2,5,{255,90,40,255}); p(6,-4,1,4,yel); p(5,-1,4,1,yel); p(-4,3,4,2,org); p(-3,5,3,2,{255,90,40,255}); p(-2,7,2,2,yel); p(13,3,4,2,org); p(13,5,3,2,{255,90,40,255}); p(13,7,2,2,yel); break;
        case 31: p(1,-2,11,3,{180,34,44,255}); p(3,-4,7,2,{180,34,44,255}); p(-1,0,15,2,{60,30,40,255}); p(-1,2,2,5,{180,34,44,255}); p(12,2,2,5,{180,34,44,255}); p(5,-6,1,3,gold); p(7,-6,1,3,gold); p(3,-7,2,2,gold); p(8,-7,2,2,gold); p(6,-2,1,1,gold); break;
        case 32: p(0,-2,4,4,black); p(9,-2,4,4,black); in(1,3,4,5,black); in(8,3,4,5,black); in(2,4,3,3,white); in(8,4,3,3,white); in(4,11,5,1,{206,206,220,255}); break;
        case 33: p(1,-2,3,3,{130,78,42,255}); p(9,-2,3,3,{130,78,42,255}); p(5,9,3,1,{70,38,18,255}); p(5,10,3,3,white); p(6,10,1,3,{190,190,200,255}); p(13,9,4,3,{90,54,30,255}); break;
        case 34: { Color lf = {74,160,60,255}, l2 = {112,200,80,255}; p(-1,-3,15,4,lf); p(1,-6,11,3,lf); p(2,-5,3,2,l2); p(8,-4,3,2,l2); p(-2,-1,3,3,lf); p(12,-1,3,3,lf); p(5,-3,2,2,l2); in(2,10,1,3,{94,60,34,255}); in(9,8,1,4,{94,60,34,255}); } break;
        case 35: p(2,-3,9,3,{150,156,172,255}); p(0,0,13,2,{104,110,128,255}); p(-3,-4,3,3,white); p(-2,-1,3,2,white); p(13,-4,3,3,white); p(12,-1,3,2,white); p(6,-3,1,5,gold); in(0,9,13,4,{224,130,50,255}); in(1,8,2,2,{224,130,50,255}); in(10,8,2,2,{224,130,50,255}); break;
        case 36: p(-3,0,19,2,{130,80,42,255}); p(2,-4,9,4,{160,102,56,255}); p(2,-1,9,1,dred); p(-3,-1,2,1,{130,80,42,255}); p(14,-1,2,1,{130,80,42,255}); p(6,-1,1,1,gold); break;
        case 37: p(3,-3,2,3,{120,224,250,255}); p(6,-5,2,5,{200,250,255,255}); p(9,-3,2,3,{120,224,250,255}); in(2,1,2,2,white); in(9,9,2,2,white); in(1,8,1,3,{60,164,220,255}); break;
        case 38: p(-1,0,15,2,{26,100,46,255}); p(2,-6,9,6,{40,140,64,255}); p(2,-2,9,2,black); p(5,-3,3,3,gold); p(6,-2,1,1,black); in(0,9,13,4,{230,110,30,255}); in(0,7,2,3,{230,110,30,255}); in(11,7,2,3,{230,110,30,255}); break;
        case 39: p(2,-3,3,3,{255,214,208,255}); p(6,-5,3,5,{250,190,184,255}); p(9,-2,2,2,{255,230,226,255}); in(1,1,2,2,white); in(9,2,2,1,white); in(8,10,3,1,{224,146,144,255}); in(3,9,1,2,{224,146,144,255}); break;
        case 40: p(4,-3,5,1,{156,206,240,255}); p(3,-2,7,2,{214,244,255,255}); p(5,-2,1,2,white); p(-3,1,1,3,white); p(-4,2,3,1,white); p(14,8,1,3,white); p(13,9,3,1,white); break;
        case 41: p(1,-4,2,5,gold); p(10,-4,2,5,gold); p(0,-5,2,2,gold); p(11,-5,2,2,gold); p(5,-3,3,4,{255,120,60,255}); p(6,-5,1,3,{255,120,60,255}); p(-4,8,4,1,gold); p(13,8,4,1,gold); p(-5,6,1,2,gold); p(17,6,1,2,gold); in(5,8,1,1,{14,64,38,255}); in(7,8,1,1,{14,64,38,255}); break;
        case 42: p(1,-2,11,3,{196,164,104,255}); p(3,-5,7,3,{214,184,124,255}); p(-1,0,15,2,{170,138,82,255}); p(3,-2,7,1,{110,74,40,255}); in(0,11,13,2,{190,60,44,255}); break;
        case 43: { Color sea = {60,140,220,255}; in(1,2,3,3,sea); in(8,1,4,3,sea); in(2,9,4,3,sea); in(9,8,3,3,sea); p(1,-2,11,2,gold); p(3,-4,1,2,gold); p(6,-5,1,3,gold); p(9,-4,1,2,gold); p(-2,5,2,1,white); p(13,7,2,1,white); } break;
        case 44: p(1,-2,11,4,{178,188,208,255}); p(1,2,11,1,{44,48,62,255}); in(0,3,13,5,{30,34,48,255}); p(6,-2,1,4,{126,136,160,255}); p(6,8,1,5,{126,136,160,255}); p(6,-7,2,5,red); p(8,-6,3,3,red); in(3,9,1,2,{44,48,62,255}); in(9,9,1,2,{44,48,62,255}); break;
        case 45: p(1,-3,11,4,gold); p(1,-6,2,3,gold); p(6,-7,1,4,gold); p(10,-6,2,3,gold); p(4,-4,1,1,gold); p(8,-4,1,1,gold); p(3,-2,1,1,red); p(6,-2,1,1,{60,160,255,255}); p(9,-2,1,1,red); p(1,0,11,1,dgold); in(0,11,13,2,red); break;
        case 46: for (int k = 0; k < 3; k++) p(2+k*4, k == 1 ? -6 : -4, 1, k == 1 ? 5 : 3, org); p(-4,3,3,1,org); p(-4,9,3,1,org); p(14,3,3,1,org); p(14,9,3,1,org); p(0,-2,2,2,org); p(11,-2,2,2,org); p(-1,12,2,2,org); p(12,12,2,2,org); p(-2,6,1,1,yel); p(14,6,1,1,yel); break;
        case 47: p(0,12,3,2,{226,232,252,255}); p(5,12,3,2,{226,232,252,255}); p(10,12,3,2,{226,232,252,255}); p(-3,7,3,2,{226,232,252,255}); p(13,6,3,2,{226,232,252,255}); in(2,9,2,1,{250,190,210,255}); in(9,9,2,1,{250,190,210,255}); break;
        case 48: p(1,-3,4,4,{122,200,70,255}); p(8,-3,4,4,{122,200,70,255}); p(2,-2,2,2,white); p(9,-2,2,2,white); p(3,-1,1,1,black); p(9,-1,1,1,black); in(1,9,2,1,{250,150,150,255}); in(10,9,2,1,{250,150,150,255}); break;
        case 49: in(0,1,13,2,black); in(0,10,13,2,black); p(3,-4,1,4,black); p(9,-4,1,4,black); p(2,-5,2,1,black); p(9,-5,2,1,black); p(-4,1,4,4,{224,244,255,255}); p(13,1,4,4,{224,244,255,255}); p(-3,2,2,2,white); p(14,2,2,2,white); break;
        case 50: for (int k = 0; k < 4; k++) p(k*4-1,12,2,2,{226,96,160,255}); p(-3,9,3,2,{226,96,160,255}); p(-4,7,2,2,{226,96,160,255}); p(13,9,3,2,{226,96,160,255}); p(15,7,2,2,{226,96,160,255}); in(3,1,1,1,white); in(8,2,2,2,{178,60,124,255}); in(2,9,1,1,{178,60,124,255}); break;
        case 51: p(5,-3,3,3,{58,60,70,255}); p(4,-5,5,2,{232,200,40,255}); in(1,10,3,2,{58,60,70,255}); in(5,10,3,2,{232,200,40,255}); in(9,10,3,2,{58,60,70,255}); p(-3,2,2,2,{200,255,90,255}); p(14,4,2,2,{200,255,90,255}); p(-2,-2,1,1,{200,255,90,255}); break;
        case 52: p(5,-3,3,3,{140,144,160,255}); p(7,-5,2,2,{200,170,120,255}); p(9,-6,2,2,{200,170,120,255}); p(11,-7,2,2,yel); p(12,-6,1,1,org); p(10,-7,1,1,org); break;
        case 53: p(-4,3,3,3,{240,90,54,255}); p(-3,0,2,3,{240,90,54,255}); p(-1,0,1,2,{240,90,54,255}); p(14,3,3,3,{240,90,54,255}); p(14,0,2,3,{240,90,54,255}); p(13,0,1,2,{240,90,54,255}); p(4,-2,1,2,{196,56,34,255}); p(8,-2,1,2,{196,56,34,255}); p(-2,10,2,1,{196,56,34,255}); p(13,10,2,1,{196,56,34,255}); break;
        case 54: { static const Color rb[5] = {{255,96,96,255},{255,176,70,255},{255,236,90,255},{110,220,140,255},{150,140,250,255}}; p(6,-7,1,2,gold); p(6,-5,2,3,gold); p(5,-3,3,3,yel); for (int k = 0; k < 5; k++) p(-3 + (k%2),0+k*2,3,2,rb[k]); p(0,-2,3,2,rb[4]); p(10,-2,2,3,white); in(9,9,2,1,{255,180,210,255}); in(2,9,2,1,{255,180,210,255}); } break;
        case 55: in(1,1,4,2,{104,170,70,255}); in(8,2,2,1,{104,170,70,255}); p(-3,5,3,6,{98,106,120,255}); p(13,5,3,6,{98,106,120,255}); in(2,9,1,3,{110,240,190,255}); in(3,11,2,1,{110,240,190,255}); in(10,8,1,2,{110,240,190,255}); p(3,-1,2,1,{104,170,70,255}); break;
        case 56: p(3,-4,7,4,{150,230,255,255}); p(4,-5,5,1,{150,230,255,255}); p(4,-4,2,2,white); p(-4,8,21,3,{116,128,160,255}); p(-2,11,2,1,yel); p(3,12,2,1,red); p(8,12,2,1,yel); p(13,11,2,1,red); break;
        case 57: in(4,9,5,1,{60,58,66,255}); p(4,10,1,2,white); p(6,10,1,2,white); p(8,10,1,2,white); in(5,10,1,2,{60,58,66,255}); in(7,10,1,2,{60,58,66,255}); in(9,1,1,3,{196,192,180,255}); in(10,2,1,1,{196,192,180,255}); in(2,3,4,5,{206,202,190,255}); in(7,3,4,5,{206,202,190,255}); break;
        case 58: p(-2,2,17,2,{120,84,48,255}); p(1,-3,11,5,{206,170,110,255}); p(1,0,11,2,{150,60,40,255}); p(3,-4,7,1,{226,194,136,255}); break;
        case 59: p(0,-2,13,2,{236,240,250,255}); p(-2,0,2,13,{236,240,250,255}); p(13,0,2,13,{190,198,218,255}); p(0,13,13,1,{190,198,218,255}); p(-1,-1,2,2,{236,240,250,255}); p(12,-1,2,2,{214,220,236,255}); p(-3,5,1,4,red); p(15,5,1,4,red); p(10,-5,1,3,{150,156,180,255}); p(9,-6,3,2,{255,110,80,255}); break;
        case 60: p(3,-3,1,5,{70,158,56,255}); p(9,-3,1,5,{70,158,56,255}); p(2,-5,3,3,{214,255,170,255}); p(8,-5,3,3,{214,255,170,255}); break;
        case 61: p(-4,8,5,2,{255,240,200,255}); p(12,8,5,2,{216,184,130,255}); p(-3,10,5,1,{200,162,104,255}); p(11,10,5,1,{180,142,90,255}); in(1,3,11,1,{216,176,110,255}); break;
        case 62: p(6,-4,1,3,{255,190,40,255}); p(0,-2,2,2,{255,150,30,255}); p(11,-2,2,2,{255,150,30,255}); p(-4,6,3,1,{255,190,40,255}); p(14,6,3,1,{255,190,40,255}); p(-3,1,2,1,{255,150,30,255}); p(14,1,2,1,{255,150,30,255}); p(-3,11,2,1,{255,150,30,255}); p(14,11,2,1,{255,150,30,255}); p(3,-3,1,2,{255,220,110,255}); p(9,-3,1,2,{255,220,110,255}); break;
        case 64: p(-4,3,4,1,{48,32,68,255}); p(-4,7,4,1,{48,32,68,255}); p(-3,11,3,1,{48,32,68,255}); p(13,3,4,1,{48,32,68,255}); p(13,7,4,1,{48,32,68,255}); p(13,11,3,1,{48,32,68,255}); p(-4,4,1,2,{48,32,68,255}); p(16,4,1,2,{48,32,68,255}); in(4,1,1,1,red); in(8,1,1,1,red); in(6,2,1,1,red); break;
        case 65: p(6,-3,2,3,{176,88,30,255}); p(7,-6,2,3,{226,130,54,255}); p(9,-7,3,2,{226,130,54,255}); p(12,-6,2,2,{255,240,170,255}); p(-4,8,4,3,{176,88,30,255}); p(-4,6,1,2,{226,130,54,255}); p(-2,6,1,2,{226,130,54,255}); p(13,8,4,3,{176,88,30,255}); p(14,6,1,2,{226,130,54,255}); p(16,6,1,2,{226,130,54,255}); break;
        case 66: p(0,12,2,3,{214,84,150,255}); p(3,13,2,2,{160,52,116,255}); p(6,13,1,3,{214,84,150,255}); p(8,13,2,2,{160,52,116,255}); p(11,12,2,3,{214,84,150,255}); in(2,3,1,1,{255,180,220,255}); in(9,2,2,1,{255,180,220,255}); in(10,10,1,1,{255,180,220,255}); break;
        case 67: p(1,-3,2,3,{255,226,170,255}); p(0,-5,2,2,{255,226,170,255}); p(10,-3,2,3,{255,226,170,255}); p(11,-5,2,2,{255,226,170,255}); p(-4,3,4,2,{166,30,34,255}); p(-4,5,3,2,{255,140,50,255}); p(13,3,4,2,{166,30,34,255}); p(14,5,3,2,{255,140,50,255}); p(5,-2,3,2,{255,140,50,255}); break;
        case 68: p(2,-3,9,4,{255,190,30,255}); p(2,-5,1,2,{255,190,30,255}); p(4,-5,1,2,{255,190,30,255}); p(6,-6,1,3,{255,190,30,255}); p(8,-5,1,2,{255,190,30,255}); p(10,-5,1,2,{255,190,30,255}); p(3,-1,1,1,red); p(5,-1,1,1,{80,190,255,255}); p(7,-1,1,1,{120,230,110,255}); p(9,-1,1,1,{200,110,255,255}); p(-2,10,17,3,{190,30,60,255}); break;
        case 69: p(2,-1,9,2,{90,60,40,255}); p(2,-3,4,3,{150,160,186,255}); p(7,-3,4,3,{150,160,186,255}); p(3,-2,2,1,{140,240,255,255}); p(8,-2,2,1,{140,240,255,255}); p(14,4,2,8,{150,160,186,255}); p(13,2,1,3,{150,160,186,255}); p(16,2,1,3,{150,160,186,255}); break;
        case 70: p(2,-6,9,6,{34,34,48,255}); p(0,0,13,1,{34,34,48,255}); p(2,-2,9,1,{90,140,255,255}); p(1,11,11,2,{255,204,60,255}); p(6,12,1,3,{255,230,140,255}); break;
        case 71: p(-2,4,2,5,{40,44,60,255}); p(13,4,2,5,{40,44,60,255}); p(-1,0,2,4,{40,44,60,255}); p(12,0,2,4,{40,44,60,255}); p(1,-2,11,2,{40,44,60,255}); p(-1,10,5,1,{40,44,60,255}); p(3,10,2,1,red); break;
        case 72: in(1,1,3,1,{90,255,140,255}); in(5,2,2,1,{40,160,90,255}); in(9,1,2,1,{255,80,200,255}); in(2,10,4,1,{40,160,90,255}); in(8,11,3,1,{80,220,255,255}); p(-3,3,2,2,{90,255,140,255}); p(14,8,2,1,{255,80,200,255}); p(12,-2,2,1,{80,220,255,255}); break;
        case 63: in(2,3,1,1,white); in(10,2,1,1,{255,190,230,255}); in(9,10,1,1,{150,230,255,255}); in(3,10,1,1,{255,230,150,255}); in(6,2,1,1,{190,255,220,255}); p(-3,3,1,1,white); p(15,8,1,1,{255,190,230,255}); p(5,-4,3,1,{255,240,170,255}); p(6,-5,1,3,{255,240,170,255}); p(13,-2,1,1,{150,230,255,255}); break;
    }
}
void charPixels(int c, Color* b){ // the 21 x 21 pixels of a character, without the face
    const CharArt& a = CHARS[c]; for (int y = 0; y < 13; y++) for (int x = 0; x < 13; x++) switch (SHAPES[a.shape][y][x]){ case 'o': b[(y+7)*CHW+x+4] = a.o; break; case 'w': b[(y+7)*CHW+x+4] = a.w; break; case 'y': b[(y+7)*CHW+x+4] = a.y; break; case 's': b[(y+7)*CHW+x+4] = a.s; break; }
    auto put = [&](int x, int y, int w, int h, Color k, bool inside){ for (int v = y; v < y+h; v++) for (int u = x; u < x+w; u++){ if (u < -4 || v < -7 || u > 16 || v > 13) continue; if (inside && (u < 0 || v < 0 || u > 12 || v > 12 || SHAPES[a.shape][v][u] == '.' || SHAPES[a.shape][v][u] == 'o')) continue; b[(v+7)*CHW+u+4] = k; } };
    charExtra(c, [&](int x, int y, int w, int h, Color k){ put(x, y, w, h, k, false); }, [&](int x, int y, int w, int h, Color k){ put(x, y, w, h, k, true); });
}
void threePics(const Color* b, Color* row){ for (int y = 0; y < CHW; y++) for (int x = 0; x < CHW; x++){ Color q = b[y*CHW+x]; if (!q.a) continue; Color* o = &row[y*CHW*3 + x]; o[0] = q; o[CHW] = lerpC(q, Color{255,60,44,255}, q.r+q.g+q.b < 260 ? 0.25f : 0.6f); o[2*CHW] = WHITE; } }
void makeChars(){ // three pictures side by side: normal, hot, white shape. one row for each character
    std::vector<Color> px(CHW*3*CHW*NCHAR, Color{0,0,0,0});
    for (int c = 0; c < NCHAR; c++){
        Color b[CHW*CHW] = {}; charPixels(c, b); threePics(b, &px[c*CHW*CHW*3]); }
    Image im = { px.data(), CHW*3, CHW*NCHAR, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8 }; charTex = LoadTextureFromImage(im); SetTextureFilter(charTex, TEXTURE_FILTER_POINT); SetTextureWrap(charTex, TEXTURE_WRAP_CLAMP);
}
void drawnPic(Drawn& d){ std::vector<Color> px(CHW*3*CHW, Color{0,0,0,0}); threePics(d.px, px.data()); if (!d.tex.id){ Image im = { px.data(), CHW*3, CHW, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8 }; d.tex = LoadTextureFromImage(im); SetTextureFilter(d.tex, TEXTURE_FILTER_POINT); SetTextureWrap(d.tex, TEXTURE_WRAP_CLAMP); } else UpdateTexture(d.tex, px.data()); d.fresh = false; }
void drawCharPic(int c, int pic, Vector2 o, float sx, float sy, Color tint){ if (c >= DRAWN){ Drawn& d = drawn[c-DRAWN]; if (d.fresh) drawnPic(d); DrawTexturePro(d.tex, {(float)pic*CHW, 0, (float)CHW, (float)CHW}, {o.x - 4*sx, o.y - 7*sy, CHW*sx, CHW*sy}, {0,0}, 0, tint); return; } if (!charTex.id) makeChars(); DrawTexturePro(charTex, {(float)pic*CHW, (float)c*CHW, (float)CHW, (float)CHW}, {o.x - 4*sx, o.y - 7*sy, CHW*sx, CHW*sy}, {0,0}, 0, tint); } // o = where the 13 x 13 head starts, sx sy = size of one pixel
bool faceOnly = false; // the page where you draw your skin shows the eyes and the mouth over it
void drawHead(int c, Vector2 o, float sx, float sy, int lx, int ly, int face, bool blink, float hot, Color tint = WHITE){ // face: 0 calm, 1 focused, 2 too hot, 3 hurt, 4 happy
    const CharArt& a = artOf(c); if (!faceOnly){ drawCharPic(c, 0, o, sx, sy, tint); if (hot > 0) drawCharPic(c, 1, o, sx, sy, fade(tint, hot)); }
    auto T = [&](Color k){ return Color{ (unsigned char)(k.r*tint.r/255), (unsigned char)(k.g*tint.g/255), (unsigned char)(k.b*tint.b/255), tint.a }; }; Color ink = T(a.ink), glint = T(a.ink.r+a.ink.g > 280 ? Color{255,255,255,255} : WHITE);
    auto px = [&](int x, int y, int w, int h, Color k){ DrawRectangleRec({o.x + (x+lx)*sx, o.y + (y+ly)*sy, w*sx, h*sy}, k); };
    if (a.eyes == 3){ if (blink || face == 2) px(3, 6, 7, 1, ink); else { px(3, 3, 7, 6, T({240,246,255,255})); px(4, 2, 5, 8, T({240,246,255,255})); px(5, 4, 3, 4, T(face == 3 ? Color{230,60,90,255} : Color{130,70,220,255})); px(6, 5, 1, 2, ink); px(5, 4, 1, 1, T(WHITE)); if (face == 1) px(3, 2, 7, 1, ink); if (face == 4) px(3, 7, 7, 3, T(a.y)); } return; } // the big eye has no mouth
    if (a.eyes == 1){ px(2, 4, 4, 2, ink); px(7, 4, 4, 2, ink); px(3, 6, 2, 1, ink); px(8, 6, 2, 1, ink); px(6, 4, 1, 1, ink); px(3, 4, 1, 1, T({130,190,255,255})); px(8, 4, 1, 1, T({130,190,255,255})); }
    for (int e = 0; e < 2; e++){
        auto ex = [&](int x, int w){ return e ? 13 - x - w : x; }; // the right side is a mirror of the left side
        if (a.eyes == 1){} else if (a.eyes == 2 && face != 3 && face != 4 && !blink && face != 2){ px(ex(2,3), 4, 3, 3, ink); px(ex(2,3) + (e ? 2 : 0), 4, 1, 1, glint); if (face == 1) px(ex(3,2), 3, 2, 1, ink); }
        else if (face == 3){ px(ex(3,1), 4, 1, 1, ink); px(ex(4,1), 5, 1, 1, ink); px(ex(3,1), 6, 1, 1, ink); }
        else if (face == 4){ px(ex(2,1), 5, 1, 1, ink); px(ex(3,1), 4, 1, 1, ink); px(ex(4,1), 5, 1, 1, ink); }
        else if (blink || face == 2) px(ex(3,2), 5, 2, 1, ink);
        else if (face == 1){ px(ex(3,2), 5, 2, 2, ink); px(ex(2,2), 3, 2, 1, ink); px(ex(4,1), 4, 1, 1, ink); } // eyes on the target
        else { px(ex(3,2), 4, 2, 3, ink); px(ex(3,2) + (e ? 1 : 0), 4, 1, 1, glint); }
        if (hot > 0.05f) DrawRectangleRec({o.x + (ex(1,2)+lx*0.5f)*sx, o.y + 7*sy, 2*sx, 1*sy}, fade(Color{255,60,40,255}, hot*0.6f));
    }
    if (face == 0){ px(4, 8, 1, 1, ink); px(8, 8, 1, 1, ink); px(5, 9, 3, 1, ink); }
    else if (face == 4){ px(3, 7, 1, 1, ink); px(9, 7, 1, 1, ink); px(4, 8, 1, 1, ink); px(8, 8, 1, 1, ink); px(5, 9, 3, 1, ink); }
    else if (face == 2){ px(4, 9, 1, 1, ink); px(5, 8, 1, 1, ink); px(6, 9, 1, 1, ink); px(7, 8, 1, 1, ink); px(8, 9, 1, 1, ink); }
    else px(5, 9, 3, 1, ink);
}
// the player is pixel art, 13 x 13 world pixels. his mouth never opens
void drawPlayer(){
    float t = gameTime, hot = G.overheated ? 1.f : clamp01((G.heat-0.55f)*1.6f);
    for (auto& g : A.trail){ float q = g.age/0.4f, r = 12*(1 - q*0.5f); if (len(g.p - G.pos) < 6) continue; // a dash leaves a short trail that cools down like embers
        drawCharPic(myHead(), 2, {g.p.x-r/2, g.p.y-r/2}, r/13, r/13, fade(hotColor(0.66f*(1-q) + 0.10f, 0), 0.6f*(1-q))); }
    Vector2 c = { G.pos.x, G.pos.y + A.bob }, dir = { cosf(A.gun), sinf(A.gun) }; 
    drawGun(true); if (dir.y < -0.35f) drawGun(false); // when aiming up the gun is behind the face
    float sq = std::clamp(A.squash.x*0.4f, -0.08f, 0.08f), sx = 1 + sq, sy = 1 - sq; Vector2 o = { c.x - 6.5f*sx, c.y - 6.5f*sy };
    int lx = (int)roundf(dir.x*1.3f), ly = (int)roundf(dir.y*1.2f); // he looks where you aim
    int face = A.hurt > 0 ? 3 : (A.happy > 0 ? 4 : (G.overheated ? 2 : (A.fire ? 1 : 0)));
    drawHead(myHead(), o, sx, sy, lx, ly, face, A.blink < A.blinkLen, hot);
    if (dir.y >= -0.35f) drawGun(false);
    if (A.pickup > 0.02f){ float r = 7 + (1-A.pickup)*7; DrawRing(c, r, r + 0.9f*A.pickup, 0, 360, 28, fade(Color{255,232,130,255}, A.pickup*0.8f)); }
}
void drawWorld(){
    if (G.mode == MODE_SURVIVAL){ drawSurvival(); return; }
    BeginMode2D(FX.cam);
    drawStars();
    DrawRectangleLinesEx({-2,-2,W+4.f,H+4.f}, 2, Color{58,46,82,255});
    drawGrids(); drawFlames(); drawBits(); drawSpecials();
    EndMode2D();
    addBlend(); DrawTexturePro(FX.light.texture, {0,0,(float)FX.light.texture.width,-(float)FX.light.texture.height}, {0,0,(float)FX.sw,(float)FX.sh}, {0,0}, 0, Color{76,76,76,0}); EndBlendMode();
    BeginMode2D(FX.cam); drawPlayer(); EndMode2D(); // after the glow, so the player is always easy to see
}

// ---------------- pixel fire for menus and the hud ----------------
// every dot copies the heat from the dot below it, a bit cooler and a bit to the side
struct PixelFire {
    int w, h; std::vector<uint8_t> v; std::vector<Color> px; Texture2D tex{}; float acc = 0;
    PixelFire(int w, int h) : w(w), h(h), v(w*h, 0), px(w*h) {}
    void step(float dt, float power){
        acc += std::min(dt, 0.05f)*36; if (acc < 1 && tex.id) return;
        for (; acc >= 1; acc -= 1){
            for (int x = 0; x < w; x++) v[(h-1)*w+x] = (uint8_t)(255*clamp01(power*(0.62f + 0.6f*vnoise(x*0.09f, (float)GetTime()*2.2f, 90))));
            for (int y = 0; y < h-1; y++) for (int x = 0; x < w; x++){ uint32_t r = rnd32(); int sx = std::clamp(x + (int)(r%3) - 1, 0, w-1), n = v[(y+1)*w+sx] - (int)((r>>4)%(510/h + 3)); v[y*w+x] = (uint8_t)std::max(0, n); }
        }
        for (int i = 0; i < w*h; i++){ int b = v[i]*NPAL/256; px[i] = v[i] < 14 ? Color{0,0,0,0} : PAL[0][b]; if (b == 0 && v[i] >= 14) px[i].a = 120; }
        if (!tex.id){ Image im = { px.data(), w, h, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8 }; tex = LoadTextureFromImage(im); SetTextureFilter(tex, TEXTURE_FILTER_POINT); } else UpdateTexture(tex, px.data());
    }
    void draw(Rectangle r, float a){ if (tex.id) DrawTexturePro(tex, {0,0,(float)w,(float)h}, r, {0,0}, 0, fade(WHITE, a)); }
};
PixelFire menuFire(256, 56), hudFire(320, 26);

// ================ 4. ui ================
Color UI_BG = {27,15,15,228}, UI_LINE = {120,62,34,255}, ACC = {255,160,50,255};
float uiDt = 1/60.f;
void txt(const char* t, float x, float y, float size, Color c){ DrawTextEx(fUI, t, {roundf(x), roundf(y)}, size, size*0.02f, c); }
void txtR(const char* t, float x, float y, float size, Color c){ DrawTextEx(fReg, t, {roundf(x), roundf(y)}, size, size*0.02f, c); }
int tw(const char* t, float size){ return (int)MeasureTextEx(fUI, t, size, size*0.02f).x; }
// everything in the menus can be drawn bigger: UiZoom z(1.5f); makes all that follows 1.5 times bigger, until the end of the block
float uiK = 1; Vector2 mouseUi(){ Vector2 m = mouseAt(); return { m.x/uiK, m.y/uiK }; }
struct UiZoom { UiZoom(float k){ uiK = k; rlPushMatrix(); rlScalef(k, k, 1); } ~UiZoom(){ rlPopMatrix(); uiK = 1; } };
float uS(); float bigK(){ if (TC.on) return std::max(0.5f, std::min(GetScreenHeight()/620.f, GetScreenWidth()/1000.f)); return std::clamp(std::min(GetScreenHeight()/820.f, GetScreenWidth()/1180.f), 1.f, 4.f); } // how much bigger the simple menus are on this screen
std::unordered_map<uint64_t, float> hovAnim; PixelFire btnFire(160, 16);
void pixelBlock(Rectangle r, float p, Color top, Color low){ // a box with pixel corners
    Color a = lerpC(top, low, p/r.height), b = lerpC(low, top, p/r.height); DrawRectangleRec({r.x+2*p, r.y, r.width-4*p, p}, top); DrawRectangleRec({r.x+p, r.y+p, r.width-2*p, p}, a);
    Rectangle m = { r.x, r.y+2*p, r.width, r.height-4*p }; DrawRectangleGradientEx(m, a, b, b, a); DrawRectangleRec({r.x+p, r.y+r.height-2*p, r.width-2*p, p}, b); DrawRectangleRec({r.x+2*p, r.y+r.height-p, r.width-4*p, p}, low);
}
bool button(Rectangle r, const char* t, bool enabled = true, int fs = 20){ // a piece of hot coal. it burns, and it burns brighter when the mouse is on it
    { static double last = -1; double now = GetTime(); if (now != last || !btnFire.tex.id){ last = now; btnFire.step(uiDt, 1); } }
    uint64_t key = 1469598103934665603ull; for (const char* p = t; *p; p++) key = (key ^ (uint8_t)*p) * 1099511628211ull;
    key ^= ((uint64_t)(int)r.x << 20) ^ ((uint64_t)(int)r.y << 40);
    Vector2 m = mouseUi(); bool hov = enabled && CheckCollisionPointRec(m, r);
    float& h = hovAnim[key]; h += ((hov ? 1.f : 0.f) - h) * std::min(1.f, uiDt*14);
    bool down = hov && mouseHeld(); float T = (float)GetTime(), p = std::max(2.f, floorf(std::min(r.width, r.height)/18)), g = 2.5f*h - (down ? 3.f : 0.f), flick = 0.85f + 0.15f*sinf(T*11 + (key%7));
    Rectangle q = { r.x - g, r.y - g, r.width + 2*g, r.height + 2*g }, in = { q.x+p, q.y+p, q.width-2*p, q.height-2*p };
    if (h > 0.02f){ pixelBlock({q.x-2*p, q.y-2*p, q.width+4*p, q.height+4*p}, p, fade(Color{255,120,30,255}, 0.20f*h*flick), fade(Color{255,150,40,255}, 0.34f*h*flick));
        for (int k = 0; k < 9; k++){ uint32_t s = hash32((uint32_t)key + k*77); float a = fmodf(T*(0.7f + 0.5f*(s%100)/100.f) + (s>>8)%100/100.f, 1), x = q.x + q.width*((s>>16)%1000)/1000.f + sinf(T*3+k)*4; DrawRectangleRec({x, q.y + 4 - a*r.height*0.75f, p, p}, fade(lerpC(Color{255,220,110,255}, Color{220,50,20,255}, a), h*(1-a))); } } // sparks
    pixelBlock({q.x, q.y+p+1, q.width, q.height}, p, Color{0,0,0,120}, Color{0,0,0,120});
    if (enabled) pixelBlock(q, p, lerpC(Color{128,54,26,255}, Color{255,196,84,255}, h), lerpC(Color{226,96,28,255}, Color{255,232,140,255}, h)); else pixelBlock(q, p, Color{62,50,50,255}, Color{74,60,58,255});
    if (enabled) pixelBlock(in, p, lerpC(Color{34,14,14,255}, Color{74,22,12,255}, h), lerpC(Color{78,24,12,255}, Color{160,48,14,255}, h)); else pixelBlock(in, p, Color{30,25,27,255}, Color{40,33,34,255});
    if (enabled){ float d = std::max(p, in.width/150), n = std::min(158.f, (in.width-2*p)/d), fh = (in.height-p)*(0.46f + 0.54f*h); DrawTexturePro(btnFire.tex, {(float)(key%(uint64_t)(160-(int)n)), 0, n, 16}, {in.x+p, in.y+in.height-p-fh, in.width-2*p, fh}, {0,0}, 0, fade(WHITE, 0.62f + 0.33f*h)); }
    DrawRectangleRec({in.x+p, in.y, in.width-2*p, std::max(1.f, p/2)}, Color{255,230,190,(unsigned char)(enabled ? 40 + 60*h : 14)});
    float w = (float)tw(t, (float)fs), x = r.x + r.width/2 - w/2, y = r.y + r.height/2 - fs/2.f - 1 + (down ? 1 : 0), o = std::max(1.f, fs*0.075f);
    if (enabled) for (int e = 0; e < 8; e++) txt(t, x + DX8[e]*o, y + DY8[e]*o, (float)fs, Color{40,10,6,200}); txt(t, x, y, (float)fs, enabled ? lerpC(Color{255,232,204,255}, Color{255,252,220,255}, h) : Color{134,120,116,255});
    if (hov && tapped()){ sfx(SX_TICK); return true; } return false;
}
std::string fmt(double v){
    const char* s[] = {"", "k", "m", "b", "t"}; int k=0; while (v >= 1000 && k < 4){ v/=1000; k++; }
    char b[32]; if (k==0) snprintf(b,32,"%.0f",v); else snprintf(b,32,"%.2f%s",v,s[k]); return b;
}
void panel(Rectangle r, float a = 1){
    float rnd = std::min(0.5f, 18.f / std::min(r.width, r.height));
    DrawRectangleRounded({r.x, r.y+6, r.width, r.height}, rnd, 10, fade(Color{0,0,0,110}, a));
    DrawRectangleRounded(r, rnd, 10, fade(UI_BG, a));
    DrawRectangleRounded({r.x+2, r.y+2, r.width-4, std::min(r.height*0.5f, 30.f)}, rnd, 10, fade(Color{255,255,255,8}, a));
    DrawRectangleRoundedLinesEx(r, rnd, 10, 1.2f, fade(Color{255,150,80,70}, a));
}
void bar(Rectangle r, float v, Color c){
    DrawRectangleRounded(r, 1, 8, Color{8,9,16,200});
    v = std::clamp(v, 0.f, 1.f);
    if (v > 0.005f){ Rectangle f = { r.x, r.y, std::max(r.height, r.width*v), r.height };
        DrawRectangleRounded({f.x-2, f.y-2, f.width+4, f.height+4}, 1, 8, fade(c, 0.25f));
        DrawRectangleRounded(f, 1, 8, c); DrawRectangleRounded({f.x+2, f.y+1, f.width-4, f.height*0.4f}, 1, 8, Color{255,255,255,60}); }
}

// ---------------- screens ----------------
enum Screen { S_MENU, S_SAVES, S_GAME, S_CHARS, S_ACCOUNT, S_FRIENDS, S_MODS, S_SKIN };
Screen screen = S_MENU; Mode menuMode = MODE_SURVIVAL;
float fadeA = 1, menuT = 0, pauseAnim = 0, toastAge = 0;
bool paused = false, wantQuit = false; int deleteArmed = -1; float toast = 0; std::string toastMsg;
std::vector<Vector2> stars;
bool overUI = false; // the mouse is over a button and not in the world
void toastSay(const std::string& s, float time){ toastMsg = says(s.c_str()); toast = time; toastAge = 0; }
void go(Screen s){ screen = s; fadeA = 1; menuT = 0; ShowCursor(); }
struct Ember { Vector2 p, v; float life, max; float size; };
std::vector<Ember> embers;
void drawEmbers(float dt, int sw, int sh, float rate){
    static float acc = 0; acc += dt*rate;
    while (acc > 1){ acc -= 1; Ember e; e.p = { frand()*sw, (float)sh + 10 }; e.v = { (frand()-0.5f)*30, -40 - frand()*120 }; e.max = e.life = 3 + frand()*4; e.size = 2 + (float)GetRandomValue(0,3)*2; embers.push_back(e); }
    BeginBlendMode(BLEND_ADDITIVE);
    for (auto& e : embers){ e.life -= dt; e.p.x += (e.v.x + sinf(e.life*3 + e.p.y*0.01f)*20)*dt; e.p.y += e.v.y*dt;
        float t = e.life / e.max; Color c = lerpC(Color{200,40,20,0}, Color{255,190,70,220}, t);
        DrawRectangleV({floorf(e.p.x), floorf(e.p.y)}, {e.size, e.size}, c); }
    EndBlendMode();
    embers.erase(std::remove_if(embers.begin(), embers.end(), [](const Ember& e){ return e.life <= 0; }), embers.end());
}

bool field(Rectangle r, std::string& s, const char* hint, size_t most, int kind, float f); void center(const char* t, float x, float y, float f, Color c, bool bold = false);
int charsOpen(); void openChars(Screen back); std::string friendName(); bool needSignIn(); void drawModsChip(float u, float e), onlineDeleted(const std::string& path), onlineSaved(); std::string onlineLine();
extern bool friendsOpen;
void drawMenu(){
    int sw = GetScreenWidth(), sh = GetScreenHeight(); float t = (float)GetTime(), u = std::min(sh/1080.f, sw/1300.f); menuT += uiDt; // u: the whole menu grows with the window
    float dot = std::max(1.f, roundf(1.6f*u)); for (auto& st : stars) DrawRectangleRec({floorf(st.x*sw), floorf(st.y*sh), dot, dot}, Color{200,200,255,(unsigned char)(90+70*sinf(t*2+st.x*50))});
    DrawCircleGradient(sw/2, sh + 80, sh*0.9f, Color{120,30,10,90}, Color{0,0,0,0});
    float fh = menuFire.h*(float)sw/menuFire.w; menuFire.step(uiDt, 0.85f*easeOut(menuT*1.2f)); menuFire.draw({0, sh-fh, (float)sw, fh}, 0.9f);
    drawEmbers(uiDt, sw, sh, 25);
    // logo
    float lw = 1120*u, sc = lw / logoTex.width, le = easeOut(menuT*1.6f);
    float ly = 16*u + sinf(t*1.3f)*8*u - (1-le)*40*u;
    BeginBlendMode(BLEND_ADDITIVE);
    DrawTextureEx(logoTex, {sw/2.f - lw/2, ly}, 0, sc, fade(Color{255,120,40,255}, (0.10f + 0.06f*sinf(t*7)) * le));
    EndBlendMode();
    DrawTextureEx(logoTex, {sw/2.f - lw/2, ly}, 0, sc, fade(WHITE, le));
    const int many = IPHONE ? 3 : 4; float gap = 100*u, bh = 82*u, bw = 600*u, bx = sw/2.f - bw/2, by = std::min(16*u + logoTex.height*sc + 24*u, sh - many*gap - 24*u);
    const char* labels[] = {"survival", "sandbox: limitless", "play with friends", "quit"};
    for (int k = 0; k < many; k++){ // iphone apps have no quit button
        float e = easeOut(menuT*2.5f - 0.3f - k*0.12f); if (e <= 0) continue;
        Rectangle br = { bx - (1-e)*180*u, by + k*gap, bw, bh };
        if (button(br, labels[k], true, (int)(34*u))){
            if (k < 2){ menuMode = k == 0 ? MODE_SURVIVAL : MODE_LIMITLESS; go(S_SAVES); deleteArmed = -1; }
            if (k == 2) go(S_FRIENDS); if (k == 3) wantQuit = true;
        }
    }
    // your character looks at the mouse. click on it to choose another one
    { static float hot = 0; static bool was = false; float e = easeOut(menuT*2.f - 0.5f), cx = bx - 178*u - (1-e)*200*u, cy = by + gap*1.15f; Vector2 m = mouseAt(); Rectangle area = {cx - 125*u, cy - 125*u, 250*u, 290*u};
      bool on = e > 0.5f && CheckCollisionPointRec(m, area); if (on && !was) sfx(SX_TICK, 0.4f); was = on; hot += ((on ? 1.f : 0.f) - hot)*approach(14, uiDt);
      float s = (12 + 1.6f*hot)*u, y = cy + sinf(t*(on ? 7.f : 2.2f))*(on ? 5 : 8)*u; Vector2 d = nobody(m) ? Vector2{0,0} : norm(m - Vector2{cx, y}); BeginBlendMode(BLEND_ADDITIVE); DrawCircleGradient((int)cx, (int)y, (130 + 60*hot)*u, fade(Color{255,130,40,255}, (0.16f + 0.34f*hot)*e), Color{0,0,0,0}); EndBlendMode();
      if (e > 0) drawHead(myHead(), {cx - 6.5f*s, y - 6.5f*s}, s, s, (int)roundf(d.x*1.3f), (int)roundf(d.y*1.2f), on ? 4 : 0, fmodf(t, 3.4f) < 0.12f, 0, fade(WHITE, e));
      std::string l1 = friendName().empty() ? artOf(myHead()).name : friendName(), l2 = on ? "name, account, character" : needSignIn() ? "sign in + characters" : TextFormat("%d / %d characters", charsOpen(), NCHAR); float f1 = 30*u, f2 = std::max(12.f, 20*u), w = std::max(tw(l1.c_str(), f1), tw(l2.c_str(), f2)) + 36*u, py = cy + 104*u; panel({cx - w/2, py, w, f1 + f2 + 24*u}, e);
      txt(l1.c_str(), cx - tw(l1.c_str(), f1)/2, py + 8*u, f1, fade(on ? ACC : RAYWHITE, e)); txtR(l2.c_str(), cx - tw(l2.c_str(), f2)/2, py + 14*u + f1, f2, fade(on ? Color{255,214,150,255} : Color{216,190,176,255}, e));
      if ((on && tapped()) || keyHit(KEY_C)) openChars(S_MENU); }
    drawModsChip(u, easeOut(menuT*2.f - 0.8f));
    const std::string betaText = std::string(GAME_VERSION) + (TC.on ? " beta" : " beta  -  f11 fullscreen"); const char* beta = betaText.c_str(); float f = std::max(14.f, 20*u); float by2 = sh - 92*u; panel({20*u, by2 - f*2.0f, tw(beta, f) + 1.6f*f, f*1.8f}); txtR(beta, 20*u + 0.8f*f, by2 - f*1.6f, f, Color{220,196,180,220});
}
// ---- the name of a world is the name of its file
std::string namePath(Mode m, const std::string& name){ return "saves/" + std::string(MODE_PREFIX[m]) + name + ".sav"; }
std::string cleanName(std::string s){ size_t a = s.find_first_not_of(' '); if (a == std::string::npos) return ""; s = s.substr(a, s.find_last_not_of(' ') - a + 1); for (size_t k; (k = s.find("  ")) != std::string::npos; ) s.erase(k, 1); return s; }
bool renameWorld(const std::string& from, const std::string& to){ // for the internet it is: the old world is deleted, a new one is there
    std::error_code ec; if (fs::exists(to, ec)) return false; fs::rename(from, to, ec); if (ec) return false;
    if (fs::exists(from + ".old", ec) && !fs::exists(to + ".old", ec)) fs::rename(from + ".old", to + ".old", ec); // the copy from the small earth moves too
    onlineDeleted(from); onlineSaved(); return true; }
int naming = 0; std::string nameText, nameHint, nameOld, nameBad; // 1 a new world, 2 another name for an old one (nameOld = its file)
void drawNaming(){ // the window where you write the name
    float sw = GetScreenWidth()/uiK, sh = GetScreenHeight()/uiK, x = sw/2, y = std::max(10.f, sh/2 - 190); panel({x-300, y, 600, 300}); center(naming == 1 ? "name your new world" : "rename your world", x, y+26, 36, ACC, true);
    std::string was = nameText; bool en = field({x-240, y+88, 480, 58}, nameText, nameHint.c_str(), 24, 2, 26); if (nameText != was) nameBad.clear();
    if (!nameBad.empty()) center(nameBad.c_str(), x, y+158, 18, Color{255,130,100,255}); else center("letters, numbers, spaces and - _ ( )", x, y+158, 17, Color{186,160,150,255});
    bool ok = button({x+10, y+204, 230, 56}, naming == 1 ? "start" : "save", true, 22) || en; if (button({x-240, y+204, 230, 56}, "cancel", true, 22) || keyHit(KEY_ESCAPE)){ naming = 0; return; } if (!ok) return;
    std::string n = cleanName(nameText); if (n.empty()) n = nameHint; std::string p = namePath(menuMode, n); std::error_code ec;
    if (naming == 2 && p == namePath(menuMode, nameHint)){ naming = 0; return; } // the same name
    if (fs::exists(p, ec)){ nameBad = "you already have a world with this name"; return; }
    if (naming == 1){ naming = 0; newGame(menuMode, n); go(S_GAME); paused = false; }
    else if (renameWorld(nameOld, p)){ naming = 0; deleteArmed = -1; } else nameBad = "this did not work. try another name";
}
void drawSaves(){
    { int sw = GetScreenWidth(), sh = GetScreenHeight(); menuT += uiDt; float fh = menuFire.h*(float)sw/menuFire.w; menuFire.step(uiDt, 0.45f); menuFire.draw({0, sh-fh, (float)sw, fh}, 0.55f);
    drawEmbers(uiDt, sw, sh, 8); }
    UiZoom z(bigK()); int sw = (int)(GetScreenWidth()/uiK), sh = (int)(GetScreenHeight()/uiK);
    if (menuT < 0.1f) naming = 0; if (naming){ drawNaming(); return; }
    std::string h = std::string(MODE_NAME[menuMode]);
    float he = easeOut(menuT*3);
    txt(h.c_str(), sw/2 - tw(h.c_str(),44)/2, 40 - (1-he)*20, 44, fade(ACC, he));
    txtR("your worlds", sw/2 - tw("your worlds",20)/2, 92, 20, fade(Color{170,170,190,255}, he));
    auto saves = listSaves(menuMode);
    float bw = std::min(720.f, sw - 40.f), bx = sw/2 - bw/2; const float top = 130, bottom = sh-150.f;
    if (saves.empty()) txtR("no worlds yet - make one!", sw/2 - tw("no worlds yet - make one!",20)/2, 155, 20, GRAY);
    // the list scrolls with the mouse wheel
    static float scroll = 0, scrollTo = 0; float most = std::max(0.f, saves.size()*66.f - (bottom-top)); if (menuT < 0.1f) scroll = scrollTo = 0;
    scrollTo = std::clamp(scrollTo - wheel()*100 + dragIn({0, (top-4)*uiK, (float)GetScreenWidth(), (bottom-top+4)*uiK})/uiK, 0.f, most); scroll += (scrollTo-scroll)*approach(16, uiDt);
    BeginScissorMode(0, (int)((top - 4)*uiK), GetScreenWidth(), (int)((bottom-top + 4)*uiK));
    for (int k = 0; k < (int)saves.size(); k++){
        float y = top + 5 + k*66 - scroll; if (y < top-66 || y > bottom) continue; bool inside = y > top-10 && y+56 < bottom+10;
        float e = easeOut(menuT*3 - std::min(k,12)*0.08f); bx = sw/2 - bw/2 + (1-e)*80;
        std::string nm = fs::path(saves[k]).stem().string().substr(strlen(MODE_PREFIX[menuMode]));
        panel({bx,y,bw,56}, e); float nf = std::min(24.f, 24.f*(bw-402)/std::max(1, tw(nm.c_str(), 24))); txt(nm.c_str(), bx+22, y+27-nf/2, nf, fade(RAYWHITE, e)); // long names get smaller
        if (menuMode == MODE_LIMITLESS && oldBox(saves[k]) && nm.size() < 14) txtR("(old small map)", bx+34 + tw(nm.c_str(), nf), y+19, 17, fade(Color{190,160,150,255}, e));
        if (button({bx+bw-250,y+8,110,38}, "rename", inside)) { naming = 2; nameOld = saves[k]; nameHint = nameText = nm; nameBad.clear(); }
        if (button({bx+bw-370,y+8,110,38}, "play", inside)) { if (loadGame(saves[k])) { go(S_GAME); paused=false; } }
        if (button({bx+bw-130,y+8,120,38}, deleteArmed==k ? "sure?" : "delete", inside)) {
            if (deleteArmed==k){ fs::remove(saves[k]); onlineDeleted(saves[k]); deleteArmed=-1; } else deleteArmed=k; }
    }
    EndScissorMode();
    if (most > 0){ float hh = (bottom-top)*(bottom-top)/(saves.size()*66.f); DrawRectangleRounded({sw/2 + bw/2 + 14, top, 6, bottom-top}, 1, 6, Color{255,255,255,18}); DrawRectangleRounded({sw/2 + bw/2 + 14, top + (bottom-top-hh)*scroll/most, 6, hh}, 1, 6, fade(ACC, 0.8f)); }
    bx = sw/2 - bw/2;
    if (button({bx, (float)sh-130, bw, 54}, "+  new world", true, 22)){
        int n = 1; while (fs::exists("saves/" + std::string(MODE_PREFIX[menuMode]) + "world " + std::to_string(n) + ".sav")) n++;
        naming = 1; nameHint = "world " + std::to_string(n); nameText.clear(); nameBad.clear(); // nothing written = this name
    }
    { std::string l = onlineLine(); if (!l.empty()) txtR(l.c_str(), bx + 180, sh-52.f, 17, Color{190,170,160,255}); }
    if (button({bx, (float)sh-66, 160, 46}, "back") || keyHit(KEY_ESCAPE)) go(S_MENU);
}
int keyOf(int k){ return k == 9 ? KEY_ZERO : KEY_ONE + k; } // the number keys: 1 2 3 ... 9 0
void equip(int k){ if (G.equipped == k) return; sfx(SX_THUD, 0.35f, 9); G.equipped = k; A.pop.v += 9; A.kick.v -= 14; A.squash.v += 1.5f; }
const int PALETTE[] = { M_GRASS, M_LEAF, M_WOOD, M_ICE, M_SAND, M_ROCK, M_STONE, M_ORE, M_SHINY, M_METAL, M_CRYSTAL, M_WATER };
bool barOpen = true; void openFree(int k); float limK(){ return TC.on ? std::max(0.5f, std::min(GetScreenHeight()/620.f, GetScreenWidth()/1120.f)) : bigK(); }
void drawLimitlessBar(){
    int sw = (int)(GetScreenWidth()/uiK), sh = (int)(GetScreenHeight()/uiK);
    Rectangle r = { sw/2.f - 430, TC.on ? 10.f : (float)sh - 192, 860, 180 }; touchUI({r.x*uiK, r.y*uiK, r.width*uiK, r.height*uiK}); panel(r);
    const char* tools[] = {say("flame (f)", "flame"), say("draw (b)", "draw"), say("erase (x)", "erase")};
    for (int k=0;k<3;k++){ Rectangle br = { r.x+10, r.y+8+k*32, 120, 28 };
        if (button(br, tools[k], true, 16)) G.tool = k; if (G.tool==k) DrawRectangleLinesEx(br, 2, ACC); }
    for (int k=0;k<12;k++){ int m = PALETTE[k]; Rectangle sr = { r.x+145+k*44, r.y+10, 38, 38 };
        DrawRectangleRec(sr, MATS[m].col); if (G.brushMat==m) DrawRectangleLinesEx({sr.x-3,sr.y-3,sr.width+6,sr.height+6},3,ACC);
        if (CheckCollisionPointRec(mouseUi(), sr)){ txt(MATS[m].name, (int)sr.x, (int)sr.y-22, 16, RAYWHITE); if (tapped()){ G.brushMat=m; G.tool=1; } } }
    char b[64]; snprintf(b,64,say("brush %d  ( [ / ] )", "brush %d"), G.brush); txt(b,(int)r.x+145,(int)r.y+56,16,LIGHTGRAY); if (TC.on){ if (button({r.x+230, r.y+50, 44, 28}, "-", true, 20)) G.brush = std::max(1, G.brush - (G.brush > 10 ? 4 : 1)); if (button({r.x+280, r.y+50, 44, 28}, "+", true, 20)) G.brush = std::min(60, G.brush + (G.brush >= 10 ? 4 : 1)); }
    const char* over = nullptr; float ox = 0; for (int k = 0; k < NW; k++){ if (!isWep(k)) continue; Rectangle br = { r.x+145+(k%22)*32.1f, r.y+80+(k/22)*32, 30.6f, 30 }; bool hov = CheckCollisionPointRec(mouseUi(), br), on = G.equipped == k; DrawRectangleRounded(br, 0.2f, 6, on ? Color{84,48,24,255} : (hov ? Color{66,38,30,255} : Color{40,23,22,255})); drawGunAt(k, {br.x + (k == WP_LIGHTER ? 3.f : 5.f), br.y + 19}, -0.3f, k == WP_LIGHTER ? 2.6f : 1.8f, false, true); if (on) DrawRectangleRoundedLinesEx(br, 0.2f, 6, 2, ACC);
        if (hov){ over = WEAPONS[k].name; ox = br.x; if (tapped()){ equip(k); G.tool = 0; } } }
    txtR(over ? over : TextFormat(say("now: %s    keys 1 to 0: ten favorites", "now: %s"), WEAPONS[G.equipped].name), (int)r.x+(TC.on ? 340 : 300), (int)r.y+56, 16, over ? ACC : LIGHTGRAY); (void)ox;
    if (G.free){ const char* t[] = {say("map (m)", "map"), say("space (r)", "space"), say("blocks (g)", "blocks")}; for (int k = 0; k < 3; k++) if (button({r.x+r.width-112, r.y+8+k*24.f, 102, 22}, t[k], true, 15)) openFree(k); return; }
    if (button({r.x+r.width-110, r.y+8, 100, 28}, "new map", true, 16)) { generate(); G.totalSolid=0; G.destroyed=0; rebuildDerived(); Clr.at = G.pos; Clr.reveal = 0; }
    if (button({r.x+r.width-110, r.y+42, 100, 28}, "clear all", true, 16)) { freeChunks(); G.map.mat.assign(W*H,0); G.totalSolid=0; G.destroyed=0; rebuildDerived(); G.totalSolid=0; }
}

// ---------------- one step of the game: input, physics, animation ----------------
void animatePlayer(float dt, bool wasFire){
    if (A.fire && !wasFire){ A.kick.v += 26; G.vel = G.vel - Vector2{cosf(A.gun), sinf(A.gun)}*(WEAPONS[G.equipped].recoil*6); }
    A.firing += ((A.fire ? 1.f : 0.f) - A.firing)*approach(A.fire ? 3.f : 2.f, dt);
    A.kick.step(A.fire ? 0.7f : 0, 520, 26, dt); A.squash.step(0, 420, 15, dt); A.pop.step(0, 340, 17, dt); A.tilt.step(G.vel.x/120, 160, 16, dt);
    A.blink -= dt; if (A.blink < 0) A.blink = 2.2f + frand()*3; A.bumpT -= dt; A.pickup = std::max(0.f, A.pickup - dt*3.2f);
    A.bob = sinf(gameTime*2.2f)*0.5f; A.hurt -= dt; A.happy -= dt;
    // trail
    for (auto& g : A.trail) g.age += dt; while (!A.trail.empty() && A.trail.front().age > 0.4f) A.trail.erase(A.trail.begin());
    if (len(G.pos - A.lastGhost) > 6.5f){ A.lastGhost = G.pos; if (!inBoat && (dashT > 0 || len(G.vel) > 260)) A.trail.push_back({{G.pos.x, G.pos.y + A.bob}, 0}); if (frand() < 0.5f) addBit(B_HOT, G.pos + rndDir()*3, G.vel*-0.12f + rndDir()*6, 0.4f + 0.4f*frand(), 0.6f, WHITE, 0.7f); }
    // small flame at the gun, steam and sweat when it is too hot
    Vector2 tip = nozzle(), dir = {cosf(A.gun), sinf(A.gun)}; static float pilot = 0; pilot += dt*34;
    for (; pilot > 1; pilot -= 1) if (!A.fire && !G.overheated && WEAPONS[G.equipped].kind != K_SWORD && WEAPONS[G.equipped].kind != K_WAVE && WEAPONS[G.equipped].kind != K_DISC && !(limitless() && G.tool != 0)){ bool l = G.equipped == 0; addPuff(P_FIRE, tip + dir*0.8f, dir*(l ? 4.f : 9.f) + G.vel*0.8f + Vector2{frandS()*3, l ? -12.f : -3.f}, 0.16f + 0.1f*frand(), 1.0f, l ? 2.0f : 1.5f, 1, 0.75f, (uint8_t)WEAPONS[G.equipped].pal); }
    if (G.overheated){ if (frand() < dt*16) addPuff(P_STEAM, tip, dir*6 + Vector2{frandS()*6, -16}, 0.6f + 0.5f*frand(), 1.2f, 5, 1, 0.55f); if (frand() < dt*6) addBit(B_DROP, G.pos + Vector2{frandS()*4, -4}, {frandS()*26, -26}, 0.4f, 0.9f, Color{140,205,255,255}); }
}
void mixFire(); bool barShown(); bool busyMove(); bool busyNow(); // mixFire: how loud the fire is. busyNow: a bad moment for saving (boss fight, traveling)
Vector2 touchAim(){ // where the right stick points to. when you draw or build: the finger
    if (TC.mode == 2 && TC.drawing) return TC.world; float u = uS(); Vector2 me = FX.cam.zoom > 0 ? GetWorldToScreen2D(G.pos, FX.cam) : Vector2{GetScreenWidth()/2.f, GetScreenHeight()/2.f}; static float far = 150; if (TC.aiming) far = 90 + 230*TC.pull; return me + TC.dir*(far*u);
}
int touchMode(){ if (screen != S_GAME || paused || craftOpen || mapOpen || pauseAnim > 0.3f) return 0; return buildOn || (limitless() && G.tool != 0) ? 2 : 1; }
void gameUpdate(float dt){
    int sh = GetScreenHeight(), sw = GetScreenWidth(); bool lim = limitless(), surv = G.mode == MODE_SURVIVAL; menuT += dt; if (slowT > 0){ slowT -= dt; dt *= 0.3f; } // slow motion for big moments
    if (surv) survivalMenus(dt); else if (keyHit(KEY_ESCAPE)) paused = !paused;
    if (!paused) friendsOpen = false;
    pauseAnim += ((paused ? 1.f : 0.f) - pauseAnim) * std::min(1.f, dt*12);
    Vector2 mouse = TC.on ? touchAim() : mouseAt();
    overUI = TC.on ? paused || craftOpen || mapOpen : surv ? survivalUI(mouse) : paused || (mouse.y > sh-176*bigK() && fabsf(mouse.x - sw/2.f) < 435*bigK());
    bool wasFire = A.fire; if (paused || craftOpen || mapOpen){ A.fire = false; mixFire(); return; }
    gameTime += dt; ensureTargets(); updateCam(); mouseW = GetScreenToWorld2D(mouse, FX.cam);

    // input
    Vector2 in{0,0};
    if (IsKeyDown(KEY_W)||IsKeyDown(KEY_UP)) in.y -= 1; if (IsKeyDown(KEY_S)||IsKeyDown(KEY_DOWN)) in.y += 1;
    if (IsKeyDown(KEY_A)||IsKeyDown(KEY_LEFT)) in.x -= 1; if (IsKeyDown(KEY_D)||IsKeyDown(KEY_RIGHT)) in.x += 1;
    in = norm(in); if (TC.on && len(TC.move) > 0) in = TC.move; float zs = sh/1080.f;
    float wh = wheel(); if (wh != 0) C.want *= wh > 0 ? 1.12f : 0.89f;
    if (keyHit(KEY_C) && !(surv && busyNow())) openChars(S_GAME);
    if (keyHit(KEY_EQUAL)||keyHit(KEY_KP_ADD)) C.want *= 1.2f; if (keyHit(KEY_MINUS)||keyHit(KEY_KP_SUBTRACT)) C.want /= 1.2f;
    C.want = std::clamp(C.want, surv ? std::max(sw/736.f, 2.6f*zs) : 0.7f*zs, 9.f*zs);
    for (int k=0;k<10;k++) if (G.slot[k] >= 0 && keyHit(keyOf(k)) && G.owned[G.slot[k]] && !buildOn) { equip(G.slot[k]); if (lim) G.tool = 0; }
    if (lim){
        if (keyHit(KEY_F)) G.tool = 0, buildOn = false; if (keyHit(KEY_B)) G.tool = 1, buildOn = false; if (keyHit(KEY_X)) G.tool = 2, buildOn = false;
        if (keyHit(KEY_LEFT_BRACKET)) G.brush = std::max(1, G.brush-1);
        if (keyHit(KEY_RIGHT_BRACKET)) G.brush = std::min(60, G.brush+1);
    }
    bool press = aimHeld() && !overUI;
    if (lim && G.tool != 0 && !buildOn && !(surv && busyMove())){ if (press) paint(mouseW, G.tool==2); if (rightHeld() && !overUI) paint(mouseW, true); press = false; }
    if (surv) press = survivalKeys(in, press);

    // heat of the weapon
    const Weapon& w = WEAPONS[G.equipped]; if (lim){ G.heat = 0; G.overheated = false; }
    A.fire = press && !G.overheated;
    float burnt = w.shot > 0 ? shotHeat : (A.fire ? dt : 0.f); shotHeat = 0; if (surv && !lim && feverT <= 0 && !coolFire) G.heat += burnt*RULE.heat/(w.heat*(1 + 0.25f*G.upg[0])); // weapons with single shots pay for every shot
    if (A.fire || burnt > 0){ C.shake = std::max(C.shake, w.shake);
        if (G.heat >= 1){ G.heat = 1; G.overheated = true; A.kick.v += 40; A.squash.v += 5; jolt(0.3f); sfx(SX_OVER); for (int k = 0; k < 14; k++) addPuff(P_STEAM, nozzle(), rndDir()*(10+20*frand()), 0.6f + 0.7f*frand(), 1.5f, 6, 1.4f, 0.6f); } }
    else { G.heat -= dt*(1.f/8.f)*(1 + 0.15f*G.upg[1]) * (G.overheated ? 1.f : 1.6f); if (G.heat <= 0){ G.heat = 0; G.overheated = false; } }

    // physics, in small steps
    int steps = std::clamp((int)ceilf(dt*240 - 0.01f), 1, 8); float h = dt/steps; if (!surv) playerSpeed = 1; // about 240 per second, so it plays the same on every screen
    for (int k = 0; k < steps; k++){
        A.lastNozzle = nozzle(); A.lastGun = A.gun;
        stepPlayer(h, in);
        Vector2 d = mouseW - gunBase(); if (len(d) > 3) A.gun += remainderf(atan2f(d.y, d.x) - A.gun, 6.28318f)*approach(38, h);
        buildGas(); stepPuffs(h); stepWeapon(h); // new flame after the old one moved, so there is no gap at the gun
        stepBits(h); stepChunks(h);
    }
    static float heatAcc = 0, fireAcc = 0, looseAcc = 0; heatAcc += dt; fireAcc += dt; looseAcc += dt;
    for (; heatAcc >= 1/40.f; heatAcc -= 1/40.f){ heatTick(G.map, nullptr); for (auto& b : G.chunks) heatTick(b, &b); }
    for (; fireAcc >= 1/30.f; fireAcc -= 1/30.f){ fireTick(G.map, nullptr); for (auto& b : G.chunks) fireTick(b, &b); }
    mixFire(); if (surv) survivalUpdate(dt);
    if (looseAcc > 1/60.f){ looseAcc = 0; if (surv) settle(); else findLoosePieces(); splitChunks(); }
    animatePlayer(dt, wasFire);

    // camera: follows softly and looks a little towards the mouse
    C.zoom += (C.want - C.zoom)*approach(9, dt); C.shake = std::max(0.f, C.shake - dt*1.9f);
    Vector2 look = G.pos + Vector2{mouse.x - sw/2.f, mouse.y - sh/2.f}*(0.05f/C.zoom); if (surv) look = look + G.vel*0.09f; C.p = C.p + (look - C.p)*approach(13, dt); // and ahead when you fly fast

    stepReveal(dt);
    G.autosave += dt; if (G.autosave > 60 && !(surv && busyNow())){ G.autosave = 0; bool ok = saveGame(); toastSay(ok ? "autosaved" : "could not save! is the disk full?", ok ? 1.2f : 3); }
}
bool flying();
void drawCrosshair(){
    bool aim = !overUI && !paused && !buildOn && !flying() && (!TC.on || TC.aiming || TC.drawing); if (aim && !IsCursorHidden()) HideCursor(); if (!aim && IsCursorHidden()) ShowCursor(); if (!aim) return;
    Vector2 m = TC.on ? touchAim() : mouseAt(); float k = TC.on ? uS() : FX.sh/1080.f; bool paintTool = limitless() && G.tool != 0; Color c = G.overheated ? Color{255,80,60,255} : Color{255,246,226,255};
    if (paintTool){ BeginMode2D(FX.cam); DrawRing(mouseW, (float)G.brush, G.brush + 1.4f/C.zoom*k, 0, 360, 48, G.tool==2 ? Color{255,90,80,255} : WHITE); EndMode2D(); DrawCircleV(m, 2.5f*k, WHITE); return; }
    float gap = (6 + 5*A.firing + A.pickup*2)*k, l = 7*k, t = 2.4f*k;
    for (int pass = 0; pass < 2; pass++){ float o = pass ? 0 : 1.4f*k; Color q = pass ? c : Color{0,0,0,150};
        DrawRectangleRec({m.x-gap-l-o, m.y-t/2-o, l+2*o, t+2*o}, q); DrawRectangleRec({m.x+gap-o, m.y-t/2-o, l+2*o, t+2*o}, q); DrawRectangleRec({m.x-t/2-o, m.y-gap-l-o, t+2*o, l+2*o}, q); DrawRectangleRec({m.x-t/2-o, m.y+gap-o, t+2*o, l+2*o}, q); }
    DrawCircleV(m, 1.6f*k, c);
    if (G.heat > 0.02f){ float r = gap + l + 5*k; DrawRing(m, r, r + 2.6f*k, -90, 270, 40, Color{0,0,0,70}); DrawRing(m, r, r + 2.6f*k, -90, -90 + 360*G.heat, 40, G.overheated ? RED : lerpC(Color{255,210,60,230}, Color{255,60,30,255}, G.heat)); }
}

// ---------------- draw the game screen ----------------
void soundSliders(float x, float y, float w); void checkAchs(float dt); void drawAchNews();
void drawTouch(float dt); void drawFriendsPanel();
void gameDraw(float dt){
    bool lim = G.mode == MODE_LIMITLESS, surv = G.mode == MODE_SURVIVAL; checkAchs(dt); drawWorld(); if (surv) survivalScreen(dt); if (barShown()){ UiZoom z(limK()); drawLimitlessBar(); }
    { UiZoom z(TC.on ? (surv ? uS() : limK()) : surv ? std::max(1.f, GetScreenHeight()/1080.f) : bigK()); int sw = (int)(GetScreenWidth()/uiK), sh = (int)(GetScreenHeight()/uiK);
    float slide = (1-easeOut(menuT*2.2f - 0.3f))*110; // the hud slides in
    if (lim){
        if (!TC.on){ std::string l = "LIMITLESS  -  " + G.worldName; panel({14, 14-slide, std::max(360.f, tw(l.c_str(), 20) + 32.f), 48}); txt(l.c_str(), 30, 27-slide, 20, ACC); }
        if (barOpen || !TC.on) drawLimitlessBar();
    }
    if (!surv && !TC.on) txtR("wasd move   mouse aim   click fire   wheel zoom   esc menu", 18, 70 - slide, 15, Color{150,150,170,170});
    if (toast > 0){ toast -= dt; toastAge += dt;
        float e = easeOut(toastAge*5) * std::min(1.f, toast*3); float ts = 24; int w = tw(toastMsg.c_str(), ts) + 50; if (w > sw-20){ ts *= (sw-70)/(float)(w-50); w = sw-20; }
        Rectangle tr = { sw/2.f - w/2, -50 + e*(TC.on ? (surv && !barShown() ? 140 : barOpen ? 232 : 80) : 80), (float)w, 46 };
        panel(tr, e); txt(toastMsg.c_str(), tr.x+25, tr.y+23-ts/2, ts, fade(ACC, e)); }
    }
    if (TC.on) drawTouch(dt); drawAchNews();
    if (friendsOpen && pauseAnim > 0.02f && G.mode == MODE_SURVIVAL){ UiZoom z(bigK()); drawFriendsPanel(); }
    else if (pauseAnim > 0.02f){ UiZoom z(bigK()); int sw = (int)(GetScreenWidth()/uiK), sh = (int)(GetScreenHeight()/uiK);
        float e = easeOut(pauseAnim);
        DrawRectangle(0,0,sw,sh,Color{0,0,0,(unsigned char)(160*e)});
        const float fr = G.mode == MODE_SURVIVAL ? 60.f : 0.f; float bx = sw/2.f-150, by = sh/2.f-172-fr/2 + (1-e)*40;
        panel({bx-30, by-90, 360, 448+fr}, e);
        txt("paused", sw/2-tw("paused",40)/2, (int)by-70, 40, fade(ACC, e));
        if (paused && button({bx,by,300,50}, "resume")) paused = false;
        if (button({bx,by+64,300,50}, "save")) { bool ok = saveGame(); toastSay(ok ? "saved" : "could not save! is the disk full?", ok ? 1.5f : 3); }
        if (paused && button({bx,by+128,300,50}, "characters")) openChars(S_GAME);
        if (fr > 0 && paused && button({bx,by+192,300,50}, "play with friends")) friendsOpen = true; by += fr*64/60;
        if (button({bx,by+192,300,50}, "save & quit to menu")) { if (saveGame()){ onlineSaved(); menuMode = limitless() ? MODE_LIMITLESS : G.mode; go(S_SAVES); paused = false; mixFire(); } else toastSay("could not save! is the disk full?", 3); }
        soundSliders(bx, by+264, 300);
    }
    if (screen == S_GAME) drawCrosshair(); else if (IsCursorHidden()) ShowCursor();
}

// ================ 5. sound ================
// there are no sound files: every sound is made with math while the game runs.
// the game only puts short notes in a queue (sfx), the sound card asks for the next samples in its own thread (audioFill)
const int SR = 48000;
struct SoundEvent { uint8_t id; float vol, step; } soundQ[256]; std::atomic<uint32_t> soundIn{0}, soundOut{0};
struct SoundMix { std::atomic<float> fire{0}, burn{0}, wind{0}, sea{0}, cave{0}, night{0}, birds{0}, boss{0}, volume{0.8f}, music{0.5f}; std::atomic<int> weapon{0}; } Mix; // how loud everything is right now, 0..1
void sfx(int id, float vol, float step){
    if (vol < 0.02f) return; uint32_t a = soundIn.load(std::memory_order_relaxed); if (a - soundOut.load(std::memory_order_acquire) >= 255) return; // full: skip it
    soundQ[a&255] = {(uint8_t)id, vol, step}; soundIn.store(a+1, std::memory_order_release);
}
// one simple tone or a bit of noise. t starts below 0 when it has to wait
struct Voice { float t, len, att, f0, f1, vol, pan, noise, hard, c0, c1, res, echo, curve, ph, lo, ba, env; };
const int VOICES = 60; Voice voices[VOICES] = {}; uint32_t audioRnd = 77777;
static inline float arnd(){ audioRnd ^= audioRnd<<13; audioRnd ^= audioRnd>>17; audioRnd ^= audioRnd<<5; return (audioRnd>>8)*(1.f/16777216.f); }
static inline float noteHz(float n){ return 261.63f*powf(2, n/12); } // 0 = the c in the middle of a piano
static inline float scaleNote(int k){ static const float P[5] = {0,2,4,7,9}; int o = k >= 0 ? k/5 : -((4-k)/5); return P[k - o*5] + 12*o; } // these five notes always sound nice together
Voice& voice(float wait, float len, float vol, float f0, float f1){
    int best = 0; float left = 1e9f; for (int k = 0; k < VOICES; k++){ float l = voices[k].len <= 0 ? -1 : voices[k].len - voices[k].t; if (l < left){ left = l; best = k; if (l < 0) break; } }
    Voice& v = voices[best]; v = Voice{}; v.t = -wait; v.len = len; v.att = 0.002f; v.f0 = f0; v.f1 = f1; v.vol = vol; v.res = 0.9f; v.echo = 0.12f; v.curve = 5; return v;
}
void bell(float wait, float hz, float len, float vol, float echo, float pan = 0){ static const float P[3] = {1, 2.76f, 5.4f}, L[3] = {1, 0.55f, 0.28f}, A3[3] = {1, 0.38f, 0.18f}; for (int k = 0; k < 3; k++){ if (hz*P[k] > 9000) break; Voice& v = voice(wait, len*L[k], vol*A3[k], hz*P[k], hz*P[k]); v.echo = echo; v.pan = pan; } }
void puffNoise(float wait, float len, float vol, float c0, float c1, float res = 0.9f, float att = 0.002f){ Voice& v = voice(wait, len, vol, 100, 100); v.noise = 1; v.c0 = c0; v.c1 = c1; v.res = res; v.att = att; }
void startSound(int id, float vol, float step){
    float r = arnd(), pan = (arnd()-0.5f)*0.5f, up = powf(2, step/12);
    switch (id){
        case SX_TICK: voice(0, 0.035f, 0.16f*vol, 1500, 1100); break;
        case SX_NO: for (int k = 0; k < 2; k++){ Voice& v = voice(k*0.1f, 0.09f, 0.16f*vol, 190, 176); v.hard = 0.7f; v.c0 = v.c1 = 1400; } break;
        case SX_PICK: { float hz = noteHz(scaleNote((int)std::min(step, 15.f)) + 12); Voice& v = voice(0, 0.24f, 0.17f*vol, hz, hz); v.echo = 0.35f; v.pan = pan; Voice& w = voice(0, 0.09f, 0.07f*vol, hz*2, hz*2); w.echo = 0.35f; w.pan = pan; } break;
        case SX_VEIN: bell(0, noteHz(scaleNote((int)std::min(step, 14.f)) + 12), 0.5f, 0.20f*vol, 0.5f, pan); break;
        case SX_COOL: { Voice& v = voice(0, 0.5f, 0.14f*vol, 660, 200); v.echo = 0.4f; puffNoise(0, 0.6f, 0.10f*vol, 5000, 900); } break;
        case SX_FEVER: { static const float N[6] = {0,4,7,12,16,19}; for (int k = 0; k < 6; k++){ Voice& v = voice(k*0.05f, 0.5f, 0.17f*vol, noteHz(N[k]), noteHz(N[k])); v.hard = 0.35f; v.c0 = 5000; v.c1 = 1200; v.echo = 0.5f; v.pan = (k%2 ? 0.4f : -0.4f); } puffNoise(0, 0.8f, 0.32f*vol, 250, 5200, 0.7f, 0.25f); voice(0.28f, 0.7f, 0.5f*vol, 130, 42); } break;
        case SX_CHEST: { static const float N[8] = {0,4,7,11,12,16,19,24}; for (int k = 0; k < 8; k++) bell(0.05f + k*0.06f, noteHz(N[k]+12), 0.7f, 0.12f*vol, 0.6f, k%2 ? 0.35f : -0.35f); puffNoise(0, 0.12f, 0.22f*vol, 1800, 500); voice(0, 0.14f, 0.3f*vol, 180, 90); } break;
        case SX_CRATE: puffNoise(0, 0.15f, 0.42f*vol, 3000, 400); voice(0, 0.16f, 0.45f*vol, 180, 66); for (int k = 0; k < 3; k++) puffNoise(0.02f + arnd()*0.12f, 0.03f, 0.25f*vol, 2200 + 1800*arnd(), 1500, 0.35f); break;
        case SX_CRACK: puffNoise(0, 0.022f + 0.03f*r, 0.32f*vol, 900 + 2600*r, 700 + 900*r, 0.3f); if (r > 0.7f) puffNoise(0.02f + 0.03f*arnd(), 0.02f, 0.22f*vol, 3400, 1600, 0.3f); break;
        case SX_CLINK: { float hz = 1900 + 1900*r; Voice& v = voice(0, 0.13f, 0.12f*vol, hz, hz*0.995f); v.echo = 0.3f; v.pan = pan; Voice& w = voice(0, 0.07f, 0.05f*vol, hz*1.51f, hz*1.5f); w.pan = pan; } break;
        case SX_SOFT: puffNoise(0, 0.08f, 0.55f*vol, 1500, 420); break;
        case SX_METAL: { float hz = 700 + 500*r; static const float P[3] = {1,1.52f,2.41f}; for (int k = 0; k < 3; k++){ Voice& v = voice(0, 0.18f - 0.04f*k, 0.10f*vol, hz*P[k], hz*P[k]); v.hard = 0.15f; v.pan = pan; v.echo = 0.25f; } puffNoise(0, 0.02f, 0.16f*vol, 5200, 2200); } break;
        case SX_ROCK: puffNoise(0, 0.05f + 0.04f*r, 0.50f*vol, 1500 + 800*r, 280); voice(0, 0.07f, 0.26f*vol, 150 + 40*r, 74); break;
        case SX_BOOM: puffNoise(0, 1.5f, 0.95f*vol, 2600, 80); voice(0, 1.1f, 0.95f*vol, 98, 27); puffNoise(0, 0.16f, 0.45f*vol, 7000, 900); for (int k = 0; k < 7; k++) puffNoise(0.15f + arnd()*0.7f, 0.05f, 0.22f*vol, 900 + 1800*arnd(), 300, 0.4f); break;
        case SX_FALL: { Voice& v = voice(0, 2.2f, 0.08f*vol, 1900, 260); v.curve = 0.6f; v.echo = 0.4f; puffNoise(0, 2.2f, 0.16f*vol, 600, 3000, 0.4f, 1.4f); } break;
        case SX_HURT: { Voice& v = voice(0, 0.2f, 0.26f*vol, 340, 120); v.hard = 0.8f; v.c0 = 2200; v.c1 = 600; voice(0, 0.17f, 0.5f*vol, 125, 48); } break;
        case SX_DIE: { Voice& v = voice(0, 1.0f, 0.22f*vol, 460, 62); v.hard = 0.7f; v.c0 = 2600; v.c1 = 300; v.echo = 0.5f; v.curve = 2.5f; puffNoise(0, 0.8f, 0.35f*vol, 1800, 90); for (int k = 0; k < 4; k++) voice(0.1f + k*0.11f, 0.12f, 0.14f*vol, noteHz(7 - k*3.f), noteHz(6 - k*3.f)); } break;
        case SX_GOAL: { static const float N[3] = {7,12,16}; for (int k = 0; k < 3; k++) bell(k*0.085f, noteHz(N[k]+12), 0.7f, 0.15f*vol, 0.55f, (k-1)*0.3f); } break;
        case SX_POP: voice(0, 0.10f, 0.32f*vol, 230*up, 940*up); puffNoise(0, 0.12f, 0.28f*vol, 3400, 600); bell(0.03f, noteHz(scaleNote((int)(r*6)) + 12), 0.3f, 0.08f*vol, 0.4f, pan); break;
        case SX_THUD: voice(0, 0.17f, 0.55f*vol, 118*up, 46*up); puffNoise(0, 0.08f, 0.24f*vol, 700, 160); break;
        case SX_SLIME: voice(0, 0.12f, 0.24f*vol, 150*up, 420*up); voice(0.09f, 0.15f, 0.20f*vol, 400*up, 170*up); puffNoise(0, 0.08f, 0.08f*vol, 900, 400); break;
        case SX_WHOOSH: puffNoise(0, 0.34f, 0.34f*vol, 380*up, 2300*up, 0.45f, 0.10f); break;
        case SX_DASH: puffNoise(0, 0.24f, 0.36f*vol, 2800, 500, 0.5f, 0.02f); voice(0, 0.12f, 0.14f*vol, 260, 620); break;
        case SX_ANVIL: { static const float P[4] = {1,1.58f,2.24f,3.14f}; for (int k = 0; k < 4; k++){ Voice& v = voice(0, 0.7f - 0.13f*k, (0.17f - 0.035f*k)*vol, 880*up*P[k], 880*up*P[k]); v.echo = 0.45f; } voice(0, 0.12f, 0.5f*vol, 150, 60); puffNoise(0, 0.03f, 0.35f*vol, 7000, 2500); } break;
        case SX_WIN: { static const float N[6] = {0,4,7,12,16,19}; for (int k = 0; k < 6; k++){ bool chord = k >= 3; Voice& v = voice(chord ? 0.36f : k*0.12f, chord ? 1.6f : 0.22f, 0.15f*vol, noteHz(N[k]), noteHz(N[k])); v.hard = 0.45f; v.c0 = 4200; v.c1 = 900; v.echo = 0.5f; v.pan = (k%3-1)*0.35f; v.curve = chord ? 3.f : 5.f; } voice(0.36f, 1.3f, 0.35f*vol, noteHz(-24), noteHz(-24)); for (int k = 0; k < 5; k++) bell(0.45f + k*0.07f, noteHz(scaleNote(10+k)), 0.8f, 0.07f*vol, 0.7f, k%2 ? 0.5f : -0.5f); } break;
        case SX_ROAR: { puffNoise(0, 1.7f, 0.9f*vol, 700, 120, 0.4f, 0.12f); for (int k = 0; k < 2; k++){ Voice& v = voice(0, 1.6f, 0.34f*vol, 84 + k*3.f, 44); v.hard = 1; v.c0 = 1400; v.c1 = 260; v.att = 0.1f; v.curve = 2.5f; v.echo = 0.5f; } } break;
        case SX_FOUND: { static const float N[4] = {0,7,14,16}; for (int k = 0; k < 4; k++){ Voice& v = voice(k*0.09f, 1.5f, 0.13f*vol, noteHz(N[k]), noteHz(N[k])); v.echo = 0.7f; v.att = 0.02f; v.pan = (k-1.5f)*0.35f; } } break;
        case SX_OVER: puffNoise(0, 1.1f, 0.30f*vol, 7500, 2200, 0.8f); for (int k = 0; k < 2; k++){ Voice& v = voice(k*0.13f, 0.09f, 0.13f*vol, 540, 500); v.hard = 0.6f; v.c0 = v.c1 = 2600; } break;
        case SX_EAT: for (int k = 0; k < 3; k++) puffNoise(k*0.09f, 0.05f, 0.34f*vol, 1700 + 900*arnd(), 500, 0.4f); for (int k = 0; k < 4; k++) bell(0.26f + k*0.06f, noteHz(scaleNote(4+k*2)), 0.35f, 0.10f*vol, 0.5f); break;
    }
}
// ---- music: slow chords, single notes on top, and a beat when you fight a boss
struct Chord { float bass, n[4]; }; const Chord CHORDS[6] = { {-24,{0,4,7,11}}, {-15,{-3,0,4,7}}, {-19,{-7,0,4,9}}, {-17,{-5,2,7,11}}, {-20,{-8,-5,2,7}}, {-22,{-10,2,5,9}} }; // c am f g em dm
const uint8_t SONG[3][8] = { {0,1,2,3,0,4,2,3}, {1,2,0,4,1,5,2,4}, {1,1,2,5,1,1,5,4} }; // day, night, cave
struct Tune { float wait = 1; int step = 0, note = 7; } song;
void musicStep(){
    float vol = Mix.music.load(std::memory_order_relaxed)*1.6f, cave = Mix.cave.load(std::memory_order_relaxed), night = Mix.night.load(std::memory_order_relaxed), boss = Mix.boss.load(std::memory_order_relaxed); int s = song.step++; if (vol < 0.01f){ song.wait += 0.4f; return; }
    if (boss > 0.5f){ // drums and a dark bass line
        song.wait += 60/138.f/4; int b = s%16, bar = s/16; static const int BASS[16] = {0,99,0,99,3,99,0,0,99,0,99,6,5,99,3,99}; if (b == 0 || b == 6 || b == 8 || b == 11) voice(0, 0.2f, 0.42f*vol, 130, 42).echo = 0; if (b == 4 || b == 12){ puffNoise(0, 0.14f, 0.30f*vol, 5200, 1100, 0.7f); voice(0, 0.09f, 0.2f*vol, 210, 120); } if (b%2) puffNoise(0, 0.03f, 0.09f*vol, 9000, 7000, 0.6f);
        if (BASS[b] < 99){ Voice& v = voice(0, 0.19f, 0.24f*vol, noteHz(-27.f + BASS[b] + (bar%4 == 3 ? 5 : 0)), noteHz(-27.f + BASS[b] + (bar%4 == 3 ? 5 : 0))); v.hard = 0.9f; v.c0 = 1300; v.c1 = 260; v.echo = 0.05f; }
        if (b%8 == 0 && bar%2 == 0) for (int k = 0; k < 3; k++){ static const float N[3] = {-3,0,3}; Voice& v = voice(0, 0.7f, 0.05f*vol, noteHz(N[k] + (bar%4 == 2 ? 5 : 0)), noteHz(N[k] + (bar%4 == 2 ? 5 : 0))); v.hard = 0.8f; v.c0 = 2400; v.c1 = 500; v.echo = 0.4f; v.pan = (k-1)*0.5f; }
        return; }
    song.wait += 60/(cave > 0.5f ? 66.f : 76.f)/2; int b = s%8, bar = (s/8)%26, row = cave > 0.5f ? 2 : (night > 0.5f ? 1 : 0); const Chord& c = CHORDS[SONG[row][(s/8)%8]]; bool rest = bar >= 18; // now and then the music takes a break
    if (b == 0 && (!rest || bar%2 == 0)){ for (int k = 0; k < 4; k++) for (int j = 0; j < 2; j++){ float hz = noteHz(c.n[k] - (cave > 0.5f ? 12 : 0))*(j ? 1.004f : 0.997f); Voice& v = voice(0.02f*k, 4.6f, (rest ? 0.022f : 0.036f)*vol, hz, hz); v.curve = 0; v.hard = 0.35f; v.c0 = 500 + 300*arnd(); v.c1 = 700; v.echo = 0.55f; v.pan = j ? 0.6f : -0.6f; } Voice& v = voice(0, 3.4f, 0.13f*vol, noteHz(c.bass), noteHz(c.bass)); v.curve = 2; v.att = 0.06f; }
    if (rest) return; float often = cave > 0.5f ? 0.20f : (night > 0.5f ? 0.30f : 0.42f); if (arnd() > often + (b%4 == 0 ? 0.2f : 0)) return;
    song.note = std::clamp(song.note + (int)(arnd()*5) - 2, 2, 13); float hz = noteHz(scaleNote(song.note) + (cave > 0.5f ? 0 : 0)); Voice& v = voice(arnd()*0.012f, 1.3f, (0.07f + 0.04f*arnd())*vol, hz, hz); v.echo = 0.75f; v.pan = (arnd()-0.5f)*0.9f; Voice& w = voice(0, 0.4f, 0.022f*vol, hz*2, hz*2); w.echo = 0.6f;
}
// ---- the fire, the wind, the sea ... and everything mixed together
struct FireSound { float low, mid, hiss, hz, hum, humHz; }; const FireSound FIRE_SOUND[10] = { {0.16f,0.36f,0.20f,900,0,50}, {1.0f,0.75f,0.16f,470,0,50}, {1.5f,0.95f,0.15f,340,0,50}, {0.4f,0.5f,0.26f,1100,0.10f,98}, {2.0f,1.1f,0.18f,240,0.12f,55},
    {1.3f,0.8f,0.2f,380,0,50}, {0.35f,0.6f,0.3f,900,0.03f,120}, {0.7f,0.6f,0.2f,420,0,50}, {0.8f,1.0f,0.3f,620,0.05f,70}, {0.7f,0.7f,0.25f,700,0,50} };
struct Grain { float env, fall, f, lo, ba; } grains[8] = {};
void audioFill(float* out, int frames){
    static float comb[2][4][2400], all[2][2][600], dly[2][24000], cl[2][4]; static int ci = 0, di = 0; static const int CL[4] = {1687,1601,2053,2251}, AL[2] = {347,113};
    static float fire = 0, burn = 0, l1 = 0, l2 = 0, fb = 0, flo = 0, fph = 0, flut = 0, wind = 0, sea = 0, cave = 0, w1 = 0, w2 = 0, s1 = 0, s2 = 0, c1 = 0, c2 = 0, night = 0, cph = 0, dl[2] = {0,0}, vol = 0.8f, hx[2] = {0,0}, hy[2] = {0,0}, loud = 0, gain = 1; static double clock = 0;
    for (uint32_t a = soundOut.load(std::memory_order_relaxed), b = soundIn.load(std::memory_order_acquire); a != b; a++){ SoundEvent e = soundQ[a&255]; soundOut.store(a+1, std::memory_order_release); startSound(e.id, e.vol, e.step); }
    auto get = [](std::atomic<float>& f){ return f.load(std::memory_order_relaxed); }; static const uint8_t LIKE[NW] = {0,0,0,0,0,6,5,1,6,7,1,5,1,5,9,6,1,2,3,6,8,5,7,5,5,3,5,8,6,5,3,7,8,6,9,3,6,8,8,3,5,4,3,7,4,8,5,4,9,8,5,4,5,6,3,4,1,1,1,1,1,1,1,1}; // which of the ten fire sounds fits
    const FireSound& fs2 = FIRE_SOUND[LIKE[std::clamp(Mix.weapon.load(std::memory_order_relaxed), 0, NW-1)]];
    for (int done = 0; done < frames;){
        const int N = std::min(32, frames - done); float L[32] = {}, R[32] = {}, wetL[32] = {}, wetR[32] = {}; const float bt = N/(float)SR; clock += bt; song.wait -= bt; if (song.wait <= 0) musicStep();
        // single things that happen by chance: birds, drops in caves, crackling
        float birds = get(Mix.birds); if (birds > 0.05f && arnd() < bt*0.35f*birds){ float hz = 2300 + 1600*arnd(), p = arnd()*1.6f-0.8f; int n = 2 + (int)(arnd()*4); for (int k = 0; k < n; k++){ Voice& v = voice(k*0.11f, 0.08f, 0.034f, hz, hz*(1.12f + 0.3f*arnd())); v.curve = 0; v.echo = 0.5f; v.pan = p; } }
        cave += (get(Mix.cave) - cave)*0.002f; if (cave > 0.2f && arnd() < bt*0.4f){ float hz = 900 + 900*arnd(); Voice& v = voice(0, 0.09f, 0.05f*cave, hz, hz*1.5f); v.echo = 1; v.pan = arnd()*1.6f-0.8f; }
        burn += (get(Mix.burn) - burn)*0.02f; if (arnd() < bt*70*burn){ Grain& g = grains[(int)(arnd()*7.99f)]; g.env = (0.25f + 0.75f*arnd()*arnd())*0.5f*(0.4f + 0.6f*burn); g.fall = expf(-1/(SR*(0.0015f + 0.006f*arnd()))); g.f = 2*sinf(3.1416f*(700 + 3600*arnd())/SR); }
        for (auto& v : voices){ if (v.len <= 0) continue; if (v.t < 0){ v.t += bt; if (v.t > 0) v.t = 0; continue; }
            float t1 = v.t + bt, q = std::min(1.f, v.t/v.len), e1; if (v.curve <= 0) e1 = sinf(3.1416f*std::min(1.f, t1/v.len)); else e1 = std::min(1.f, t1/v.att)*expf(-v.curve*std::max(0.f, t1-v.att)/v.len)*clamp01((1 - t1/v.len)*8);
            float f = v.f0 + (v.f1-v.f0)*(1 - (1-q)*(1-q)), dp = 6.28319f*f/SR, c = v.c0 > 0 ? 2*sinf(3.1416f*std::min(9000.f, v.c0 + (v.c1-v.c0)*(1 - (1-q)*(1-q)))/SR) : 0, de = (e1 - v.env)/N, pl = v.vol*(v.pan > 0 ? 1-v.pan : 1), pr = v.vol*(v.pan < 0 ? 1+v.pan : 1); c = std::min(c, 0.95f);
            for (int k = 0; k < N; k++){ v.env += de; float s; if (v.noise > 0) s = arnd()*2 - 1; else { v.ph += dp; if (v.ph > 6.28319f) v.ph -= 6.28319f; s = sinf(v.ph); if (v.hard > 0){ float sq = s*3.2f; sq = sq/(1 + fabsf(sq))*1.3f; s += (sq - s)*v.hard; } }
                if (c > 0){ v.lo += c*v.ba; float hi = s - v.lo - v.res*v.ba; v.ba += c*hi; s = v.res < 0.6f ? v.ba*1.2f : v.lo; } // narrow filters let only one band through
                s *= v.env; L[k] += s*pl; R[k] += s*pr; wetL[k] += s*pl*v.echo; wetR[k] += s*pr*v.echo; }
            v.t = t1; if (t1 >= v.len) v.len = 0; }
        float wantFire = get(Mix.fire); if (wantFire <= 0 && fire < 1e-5f) fire = 0; wind += (get(Mix.wind)-wind)*0.003f; sea += (get(Mix.sea)-sea)*0.003f; night += (get(Mix.night)-night)*0.002f; vol += (get(Mix.volume)-vol)*0.02f;
        float wave = 0.5f + 0.5f*sinf((float)fmod(clock*0.75, 6.28318)), gust = 0.5f + 0.5f*sinf((float)fmod(clock*0.31, 6.28318))*sinf((float)fmod(clock*0.83, 6.28318)); wave *= wave; float chirp = sinf((float)fmod(clock*2.1, 6.28318)) > 0.35f ? 1.f : 0.f;
        for (int k = 0; k < N; k++){
            float n = arnd()*2 - 1, x = 0; fire += (wantFire - fire)*(wantFire > fire ? 0.0009f : 0.00022f); flut += (n - flut)*0.0016f;
            if (fire > 0.0005f){ l1 += (n - l1)*0.022f; l2 += (l1 - l2)*0.022f; float hz = fs2.hz*(1 + 5*flut), c = 2*sinf(3.1416f*std::clamp(hz, 60.f, 5000.f)/SR); flo += c*fb; fb += c*(n - flo - 0.9f*fb); fph += 6.28319f*fs2.humHz/SR; if (fph > 6.28319f) fph -= 6.28319f; float hum = sinf(fph) + 0.6f*sinf(fph*2) + 0.4f*sinf(fph*3 + 9*flut); x += fire*(0.8f + 6*flut)*(l2*4.2f*fs2.low + fb*0.34f*fs2.mid + (n - l1)*0.16f*fs2.hiss) + fire*hum*fs2.hum; }
            for (auto& g : grains){ if (g.env < 0.0004f) continue; g.lo += g.f*g.ba; g.ba += g.f*(n - g.lo - 0.35f*g.ba); x += g.ba*g.env*0.55f; g.env *= g.fall; }
            w1 += (n - w1)*0.045f; w2 += (w1 - w2)*0.03f; x += w2*wind*(0.35f + 0.9f*gust)*0.55f; s1 += (n - s1)*0.09f; s2 += (s1 - s2)*0.05f; x += (s1 - s2*0.4f)*sea*(0.15f + 0.85f*wave)*0.26f; c1 += (n - c1)*0.018f; c2 += (c1 - c2)*0.018f; x += c2*cave*0.9f;
            if (night > 0.05f){ cph += 6.28319f*4300/SR; if (cph > 6.28319f) cph -= 6.28319f; x += sinf(cph)*night*chirp*0.012f*(sinf((float)(fmod(clock, 1.0) + k/(double)SR)*6.28318f*27) > 0 ? 1.f : 0.2f); }
            L[k] += x; R[k] += x*0.96f; wetL[k] += x*0.05f + 1e-12f; wetR[k] += x*0.06f + 1e-12f; }
        // echo and room
        for (int k = 0; k < N; k++){
            float eL = dly[0][di], eR = dly[1][di]; dl[0] += (eL - dl[0])*0.35f; dl[1] += (eR - dl[1])*0.35f; dly[0][di] = wetL[k]*0.7f + dl[1]*0.36f; dly[1][di] = wetR[k]*0.7f + dl[0]*0.36f; if (++di >= 17280) di = 0;
            float rev[2]; for (int c = 0; c < 2; c++){ float in = (c ? wetR[k] : wetL[k])*0.5f + 0.2f*(c ? eR : eL), s = 0; for (int j = 0; j < 4; j++){ int len2 = CL[j] + c*23; float& cell = comb[c][j][ci%len2]; float o = cell; cl[c][j] += (o - cl[c][j])*0.55f; cell = in + cl[c][j]*(0.76f + 0.08f*std::min(1.f, cave)); s += o; } for (int j = 0; j < 2; j++){ int len2 = AL[j] + c*7; float& cell = all[c][j][ci%len2]; float o = cell; cell = s + o*0.5f; s = o - s*0.5f; } rev[c] = s*0.22f; } ci++; if (ci > 1000000000) ci = 0;
            float o2[2] = { L[k] + dl[0]*0.5f + rev[0], R[k] + dl[1]*0.5f + rev[1] }; for (int c = 0; c < 2; c++){ hy[c] = o2[c] - hx[c] + 0.9948f*hy[c]; hx[c] = o2[c]; (c ? R : L)[k] = hy[c]*vol*1.1f; } } // leaves out tones that are too low to hear
        float top = 0; for (int k = 0; k < N; k++) top = std::max(top, std::max(fabsf(L[k]), fabsf(R[k]))); loud += (top - loud)*(top > loud ? 0.25f : 0.004f); float g1 = loud > 0.5f ? sqrtf(0.5f/loud) : 1.f; // very loud moments get a bit quieter, like a hand on the volume knob
        for (int k = 0; k < N; k++){ float g = gain + (g1-gain)*(k+1)/N; out[(done+k)*2] = tanhf(L[k]*g); out[(done+k)*2+1] = tanhf(R[k]*g); } gain = g1; // tanh: loud peaks get soft instead of ugly
        done += N; }
}
AudioStream soundOutS{}; bool soundOn = false;
void saveSettings(){ FILE* f = fopen("saves/settings.txt", "w"); if (!f) return; fprintf(f, "volume %.2f\nmusic %.2f\n", Mix.volume.load(), Mix.music.load()); fclose(f); }
void initSound(){
    if (FILE* f = fopen("saves/settings.txt", "r")){ char n[32]; float v; while (fscanf(f, "%31s %f", n, &v) == 2){ if (!strcmp(n, "volume")) Mix.volume = clamp01(v); if (!strcmp(n, "music")) Mix.music = clamp01(v); } fclose(f); }
    InitAudioDevice(); if (!IsAudioDeviceReady()) return; // no speakers: the game just stays silent
    soundOutS = LoadAudioStream(SR, 32, 2); SetAudioStreamCallback(soundOutS, [](void* p, unsigned int n){ audioFill((float*)p, (int)n); }); PlayAudioStream(soundOutS); soundOn = true;
}
void closeSound(){ if (!soundOn) return; soundOn = false; StopAudioStream(soundOutS); UnloadAudioStream(soundOutS); CloseAudioDevice(); }
void mixFire(){ // called every frame: how loud the flame and the burning stuff are
    bool on = screen == S_GAME && !paused && !craftOpen && !mapOpen; float burn = 0; if (on){ burn = std::min(1.f, G.map.burning.size()/500.f); for (auto& b : G.chunks) burn = std::min(1.f, burn + b.burning.size()/500.f); }
    Mix.weapon = G.equipped; { const Weapon& w = WEAPONS[G.equipped]; float f = A.fire ? (w.shot > 0 ? (shotWait > w.shot - 0.16f ? 1.f : 0.12f) : 1.f) : 0.f; for (auto& b : specials) f = std::max(f, WEAPONS[b.wep].kind == K_TORNADO || WEAPONS[b.wep].kind == K_HOLE || WEAPONS[b.wep].kind == K_DRAGON ? 0.7f : (b.stuck ? 0.35f : 0.f)); Mix.fire = on ? f*(feverT > 0 ? 1.25f : 1.f) : 0.f; } Mix.burn = sqrtf(burn); if (G.mode != MODE_SURVIVAL || !on){ Mix.sea = 0; Mix.birds = 0; Mix.night = 0; if (!on || G.mode != MODE_SURVIVAL) Mix.wind = 0; if (G.mode != MODE_SURVIVAL || screen != S_GAME){ Mix.cave = 0; Mix.boss = 0; } }
}
void soundSliders(float x, float y, float w){ // volume and music, in the pause menu
    static int held = -1; if (!mouseHeld()){ if (held >= 0) saveSettings(); held = -1; }
    for (int k = 0; k < 2; k++){ std::atomic<float>& v = k ? Mix.music : Mix.volume; float yy = y + k*36; Rectangle r = {x + 86, yy + 6, w - 92, 14}; txtR(k ? "music" : "sound", x + 4, yy + 2, 18, LIGHTGRAY); bar(r, v, ACC); DrawCircleV({r.x + r.width*v, r.y + 7}, 10, RAYWHITE);
        Vector2 m = mouseUi(); if (pressedNow() && CheckCollisionPointRec(m, {r.x-10, r.y-10, r.width+20, 34})) held = k; if (held == k) v = clamp01((m.x - r.x)/r.width); }
}

// ================ 6. survival ================
// ---------------- the shape of the earth ----------------
// written by hand as "longitude,latitude" corners. the noise in the generator adds the small bays and rocks
const char* LAND[] = {
    // africa, madagascar
    "-6,35.8 -2,35.1 3,36.9 10,37.3 11,35.5 10.2,34.2 11.5,33.1 15.2,32.3 19,30.3 20,31 21.8,32.9 25,31.6 29.9,31.3 32.4,31.3 32.6,29.9 34,27 35.5,24 37.2,21 37.3,19 39.5,15.5 43.1,11.7 48,11.2 51.2,11.8 50.8,9.5 49,6.5 45.5,2 42,-1.2 39.7,-4 39.2,-7 40.5,-10.5 40.7,-15 37,-17.7 34.9,-19.9 35.5,-23.8 32.7,-26 32.5,-28.5 30.5,-31 27,-33.7 22,-34.1 18.4,-34.2 18,-32 16.5,-28.6 14.5,-23 12,-18 11.8,-16 13.5,-12 13.2,-9 12.2,-6 9.5,-2.5 8.8,-0.7 9.5,1 9.7,4 8.5,4.6 6,4.3 4.4,6.3 1,6 -2,4.8 -4,5.2 -7.5,4.4 -11.5,6.9 -13.2,8.8 -14.8,10.8 -16.7,12.5 -17.5,14.7 -16.4,16.5 -16.3,19.3 -17,21 -16,23.7 -14.5,26.2 -13,27.8 -10,29.6 -9.7,31 -8,33.2 -6.5,34.5",
    "49.3,-12 50.5,-15.5 49.5,-18 47.2,-24.8 45.2,-25.5 43.7,-23.5 44.4,-20 44.5,-16.3 47,-15.2",
    // europe and asia
    "-9.4,38.7 -8.8,41.5 -9.2,43.1 -5.8,43.6 -1.8,43.4 -1.2,44.7 -1.5,46.2 -4.7,47.9 -4.7,48.5 -1.6,48.7 -1.8,49.7 0.2,49.6 1.6,50.9 3.5,51.4 4.7,52.9 7,53.5 8.6,53.9 8.2,55.5 8.2,57 10.6,57.7 10.4,56.3 9.8,54.9 11,54 14.2,53.9 18.5,54.7 21,55.3 21,57 22.6,57.7 24.3,57.2 23.6,59.2 28,59.5 30.2,59.9 28,60.5 25,60.1 22.5,60 21.3,61.5 21.5,63 25.3,65 24,65.8 22,65.5 20.6,63.8 17.3,62 17.2,60.6 18.9,59.8 16.7,58 16.4,56.5 14.3,55.5 12.9,55.4 11.3,58.5 10.6,59.5 8,58.1 5.6,58.8 5,61 7,63 10,64.3 13,66 15.5,68.3 19,69.8 25.7,71.1 31,70.3 33.5,69.4 41,67.5 40.5,66.4 34.5,66.7 34.8,64.5 38,64 40.5,64.7 44,66 43.5,68.5 46,68 54,68.5 60,69 68,68.3 67,71 70,73 73,72.6 72.5,69 74,68 75,72 80.5,73.5 87,75 98,76.3 104.3,77.7 113,75.5 113,73.7 120,73 127,73.5 130,71 140,72.5 150,71.5 160,69.7 170,70 180,68.8 190,66 182,64.6 178,62.5 170,60 163.5,59.8 163,58 162.5,56 160,53 156.7,51 155.7,55 157,58 163,61.5 160,61.7 155,59.3 149,59.5 142.5,59 137,54 141.3,53 140.5,50 138,46.5 135,43.5 131,42.7 129.7,41 127.5,39.7 129.4,37 129,35.2 126.5,34.4 126.6,37.3 125,39.5 121.3,39 121.8,40.8 118,39 119,37.2 122.5,37 119.3,35 121.8,32 121.7,30.5 121.5,28.2 118.5,24.7 114.2,22.3 110.3,21 108.2,21.5 105.8,19 108.8,15.5 109.3,12 106.8,10.4 104.8,8.6 105,10.4 102.5,12 100.6,13.4 99.6,9.3 103.4,4.8 104.2,1.4 101.3,2.8 100.3,6 98.3,8.3 98.7,13 97.5,16.7 94.3,16 94.4,19 91.8,22.5 87,21.6 85,19.6 80.3,15.5 80.2,13 79.8,10.3 77.5,8.1 76,10.5 74.3,14.7 72.8,19 72.6,21.5 70,21 69,22.3 67,24.8 61.5,25.1 57,26.8 56.5,27.1 51,28.5 48.5,30.2 48,29.3 50,26.6 51.2,25.7 51.5,24.2 54.5,24.4 56.3,26.2 56.5,24.4 59.8,22.5 57.7,19 55,17 52,15.6 45,12.7 43.3,12.7 42.7,16.5 39.1,21.2 35.5,27.8 34.9,29.5 34.3,27.8 32.6,29.9 32.3,31.3 34.3,31.4 35.1,33 35.9,35.5 36,36.8 33,36.1 30.5,36.7 28,36.7 26.3,38.5 26.2,40 26,40.8 23.4,40.5 24,38 22.7,36.5 21.3,37.7 19.4,41 18.5,42.4 15.2,44.2 13.6,45 13.7,45.7 12.3,45.3 12.6,44 14,42.5 16.1,41.9 18.5,40.1 17,40.5 17.1,39 16,37.95 15.7,40 14.3,40.8 12.3,41.7 10.5,42.9 10,44 8.8,44.4 7.3,43.7 4.8,43.4 3.1,43 3.2,41.9 0.8,40.8 -0.3,39.4 0,38.7 -1.9,36.9 -4.4,36.7 -5.6,36 -6.4,36.8 -8.9,37",
    // british isles, iceland, mediterranean islands, arctic islands
    "-5.5,50 -3.5,50.4 1.3,51.1 0.5,51.6 1.7,52.7 0.2,53.2 -1.3,54.7 -2,56 -3.2,56.1 -2,57.5 -4,57.7 -3.2,58.6 -5,58.5 -5.8,57 -5,55.6 -5,54.8 -3.2,54.9 -3,53.4 -4.5,53.3 -4.2,52.4 -5.2,51.8 -3,51.4 -4.4,51",
    "-6.1,53.3 -6.3,52.2 -9.8,51.6 -10,53.6 -8.5,54.4 -7.3,55.3 -5.6,54.6", "-22.5,64 -18.8,63.4 -14.6,64.4 -14.8,65.7 -16.2,66.5 -20,66 -24,65.6 -22,65",
    "12.4,38 15.6,38.2 15.1,36.7 13.5,37.1", "8.2,41 9.7,41 9.6,39.2 8.4,39", "8.6,42.4 9.4,43 9.5,42 9.2,41.4", "23.6,35.6 26.3,35.3 24.8,34.8", "32.2,35 34.5,35.7 33.6,34.6",
    "51.5,71.5 57.5,70.7 56,73.5 62,75.5 68.5,76.8 62,76.4 55.5,75 52.5,73", "14,77 18,76.7 21,78.5 27,80 18,80 11,79.5", "32.4,45.6 33.5,44.5 36.5,45.2 34.5,46.4",
    // japan, sakhalin, taiwan, sri lanka, south east asia, new guinea
    "130.9,34 135.2,34.5 135.8,33.4 137,34.6 138.9,34.6 140.8,35.7 141,38.2 142,39.6 141.4,41.4 140,40.5 139.5,38.3 137,36.9 136,35.8 133,35.6", "140,41.5 143.2,42 145.5,43.3 144.3,44 141.8,45.5 141.6,43.3 140.3,43", "130,33.6 131.8,33.5 131.4,31.5 130.4,31 129.7,32.7", "132.5,33.9 134.6,34.2 134.2,33.2 132.8,32.7",
    "142,46 143.5,47 143,49.3 144.5,49 143.2,52 142.8,54.3 142,53 142,50", "120.1,23 121.6,25.3 121.4,23 120.8,21.9", "108.6,19.2 110.5,20 110.5,18.8 109.2,18.2", "79.8,8 80.2,9.7 81.8,7.3 80.6,5.9",
    "120.3,16 120.7,18.5 122.2,18.4 121.6,15.9 124,13 121,13.7", "122,7 123.5,8.6 125.5,9.7 126.5,7.3 125.4,5.6 124,6.5", "122.2,11 125,12.2 124.6,10 123,9.4",
    "109,1.5 113,3.2 116.8,7 119,5.2 117.7,2 118,1 116.4,-1.5 116.2,-4 114.5,-4.1 111.5,-3.2 110,-1.3", "95.3,5.5 98,4.2 100.4,2.5 103.5,0 106,-3 105.8,-5.8 104.5,-5.8 102.3,-4 100.3,-1 98.7,1.7", "105.2,-6.8 106.8,-6 110.8,-6.5 114.4,-7.8 114.4,-8.7 110,-8.1 106.5,-7.4",
    "119,-3.4 119.9,0.7 121,1.3 125,1.6 123,0.4 120.7,0.4 120.4,-1 123.3,-0.9 121.7,-2 122.6,-4.6 121.5,-4.6 120.9,-3 120.3,-5.5 119.4,-5.5", "131,-0.9 134,-0.8 135,-3.3 138,-1.7 141,-2.6 145,-4.4 147.8,-6 147,-6.8 150.8,-10.3 147,-9.5 144,-7.7 143,-9.2 139,-8.1 138,-5.5 133,-4 132.8,-2.8", "148.5,-5.6 151.5,-4.2 152.2,-4.4 150,-6.3", "115,-8.2 119,-8.3 123,-8.4 123,-9 116,-9", "124,-9.4 127,-8.4 126,-9.4 124,-10.2",
    // australia, tasmania, new zealand
    "114.2,-21.8 117,-20.7 121,-19.5 122.2,-18 124,-16.3 126.8,-14 129.5,-14.9 130.8,-12.4 132.6,-11.3 136.8,-12.2 135.5,-15 139.5,-17.5 141,-16.5 141.6,-13.5 142.5,-10.7 143.8,-14.3 145.4,-15 146.3,-19 149,-20.5 150.8,-23.3 153.2,-25.5 153.6,-28.6 152.5,-32.4 151.2,-34 150,-37.4 146.4,-39 143.5,-38.8 140.5,-38 139,-35.7 138,-35.6 138,-33 137.5,-32.8 135.7,-34.8 134,-32.7 131,-31.5 126,-32.3 123.6,-33.9 120,-33.9 118,-35 115.1,-34.3 115.7,-32 114.6,-28.8 113.5,-26 113.7,-23",
    "144.7,-40.8 148.3,-40.9 148,-43 146.3,-43.6 145.3,-42.3", "173,-34.6 175.4,-36.6 178.4,-37.7 177,-39.5 175.3,-41.6 174.8,-41.3 173.8,-39.3 174.7,-37.3", "172.7,-40.6 174.3,-41.7 172.8,-43.7 170.7,-45.9 168.5,-46.6 166.5,-46 168.3,-44 171.2,-42.4",
    // north america
    "-168,65.6 -162,66.5 -166.5,68.3 -162,70 -156.5,71.3 -141,69.6 -135,69 -128,70.5 -120,69.5 -115,68 -108,68 -100,68 -95,69 -94.5,72 -92,70 -87,69.5 -82,69.5 -81.5,67.5 -86.5,66.5 -88,64.3 -94,61 -94.6,58.8 -92.5,57 -88,56.5 -82.3,55.2 -82.2,53 -79.8,51.3 -79,54 -76.6,56.8 -78.5,58.7 -77.5,62.4 -73.5,62.4 -70,61 -69.5,59 -66,58.8 -64.6,60.3 -62,57.5 -57.5,54.6 -55.8,52.4 -60,50.2 -66.5,50.2 -69.5,48 -65,49.1 -64.5,48.6 -65,47.2 -63.5,45.8 -60.2,46.8 -61,45.3 -65.8,43.5 -64.7,45.5 -67,44.8 -70,43.7 -70.8,42.5 -70,41.6 -72,41.2 -74,40.5 -74.9,39 -76,37 -75.6,35.3 -78,33.9 -81,31.8 -81.3,30 -80,27 -80.3,25.3 -81.2,25.2 -82.8,27.8 -83,29.2 -84,30.1 -88,30.3 -89.3,29.1 -91.5,29.4 -94.7,29.4 -97.2,27.7 -97.4,25.5 -97.8,22.5 -96,19.2 -94.5,18.2 -91.5,18.5 -90.4,21 -87,21.5 -87.6,19 -88.3,17.5 -88.7,15.9 -84,15.8 -83.2,15 -83.6,11.5 -82,9.3 -79.6,9.7 -77.2,8.6 -78,7.2 -80,7.2 -81.7,7.5 -83.6,8.5 -85.7,10.2 -87.5,12.9 -91.5,14 -94,16.1 -96.5,15.7 -99.8,16.8 -105.5,20.3 -105.6,22.5 -109,25.6 -112.8,30.8 -114.6,31.7 -113,29 -111.3,26 -109.5,23.1 -110.4,23.2 -112.2,25.5 -115,28 -115.8,30.3 -117.2,32.7 -118.5,34 -120.6,34.6 -122.5,37.7 -124.3,40.4 -124.1,44 -124.6,48.3 -122.6,48 -123.2,49.2 -127.8,51.5 -130.3,54.5 -133.5,57.5 -137,58.7 -141,59.9 -146,60.8 -149,60 -151.8,59.2 -151,61 -154,59.3 -158,57 -163,54.8 -160.5,56 -157.5,58.6 -162,58.8 -165,61 -164.5,63 -161,64.4 -166,64.5",
    "-66,62 -62,66.6 -68,70 -78,73.5 -88,73.6 -85,71 -79,70 -73,68 -73,65.5 -78,64.4 -72,62.8", "-117,70 -116,73 -107,73.3 -105,69.2 -115,69", "-125,72 -121,74.4 -118,73 -123,71.2", "-78,76.4 -90,76.8 -92,81 -70,83 -62,82.4 -75,79", "-80,75.6 -92,76 -91,74.7 -80,74.6", "-118,76 -106,76.2 -106,75 -114,74.8",
    "-73,78.3 -60,82 -33,83.6 -20,82 -12.5,81.5 -19,77 -22,72 -25,70.5 -33,68 -40,65 -43,60 -48.5,61 -53.5,66.5 -51,69.7 -55,72 -58,75.3 -68,76", "-59.3,47.6 -55.7,46.9 -53,46.7 -53.5,49 -55.5,51.5 -57.5,50.5", "-128.3,50.8 -125,50.1 -123.3,48.4 -125.5,48.8",
    "-84.8,21.9 -82.5,23.2 -78,22.5 -74.2,20.2 -77.6,19.8 -78.5,20.8 -82,22.2", "-74.4,18.3 -73,20 -70,19.8 -68.4,18.6 -71.5,17.7",
    // south america
    "-77.4,8.7 -75.5,10.6 -71.7,12.4 -71.5,11 -68,11.5 -62,10.7 -60,8.5 -57,6 -52,4.8 -50,1.7 -50,0 -48,-0.7 -44,-2.6 -40,-2.8 -35.2,-5.3 -34.8,-8 -37,-11.5 -39,-14 -39,-18 -41,-22 -44.5,-23.1 -48.5,-26 -48.7,-28.5 -52.2,-32.3 -54.9,-34.9 -58.2,-34.2 -57.2,-36.5 -57.7,-38.2 -62,-39 -65,-41 -63.9,-42.7 -65.5,-45 -67.5,-46 -65.8,-48 -69,-51 -68.3,-52.5 -65.2,-54.8 -68,-55.7 -72,-54 -75,-50.5 -75.5,-46.7 -73,-42 -73.5,-39 -73.3,-36.8 -71.6,-33 -71.5,-29 -70.3,-23.5 -70.2,-18.4 -76.2,-14 -79,-8 -81.3,-5 -80,-3.2 -81,-1.5 -80,0.8 -78.5,2.5 -77.4,4 -77.8,7",
    // antarctica
    "-180,-78 -160,-78 -150,-77 -135,-74.5 -110,-74.5 -100,-73 -80,-73 -68,-70 -62,-64.5 -57,-63.2 -61,-67 -61,-74 -40,-78 -25,-75 -10,-71 20,-70 50,-67 70,-69 80,-67.5 110,-66 135,-66 160,-69 170,-72 165,-78 180,-78 180,-90 -180,-90",
};
const char* LAKES[] = { // seas and lakes that lie inside the land
    "28.5,41.4 31.3,41.3 35,42.1 38.5,41 41.6,41.6 41,43 38,44.4 37.5,45.2 39,47 35,46.3 33,46.1 30.7,46.4 29,44.5 27.8,43", "47.5,45.5 51,46.9 53,46.5 51,44.5 53.5,42 54,39 53.8,37 50,37.4 49,39.5 49.5,41 47.5,43", "103.8,51.5 107,52.4 110,55.7 109,55.8 105.5,53.1",
    "-92,46.7 -88,48.8 -84.6,47 -87,46.6", "-87.9,42 -86.4,41.7 -86.3,44 -85,45.8 -87.6,45", "-84,45.8 -80.2,45.2 -81.6,43.3 -83.3,44.2", "-83.2,41.6 -79,42.8 -81.5,42.6", "-79.7,43.3 -76.3,43.5 -77,44.1 -79.4,43.7", "31.8,0.3 34.2,0.2 33.8,-2.4 31.8,-2.3", "29.2,-3.5 31,-8.6 30.4,-8.4 29,-4", "58.5,43.6 60.5,46.5 61.5,46 59.5,43.5", "30.8,60 32.5,61.6 32.8,60.2", "-117.5,65.6 -124,66.4 -120,66.8", "-110,62.7 -116,61.1 -112,62.7",
};
const float ISLES[][3] = { // small islands: longitude, latitude, size in degrees (a bit bigger than in real life)
    {-155.5f,19.6f,1.1f},{-157.9f,21.4f,.5f},{-159.5f,22,.4f},{-109.4f,-27.1f,.7f},{-64.8f,32.3f,.3f},{-28,38.6f,.5f},{-25.4f,37.7f,.4f},{-16.6f,28.3f,.6f},{-14,28.4f,.5f},{-24,15.8f,.6f},{57.5f,-20.3f,.6f},{55.5f,-21.1f,.6f},{73,3.5f,.3f},{73.2f,0,.3f},{178,-17.8f,1},{179.3f,-16.6f,.6f},{165.5f,-21.3f,1},{160,-9.5f,.9f},{157.5f,-8.2f,.6f},{-172,-13.7f,.6f},{-149.5f,-17.6f,.5f},{-91,-0.6f,.9f},{-59,-51.8f,1.1f},{70,-49.3f,1},{-77.2f,18.1f,.8f},{-66.4f,18.2f,.7f},{-61.3f,16,.4f},{-61,14.5f,.4f},{-61.4f,10.4f,.5f},{2.9f,39.6f,.5f},{4,54.3f,0},{-7,62,.4f},{-1.3f,60.3f,.4f},{-5,71.4f,0},{19,57.4f,.5f},{144.8f,13.5f,.4f},{134.5f,7.5f,.3f},{105.4f,-6.2f,.9f},{-36.7f,-54.4f,.8f},{-30,31,1.6f},{0,88.4f,2.2f},{-176.5f,-44,.4f},{53.8f,12.5f,.6f},{43.3f,-11.7f,.4f},{55.5f,-4.7f,.3f},{6.7f,0.3f,.4f},{8.7f,3.5f,.4f},
};
// name, half width in degrees, height 0..1, danger 1..5, then the line it follows
struct Range { const char* name; float wide, high; int lvl; const char* line; };
const Range RANGES[] = {
    {"alps",1.6f,1,1,"6.5,44.6 7.2,46 9.5,46.6 12.5,47 14.6,47.3"}, {"pyrenees",.95f,.95f,1,"-1,42.9 2.2,42.5"}, {"apennines",.62f,.9f,1,"9.8,44.4 13,43 14.1,41.9 15.8,40.3"}, {"carpathians",1.25f,.95f,1,"18.5,49.3 22,49 25,47.2 25.5,45.6 22.8,45.3"}, {"scandinavian mountains",1.5f,.95f,2,"7.5,60 9,62 14.5,65.5 18,67.6 22,69"},
    {"ural",1.6f,.95f,2,"59,52 59,57 59.5,61 62,65"}, {"caucasus",1.2f,1,2,"40.6,43.4 43.5,42.9 47,41.4"}, {"atlas",1.4f,.95f,2,"-7.5,31.2 -4,33 2,34.6 7.5,35.4"}, {"ahaggar",1.8f,.9f,2,"4.5,23.5 7.5,23"}, {"tibesti",1.6f,.9f,2,"16.5,20.7 18.5,20.4"},
    {"ethiopian highlands",2.3f,.95f,2,"38,13 38.8,10 39.5,7"}, {"great rift",1.2f,.9f,2,"29.8,1.4 28.6,-1 28.2,-5 30.8,-9.6"}, {"drakensberg",1.3f,.95f,2,"29,-28.6 27.4,-31"}, {"taurus",1,.9f,2,"31.5,37.6 35.5,38 40,38.8"},
    {"zagros",1.8f,.95f,2,"45.5,36 49.5,32.8 53,29.7 57,28.2"}, {"hindu kush",2.2f,1,3,"66.5,35 71,36.3 74,38.5"}, {"himalaya",2.6f,1,4,"74.5,35 78,31.8 82,29.9 87,28.4 92,28.6 97,29.3"}, {"tibet",2.4f,.98f,4,"79,34.6 85,33.6 92,33 97,33.6"}, {"tian shan",1.7f,.95f,3,"71,41.8 76,41.9 84,43 92,43.2"}, {"altai",1.7f,.95f,2,"86,50 90,48.6 97,46.6"}, {"sayan",1.3f,.9f,2,"93,52.2 99,51.8"},
    {"hengduan",1.9f,.95f,3,"99.5,29.5 101,27 103,31"}, {"qinling",.9f,.85f,1,"105,34 110,33.8"}, {"verkhoyansk",1.7f,.95f,3,"128.5,64 127.5,67 131,69.4"}, {"chersky",1.7f,.95f,3,"140,66 148,64.4"}, {"kolyma",1.4f,.9f,3,"153,62.5 161,65.5"}, {"japanese alps",.8f,.95f,2,"137.4,35.9 139.6,37.6 140.8,39.6"}, {"annamite",.95f,.9f,1,"103,20.4 105.6,17.6 107.6,14.8"}, {"western ghats",.75f,.85f,1,"74.6,17.5 76.4,12.2"},
    {"borneo highlands",1.2f,.9f,2,"114,1.2 116.3,5"}, {"new guinea highlands",1.3f,1,3,"136,-4.1 141,-5.2 145.8,-6.8"}, {"great dividing range",1.1f,.9f,2,"145.4,-17.5 147.6,-22 151,-28 149,-35 146.8,-37"}, {"southern alps",.85f,1,2,"168.3,-45 171,-43.3 172.3,-42.2"}, {"alaska range",1.8f,1,3,"-153.5,61.7 -150,63.3 -144,62.8 -139.5,61.2"}, {"brooks range",1.3f,.9f,3,"-160,68.2 -145,68.4"},
    {"canadian rockies",2.2f,1,2,"-128,59.6 -123.5,55.5 -117.8,52 -114.3,49"}, {"rocky mountains",2.2f,1,2,"-114.3,49 -111,45 -108.6,42 -106.6,39 -105.6,36"}, {"sierra nevada",1,.95f,2,"-121.4,48 -121.6,44 -121.1,41 -118.9,37"}, {"sierra madre",1.3f,.9f,1,"-108.2,29.6 -105.8,25 -103.8,21.6"}, {"appalachians",1.25f,.9f,1,"-84.3,35 -80.5,38 -76.7,41 -72.2,44.2"},
    {"andes",1.9f,1,3,"-73,8.6 -74.6,5.6 -76.8,2 -78.4,-1.5 -77.4,-7 -74.6,-12 -69.8,-15.6 -67.3,-20 -67.4,-25 -69.4,-31 -70.6,-37 -71.9,-42.5 -73,-48.5"}, {"brazilian highlands",1.5f,.9f,1,"-44.4,-19.8 -42.8,-15"}, {"guiana highlands",1.3f,.9f,2,"-64.5,5 -61,4.8"}, {"transantarctic mountains",2.4f,1,5,"161,-74.5 160,-81 185,-85"}, {"south pole",4.2f,1,5,"-14,-85 14,-85"}, {"vinson massif",1.8f,1,5,"-86,-79 -80,-77.5"},
};
struct Spot2 { const char* name; float lon, lat; int kind; }; // kind: size for cities, type for landmarks
const Spot2 VOLCANOS[] = { {"etna",14.9f,37.65f,1}, {"vesuvius",15.45f,41.25f,1}, {"kilimanjaro",37.2f,-3.4f,2}, {"krakatoa",105.4f,-6.2f,3}, {"mount fuji",138.3f,35.2f,1}, {"mauna loa",-155.5f,19.6f,2}, {"mount st. helens",-122.4f,46.1f,1}, {"popocatepetl",-98,19,1}, {"cotopaxi",-78.6f,-0.6f,1}, {"hekla",-19.2f,64.4f,2}, {"erebus",167,-77.6f,2}, {"tambora",118,-8.6f,1}, {"klyuchevskaya",160.4f,56,2}, {"pinatubo",120.7f,15.6f,1}, {"cumbre vieja",-16.6f,28.3f,1} };
const Spot2 CITIES[] = {
    {"rome",12.6f,41.95f,3},{"milan",9.4f,44.75f,1},{"naples",14.75f,40.8f,2},{"paris",2.35f,48.8f,3},{"lyon",4.3f,45.7f,1},{"london",-0.4f,51.6f,3},{"dublin",-6.8f,53.3f,1},{"madrid",-3.7f,40.4f,3},{"lisbon",-8.6f,38.9f,2},{"barcelona",1.7f,41.7f,2},{"berlin",13.4f,52.4f,3},{"munich",11.8f,48.9f,2},{"amsterdam",5.3f,52.2f,2},{"vienna",17,48.3f,2},{"prague",14.6f,50.2f,1},{"warsaw",21,52.2f,2},{"athens",23.3f,38.4f,2},{"istanbul",30,40.7f,3},{"moscow",37.6f,55.7f,3},{"st. petersburg",31,59.4f,2},{"stockholm",17.4f,59.4f,2},{"oslo",11.2f,60.2f,1},{"kyiv",30.5f,50.4f,2},
    {"cairo",31.2f,30.1f,3},{"casablanca",-7,33,2},{"algiers",3.2f,36.4f,1},{"dakar",-16.6f,14.7f,1},{"lagos",3.6f,7,3},{"nairobi",36.4f,-1,2},{"kinshasa",15.7f,-4.4f,2},{"cape town",19.2f,-33.4f,2},{"johannesburg",28,-25.8f,2},{"antananarivo",47.2f,-19,1},{"addis ababa",41.4f,9,1},
    {"dubai",55.2f,24,2},{"riyadh",46.7f,24.7f,2},{"baghdad",44.2f,33,2},{"tehran",52,35.2f,2},{"karachi",67.6f,25.4f,2},{"delhi",77.2f,28.2f,3},{"mumbai",73.6f,19.2f,3},{"bangalore",78,13.2f,1},{"kolkata",88,22.8f,2},{"bangkok",101,14.4f,2},{"hanoi",106,21.6f,1},{"saigon",106.8f,11.4f,2},{"singapore",103.6f,2,1},{"jakarta",108,-7,2},{"manila",121,14.8f,2},
    {"beijing",116.4f,39.7f,3},{"shanghai",120.6f,31.2f,3},{"hong kong",113.6f,23,2},{"chongqing",106.6f,29.6f,2},{"seoul",127.2f,37.2f,3},{"tokyo",140.1f,36,2},{"osaka",135.6f,34.7f,2},{"vladivostok",132.4f,44,1},{"novosibirsk",83,55,2},{"ulaanbaatar",107,47.8f,1},{"yakutsk",129.6f,62,1},
    {"sydney",150.4f,-33.4f,3},{"melbourne",145,-37.8f,2},{"perth",116.4f,-31.8f,2},{"darwin",131.2f,-13,1},{"auckland",175.2f,-37.4f,1},
    {"new york",-74.4f,40.9f,3},{"washington",-77.6f,38.7f,2},{"boston",-71.6f,42.3f,1},{"chicago",-89,41.7f,3},{"toronto",-79.6f,44.6f,2},{"montreal",-73.6f,45.7f,2},{"miami",-80.7f,26.3f,2},{"atlanta",-84.4f,33.2f,1},{"new orleans",-90.4f,30.4f,1},{"houston",-95.6f,30.2f,2},{"denver",-103.4f,39.7f,1},{"los angeles",-117.8f,34.3f,3},{"san francisco",-121.8f,37.5f,2},{"las vegas",-115.1f,36.2f,2},{"seattle",-119.4f,47.4f,1},{"calgary",-111.4f,51,1},{"anchorage",-156,61,1},{"mexico city",-100.2f,20,3},{"havana",-82,22.7f,1},{"panama city",-79.6f,8.8f,1},
    {"bogota",-72,4.6f,2},{"lima",-76.2f,-12.6f,2},{"manaus",-60,-3.1f,1},{"rio de janeiro",-43.4f,-22.4f,3},{"sao paulo",-47,-23,3},{"brasilia",-48,-15.8f,1},{"buenos aires",-59.2f,-35,3},{"santiago",-71.9f,-33.6f,1},{"caracas",-67,10.2f,1},{"reykjavik",-21.6f,64.4f,1},
    {"hamburg",10.2f,53.3f,2},{"budapest",19.4f,47.2f,2},{"bucharest",26,44.5f,2},{"belgrade",20.6f,44.7f,1},{"helsinki",25.4f,61,1},{"riga",25,56.8f,1},{"minsk",27.6f,53.9f,1},{"edinburgh",-3.4f,56,1},{"marseille",5.2f,44,1},{"seville",-5.8f,37.6f,1},{"kazan",49,55.8f,1},{"yekaterinburg",62.5f,56.8f,2},{"krasnoyarsk",92.8f,56.4f,1},{"samarkand",66.6f,40,1},{"tashkent",69.2f,42.8f,1},{"almaty",77,45.6f,1},{"kabul",67.6f,33,1},{"lahore",73.4f,31,2},{"dhaka",90.4f,24.6f,2},{"yangon",96.2f,18,1},{"colombo",80.7f,7.6f,1},{"chengdu",105.4f,31.4f,2},{"wuhan",114.3f,30.8f,2},{"harbin",126.6f,45.8f,1},{"taipei",121,24,1},{"sapporo",142.8f,43.4f,1},{"hiroshima",133,34.9f,1},{"brisbane",152,-27.2f,1},{"adelaide",139.4f,-34.2f,1},{"alice springs",134,-22.8f,1},{"wellington",175.6f,-40,1},{"vancouver",-121.4f,50.2f,1},{"winnipeg",-97.2f,50.2f,1},{"dallas",-97.2f,33,2},{"phoenix city",-112,32.6f,1},{"minneapolis",-93.3f,45.2f,1},{"st. louis",-90.2f,38.4f,1},{"guadalajara",-103.4f,20,1},{"asuncion",-57.6f,-25.3f,1},{"montevideo",-55.8f,-33.6f,1},{"salvador",-39.8f,-13,2},{"recife",-36.4f,-8.4f,1},{"tunis",9.4f,36,1},{"tripoli",13.4f,31.8f,1},{"khartoum",32.5f,15.6f,1},{"accra",-0.6f,6.8f,1},{"luanda",14.6f,-9.2f,1},{"lusaka",28.3f,-15.4f,1},{"maputo",32,-25.4f,1},{"mogadishu",44.6f,3,1},{"dar es salaam",38,-7,1},{"timbuktu",-3,16.8f,1},{"jerusalem",36,32,1},{"mecca",40.8f,21.8f,1},{"sanaa",45,15.6f,1},{"muscat",57,22.6f,1},{"nuuk",-50.4f,64.8f,1},{"fairbanks",-148,65.4f,1},{"la paz",-64.5f,-16.6f,1},{"port moresby",143.4f,-7.6f,1},
    // the newer cities, always at the end
    {"venice",11.67f,44.91f,2},{"florence",11.2f,43.8f,2},{"turin",7.7f,45.f,1},{"palermo",13.75f,37.49f,1},{"bologna",10.65f,44.77f,1},{"genoa",8.594f,45.14f,1},{"bari",16.66f,40.92f,1},{"pisa",11.59f,42.79f,1},{"catania",16.38f,39.17f,1},{"cagliari",8.909f,39.66f,1},{"brussels",4.4f,50.8f,1},{"rotterdam",4.4f,51.73f,1},{"copenhagen",13.34f,56.01f,1},{"zurich",7.83f,48.27f,1},{"geneva",5.494f,46.55f,1},{"frankfurt",8.7f,50.1f,1},{"cologne",7.f,50.9f,1},{"dresden",13.7f,51.f,1},{"krakow",20.f,50.79f,1},{"gdansk",18.51f,54.26f,1},{"vilnius",25.3f,54.7f,1},{"lviv",24.f,49.8f,1},{"odesa",30.83f,46.98f,1},{"sofia",23.3f,42.7f,1},{"zagreb",16.f,45.8f,1},{"sarajevo",18.4f,43.9f,1},{"thessaloniki",22.9f,40.6f,1},{"porto",-8.2f,41.2f,1},{"valencia",-0.8618f,39.69f,2},{"bilbao",-3.015f,43.02f,1},{"bordeaux",-0.5999f,44.8f,1},{"toulouse",1.515f,43.88f,1},{"manchester",-2.2f,53.5f,1},{"liverpool",-3.f,53.f,1},{"glasgow",-4.3f,55.9f,1},{"bergen",5.733f,60.65f,1},{"tromso",18.95f,69.2f,1},{"nizhny novgorod",44.f,56.3f,1},{"volgograd",44.5f,48.7f,1},{"murmansk",33.f,69.01f,1},{"omsk",73.4f,55.f,1},{"irkutsk",104.2f,52.69f,1},{"ankara",32.9f,39.9f,2},{"izmir",27.29f,38.45f,1},{"beirut",36.f,33.9f,1},{"damascus",36.35f,33.1f,1},{"kuwait city",47.54f,29.59f,1},{"doha",50.7f,25.3f,1},{"isfahan",52.31f,33.05f,1},{"baku",48.74f,40.71f,1},{"tbilisi",44.25f,40.99f,1},{"yerevan",44.42f,40.14f,1},{"alexandria",29.65f,30.77f,1},{"luxor",32.6f,25.7f,1},{"marrakesh",-8.f,31.6f,1},{"fez",-5.039f,34.3f,1},{"abidjan",-3.75f,5.733f,1},{"bamako",-8.f,12.6f,1},{"douala",10.3f,4.f,1},{"kampala",32.85f,0.7331f,1},{"harare",31.f,-17.8f,1},{"durban",30.85f,-29.64f,1},{"windhoek",17.f,-22.6f,1},{"jaipur",75.8f,26.9f,1},{"hyderabad",78.5f,17.4f,1},{"chennai",79.75f,13.33f,1},{"kathmandu",85.3f,27.7f,1},{"lhasa",91.1f,29.7f,1},{"varanasi",83.f,25.3f,1},{"phnom penh",104.9f,11.6f,1},{"kuala lumpur",102.f,3.344f,2},{"bali",113.7f,-7.986f,1},{"surabaya",112.5f,-7.733f,1},{"guangzhou",112.7f,23.53f,1},{"xi'an",109.1f,35.07f,1},{"nanjing",118.8f,32.1f,1},{"macau",112.7f,22.54f,1},{"urumqi",87.6f,43.8f,1},{"kyoto",136.4f,35.27f,1},{"nagoya",137.4f,35.01f,1},{"busan",128.5f,35.84f,1},{"pyongyang",126.f,39.21f,1},{"gold coast",153.f,-27.9f,1},{"hobart",147.3f,-42.7f,1},{"canberra",149.1f,-35.3f,1},{"christchurch",172.2f,-43.55f,1},{"honolulu",-158.f,21.36f,1},{"philadelphia",-75.2f,40.f,1},{"detroit",-82.92f,42.48f,1},{"nashville",-86.8f,36.2f,1},{"orlando",-81.61f,28.71f,1},{"salt lake city",-111.9f,40.8f,1},{"portland",-122.9f,45.47f,1},{"san diego",-116.6f,32.93f,1},{"kansas city",-94.6f,39.1f,1},{"quebec",-71.2f,46.8f,1},{"ottawa",-75.7f,45.4f,1},{"halifax",-63.5f,44.99f,1},{"monterrey",-100.3f,25.7f,1},{"cancun",-87.77f,20.7f,1},{"guatemala city",-90.5f,14.6f,1},{"san juan",-66.36f,18.25f,1},{"santo domingo",-69.72f,18.74f,1},{"quito",-78.26f,0.1174f,1},{"cusco",-72.f,-13.5f,1},{"medellin",-76.47f,6.7f,1},{"cartagena",-75.31f,9.938f,1},{"guayaquil",-79.98f,-2.015f,1},{"belo horizonte",-43.9f,-19.9f,1},{"fortaleza",-39.02f,-4.f,1},{"porto alegre",-51.2f,-30.f,1},{"cordoba",-64.2f,-31.4f,1},{"ushuaia",-68.3f,-54.8f,1},{"valparaiso",-71.f,-33.f,1},
};
enum Mark { LM_PYRAMIDS, LM_COLOSSEUM, LM_EIFFEL, LM_STONEHENGE, LM_ULURU, LM_MOAI, LM_STEPS, LM_TAJ, LM_AREA51, LM_SANTA, LM_ATLANTIS, LM_LIBERTY, LM_BIGBEN, LM_REDEEMER, LM_ANGKOR, LM_PETRA, LM_OPERA, LM_SHRINE, LM_BASIL, LM_GATE, LM_SHERMAN, LM_RUSHMORE, LM_CASTLE, LM_NASA, LM_LAIR };
const Spot2 MARKS[] = {
    {"pyramids of giza",29.6f,29.4f,LM_PYRAMIDS}, {"colosseum",12.6f,41.95f,LM_COLOSSEUM}, {"eiffel tower",2.35f,48.8f,LM_EIFFEL}, {"stonehenge",-2.6f,51.2f,LM_STONEHENGE}, {"uluru",131,-25.3f,LM_ULURU}, {"moai of easter island",-109.4f,-27.1f,LM_MOAI}, {"chichen itza",-89,20.3f,LM_STEPS}, {"machu picchu",-72,-14.2f,LM_STEPS}, {"taj mahal",78.6f,26.6f,LM_TAJ}, {"area 51",-116.4f,38,LM_AREA51}, {"santa's cabin",0,88.4f,LM_SANTA}, {"atlantis",-30,31,LM_ATLANTIS}, {"statue of liberty",-74.4f,40.9f,LM_LIBERTY}, {"big ben",-0.4f,51.6f,LM_BIGBEN},
    {"lair of the slime king",8.6f,46.4f,LM_LAIR}, {"lair of the frost worm",87,28.4f,LM_LAIR+1}, {"lair of the magma heart",105.4f,-6.2f,LM_LAIR+2}, {"absolute zero",0,-85,LM_LAIR+3}, // new places go behind the lairs: saves remember the numbers
    {"christ the redeemer",-43.4f,-22.4f,LM_REDEEMER}, {"angkor wat",103.8f,13.2f,LM_ANGKOR}, {"petra",37,29.4f,LM_PETRA}, {"sydney opera house",150.4f,-33.4f,LM_OPERA}, {"itsukushima shrine",136.6f,33.2f,LM_SHRINE}, {"st. basil's cathedral",37.6f,55.7f,LM_BASIL}, {"golden gate bridge",-122.4f,37.1f,LM_GATE}, {"general sherman",-122.6f,41.4f,LM_SHERMAN}, {"mount rushmore",-103.4f,44.2f,LM_RUSHMORE}, {"neuschwanstein castle",10.6f,48,LM_CASTLE}, {"nasa space center",-80.75f,28.5f,LM_NASA},
    {"nest of the spider queen",25.3f,46.7f,LM_LAIR+4}, {"tomb of the scorpion king",6.4f,23.1f,LM_LAIR+5}, {"the kraken's hole",-1,67,LM_LAIR+6}, {"den of the fire dragon",28.3f,-29.7f,LM_LAIR+7},/*NEWMARKS*/
};
const char* GREATWALL = "98.6,39.8 103,38.4 107,38.6 111,40.1 116,41 119.6,40.6";
enum Biome : uint8_t { BI_OCEAN, BI_GRASS, BI_FOREST, BI_JUNGLE, BI_SAVANNA, BI_DESERT, BI_OUTBACK, BI_STEPPE, BI_TAIGA, BI_TUNDRA, BI_ICE, BI_MED, BI_SAKURA,
    BI_BIRCH, BI_BAMBOO, BI_REDWOOD, BI_MAPLE, BI_ROSEWOOD, BI_EBONY, BI_MANGROVE, BI_SALT, BI_LAVENDER, BI_TULIP, BI_BADLANDS, BI_BAOBAB, BI_HEATH, BI_FERN, BI_BLACKSAND, BI_REEF, BI_COUNT };
const char* BIOME_NAME[BI_COUNT] = {"the coast","grassland","forest","jungle","savanna","desert","outback","steppe","taiga","tundra","eternal ice","the south","sakura woods",
    "birch woods","bamboo woods","redwood forest","autumn woods","rosewood forest","ebony forest","mangrove swamp","salt flats","lavender fields","tulip fields","badlands","baobab savanna","heather hills","fern forest","black sands","coral reef"};
struct Region { const char* name; uint8_t biome; float lon, lat, rx, ry; }; // big ellipses that change the climate
const Region REGIONS[] = {
    {"sahara",BI_DESERT,-1,22.5f,16,7.5f},{"sahara",BI_DESERT,20,23.5f,17,8},{"arabian desert",BI_DESERT,48,22,10,9},{"karakum",BI_DESERT,60,40,8,4},{"gobi",BI_DESERT,104,42.6f,12,4},{"taklamakan",BI_DESERT,82.5f,38.8f,7,2.6f},{"thar",BI_DESERT,71,27,3.4f,3},{"outback",BI_OUTBACK,130,-25,14.5f,7.5f},{"kalahari",BI_DESERT,20,-24,6.5f,6},{"atacama",BI_DESERT,-70.5f,-23,2.6f,7},{"mojave",BI_DESERT,-114,34.5f,6,4.4f},{"chihuahua",BI_DESERT,-105,29,5,4},{"iranian desert",BI_DESERT,57,33,6,4},
    {"amazon",BI_JUNGLE,-62,-4.5f,14,10},{"congo",BI_JUNGLE,21,0,10,6},{"guinea forest",BI_JUNGLE,-3,6.6f,13,2.4f},{"indochina",BI_JUNGLE,102,15,8.5f,9},{"indonesia",BI_JUNGLE,118,0,28,10},{"central america",BI_JUNGLE,-87,15.5f,8,6},{"madagascar",BI_JUNGLE,49,-17,2.4f,8},{"philippines",BI_JUNGLE,122.5f,12,5,8},{"queensland",BI_JUNGLE,145,-15,3,4},{"malabar",BI_JUNGLE,76,11,2.4f,5},{"mata atlantica",BI_JUNGLE,-41,-17,3,8},
    {"mediterranean",BI_MED,12,40,18,5.4f},{"mediterranean",BI_MED,32,37.4f,8,4},{"maghreb",BI_MED,1,35.2f,11,2.4f},{"california",BI_MED,-120.4f,37,3,4.4f},{"cape",BI_MED,20,-33,5,2.4f},{"great plains",BI_STEPPE,-100,43,7.5f,9},{"kazakh steppe",BI_STEPPE,68,48.6f,20,4.4f},{"mongolia",BI_STEPPE,105,47.6f,12,3},{"pampas",BI_STEPPE,-63,-36,5,5},{"patagonia",BI_STEPPE,-69.5f,-46,4,7},{"black forest",BI_FOREST,9.6f,49.4f,5.5f,2.4f},{"siberia",BI_TAIGA,95,60,40,7},{"greenland",BI_ICE,-41,74,20,14},
    {"japan",BI_SAKURA,138,37.4f,9,7},{"korea",BI_SAKURA,127.8f,36.4f,3,3},{"birch woods of finland",BI_BIRCH,28,61.5f,9,3.6f},{"baltic birch woods",BI_BIRCH,25,56,6,3},{"russian birch woods",BI_BIRCH,44,59,12,3.6f},{"siberian birch woods",BI_BIRCH,80,57,15,3},{"birch woods of hokkaido",BI_BIRCH,143.4f,43.6f,4,2},{"bamboo woods",BI_BAMBOO,111,27,9,4.4f},{"bamboo woods",BI_BAMBOO,103.5f,31,4,3},{"bamboo woods of taiwan",BI_BAMBOO,121,23.8f,2,2.4f},{"redwood forest",BI_REDWOOD,-123,41.6f,4,4.4f},{"autumn woods",BI_MAPLE,-73,46.4f,10,4.6f},{"autumn woods",BI_MAPLE,-81,45,6,3.4f},{"rosewood forest",BI_ROSEWOOD,76,13.6f,3.4f,5.4f},{"rosewood forest of madagascar",BI_ROSEWOOD,49,-17,2.6f,7},{"brazilian rosewood forest",BI_ROSEWOOD,-41,-16.6f,4.4f,6},{"ebony forest",BI_EBONY,12.4f,4,5.4f,4.4f},{"ebony forest of sri lanka",BI_EBONY,80.7f,7.5f,2.6f,3},{"mangrove swamps",BI_MANGROVE,89.6f,22.6f,4,2.4f},{"everglades",BI_MANGROVE,-81,26,3,2.6f},{"mangroves of borneo",BI_MANGROVE,117,1.4f,3,4},{"mangroves of guinea",BI_MANGROVE,-14.6f,11.6f,3.4f,2.4f},{"salt flats of uyuni",BI_SALT,-66.6f,-21,3.6f,3.4f},{"bonneville salt flats",BI_SALT,-113.6f,40.8f,3,2},{"dead sea",BI_SALT,36.4f,30.6f,2,2},{"great salt desert",BI_SALT,55,34.4f,3.4f,2},{"lavender fields of provence",BI_LAVENDER,5.6f,44.4f,3.4f,1.9f},{"tulip fields of holland",BI_TULIP,6,52.6f,3.2f,1.9f},{"grand canyon",BI_BADLANDS,-111,36.4f,5.4f,3.4f},{"the badlands",BI_BADLANDS,-102.6f,44.4f,4,2.4f},{"avenue of the baobabs",BI_BAOBAB,45.2f,-20.4f,2.6f,6},{"baobab savanna",BI_BAOBAB,34,-17,6,4.4f},{"baobab savanna",BI_BAOBAB,-13,14.6f,5,3},{"scottish highlands",BI_HEATH,-4.4f,57,4.8f,2.6f},{"irish hills",BI_HEATH,-8,53.4f,3.6f,3},{"fern forest",BI_FERN,171.6f,-42.6f,9,9},{"fern forest of tasmania",BI_FERN,146.6f,-42,4,3},{"black sands of iceland",BI_BLACKSAND,-19,64.8f,7,2.6f},{"black sands of hawaii",BI_BLACKSAND,-155.5f,19.8f,3,3},{"great barrier reef",BI_REEF,149,-17.4f,7,8},{"caribbean reefs",BI_REEF,-76,21,13,6},{"red sea reefs",BI_REEF,37.6f,21,5,8},{"reefs of the maldives",BI_REEF,73,4,4,7},{"reefs of polynesia",BI_REEF,-150,-17,9,6},{"coral triangle",BI_REEF,125,-3,13,9},
};
const Spot2 SEAS[] = { {"atlantic ocean",-40,30,0},{"south atlantic",-15,-28,0},{"pacific ocean",-150,20,0},{"pacific ocean",160,25,0},{"south pacific",-125,-30,0},{"indian ocean",80,-20,0},{"arctic ocean",0,82,0},{"southern ocean",60,-60,0},{"southern ocean",-120,-62,0},{"mediterranean sea",18,35.4f,0},{"caribbean sea",-74,15,0},{"north sea",3.4f,56,0},{"baltic sea",19.6f,58,0},{"black sea",34.6f,43.4f,0},{"red sea",38,20.4f,0},{"caspian sea",51,41,0},{"hudson bay",-85,59.6f,0},{"gulf of mexico",-91,25,0},{"bay of bengal",88,15,0},{"south china sea",114,14,0},{"sea of japan",135,40,0},{"tasman sea",161,-37,0},{"adriatic sea",15.6f,43,0},{"lake baikal",107,53.4f,0},{"bering sea",-176,58,0} };


// where the precious stones hide: stone, middle (longitude, latitude), size in degrees
struct GemPlace { uint8_t mat; float lon, lat, rx, ry; }; const GemPlace GEMS[] = {
    {M_SALT,73.4f,33,6,3.4f},{M_SALT,83,30,10,3.4f},{M_EMERALD,-73.4f,5.6f,5,6},{M_EMERALD,28.6f,-13,5,3.6f},{M_EMERALD,-43,-19,5,4},{M_RUBY,96.6f,22,5,6},{M_RUBY,38.6f,-13.6f,4,5},{M_SAPPHIRE,80.7f,7.5f,3,4},{M_SAPPHIRE,46.4f,-22.6f,4,4},{M_SAPPHIRE,150,-23.4f,5,4},{M_SAPPHIRE,77,34.4f,3,2.4f},{M_DIAMOND,25.4f,-28,7,4.4f},{M_DIAMOND,115,63.4f,11,5},{M_DIAMOND,-112,64,8,4},{M_JADE,80,37.4f,8,3},{M_JADE,97.4f,25.6f,4,3},{M_JADE,170,-43.6f,5,4},{M_JADE,-90,15.4f,4,3},{M_AMBER,21.6f,55,7,3},{M_AMBER,-70.5f,19,3.4f,2},{M_OPAL,136,-28,9,5},{M_AMETHYST,-56,-30.6f,5,4},{M_AMETHYST,60,57,4,5},{M_AMETHYST,127.6f,37,3,3},{M_SULFUR,112,-7.4f,7,3},{M_SULFUR,14.4f,37.8f,3,2.4f},{M_SULFUR,-19,64.8f,7,3},{M_SILVER,-103,23.6f,6,5},{M_SILVER,-66,-20,5,5},{M_SILVER,13,50.8f,4,2},{M_SILVER,-117,39,4,3},{M_LAPIS,69.6f,35.6f,5,3},{M_LAPIS,-70,-29.6f,3,5},{M_URANIUM,8,18,6,5},{M_URANIUM,67,45,8,4},{M_URANIUM,16,-22,4,4},{M_URANIUM,-106,58,7,4},{M_METEORITE,0,-80,180,9},{M_METEORITE,-110,34.6f,4,2.4f},{M_METEORITE,102,61,6,3},
    {M_TIN,13,50.6f,4,2},{M_TIN,-5,50.4f,3,2},{M_TIN,102,4,4,5},{M_TIN,-67,-18,4,4},{M_QUARTZ,8.6f,46.6f,4,1.6f},{M_QUARTZ,-93.6f,34.6f,5,3},{M_QUARTZ,-47,-17,6,4},{M_QUARTZ,46,-19,4,5},{M_GARNET,14.4f,50,3.4f,1.8f},{M_GARNET,7,61,4,3},{M_GARNET,-74.4f,43.6f,4,3},{M_GARNET,80,17,5,4},{M_FLUORITE,8.4f,48.4f,3,1.5f},{M_FLUORITE,-2,54.4f,3,2},{M_FLUORITE,104,46,9,4},{M_FLUORITE,-100,24,5,3},{M_MALACHITE,26,-10,6,4},{M_MALACHITE,60.4f,56,4,4},{M_MALACHITE,-110.4f,32,4,2.4f},{M_TURQUOISE,58,35.6f,6,3},{M_TURQUOISE,34,29,3,2.4f},{M_TURQUOISE,-106.4f,35,4,3},{M_TURQUOISE,91,30,6,3},{M_TOPAZ,-43.6f,-20.6f,5,4},{M_TOPAZ,12.4f,50.4f,3,1.6f},{M_TOPAZ,137.6f,35.6f,3,2},{M_ONYX,-97.6f,18.6f,4,3},{M_ONYX,46,17,8,4},{M_ONYX,73.6f,19.6f,4,4},{M_MOONSTONE,80.6f,6.8f,3,3},{M_MOONSTONE,9.6f,59.2f,3,2},{M_MOONSTONE,146,-31,6,4},{M_COBALT,26,-11,4,3},{M_COBALT,-6.6f,30.6f,4,2},{M_COBALT,28,62.6f,4,3},{M_PLATINUM,28.6f,-25,4,3},{M_PLATINUM,59.6f,59.6f,4,3},{M_PLATINUM,-76.6f,5,3,3},{M_TANZANITE,36.8f,-4,3,3},
    {M_PEARL,51.6f,26.4f,7,5},{M_PEARL,137,34,8,4},{M_PEARL,-150,-17,10,7},{M_PEARL,133,-9,9,4},{M_PEARL,72,7,5,8} };
// all stones that hide at this place of the earth (pixels). returns how many
// ---------------- small maps of the whole earth: coast, mountains, climate ----------------
const int DEG = 256, WW = 360*DEG, WH = 180*DEG; // the earth in pixels: 92160 x 46080. DEG = pixels per degree. a save remembers it (block SIZE), so old worlds are moved when it changes
const int EW = 1440, EH = 720, ES = WW/EW;       // the small maps: 4 dots per degree, one dot = 64 pixels
struct Earth { std::vector<float> coast, high; std::vector<uint8_t> biome, lvl; std::vector<Vector2> wall; } E; // coast = pixels to the sea (minus = in the sea), high = 0..1 mountains, lvl = danger
static inline float wrapX(float x){ x = fmodf(x, (float)WW); return x < 0 ? x + WW : x; }
static inline float wrapD(float d){ return remainderf(d, (float)WW); } // shortest way around the earth
static inline Vector2 lonlat(float lon, float lat){ return { wrapX((lon+180)*DEG), (90-lat)*DEG }; }
std::vector<Vector2> readPath(const char* s){ std::vector<Vector2> v; while (*s){ char* e; float x = strtof(s, &e), y = strtof(e+1, &e); v.push_back({x, y}); s = *e ? e+1 : e; } return v; }
float segDist(Vector2 p, Vector2 a, Vector2 b){ Vector2 d = b-a, q = p-a; float t = clamp01(dot(q,d)/std::max(1e-6f, dot(d,d))); return len(q - d*t); }
// noise that fits together where the left and the right end of the earth meet. cell must divide 92160
float wn(float x, float y, int cell, uint32_t s){
    float fx = x/cell, fy = y/cell; int xi = (int)floorf(fx), yi = (int)floorf(fy), n = WW/cell; fx -= xi; fy -= yi; xi %= n; if (xi < 0) xi += n; int xj = xi+1 == n ? 0 : xi+1;
    auto r = [&](int a, int b){ return (hash32(a*73856093u ^ b*19349663u ^ s) & 0xffff)*(1/65535.f); };
    fx = fx*fx*(3-2*fx); fy = fy*fy*(3-2*fy); float a = r(xi,yi), b = r(xj,yi), c = r(xi,yi+1), d = r(xj,yi+1); return a+(b-a)*fx + (c-a)*fy + (a-b-c+d)*fx*fy;
}
void makeEarth(){
    if (!E.coast.empty()) return;
    std::vector<uint8_t> land(EW*EH, 0);
    auto fill = [&](const char* s, uint8_t v){ auto p = readPath(s); for (auto& q : p) q = { (q.x+180)*4, (90-q.y)*4 };
        for (int y = 0; y < EH; y++){ std::vector<float> xs; for (size_t i = 0; i < p.size(); i++){ Vector2 a = p[i], b = p[(i+1)%p.size()]; float cy = y+0.5f; if ((a.y <= cy) != (b.y <= cy)) xs.push_back(a.x + (cy-a.y)/(b.y-a.y)*(b.x-a.x)); }
            std::sort(xs.begin(), xs.end()); for (size_t i = 0; i+1 < xs.size(); i += 2) for (int x = (int)ceilf(xs[i]-0.5f); x < xs[i+1]-0.5f; x++) land[y*EW + (x+EW)%EW] = v; } };
    for (auto* s : LAND) fill(s, 1); for (auto* s : LAKES) fill(s, 0);
    auto isle = [&](float lon, float lat, float r){ float cx = (lon+180)*4, cy = (90-lat)*4, R = r*4; for (int y = std::max(0,(int)(cy-R)); y <= std::min(EH-1,(int)(cy+R+1)); y++) for (int x = (int)(cx-R); x <= cx+R+1; x++) if (len({x+0.5f-cx, y+0.5f-cy}) < R) land[y*EW + (x+EW)%EW] = 1; };
    for (auto& i : ISLES) isle(i[0], i[1], i[2]);
    // distance to the coast, on both sides
    auto dist = [&](uint8_t from){ std::vector<float> d(EW*EH); for (int i = 0; i < EW*EH; i++) d[i] = land[i] == from ? 0.f : 1e6f;
        for (int pass = 0; pass < 2; pass++){
            for (int y = 0; y < EH; y++) for (int x = 0; x < EW; x++){ float& v = d[y*EW+x]; int l = (x+EW-1)%EW, r = (x+1)%EW; v = std::min(v, d[y*EW+l]+1); if (y){ v = std::min({v, d[(y-1)*EW+x]+1, d[(y-1)*EW+l]+1.414f, d[(y-1)*EW+r]+1.414f}); } }
            for (int y = EH-1; y >= 0; y--) for (int x = EW-1; x >= 0; x--){ float& v = d[y*EW+x]; int l = (x+EW-1)%EW, r = (x+1)%EW; v = std::min(v, d[y*EW+r]+1); if (y < EH-1){ v = std::min({v, d[(y+1)*EW+x]+1, d[(y+1)*EW+l]+1.414f, d[(y+1)*EW+r]+1.414f}); } }
        } return d; };
    auto in = dist(0), out = dist(1); E.coast.resize(EW*EH); for (int i = 0; i < EW*EH; i++) E.coast[i] = (in[i] > 0 ? in[i]-0.5f : 0.5f-out[i])*ES;
    // mountains
    E.high.assign(EW*EH, 0); E.lvl.assign(EW*EH, 1);
    for (auto& r : RANGES){ auto p = readPath(r.line); for (auto& q : p) q = { (q.x+180)*4, (90-q.y)*4 }; float w = r.wide*4*1.25f;
        for (size_t k = 0; k+1 < p.size(); k++){ Vector2 a = p[k], b = p[k+1]; for (int y = (int)(std::min(a.y,b.y)-w); y <= std::max(a.y,b.y)+w; y++) for (int x = (int)(std::min(a.x,b.x)-w); x <= std::max(a.x,b.x)+w; x++){
            if (y < 0 || y >= EH) continue; float d = segDist({x+0.5f,y+0.5f}, a, b)/w; if (d >= 1) continue; int i = y*EW + (x+EW)%EW; float v = r.high*1.12f*(1 - d*d*0.95f); if (v > E.high[i]){ E.high[i] = v; E.lvl[i] = (uint8_t)r.lvl; } } } }
    // climate
    E.biome.resize(EW*EH);
    for (int y = 0; y < EH; y++) for (int x = 0; x < EW; x++){
        float lon = (x+0.5f)/4 - 180, lat = 90 - (y+0.5f)/4, a = fabsf(lat), n = wn(x*(float)ES, y*(float)ES, 2048, 71), n2 = wn(x*(float)ES, y*(float)ES, 640, 72); uint8_t b;
        bool mild = lon > -12 && lon < 16; // western europe is warmer than other places that far north
        a += (wn(x*(float)ES, y*(float)ES, 1280, 73)-0.5f)*7; if (lat < -59) b = BI_ICE; else if (a + n*5 > 76) b = BI_ICE; else if (a + n*5 > 68.5f) b = BI_TUNDRA; else if (a + n*4 > (mild ? 62 : 56)) b = BI_TAIGA;
        else if (a > 34) b = n*0.6f + n2*0.4f > 0.47f ? BI_FOREST : BI_GRASS; else if (a > 23) b = n > 0.62f ? BI_FOREST : BI_GRASS; else b = BI_SAVANNA;
        for (auto& r : REGIONS){ float dx = remainderf(lon-r.lon, 360)/r.rx, dy = (lat-r.lat)/r.ry; if (dx*dx + dy*dy < 0.72f + 0.55f*n2 && (r.biome != BI_REEF || E.coast[y*EW+x] < 0)) b = r.biome; }
        E.biome[y*EW+x] = b; }
    E.wall = readPath(GREATWALL); for (auto& q : E.wall) q = lonlat(q.x, q.y);
}
float earthRead(const std::vector<float>& m, float wx, float wy){
    float x = wx/ES - 0.5f, y = std::clamp(wy/ES - 0.5f, 0.f, EH-1.01f); int xi = (int)floorf(x), yi = (int)y; float fx = x-xi, fy = y-yi; int x0 = (xi+EW)%EW, x1 = (xi+1+EW)%EW;
    float a = m[yi*EW+x0], b = m[yi*EW+x1], c = m[(yi+1)*EW+x0], d = m[(yi+1)*EW+x1]; return a+(b-a)*fx + (c-a)*fy + (a-b-c+d)*fx*fy;
}
int gemsAt(float wx, float wy, uint8_t* out, int most){ int n = 0; float lon = wx/DEG - 180, lat = 90 - wy/DEG; for (auto& g : GEMS){ float dx = remainderf(lon-g.lon, 360)/g.rx, dy = (lat-g.lat)/g.ry; if (dx*dx + dy*dy < 1 && n < most && (!n || out[n-1] != g.mat)) out[n++] = g.mat; } return n; }
static inline int earthDot(float wx, float wy){ return std::clamp((int)(wy/ES), 0, EH-1)*EW + ((int)floorf(wx/ES)%EW+EW)%EW; }

// ---------------- making the land, one 64 x 64 piece at a time ----------------
const int CS = 64, CW = WW/CS, CH = WH/CS, LG = 4, LN = CS/LG; // LG = size of one dot of the light grid
struct Land { // hi = how high the mountain is, roof = this place is inside a mountain
    uint8_t mat[CS*CS], fl[CS*CS], hi[LN*LN], cold[LN*LN], roof[LN*LN]; bool changed = false, built = false; double when = 0; // changed = different from a fresh piece, built = you built something here
    bool painted = false, packed = false; uint8_t tone[CS*CS]; Color pm[CS*CS], pf[CS*CS]; std::vector<uint16_t> gem, glow; // the colors, worked out early so that flying is smooth
};
uint32_t landSeed = 1;
const Vector2 HOME = lonlat(8.6f, 48.5f); // the adventure starts here: a forest just north of the alps
static inline float cityR(int size){ return 70.f + 34*size; }
float coastNoise(float x, float y, uint32_t s){ return (wn(x,y,128,s+1)-0.5f)*110 + (wn(x,y,64,s+71)-0.5f)*54 + (wn(x,y,20,s+2)-0.5f)*20; } // bays and little islands
static inline uint32_t hash2(int x, int y, uint32_t s){ return hash32(x*73856093u ^ hash32(y*19349663u + s)); }

#include "cities.h"
float cityDry(int id, float u, float v){ Vector2 p = lonlat(CITIES[id].lon, CITIES[id].lat); p = {wrapX(p.x + u), p.y + v}; return earthRead(E.coast, p.x, p.y) + coastNoise(p.x, p.y, landSeed); } // how far the sea is
int cityCount(){ return (int)(sizeof CITIES/sizeof *CITIES); } const Spot2& cityOf(int k){ return CITIES[k]; } bool cityTaken(int k){ for (auto& m : MARKS) if (m.kind < LM_LAIR && len({(m.lon - CITIES[k].lon)*DEG, (m.lat - CITIES[k].lat)*DEG}) < 40) return true; return false; }
// one pixel of a famous place
bool markCell(int kind, int u, int v, uint8_t& m, uint8_t& f){
    int au = abs(u), av = abs(v), q = std::max(au, av); float r = sqrtf((float)(u*u+v*v)), a = atan2f((float)v, (float)u);
    auto pyramid = [&](int du, int dv, int s){ int k = std::max(abs(du), abs(dv)); if (k > s) return false; f = FL_CAVE; m = M_EMPTY; if (k <= 6){ if (abs(du) < 4 && abs(dv) < 3) m = M_CHEST; return true; } if (abs(du) < 6 && dv > 0) return true; m = k%6 == 0 ? M_MARBLE : M_SAND; return true; };
    switch (kind){
        case LM_PYRAMIDS: if (pyramid(u+34, v+20, 38) || pyramid(u-44, v-22, 30) || pyramid(u-52, v+46, 20)) return true; if (abs(u+20) < 16 && abs(v-52) < 5){ m = M_SAND; return true; } if (abs(u+40) < 6 && abs(v-52) < 7){ m = abs(v-52) > 4 ? M_GOLD : M_SAND; return true; } return false; // and the sphinx
        case LM_COLOSSEUM: { float e = sqrtf(u*u/900.f + v*v/576.f); if (e > 1.12f) return false; f = FL_TILE; m = M_EMPTY; if (e > 0.94f || (e > 0.62f && e < 0.72f)) m = ((int)((a+3.15f)*14) % 4 == 0) ? M_EMPTY : M_MARBLE; else if (e < 0.6f) f = FL_BEACH; return true; }
        case LM_EIFFEL: { Sight s{SG_EIFFEL, M_IRON, M_PSLATE, 0, 0, ""}; return sightCell(s, u, v, 1, m, f); }
        case LM_STONEHENGE: if (r > 30) return false; f = FL_GRASS; m = M_EMPTY; { int k = (int)floorf((a+3.1416f)*1.9099f*2); float c = (a+3.1416f)*1.9099f*2 - k; if ((r > 23 && r < 28 && c > 0.25f && c < 0.8f) || (r > 11 && r < 15 && c > 0.3f && c < 0.72f && k%2)) m = M_STONE; if (r < 4) m = M_SHINY; } return true;
        case LM_ULURU: { float e = sqrtf(u*u/2500.f + v*v/900.f) + (vnoise(u*0.09f+50, v*0.09f+50, 12)-0.5f)*0.35f; if (e > 1) return false; f = FL_CAVE; m = e < 0.25f ? M_SHINY : M_BRICK; return true; }
        case LM_MOAI: { int k = (int)floorf((u+60)/20.f), x = u+60 - k*20 - 10; if (k < 0 || k > 5 || v < -9 || v > 9 || abs(x) > 5) return false; f = FL_GRASS; m = M_STONE; if (abs(x) > 1 && abs(x) < 4 && v > -5 && v < -2) m = M_BASALT; if (abs(x) < 3 && v == 5) m = M_BASALT; return true; }
        case LM_STEPS: if (q > 34) return false; f = FL_CAVE; m = M_EMPTY; if (q < 7){ if (q < 4) m = M_CHEST; return true; } if (au < 6 || av < 6){ f = FL_TILE; return true; } m = q%7 == 0 ? M_MARBLE : M_ROCK; return true;
        case LM_TAJ: if (q > 40) return false; f = FL_TILE; m = M_EMPTY; if (au < 3 && v > 22){ f = FL_SHALLOW; return true; } if (r < 22 && r > 18 && !(au < 7 && v > 0)) m = M_MARBLE; if (r < 5) m = M_GOLD; if (au > 28 && au < 36 && av > 28 && av < 36) m = M_MARBLE; return true;
        case LM_AREA51: if (au > 60 || av > 40) return false; f = FL_ROAD; m = M_EMPTY; if ((au > 57 || av > 37) && !(au < 9 && v > 0)) m = M_METAL; if (abs(u-22) < 24 && abs(v) < 20){ f = FL_TILE; if ((abs(u-22) > 21 || abs(v) > 17) && !(abs(v) < 8 && u < 4)) m = M_CONCRETE; if (len({u-22.f, v*1.f}) < 11) m = len({u-22.f, v*1.f}) < 5 ? M_CRYSTAL : M_TITAN; } if (abs(u+38) < 10 && abs(v) < 8 && (u+100)%9 < 6 && (v+100)%9 < 6) m = M_CRATE; return true; // something landed here
        case LM_SANTA: if (r > 46) return false; f = FL_SNOW; m = M_EMPTY; if (au < 20 && av < 15){ f = FL_PLANK; if (au > 17 || av > 12){ if (!(v > 0 && au < 7)) m = (u+v)&4 ? M_BRICK : M_PLANK; } else if ((au > 9 && av < 11 && (av+2)%7 < 5)) m = M_CHEST; return true; } if (r > 26 && ((int)((a+3.15f)*5)%5 == 0) && r < 34) m = M_PINE; return m || r < 40;
        case LM_ATLANTIS: if (r > 70) return false; { int k = (int)(r/10); f = k%2 ? FL_SHALLOW : FL_TILE; m = M_EMPTY; bool bridge = au < 6 || av < 6; if (bridge) f = FL_TILE; else if (k%2 == 0 && (int)r%10 > 7) m = (int)((a+3.15f)*12)%5 ? M_MARBLE : M_EMPTY; if (r < 8) m = r < 4 ? M_CHEST : M_EMPTY; if (k == 2 && !bridge && (int)((a+3.15f)*3)%4 == 0 && (int)r%10 < 5) m = M_GOLD; } return true;
        case LM_LIBERTY: { Sight s{SG_STATUE, M_PGREEN, M_PSLATE, 0, 0, ""}; return sightCell(s, u, v, 1, m, f); }
        case LM_BIGBEN: { Sight s{SG_CLOCK, M_PCREAM, M_PSLATE, 0, 0, ""}; return sightCell(s, u, v, 1, m, f); }
        case LM_REDEEMER: if (r > 26) return false; f = FL_TILE; m = M_EMPTY; if ((au < 4 && v > -14 && v < 18) || (av < 3 && v < 2 && au < 21) || len({(float)u, v+15.f}) < 4) m = M_MARBLE; return true;
        case LM_ANGKOR: if (q > 58) return false; f = q > 48 ? FL_SHALLOW : FL_TILE; m = M_EMPTY; if (q > 48 && au < 6) f = FL_TILE; if (q == 44 || q == 45 || q == 30 || q == 31) m = au < 6 || av < 6 ? M_EMPTY : M_STONE; for (int k = 0; k < 5; k++){ float d = len({u - (k < 4 ? (k&1 ? 20.f : -20.f) : 0), v - (k < 4 ? (k&2 ? 20.f : -20.f) : 0)}); if (d < 8) m = d < 3.5f ? (k == 4 ? M_CHEST : M_GOLD) : (((int)d)&1 ? M_ROCK : M_STONE); } return true;
        case LM_PETRA: if (au > 34 || av > 26) return false; f = FL_REDSAND; m = v < 8 ? M_REDROCK : M_EMPTY; if (v < 8 && v > -20 && au < 16){ m = M_EMPTY; f = FL_TILE; if (v > 2 && (au == 14 || au == 13 || au == 7 || au == 6)) m = M_MARBLE; if (v < -13 && au < 5) m = M_CHEST; if (v < -4 && v > -9 && au > 4) m = M_REDROCK; } return true;
        case LM_OPERA: if (au > 34 || av > 18) return false; f = FL_TILE; m = M_EMPTY; for (int k = 0; k < 4; k++){ float x = u + 24.f - k*15, y = v + 1.f, d = sqrtf(x*x*1.6f + y*y*0.6f); if (d < 9.5f - k%2 && d > 6.6f - k%2 && x < 5) m = M_MARBLE; } return true; // white sails
        case LM_SHRINE: if (r > 44) return false; f = FL_SHALLOW; m = M_EMPTY; if (v > 14 && v < 34 && au < 26){ f = FL_PLANK; if ((au > 23 || v < 17 || v > 31) && (u&7) < 3) m = M_TORII; if (au < 3 && v > 26 && v < 31) m = M_CHEST; } if (au < 26 && v < 8 && v > -24){ if (v < -19) m = M_TORII; else if (v > -14 && v < -10 && au < 21) m = M_TORII; else if (au > 13 && au < 19) m = v > 4 ? M_OBSIDIAN : M_TORII; } return true; // the big gate in the water
        case LM_BASIL: if (q > 24) return false; f = FL_TILE; m = M_EMPTY; for (int k = 0; k < 9; k++){ int a2 = k%3-1, b2 = k/3-1; float d = len({u - a2*15.f, v - b2*15.f}); static const uint8_t C[9] = {M_EMERALD, M_RUBY, M_LAPIS, M_GOLD, M_GOLD, M_JADE, M_RUBY, M_LAPIS, M_AMBER}; if (d < 7) m = d < 2.4f ? C[k] : (((int)(atan2f(v - b2*15.f, u - a2*15.f)*3 + d + 20))&1 ? M_BRICK : M_MARBLE); } return true;
        case LM_GATE: if (av > 8){ if ((u+72)*(u+72) + v*v > 420) return false; f = FL_BEACH; m = M_EMPTY; return true; } if (au > 90) return false; f = FL_ROAD; m = M_EMPTY; if (v == 0 && (u&7) < 4) f = FL_LINE; if (av > 6) m = M_TORII; if ((au > 42 && au < 48) && av > 3) m = M_IRON; return true;
        case LM_SHERMAN: { if (r > 40) return false; float e = 1 + 0.25f*sinf(a*7) + 0.12f*sinf(a*13); f = FL_REDWOODG; m = r < 17*e ? (r > 15*e ? M_REDLEAF : M_REDWOOD) : (r > 20 && r < 30 && ((int)((a+3.15f)*7))%5 == 0 ? M_REDLEAF : M_EMPTY); return true; } // the biggest tree of the earth
        case LM_RUSHMORE: if (au > 44 || av > 17) return false; f = FL_GRAVEL; m = v < 11 ? M_GRANITE : M_EMPTY; for (int k = 0; k < 4; k++){ int x = u + 33 - k*22, ax = abs(x); if (ax < 9 && v > -13 && v < 10) m = M_MARBLE; if ((ax == 4 || ax == 3) && (v == -4 || v == -5)) m = M_OBSIDIAN; if (ax < 2 && v > -5 && v < 2) m = M_CONCRETE; if (ax < 4 && v == 5) m = M_BRICK; } return true;
        case LM_NASA: { if (au > 96 || av > 66) return false; f = FL_GRASS; m = M_EMPTY; // the space center: launch pad, hangar, control room, fuel, solar panels
            if ((au < 7 && v > 20) || (abs(v-4) < 6 && u < -20) || (abs(v-4) < 6 && u > 20)) f = (au < 7 && v > 20 ? u == 0 && v%8 < 4 : v == 4 && (u+200)%8 < 4) ? FL_LINE : FL_ROAD; if (r < 30) f = r > 24 && r < 26 ? FL_LINE : (r < 8 ? FL_ASH : FL_TILE);
            if (u > 16 && u < 23 && v > -44 && v < 8){ f = FL_TILE; if (u == 17 || u == 22 || (v+100)%6 == 0 || (u-17 + v+100)%6 == 0) m = M_TORII; }
            if (u > -92 && u < -44 && v > -58 && v < -10){ f = FL_TILE; int e = std::min({u+91, -45-u, v+57, -11-v}); bool door = v > -14 && abs(u+68) < 9; if (e < 3 && !door) m = ((u+100)/8)%3 == 0 ? M_LAPIS : M_MARBLE; else if (e >= 4 && e < 12 && v < -30 && (u+100)%10 < 7) m = (u+100)/10%3 == 0 ? M_CHEST : M_CRATE; }
            if (u > 40 && u < 92 && v > -52 && v < -22){ f = FL_CARPET; int e = std::min({u-41, 91-u, v+51, -23-v}); bool door = v > -26 && abs(u-66) < 6; if (e < 2 && !door) m = v > -30 && (u%8) < 5 ? M_GLASS : M_CONCRETE; else if ((v == -44 || v == -45 || v == -36 || v == -35) && u%12 < 8 && e > 4) m = v%2 ? M_GLASS : M_PLANK; }
            for (int k = 0; k < 4; k++){ float d = len({u + 78.f - (k&1)*24, v - 26.f - (k&2)*12}); if (d < 9) f = FL_TILE, m = d > 6.5f ? M_MARBLE : M_ICE; } if (u > 34 && u < 92 && v > 18 && v < 60 && (v-18)%14 < 9 && (u-34)%15 < 12){ m = (u-34)%15%4 == 3 || (v-18)%14%4 == 3 ? M_IRON : M_SAPPHIRE; } if ((au > 94 || av > 64) && !(au < 9 && v > 0) && (u+v+400)%4 < 2) m = M_IRON; } return true;
        case LM_CASTLE: if (au > 32 || av > 24) return false; f = FL_TILE; m = M_EMPTY; if ((au > 29 || av > 21) && !(v > 0 && au < 5)) m = M_MARBLE; for (int k = 0; k < 4; k++){ float d = len({u - (k&1 ? 27.f : -27.f), v - (k&2 ? 19.f : -19.f)}); if (d < 7) m = d < 4 ? M_LAPIS : M_MARBLE; } if (au < 14 && v < 4 && v > -16){ f = FL_CARPET; m = au > 11 || v < -13 || (v > 1 && au > 4) ? M_MARBLE : (au < 3 && v < -9 ? M_CHEST : (au > 7 && v < -8 ? M_CRATE : M_EMPTY)); } return true;
    }
    return false;
}
// how a famous place looks from above: returns the height, stone = 2 sand, 3 red rock, 4 old temple
float markRoof(int kind, int u, int v, uint8_t& stone){
    auto side = [](int du, int dv, int s){ return std::max(0, s + 1 - std::max(abs(du), abs(dv)))/39.f; };
    if (kind == LM_PYRAMIDS){ stone = 2; return std::max({side(u+34, v+20, 38), side(u-44, v-22, 30), side(u-52, v+46, 20)}); }
    if (kind == LM_ULURU){ stone = 3; float e = u*u/2500.f + v*v/900.f; return 0.75f*sqrtf(std::max(0.f, 1 - e)) + 0.25f*vnoise(u*0.12f+9, v*0.12f+9, 12); }
    if (kind == LM_STEPS){ stone = 4; return floorf(side(u, v, 34)*39/7)/5.f; } return -1;
}
void putTree(Land& L, int cx, int cy, int x0, int y0, int biome, uint32_t h){ // x0,y0 = corner of this piece
    int kind = 0; uint8_t leaf = M_LEAF, wood = M_WOOD; float core = 2.1f, r = 5.5f + (h>>8)%40*0.1f;
    switch (biome){ case BI_TAIGA: case BI_TUNDRA: leaf = M_PINE; wood = M_PINEWOOD; kind = 1; core = 1.7f; r = 4.5f + (h>>8)%35*0.1f; break; case BI_JUNGLE: leaf = M_JLEAF; r += 2.4f; break; case BI_SAVANNA: leaf = M_ACACIA; wood = M_ACAWOOD; kind = 5; r += 2.5f; break; case BI_SAKURA: leaf = h%3 ? M_BLOSSOM : M_BLOSSOM2; wood = M_CHERRY; r += 0.8f; break;
        case BI_MED: leaf = h%3 ? M_LEAF : M_PINE; if (h%3 == 0) wood = M_PINEWOOD; r = 3.6f + (h>>8)%25*0.1f; break; case BI_DESERT: case BI_OUTBACK: leaf = M_CACTUS; kind = 2; r = 3.4f; break; case BI_FOREST: if (h%5 == 0){ leaf = M_PINE; wood = M_PINEWOOD; kind = 1; core = 1.7f; } else if (h%7 == 0){ leaf = M_BIRCHLEAF; wood = M_BIRCH; } break; }
    if (biome == 100){ leaf = M_PALM; wood = M_PALMWOOD; kind = 3; r = 7; }
    switch (biome){ case BI_BIRCH: leaf = h%6 ? M_BIRCHLEAF : M_PINE; wood = h%6 ? M_BIRCH : M_PINEWOOD; if (h%6 == 0) kind = 1; r = 4.6f + (h>>8)%30*0.1f; break; case BI_BAMBOO: leaf = M_BAMBOOLEAF; wood = M_BAMBOO; kind = 4; r = 9 + (h>>8)%40*0.1f; break; case BI_REDWOOD: leaf = M_REDLEAF; wood = M_REDWOOD; kind = 1; r = 9.5f + (h>>8)%36*0.1f; core = r*0.36f; break; case BI_MAPLE: leaf = h%3 ? M_MAPLERED : M_MAPLEGOLD; wood = M_MAPLEWOOD; break;
        case BI_ROSEWOOD: leaf = h%4 ? M_ROSELEAF : M_JLEAF; wood = h%4 ? M_ROSEWOOD : M_WOOD; r += 1.8f; core = 2.4f; break; case BI_EBONY: leaf = h%4 ? M_EBONYLEAF : M_JLEAF; wood = h%4 ? M_EBONY : M_WOOD; r += 1.4f; break; case BI_MANGROVE: leaf = M_MANGLEAF; wood = M_MANGWOOD; core = 1.8f; break; case BI_BAOBAB: if (h%4 == 0){ leaf = M_ACACIA; wood = M_ACAWOOD; kind = 5; r += 2; } else { leaf = M_LEAF; wood = M_BAOBAB; r = 8 + (h>>8)%30*0.1f; core = r*0.52f; } break; case BI_BADLANDS: leaf = M_CACTUS; kind = 2; r = 3.4f; break; case BI_FERN: if (h%3){ leaf = M_FERN; wood = M_MANGWOOD; kind = 3; r = 6.4f; } break; case BI_BLACKSAND: leaf = M_BIRCHLEAF; wood = M_BIRCH; r = 3.6f; break; }
    int R = (int)r + 2;
    for (int y = std::max(cy-R, y0); y <= std::min(cy+R, y0+CS-1); y++) for (int x = std::max(cx-R, x0); x <= std::min(cx+R, x0+CS-1); x++){
        float dx = (float)(x-cx), dy = (float)(y-cy), d = sqrtf(dx*dx+dy*dy), a = atan2f(dy, dx); int i = (y-y0)*CS + x-x0; if (L.mat[i] || L.fl[i] == FL_PLANK) continue; uint8_t m = 0; // no trees inside of cabins
        if (kind == 0){ float e = r*(0.8f + 0.36f*vnoise(cosf(a)*2.2f+9, sinf(a)*2.2f+9, h)); if (d < e) m = leaf; float spoke = fabsf(sinf(a*2.5f + (h&7))); if (d < core || (d < e*0.7f && spoke*d < 0.75f)) m = wood; }
        else if (kind == 1){ float e = r*(0.72f + 0.34f*fabsf(cosf(a*4 + (h&7)))); if (d < e) m = leaf; if (d < core) m = wood; }
        else if (kind == 4){ int q = hash2((x>>2), (y>>2), h)%3; int u = x&3, v = y&3; if (d < r && q){ if (u == 1 && v < 3) m = wood; else if (u == 2 && v == 1) m = leaf; else if (q == 2 && u == 0 && v == 2) m = leaf; } } // bamboo: many thin poles
        else if (kind == 5){ float e = r*(0.7f + 0.5f*vnoise(cosf(a)*3+9, sinf(a)*3+9, h)); if (d < e && (d > e*0.72f || vnoise(x*0.5f, y*0.5f, h+3) > 0.40f)) m = leaf; float spoke = fabsf(sinf(a*1.5f + (h&7))); if (d < 1.9f || (d < e*0.66f && spoke*d < 0.8f)) m = wood; } // acacia: a flat umbrella
        else if (kind == 2){ if (fabsf(dx) < 1.6f && fabsf(dy) < r) m = leaf; if (fabsf(dy - 1) < 1.1f && fabsf(dx) < r) m = leaf; }
        else { float e = r*(0.35f + 0.65f*powf(fabsf(cosf(a*3 + (h&7))), 1.6f)); if (d < e) m = leaf; if (d < 2.2f) m = wood; }
        if (m) L.mat[i] = m; }
}
void putBlob(Land& L, int cx, int cy, int x0, int y0, float r, uint32_t h, uint8_t m, uint8_t m2){
    int R = (int)(r*1.3f) + 1; for (int y = std::max(cy-R, y0); y <= std::min(cy+R, y0+CS-1); y++) for (int x = std::max(cx-R, x0); x <= std::min(cx+R, x0+CS-1); x++){
        float dx = (float)(x-cx), dy = (float)(y-cy), a = atan2f(dy, dx); if (sqrtf(dx*dx+dy*dy) > r*(0.72f + 0.5f*vnoise(cosf(a)*2+5, sinf(a)*2+5, h))) continue; int i = (y-y0)*CS + x-x0; if (!L.mat[i]) L.mat[i] = m2 && vnoise(x*0.3f, y*0.3f, h+1) > 0.66f ? m2 : m; }
}
void putStone(Land& L, int cx, int cy, int x0, int y0, float r, uint32_t h, uint8_t shell, uint8_t gem){ // a round rock, the treasure is in the middle
    int R = (int)(r*1.3f) + 1; for (int y = std::max(cy-R, y0); y <= std::min(cy+R, y0+CS-1); y++) for (int x = std::max(cx-R, x0); x <= std::min(cx+R, x0+CS-1); x++){
        float dx = (float)(x-cx), dy = (float)(y-cy), a = atan2f(dy, dx), d = sqrtf(dx*dx+dy*dy), e = r*(0.72f + 0.5f*vnoise(cosf(a)*2+5, sinf(a)*2+5, h)); if (d > e) continue; int i = (y-y0)*CS + x-x0; if (!L.mat[i]) L.mat[i] = d < e*0.70f || hash2(x, y, h)%9 == 0 ? gem : shell; }
}
// small sights that belong to a climate: red gates and ponds in japan, windmills in holland, stone circles in scotland ...
void putSight(Land& L, int cx, int cy, int x0, int y0, int biome, uint32_t h){
    const int R = 30; for (int y = std::max(cy-R, y0); y <= std::min(cy+R, y0+CS-1); y++) for (int x = std::max(cx-R, x0); x <= std::min(cx+R, x0+CS-1); x++){
        int u = x-cx, v = y-cy, au = abs(u), av = abs(v), i = (y-y0)*CS + x-x0; float r = sqrtf((float)(u*u+v*v)), a = atan2f((float)v, (float)u); int m = -1, f = -1;
        switch (biome){
            case BI_SAKURA: if (h%3 == 0){ float e = 15 + 6*vnoise(cosf(a)*2+4, sinf(a)*2+4, h); if (r < e) f = FL_SHALLOW, m = 0; else if (r < e+2.2f) m = hash2(x,y,h)%5 ? M_STONE : 0; if (au < 3 && r < e+3) f = FL_PLANK, m = 0; } // a pond with a bridge
                else if (av < 11 && au < 17){ f = v > -7 && au < 7 ? FL_GRAVEL : -1; if (v >= -10 && v <= -8) m = M_TORII; else if (v == -5 || v == -4) m = au < 14 ? M_TORII : 0; else if (au >= 9 && au <= 11 && v > -8) m = v > 7 ? M_OBSIDIAN : M_TORII; else m = 0; } break; // the red gate
            case BI_BAMBOO: if (au < 15 && av < 15){ int q = std::max(au, av); f = FL_PLANK; m = 0; if (q > 12) m = av > 12 && v > 0 && au < 5 ? 0 : (hash2(x>>1,y>>1,h)%6 ? M_TORII : M_PLANK); else if (q < 3) m = M_CHEST; else if (au == 8 && av == 8) m = M_GOLD; } break; // a small temple
            case BI_TULIP: { if (r < 9) f = FL_PLANK, m = r > 6.6f ? (v > 0 && au < 3 ? 0 : M_BRICK) : (r < 2.4f ? M_CRATE : 0); if (r > 3 && r < 26 && fabsf(remainderf(a + 0.5f, 1.5708f))*r < 2.2f) m = M_PLANK; } break; // a windmill
            case BI_HEATH: if (r > 15 && r < 20 && fabsf(remainderf(a, 0.698f))*r < 2.6f) m = M_STONE; else if (r < 3.5f) m = M_GRANITE; break;
            case BI_BLACKSAND: if (r < 14 + 4*vnoise(cosf(a)*2+4, sinf(a)*2+4, h)){ m = 0; f = FL_SHALLOW; } else if (r < 23 && hash2(x>>2, y>>2, h)%5 < 2) m = M_BASALT; break; // a hot spring between columns
            case BI_SALT: if (r < 22*(0.6f + 0.5f*vnoise(cosf(a)*2+4, sinf(a)*2+4, h))) f = FL_SHALLOW; break;
            case BI_LAVENDER: if (au < 13 && av < 9){ f = FL_PLANK; bool door = v > 0 && au < 4; m = (au > 10 || av > 6) && !door ? M_BRICK : (au > 6 && av < 5 && v < 3 ? M_CRATE : 0); } break; // a farm
            case BI_BAOBAB: case BI_SAVANNA: if (h%4 == 0 && r < 19*(0.6f + 0.5f*vnoise(cosf(a)*2+4, sinf(a)*2+4, h))) f = FL_SHALLOW, m = 0; break; // a water hole
            case BI_REDWOOD: if (h%2 == 0 && av < 5 && au < 28) m = av < 4 && au < 26 && hash2(x,y,h)%14 ? M_REDWOOD : M_REDLEAF; break; // a fallen giant
        }
        if (f >= 0) L.fl[i] = (uint8_t)f; if (m >= 0) L.mat[i] = (uint8_t)m; }
}
void putHouse(Land& L, int cx, int cy, int x0, int y0, uint32_t h){ // a cabin in the woods, full of crates
    const int A = 18, B = 13; for (int y = std::max(cy-B, y0); y <= std::min(cy+B, y0+CS-1); y++) for (int x = std::max(cx-A, x0); x <= std::min(cx+A, x0+CS-1); x++){
        int u = x-cx, v = y-cy, i = (y-y0)*CS + x-x0; L.fl[i] = FL_PLANK; L.mat[i] = 0; int e = std::min(A-abs(u), B-abs(v)); bool door = h&1 ? (v > 0 && abs(u) < 7) : (u > 0 && abs(v) < 7);
        if (e < 2){ if (!door) L.mat[i] = (abs(u)%12 < 4 && B-abs(v) < 2) ? M_GLASS : M_PLANK; continue; }
        for (int k = 0; k < 4; k++){ int bx = k&1 ? 9 : -15, by = k&2 ? 4 : -10; if ((h>>(k*3+3))%5 && u >= bx && u < bx+6 && v >= by && v < by+6) L.mat[i] = M_CRATE; } }
}
void putBoat(Land& L, int cx, int cy, int x0, int y0, uint32_t h){ // a wreck at sea
    for (int y = std::max(cy-9, y0); y <= std::min(cy+9, y0+CS-1); y++) for (int x = std::max(cx-24, x0); x <= std::min(cx+24, x0+CS-1); x++){
        float u = (float)(x-cx)/24, v = (float)(y-cy)/(9*(1-0.75f*u*u)); int i = (y-y0)*CS + x-x0; if (fabsf(v) > 1 || hash2(x,y,h)%9 == 0) continue; L.fl[i] = FL_PLANK; L.mat[i] = fabsf(v) > 0.76f || abs(x-cx) > 21 ? M_PLANK : 0; int d = x-cx; if (abs(y-cy) < 3 && ((d > -14 && d < -8) || (d > 8 && d < 14))) L.mat[i] = d > 0 ? M_CHEST : M_CRATE; }
}
uint8_t oreFor(int lvl, float deep, float k){ // which treasure hides here. k = 0..1, the same for a whole area
    switch (lvl){
        case 1: return k < 0.42f ? M_COAL : (k < 0.80f || deep < 0.16f ? M_COPPER : (k < 0.93f ? M_IRON : M_GOLD));
        case 2: return k < 0.24f ? M_COAL : (k < 0.44f ? M_COPPER : (k < 0.72f ? M_IRON : (k < 0.88f || deep < 0.2f ? M_GOLD : M_CRYSTAL)));
        case 3: return k < 0.14f ? M_COAL : (k < 0.42f ? M_IRON : (k < 0.62f ? M_GOLD : (k < 0.78f || deep < 0.15f ? M_CRYSTAL : M_TITAN)));
        case 4: return k < 0.24f ? M_IRON : (k < 0.46f ? M_GOLD : (k < 0.68f ? M_CRYSTAL : M_TITAN));
        default: return k < 0.3f ? M_GOLD : (k < 0.6f ? M_CRYSTAL : M_TITAN);
    }
}
// ---------------- the other planets and the sun ----------------
// every planet has the same size as the earth in pixels and uses the same pieces of 64 x 64, only makePlanet makes other land.
// jupiter, saturn, uranus and neptune have no ground: there you fly over clouds and between islands of ice. new planets go at the end, saves store the numbers
enum World { PL_EARTH, PL_MERCURY, PL_VENUS, PL_MARS, PL_JUPITER, PL_SATURN, PL_URANUS, PL_NEPTUNE, PL_SUN, PL_COUNT }; int planet = PL_EARTH; // where you are
struct PlanetInfo { const char *name, *text; Vector3 light, roof; int danger; uint8_t cave, rock, hard; uint8_t ore[4]; float many; float lon, lat; int craters; std::vector<int> res; float size, orbit; }; // light = color of the day, roof = color of the mountains, ore = from common to rare, many = how much of the land is mountain (less = more), lon lat = where the rocket lands
const PlanetInfo PLANETS[PL_COUNT] = {
    {"the earth","home. burn it, explore it, love it",{1,1,1},{0,0,0},1,FL_CAVE,M_ROCK,M_STONE,{M_COAL,M_COPPER,M_IRON,M_GOLD},0,-80.75f,28.5f,0,{R_WOOD,R_CRYSTAL,R_DIAMOND,R_SALT},34,0.36f},
    {"mercury","the smallest planet, close to the sun. full of craters and iron",{1.12f,1.04f,0.96f},{0.46f,0.42f,0.41f},3,FL_CAVE,M_MERCROCK,M_GRANITE,{M_GRAPHITE,M_COREIRON,M_SULFUR,M_METEORITE},0.63f,0,0,6,{R_GRAPHITE,R_COREIRON,R_SULFUR,R_METEORITE},17,0.20f},
    {"venus","the hottest planet. acid lakes, rivers of lava, metal snow",{1.10f,0.92f,0.66f},{0.56f,0.36f,0.20f},4,FL_CAVEHOT,M_VENUSROCK,M_BASALT,{M_METALSNOW,M_SULFUR,M_ACID,M_OBSIDIAN},0.60f,0,0,1,{R_ACID,R_METALSNOW,R_SULFUR,R_OBSIDIAN},30,0.28f},
    {"mars","the red planet. it has the biggest volcano of all planets",{1.06f,0.92f,0.84f},{0.62f,0.32f,0.20f},3,FL_CAVE,M_MARSROCK,M_GRANITE,{M_RUST,M_OLIVINE,M_IRON,M_GOLD},0.62f,-126,14,4,{R_RUST,R_OLIVINE,R_DRYICE,R_IRON},23,0.44f},
    {"jupiter","the biggest planet. a ball of clouds with a giant storm",{1.04f,0.97f,0.90f},{0.84f,0.74f,0.60f},4,FL_CAVEICE,M_AMMONIA,M_AMMONIA,{M_HYDROGEN,M_HELIUM,M_METALH,M_CRYSTAL},0.66f,0,-14,0,{R_AMMONIA,R_HYDROGEN,R_METALH,R_HELIUM},74,0.555f},
    {"saturn","the planet with the rings. it rains diamonds here",{1.05f,0.99f,0.88f},{0.80f,0.72f,0.54f},4,FL_CAVEICE,M_RINGICE,M_ICE,{M_HELIUM,M_HYDROGEN,M_DIAMOND,M_SILVER},0.67f,0,7,0,{R_RINGICE,R_HELIUM,R_HYDROGEN,R_DIAMOND},60,0.69f},
    {"uranus","an ice giant that lies on its side",{0.90f,1.03f,1.06f},{0.48f,0.78f,0.80f},5,FL_CAVEICE,M_METHANE,M_ICE,{M_HYDROGEN,M_SUPERICE,M_DIAMOND,M_SAPPHIRE},0.62f,0,0,0,{R_METHANE,R_SUPERICE,R_HYDROGEN,R_DIAMOND},42,0.81f},
    {"neptune","dark, cold, and the fastest winds of all",{0.74f,0.86f,1.10f},{0.40f,0.54f,0.88f},5,FL_CAVEICE,M_NITROGEN,M_ICE,{M_METHANE,M_BLUEDIAMOND,M_SAPPHIRE,M_CRYSTAL},0.62f,0,-12,0,{R_NITROGEN,R_BLUEDIAMOND,R_METHANE,R_SAPPHIRE},40,0.915f},
    {"the sun","our star. everything is fire. you will like it",{1.20f,1.06f,0.86f},{0.42f,0.16f,0.08f},5,FL_CAVEHOT,M_SUNCRUST,M_SUNCRUST,{M_PLASMA,M_HELIUM,M_STARCORE,M_GOLD},0.68f,0,0,0,{R_PLASMA,R_STARCORE,R_HELIUM,R_EMBER},150,0},
};
// places on the planets that have a name. kind: 0 only a name, 1 high mountain, 2 big crater, 3 storm, 4 canyon
struct PlanetSpot { int planet; const char* name; float lon, lat, rx, ry; int kind; };
const PlanetSpot SPOTS[] = {
    {PL_MERCURY,"caloris basin",160,30,8,8,2}, {PL_MERCURY,"rembrandt crater",88,-33,5,5,2}, {PL_MERCURY,"raditladi crater",119,27,2.4f,2.4f,2}, {PL_MERCURY,"the icy craters of the north",0,85,180,6,0}, {PL_MERCURY,"the icy craters of the south",0,-85,180,6,0},
    {PL_VENUS,"maxwell mountains",3,65,7,5,1}, {PL_VENUS,"maat mons",-165.5f,0.5f,3.4f,3.4f,1}, {PL_VENUS,"aphrodite",105,-6,24,7,1}, {PL_VENUS,"mead crater",57,12.5f,3,3,2},
    {PL_MARS,"olympus mons",-134,18.6f,5.6f,5.6f,1}, {PL_MARS,"arsia mons",-120.5f,-9,3,3,1}, {PL_MARS,"pavonis mons",-113,0.8f,2.6f,2.6f,1}, {PL_MARS,"ascraeus mons",-104.5f,11.8f,3,3,1}, {PL_MARS,"valles marineris",-62,-11,28,2,4}, {PL_MARS,"hellas basin",70,-42,10,8,2}, {PL_MARS,"gale crater. a little robot lives here",137.4f,-4.6f,1.5f,1.5f,2}, {PL_MARS,"the north pole of mars",0,85,180,8,0}, {PL_MARS,"the south pole of mars",0,-85,180,8,0},
    {PL_JUPITER,"the great red spot",12,-22,9,5,3}, {PL_JUPITER,"oval ba",70,-33,4,2.4f,3}, {PL_JUPITER,"the northern lights of jupiter",0,82,180,9,0},
    {PL_SATURN,"the rings of saturn",0,0,400,5,0}, {PL_SATURN,"the hexagon",0,84,180,8,0}, {PL_SATURN,"the great white storm",-60,35,8,4,3},
    {PL_URANUS,"the bright pole",0,75,180,16,0}, {PL_URANUS,"the dark pole",0,-78,180,13,0}, {PL_NEPTUNE,"the great dark spot",18,-20,9,5,3}, {PL_NEPTUNE,"the scooter",-40,-42,6,2,3}, {PL_NEPTUNE,"the wizard's eye",60,-53,4,3,3},
    {PL_SUN,"the north pole of the sun",0,80,180,11,0}, {PL_SUN,"the south pole of the sun",0,-80,180,11,0}, {PL_SUN,"the big sunspot",26,14,7,5,3}, {PL_SUN,"the twin sunspots",-48,-17,6,3,3},
};
Vector2 padOf(int p){ return lonlat(PLANETS[p].lon, PLANETS[p].lat); } // where the rocket stands
bool gasPlanet(int p){ return p >= PL_JUPITER && p <= PL_NEPTUNE; }
float spotDist(const PlanetSpot& s, float x, float y){ float dx = remainderf(x/DEG - 180 - s.lon, 360)/s.rx, dy = (90 - y/DEG - s.lat)/s.ry; return sqrtf(dx*dx + dy*dy); } // below 1 = inside
float craterAt(int p, float x, float y){ // 0 = the middle of a crater, 1 = its edge
    const int Q = 640; int i0 = (int)floorf(x/Q), j0 = (int)floorf(y/Q); float best = 9; for (int j = j0-1; j <= j0+1; j++) for (int i = i0-1; i <= i0+1; i++){ int iw = ((i%(WW/Q)) + WW/Q)%(WW/Q); uint32_t h = hash2(iw, j, landSeed + p*977 + 70), g = hash32(h + 5); if ((int)(h%10) >= PLANETS[p].craters) continue; float dx = x - i*Q - (float)(g%Q), dy = y - j*Q - (float)((g>>12)%Q), R = 50.f + (h>>5)%170; best = std::min(best, sqrtf(dx*dx + dy*dy)/R); }
    return best;
}
float planetHigh(int p, float x, float y){ // above 0.5 = a mountain
    const PlanetInfo& I = PLANETS[p]; const uint32_t S = landSeed + p*977; float lat = 90 - y/DEG, h = 0.5f + (wn(x,y,512,S+1)*0.50f + wn(x,y,128,S+2)*0.32f + wn(x,y,48,S+3)*0.18f - I.many)*1.7f + (wn(x,y,5120,S+32)-0.5f)*0.5f, bump = (wn(x,y,96,S+4)-0.5f)*0.34f;
    if (I.craters){ float c = craterAt(p, x, y); if (c < 0.86f) h = std::min(h, 0.30f); else if (c < 1.12f && wn(x,y,80,S+5) > 0.36f) h = std::max(h, 0.5f + 0.34f*(1 - fabsf(c-0.98f)/0.13f)); }
    for (auto& s : SPOTS){ if (s.planet != p || !s.kind) continue; float d = spotDist(s, x, y); if (d > 1.4f) continue; d += bump*0.4f; if (s.kind == 1) h = std::max(h, 0.5f + 0.8f*(1-d)); if (s.kind == 2) h = d < 0.9f ? std::min(h, 0.32f) : (d < 1.06f ? std::max(h, 0.62f) : h); if (s.kind == 3 && d < 1) h = std::min(h, 0.30f); if (s.kind == 4) h = d < 0.72f ? std::min(h, 0.30f) : (d < 1.05f ? std::max(h, 0.70f) : h); }
    if (p == PL_SATURN && fabsf(lat) < 5) h = std::min(h, 0.3f); // room for the rings
    Vector2 a = padOf(p); float d = len({wrapD(a.x - x), a.y - y}); return h - std::max(0.f, 1 - std::max(0.f, d - 70)/90); // flat where the rocket lands
}
int planetFloor(int p, float x, float y){ // what is on the ground, or which color the clouds have
    const uint32_t S = landSeed + p*977; float lat = 90 - y/DEG, n = wn(x,y,10240,S+30)*0.40f + wn(x,y,2560,S+31)*0.30f + wn(x,y,640,S+11)*0.18f + wn(x,y,128,S+12)*0.12f; // big dark and light areas with rough edges
   
    if (gasPlanet(p)){ // stripes that swirl
        float q = lat + (wn(x,y,1280,S+13)-0.5f)*9 + (wn(x,y,256,S+14)-0.5f)*3 + (wn(x,y,64,S+15)-0.5f)*0.9f; for (auto& s : SPOTS) if (s.planet == p && s.kind == 3){ float d = spotDist(s, x, y) + (wn(x,y,128,S+16)-0.5f)*0.2f; if (d < 1){ int ring = (int)(d*6 + wn(x,y,256,S+17)*1.4f); return p == PL_JUPITER ? (ring%3 == 2 ? FL_JUP2 : FL_JUPRED) : p == PL_SATURN ? (ring%2 ? FL_JUP3 : FL_SAT1) : (s.ry < 2.5f ? FL_NEP3 : ring%3 == 2 ? FL_NEP2 : FL_RING); } if (d < 1.25f && p == PL_JUPITER) return FL_JUP3; }
        if (p == PL_JUPITER){ float b = sinf(q*0.42f) + 0.5f*sinf(q*0.97f + 1); return b > 0.55f ? FL_JUP3 : (b > -0.25f ? FL_JUP1 : FL_JUP2); }
        if (p == PL_SATURN){ if (fabsf(lat) < 5) return fabsf(fabsf(lat) - 3.1f) < 0.35f ? FL_SAT2 : FL_RING; return sinf(q*0.5f) > 0.1f ? FL_SAT1 : FL_SAT2; }
        if (p == PL_URANUS) return lat > 62 + 6*n ? FL_URA1 : (sinf(q*0.22f) + (n-0.5f) > 0.2f ? FL_URA1 : FL_URA2);
        float c = wn(x + 3*y, y*4, 640, S+18); return c > 0.80f ? FL_NEP3 : (sinf(q*0.3f) > 0 ? FL_NEP1 : FL_NEP2); }
    switch (p){
        case PL_MERCURY: return fabsf(lat) > 80 && craterAt(p, x, y) < 0.8f ? FL_ICE : (craterAt(p, x, y) < 0.88f || n < 0.42f ? FL_MERCD : FL_MERC);
        case PL_VENUS: { float r = fabsf(wn(x,y,1280,S+19)*0.72f + wn(x,y,256,S+20)*0.28f - 0.5f); Vector2 a = padOf(p); bool nearPad = len({wrapD(a.x-x), a.y-y}) < 90; if (r < 0.009f && !nearPad) return FL_LAVA; if (wn(x,y,2560,S+21)*0.6f + wn(x,y,320,S+29)*0.3f + wn(x,y,64,S+22)*0.1f > 0.68f && !nearPad) return FL_ACID; return r < 0.02f || n < 0.45f ? FL_VENUSD : FL_VENUS; }
        case PL_MARS: if (fabsf(lat) + (n-0.5f)*14 > 76) return FL_DRYICE; if (spotDist(SPOTS[13], x, y) < 0.95f) return FL_MARSD; return n < 0.40f ? FL_MARSD : FL_MARS;
        case PL_SUN: { for (auto& s : SPOTS) if (s.planet == p && s.kind == 3){ float d = spotDist(s, x, y) + (wn(x,y,128,S+16)-0.5f)*0.5f; if (d < 0.8f) return FL_SUNSPOT; if (d < 1) return FL_SUN2; } if (fabsf(lat) < 36 && fabsf(lat) > 5 && wn(x,y,1280,S+23)*0.75f + wn(x,y,64,S+24)*0.25f > 0.79f) return FL_SUNSPOT; return n > 0.52f ? FL_SUN2 : FL_SUN; }
    }
    return FL_GRAVEL;
}
void makePlanet(int p, int cx, int cy, Land& L){ // the same job as makeLand, for the other planets
    const PlanetInfo& I = PLANETS[p]; const uint32_t S = landSeed + p*977; const int x0 = cx*CS, y0 = cy*CS, N = CS/8 + 1; const float lat = 90 - (y0 + CS/2)/(float)DEG; const bool gas = gasPlanet(p); static_assert(PL_MARS == 3, "SPOTS[13] is valles marineris");
    float high[N*N], tA[N*N], tB[N*N], room[N*N]; for (int j = 0; j < N; j++) for (int i = 0; i < N; i++){ int k = j*N+i; float x = (float)(x0+i*8), y = (float)(y0+j*8); high[k] = planetHigh(p, x, y); tA[k] = tB[k] = 1; room[k] = 0; if (high[k] > 0.4f){ tA[k] = fabsf(wn(x,y,80,S+5)*0.8f + wn(x,y,32,S+6)*0.2f - 0.5f); tB[k] = fabsf(wn(x,y,120,S+7)*0.85f + wn(x,y,40,S+8)*0.15f - 0.5f); room[k] = wn(x,y,96,S+9)*0.8f + wn(x,y,30,S+10)*0.2f; } }
    uint8_t roof[LN*LN] = {}, quick[17*17]; const int QG = 4; for (int j = 0; j < 17; j++) for (int i = 0; i < 17; i++) quick[j*17+i] = (uint8_t)planetFloor(p, (float)(x0+i*QG), (float)(y0+j*QG)); // the ground is worked out for every 4th pixel, borders are dithered
    for (int y = 0; y < CS; y++) for (int x = 0; x < CS; x++){
        const int i = y*CS+x, gx = x0+x, gy = y0+y, k = (y>>3)*N + (x>>3); float fx = (x&7)*0.125f, fy = (y&7)*0.125f; uint32_t h = hash2(gx, gy, S); auto mixN = [&](const float* f){ return (f[k]*(1-fx) + f[k+1]*fx)*(1-fy) + (f[k+N]*(1-fx) + f[k+N+1]*fx)*fy; };
        uint8_t m = M_EMPTY, f = quick[((y + (int)(h>>4&3))/QG)*17 + (x + (int)(h>>8&3))/QG]; float hg = mixN(high);
        if (hg > 0.5f){ float deep = hg - 0.5f, wob = (wn((float)gx,(float)gy,24,S+25)-0.5f)*0.12f; f = I.cave; bool open = mixN(tA) < 0.050f || mixN(tB) < 0.034f || (mixN(room) > 0.72f && deep > 0.10f);
            if (!open){ m = deep + wob > 0.30f ? I.hard : I.rock; if (p == PL_VENUS && deep + wob < 0.05f) m = h%4 ? M_METALSNOW : M_VENUSROCK; if (p == PL_MARS && fabsf(lat) > 76 && deep + wob < 0.12f) m = M_DRYICE; if (p == PL_MERCURY && fabsf(lat) > 80 && deep < 0.06f) m = M_ICE;
                float ore = wn((float)gx,(float)gy,10,S+27); if (ore > 0.80f && deep > 0.02f){ float q = wn((float)gx,(float)gy,40,S+28); m = I.ore[q < 0.42f ? 0 : (q < 0.60f || deep < 0.08f ? 1 : (q < 0.76f ? 2 : 3))]; } else if (gas && wn((float)gx,(float)gy,24,S+29) > 0.80f) m = M_SNOW; }
            else if (p == PL_VENUS && mixN(room) > 0.80f && deep > 0.16f) f = FL_LAVA; }
        L.mat[i] = m; L.fl[i] = f; if (caveFloor(f) && f != FL_LAVA){ int q = (y>>2)*LN + (x>>2); roof[q]++; L.roof[q] = 1; } else if (f == FL_LAVA && hg > 0.5f){ int q = (y>>2)*LN + (x>>2); roof[q]++; L.roof[q] = 1; }
        if (!(x&3) && !(y&3)){ int q = (y>>2)*LN + (x>>2); L.hi[q] = (uint8_t)(255*clamp01(hg)); L.cold[q] = (uint8_t)(255*clamp01(p == PL_MARS && fabsf(lat) > 74 ? 0.9f : (p == PL_VENUS ? (hg-0.62f)*2.0f : 0.f))); }
    }
    for (int q = 0; q < LN*LN; q++) if (roof[q] < 8) L.roof[q] = 0;
    const Vector2 pad = padOf(p); const float px0 = wrapD(pad.x - x0), py0 = pad.y - y0;
    auto spots = [&](int G2, int reach, uint32_t s, auto f){ for (int j = (int)floorf((y0-reach)/(float)G2); j <= (y0+CS+reach)/G2; j++) for (int i = (int)floorf((x0-reach)/(float)G2); i <= (x0+CS+reach)/G2; i++){ int iw = ((i%(WW/G2))+WW/G2)%(WW/G2); uint32_t h = hash2(iw, j, s); int px = i*G2 + (int)((h>>3)%G2), py = j*G2 + (int)((h>>14)%G2); if (px+reach < x0 || px-reach >= x0+CS || py+reach < y0 || py-reach >= y0+CS) continue; if (len({px - x0 - px0, py - y0 - py0}) < 80) continue; if (planetHigh(p, (float)px, (float)py) > 0.46f) continue; f(px, py, hash32(h+99)); } };
    auto shell = [&](uint32_t h){ return p == PL_MARS && fabsf(lat) > 74 ? (uint8_t)M_DRYICE : I.rock; }; auto treasure = [&](uint32_t h){ uint32_t q = h%20; return I.ore[q < 9 ? 0 : (q < 15 ? 1 : (q < 19 ? 2 : 3))]; };
    spots(gas ? 120 : 90, 12, S+51, [&](int px, int py, uint32_t h){ int f = planetFloor(p, (float)px, (float)py); if (h%10 > 4 || f == FL_LAVA || f == FL_ACID || (p == PL_SUN && f != FL_SUNSPOT)) return; putStone(L, px, py, x0, y0, 4.5f + (h>>9)%50*0.1f, h, shell(h), treasure(h>>4)); }); // stones with a treasure inside
    if (p == PL_SATURN && fabsf(lat) < 6) spots(30, 13, S+52, [&](int px, int py, uint32_t h){ float l = fabsf(90 - py/(float)DEG); if (l > 4.9f || fabsf(l - 3.1f) < 0.4f || h%8 == 0) return; putBlob(L, px, py, x0, y0, 2.5f + (h>>5)%75*0.1f, h, h%5 ? M_RINGICE : M_ICE, (h>>13)%6 == 0 ? M_HELIUM : 0); }); // the rings are made of a lot of ice
    if (p == PL_VENUS) spots(144, 24, S+53, [&](int px, int py, uint32_t h){ if (h%3) return; int f = planetFloor(p, (float)px, (float)py); if (f == FL_ACID) putBlob(L, px, py, x0, y0, 5.f + (h>>5)%5, h, M_ACID, 0); else if (f != FL_LAVA) putBlob(L, px, py, x0, y0, 7.f + (h>>5)%9, h, M_VENUSROCK, h&64 ? M_SULFUR : M_ACID); });
    if (p == PL_MARS) spots(144, 24, S+53, [&](int px, int py, uint32_t h){ if (h%5 < 2) return; bool pole = planetFloor(p, (float)px, (float)py) == FL_DRYICE; putBlob(L, px, py, x0, y0, 5.f + (h>>5)%12, h, pole ? M_DRYICE : M_MARSROCK, pole ? M_ICE : M_RUST); });
    if (gas) spots(180, 30, S+53, [&](int px, int py, uint32_t h){ if (h%5 < 2 || (p == PL_SATURN && fabsf(lat) < 6)) return; putBlob(L, px, py, x0, y0, 9.f + (h>>5)%14, h, I.rock, (h>>10)%2 ? I.ore[0] : M_SNOW); }); // frozen clouds
    if (p == PL_SUN) spots(144, 26, S+53, [&](int px, int py, uint32_t h){ if (h%3 == 0) return; float R = 10.f + (h>>5)%13, a0 = (h>>9)%63*0.1f; for (int y = std::max(py-25, y0); y <= std::min(py+25, y0+CS-1); y++) for (int x = std::max(px-25, x0); x <= std::min(px+25, x0+CS-1); x++){ float dx = (float)(x-px), dy = (float)(y-py), d = sqrtf(dx*dx + dy*dy), a = remainderf(atan2f(dy, dx) - a0, 6.2832f); int i = (y-y0)*CS + x-x0; if (fabsf(a) < 2.3f && fabsf(d - R) < 2.8f - fabsf(a)*0.7f && !L.mat[i]) L.mat[i] = M_PLASMA; } }); // loops of fire
    spots(512, 14, S+54, [&](int px, int py, uint32_t h){ if (h%4) return; for (int y = std::max(py-3, y0); y <= std::min(py+3, y0+CS-1); y++) for (int x = std::max(px-4, x0); x <= std::min(px+4, x0+CS-1); x++){ int i = (y-y0)*CS + x-x0; if (!L.mat[i]) L.mat[i] = M_CHEST; } }); // somebody was here before you
    // chests in the caves
    for (int j = y0/128 - 1; j <= y0/128 + 1; j++) for (int i = x0/128 - 1; i <= x0/128 + 1; i++){ uint32_t h = hash2(i, j, S+55); int px = i*128 + (int)((h>>3)%128), py = j*128 + (int)((h>>14)%128); if (px-6 < x0 || py-5 < y0 || px+6 >= x0+CS || py+5 >= y0+CS || h%10 > 5) continue; bool free = true; for (int v = -4; v <= 4 && free; v++) for (int u = -5; u <= 5; u++){ int q = (py-y0+v)*CS + px-x0+u; if (L.mat[q] || L.fl[q] < FL_CAVE || L.fl[q] > FL_CAVEHOT){ free = false; break; } } if (free) for (int v = -2; v <= 2; v++) for (int u = -3; u <= 3; u++) L.mat[(py-y0+v)*CS + px-x0+u] = M_CHEST; }
    // the little robot on mars
    if (p == PL_MARS){ Vector2 r = lonlat(137.4f, -4.6f); int rx = (int)wrapD(r.x - x0), ry = (int)r.y - y0; static const char* BOT[11] = { "....gg.......","....gi.......",".....i.......","ii.iiiiii..ii","iiiigggggiiii","...iggggi....","ii.igggggi.ii","iiiigggggiiii","...iiiiiii...","ii..i...i..ii","ii.........ii" }; for (int v = 0; v < 11; v++) for (int u = 0; u < 13; u++){ int x = rx + u - 6, y = ry + v - 5; if (x < 0 || y < 0 || x >= CS || y >= CS) continue; char c = BOT[v][u]; if (c != '.') L.mat[y*CS+x] = c == 'g' ? M_GOLD : M_IRON; } }
    // the place where the rocket lands, with a campfire
    if (fabsf(px0 - CS/2) < 110 && fabsf(py0 - CS/2) < 110) for (int y = 0; y < CS; y++) for (int x = 0; x < CS; x++){ float dx = x + 0.5f - px0, dy = y + 0.5f - py0, r = sqrtf(dx*dx + dy*dy); int i = y*CS+x; if (r < 27) L.fl[i] = r > 22 && r < 24 ? FL_LINE : (r < 7 ? FL_ASH : FL_TILE); if (r < 60) L.mat[i] = 0; int u = (int)floorf(dx) - 40, v = (int)floorf(dy); if (u >= 0 && v >= 0 && u < 8 && v < 8) L.mat[i] = tileCell(BL_FIRE, u, v); }
}
void makeLand(int cx, int cy, Land& L){
    if (planet){ makePlanet(planet, cx, cy, L); return; }
    const uint32_t S0 = landSeed; const int x0 = cx*CS, y0 = cy*CS; const int N = CS/8 + 1;
    float coast[N*N], high[N*N], tunA[N*N], tunB[N*N], room[N*N], wood[N*N]; uint8_t bio[N*N], lvl[N*N];
    for (int j = 0; j < N; j++) for (int i = 0; i < N; i++){ int k = j*N+i; float x = (float)(x0+i*8), y = (float)(y0+j*8);
        coast[k] = earthRead(E.coast, x, y); if (coast[k] > -400) coast[k] += coastNoise(x, y, S0);
        float h = earthRead(E.high, x, y); high[k] = h < 0.03f ? 0 : (h + (wn(x,y,96,S0+3)-0.5f)*0.46f + (wn(x,y,32,S0+4)-0.5f)*0.18f)*clamp01(coast[k]/30);
        if (high[k] > 0.4f){ tunA[k] = fabsf(wn(x,y,80,S0+5)*0.8f + wn(x,y,32,S0+6)*0.2f - 0.5f); tunB[k] = fabsf(wn(x,y,120,S0+7)*0.85f + wn(x,y,40,S0+8)*0.15f - 0.5f); room[k] = wn(x,y,96,S0+9)*0.8f + wn(x,y,30,S0+10)*0.2f; } else tunA[k] = tunB[k] = 1, room[k] = 0;
        wood[k] = wn(x,y,160,S0+11)*0.65f + wn(x,y,48,S0+12)*0.35f;
        float wx = x + (wn(x,y,128,S0+13)-0.5f)*110 + (wn(x,y,32,S0+14)-0.5f)*26, wy = y + (wn(x,y,128,S0+15)-0.5f)*110 + (wn(x,y,32,S0+16)-0.5f)*26; int e = earthDot(wx, wy); bio[k] = E.biome[e]; lvl[k] = E.lvl[earthDot(x,y)]; }
    // places that are close enough to touch this piece
    struct Near { int id, x, y; }; Near city[4], mark[4], volc[2]; int nc = 0, nm = 0, nv = 0; float mx = x0 + CS/2.f, my = y0 + CS/2.f;
    auto close = [&](const Spot2& s, float r, Near* out, int& n, int most, int id){ Vector2 p = lonlat(s.lon, s.lat); float dx = wrapD(p.x-mx), dy = p.y-my; if (n < most && fabsf(dx) < r+CS/2 && fabsf(dy) < r+CS/2) out[n++] = {id, (int)roundf(dx + CS/2.f), (int)roundf(dy + CS/2.f)}; }; // position inside this piece
    for (int k = 0; k < (int)(sizeof CITIES/sizeof *CITIES); k++) close(CITIES[k], cityR(CITIES[k].kind)*1.1f + 14, city, nc, 4, k);
    for (int k = 0; k < (int)(sizeof MARKS/sizeof *MARKS); k++) close(MARKS[k], MARKS[k].kind >= LM_LAIR ? 640.f : 100.f, mark, nm, 4, k);
    for (int k = 0; k < (int)(sizeof VOLCANOS/sizeof *VOLCANOS); k++) close(VOLCANOS[k], 90.f + 34*VOLCANOS[k].kind, volc, nv, 2, k);
    float wallD = 1e9f; for (size_t k = 0; k+1 < E.wall.size(); k++) wallD = std::min(wallD, segDist({mx,my}, E.wall[k], E.wall[k+1])); bool wall = wallD < 60;
    Vector2 home = { wrapD(HOME.x - x0), HOME.y - y0 }; // the start, seen from the corner of this piece
    uint8_t roof[LN*LN] = {}, hereGem[6]; int nGem = gemsAt(mx, my, hereGem, 6); if (nGem && hereGem[nGem-1] == M_PEARL) nGem--;
    for (int y = 0; y < CS; y++) for (int x = 0; x < CS; x++){
        const int i = y*CS+x, gx = x0+x, gy = y0+y; int a = x>>3, b = y>>3, k = b*N+a; float fx = (x&7)*0.125f, fy = (y&7)*0.125f;
        auto mixN = [&](const float* f){ return (f[k]*(1-fx) + f[k+1]*fx)*(1-fy) + (f[k+N]*(1-fx) + f[k+N+1]*fx)*fy; };
        uint32_t h = hash2(gx, gy, S0); float c = mixN(coast) + (wn((float)gx,(float)gy,6,S0+20)-0.5f)*7, hg = mixN(high); int pick = k + ((h&255) < fx*256 ? 1 : 0) + (((h>>8)&255) < fy*256 ? N : 0); uint8_t bi = bio[pick], lv = lvl[k], m = M_EMPTY, f = FL_GRASS; // borders between climates are dithered
        float volcano = 0, top = -1; uint8_t stone = 1; int vk = -1; for (int q = 0; q < nv; q++){ const Spot2& s = VOLCANOS[volc[q].id]; float R = 62.f + 26*s.kind, dx = (float)(x-volc[q].x), dy = (float)(y-volc[q].y), r = sqrtf(dx*dx+dy*dy) + (wn((float)gx,(float)gy,16,S0+21)-0.5f)*16; if (r < R){ volcano = 1 - r/R; vk = q; } }
        bool lair = false; int lk = -1, lm = 0; float lr = 0; bool path = false, column = false; for (int q = 0; q < nm; q++){ int t = MARKS[mark[q].id].kind - LM_LAIR; if (t < 0) continue; float dx = (float)(x-mark[q].x), dy = (float)(y-mark[q].y); lr = sqrtf(dx*dx+dy*dy); lk = t; lm = q; float ring = lr + (wn((float)gx,(float)gy,16,S0+22)-0.5f)*12; if (ring < 84) lair = true;
            float an = atan2f(dy, dx) + (wn((float)gx,(float)gy,48,S0+23)-0.5f)*0.7f*std::min(1.f, lr/160); for (int p = 0; p < 3; p++) if (lr < (t == 2 ? 170 : 620) && fabsf(remainderf(an - (1.57f + t*0.4f + p*2.0944f), 6.2832f))*lr < 8.5f) path = true; // three ways in
            float pa = remainderf(atan2f(dy, dx), 1.0472f); if (lr > 52 && lr < 62 && fabsf(pa)*lr < 5) column = true; }
        if (c < 0 && !(vk >= 0) && !(lk == 6 && lr < 100)){ // sea. the kraken has its own rock in it
            bool froze = (y0+y < 13.f*DEG || y0+y > 158.f*DEG) && wn((float)gx,(float)gy,40,S0+24) > 0.46f;
            f = froze ? FL_ICE : (c > -13 ? FL_SHALLOW : (c > -52 ? FL_SEA : FL_DEEP)); if (bi == BI_REEF && c < -8 && wn((float)gx,(float)gy,80,S0+60)*0.7f + wn((float)gx,(float)gy,20,S0+61)*0.3f > 0.50f) f = FL_REEF;
        } else if (hg > 0.5f || vk >= 0 || (lair && lk >= 0) || (path && hg > 0.44f)){ // mountain, with caves inside
            bool cold = bi == BI_ICE || bi == BI_TUNDRA || (bi == BI_TAIGA && lv >= 3), hot = vk >= 0; f = hot ? FL_CAVEHOT : (cold ? FL_CAVEICE : FL_CAVE); if ((lk == 1 || lk == 3 || lk == 6) && lr < 170 + 90*wn((float)gx,(float)gy,30,S0+36)) f = FL_CAVEICE;
            float deep = hot ? volcano*0.6f : hg - 0.5f, tA = mixN(tunA), tB = mixN(tunB), rm = mixN(room); float wob = (wn((float)gx,(float)gy,24,S0+25)-0.5f)*0.12f;
            bool open = tA < 0.050f || tB < 0.034f || (rm > 0.72f && deep > 0.10f);
            if (hot){ float core = 0.62f; open = false; if (volcano > core) { open = true; if (volcano > core + 0.12f && lk < 0) f = FL_LAVA; } else { int vx = x-volc[vk].x, vy = y-volc[vk].y; float an = atan2f((float)vy,(float)vx), r = sqrtf((float)(vx*vx+vy*vy)); for (int p = 0; p < 3; p++) if (fabsf(remainderf(an - p*2.0944f - volc[vk].id, 6.2832f))*r < 7.5f) open = true; } lv = 4; }
            if (lair){ open = !column; if (lk == 2 && lr < 50 && lr > 30 && fabsf(remainderf(atan2f((float)(y-mark[lm].y),(float)(x-mark[lm].x)), 1.5708f)) > 0.34f) f = FL_LAVA; if ((lk == 0 || lk == 6) && wn((float)gx,(float)gy,20,S0+26) > (lk ? 0.52f : 0.72f) && lr > 24) f = FL_POOL; if (lk == 5) f = wn((float)gx,(float)gy,20,S0+26) > 0.45f ? FL_CAVEHOT : FL_CAVE; if (lk == 7){ f = FL_CAVEHOT; if (wn((float)gx,(float)gy,20,S0+26) > 0.74f && lr > 30) f = FL_LAVA; } }
            else if (path) open = true;
            if (!open){
                float d2 = deep + wob; if (hot) m = d2 > 0.2f ? M_OBSIDIAN : M_BASALT;
                else if (lv <= 1) m = d2 > 0.40f ? M_STONE : M_ROCK; else if (lv == 2) m = d2 > 0.44f ? M_GRANITE : (d2 > 0.13f ? M_STONE : M_ROCK); else if (lv == 3) m = d2 > 0.30f ? M_GRANITE : (d2 > 0.05f ? M_STONE : M_ROCK); else m = d2 > 0.20f ? M_GRANITE : (d2 > 0.03f ? M_STONE : M_ROCK);
                if (cold && d2 < 0.07f) m = h%5 ? M_SNOW : M_ICE; if (lk == 3 && lr < 100) m = M_BLACKICE; else if (lk >= 0 && lr < 96 && !column) m = lk == 0 || lk == 4 ? M_STONE : (lk == 2 || lk == 7 ? M_OBSIDIAN : lk == 5 ? M_REDROCK : M_GRANITE); if (column) m = lk == 0 ? M_MARBLE : (lk == 2 || lk == 7 ? M_OBSIDIAN : (lk == 3 ? M_BLACKICE : lk == 4 ? M_BONE : lk == 5 ? M_MARBLE : lk == 6 ? M_CORAL2 : M_ICE));
                float ore = wn((float)gx,(float)gy,10,S0+27); if (ore > 0.81f && deep > 0.02f && !(lk >= 0 && lr < 100)) m = hot ? (wn((float)gx,(float)gy,40,S0+28) > 0.5f ? M_OBSIDIAN : (wn((float)gx,(float)gy,24,S0+64) > 0.5f ? M_SULFUR : M_GOLD)) : (nGem && wn((float)gx,(float)gy,40,S0+65) > 0.52f ? hereGem[(int)(wn((float)gx,(float)gy,80,S0+66)*nGem*0.999f)] : oreFor(lv, deep, wn((float)gx,(float)gy,40,S0+28)));
                else if (lv == 5 && wn((float)gx,(float)gy,12,S0+29) > 0.8f) m = M_BLACKICE;
                else if (h%2600 == 0) m = M_SHINY;
            }
            if (lk >= 0 && lr < 6) m = M_ALTAR;
        } else { // open land
            switch (bi){
                case BI_FOREST: case BI_TAIGA: f = FL_FOREST; break; case BI_JUNGLE: f = FL_JUNGLE; break; case BI_SAVANNA: f = FL_SAVANNA; break; case BI_STEPPE: f = FL_STEPPE; break;
                case BI_SAKURA: f = wn((float)gx,(float)gy,36,S0+62) > 0.40f ? FL_PETAL : FL_GRASS; break; case BI_MAPLE: f = wn((float)gx,(float)gy,36,S0+62) > 0.30f ? FL_AUTUMN : FL_FOREST; break; case BI_BIRCH: f = FL_BIRCHG; break; case BI_BAMBOO: f = FL_BAMBOOG; break; case BI_REDWOOD: f = FL_REDWOODG; break; case BI_ROSEWOOD: f = FL_FOREST; break; case BI_EBONY: f = FL_JUNGLE; break; case BI_FERN: f = FL_FERNG; break; case BI_BAOBAB: f = FL_SAVANNA; break; case BI_SALT: f = FL_SALT; break; case BI_BADLANDS: f = FL_BADLAND; break;
                case BI_MANGROVE: { float q = wn((float)gx,(float)gy,48,S0+62)*0.7f + wn((float)gx,(float)gy,16,S0+63)*0.3f; f = q > 0.60f ? FL_SHALLOW : (q > 0.50f ? FL_MUD : FL_SWAMP); } break; case BI_HEATH: f = wn((float)gx,(float)gy,40,S0+62) > 0.42f ? FL_HEATH : FL_GRASS; break; case BI_BLACKSAND: f = wn((float)gx,(float)gy,60,S0+62) > 0.60f ? FL_TUNDRA : FL_BLACKSAND; break;
                case BI_LAVENDER: f = (hash2(gx/90, gy/60, S0+62)%3 && gx%90 > 5 && gy%60 > 5) ? FL_LAVENDER : FL_GRASS; break; case BI_TULIP: { int bx = gx/96, by = gy/12, q = hash2(bx, gy/72, S0+62)%4; f = gx%96 < 7 || gy%72 < 6 || !q ? FL_GRASS : FL_TULIPR + (by + q)%3; } break; case BI_DESERT: f = FL_DUNE; break; case BI_OUTBACK: f = FL_REDSAND; break;
                case BI_TUNDRA: f = wn((float)gx,(float)gy,30,S0+30) > 0.45f ? FL_SNOW : FL_TUNDRA; break; case BI_ICE: f = wn((float)gx,(float)gy,60,S0+31) > 0.7f ? FL_ICE : FL_SNOW; break; default: f = FL_GRASS; }
            if (bi == BI_TAIGA && gy < 32*DEG && wn((float)gx,(float)gy,40,S0+32) > 0.5f) f = FL_SNOW;
            if (c < 7 + 9*wn((float)gx,(float)gy,24,S0+33) && bi != BI_ICE) f = bi == BI_TUNDRA || bi == BI_TAIGA ? FL_GRAVEL : (bi == BI_BLACKSAND ? FL_BLACKSAND : (bi == BI_MANGROVE ? FL_MUD : FL_BEACH));
            if (hg > 0.40f && (h>>16)%100 < (hg-0.40f)*1000) f = FL_GRAVEL;
            if ((f == FL_GRASS || f == FL_FOREST) && h%170 == 0 && wn((float)gx,(float)gy,36,S0+34) > 0.52f) f = FL_FLOWER1 + (hash2(gx/40, gy/40, S0+35)%3);
        }
        if (wall && c > 2){ float d = 1e9f; for (size_t q = 0; q+1 < E.wall.size(); q++) d = std::min(d, segDist({(float)gx,(float)gy + 9*sinf(gx*0.035f)}, E.wall[q], E.wall[q+1])); if (d < 5){ f = FL_TILE; m = d > 3 && ((gx+gy)/3)%3 ? M_BRICK : (d > 3 ? M_EMPTY : M_CONCRETE); if ((gx/80)%2 == 0 && gx%80 < 13) m = M_EMPTY; } }
        if (c > -40) for (int q = 0; q < nc; q++) cityCell(CITIES[city[q].id], city[q].id, x-city[q].x, y-city[q].y, m, f, c <= 3);
        for (int q = 0; q < nm; q++) if (MARKS[mark[q].id].kind < LM_LAIR){ uint8_t m2 = m, f2 = f; if (markCell(MARKS[mark[q].id].kind, x-mark[q].x, y-mark[q].y, m2, f2)){ m = m2; f = f2; if (caveFloor(f)) top = markRoof(MARKS[mark[q].id].kind, x-mark[q].x, y-mark[q].y, stone); } }
        if (caveFloor(f) && m == M_EMPTY && f != FL_LAVA && !(lk >= 0 && lr < 100) && vk < 0 && wn((float)gx,(float)gy,60,S0+37) > 0.74f) f = FL_POOL; // lakes in the caves
        L.mat[i] = m; L.fl[i] = f; if (caveFloor(f)){ int q = (y>>2)*LN + (x>>2); roof[q]++; L.roof[q] = stone; }
        if (!(x&3) && !(y&3)){ int q = (y>>2)*LN + (x>>2); L.hi[q] = (uint8_t)(255*clamp01(top >= 0 ? top : (vk >= 0 ? 0.5f + volcano*0.5f : hg))); L.cold[q] = (uint8_t)(255*clamp01((bi == BI_ICE || bi == BI_TUNDRA ? 0.8f : (bi == BI_TAIGA ? 0.35f : 0)) + (vk >= 0 ? -1 : (hg-0.66f)*2.6f))); }
    }
    for (int q = 0; q < LN*LN; q++) if (roof[q] < 8) L.roof[q] = 0;
    // things that stand on the land: everything comes from a grid of random spots, so neighbours always fit together
    auto spots = [&](int G, int reach, uint32_t s, auto f){ for (int j = (int)floorf((y0-reach)/(float)G); j <= (y0+CS+reach)/G; j++) for (int i = (int)floorf((x0-reach)/(float)G); i <= (x0+CS+reach)/G; i++){ int iw = ((i%(WW/G))+WW/G)%(WW/G); uint32_t h = hash2(iw, j, s); int px = i*G + (int)((h>>3)%G), py = j*G + (int)((h>>14)%G); if (px+reach >= x0 && px-reach < x0+CS && py+reach >= y0 && py-reach < y0+CS) f(px, py, hash32(h+99)); } };
    struct Place { float c, hg; uint8_t bi; bool busy; };
    auto look = [&](int px, int py){ Place p; float x = (float)px, y = (float)py; p.c = earthRead(E.coast,x,y) + coastNoise(x, y, S0); float h = earthRead(E.high,x,y); p.hg = h < 0.03f ? 0 : h + (wn(x,y,96,S0+3)-0.5f)*0.46f + (wn(x,y,32,S0+4)-0.5f)*0.18f; p.bi = E.biome[earthDot(x + (wn(x,y,128,S0+13)-0.5f)*110, y + (wn(x,y,128,S0+15)-0.5f)*110)]; p.busy = false;
        for (int q = 0; q < nc; q++) if (std::max(abs(px-x0-city[q].x), abs(py-y0-city[q].y)) < cityR(CITIES[city[q].id].kind)*1.08f + 8) p.busy = true; for (int q = 0; q < nm; q++) if (len({(float)(px-x0-mark[q].x), (float)(py-y0-mark[q].y)}) < (MARKS[mark[q].id].kind >= LM_LAIR ? 90 : MARKS[mark[q].id].kind == LM_NASA ? 136 : 80)) p.busy = true; for (int q = 0; q < nv; q++) if (len({(float)(px-x0-volc[q].x), (float)(py-y0-volc[q].y)}) < 72 + 26*VOLCANOS[volc[q].id].kind) p.busy = true;
        if (len(Vector2{(float)(px-x0), (float)(py-y0)} - home) < 34 || wall) p.busy = true; return p; };
    spots(512, 24, S0+50, [&](int px, int py, uint32_t h){ Place p = look(px, py); if (p.busy || p.hg > 0.36f) return; if (p.c > 40 && h%3 == 0 && p.bi != BI_ICE) putHouse(L, px, py, x0, y0, h>>5); else if (p.c < -90 && h%3 == 0) putBoat(L, px, py, x0, y0, h); });
    if (fabsf(home.x + 66 - CS/2) < 60 && fabsf(home.y - 30 - CS/2) < 60) putHouse(L, x0 + (int)home.x + 66, y0 + (int)home.y - 30, x0, y0, 0xfffffffe); // the first cabin is always close to the start
    spots(130, 12, S0+67, [&](int px, int py, uint32_t h){ uint8_t g[6]; int n = gemsAt((float)px, (float)py, g, 6); if (!n) return; uint8_t m = g[(h>>4)%n]; if (m != M_PEARL && h%5 > 2) return; Place p = look(px, py); if (p.busy) return; // precious stones: a rock with a treasure inside
        if (m == M_PEARL){ if (p.c > -14 || p.c < -120) return; putStone(L, px, py, x0, y0, 3.4f, h, M_PEARL, M_PEARL); return; } if (p.c < 14 || p.hg > 0.46f) return; putStone(L, px, py, x0, y0, 5.5f + (h>>9)%30*0.1f, h, p.bi == BI_ICE || p.bi == BI_TUNDRA ? M_ICE : (p.bi == BI_OUTBACK || p.bi == BI_BADLANDS ? M_REDROCK : (p.bi == BI_BLACKSAND ? M_BASALT : M_ROCK)), m); });
    spots(150, 26, S0+68, [&](int px, int py, uint32_t h){ Place p = look(px, py); if (p.bi != BI_BADLANDS || p.busy || p.c < 30 || p.hg > 0.40f || h%5 == 0) return; putBlob(L, px, py, x0, y0, 9.f + (h>>5)%12, h, M_REDROCK, (h>>12)%4 == 0 ? M_COPPER : M_BRICK); }); // the red towers of the badlands
    spots(26, 8, S0+69, [&](int px, int py, uint32_t h){ Place p = look(px, py); if (p.bi != BI_REEF || p.busy || p.c > -16 || h%5 > 2 || wn((float)px,(float)py,80,S0+60)*0.7f + wn((float)px,(float)py,20,S0+61)*0.3f < 0.50f) return; putBlob(L, px, py, x0, y0, 2.2f + (h>>5)%30*0.1f, h, h&256 ? M_CORAL : M_CORAL2, h&512 ? M_CORAL : 0); });
    spots(240, 34, S0+70, [&](int px, int py, uint32_t h){ Place p = look(px, py); if (p.busy || p.c < 36 || p.hg > 0.36f || (h%5 > 2 && p.bi != BI_SAKURA)) return; putSight(L, px, py, x0, y0, p.bi, h>>4); }); // gates, ponds, windmills ...
    spots(90, 12, S0+51, [&](int px, int py, uint32_t h){ Place p = look(px, py); if (p.busy || p.c < 14 || p.hg > 0.46f || h%10 > 3) return; bool ice = p.bi == BI_ICE || p.bi == BI_TUNDRA; putBlob(L, px, py, x0, y0, 4.f + (h>>5)%50*0.1f, h, ice ? M_ICE : (p.bi == BI_OUTBACK || p.bi == BI_BADLANDS ? M_REDROCK : (p.bi == BI_BLACKSAND ? M_BASALT : M_ROCK)), ice ? M_SNOW : ((h>>12)%3 == 0 ? M_COPPER : M_COAL)); });
    spots(144, 26, S0+52, [&](int px, int py, uint32_t h){ if (py > 24*DEG && py < 152*DEG) return; Place p = look(px, py); if (!p.busy && p.c < -24 && h%3 == 0) putBlob(L, px, py, x0, y0, 9.f + (h>>5)%11, h, M_ICE, M_SNOW); }); // icebergs
    static const float DENSE[BI_COUNT] = {0, 0.10f, 0.62f, 0.90f, 0.08f, 0.05f, 0.035f, 0.015f, 0.66f, 0.05f, 0, 0.18f, 0.62f, 0.56f, 0.95f, 0.50f, 0.66f, 0.52f, 0.52f, 0.46f, 0, 0.05f, 0.03f, 0.03f, 0.10f, 0.035f, 0.55f, 0.01f, 0};
    static const uint8_t BUSH[BI_COUNT] = {0,0,0,0,0,0,0,0,0,0,0,0,0, 0,0,0,0,0,0,0,0, M_LAVENDER, M_TULIPS, 0, 0, M_HEATHER, M_FERN, 0, 0}; // small flowers and ferns
    spots(12, 4, S0+72, [&](int px, int py, uint32_t h){ if (h%3) return; uint8_t m = BUSH[E.biome[earthDot((float)px, (float)py)]]; if (!m) return; Place p = look(px, py); m = BUSH[p.bi]; if (!m || p.busy || p.c < 10 || p.hg > 0.45f || (m == M_TULIPS && h%9)) return; putBlob(L, px, py, x0, y0, 1.6f + (h>>8)%12*0.1f, h, m, 0); });
    spots(20, 17, S0+53, [&](int px, int py, uint32_t h){ Place p = look(px, py); if (p.busy || p.hg > 0.45f || p.c < 9) return; float w = wn((float)px,(float)py,160,S0+11)*0.65f + wn((float)px,(float)py,48,S0+12)*0.35f, d = DENSE[p.bi]*std::clamp((w-0.30f)*4.2f, 0.12f, 1.25f); bool palm = p.c < 26 && fabsf(90-py/(float)DEG) < 31 && p.bi != BI_ICE && p.bi != BI_MANGROVE; if (palm) d = 0.40f; if ((h>>7)%1000 < d*1000) putTree(L, px, py, x0, y0, palm ? 100 : p.bi, h); });
    // glowing mushrooms and chests in the caves
    spots(24, 3, S0+54, [&](int px, int py, uint32_t h){ if (px-2 < x0 || py-2 < y0 || px+2 >= x0+CS || py+2 >= y0+CS || h%3) return; int i = (py-y0)*CS + px-x0; if (L.mat[i] || (L.fl[i] != FL_CAVE && L.fl[i] != FL_CAVEICE)) return; bool nearWall = L.mat[i-2*CS] || L.mat[i+2*CS] || L.mat[i-2] || L.mat[i+2]; if (!nearWall) return; L.mat[i] = L.mat[i+1] = L.mat[i-1] = L.mat[i-CS] = M_SHROOM; });
    spots(128, 5, S0+55, [&](int px, int py, uint32_t h){ if (px-6 < x0 || py-5 < y0 || px+6 >= x0+CS || py+5 >= y0+CS || h%10 > 5) return; for (int v = -4; v <= 4; v++) for (int u = -5; u <= 5; u++){ int i = (py-y0+v)*CS + px-x0+u; if (L.mat[i] || L.fl[i] < FL_CAVE || L.fl[i] > FL_CAVEHOT) return; } for (int v = -2; v <= 2; v++) for (int u = -3; u <= 3; u++) L.mat[(py-y0+v)*CS + px-x0+u] = M_CHEST; });
    // the first campfire
    for (int v = -4; v < 4; v++) for (int u = -4; u < 4; u++){ int x = (int)home.x + 22 + u, y = (int)home.y + 14 + v; if (x >= 0 && y >= 0 && x < CS && y < CS){ uint8_t m = tileCell(BL_FIRE, u+4, v+4); L.mat[y*CS+x] = m; } }
}


// ---------------- the survival game: everything that gets saved ----------------
enum Gear { GE_TANK, GE_COOL, GE_BOOTS, GE_LAMP, GE_MAGNET, GE_ARMOR, GE_HEART, GE_BOAT, GE_WAND, GE_COUNT };
enum Stat { ST_WOOD, ST_BURNED, ST_CRATES, ST_CHESTS, ST_MOBS, ST_FEVER, ST_DEATHS, ST_BUILT, ST_FLOWN, ST_BOMBS, ST_COUNT }; // counters for the goals
struct Camp { int x, y; }; // the middle of a campfire, in pixels of the earth
struct Survival {
    uint32_t seed = 1; int ox = 0, oy = 0;   // the window: which pixel of the earth is in its top left corner
    double time = 0;                         // seconds played in this world
    float hp = 100; int gear[GE_COUNT] = {}; long long res[R_COUNT] = {}; int bombs = 0, chili = 1;
    std::vector<Camp> camps; int home = 0;   // campfires, and the one where you come back
    std::vector<uint8_t> seen, city, mark;   // dots of the earth map you have seen, cities and famous places you found
    uint32_t bosses = 0; uint64_t goals = 0; double stat[ST_COUNT] = {}; float lonTrip = 0; uint32_t biomes = 0; // climates you have been to, one bit each
    uint32_t parts = 0, landed = 0; bool nasa = false; int seenN = 0; // the finished parts of the rocket and the planets you landed on, one bit each. nasa = you were inside. seenN = how many dots of this map you have seen
} SV;
const float DAY = 720; // seconds a day takes
static inline Vector2 earthPos(Vector2 p){ return { wrapX(SV.ox + p.x), SV.oy + p.y }; }
static inline Vector2 windowPos(Vector2 e){ return { wrapD(e.x - SV.ox - W/2) + W/2, e.y - SV.oy }; }
float hourAt(float ex){ float h = (float)fmod(SV.time*24/DAY + 8.4 + (ex - HOME.x)*24/WW, 24); return h < 0 ? h+24 : h; } // the sun moves around the earth, so every place has its own time
float sunAt(float ex){ if (planet == PL_SUN) return 1; float h = hourAt(ex); return clamp01((h-5)/2.2f)*clamp01((20.5f-h)/2.2f); } // 0 night, 1 day

// ---------------- the window on the earth ----------------
// only 1024 x 1024 pixels of the earth are alive. they slide along with the player. the earth is cut into pieces of 64 x 64
std::unordered_map<int, std::unique_ptr<Land>> lands; Grid ground; // ground = the floor of the window (only mat, pix and tex are used)
const int PN = W/CS; uint8_t pieceDirty[PN*PN]; std::vector<int> glows; // glows = pixels that give light
struct Glow { Vector2 p; int s; }; std::vector<Glow> glowSpots; // lights that move: flames, monsters, bombs. s = how strong
const int LC = 4, LW = W/LC; // light is worked out on a coarse grid: one dot = 4 x 4 pixels
std::vector<uint8_t> hiWin(LW*LW), coldWin(LW*LW), roofWin(LW*LW), fullWin(LW*LW); std::vector<int16_t> skyL(LW*LW), lampL(LW*LW), glowL(LW*LW); bool highChanged = true;
struct GrassFire { int i; uint8_t t, power; }; std::vector<GrassFire> grassFire; // burning ground
struct Pack { std::vector<uint8_t> data; bool built = false, old = false; double when = 0; }; std::unordered_map<int, Pack> packs; std::vector<int> packAge; // changed pieces that are far away, stored small: only the pixels that are different from a fresh piece
double clockNow(){ return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
static inline int landKey(int cx, int cy){ return cy*CW + ((cx%CW)+CW)%CW; }
static inline bool emits(int m){ return m == M_STARCORE || m == M_LAMP || m == M_CAMP || m == M_FORGE || m == M_SHROOM || m == M_CRYSTAL || m == M_ALTAR; }
struct Globe { std::unordered_map<int, Pack> packs; std::vector<int> packAge; std::unordered_map<int, uint8_t> tiles; std::vector<Camp> camps; int home = 0; std::vector<uint8_t> seen; } globes[PL_COUNT]; // what the game remembers about the planets where you are not right now
static inline uint32_t earthHash(int i){ return hash2((SV.ox + i%W) % WW, SV.oy + i/W, 9); }
void glowNew(int i){ glows.push_back(i); }
void markPiece(int i){ pieceDirty[(i/W/CS)*PN + (i%W)/CS] = 1; }
Color floorColor(int f, int gx, int gy, uint32_t h){
    const FloorInfo& fi = FLOORS[f]; float v = ((h&255)/255.f-0.5f)*fi.vary; uint8_t k = fi.kind;
    if (k == FK_GRASS || f == FL_MERC || f == FL_MERCD || f == FL_MARS || f == FL_MARSD || f == FL_VENUS || f == FL_VENUSD || f == FL_DUNE || f == FL_REDSAND || f == FL_SNOW || f == FL_BLACKSAND || f == FL_MUD) v += (wn((float)gx,(float)gy,40,5)-0.5f)*26 + (wn((float)gx,(float)gy,10,6)-0.5f)*12; else if (caveFloor(f) || f == FL_BEACH) v += (wn((float)gx,(float)gy,20,7)-0.5f)*22;
    if (f == FL_PLANK) v += gy%4 == 0 ? -26 : ((gx + (gy/4)*13)%17 == 0 ? -22 : 0); if (f == FL_COBBLE) v += ((gx + (gy/3%2))%3 == 0 || gy%3 == 0) ? -13 : 0; if (f == FL_TILE || f == FL_CREAMT) v += gx%8 == 0 || gy%8 == 0 ? -16 : 0; if (f == FL_BADLAND) v += 34*(wn((float)gx,(float)gy,60,8)*9 - floorf(wn((float)gx,(float)gy,60,8)*9)) - 17; if (f == FL_SALT){ float a = fabsf(wn((float)gx,(float)gy,16,12)-0.5f), b = fabsf(wn((float)gx,(float)gy,16,13)-0.5f); if (std::min(a, b) < 0.022f) v -= 26; } if (f == FL_LAVENDER) v += gy%6 < 2 ? -34 : 6; if (f == FL_REEF) v += (wn((float)gx,(float)gy,16,14)-0.5f)*50;
    if (f == FL_CARPET) v += (gx+gy)%6 < 2 ? 14 : 0;
    auto c = [&](int x){ return (unsigned char)std::clamp((int)(x+v), 0, 255); }; return { c(fi.col.r), c(fi.col.g), c(fi.col.b), k };
}
void setFloor(int i, int f){ ground.mat[i] = (uint8_t)f; ground.pix[i] = floorColor(f, (SV.ox + i%W)%WW, SV.oy + i/W, earthHash(i)); touch(ground, i%W, i/W); }
bool together();
void growBack(Land& L, const Land& fresh){ // plants and grass come back when you were away for a while
    for (int i = 0; i < CS*CS; i++){ if (L.fl[i] == FL_ASH) L.fl[i] = fresh.fl[i]; if (!L.mat[i] && isPlant(fresh.mat[i]) && L.fl[i] == fresh.fl[i]) L.mat[i] = fresh.mat[i]; }
}
Pack packLand(int key, const Land& L){
    static Land fresh; makeLand(key%CW, key/CW, fresh); Pack p; p.built = L.built; p.when = L.when; bool any = false; auto two = [&](int v){ p.data.push_back((uint8_t)v); p.data.push_back((uint8_t)(v>>8)); };
    for (int k = 0; k < 2; k++){ const uint8_t *a = k ? L.fl : L.mat, *b = k ? fresh.fl : fresh.mat;
        for (int i = 0; i < CS*CS;){ int skip = 0; while (i+skip < CS*CS && a[i+skip] == b[i+skip]) skip++; if (i+skip >= CS*CS) break; i += skip; int n = 1; while (i+n < CS*CS && a[i+n] == a[i] && a[i+n] != b[i+n]) n++; two(skip); two(n); p.data.push_back(a[i]); i += n; any = true; }
        two(0xffff); }
    if (!any) p.data.clear(); return p;
}
void unpackLand(const Pack& p, Land& L){ // L has to be fresh
    const auto& d = p.data; size_t at = 0; auto two = [&](){ int v = at+1 < d.size() ? d[at] | d[at+1]<<8 : 0xffff; at += 2; return v; };
    for (uint8_t* v : {L.mat, L.fl}){ int i = 0; while (at < d.size()){ int skip = two(); if (skip == 0xffff) break; int n = two(); int c = at < d.size() ? d[at] : 0; at++; i += skip; for (int k = 0; k < n && i < CS*CS; k++) v[i++] = (uint8_t)c; } }
    L.changed = true; L.built = p.built; L.when = p.when;
}
Land& landAt(int cx, int cy){
    int key = landKey(cx, cy); auto& p = lands[key]; if (!p){ p = std::make_unique<Land>(); makeLand(key%CW, cy, *p); auto k = packs.find(key); if (k != packs.end()){ unpackLand(k->second, *p); p->packed = true; } } return *p;
}
void paintLand(Land& L, int cx, int cy){
    L.painted = true; L.gem.clear(); L.glow.clear();
    for (int q = 0; q < CS*CS; q++){ int gx = ((cx*CS + q%CS)%WW + WW)%WW, gy = cy*CS + q/CS, m = L.mat[q], f = L.fl[q]; uint32_t h = hash2(gx, gy, 9); if (m >= M_COUNT) L.mat[q] = (uint8_t)(m = 0); if (f >= FL_COUNT) L.fl[q] = (uint8_t)(f = FL_GRASS);
        if (m){ int v = (int)(L.tone[q] = toneFor(m, h)) - 15; Color c = MATS[m].col; auto cl = [&](int z){ return (unsigned char)std::clamp(z+v, 0, 255); }; L.pm[q] = {cl(c.r), cl(c.g), cl(c.b), 1}; if (isGem(m, h)) L.gem.push_back((uint16_t)q); if (emits(m)) L.glow.push_back((uint16_t)q); } else { L.tone[q] = 0; L.pm[q] = {0,0,0,0}; }
        L.pf[q] = floorColor(f, gx, gy, h); if (f == FL_LAVA && !(q&3) && !((q/CS)&3)) L.glow.push_back((uint16_t)q); }
}
void packPiece(int key, Land& L){ // the small version, for the save file
    Pack p = packLand(key, L); L.packed = true; if (p.data.empty() && !p.built) packs.erase(key); else { if (!p.built) packAge.push_back(key); packs[key] = std::move(p); }
}
void packSome(int most){ for (auto& l : lands) if (l.second->changed && !l.second->packed){ packPiece(l.first, *l.second); if (--most <= 0) return; } }
void tidyLands(){ // ten times per second: pieces that are far away are forgotten, or stored small if you changed them
    int cy = SV.oy/CS, work = 0; for (auto it = lands.begin(); it != lands.end();){ int kx = it->first%CW, ky = it->first/CW, rx = (int)(wrapD((float)(kx*CS - SV.ox))/CS); bool far = rx < -6 || rx > PN+5 || ky < cy-6 || ky > cy+PN+5;
        bool todo = it->second->changed && !it->second->packed; if (!far || (todo && work >= 5)){ ++it; continue; } if (todo){ work++; packPiece(it->first, *it->second); } it = lands.erase(it); }
    static size_t at = 0; for (int k = 0; k < 40 && !packAge.empty() && !G.free && !together(); k++){ if (at >= packAge.size()) at = 0; auto it = packs.find(packAge[at]); if (it == packs.end() || it->second.old){ packAge[at] = packAge.back(); packAge.pop_back(); continue; } if (SV.time - it->second.when < 480 || lands.count(packAge[at])){ at++; continue; } // burned plants are back: maybe there is nothing left to remember
        static Land L, fresh; makeLand(it->first%CW, it->first/CW, fresh); L = fresh; unpackLand(it->second, L); growBack(L, fresh); Pack p = packLand(it->first, L); p.old = true; if (p.data.empty()) packs.erase(it); else it->second = std::move(p); break; }
}
void loadPiece(int px, int py){ // from the earth into the window
    int cx = SV.ox/CS + px, cy = SV.oy/CS + py; Land& L = landAt(cx, cy); Grid& g = G.map; static uint8_t life[256]; if (!life[M_WOOD]) for (int m = 0; m < M_COUNT; m++) life[m] = (uint8_t)MATS[m].hp;
    if (L.changed && !L.built && !G.free && !together() && SV.time - L.when > 480){ static Land fresh; makeLand(((cx%CW)+CW)%CW, cy, fresh); growBack(L, fresh); L.when = SV.time; L.painted = L.packed = false; }
    if (!L.painted) paintLand(L, cx, cy);
    for (int y = 0; y < CS; y++){ int i = (py*CS+y)*W + px*CS, q = y*CS; memcpy(&g.mat[i], &L.mat[q], CS); memcpy(&g.tone[i], &L.tone[q], CS); memset(&g.burn[i], 0, CS); memset(&g.temp[i], 0, CS); memcpy(&ground.mat[i], &L.fl[q], CS); memcpy(&g.pix[i], &L.pm[q], CS*sizeof(Color)); memcpy(&ground.pix[i], &L.pf[q], CS*sizeof(Color)); for (int x = 0; x < CS; x++) g.hp[i+x] = life[L.mat[q+x]]; }
    for (int q : L.gem) gems.push_back((py*CS + q/CS)*W + px*CS + q%CS); for (int q : L.glow) glows.push_back((py*CS + q/CS)*W + px*CS + q%CS);
    for (int y = 0; y < LN; y++) for (int x = 0; x < LN; x++){ int i = (py*LN+y)*LW + px*LN+x, q = y*LN+x; hiWin[i] = L.hi[q]; coldWin[i] = L.cold[q]; roofWin[i] = L.roof[q]; }
    pieceDirty[py*PN+px] = 0; highChanged = true;
}
void netDiff(int px, int py, const Land& L); void netTile(int key); bool netLive(); bool together(); // the friends in the lobby hear about it (friends.h)
void storePiece(int px, int py){ // changed pixels go back to the earth
    if (!pieceDirty[py*PN+px]) return; Land& L = landAt(SV.ox/CS + px, SV.oy/CS + py); netDiff(px, py, L); L.changed = true; L.painted = L.packed = false; L.when = SV.time; pieceDirty[py*PN+px] = 0;
    for (int y = 0; y < CS; y++){ int i = (py*CS+y)*W + px*CS; memcpy(&L.mat[y*CS], &G.map.mat[i], CS); memcpy(&L.fl[y*CS], &ground.mat[i], CS); }
}
void storeAll(){ for (int y = 0; y < PN; y++) for (int x = 0; x < PN; x++) storePiece(x, y); }
void sendWindow(){ // the whole window to the gpu
    for (Grid* g : {&G.map, &ground}){ if (!g->tex.id) uploadGrid(*g); else UpdateTexture(g->tex, g->pix.data()); g->x0 = g->y0 = 1<<30; g->x1 = g->y1 = -1; }
}
void openWindow(Vector2 e){ // jump to a place on the earth
    SV.ox = (((int)floorf((e.x - W/2)/CS + 0.5f)*CS)%WW + WW)%WW; SV.oy = std::clamp((int)floorf((e.y - H/2)/CS + 0.5f)*CS, 0, WH-H);
    for (Grid* g : {&G.map, &ground}){ g->w = W; g->h = H; g->mat.assign(W*H, 0); g->pix.assign(W*H, {0,0,0,0}); g->hot.clear(); g->burning.clear(); } Grid& g = G.map; for (auto* v : {&g.hp,&g.burn,&g.temp,&g.tone}) v->assign(W*H, 0);
    freeChunks(); cuts.clear(); gems.clear(); glows.clear(); grassFire.clear(); puffs.clear(); bits.clear(); specials.clear(); memset(pieceDirty, 0, sizeof pieceDirty); std::fill(skyL.begin(), skyL.end(), (int16_t)0); std::fill(glowL.begin(), glowL.end(), (int16_t)0);
    for (int y = 0; y < PN; y++) for (int x = 0; x < PN; x++) loadPiece(x, y);
    sendWindow(); G.pos = windowPos(e);
}
template<class T> void slide(std::vector<T>& v, int w, int dx, int dy){ // moves a picture inside its own memory
    int h = (int)v.size()/w, n = w - abs(dx), from = std::max(dx, 0), to = std::max(-dx, 0);
    for (int k = 0; k < h; k++){ int y = dy >= 0 ? k : h-1-k, s = y+dy; if (s >= 0 && s < h) memmove(&v[y*w+to], &v[s*w+from], n*sizeof(T)); }
}
void slideList(std::vector<int>& v, int dx, int dy){ size_t n = 0; for (int i : v){ int x = i%W - dx, y = i/W - dy; if ((unsigned)x < (unsigned)W && (unsigned)y < (unsigned)H) v[n++] = y*W+x; } v.resize(n); }
void slideThings(Vector2 d); // monsters, shots and other survival things
void fixAltars(); void markSafe();
void slideWindow(int dx, int dy){
    for (int y = 0; y < PN; y++) for (int x = 0; x < PN; x++){ int nx = x - dx/CS, ny = y - dy/CS; if (nx < 0 || ny < 0 || nx >= PN || ny >= PN) storePiece(x, y); }
    Grid& g = G.map; for (auto* v : {&g.mat,&g.hp,&g.burn,&g.temp,&g.tone,&ground.mat}) slide(*v, W, dx, dy); slide(g.pix, W, dx, dy); slide(ground.pix, W, dx, dy);
    for (auto* v : {&hiWin,&coldWin,&roofWin,&fullWin}) slide(*v, LW, dx/LC, dy/LC); for (auto* v : {&skyL,&lampL,&glowL}) slide(*v, LW, dx/LC, dy/LC);
    for (auto* v : {&g.hot,&g.burning,&cuts,&gems,&glows}) slideList(*v, dx, dy);
    { size_t n = 0; for (auto f : grassFire){ int x = f.i%W - dx, y = f.i/W - dy; if ((unsigned)x < (unsigned)W && (unsigned)y < (unsigned)H){ f.i = y*W+x; grassFire[n++] = f; } } grassFire.resize(n); }
    { std::vector<uint8_t> d(pieceDirty, pieceDirty + PN*PN); memset(pieceDirty, 0, sizeof pieceDirty); for (int y = 0; y < PN; y++) for (int x = 0; x < PN; x++){ int nx = x - dx/CS, ny = y - dy/CS; if (nx >= 0 && ny >= 0 && nx < PN && ny < PN) pieceDirty[ny*PN+nx] = d[y*PN+x]; } }
    SV.ox = ((SV.ox + dx)%WW + WW)%WW; SV.oy += dy; Vector2 o = {(float)dx, (float)dy};
    for (int y = 0; y < PN; y++) for (int x = 0; x < PN; x++){ int ox = x + dx/CS, oy = y + dy/CS; if (ox < 0 || oy < 0 || ox >= PN || oy >= PN) loadPiece(x, y); }
    // everything that has a place in the window moves too
    G.pos = G.pos - o; C.p = C.p - o; mouseW = mouseW - o; A.lastGhost = A.lastGhost - o; A.lastNozzle = A.lastNozzle - o; Clr.at = Clr.at - o;
    for (auto& t : A.trail) t.p = t.p - o; for (auto& p : puffs) p.p = p.p - o; for (auto& b : bits) b.p = b.p - o; for (auto& p : specials){ p.p = p.p - o; p.home = p.home - o; for (auto& q : p.tail) q = q - o; } for (auto& r : ripples) r.p = r.p - o; sunAtP = sunAtP - o; yoP = yoP - o; zaps.clear(); for (auto& b : G.chunks) b.pos = b.pos - o;
    slideThings(o); markSafe(); fixAltars(); sendWindow();
}
void streamWorld(float dt){ // once per frame
    auto want = [](float p, int o, int most){ float d = p - W/2; int s = d > 100 ? 128 : (d < -100 ? -128 : 0); return most < 0 ? s : std::clamp(o+s, 0, most) - o; };
    int dx = want(G.pos.x, 0, -1), dy = want(G.pos.y, SV.oy, WH-H); if (dx || dy) slideWindow(dx, dy);
    // make the next pieces early, a few per frame, so flying never stutters
    double t0 = clockNow(); int cx = SV.ox/CS, cy = SV.oy/CS; Vector2 v = G.vel;
    for (int r = 1; r <= 3; r++) for (int k = -r; k < PN+r; k++) for (int s = 0; s < 4; s++){
        int x = s == 0 ? k : (s == 1 ? k : (s == 2 ? -r : PN-1+r)), y = s == 0 ? -r : (s == 1 ? PN-1+r : k); if (cy+y < 0 || cy+y >= CH) continue;
        if ((s == 0 && v.y > 30) || (s == 1 && v.y < -30) || (s == 2 && v.x > 30) || (s == 3 && v.x < -30)) continue; // not behind the player
        auto it = lands.find(landKey(cx+x, cy+y)); if (it != lands.end() && it->second->painted) continue; Land& L = landAt(cx+x, cy+y); if (!L.painted) paintLand(L, cx+x, cy+y); if (clockNow() - t0 > 0.0009) return; }
    static float tidy = 0; tidy += dt; if (tidy > 0.1f){ tidy = 0; tidyLands(); }
}

// ---------------- light ----------------
// daylight falls on everything outside and leaks a bit into the caves. lamps, lava and glowing things light up what is around them
static void flood(std::vector<int16_t>& v, int x0, int y0, int x1, int y1, int open, int solid){
    static int16_t cost[17]; for (int k = 0; k < 17; k++) cost[k] = (int16_t)(k < 7 ? open : solid);
    for (int pass = 0; pass < 2; pass++){
        for (int y = y0+1; y < y1; y++) for (int x = x0+1; x < x1-1; x++){ int i = y*LW+x, c = cost[fullWin[i]], b = std::max(std::max(v[i-1], v[i-LW]) - c, std::max(v[i-LW-1], v[i-LW+1]) - c*181/128); if (b > v[i]) v[i] = (int16_t)b; }
        for (int y = y1-2; y >= y0; y--) for (int x = x1-2; x > x0; x--){ int i = y*LW+x, c = cost[fullWin[i]], b = std::max(std::max(v[i+1], v[i+LW]) - c, std::max(v[i+LW+1], v[i+LW-1]) - c*181/128); if (b > v[i]) v[i] = (int16_t)b; }
    }
}
Texture2D skyTex{}, highTex{}; float indoor = 0, roofR = -30; // indoor: 0 outside, 1 deep inside a mountain. roofR = size of the hole in the mountain picture
float lampRange(){ return (86.f + 18*SV.gear[GE_LAMP])*RULE.light; }
bool darkAt(Vector2 p){ int x = (int)p.x/LC, y = (int)p.y/LC; if (x < 0 || y < 0 || x >= LW || y >= LW) return false; return roofWin[y*LW+x] && skyL[y*LW+x] < 260; }
void lightTick(){ // 30 times per second
    static std::vector<Color> px(LW*LW); static std::vector<int16_t> sky(LW*LW), lamp(LW*LW), glow(LW*LW);
    int x0 = std::max(0, (int)((C.p.x-C.half.x)/LC)-26), y0 = std::max(0, (int)((C.p.y-C.half.y)/LC)-26), x1 = std::min(LW, (int)((C.p.x+C.half.x)/LC)+26), y1 = std::min(LW, (int)((C.p.y+C.half.y)/LC)+26);
    for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++){ int n = 0; for (int r = 0; r < LC; r++){ uint32_t v; memcpy(&v, &G.map.mat[(y*LC+r)*W + x*LC], 4); v = (((v & 0x7f7f7f7fu) + 0x7f7f7f7fu) | v) & 0x80808080u; n += (int)(((v>>7)*0x01010101u)>>24); }
        int i = y*LW+x; fullWin[i] = (uint8_t)n; sky[i] = roofWin[i] ? 0 : 1000; lamp[i] = glow[i] = 0; }
    { int x = std::clamp((int)G.pos.x/LC, 1, LW-2), y = std::clamp((int)G.pos.y/LC, 1, LW-2); for (int oy = -1; oy <= 1; oy++) for (int ox = -1; ox <= 1; ox++) lamp[(y+oy)*LW+x+ox] = 1000; }
    for (size_t k = 0; k < glows.size();){ int i = glows[k], m = G.map.mat[i]; bool lava = ground.mat[i] == FL_LAVA; if (!emits(m) && !lava){ glows[k] = glows.back(); glows.pop_back(); continue; } k++;
        int c = (i/W/LC)*LW + (i%W)/LC; int s = lava ? 760 : (m == M_LAMP ? 1100 : (m == M_CAMP ? 1000 : (m == M_FORGE ? 820 : (m == M_SHROOM ? 420 : (m == M_ALTAR ? 460 : 300))))); if (glow[c] < s) glow[c] = (int16_t)s; }
    auto put = [&](Vector2 p, int s){ int x = (int)p.x/LC, y = (int)p.y/LC; if (x > 0 && y > 0 && x < LW-1 && y < LW-1 && glow[y*LW+x] < s) glow[y*LW+x] = (int16_t)s; };
    for (auto& g : glowSpots) put(g.p, g.s); for (size_t k = 0; k < puffs.size(); k += 5){ const Puff& p = puffs[k]; if (p.kind == P_FLAME || p.kind == P_FIRE) put(p.p, 200 + (int)(420*(1 - p.age/p.life))); } for (size_t k = 0; k < G.map.burning.size(); k += 9) put(cellPos(G.map, nullptr, G.map.burning[k]), 480); // fire lights up the caves
    flood(sky, x0, y0, x1, y1, 74, 230); flood(lamp, x0, y0, x1, y1, 26, 210); flood(glow, x0, y0, x1, y1, 38, 240);
    auto ease = [](int16_t& a, int b){ a = (int16_t)(a + (b-a)*0.45f + (b > a ? 0.6f : 0)); };
    for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++){ int i = y*LW+x; ease(skyL[i], sky[i]); ease(lampL[i], lamp[i]); ease(glowL[i], glow[i]); px[i] = { (unsigned char)(std::min<int>(1000, skyL[i])*255/1000), (unsigned char)(std::min<int>(1000, lampL[i])*255/1000), (unsigned char)(std::min<int>(1100, glowL[i])*255/1100), 255 }; }
    auto make = [](Texture2D& t, void* d){ if (t.id){ UpdateTexture(t, d); return; } Image im = { d, LW, LW, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8 }; t = LoadTextureFromImage(im); SetTextureFilter(t, TEXTURE_FILTER_BILINEAR); SetTextureWrap(t, TEXTURE_WRAP_CLAMP); };
    make(skyTex, px.data()); if (highChanged){ highChanged = false; static std::vector<Color> hp(LW*LW); for (int i = 0; i < LW*LW; i++) hp[i] = { hiWin[i], coldWin[i], (unsigned char)(roofWin[i] ? 275 - roofWin[i]*20 : 0), 255 }; make(highTex, hp.data()); }
}


// ---------------- collecting: burned pixels fly to you ----------------
struct Wipe { bool on = false, moved = false; float t = 0; Vector2 to{0,0}; std::string text; int fly = -1, from = 0; bool jump = false; } wipe; void travelTo(Vector2 e, const std::string& text); // the screen burns away and you are somewhere else
float maxHp(){ return std::max(20.f, roundf((100.f + 20*SV.gear[GE_HEART])*RULE.health/20)*20); }
float lootRange(){ return (130.f + 32*SV.gear[GE_MAGNET])*RULE.reach; }
struct Pot { float n = 0, rate = 0, sum = 0, idle = 9, pop = 0; Vector2 p{0,0}; } pots[R_COUNT]; // n = burned but not flying yet, sum = the number that counts up on the screen
double resWhen[R_COUNT] = {}; float fever = 0, burnRate = 0, chipPulse[R_COUNT] = {}, noteT = 0; int noteStep = 0; // burn a lot without a break and the fever starts
float deadT = -1, hurtCd = 0, healT = 0, dashCd = 0, safeT = 0; // safeT: nothing can hurt you for a moment
int popStep = 0; // how deep we are in an ore vein: every step sounds a bit higher
bool noLoot = false; struct Later { int i; float t; uint8_t m, step; bool ore; }; std::vector<Later> later; // pixels that will pop in a moment: ore veins, falling leaves, crates
struct Ring { Vector2 p; float r, most, w; Color c; }; std::vector<Ring> rings;
bool isOre(int m){ return isJewel(m) || (m >= M_COAL && m <= M_TITAN) || m == M_ORE || m == M_SHINY || m == M_CRYSTAL; }
void gainRes(int r, int n, Vector2 at){
    if (r < 0 || r >= R_COUNT || G.free) return; SV.res[r] += n; chipPulse[r] = 1; if (chipPulse[r] > 0) resWhen[r] = SV.time; if (isWoodRes(r)) SV.stat[ST_WOOD] += n;
    if (noteT <= 0){ noteT = 0.045f; sfx(SX_PICK, 0.5f, (float)noteStep); noteStep = std::min(noteStep + 1, 24); } // the notes climb as long as you keep going
}
void spawnLoot(Vector2 p, int r, int n, Vector2 push){
    if (n <= 0 || G.free) return; if (bits.size() > MAX_BITS - 600){ gainRes(r, n, p); return; } Color c = RES[r].col; int k = (int)(frandS()*16); auto cl = [&](int v){ return (unsigned char)std::clamp(v+k, 0, 255); };
    addBit(B_LOOT, p, push + rndDir()*(16 + 44*frand()), 9, std::min(2.6f, 0.95f + 0.28f*sqrtf((float)n-1)), Color{cl(c.r), cl(c.g), cl(c.b), 255}, (float)n, (uint8_t)(r+1));
}
void lootPixel(Vector2 p, int m, Vector2 push){
    const Drop& d = DROPS[m]; Vector2 to = p - G.pos; float R = lootRange(); if (d.res < 0 || noLoot || G.free || dot(to, to) > R*R) return;
    float n = d.amount*(feverT > 0 ? 2 : 1)*RULE.loot; Pot& q = pots[d.res]; q.n += n; q.rate += n; q.sum += n; q.idle = 0; q.pop = std::min(1.f, q.pop + 0.12f); q.p = q.sum <= n*1.01f ? p : q.p + (p - q.p)*0.06f;
    float unit = std::clamp(q.rate/70, 1.f, 30.f); if (q.n < unit) return; int k = (int)q.n; q.n -= k; spawnLoot(p, d.res, k, push*0.4f);
}
void stepHard(float dt){ // tells you which weapon you need
    Hard& h = tooHard; h.wait -= dt; h.hard *= expf(-3*dt); h.soft *= expf(-3*dt); h.t = h.hard > 4 && h.hard > h.soft*3 ? h.t + dt : std::max(0.f, h.t - dt); if (h.t < 0.8f || h.wait > 0) return; h.t = 0; h.wait = 10;
    int w = NW-1; while (w > 0 && !(isWep(w) && G.owned[w] && WEAPONS[w].tier >= MATS[h.mat].tier)) w--; if (!G.owned[w] || WEAPONS[w].tier < MATS[h.mat].tier) w = TIER_WEAPON[std::clamp(MATS[h.mat].tier, 0, 4)]; toastSay(std::string(MATS[h.mat].name) + " is too hard. " + (G.owned[w] ? (slotOf(w) >= 0 ? "press " + std::to_string((slotOf(w)+1)%10) + " for the " : std::string("take the ")) + WEAPONS[w].name : std::string("you need something like the ") + WEAPONS[w].name), 3); sfx(SX_NO, 0.5f);
}
void stepLoot(float dt){
    for (auto& q : pots){ q.rate *= expf(-1.6f*dt); q.idle += dt; q.pop *= expf(-9*dt); if (q.idle > 1.5f) q.sum = 0; } for (float& c : chipPulse) c = std::max(0.f, c - dt*3.5f);
    noteT -= dt; static float quiet = 0; quiet = noteT > -0.4f ? 0 : quiet + dt; if (quiet > 0.5f) noteStep = 0;
    for (size_t k = 0; k < rings.size();){ Ring& r = rings[k]; r.r += (r.most*1.15f - r.r)*approach(7, dt); if (r.r > r.most){ rings[k] = rings.back(); rings.pop_back(); } else k++; }
    if (G.free){ fever = feverT = 0; return; } // fever: how much are you burning, compared to what this weapon can do
    burnRate *= expf(-1.4f*dt); float q = clamp01(burnRate*1.4f/WEAPONS[G.equipped].good);
    if (feverT > 0){ feverT -= dt; fever = std::max(0.f, feverT/8); if (feverT <= 0){ fever = 0; sfx(SX_COOL, 0.6f); } }
    else { fever += (q > 0.12f ? 0.10f*q : -0.05f)*dt; fever = std::max(0.f, fever); if (fever >= 1){ feverT = 8; SV.stat[ST_FEVER]++; toastSay("FEVER!  no overheating, double loot", 2.2f); sfx(SX_FEVER); jolt(0.5f); A.happy = 1.2f; rings.push_back({G.pos, 6, 130, 7, Color{255,150,40,255}}); G.heat = 0; G.overheated = false; } }
}

// ---------------- pixels that pop one after another ----------------
void popLater(int i, float t, int step = 0, bool ore = false){ if (later.size() < 60000) later.push_back({i, t, G.map.mat[i], (uint8_t)std::min(step, 250), ore}); }
// collects all connected pixels that fit. stops when there are more than "most"
template<class F> bool gather(int start, size_t most, std::vector<int>& q, F fits){
    static std::vector<uint32_t> mark(W*H, 0); static uint32_t id = 0; if (++id == 0){ std::fill(mark.begin(), mark.end(), 0u); id = 1; }
    q.clear(); q.push_back(start); mark[start] = id;
    for (size_t a = 0; a < q.size(); a++){ int x = q[a]%W, y = q[a]/W; for (int e = 0; e < 8; e++){ int nx = x+DX8[e], ny = y+DY8[e]; if (!solidW(nx, ny)) continue; int j = ny*W+nx; if (mark[j] == id || !fits(G.map.mat[j])) continue; mark[j] = id; q.push_back(j); } if (q.size() > most) return false; }
    return true;
}
int dangerAt(Vector2 p){ if (planet) return PLANETS[planet].danger; Vector2 e = earthPos(p); return E.lvl[earthDot(e.x, e.y)]; }
void openChest(Vector2 p, int lvl, bool big){
    struct Give { int r, a, b; }; static const Give T[5][6] = { {{R_COPPER,200,400},{R_COAL,150,350},{R_IRON,100,220},{R_GOLD,40,100},{R_SCRAP,20,45},{R_EMBER,8,18}}, {{R_COPPER,300,600},{R_IRON,250,500},{R_GOLD,120,280},{R_SCRAP,30,60},{R_EMBER,14,30},{R_CRYSTAL,40,100}}, {{R_IRON,400,800},{R_GOLD,220,480},{R_CRYSTAL,150,350},{R_TITAN,100,250},{R_EMBER,24,50},{R_GLASS,100,250}},
        {{R_GOLD,350,700},{R_CRYSTAL,300,600},{R_TITAN,220,500},{R_OBSIDIAN,80,180},{R_EMBER,40,80},{R_IRON,450,900}}, {{R_CRYSTAL,600,1100},{R_TITAN,500,1000},{R_OBSIDIAN,180,360},{R_EMBER,70,140},{R_GOLD,600,1200},{R_ICE,300,600}} };
    const Give* g = T[std::clamp(lvl, 1, 5)-1]; for (int k = 0; k < 6; k++){ if (k > 1 && rnd32()%3 == 0 && !big) continue; int n = g[k].a + (int)(frand()*(g[k].b - g[k].a)); if (big) n *= 2; int bitsN = std::min(n, 14); for (int j = 0; j < bitsN; j++) spawnLoot(p + rndDir()*3, g[k].r, n/bitsN + (j < n%bitsN), rndDir()*(50 + 60*frand())); Pot& q = pots[g[k].r]; q.sum += n; q.idle = 0; q.p = p + rndDir()*14; q.pop = 1; }
    if (G.free){} else if (rnd32()%3 == 0 || big){ SV.bombs += 2; toastSay("chest: 2 bombs  (q to throw)", 2); } else if (rnd32()%3 == 0){ SV.chili++; toastSay("chest: a chili  (f to eat, heals)", 2); }
    if (planet) for (int r : PLANETS[planet].res) for (int j = 0; j < 8; j++) spawnLoot(p + rndDir()*3, r, 6 + rnd32()%9, rndDir()*(50 + 60*frand())); SV.stat[ST_CHESTS]++; sfx(SX_CHEST); jolt(0.25f); rings.push_back({p, 3, 46, 4, Color{255,220,110,255}}); for (int k = 0; k < 46; k++) addBit(B_SPARK, p, rndDir()*(60 + 150*frand()), 0.3f + 0.5f*frand(), 0.7f, Color{255,226,130,255}, 0);
}
void smash(int i, int m){ // one pixel of a crate or chest broke: the whole thing opens
    static std::vector<int> q; gather(i, 200, q, [m](int k){ return k == m; }); Vector2 mid{0,0}; for (int j : q) mid = mid + cellPos(G.map, nullptr, j); mid = mid*(1.f/q.size());
    for (int j : q){ if (j == i) continue; G.map.tone[j] = 255; paintCell(G.map, j); popLater(j, 0.05f + 0.16f*frand()); }
    if (m == M_CHEST) openChest(mid, dangerAt(mid) + (roofWin[std::clamp((int)mid.y/LC,0,LW-1)*LW + std::clamp((int)mid.x/LC,0,LW-1)] ? 0 : 1), q.size() > 60);
    else { SV.stat[ST_CRATES]++; sfx(SX_CRATE, 0.8f); jolt(0.10f); static const int X[] = {R_COAL, R_GLASS, R_COPPER, R_FIBER, R_WOOD, R_EMBER}; if (frand() < 0.5f) spawnLoot(mid, X[rnd32()%6], 2 + rnd32()%7, {0,0}); for (int k = 0; k < 10; k++) addBit(B_CHIP, mid, rndDir()*(30 + 50*frand()), 0.4f + 0.4f*frand(), 1, Color{170,120,70,255}); }
}
void survivalPixel(Grid& g, Chunk* b, int i, int m, Vector2 p, Vector2 push){ // called for every pixel that gets destroyed
    lootPixel(p, m, push); if (b) return; markPiece(i); if (noLoot) return; SV.stat[ST_BURNED]++; if (G.map.tone[i] == 255) return; // noLoot: a boss broke it, not you
    float d = len(p - G.pos); if (d < 200) burnRate += 1;
    if (m == M_CRATE || m == M_CHEST){ smash(i, m); return; }
    if (isOre(m)){ int x = i%W, y = i/W; for (int e = 0; e < 8; e++) if (solidW(x+DX8[e], y+DY8[e])){ int j = (y+DY8[e])*W + x+DX8[e]; if (G.map.mat[j] == m && G.map.temp[j] < 250){ if (!G.map.temp[j]) G.map.hot.push_back(j); G.map.temp[j] = 255; showHeat(G.map, j); popLater(j, 0.035f + 0.05f*frand(), popStep+1, true); } } }
    static float last = -1; if (gameTime - last > 0.03f && d < 260){ last = gameTime; int s = isPlant(m) || m == M_PLANK ? SX_CRACK : (m == M_GLASS || m == M_ICE || m == M_CRYSTAL || m == M_FROST || isJewel(m) ? SX_CLINK : (m == M_SNOW ? SX_SOFT : (m == M_IRON || m == M_COPPER || m == M_TITAN || m == M_GOLD ? SX_METAL : SX_ROCK))); sfx(s, 0.5f*(1 - d/300)); }
}
void stepLater(float dt){
    static std::vector<Later> now; now.clear(); size_t n = 0; for (auto& l : later){ l.t -= dt; if (l.t <= 0) now.push_back(l); else later[n++] = l; } later.resize(n);
    static float ping = 0; ping -= dt;
    for (auto& l : now){ if (G.map.mat[l.i] != l.m || !l.m) continue; Vector2 p = cellPos(G.map, nullptr, l.i); 
        if (l.ore && ping <= 0){ ping = 0.03f; sfx(SX_VEIN, 0.5f, (float)std::min<int>(l.step, 20)); }
        popStep = l.step; destroyCell(G.map, nullptr, l.i, rndDir()*22, 0); popStep = 0; }
}
void settle(){ // small leftovers crumble, leaves without a tree fall
    if (cuts.empty()) return; static std::vector<int> todo, q; todo.swap(cuts); cuts.clear(); static std::vector<uint32_t> done(W*H, 0); static uint32_t id = 0; id++; int work = 0;
    for (size_t k = 0; k < todo.size(); k++){ if (work > 14000){ cuts.insert(cuts.end(), todo.begin()+k, todo.end()); break; } int cx = todo[k]%W, cy = todo[k]/W;
        for (int d = 0; d < 8; d++){ if (!solidW(cx+DX8[d], cy+DY8[d])) continue; int s = (cy+DY8[d])*W + cx+DX8[d], m = G.map.mat[s]; if (done[s] == id || m == M_CRATE || m == M_CHEST || m == M_ALTAR || G.map.tone[s] == 255) continue;
            bool plant = isPlant(m), whole = gather(s, plant ? 420 : 34, q, [plant](int o){ return plant ? isPlant(o) : (!isPlant(o)); }); work += (int)q.size(); for (int i : q) done[i] = id; if (!whole) continue;
            int wood = 0, keep = 0; for (int i : q){ int o = G.map.mat[i]; wood += isTrunk(o); keep += isCoral(o) || o == M_LAMP || o == M_CAMP || o == M_FORGE || o == M_ALTAR || o == M_CHEST || o == M_CRATE || o == M_SHROOM || o == M_CACTUS; } if (keep) continue;
            if (plant ? (wood > 1 && q.size() > 16) : false) continue;
            float t = 0.05f; for (int i : q){ popLater(i, t + 0.12f*frand()); t += plant ? 0.0045f : 0.006f; } } }
    todo.clear();
}

// ---------------- burning ground ----------------
float wild(Vector2 p){ return clamp01(1 - (wildT-2)/6)*clamp01((210 - len(p-G.pos))/70); } // 1 close to you while you burn. a fire that you leave alone dies after a while
void lightGround(int i, int power){ if (safeOf(i) || grassFire.size() > 6000 || !grassy(ground.mat[i]) || ground.pix[i].a >= FK_FIRE && ground.pix[i].a < 201) return; grassFire.push_back({i, (uint8_t)(12 + rnd32()%14), (uint8_t)power}); ground.pix[i].a = FK_FIRE + 100; touch(ground, i%W, i/W); }
void groundTick(){ // 30 times per second
    size_t n = 0, count = grassFire.size();
    for (size_t k = 0; k < count; k++){ GrassFire f = grassFire[k]; int x = f.i%W, y = f.i/W; if (!grassy(ground.mat[f.i])) continue;
        if (f.power > 0 && f.t > 3) for (int d = 0; d < 4; d++){ int nx = x+DX8[d], ny = y+DY8[d]; if ((unsigned)nx >= (unsigned)W || (unsigned)ny >= (unsigned)H || frand() > 0.16f) continue; int j = ny*W+nx; lightGround(j, std::max(0, f.power - 1 - (int)(rnd32()&1))); if (isPlant(G.map.mat[j]) && frand() < 0.05f*wild({x+0.5f, y+0.5f})) ignite(G.map, j); }
        if (--f.t == 0){ setFloor(f.i, FL_ASH); if (rnd32()%14 == 0) lootPixel({x+0.5f, y+0.5f}, M_LEAF, {0,-20}); continue; }
        ground.pix[f.i].a = (unsigned char)(FK_FIRE + std::min(100, f.t*6)); touch(ground, x, y); if (frand() < 0.012f) addPuff(P_FIRE, {x+0.5f, y+0.5f}, {frandS()*6, -8 - 8*frand()}, 0.3f + 0.3f*frand(), 1.6f, 3.6f, 0.8f, 0.2f); if (frand() < 0.004f) addBit(B_HOT, {x+0.5f,y+0.5f}, {frandS()*12, -12 - 16*frand()}, 0.7f + frand(), 0.7f, WHITE, 0.8f);
        grassFire[n++] = f; }
    grassFire.erase(grassFire.begin()+n, grassFire.begin()+count);
    for (int k = 0; k < 700; k++){ int i = rnd32()%(W*H); if (ground.mat[i] != FL_ASH || rnd32()%5) continue; int j = i + (rnd32()&1 ? 1 : -1)*((rnd32()&1) ? 1 : W); if (j >= 0 && j < W*H && grassy(ground.mat[j]) && ground.pix[j].a < FK_FIRE) setFloor(i, ground.mat[j]); } // the grass grows back from the sides
}
void scorchGround(Vector2 p, float r, int power){ int x = (int)(p.x + frandS()*r), y = (int)(p.y + frandS()*r); if ((unsigned)x < (unsigned)W && (unsigned)y < (unsigned)H && grassy(ground.mat[y*W+x])) lightGround(y*W+x, power); }

// ---------------- bombs and big bangs ----------------
struct Bomb { Vector2 p, v; float t; }; std::vector<Bomb> bombs; struct Meteor { Vector2 to; float t; bool on = false; } meteor; float meteorWait = 200;
void hurtMobs(Vector2 p, float r, int dmg);
void explode(Vector2 p, float r, int tier){
    int R = (int)(r*1.25f); uint32_t s = rnd32(); for (int y = (int)p.y-R; y <= p.y+R; y++) for (int x = (int)p.x-R; x <= p.x+R; x++){ if ((unsigned)x >= (unsigned)W || (unsigned)y >= (unsigned)H) continue; float dx = x+0.5f-p.x, dy = y+0.5f-p.y, d = sqrtf(dx*dx+dy*dy), a = atan2f(dy, dx); if (d > r*(0.8f + 0.4f*vnoise(cosf(a)*3+9, sinf(a)*3+9, s))) continue;
        int i = y*W+x, m = G.map.mat[i]; if (safeOf(i)) continue; if (grassy(ground.mat[i]) && frand() < 0.8f) setFloor(i, FL_ASH); if (!m) continue; if (MATS[m].tier > tier){ heatCell(G.map, i, 160, 200); showHeat(G.map, i); continue; } destroyCell(G.map, nullptr, i, Vector2{dx,dy}*(90/std::max(4.f, d)), 0); }
    hurtMobs(p, r*1.2f, 60); jolt(0.75f); sfx(SX_BOOM, clamp01(1.2f - len(p-G.pos)/400)); rings.push_back({p, r*0.3f, r*2.6f, 9, Color{255,226,170,255}});
    for (int k = 0; k < 90; k++){ Vector2 d = rndDir(); addPuff(P_FIRE, p + d*(r*0.4f*frand()), d*(40 + 130*frand()), 0.35f + 0.5f*frand(), 4, 11, 3.2f, 0.5f); } for (int k = 0; k < 26; k++) addPuff(P_SMOKE, p + rndDir()*r*0.5f, rndDir()*(20 + 40*frand()), 1.2f + frand(), 5, 14, 1.6f, 0.5f); for (int k = 0; k < 70; k++) addBit(B_HOT, p, rndDir()*(60 + 190*frand()), 0.6f + 1.1f*frand(), 1, WHITE, 1);
}
void stepBombs(float dt){
    for (size_t k = 0; k < bombs.size();){ Bomb& b = bombs[k]; b.t -= dt; b.v = b.v*expf(-1.9f*dt); Vector2 o = b.p + b.v*dt; if (solidW((int)o.x, (int)b.p.y)) b.v.x *= -0.5f; else b.p.x = o.x; if (solidW((int)b.p.x, (int)o.y)) b.v.y *= -0.5f; else b.p.y = o.y;
        if (frand() < dt*50) addBit(B_SPARK, b.p + Vector2{1.5f,-3}, rndDir()*(20 + 40*frand()), 0.2f + 0.2f*frand(), 0.6f); if (b.t <= 0){ Vector2 p = b.p; bombs[k] = bombs.back(); bombs.pop_back(); explode(p, 25, 3); } else k++; }
    // sometimes a meteor falls close to you. it is full of good stuff
    if (G.free && !meteor.on) return; // it could fall on something you made
    if (!meteor.on){ meteorWait -= dt*(indoor < 0.2f && deadT < 0 && !wipe.on && !gasPlanet(planet) && planet != PL_SUN); if (meteorWait <= 0){ meteorWait = 260 + 240*frand(); Vector2 t = G.pos + rndDir()*(80 + 50*frand()); int i = std::clamp((int)t.y,0,H-1)*W + std::clamp((int)t.x,0,W-1); if (!watery(ground.mat[i]) && !roofWin[(i/W/LC)*LW + (i%W)/LC]){ meteor = {t, 2.2f, true}; sfx(SX_FALL); toastSay("look up, a meteor!", 2); } } return; }
    meteor.t -= dt; Vector2 at = meteor.to + Vector2{0.55f,-1}*(meteor.t*190); for (int k = 0; k < 3; k++) if (frand() < dt*160) addPuff(P_FIRE, at + rndDir()*3, rndDir()*14 + Vector2{10,-20}, 0.4f + 0.5f*frand(), 5, 2, 1, 0.6f); if (frand() < dt*70) addBit(B_HOT, at, rndDir()*30, 0.8f + frand(), 1);
    if (meteor.t <= 0){ meteor.on = false; explode(meteor.to, 22, 2); int r = 9; for (int y = -r; y <= r; y++) for (int x = -r; x <= r; x++){ float d = sqrtf((float)(x*x+y*y)) + 2.4f*vnoise(x*0.4f+20, y*0.4f+20, (int)(gameTime*10)); int px = (int)meteor.to.x+x, py = (int)meteor.to.y+y; if (d > r || (unsigned)px >= (unsigned)W || (unsigned)py >= (unsigned)H || safeOf(py*W+px)) continue; int i = py*W+px; setCell(i, d > r*0.72f ? M_BASALT : (d > r*0.42f ? (rnd32()%3 ? M_IRON : M_GOLD) : (rnd32()%3 ? M_METEORITE : M_TITAN))); heatCell(G.map, i, 255, 255); showHeat(G.map, i); } }
}

// ---------------- the sea: swimming, drowning and the boat ----------------
float air = 1, boatAng = 0, boatIn = 0; bool swimming = false; // air 1..0, boatIn = how much the boat has come out
const float AIR = 9;    // seconds you can swim without a boat
Texture2D boatTex{};
void die(){
    SV.hp = 0; deadT = 0; SV.stat[ST_DEATHS]++; sfx(SX_DIE); jolt(0.9f); A.fire = false;
    for (int k = 0; k < 130; k++) addBit(B_CHIP, G.pos + rndDir()*(6*frand()), rndDir()*(20 + 150*frand()), 1 + 1.4f*frand(), 1, k%4 ? artOf(myHead()).y : artOf(myHead()).s); rings.push_back({G.pos, 4, 70, 6, Color{255,220,90,255}});
}
void splash(int n){ for (int k = 0; k < n; k++) addBit(B_DROP, G.pos + rndDir()*(4 + 5*frand()), rndDir()*(20 + 60*frand()), 0.4f + 0.3f*frand(), 1, k%3 ? Color{150,215,250,255} : WHITE); rings.push_back({G.pos, 4, 26, 3, Color{190,232,255,255}}); sfx(SX_SOFT, 0.7f, -5); }
void stepSea(float dt){
    if (deadT >= 0 || wipe.on){ swimming = inBoat = false; boatIn = 0; if (deadT < 0) air = 1; return; }
    int f = ground.mat[std::clamp((int)G.pos.y, 0, H-1)*W + std::clamp((int)G.pos.x, 0, W-1)]; bool deep = f == FL_DEEP || f == FL_SEA, own = SV.gear[GE_BOAT] > 0, boat = own && (deep || (inBoat && watery(f))), swim = deep && !own;
    if ((boat && !inBoat) || (swim && !swimming)) splash(boat ? 26 : 18); if (swim && !swimming && air > 0.9f){ static double said = -99; if (GetTime() - said > 20){ said = GetTime(); toastSay("you can't swim for long! craft a boat  (e)", 3); } }
    inBoat = boat; swimming = swim; boatIn += ((boat ? 1.f : 0.f) - boatIn)*approach(12, dt);
    if (len(G.vel) > 15) boatAng += remainderf(atan2f(G.vel.y, G.vel.x) - boatAng, 6.28318f)*approach(9, dt);
    if (boat && len(G.vel) > 25){ Vector2 d = {cosf(boatAng), sinf(boatAng)}, n = {-d.y, d.x}; static float acc = 0; acc += dt*(12 + len(G.vel)*0.22f); for (; acc > 1; acc -= 1){ float s = frand() < 0.5f ? -1.f : 1.f; addBit(B_ASH, G.pos - d*(4 + 12*frand()) + n*(s*7), n*(s*(10 + 16*frand())) - d*8, 0.7f + 0.6f*frand(), 1, Color{235,248,255,210}); }
        if (SV.gear[GE_BOAT] > 2 && frand() < dt*90) addPuff(P_FIRE, G.pos - d*18 + rndDir()*2, d*-50 + rndDir()*8, 0.25f + 0.2f*frand(), 3, 1, 1, 0.6f); }
    if (!swim){ air = std::min(1.f, air + dt/1.6f); return; }
    float was = air; air = std::max(0.f, air - dt/(AIR*RULE.swim)); if (frand() < dt*(4 + 14*(1-air))) addBit(B_DROP, G.pos + Vector2{frandS()*6, 2}, {frandS()*10, -16 - 14*frand()}, 0.5f, 1, Color{190,232,255,255});
    if (was > 0.35f && air <= 0.35f) sfx(SX_NO); if (air > 0) return;
    SV.hp -= maxHp()*0.34f*dt; healT = 0; A.hurt = std::max(A.hurt, 0.2f); static float gulp = 0; gulp -= dt; if (gulp <= 0){ gulp = 0.7f; sfx(SX_HURT, 0.6f, -4); jolt(0.15f); } if (SV.hp <= 0){ drowned = true; byWater = true; splash(40); die(); }
}
void drawBoat(){ // under the player
    if (boatIn < 0.03f || deadT >= 0) return; const int BW = 36, BH = 21;
    if (!boatTex.id){ std::vector<Color> px(BW*BH*3, Color{0,0,0,0}); // three boats: wood, sail colors with iron, red and gold with an engine
        const Color C[3][4] = { {{74,42,18,255},{170,112,58,255},{128,80,38,255},{202,146,84,255}}, {{40,48,66,255},{236,240,248,255},{128,80,38,255},{62,120,210,255}}, {{44,20,24,255},{214,46,40,255},{82,76,92,255},{255,200,70,255}} };
        for (int l = 0; l < 3; l++) for (int y = 0; y < BH; y++) for (int x = 0; x < BW; x++){ auto half = [&](int i){ if (i < 1 || i > BW-2) return -1.f; float q = i < 5 ? 0.72f + 0.07f*(i-1) : (i > 19 ? sqrtf(std::max(0.f, 1 - powf((i-19)/16.f, 2))) : 1.f); return 9.6f*q; }; float v = fabsf(y - (BH-1)/2.f), h = half(x); if (v > h) continue; bool edge = v > h-1 || half(x-1) < v || half(x+1) < v;
            bool rim = !edge && (v > h-3 || half(x-2) < v+1 || half(x+2) < v || half(x+3) < v); Color c = edge ? C[l][0] : (rim ? C[l][1] : (x%6 == 0 ? lerpC(C[l][2], BLACK, 0.25f) : C[l][2])); if (rim && v > h-2 && l) c = C[l][3]; if (l == 2 && x < 7 && v < 4) c = v < 2 && x < 5 ? Color{255,150,50,255} : Color{110,116,136,255}; px[(l*BH+y)*BW+x] = c; }
        Image im = { px.data(), BW, BH*3, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8 }; boatTex = LoadTextureFromImage(im); SetTextureFilter(boatTex, TEXTURE_FILTER_POINT); SetTextureWrap(boatTex, TEXTURE_WRAP_CLAMP); }
    float s = boatIn*(2 - boatIn); int l = std::clamp(SV.gear[GE_BOAT]-1, 0, 2); Vector2 p = { G.pos.x, G.pos.y + 2 + 0.6f*sinf(gameTime*2.6f) }; ellipseF({p.x, p.y+3}, 17*s, 12*s, Color{10,30,60,70});
    DrawTexturePro(boatTex, {0,(float)l*BH,(float)BW,(float)BH}, {p.x, p.y, BW*s, BH*s}, {BW*s/2, BH*s/2}, boatAng*RAD2DEG, WHITE);
}
void drawSwim(){ // over the player: he sinks deeper while his air runs out
    if (!swimming || deadT >= 0) return; float top = G.pos.y + 3.5f - 4.5f*(1-air) + 0.5f*sinf(gameTime*5); const Color c = {36,96,164,205}; int f = ground.mat[std::clamp((int)G.pos.y, 0, H-1)*W + std::clamp((int)G.pos.x, 0, W-1)]; Color w = f ? Color{FLOORS[f].col.r, FLOORS[f].col.g, FLOORS[f].col.b, 225} : c;
    for (int k = 0; k < 11; k++){ float y = top + k, q = sqrtf(std::max(0.f, 1 - powf((k-3)/8.f, 2))), hw = 10.5f*q; DrawRectangleRec({roundf(G.pos.x - hw), y, roundf(2*hw), 1.02f}, k == 0 ? Color{214,240,255,230} : w); }
}
void drawAir(float u){ // bubbles over his head
    if (air > 0.995f || deadT >= 0) return; Vector2 p = GetWorldToScreen2D({G.pos.x, G.pos.y - 13}, FX.cam); const int N = 9; for (int k = 0; k < N; k++){ float v = clamp01(air*N - k), r = 8*u*(air < 0.35f ? 1 + 0.15f*sinf((float)GetTime()*14 + k) : 1); Vector2 c = { p.x + (k - (N-1)/2.f)*21*u, p.y - 16*u }; DrawCircleV(c, r + 1.5f*u, Color{10,24,50,190}); if (v > 0.05f){ DrawCircleV(c, r*v, air < 0.35f ? Color{255,130,110,255} : Color{120,206,255,255}); DrawCircleV(c + Vector2{-r*0.3f*v, -r*0.3f*v}, r*0.28f*v, WHITE); } }
    if (air < 0.5f){ int sw = GetScreenWidth(), sh = GetScreenHeight(), b = (int)(sh*0.34f); Color c = fade(Color{10,40,110,255}, (0.5f-air)*1.5f), z = fade(c, 0); DrawRectangleGradientV(0,0,sw,b,c,z); DrawRectangleGradientV(0,sh-b,sw,b,z,c); DrawRectangleGradientH(0,0,b,sh,c,z); DrawRectangleGradientH(sw-b,0,b,sh,z,c); }
}

// ---------------- getting hurt, healing, coming back ----------------
void hurtPlayer(float dmg, Vector2 from){
    if (G.free || hurtCd > 0 || safeT > 0 || deadT >= 0 || dashT > 0 || wipe.on) return; dmg *= (1 - 0.13f*SV.gear[GE_ARMOR])*RULE.monsters; SV.hp -= dmg; fightHits++; hurtCd = 0.7f; healT = 0; A.hurt = 0.35f; A.squash.v += 6; jolt(0.35f); sfx(SX_HURT); G.vel = G.vel + norm(G.pos - from)*150;
    for (int k = 0; k < 14; k++) addBit(B_CHIP, G.pos + rndDir()*4, rndDir()*(30 + 60*frand()), 0.4f + 0.4f*frand(), 1, k%3 ? artOf(myHead()).y : artOf(myHead()).s);
    if (SV.hp > 0) return; byWater = false; die();
}
void resetFight();
void stepLife(float dt){
    hurtCd -= dt; safeT -= dt; healT += dt; dashCd -= dt; dashT -= dt; if (deadT >= 0){ deadT += dt; if (deadT > 1.5f && !wipe.on){ Camp c = SV.camps.empty() ? Camp{(int)HOME.x,(int)HOME.y} : SV.camps[std::clamp(SV.home, 0, (int)SV.camps.size()-1)]; travelTo({(float)c.x, c.y+14.f}, "you came back at your campfire. nothing is lost"); } return; }
    float rate = healT > 5 ? 3.f : 0; for (int k = 0; k < (int)SV.camps.size(); k++){ Vector2 c = windowPos({(float)SV.camps[k].x, (float)SV.camps[k].y}); float d = len(c - G.pos); if (d < 70) rate = std::max(rate, 16.f); if (d < 34 && SV.home != k){ SV.home = k; toastSay("this is your campfire now", 1.8f); sfx(SX_GOAL, 0.4f); } }
    if (SV.hp < maxHp() && rate > 0){ SV.hp = std::min(maxHp(), SV.hp + rate*dt); if (rate > 10 && frand() < dt*12) addBit(B_SPARK, G.pos + rndDir()*7, {frandS()*8, -26}, 0.5f, 0.8f, Color{120,255,140,255}, 0); }
}


// ---------------- monsters. they only live in dark caves ----------------
// a monster is a small floating chunk of pixels with a brain. it burns pixel by pixel like everything else
enum MobKind : uint8_t { MK_NONE, MK_SLIME, MK_BAT, MK_SPIDER, MK_GOLEM, MK_FROST, MK_IMP, MK_EYE, MK_KING, MK_WORM, MK_TAIL, MK_HEART, MK_FIST, MK_ZERO, MK_SHARD, MK_QUEEN, MK_SCORP, MK_CLAW, MK_KRAKEN, MK_ARM, MK_DRAGON, MK_COUNT };
struct MobInfo { const char* name; float speed, dmg; int ember; bool ghost; std::vector<const char*> look; }; // ghost = flies through walls
const MobInfo MOBS[MK_COUNT] = {
    {"",0,0,0,false,{}},
    {"slime",95,10,2,false,{ "....ggggg....","..ggwwggggg..",".ggwwggggggg.",".gggeggggegg.","gggeeggggeegg","ggggeggggeggg","ggggggggggggg","dgggggggggggd",".ddddddddddd." }},
    {"bat",74,7,2,false,{ "bb...........bb","bbb..b...b..bbb","bbbb.bbbbb.bbbb",".bbbbbbbbbbbbb.","..bbbbrbbrbbb..","....bbbbbbb....",".....bbwbb....." }},
    {"spider",80,12,3,false,{ ".s...........s.","s.s.........s.s","...s.sssss.s...","....sssssss....","ss.sssssssss.ss","..sssrsrsrsss..","ss.sssssssss.ss","....sssssss....","...s.sssss.s...","s.s.........s.s",".s...........s." }},
    {"golem",28,18,5,false,{ "....kkkkkkk....","...klkkkkkkk...","...kyykkkyyk...","...kyykkkyyk...","....kkkkkkk....",".kkkkkkkkkkkkk.","kkkklkkkkkkkkkk","kkk.kkkkkkk.kkk","kkk.kkklkkk.kkk","kkk.kkkkkkk.kkk","kk..kkkkkkk..kk","kk..kkkkkkk..kk","....kkk.kkk....","....kkk.kkk....","...kkkk.kkkk..." }},
    {"frostling",60,12,5,false,{ ".....f.....","....fwf....","...ffwff...","..ffwffff..",".fffffffff.",".ffeefeeff.",".ffeefeeff.",".fffffffff.","..fffffff..","..f.fff.f..","....f.f....",".....f....." }},
    {"imp",70,15,6,false,{ "m...........m","mm.........mm",".mm.mmmmm.mm.","..mmmmmmmmm..","..mmyymyymm..","..mmyymyymm..","..mmmmmmmmm..","...mmoommm...",".mmmmmmmmmmm.","mm.mmmmmmm.mm","...mmmmmmm...","...mm...mm...","..mmm...mmm.." }},
    {"void eye",46,18,9,true,{ "....vvvvv....","..vvvvvvvvv..",".vvvwwwwwvvv.",".vvwwwwwwwvv.","vvwwppppwwwvv","vvwwpzzpwwwvv","vvwwpzzpwwwvv","vvwwppppwwwvv",".vvwwwwwwwvv.",".vvvwwwwwvvv.","..vvvvvvvvv..","....vvvvv....","...v..v..v..." }},
    {"the slime king",150,20,60,false,{}}, {"the frost worm",106,24,90,true,{}}, {"",0,16,8,true,{}}, {"the magma heart",0,20,120,true,{}}, {"",120,24,15,true,{}}, {"absolute zero",30,20,250,true,{}}, {"",0,16,12,true,{}},
    {"the spider queen",62,18,80,true,{}}, {"the scorpion king",70,20,110,true,{}}, {"",0,18,12,true,{}}, {"the kraken",26,20,160,true,{}}, {"",0,20,14,true,{}}, {"the fire dragon",112,26,260,true,{}},
};
const Color GOO[5] = { {92,204,92,255},{84,150,236,255},{226,86,92,255},{176,96,232,255},{120,226,236,255} };
void paintMob(char ch, int lvl, uint8_t& m, Color& c){
    switch (ch){ case 'g': m = M_GOO; c = GOO[lvl-1]; break; case 'd': m = M_GOO; c = lerpC(GOO[lvl-1], BLACK, 0.28f); break; case 'w': m = M_GOO; c = {250,250,255,255}; break; case 'e': m = M_GOO; c = {24,30,40,255}; break;
        case 'b': m = M_FUR; c = {104,80,120,255}; break; case 'r': m = M_FUR; c = {255,70,60,255}; break; case 's': m = M_FUR; c = lvl >= 3 ? Color{150,60,54,255} : Color{84,66,62,255}; break; case 'k': m = M_BONE; c = lvl >= 3 ? Color{130,96,110,255} : Color{128,126,136,255}; break; case 'l': m = M_BONE; c = {182,182,190,255}; break;
        case 'y': m = M_BONE; c = {255,196,60,255}; break; case 'f': m = M_FROST; c = {150,214,246,255}; break; case 'm': m = M_MAGMA; c = {226,88,34,255}; break; case 'o': m = M_MAGMA; c = {60,20,20,255}; break; case 'v': m = M_VOID; c = {84,60,142,255}; break; case 'p': m = M_VOID; c = {150,60,230,255}; break; case 'z': m = M_VOID; c = {16,10,30,255}; break; default: m = M_EMPTY; c = {0,0,0,0}; }
}
struct Shot { Vector2 p, v; float age, life, r, dmg; uint8_t kind; }; std::vector<Shot> shots; float webT = 0; // 0 rock, 1 ice, 2 fire, 3 void, 4 goo, 5 spider web (you get slow, webT), 6 ink
struct Warn { Vector2 p; float r, t, life, dmg; uint8_t kind; }; std::vector<Warn> warns;     // a circle on the ground: get out of there! 0 slam, 1 ice, 2 fire
struct Fight { int boss = -1; float t = 0, a = 0, shown = 1, title = 0; int step = 0; Vector2 home{0,0}; std::vector<Vector2> path; float win = -1; } fight; float altarHeat[8] = {};
Chunk* findMob(int kind){ for (auto& b : G.chunks) if (b.mob.kind == kind) return &b; return nullptr; }
Chunk& addMob(int kind, Vector2 p, int lvl, int w, int h){
    Chunk b; sizeChunk(b, w, h); b.skin.assign(w*h, {0,0,0,0}); b.mob.kind = (uint8_t)kind; b.mob.lvl = (uint8_t)lvl; b.pos = {p.x - w/2.f, p.y - h/2.f}; b.mob.cd = 0.6f + frand(); b.mob.t = frand()*10; b.mob.safe = p; G.chunks.push_back(std::move(b)); return G.chunks.back();
}
void mobCell(Chunk& b, int i, int m, Color c, float hp){ b.mat[i] = (uint8_t)m; b.skin[i] = c; b.tone[i] = (uint8_t)(8 + rnd32()%14); b.hp[i] = (uint8_t)std::clamp(MATS[m].hp*hp, 1.f, 250.f); paintCell(b, i); }
void finishMob(Chunk& b){ measure(b); b.vel = {0,0}; b.mob.full = 0; for (uint8_t m : b.mat) b.mob.full += m != 0; }
void spawnMob(int kind, Vector2 p, int lvl){
    const auto& L = MOBS[kind].look; int h = (int)L.size(), w = (int)strlen(L[0]); Chunk& b = addMob(kind, p, lvl, w, h); static const float TOUGH[5] = {1, 1.5f, 2.4f, 4.5f, 6};
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++){ uint8_t m; Color c; paintMob(L[y][x], lvl, m, c); if (m) mobCell(b, y*w+x, m, c, TOUGH[lvl-1]*(kind == MK_BAT ? 0.7f : 1)); } finishMob(b);
}
// the way to the player: a wave runs from the player through the open cave, every dot remembers where it came from
const int FC = 8, FN = W/FC; std::vector<uint8_t> flowDir(FN*FN, 255), flowFar(FN*FN, 255);
bool openDot(int x, int y){ int n = 0; for (int oy = 0; oy < 2; oy++) for (int ox = 0; ox < 2; ox++) n += fullWin[(y*2+oy)*LW + x*2+ox]; return n < 12; }
void flowTick(){
    std::fill(flowDir.begin(), flowDir.end(), (uint8_t)255); std::fill(flowFar.begin(), flowFar.end(), (uint8_t)255); static std::vector<int> q; q.clear(); int px = std::clamp((int)G.pos.x/FC, 1, FN-2), py = std::clamp((int)G.pos.y/FC, 1, FN-2); q.push_back(py*FN+px); flowFar[q[0]] = 0;
    for (size_t a = 0; a < q.size(); a++){ int x = q[a]%FN, y = q[a]/FN, f = flowFar[q[a]]; if (f > 34) break; for (int e = 0; e < 8; e++){ int nx = x+DX8[e], ny = y+DY8[e]; if (nx < 1 || ny < 1 || nx >= FN-1 || ny >= FN-1) continue; int j = ny*FN+nx; if (flowFar[j] != 255 || !openDot(nx, ny) || (e > 3 && (!openDot(x+DX8[e], y) || !openDot(x, y+DY8[e])))) continue; flowFar[j] = (uint8_t)(f+1); flowDir[j] = (uint8_t)e; q.push_back(j); } }
}
bool wayTo(Vector2 p, Vector2& dir, int& far){ int x = (int)p.x/FC, y = (int)p.y/FC; if (x < 1 || y < 1 || x >= FN-1 || y >= FN-1) return false; int i = y*FN+x; if (flowDir[i] == 255){ for (int e = 0; e < 8; e++) if (flowDir[i + DY8[e]*FN + DX8[e]] != 255){ dir = DIR8[e]; far = flowFar[i + DY8[e]*FN + DX8[e]] + 1; return true; } return false; }
    int e = flowDir[i]; Vector2 next = { (x - DX8[e] + 0.5f)*FC, (y - DY8[e] + 0.5f)*FC }; dir = norm(next - p); far = flowFar[i]; return true; }
bool canSee(Vector2 a, Vector2 b){ Vector2 d = b-a; int n = (int)(len(d)/3)+1; for (int k = 1; k < n; k++){ Vector2 p = a + d*(k/(float)n); if (solidW((int)p.x, (int)p.y)) return false; } return true; }
void shoot(Vector2 p, Vector2 v, int kind, float dmg, float r = 2.4f, float life = 3){ if (shots.size() < 400) shots.push_back({p, v, 0, life, r, dmg, (uint8_t)kind}); }
Color shotColor(int k){ static const Color C5[] = {{150,146,156,255},{160,226,255,255},{255,140,40,255},{190,90,255,255},{110,220,100,255},{240,240,252,255},{70,50,170,255}}; return C5[k]; }
void popShot(const Shot& s){ for (int k = 0; k < 6; k++) addBit(s.kind == 2 ? B_HOT : B_CHIP, s.p, rndDir()*(20 + 40*frand()), 0.3f + 0.3f*frand(), 0.8f, shotColor(s.kind)); }
void stepShots(float dt){
    webT = std::max(0.f, webT - dt*(A.fire ? 1.8f : 1.f)); // your fire burns the web away
    for (size_t k = 0; k < shots.size();){ Shot& s = shots[k]; s.age += dt; s.p = s.p + s.v*dt; bool gone = s.age > s.life; if (!gone && s.kind != 3 && solidW((int)floorf(s.p.x), (int)floorf(s.p.y))) gone = true;
        if (!gone && len(s.p - G.pos) < s.r + PR - 1){ if (s.kind == 5 && dashT <= 0 && deadT < 0) webT = 1.5f; hurtPlayer(s.dmg, s.p - s.v*0.05f); gone = true; }
        if (!gone && (s.kind == 1 || s.kind >= 3) && gasRead(gasM, gasSpot(s.p)) > (s.kind == 3 ? 5.f : 1.6f)){ gone = true; if (s.kind == 1) addPuff(P_STEAM, s.p, {0,-14}, 0.6f, 2, 6, 1, 0.6f); sfx(SX_CLINK, 0.4f); } // your fire melts it in the air
        if (s.kind == 2 && frand() < dt*30) addPuff(P_FIRE, s.p, rndDir()*5, 0.25f, 2.6f, 1, 1, 0.5f); if (gone){ popShot(s); shots[k] = shots.back(); shots.pop_back(); } else k++; }
    for (size_t k = 0; k < warns.size();){ Warn& w = warns[k]; w.t += dt; if (w.t < w.life){ k++; continue; } Warn o = w; warns[k] = warns.back(); warns.pop_back(); if (o.dmg <= 0) continue; float d = len(o.p - G.pos); // no damage = it only shows where something lands
        if (d < o.r + PR*0.6f) hurtPlayer(o.dmg, o.p); rings.push_back({o.p, o.r*0.5f, o.r*1.35f, 5, o.kind == 1 ? Color{170,230,255,255} : Color{255,190,110,255}}); jolt(0.28f); sfx(o.kind == 1 ? SX_CLINK : SX_THUD, 0.9f);
        for (int j = 0; j < 26; j++) if (o.kind == 1) addBit(B_CHIP, o.p + rndDir()*(o.r*frand()), rndDir()*(20 + 60*frand()), 0.5f + 0.4f*frand(), 1.2f, Color{190,234,255,255}); else { addBit(B_CHIP, o.p + rndDir()*o.r, rndDir()*(20 + 60*frand()), 0.4f + 0.4f*frand(), 1, Color{150,130,120,255}); if (o.kind == 2) addPuff(P_FIRE, o.p + rndDir()*(o.r*frand()), rndDir()*40, 0.4f + 0.3f*frand(), 4, 8, 2, 0.5f); } }
}
int mobDamage(Chunk& b, int dmg, int wep){ // called when fire hits a monster. bosses are tough, strong weapons help less against them
    if (b.mob.flash <= 0.02f) b.mob.flash = b.mob.kind < MK_KING ? 1.f : 0.5f; if (b.mob.kind < MK_KING) return dmg; float k = dmg/powf(std::max(1.f, TIER_POWER[std::clamp(wep, 0, 4)]/3000.f), 0.5f); if (b.mob.kind == MK_QUEEN) k *= 0.8f; if (b.mob.kind == MK_KRAKEN) k *= 0.42f; return (int)(k + frand());
}
void hurtMobs(Vector2 p, float r, int dmg){ for (auto& b : G.chunks) if (b.mob.kind && len(b.pos - p) < r + b.rad) for (int i = 0; i < b.w*b.h; i++) if (b.mat[i]){ Vector2 c = cellPos(b, &b, i); if (len(c - p) < r) hurtCell(b, &b, i, dmg, 4, norm(c-p)*60, 0); } }
void killMob(Chunk& b){
    Vector2 p = b.pos; int kind = b.mob.kind, lvl = b.mob.lvl; for (int i = 0; i < b.w*b.h; i++) if (b.mat[i]) destroyCell(b, &b, i, norm(cellPos(b, &b, i) - p)*(60 + 60*frand()), 0);
    int n = MOBS[kind].ember + lvl - 1; for (int k = 0; k < std::min(n, 24); k++) spawnLoot(p + rndDir()*4, R_EMBER, std::max(1, n/24), rndDir()*50); Pot& q = pots[R_EMBER]; q.sum += n; q.idle = 0; q.p = p; q.pop = 1; rings.push_back({p, 3, 20 + b.rad*2, 4, GOO[lvl-1]});
    SV.stat[ST_MOBS]++; sfx(SX_POP, 0.9f); jolt(0.16f); slowT = std::max(slowT, 0.05f); if (kind == MK_IMP) explode(p, 9, 1); if (kind < MK_KING && frand() < 0.05f){ SV.chili++; toastSay("it dropped a chili  (f to eat, heals)", 2); } b.mob.kind = MK_NONE;
}
bool caveSpot(Vector2 p){ int x = (int)p.x, y = (int)p.y; return x > 24 && y > 24 && x < W-24 && y < H-24 && darkAt(p) && !solidAround(p, 8.5f) && ground.mat[y*W+x] != FL_LAVA && glowL[(y/LC)*LW + x/LC] < 330; }
void spawnTick(){ // twice per second
    if (indoor < 0.5f || fight.boss >= 0 || deadT >= 0) return; int lvl = std::clamp(dangerAt(G.pos), 1, 5), n = 0; for (auto& b : G.chunks) n += b.mob.kind != MK_NONE; if (n >= 3 + lvl || frand() > 0.22f + 0.05f*lvl) return;
    for (auto& c : SV.camps) if (len(windowPos({(float)c.x,(float)c.y}) - G.pos) < 80) return;
    for (int k = 0; k < 24; k++){ Vector2 p = G.pos + rndDir()*(105 + 110*frand()); if (!caveSpot(p)) continue; Vector2 d; int far; if (!wayTo(p, d, far)) continue; int f = ground.mat[(int)p.y*W + (int)p.x]; uint32_t r = rnd32()%100; int kind;
        if (f == FL_CAVEHOT) kind = r < 60 ? MK_IMP : MK_BAT; else if (lvl == 5) kind = r < 40 ? MK_EYE : (r < 75 ? MK_FROST : MK_GOLEM); else if (f == FL_CAVEICE || lvl == 4) kind = r < 50 ? MK_FROST : (r < 75 ? MK_GOLEM : MK_SPIDER);
        else if (lvl == 1) kind = r < 62 ? MK_SLIME : MK_BAT; else if (lvl == 2) kind = r < 36 ? MK_SLIME : (r < 60 ? MK_BAT : (r < 84 ? MK_SPIDER : MK_GOLEM)); else kind = r < 24 ? MK_SLIME : (r < 58 ? MK_SPIDER : (r < 84 ? MK_GOLEM : MK_BAT));
        int many = kind == MK_BAT ? 2 : 1; for (int j = 0; j < many; j++) spawnMob(kind, p + rndDir()*(j*8.f), lvl); return; }
}
void bossBrain(Chunk& b, float dt);
void fanFist(Vector2 p){ for (int j = 0; j < 6; j++){ float a = j*1.0472f; shoot(p + Vector2{cosf(a), sinf(a)}*10, Vector2{cosf(a), sinf(a)}*66, 0, 12, 2.6f, 1.2f); } } // stones fly when a fist hits the ground
void stepMobs(float dt){
    glowSpots.clear(); for (auto& b : G.chunks) if (b.mob.kind) glowSpots.push_back({b.pos, b.mob.kind >= MK_KING ? 800 : (b.mob.kind == MK_IMP ? 560 : (b.mob.kind == MK_FROST || b.mob.kind == MK_EYE ? 400 : 260))}); for (auto& b : bombs) glowSpots.push_back({b.p, 700}); for (auto& s : shots) if (s.kind) glowSpots.push_back({s.p, 330});
    if (fight.boss >= 0) for (int k = 0; k < 8; k++) glowSpots.push_back({fight.home + DIR8[k]*62, 760});
    static float flowT = 0, spawnT = 0; flowT += dt; spawnT += dt; if (flowT > 0.16f){ flowT = 0; if (indoor > 0.05f || fight.boss >= 0) flowTick(); } if (spawnT > 0.5f){ spawnT = 0; spawnTick(); }
    for (size_t k = 0; k < G.chunks.size(); k++){ Chunk& b = G.chunks[k]; Mob& m = b.mob; if (!m.kind) continue; const MobInfo& mi = MOBS[m.kind]; m.t += dt; m.cd -= dt; m.flash = std::max(0.f, m.flash - dt*7); Vector2 to = G.pos - b.pos, dir = norm(to); float d = len(to);
        int left = 0; for (uint8_t c : b.mat) left += c != 0; if (left < m.full*0.45f && m.kind < MK_KING){ killMob(b); continue; }
        if (m.kind >= MK_KING){ bossBrain(b, dt); continue; }
        if (d > 360){ for (auto& c : b.mat) c = 0; m.kind = MK_NONE; continue; } if (deadT >= 0) d = 999;
        Vector2 way = dir; int far = 99; bool reach = mi.ghost || wayTo(b.pos, way, far); bool angry = d < 170 && (reach && far < 32 || mi.ghost); bool dark = darkAt(b.pos); if (dark) m.safe = b.pos; else if (!mi.ghost || d > 60){ way = norm(m.safe - b.pos); angry = false; b.vel = b.vel + (way*60 - b.vel)*approach(6, dt); } // back into the dark!
        bool see = angry && d < 150 && canSee(b.pos, G.pos); float sp = mi.speed*(1 + 0.05f*m.lvl), hard = 1 + 0.30f*(m.lvl-1); if (see && far < 6) way = dir; auto steer = [&](Vector2 v, float rate){ b.vel = b.vel + (v - b.vel)*approach(rate, dt); };
        switch (m.kind){
            case MK_SLIME: if (m.cd > 0) steer({0,0}, m.cd < 0.55f ? 9.f : 2.f); else { m.cd = 0.85f + 0.5f*frand(); Vector2 v = angry ? way : rndDir()*0.5f; b.vel = v*sp; m.hop = 1; if (d < 190) sfx(SX_SLIME, 0.35f*(1 - d/200)); } m.hop = std::max(0.f, m.hop - dt*2.4f); break;
            case MK_BAT: if (angry){ Vector2 side = {-way.y, way.x}; steer(way*sp + side*(sinf(m.t*5.5f)*62), 5); if (m.flash > 0.6f && frand() < 0.3f) b.vel = b.vel - dir*30; } else steer(Vector2{cosf(m.t*0.9f), sinf(m.t*1.3f)}*24, 3); break;
            case MK_SPIDER: if (angry){ float go = fmodf(m.t, 1.9f) < 1.3f ? 1.f : 0.05f; if (see && d < 52 && m.cd <= 0){ b.vel = dir*215; m.cd = 1.6f; sfx(SX_SLIME, 0.3f, 6); } else if (m.cd < 1.3f) steer(way*(sp*go), 10); } else steer(Vector2{cosf(m.t*0.7f), sinf(m.t*0.5f)}*12, 4); m.ang += remainderf(atan2f(b.vel.y, b.vel.x) - m.ang, 6.2832f)*approach(len(b.vel) > 8 ? 9.f : 0.f, dt); break;
            case MK_GOLEM: if (angry) steer(way*sp, 4); else steer({0,0}, 3); if (see && d > 34 && m.cd <= 0){ m.cd = 2.3f + frand(); shoot(b.pos + dir*9, dir*(105 + 8*m.lvl) + rndDir()*8, 0, mi.dmg*0.8f*hard, 3); m.hop = 1; sfx(SX_THUD, 0.4f); } m.hop = std::max(0.f, m.hop - dt*3); break;
            case MK_FROST: if (angry){ Vector2 side = {-dir.y, dir.x}; steer((d < 62 ? dir*-1.f : (d > 105 ? way : side*(sinf(m.t*0.8f) > 0 ? 1.f : -1.f)))*sp, 4); if (see && m.cd <= 0){ m.cd = 1.9f - 0.12f*m.lvl; int n = m.lvl >= 4 ? 3 : 1; for (int j = 0; j < n; j++){ float a = atan2f(dir.y, dir.x) + (j - (n-1)/2.f)*0.26f; shoot(b.pos + dir*7, Vector2{cosf(a), sinf(a)}*135, 1, mi.dmg*hard); } sfx(SX_CLINK, 0.35f, 4); } } else steer(Vector2{cosf(m.t), sinf(m.t*0.8f)}*10, 2); break;
            case MK_IMP: if (m.cd > 0.9f || !angry) steer({0,0}, 7); if (angry && m.cd <= 0){ m.cd = 1.5f + 0.5f*frand(); Vector2 side = {-dir.y, dir.x}; b.vel = (d > 80 ? way : side*(frand() < 0.5f ? 1.f : -1.f))*(sp*2); m.hop = 1; if (see){ shoot(b.pos + dir*7, dir*120, 2, mi.dmg*hard); if (m.lvl >= 4) shoot(b.pos + dir*7, norm(dir + side*0.35f)*120, 2, mi.dmg*hard); sfx(SX_WHOOSH, 0.3f); } } m.hop = std::max(0.f, m.hop - dt*2.2f); if (frand() < dt*18) addPuff(P_FIRE, b.pos + rndDir()*5, {0,-12}, 0.35f, 3, 1.5f, 1, 0.4f); break;
            case MK_EYE: if (angry || d < 200){ steer(dir*(d > 70 ? sp : -sp*0.4f), 1.6f); if (d < 150 && m.cd <= 0){ m.cd = 2.1f; for (int j = -1; j <= 1; j++){ float a = atan2f(dir.y, dir.x) + j*0.3f; shoot(b.pos, Vector2{cosf(a), sinf(a)}*88, 3, mi.dmg*0.8f*hard, 2.6f, 3.4f); } sfx(SX_WHOOSH, 0.35f, 6); } } else steer({0,0}, 1); break;
        }
        if (d < b.rad*0.72f + PR) hurtPlayer(mi.dmg*hard, b.pos);
    }
    G.chunks.erase(std::remove_if(G.chunks.begin(), G.chunks.end(), [](Chunk& b){ if (b.mob.kind || b.mob.lvl == 0) return false; if (b.tex.id) UnloadTexture(b.tex); return true; }), G.chunks.end());
}

// ---------------- bosses ----------------
const char* BOSS_NAME[] = {"the slime king", "the frost worm", "the magma heart", "absolute zero", "the spider queen", "the scorpion king", "the kraken", "the fire dragon"}; enum { NBOSS = 8 }; int bossMark(int b){ static int at[NBOSS] = {}; if (!at[0]) for (int k = 0; k < (int)(sizeof MARKS/sizeof *MARKS); k++) if (MARKS[k].kind >= LM_LAIR) at[MARKS[k].kind - LM_LAIR] = k; return at[b]; } // the lair of a boss in MARKS
const int CORE[] = {R_CROWN, R_FROST, R_MAGMA, R_ZERO, R_SILK, R_STING, R_INK, R_SCALE}; const float ARENA = 205; // a ring around the boss. you can only leave it with dashes
Chunk& blobMob(int kind, Vector2 p, int lvl, int w, int h, float hp, uint8_t (*f)(float, float, int, int, Color&)){ // a round monster made by a rule. u,v = -1..1
    Chunk& b = addMob(kind, p, lvl, w, h); for (int y = 0; y < h; y++) for (int x = 0; x < w; x++){ Color c = WHITE; uint8_t m = f((x+0.5f)/w*2-1, (y+0.5f)/h*2-1, x, y, c); if (m){ mobCell(b, y*w+x, m, c, 1); b.hp[y*w+x] = (uint8_t)std::clamp(hp, 1.f, 250.f); } } finishMob(b); return b;
}
void placeAltar(Vector2 c, bool camp){ for (int y = -7; y <= 7; y++) for (int x = -7; x <= 7; x++){ int i = ((int)c.y+y)*W + (int)c.x+x; if (camp){ if (x >= -4 && y >= -4 && x < 4 && y < 4){ int m = tileCell(BL_FIRE, x+4, y+4); if (m){ setCell(i, m); if (emits(m)) glows.push_back(i); markPiece(i); } } } else if (x*x+y*y < 36){ setCell(i, M_ALTAR); glows.push_back(i); } } }
void startFight2(int k, Vector2 p);
void startFight(int k, Vector2 home){
    for (int y = -8; y <= 8; y++) for (int x = -8; x <= 8; x++){ int i = ((int)home.y+y)*W + (int)home.x+x; if (G.map.mat[i] == M_ALTAR) clearCell(G.map, i); } for (auto& b : G.chunks) if (b.mob.kind && b.mob.kind < MK_KING) killMob(b);
    fight = Fight(); fightHits = 0; fight.boss = k; fight.home = home; fight.title = 3.4f; shots.clear(); warns.clear(); jolt(1); sfx(SX_ROAR); rings.push_back({home, 5, 120, 10, Color{190,120,255,255}}); Vector2 p = home;
    if (k == 0) blobMob(MK_KING, p, 1, 46, 40, 210, [](float u, float v, int x, int y, Color& c) -> uint8_t { if (y < 10){ bool crown = y >= 2 && x >= 13 && x < 33 && (y >= 7 || (x-13)%7 < 2 + (y-2)/2 - ((x-13)%7 > 4 ? 0 : 0)); if (crown){ c = y >= 7 && (x-13)%5 == 2 ? Color{230,60,80,255} : Color{255,212,70,255}; return M_GOO; } } float vv = (y-24)/15.f; if (u*u*1.02f + vv*vv > 1) return 0; c = vv > 0.55f ? Color{52,150,66,255} : Color{96,212,92,255}; if (u < -0.35f && vv < -0.45f && u*u + vv*vv > 0.42f) c = {190,250,170,255};
        for (int e = 0; e < 2; e++){ int ex = e ? 29 : 13; if (x >= ex && x < ex+5 && y >= 19 && y < 26) c = x < ex+2 && y < 22 ? WHITE : Color{20,34,30,255}; } if (y >= 30 && y < 32 && x >= 18 && x < 29) c = {24,60,36,255}; return M_GOO; });
    if (k == 1){ auto plate = [](float u, float v, int x, int y, Color& c) -> uint8_t { float r = u*u+v*v; if (r > 1) return 0; c = r > 0.68f ? Color{90,150,210,255} : ((x+y)%5 == 0 ? Color{230,248,255,255} : Color{150,212,246,255}); return M_FROST; };
        blobMob(MK_WORM, p, 4, 25, 25, 210, [](float u, float v, int x, int y, Color& c) -> uint8_t { float r = u*u+v*v; if (r > 1) return 0; c = r > 0.74f ? Color{70,120,190,255} : Color{170,226,250,255}; if (u > 0.05f && u < 0.45f && fabsf(fabsf(v)-0.45f) < 0.17f) c = {255,70,60,255}; if (u > 0.6f) c = (y%4 < 2) ? Color{250,252,255,255} : Color{40,50,90,255}; return M_FROST; });
        for (int j = 0; j < 9; j++){ int s = 20 - j; Chunk& b = blobMob(MK_TAIL, p - Vector2{12.f + j*13, 0}, 4, s, s, 150, plate); b.mob.part = j+1; } }
    if (k == 2){ blobMob(MK_HEART, p, 4, 45, 42, 190, [](float u, float v, int x, int y, Color& c) -> uint8_t { float a = u*1.18f, b = -v*1.12f + 0.16f, q = a*a + b*b - 0.62f; if (q*q*q - a*a*b*b*b*0.95f > 0) return 0; float n = vnoise(x*0.28f, y*0.28f, 77); bool crack = fabsf(n-0.5f) < 0.07f; float edge = q; if (crack || edge > -0.1f && n > 0.6f){ c = {255,190,70,255}; return M_MAGMA; } c = n > 0.5f ? Color{190,46,30,255} : Color{150,32,28,255}; for (int e = 0; e < 2; e++) if (fabsf(u - (e ? 0.36f : -0.36f)) < 0.12f && fabsf(v+0.22f) < 0.09f) c = {255,240,160,255}; return M_MAGMA; });
        for (int j = 0; j < 2; j++){ Chunk& b = blobMob(MK_FIST, p + Vector2{j ? 60.f : -60.f, 20}, 4, 23, 23, 200, [](float u, float v, int x, int y, Color& c) -> uint8_t { if (powf(fabsf(u),3) + powf(fabsf(v),3) > 1) return 0; float n = vnoise(x*0.35f, y*0.35f, 78); c = fabsf(n-0.5f) < 0.08f ? Color{255,150,50,255} : (y%6 == 0 ? Color{40,34,42,255} : Color{74,62,72,255}); return M_BASALT; }); b.mob.part = j; } }
    if (k > 3) startFight2(k, p);
    if (k == 3){ blobMob(MK_ZERO, p, 5, 61, 61, 250, [](float u, float v, int x, int y, Color& c) -> uint8_t { float r = sqrtf(u*u+v*v), a = atan2f(v,u); if (r > 0.86f + 0.13f*cosf(a*8)) return 0; if (r > 0.78f){ c = {40,60,130,255}; return M_VOID; } if (r > 0.62f){ c = ((int)((a+3.2f)*8))%2 ? Color{120,180,240,255} : Color{84,130,210,255}; return M_VOID; } if (r > 0.34f){ c = Color{236,246,255,255}; if (r < 0.40f) c = {150,200,250,255}; return M_VOID; } c = r > 0.17f ? Color{70,40,190,255} : Color{10,6,30,255}; if (u < -0.06f && u > -0.2f && v < -0.06f && v > -0.2f) c = WHITE; return M_VOID; });
        for (int j = 0; j < 6; j++){ Chunk& b = blobMob(MK_SHARD, p, 5, 15, 21, 235, [](float u, float v, int x, int y, Color& c) -> uint8_t { if (fabsf(u) + fabsf(v) > 1.02f) return 0; c = u < 0 ? Color{70,96,190,255} : Color{38,52,120,255}; if (fabsf(u) < 0.14f) c = {150,190,255,255}; return M_BLACKICE; }); b.mob.part = j; } }
}
void startFight2(int k, Vector2 p){ // the four newer bosses
    if (k == 4) blobMob(MK_QUEEN, p, 3, 67, 53, 230, [](float u, float v, int x, int y, Color& c) -> uint8_t { const float X = x - 33.f, Y = y - 26.f; // a fat body, a head and eight legs
        float body = (X*X)/196.f + (Y+7)*(Y+7)/225.f, head = X*X/64.f + (Y-12)*(Y-12)/49.f; if (head < 1){ c = {92,58,96,255}; for (int e = 0; e < 4; e++){ float ex = (e < 2 ? 2.f : 5.f)*(e&1 ? 1 : -1), ey = e < 2 ? 14.f : 11.f; if (fabsf(X - ex) < 1.4f && fabsf(Y - ey) < 1.4f) c = {255,60,70,255}; } if (Y > 16 && fabsf(fabsf(X) - 3) < 1.2f) c = {236,230,220,255}; return M_BONE; }
        if (body < 1){ c = body > 0.8f ? Color{44,28,54,255} : Color{70,42,82,255}; if (fabsf(X) < 5.5f - fabsf(Y+8)*0.75f || (fabsf(Y+8) > 3 && fabsf(X) < (fabsf(Y+8) - 3)*0.8f && fabsf(Y+8) < 9)) c = {236,60,92,255}; return M_BONE; }
        for (int l = 0; l < 4; l++){ float ax = fabsf(X), knee = -9.f + l*6.f, foot = -22.f + l*15.f, d = ax < 20 ? fabsf(Y - (knee + (ax - 8)*(foot*0.62f - knee)/12.f)) : fabsf(Y - (foot*0.62f + (ax - 20)*(foot - foot*0.62f)/12.f)); if (ax > 7 && ax < 33 && d < (ax < 20 ? 1.7f : 1.2f)){ c = ((int)ax/5)%2 ? Color{112,72,120,255} : Color{58,36,68,255}; return M_BONE; } } return 0; });
    if (k == 5){ blobMob(MK_SCORP, p, 4, 45, 63, 220, [](float u, float v, int x, int y, Color& c) -> uint8_t { const float X = x - 22.f, Y = y - 31.f; // body below, the tail bends over it
        auto shell = [&](float r){ c = r > 0.78f ? Color{120,62,20,255} : ((y/4)%2 ? Color{226,152,54,255} : Color{198,118,38,255}); return (uint8_t)M_BONE; }; float b = X*X/144.f + (Y-10)*(Y-10)/196.f; if (b < 1){ shell(b); for (int e = -1; e <= 1; e += 2) if (fabsf(X - e*4) < 1.7f && fabsf(Y - 18) < 1.7f) c = {255,40,50,255}; if (Y > 0 && Y < 3 && fabsf(X) < 6) c = {255,214,90,255}; return M_BONE; }
        for (int j = 0; j < 6; j++){ float tx = 10*sinf(j*0.62f), ty = -4.f - j*5.0f, r = 5.2f - j*0.45f, q = ((X-tx)*(X-tx) + (Y-ty)*(Y-ty))/(r*r); if (q < 1) return shell(q); } { float q = ((X-3)*(X-3) + (Y+28)*(Y+28))/16.f; if (q < 1){ c = {255,214,70,255}; return M_BONE; } if (fabsf(X + 2) < 2 && fabsf(Y + 25) < 1.6f){ c = {255,250,210,255}; return M_BONE; } }
        for (int l = 0; l < 3; l++) if (fabsf(X) > 10 && fabsf(X) < 21 && fabsf(Y - (3 + l*7 + (fabsf(X)-10)*0.35f)) < 1.3f){ c = {150,84,28,255}; return M_BONE; } return 0; });
        for (int j = 0; j < 2; j++){ Chunk& b = blobMob(MK_CLAW, p + Vector2{j ? 40.f : -40.f, 30}, 4, 25, 21, 210, [](float u, float v, int x, int y, Color& c) -> uint8_t { float r = u*u + v*v; if (r > 1 || (u > 0.05f && fabsf(v) < 0.16f + (u > 0.5f ? 0.14f : 0))) return 0; c = r > 0.74f ? Color{120,62,20,255} : (u > 0.35f ? Color{255,206,96,255} : Color{214,136,46,255}); return M_BONE; }); b.mob.part = j; } }
    if (k == 6){ blobMob(MK_KRAKEN, p, 4, 51, 57, 240, [](float u, float v, int x, int y, Color& c) -> uint8_t { float w = v < 0.1f ? 1 : 1 - (v - 0.1f)*0.35f, a = u/w, r = a*a + (v < 0.2f ? (v-0.2f)*(v-0.2f)/1.44f : (v-0.2f)*(v-0.2f)/0.64f); if (r > 1) return 0; if (v > 0.72f && fmodf(u*5 + 20, 1.f) < 0.25f) return 0; c = r > 0.8f ? Color{96,24,70,255} : Color{176,52,104,255}; if (hash32(x/4*31 + y/4*77)%9 == 0 && v < -0.05f) c = {226,96,140,255};
        for (int e = -1; e <= 1; e += 2){ float ex = u - e*0.42f, ey = v - 0.28f, q = ex*ex/0.036f + ey*ey/0.03f; if (q < 1) c = q > 0.7f ? Color{60,10,40,255} : (fabsf(ex) < 0.06f ? Color{20,10,30,255} : Color{255,222,90,255}); } return M_FROST; });
        for (int j = 0; j < 6; j++){ Chunk& b = blobMob(MK_ARM, p, 4, 45, 15, 190, [](float u, float v, int x, int y, Color& c) -> uint8_t { float half = 0.95f - 0.6f*(u*0.5f + 0.5f), bend = 0.25f*sinf(u*4); if (fabsf(v - bend) > half) return 0; c = v - bend > half*0.35f ? (x%5 < 3 ? Color{255,190,206,255} : Color{214,110,150,255}) : (v - bend < -half*0.7f ? Color{96,24,70,255} : Color{176,52,104,255}); return M_FROST; }); b.mob.part = j; } }
    if (k == 7){ blobMob(MK_DRAGON, p, 5, 53, 61, 250, [](float u, float v, int x, int y, Color& c) -> uint8_t { const float X = x - 26.f, Y = fabsf(y - 30.f); // looks to the right: head, horns and two wings
        float h = (X-12)*(X-12)/121.f + Y*Y/64.f, snout = (X-21)*(X-21)/30.f + Y*Y/20.f; if (h < 1 || snout < 1){ c = std::min(h, snout) > 0.76f ? Color{110,16,20,255} : (((int)X + (int)Y)%4 == 0 ? Color{255,112,60,255} : Color{212,40,34,255}); if (fabsf(X-15) < 1.8f && fabsf(Y-4) < 1.5f) c = {255,240,110,255}; if (X > 22 && fabsf(Y-2) < 0.8f) c = {60,8,12,255}; if (X < 6 && Y < 1.5f) c = {255,196,70,255}; return M_MAGMA; }
        if (X > -2 && X < 9 && fabsf(Y - (9 + (6-X)*0.45f)) < 1.6f){ c = {255,226,150,255}; return M_MAGMA; } float wing = 29 - fabsf(X+8)*0.35f; if (Y > 4 && Y < wing && X > -24 + (Y-4)*0.35f && X < 1 - (Y-4)*0.55f + 5*sinf(Y*0.25f)){ bool bone = fabsf(fmodf(X + Y*0.5f + 60, 9.f) - 4) < 0.8f || Y > wing - 2; c = bone ? Color{120,18,22,255} : Color{255,130,50,255}; return M_MAGMA; } return 0; });
        auto plate = [](float u, float v, int x, int y, Color& c) -> uint8_t { float r = u*u+v*v; if (r > 1) return 0; c = r > 0.70f ? Color{120,18,22,255} : (fabsf(v) < 0.16f ? Color{255,196,70,255} : ((x+y)%5 == 0 ? Color{255,120,60,255} : Color{204,40,34,255})); return M_MAGMA; };
        for (int j = 0; j < 10; j++){ int s = 21 - j; Chunk& b = blobMob(MK_TAIL, p - Vector2{12.f + j*13, 0}, 5, s, s, 200, plate); b.mob.part = j+1; } }
}
void netWin(int boss, Vector2 at);
void endFight(bool won){
    int k = fight.boss; if (k < 0) return; Vector2 home = fight.home; for (auto& b : G.chunks) if (b.mob.kind >= MK_KING){ if (won) killMob(b); else { for (auto& c : b.mat) c = 0; b.mob.kind = MK_NONE; } } shots.clear(); warns.clear(); altarHeat[k] = 0;
    if (!won){ fight = Fight(); placeAltar(home, false); toastSay(std::string(BOSS_NAME[k]) + " went back to sleep", 2.5f); return; }
    netWin(k, home); if (!fightHits) cleanWin = true; SV.bosses |= 1u<<k; SV.res[CORE[k]]++; chipPulse[CORE[k]] = 1; openChest(home, k == 0 ? 2 : (k == 3 || k == 7 ? 5 : (k == 4 ? 3 : 4)), true); placeAltar(home, true); { Vector2 e = earthPos(home); SV.camps.push_back({(int)e.x, (int)e.y}); SV.home = (int)SV.camps.size()-1; }
    for (auto& b : G.chunks) if (b.mob.kind) killMob(b); safeT = 3; fight = Fight(); fight.win = 0; fight.step = k; fight.home = home; SV.hp = maxHp(); slowT = 1.5f; jolt(1); sfx(SX_BOOM); sfx(SX_WIN); A.happy = 4; for (int j = 0; j < 4; j++) rings.push_back({home, 4.f + j*8, 100.f + j*60, 10, j%2 ? Color{255,240,200,255} : RES[CORE[k]].col}); saveGame();
}
void bossBrain(Chunk& b, float dt){
    Mob& m = b.mob; Vector2 to = G.pos - b.pos, dir = norm(to); float d = len(to), power = 1.5f - fight.shown*0.5f; const MobInfo& mi = MOBS[m.kind]; if (deadT >= 0) d = 999; bool calm = fight.t < 1.6f;
    auto crush = [&](){ int n = 0; noLoot = true; for (auto& e : b.edge){ Vector2 p = toWorld(b, e.x, e.y); int x = (int)p.x, y = (int)p.y; if (solidW(x, y) && MATS[G.map.mat[y*W+x]].tier < 9){ destroyCell(G.map, nullptr, y*W+x, norm(p - b.pos)*50, 0); n++; } } noLoot = false; if (n > 5) jolt(0.12f); };
    auto fan = [&](int n, float speed, int kind, float turn){ for (int j = 0; j < n; j++){ float a = turn + j*6.2832f/n; shoot(b.pos + Vector2{cosf(a), sinf(a)}*(b.rad*0.7f), Vector2{cosf(a), sinf(a)}*speed, kind, mi.dmg*0.6f, 2.8f, 3.2f); } sfx(SX_WHOOSH, 0.6f); };
    switch (m.kind){
        case MK_KING: // jumps on you. the landing makes a shock, and he spits goo
            if (m.hop > 0){ m.hop -= dt; crush(); if (m.hop <= 0){ b.vel = {0,0}; warns.push_back({b.pos + Vector2{0,8}, 36, 0, 0.01f, mi.dmg, 0}); m.step++; m.cd = calm ? 1.2f : 0.75f/power; if (m.step%3 == 0) fan(10 + (int)(6*(power-1)*2), 80, 4, frand()); int small = 0; for (auto& o : G.chunks) small += o.mob.kind == MK_SLIME; if (m.step%2 == 0 && small < 5 && fight.shown < 0.75f){ Vector2 p = b.pos + rndDir()*34; if (!solidAround(p, 7)) { m.spawn = MK_SLIME; m.safe = p; } } } }
            else { b.vel = b.vel*expf(-9*dt); if (m.cd <= 0 && !calm){ float t = 0.62f; Vector2 go = d < 150 ? to + G.vel*0.25f : fight.home - b.pos; float l = std::min(len(go), 95.f); b.vel = norm(go)*(l/t*1.18f); m.hop = t; warns.push_back({b.pos + b.vel*t + Vector2{0,8}, 36, 0, t, 0, 0}); sfx(SX_SLIME, 0.9f, -8); } } break;
        case MK_WORM: { // swims through the rock, bites and spits ice
            float want = atan2f(dir.y, dir.x) + sinf(m.t*2.1f)*0.75f, turn = remainderf(want - m.ang, 6.2832f); if (calm) turn = 0.6f; m.ang += std::clamp(turn, -1.f, 1.f)*(2.6f*power)*dt; float sp = mi.speed*power*(m.cd < 0.5f && m.cd > 0 ? 1.9f : 1); b.vel = b.vel + (Vector2{cosf(m.ang), sinf(m.ang)}*sp - b.vel)*approach(7, dt); crush();
            if (m.cd <= 0 && !calm){ m.cd = 3.4f/power; m.step++; if (m.step%2) fan(9, 96, 1, m.ang); else for (int j = 0; j < 5; j++) warns.push_back({G.pos + rndDir()*(j*22.f) + G.vel*0.3f, 15, -0.12f*j, 0.9f, 16, 1}); }
            if (fight.path.empty() || len(fight.path.front() - b.pos) > 2) fight.path.insert(fight.path.begin(), b.pos); if (fight.path.size() > 120) fight.path.pop_back(); } break;
        case MK_TAIL: { size_t at = (size_t)(5 + m.part*6.2f); if (!fight.path.empty()){ Vector2 p = fight.path[std::min(at, fight.path.size()-1)], v = p - b.pos; m.ang = atan2f(v.y, v.x); b.vel = {0,0}; b.pos = b.pos + v*approach(18, dt); } int left = 0; for (uint8_t c : b.mat) left += c != 0; if (left < m.full*0.4f){ killMob(b); return; } } break;
        case MK_HEART: { b.vel = (fight.home - b.pos)*3; float beat = fmodf(m.t*power, 1.f); m.hop = beat < 0.25f ? 1 - beat*4 : 0; if (m.cd <= 0 && !calm){ m.cd = 1.55f/power; m.step++; fan(fight.shown < 0.5f ? 14 : 10, 70, 2, m.step*0.31f); if (m.step%5 == 0) for (int j = 0; j < 4; j++) warns.push_back({G.pos + rndDir()*(16.f*j), 17, -0.15f*j, 1, 18, 2}); } if (frand() < dt*30) addPuff(P_FIRE, b.pos + rndDir()*16, {0,-18}, 0.5f, 4, 2, 1, 0.4f); } break;
        case MK_FIST: { float wait = 2.9f/power; if (m.hop > 0){ m.hop -= dt; if (m.hop <= 0){ warns.push_back({b.pos, 24, 0, 0.01f, mi.dmg, 0}); b.vel = {0,0}; m.cd = wait; fanFist(b.pos); } } else if (m.cd <= 0 && !calm && m.part == (fight.step&1)){ fight.step++; m.hop = 0.5f; m.safe = G.pos + G.vel*0.3f; warns.push_back({m.safe, 24, 0, 0.5f, 0, 2}); b.vel = (m.safe - b.pos)*(1/0.5f); sfx(SX_WHOOSH, 0.7f, -6); }
            else { float a = fight.t*0.7f + m.part*3.1416f; Vector2 o = fight.home + Vector2{cosf(a)*50, sinf(a)*36}; b.vel = b.vel + ((o - b.pos)*2.6f - b.vel)*approach(5, dt); } int left = 0; for (uint8_t c : b.mat) left += c != 0; if (left < m.full*0.4f){ killMob(b); return; } } break;
        case MK_ZERO: { Vector2 o = fight.home + Vector2{cosf(fight.t*0.31f)*40, sinf(fight.t*0.47f)*30}; b.vel = b.vel + ((o - b.pos)*1.2f - b.vel)*approach(2, dt); int phase = fight.shown > 0.66f ? 0 : (fight.shown > 0.33f ? 1 : 2);
            if (!calm && m.cd <= 0){ m.step++; if (phase == 0){ m.cd = 0.16f; float a = m.step*0.37f; for (int j = 0; j < 2; j++) shoot(b.pos + Vector2{cosf(a+j*3.1416f), sinf(a+j*3.1416f)}*24, Vector2{cosf(a+j*3.1416f), sinf(a+j*3.1416f)}*78, 1, 11, 2.8f, 3.4f); if (m.step%26 == 0) m.cd = 1.6f; }
                else if (phase == 1){ m.cd = 1.25f; for (int j = 0; j < 5; j++) warns.push_back({G.pos + rndDir()*(j*24.f) + G.vel*0.35f, 19, -0.1f*j, 1, 17, 1}); if (m.step%3 == 0) fan(16, 84, 3, frand()); if (m.step%6 == 0){ m.spawn = MK_EYE; m.safe = b.pos + rndDir()*50; } }
                else { m.cd = 0.55f; fan(12, 92, m.step%2 ? 1 : 3, m.step*0.21f); if (m.step%3 == 0) warns.push_back({G.pos + G.vel*0.4f, 24, 0, 0.8f, 18, 1}); } } } break;
        case MK_SHARD: { Chunk* z = findMob(MK_ZERO); Vector2 c = z ? z->pos : fight.home; float a = fight.t*0.9f + m.part*1.0472f, r = 48 + 12*sinf(fight.t*0.8f); Vector2 o = c + Vector2{cosf(a), sinf(a)}*r; m.ang = a + 1.5708f; b.vel = {0,0}; b.pos = b.pos + (o - b.pos)*approach(9, dt); int left = 0; for (uint8_t q : b.mat) left += q != 0; if (left < m.full*0.4f){ killMob(b); return; } } break;
    }
    auto gone = [&](){ int left = 0; for (uint8_t c : b.mat) left += c != 0; if (left >= m.full*0.4f) return false; killMob(b); return true; };
    switch (m.kind){ default: break;
        case MK_QUEEN: { // walks around you, spits webs, jumps and calls her children
            Vector2 side = {-dir.y, dir.x}; if (m.hop > 0){ m.hop -= dt; crush(); if (m.hop <= 0){ b.vel = {0,0}; warns.push_back({b.pos, 34, 0, 0.01f, mi.dmg, 0}); m.cd = 0.8f/power; } break; }
            Vector2 want = d > 105 ? dir : (d < 60 ? dir*-1.f : side*(sinf(m.t*0.6f) > 0 ? 1.f : -1.f)); if (len(b.pos - fight.home) > 120) want = norm(fight.home - b.pos); b.vel = b.vel + (want*(calm ? 0 : mi.speed*power) - b.vel)*approach(4, dt); if (len(b.vel) > 20) crush();
            if (!calm && m.cd <= 0){ m.step++; m.cd = 1.15f/power; if (m.step%5 == 0 && d < 190){ float t = 0.6f; Vector2 go = to + G.vel*0.3f; b.vel = go*(1/t); m.hop = t; warns.push_back({b.pos + go, 34, 0, t, 0, 0}); sfx(SX_WHOOSH, 0.8f, -6); break; }
                if (m.step%4 == 3){ int small = 0; for (auto& o : G.chunks) small += o.mob.kind == MK_SPIDER; if (small < 5){ Vector2 q = b.pos + rndDir()*40; if (!solidAround(q, 7)){ m.spawn = MK_SPIDER; m.safe = q; } } }
                int n = fight.shown < 0.5f ? 7 : 5; float a0 = atan2f(dir.y, dir.x); for (int j = 0; j < n; j++){ float a = a0 + (j - (n-1)/2.f)*0.21f; shoot(b.pos + Vector2{cosf(a), sinf(a)}*18, Vector2{cosf(a), sinf(a)}*98, 5, 8, 2.8f, 2.6f); } if (m.step%6 == 0) fan(14, 72, 4, frand()); sfx(SX_SLIME, 0.7f, 5); } } break;
        case MK_SCORP: { // the claws grab, the sting comes from above
            Vector2 want = d > 62 ? dir : Vector2{0,0}; if (len(b.pos - fight.home) > 130) want = norm(fight.home - b.pos); float rush = fmodf(m.t, 6.5f) > 5.4f ? 2.6f : 1.f; b.vel = b.vel + (want*(calm ? 0 : mi.speed*power*0.55f*rush) - b.vel)*approach(4, dt); if (len(b.vel) > 20) crush(); m.ang = 0.08f*sinf(m.t*3);
            if (!calm && m.cd <= 0){ m.step++; m.cd = 1.5f/power; int n = 1 + (fight.shown < 0.6f) + (fight.shown < 0.3f); for (int j = 0; j < n; j++) warns.push_back({G.pos + G.vel*(0.35f + 0.2f*j) + rndDir()*(j*18.f), 14, -0.16f*j, 0.7f, 22, 2}); sfx(SX_WHOOSH, 0.6f, 4); if (m.step%3 == 0){ float a0 = atan2f(dir.y, dir.x); for (int j = -3; j <= 3; j++){ float a = a0 + j*0.17f; shoot(b.pos - Vector2{0,26}, Vector2{cosf(a), sinf(a)}*(104 + 5*abs(j)), 4, 12, 2.6f, 2.6f); } } if (m.step%7 == 0) fan(18, 66, 0, frand()); } } break;
        case MK_CLAW: { Chunk* z = findMob(MK_SCORP); Vector2 c = z ? z->pos : fight.home; if (m.hop > 0){ m.hop -= dt; if (m.hop <= 0){ warns.push_back({b.pos, 20, 0, 0.01f, mi.dmg, 0}); m.cd = 2.2f/power; b.vel = {0,0}; } } else if (m.cd <= 0 && !calm && d < 120){ m.hop = 0.42f; m.safe = G.pos + G.vel*0.25f; warns.push_back({m.safe, 20, 0, 0.42f, 0, 2}); b.vel = (m.safe - b.pos)*(1/0.42f); sfx(SX_WHOOSH, 0.6f, -2); }
            else { Vector2 q = c + dir*30 + Vector2{-dir.y, dir.x}*((m.part ? 26.f : -26.f) + 5*sinf(m.t*3)); b.vel = b.vel + ((q - b.pos)*6 - b.vel)*approach(8, dt); } m.ang += remainderf(atan2f(dir.y, dir.x) - m.ang, 6.2832f)*approach(9, dt); if (gone()) return; } break;
        case MK_KRAKEN: { Vector2 o = fight.home + Vector2{cosf(fight.t*0.4f)*34, sinf(fight.t*0.55f)*24}; b.vel = b.vel + ((o - b.pos)*1.4f - b.vel)*approach(2, dt);
            if (!calm && m.cd <= 0){ m.step++; m.cd = 1.7f/power; if (m.step%4 == 0) for (int j = 0; j < 6; j++) warns.push_back({fight.home + rndDir()*(30 + 120*frand()), 20, -0.12f*j, 1.1f, 18, 1}); else if (m.step%4 == 2) for (int q = 0; q < 3; q++) for (int j = 0; j < 9; j++){ float a = j*0.6981f + q*0.23f + m.step; shoot(b.pos + Vector2{cosf(a), sinf(a)}*20, Vector2{cosf(a), sinf(a)}*(58.f + q*22), 6, 13, 3, 3.6f); } else { float a0 = atan2f(dir.y, dir.x); for (int j = -2; j <= 2; j++) shoot(b.pos + dir*20, Vector2{cosf(a0 + j*0.24f), sinf(a0 + j*0.24f)}*112, 6, 13, 3.4f, 3); } sfx(SX_SLIME, 0.8f, -6); } } break;
        case MK_ARM: { Chunk* z = findMob(MK_KRAKEN); Vector2 c = z ? z->pos : fight.home; float a = fight.t*0.45f + m.part*1.0472f; const bool hit = m.hop > 0; if (hit){ m.hop -= dt; if (m.hop <= 0){ for (int j = 0; j < 3; j++) warns.push_back({b.pos + Vector2{cosf(m.ang), sinf(m.ang)}*(j*15.f - 15), 13, 0, 0.01f, mi.dmg, 0}); m.cd = 3.4f/power + frand(); } }
            else if (m.cd <= 0 && !calm && d < 130 && (fight.step = fight.step + 1)%3 == 0){ m.hop = 0.55f; m.safe = c + norm(G.pos - c)*std::min(120.f, len(G.pos - c)); Vector2 dd = norm(G.pos - c); for (int j = 0; j < 3; j++) warns.push_back({m.safe + dd*(j*15.f - 15), 13, 0, 0.55f, 0, 2}); } else if (m.cd <= 0) m.cd = 0.4f;
            Vector2 q = m.hop > 0 ? m.safe : c + Vector2{cosf(a), sinf(a)}*(40 + 7*sinf(m.t*2 + m.part)); b.vel = {0,0}; b.pos = b.pos + (q - b.pos)*approach(m.hop > 0 ? 8.f : 5.f, dt); float w = m.hop > 0 ? atan2f(m.safe.y - c.y, m.safe.x - c.x) : a + 0.3f*sinf(m.t*2.4f); m.ang += remainderf(w - m.ang, 6.2832f)*approach(10, dt); if (gone()) return; } break;
        case MK_DRAGON: { // flies in big circles, breathes fire and dives
            const bool dive = m.step%4 == 3, breath = m.step%4 == 1; float want = atan2f(dir.y, dir.x) + (dive ? 0.f : sinf(m.t*1.3f)*0.9f); if (len(b.pos - fight.home) > 175) want = atan2f(fight.home.y - b.pos.y, fight.home.x - b.pos.x); m.ang += std::clamp(remainderf(want - m.ang, 6.2832f), -1.f, 1.f)*(calm ? 0.8f : (dive ? 3.0f : 2.3f)*power)*dt; float sp = mi.speed*power*(dive ? 1.75f : breath ? 0.6f : 1.f); b.vel = b.vel + (Vector2{cosf(m.ang), sinf(m.ang)}*sp - b.vel)*approach(6, dt); crush();
            if (breath && !calm && (int)(m.t*14) != (int)((m.t - dt)*14)){ float a = m.ang + 0.38f*sinf(m.t*7); shoot(b.pos + Vector2{cosf(m.ang), sinf(m.ang)}*24, Vector2{cosf(a), sinf(a)}*(125 + 20*frand()) + b.vel*0.3f, 2, 13, 3, 1.5f); if (frand() < 0.3f) sfx(SX_WHOOSH, 0.35f, -3); }
            if (m.cd <= 0 && !calm){ m.step++; m.cd = (m.step%4 == 1 ? 1.9f : 1.7f)/power; if (m.step%4 == 2) for (int j = 0; j < 7; j++) warns.push_back({G.pos + rndDir()*(j*22.f) + G.vel*0.3f, 17, -0.13f*j, 1, 20, 2}); if (m.step%4 == 0) fan(16, 88, 2, frand()); if (m.step%4 == 3) sfx(SX_ROAR, 0.7f, 5); }
            if (fight.path.empty() || len(fight.path.front() - b.pos) > 2) fight.path.insert(fight.path.begin(), b.pos); if (fight.path.size() > 130) fight.path.pop_back(); if (frand() < dt*26) addPuff(P_FIRE, b.pos + rndDir()*14, {0,-14}, 0.5f, 4, 2, 1, 0.4f); } break; }
    if (m.kind == MK_QUEEN && m.hop > 0.12f) return;
    if (d < b.rad*(m.kind == MK_DRAGON || m.kind == MK_ARM || m.kind == MK_QUEEN ? 0.5f : 0.74f) + PR && !(m.kind == MK_KING && m.hop > 0.15f)) hurtPlayer(mi.dmg, b.pos);
}
void stepFight(float dt){
    // light an altar to wake its boss
    if (fight.boss < 0){ if (fight.win >= 0){ fight.win += dt; if (fight.win > 9) fight.win = -1; }
        for (int k = 0; k < NBOSS && !planet; k++){ const Spot2& s = MARKS[bossMark(k)]; Vector2 p = windowPos(lonlat(s.lon, s.lat)); bool hit = altarHit >= 0 && len(p - G.pos) < 200; altarHeat[k] = std::max(0.f, altarHeat[k] + (hit ? dt*0.75f : -dt*0.4f)); if (hit && frand() < dt*40) addBit(B_SPARK, p + rndDir()*6, rndDir()*(30 + 90*altarHeat[k]), 0.5f, 0.8f, Color{200,130,255,255}, 0); if (hit) jolt(dt*1.6f*altarHeat[k]); if (altarHeat[k] >= 1 && p.x > 60 && p.y > 60 && p.x < W-60 && p.y < H-60){ altarHeat[k] = 0; startFight(k, p); } }
        altarHit = -1; return; }
    fight.t += dt; fight.title -= dt; altarHit = -1; { Vector2 o = G.pos - fight.home; float d = len(o); if (d > ARENA && dashT <= 0){ Vector2 n = o*(1/d); G.vel = G.vel - n*(std::max(0.f, dot(G.vel, n))*approach(10, dt) + (d-ARENA)*60*dt); } }
    double now = 0, full = 0; bool alive = false; for (auto& b : G.chunks) if (b.mob.kind >= MK_KING && b.mob.kind != MK_FIST && b.mob.kind != MK_SHARD && b.mob.kind != MK_CLAW && b.mob.kind != MK_ARM){ double s = 0; for (uint8_t h : b.hp) s += h; now += s; if (b.mob.kind != MK_TAIL) alive = true; } full = fight.a; if (full <= 0) fight.a = (float)now; else { float v = (float)((now/full - 0.42)/0.58); fight.shown += (clamp01(v) - fight.shown)*approach(8, dt); if (v <= 0 || !alive){ endFight(true); return; } }
    int make = 0; Vector2 at{0,0}; for (auto& b : G.chunks) if (b.mob.spawn){ make = b.mob.spawn; at = b.mob.safe; b.mob.spawn = 0; } if (make) spawnMob(make, at, make == MK_EYE ? 4 : (make == MK_SPIDER ? 2 : 1));
    if (deadT > 1.2f || len(G.pos - fight.home) > 300) endFight(false);
}
void resetFight(){ fight = Fight(); webT = 0; shots.clear(); warns.clear(); for (float& h : altarHeat) h = 0; altarHit = -1; }


// ---------------- survival shaders ----------------
const char* EARTH_HEAD = R"(
uniform sampler2D skyTex; uniform sampler2D lightTex; uniform vec2 res; uniform vec4 cam; uniform vec3 day; uniform vec4 lamp; uniform vec2 org; uniform float time;
float h21(vec2 p){ p = fract(p*vec2(0.1231, 0.2917)); p += dot(p, p.yx+19.19); return fract((p.x+p.y)*p.x*7.13); }
float vn(vec2 p){ vec2 i = floor(p), f = fract(p); f = f*f*(3.0-2.0*f); return mix(mix(h21(i), h21(i+vec2(1,0)), f.x), mix(h21(i+vec2(0,1)), h21(i+vec2(1,1)), f.x), f.y); }
vec2 place(){ return floor(vec2(cam.x + gl_FragCoord.x*cam.z, cam.y - gl_FragCoord.y*cam.z)) + 0.5; } // which pixel of the window is here
vec3 shine(vec2 c){ // how much light falls on it. r = daylight, g = can the lamp of the player reach it, b = lamps, lava and glowing things
    vec3 l = texture(skyTex, c/1024.0).rgb; vec2 g = c + org; float cloud = 1.0 - 0.20*smoothstep(0.50, 0.68, vn(g*0.0056 + vec2(time*0.020, time*0.007))*0.7 + vn(g*0.019 + vec2(time*0.034, 0.0))*0.3); // shadows of clouds
    float k = clamp(1.0 - distance(c, lamp.xy)/lamp.z, 0.0, 1.0); k = k*k*(3.0-2.0*k)*smoothstep(0.04, 0.34, l.g)*lamp.w;
    vec3 fire = texture(lightTex, gl_FragCoord.xy/res).rgb; fire = fire/(1.0 + fire*1.35); vec3 sun = day*cloud*smoothstep(0.02, 0.85, l.r);
    float soft = 1.0 - 0.75*max(sun.r, max(sun.g, sun.b)); vec3 warm = vec3(1.0, 0.82, 0.60)*k + vec3(1.05, 0.70, 0.38)*l.b*l.b*1.15;
    return max(sun, vec3(0.108, 0.108, 0.146)) + warm*soft + fire*1.7;
}
)";
const char* FLOOR_FS = R"(
in vec2 fragTexCoord; in vec4 fragColor; out vec4 finalColor;
uniform sampler2D texture0; uniform sampler2D mapTex; uniform vec2 sun;
int kind(vec2 c){ return int(texelFetch(texture0, ivec2(clamp(c, vec2(0.0), vec2(1023.0))), 0).a*255.0 + 0.5); }
float solid(vec2 c){ return texelFetch(mapTex, ivec2(clamp(c, vec2(0.0), vec2(1023.0))), 0).a > 0.002 ? 1.0 : 0.0; }
void main(){
    vec2 c = place(), w = c + org; if (c.x < 0.0 || c.y < 0.0 || c.x > 1024.0 || c.y > 1024.0) discard;
    vec4 t = texelFetch(texture0, ivec2(c), 0); int k = int(t.a*255.0 + 0.5); vec3 col = t.rgb; float own = 0.0;
    float sky = texture(skyTex, c/1024.0).r;
    if (k <= 30){ // water: slow waves, light spots and foam at the coast
        float n = vn(w*vec2(0.055, 0.11) + vec2(time*0.35, time*0.12)) * 0.6 + vn(w*vec2(0.12, 0.2) - vec2(time*0.28, -time*0.2))*0.4;
        col *= 0.90 + 0.10*floor(n*5.0)/2.0; col += vec3(0.10, 0.15, 0.17)*step(0.74, n)*(k == 30 ? 1.5 : 1.0);
        { float q = h21(w*1.7), s = sin(time*(0.7 + q) + q*60.0); col += vec3(0.42)*step(0.9965, q)*smoothstep(0.75, 1.0, s)*day*sky; } // sun on the waves
        float edge = 9.0; for (int a = 0; a < 8; a++){ vec2 d = vec2(cos(float(a)*0.7854), sin(float(a)*0.7854)); if (kind(c + d*1.2) > 30) edge = min(edge, 1.0); else if (kind(c + d*2.6) > 30) edge = min(edge, 2.6); else if (kind(c + d*4.4) > 30) edge = min(edge, 4.4); }
        float wave = 0.5 + 0.5*sin(time*1.1 + vn(w*0.05)*9.0); if (edge < 9.0 && edge < 1.1 + 3.6*wave && edge > 3.6*wave - 1.6) col = mix(col, vec3(0.92, 0.97, 1.0), 0.62);
    } else if (k == 40){ // lava
        float n = vn(w*0.09 + vec2(time*0.16, -time*0.11))*0.65 + vn(w*0.24 - vec2(time*0.22, time*0.1))*0.35; int b = int(clamp(n*8.0, 1.0, 7.0)); col = P0[b]; own = 1.0;
    } else if (k == 50) col += vec3(0.35)*step(0.993, h21(w))*(0.5 + 0.5*sin(time*2.0 + h21(w.yx)*40.0));
    else if (k == 70){ // the clouds of the big planets: long stripes that flow
        float n = vn(w*vec2(0.006, 0.045) + vec2(time*0.22, 0.0))*0.6 + vn(w*vec2(0.022, 0.12) + vec2(time*0.5, time*0.03))*0.4; col *= 0.80 + 0.40*floor(n*7.0)/6.0; }
    else if (k == 80){ // the sun: hot bubbles that rise and sink
        float n = vn(w*0.075 + vec2(time*0.10, time*0.06))*0.62 + vn(w*0.19 - vec2(time*0.16, time*0.12))*0.38; col = col*(0.62 + 0.75*floor(n*7.0)/6.0) + vec3(0.18, 0.10, 0.02)*step(0.70, n); own = 0.92; }
    else if (k == 60) col *= 0.97 + 0.06*step(0.55, vn(w*vec2(0.03, 0.05) + vec2(time*0.35, time*0.2))); // wind in the grass
    else if (k >= 100 && k < 201){ float f = float(k-100)/100.0; col = P0[int(clamp(f*8.0 + (h21(w + floor(time*12.0))-0.5)*2.0, 0.0, 8.0))]; own = 0.85*smoothstep(0.0, 0.3, f); col = mix(vec3(0.16, 0.14, 0.15), col, smoothstep(0.02, 0.2, f)); }
    // shadows of trees and walls
    float sh = max(solid(c - sun*0.34), max(solid(c - sun*0.67), solid(c - sun))); float near = 0.25*(solid(c + vec2(2,0)) + solid(c - vec2(2,0)) + solid(c + vec2(0,2)) + solid(c - vec2(0,2)));
    col *= mix(1.0 - 0.28*near, (1.0 - 0.40*sh)*(1.0 - 0.10*near), smoothstep(0.1, 0.7, sky));
    vec2 p = c - lamp.xy - vec2(2.5, 7.5); if (dot(p*vec2(1.0, 1.7), p*vec2(1.0, 1.7)) < 20.0) col *= 0.70; // the shadow of the player
    finalColor = vec4(mix(col*shine(c), col*1.1, own), 1.0);
}
)";
const char* ROOF_FS = R"(
in vec2 fragTexCoord; in vec4 fragColor; out vec4 finalColor;
uniform sampler2D texture0; uniform sampler2D highTex; uniform float hole; uniform vec2 sun; uniform vec4 tint; // tint = the color of the mountains on other planets
int stone = 1; // 1 mountain, 2 pyramid, 3 red rock, 4 old temple
float high(vec2 c){ float h = texture(highTex, c/1024.0).r*1.5; return stone == 2 || stone == 4 ? h : h + (vn((c+org)*0.06)-0.5)*0.34 + (vn((c+org)*0.17)-0.5)*0.13; }
void main(){ // the mountains from above. a hole opens around you when you fly into a cave
    vec2 c = place(), w = c + org; if (c.x < 0.0 || c.y < 0.0 || c.x > 1024.0 || c.y > 1024.0) discard;
    float sky = texture(skyTex, c/1024.0).r; vec3 m = texture(highTex, c/1024.0).rgb;
    float a = smoothstep(0.55, 0.30, sky)*smoothstep(0.35, 0.65, m.b)*smoothstep(hole-16.0, hole+16.0, distance(c, lamp.xy) + 14.0*(vn(w*0.12)-0.5)); if (a < 0.5*h21(w) + 0.25) discard;
    float b = 0.0; for (int k = 0; k < 4; k++) b = max(b, texelFetch(highTex, ivec2(clamp(c/4.0 - 0.5 + vec2(k&1, k>>1), vec2(0.0), vec2(255.0))), 0).b); stone = int((1.0 - b)*12.75 + 1.5);
    float h = high(c), s = (h - high(c - normalize(sun + vec2(1.9, 0.6))*3.0))*8.5; s = floor(s*5.0 + 0.5)/5.0; // the side that looks at the sun is bright
    vec3 rock = mix(vec3(0.36, 0.35, 0.39), vec3(0.50, 0.47, 0.49), clamp(h*0.7 - 0.2, 0.0, 1.0)); if (tint.a > 0.5) rock = tint.rgb*(0.86 + 0.34*clamp(h*0.7 - 0.2, 0.0, 1.0)); rock *= 0.92 + 0.16*h21(w);
    float snow = step(0.50, m.g + (h-1.0)*0.55 + (vn(w*0.09)-0.5)*0.5); vec3 col = mix(rock, vec3(0.90, 0.93, 0.98), snow); float grain = 0.93 + 0.14*h21(w);
    if (stone == 2){ col = vec3(0.85, 0.69, 0.42)*grain*(1.0 - 0.13*step(0.62, fract(h*8.7))); if (h > 1.38) col = vec3(1.0, 0.82, 0.30); s *= 0.7; }
    if (stone == 3) col = vec3(0.72, 0.35, 0.21)*grain*(0.86 + 0.28*vn(w*vec2(0.30, 0.05)));
    if (stone == 4) col = mix(vec3(0.62, 0.60, 0.55), vec3(0.38, 0.48, 0.28), 0.7*step(0.60, vn(w*0.11)))*grain*(0.80 + 0.25*h);
    bool white = snow > 0.5 && stone == 1; col *= clamp(1.0 + s*0.55, white ? 0.62 : 0.45, white ? 1.12 : 1.35); if (white) col *= mix(vec3(0.97, 0.97, 0.98), vec3(0.80, 0.91, 1.10), clamp(-s*0.9, 0.0, 1.0)); // blue shadows on the snow
    vec3 fire = texture(lightTex, gl_FragCoord.xy/res).rgb; finalColor = vec4(col*(max(day, vec3(0.05)) + fire/(1.0+fire)), 1.0);
}
)";
// the same look for solid pixels as in the other modes, but lit by the light of the earth
const char* EARTH_FS = R"(
in vec2 fragTexCoord; in vec4 fragColor; out vec4 finalColor;
uniform sampler2D texture0;
bool solid(vec2 o){ return texture(texture0, fragTexCoord + o/vec2(textureSize(texture0, 0))).a > 0.002; }
void main(){
    vec4 c = texture(texture0, fragTexCoord); if (c.a < 0.002) discard; vec2 cell = place();
    float t = (c.a*255.0 - 1.0)/254.0, e = 1.0; if (!solid(vec2(0,-1))) e += 0.24; else if (!solid(vec2(-1,0))) e += 0.12; if (!solid(vec2(0,1))) e -= 0.26; else if (!solid(vec2(1,0))) e -= 0.12;
    vec3 lit = shine(cell); if (fragColor.r < 0.5) lit = max(lit, vec3(0.36)); // monsters never disappear completely in the dark
    vec3 col = c.rgb*e*lit*1.06; if (fragColor.r < 0.5) col += vec3(fragColor.g*0.9);
    float f = t*(0.93 + 0.07*sin(time*9.0 + cell.x*1.7 + cell.y*2.3)); int b = int(clamp(f*9.0, 0.0, 8.0));
    if (f > 0.07) col = mix(col, P0[b]*(e*0.35 + 0.65), clamp(f*1.75 - 0.05, 0.0, 0.95));
    finalColor = vec4(col, 1.0);
}
)";
struct EarthShaders { Shader floor{}, solid{}, roof{}; bool ok = false; } ES3;
void freeEarthShaders(){ if (!ES3.ok) return; UnloadShader(ES3.floor); UnloadShader(ES3.solid); UnloadShader(ES3.roof); ES3 = EarthShaders(); }
void loadEarthShaders(){
    if (ES3.ok) return; ES3.ok = true; std::string head = shaderHead() + EARTH_HEAD;
    ES3.floor = LoadShaderFromMemory(nullptr, (head + FLOOR_FS).c_str()); ES3.solid = LoadShaderFromMemory(nullptr, (head + EARTH_FS).c_str()); ES3.roof = LoadShaderFromMemory(nullptr, (head + ROOF_FS).c_str());
}
Vector3 dayColor(){ // from blue night over orange morning to white day
    float s = sunAt(earthPos(G.pos).x), warm = clamp01(1 - fabsf(s-0.45f)*2.4f); Vector3 n = {0.20f,0.25f,0.44f}, d = {1.04f,1.0f,0.94f}, w = {1.02f,0.62f,0.42f}; float k = s*s*(3-2*s);
    Vector3 c = { n.x+(d.x-n.x)*k, n.y+(d.y-n.y)*k, n.z+(d.z-n.z)*k }; float q = warm*0.5f; const Vector3& l = PLANETS[planet].light; return { (c.x+(w.x-c.x)*q)*l.x, (c.y+(w.y-c.y)*q)*l.y, (c.z+(w.z-c.z)*q)*l.z };
}
void earthUniforms(Shader& s){
    auto f = [&](const char* n, const void* v, int t){ int l = GetShaderLocation(s, n); if (l >= 0) SetShaderValue(s, l, v, t); }; auto tex = [&](const char* n, Texture2D t){ int l = GetShaderLocation(s, n); if (l >= 0) SetShaderValueTexture(s, l, t); };
    float res[2] = {(float)FX.sw,(float)FX.sh}, cam[4] = {FX.view.x, FX.view.y+FX.view.height, 1/C.zoom, 0}, lamp[4] = {G.pos.x, G.pos.y, lampRange()*(1 + 0.02f*sinf(gameTime*7)), 0.95f}, org[2] = {(float)(SV.ox%5760), (float)(SV.oy%5760)};
    Vector3 d = dayColor(); float day[3] = {d.x,d.y,d.z}, h = hourAt(earthPos(G.pos).x), a = std::clamp((h-13)/7, -1.f, 1.f), sun[2] = {-a*5.f, 3.5f - 0.8f*fabsf(a)};
    f("res",res,SHADER_UNIFORM_VEC2); f("cam",cam,SHADER_UNIFORM_VEC4); f("lamp",lamp,SHADER_UNIFORM_VEC4); f("org",org,SHADER_UNIFORM_VEC2); f("day",day,SHADER_UNIFORM_VEC3); f("sun",sun,SHADER_UNIFORM_VEC2); f("time",&gameTime,SHADER_UNIFORM_FLOAT); f("hole",&roofR,SHADER_UNIFORM_FLOAT); { const Vector3& r = PLANETS[planet].roof; float t[4] = {r.x, r.y, r.z, planet ? 1.f : 0.f}; f("tint",t,SHADER_UNIFORM_VEC4); }
    tex("skyTex", skyTex); tex("lightTex", FX.light.texture); tex("mapTex", G.map.tex); tex("highTex", highTex);
}
void drawFloor(){ loadEarthShaders(); BeginShaderMode(ES3.floor); earthUniforms(ES3.floor); DrawTexture(ground.tex, 0, 0, WHITE); EndShaderMode(); }
void drawSolids(){ BeginShaderMode(ES3.solid); earthUniforms(ES3.solid); DrawTexture(G.map.tex, 0, 0, WHITE); EndShaderMode(); }


// ---------------- little pictures for the menus ----------------
enum Icon { IC_RES = 0, IC_GEAR = R_COUNT, IC_BOMB = IC_GEAR + GE_COUNT, IC_CHILI, IC_CAMP, IC_SKULL, IC_STAR, IC_HEARTS, IC_ROCKET, IC_COUNT };
Texture2D iconTex{};
const char* ICON_LUMP[9] = { ".........","...oooo..",".oolllbo.","ollbbbbdo","olbbbbbdo","obbbdbddo","obbbbdddo",".ooooooo.","........." };
const char* ICON_BAR[9] = { ".........",".........","..oooooo.",".olllllbo","olllllbdo","obbbbbddo","obbbbbddo","ooooooooo","........." };
const char* ICON_LOG[9] = { ".........",".ooooooo.","olllllowo","obbbbbowdo","obbdbbowwo","obdbbbowdo","obbbbbowo",".ooooooo.","........." }; // a trunk
const char* ICON_GEM[4][9] = { { ".........","..ooooo..",".olwlbbo.","olwlbbbdo","olllbbbdo",".olbbbdo.","..olbdo..","...ooo...","........." }, { "...ooo...","..olwbo..",".olwbbdo.",".olbbbdo.",".olbbbdo.",".olbbbdo.",".obbbbdo.","..obddo..","...ooo..." }, { ".........","..ooooo..",".olllbbo.",".olwlbdo.",".ollbbdo.",".olbbbdo.",".obbdddo.","..ooooo..","........." }, { "....o....","...olo...","..olwbo..",".olwbbbo.","olwbbbbdo",".olbbbdo.","..obbdo..","...odo...","....o...." } };
const char* ICON_PEARL[9] = { ".........","...ooo...","..owwlo..",".owwlbbo.",".owlbbbo.",".olbbbdo.","..obbdo..","...ooo...","........." };
const char* ICON_CORAL[9] = { "..o...o..",".obo.obo.","oblo.olbo","obbooobbo",".obbblbo.","..obbbo..","...obo...","...obo...","..ooooo.." };
const char* ICONS[IC_COUNT][9] = { // the first 18 items, then gear and the others
    { ".........",".ooooooo.","olllllbdo","obbbbbdlo",".ooooooo.","olllllbdo","obbbbbdlo",".ooooooo.","........." }, { "......oo.","....oobbo","..oolbbo.",".olbbdbo.","olbbdbbo.","obbdbbo..","obdbbo...","odooo....","o........" }, {}, { "ooooooooo","olllbbblo","ollbbblbo","olbbblbbo","obbblbbbo","obblbbbdo","oblbbbddo","olbbbdddo","ooooooooo" }, {}, {}, {}, {},
    { "....o....","...olo...","..ollbo..",".ollbbbo.",".olbbbdo.",".olbbbdo.","..olbdo..","...obo...","....o...." }, {}, { ".....oo..","....olbo.","...olbbo.","..olbbdo.",".olbbddo.",".olbbddo.","olbbddo..","obbddo...","ooooo...." }, { ".ooooooo.","olllllbbo","olwlbbbbo","ollbbbbdo","olbbbbbdo","obbbbbbdo","obbbbbddo","obbddddoo",".ooooooo." }, { "...ooo...",".ooblboo.",".obbbbbo.","obbooobbo","olbo.obdo","obbooobdo",".obbbbdo.",".oobbdoo.","...ooo..." }, { "....o....","...olo...","..olbo.o.","..obbbobo",".oblbbbbo",".oblwlbbo",".obwwwbdo","..obwbdo.","...oooo.." },
    { ".........","o...o...o","oo.olo.oo","obolbbobo","olbbbbbdo","olbwbwbdo","obbbbbddo","ooooooooo","........." }, { "....o....","..ooloo..",".oobwboo.",".obwlwbo.","olwlwlwdo",".obwlwbo.",".oobwboo.","..oodoo..","....o...." }, { ".........",".ooo.ooo.","olbbobbdo","olbbbbbdo","obbybybdo",".obbybdo.","..obbdo..","...odo...","....o...." }, { "....o....","...olo...","...olo...","ooollbooo","olllbbbdo",".obbbbdo.",".obbobdo.",".obo.odo.",".oo...oo." },
    { "...ooo...","...obo...",".ooooooo.",".olbbbdo.",".olbbbdo.",".oyyyyyo.",".olbbbdo.",".olbbbdo.",".ooooooo." }, { "....o....","...olo...","..olbbo..","..olbbo..",".olbbbbo.",".olwbbdo.",".obbbbdo.","..obbdo..","...ooo..." }, { ".oooo....",".olbo....",".olbo....",".olbo....",".olbboo..",".olbbbbo.",".obbbbddo",".ooooooo.",".y.yy.yy." }, { "...ooo...","..o...o..","..ooooo..",".owwwwwo.",".owyyywo.",".owyyywo.",".owwwwwo.","..ooooo..",".ooooooo." }, { ".ooo.ooo.",".owo.owo.",".obo.obo.",".obo.obo.",".obo.obo.",".obbobbo.",".obbbbbo.","..obbdo..","...ooo..." }, { "ooooooooo","olllobbbo","olllobbbo","olllobbbo","obbboldbo","obbboldbo",".obbolbo.","..obobo..","...ooo..." }, { ".........",".ooo.ooo.","olwbobbdo","olbbbbbdo","obbbbbbdo",".obbbbdo.","..obbdo..","...odo...","....o...." },
    { "....o....","....oyo..","....oyyo.","....oyyyo","....o....","ooooooooo","olllbbbdo",".obbbbdo.","..ooooo.." },
    { "......y..",".....yyy.","......yo.",".....obo.","....obo..","...obo...","..obo....",".obo.....",".oo......" },
    { "......yy.",".....ow..","..ooooo..",".oblbbbo.","oblbbbbdo","obbbbbbdo","obbbbbddo",".obbbddo.","..ooooo.." }, { "......gg.",".....gg..","....olbo.","....olbo.","...olbbo.","..olbbo..",".olbbo...","obbdo....","oooo....." }, { "....o....","...oyo...","..oywo...","..oywyo..",".oywwyyo.",".oyywyyo.","..oyyyo..",".dddddddd","dd.dd.dd." }, { "..ooooo..",".owwwwwo.","owwwwwwwo","owoowoowo","owoowoowo","owwwowwwo",".owwwwwo.",".owowowo.","..ooooo.." }, { "....o....","...oyo...","...oyo...","oooyyyooo",".oyyyyyo.","..oyyyo..",".oyyoyyo.",".oyo.oyo.",".oo...oo." }, { ".........",".ooo.ooo.","olwbobbdo","olbbbbbdo","obbbbbbdo",".obbbbdo.","..obbdo..","...odo...","....o...." },
    { "....y....","...yyy...","...olo...","...obo...","...odo...","...obo...","..oobdo..",".ooobooo.","...ogo..." },
};
Color iconColor(int k){ if (k < R_COUNT) return RES[k].col; static const Color C2[] = { {226,70,52,255},{90,190,255,255},{190,120,60,255},{255,220,120,255},{226,60,70,255},{120,160,220,255},{255,70,90,255},{170,112,58,255},{170,104,220,255},{84,88,110,255},{236,56,40,255},{150,100,60,255},{240,240,250,255},{255,214,70,255},{255,64,78,255},{226,232,246,255} }; return C2[k-R_COUNT]; }
void makeIcons(){
    std::vector<Color> px(IC_COUNT*10*9, Color{0,0,0,0});
    for (int k = 0; k < IC_COUNT; k++){ const char* const* I = ICONS[k < R_OLD ? k : std::max(R_OLD, k - R_COUNT + R_OLD)]; if (k >= R_OLD && k < R_COUNT) I = isWoodRes(k) ? ICON_LOG : (k == R_PEARL ? ICON_PEARL : (k == R_CORAL ? ICON_CORAL : (k == R_SULFUR || k == R_METEORITE || k == R_URANIUM || k == R_GRAPHITE || k == R_RUST || k == R_METALSNOW || k == R_AMMONIA || k == R_RINGICE || k == R_NITROGEN || k == R_DRYICE ? ICON_LUMP : (k == R_HYDROGEN || k == R_HELIUM || k == R_PLASMA ? ICON_PEARL : k == R_SILVER || k == R_COREIRON || k == R_METALH || k == R_TIN || k == R_COBALT || k == R_PLATINUM ? ICON_BAR : k == R_INK || k == R_SILK ? ICON_PEARL : ICON_GEM[(k == R_SALT ? 1 : k)%4])))); if (k == R_STONE || k == R_COAL) I = ICON_LUMP; if (k == R_COPPER || k == R_IRON || k == R_GOLD || k == R_TITAN) I = ICON_BAR; Color b = iconColor(k);
        for (int y = 0; y < 9; y++) for (int x = 0; x < 9; x++){ char c = I[y] && (int)strlen(I[y]) > x ? I[y][x] : '.'; Color o{0,0,0,0}; switch (c){ case 'o': o = lerpC(b, Color{14,10,20,255}, 0.78f); break; case 'b': o = b; break; case 'l': o = lerpC(b, WHITE, 0.45f); break; case 'd': o = lerpC(b, Color{20,10,30,255}, 0.32f); break; case 'w': o = {250,250,255,255}; break; case 'y': o = {255,206,70,255}; break; case 'g': o = {90,190,80,255}; if (k == IC_ROCKET) o = {255,150,40,255}; break; } if (k == IC_ROCKET && c == 'y') o = {232,64,52,255}; px[y*IC_COUNT*10 + k*10 + x] = o; } }
    Image im = { px.data(), IC_COUNT*10, 9, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8 }; iconTex = LoadTextureFromImage(im); SetTextureFilter(iconTex, TEXTURE_FILTER_POINT);
}
void icon(int k, float x, float y, float size, float a = 1){ if (!iconTex.id) makeIcons(); DrawTexturePro(iconTex, {k*10.f,0,9,9}, {x + size*0.06f, y + size*0.08f, size, size}, {0,0}, 0, fade(BLACK, a*0.45f)); DrawTexturePro(iconTex, {k*10.f,0,9,9}, {x, y, size, size}, {0,0}, 0, fade(WHITE, a)); }

// ---------------- crafting ----------------
struct WeaponRecipe { Cost cost[7]; bool forge; const char* desc; };
// what a weapon costs, same order as WEAPONS. common wood comes from every normal tree, the other woods and the stones have their own places on the earth (REGIONS and GEMS)
WeaponRecipe WEAPON_COST[NW] = {
    {{}, false, "burns wood, plants and snow"},
    {{{R_WOOD,60},{R_FIBER,60}}, false, "like new year. small sparks everywhere"},
    {{{R_WOOD,150},{R_FIBER,100}}, false, "a wide little flame. burns wood faster"},
    {{{R_WOOD,200},{R_FIBER,200},{R_COAL,20}}, false, "shoots its own little flames"},
    {{{R_WOOD,250},{R_FIBER,150},{R_SCRAP,15}}, false, "a long thin flame for plants and wood"},
    {{{R_WOOD,350},{R_FIBER,700},{R_SCRAP,20}}, false, "it cracks. good against trees"},
    {{{R_WOOD,400},{R_FIBER,250},{R_COAL,60},{R_SCRAP,25}}, false, "a cheap little rocket"},
    {{{R_WOOD,500},{R_FIBER,300},{R_SCRAP,30}}, false, "burns rock, sand, coal and copper"},
    {{{R_WOOD,600},{R_FIBER,500},{R_TIN,150}}, false, "spins where your mouse is. let go and it comes back"},
    {{{R_STONE,800},{R_TIN,200},{R_COAL,200}}, false, "short, but it eats tunnels into rock"},
    {{{R_BIRCH,400},{R_FIBER,400},{R_COPPER,200}}, false, "burning arrows that fly far"},
    {{{R_STONE,1200},{R_GARNET,120},{R_COAL,350}}, false, "jumps from wall to wall"},
    {{{R_CHERRY,700},{R_FIBER,600},{R_COPPER,600},{R_COAL,400}}, false, "a storm of pink fire, from japan"},
    {{{R_PINE,800},{R_COPPER,900},{R_COAL,600},{R_SCRAP,60}}, false, "one big blast per shot. burns rock"},
    {{{R_PINE,900},{R_FIBER,1200},{R_AMBER,60},{R_TIN,300}}, false, "three angry bees. they find the monsters"},
    {{{R_ACACIA,600},{R_BAOBAB,500},{R_COPPER,900},{R_COAL,700}}, false, "saws through rock and comes back"},
    {{{R_TIN,500},{R_COPPER,900},{R_QUARTZ,250},{R_COAL,500}}, false, "throw it, it burns everything around it"},
    {{{R_COPPER,1500},{R_COAL,1000},{R_STONE,3000},{R_SCRAP,100}}, true, "melts stone, brick, iron and gold"},
    {{{R_FLUORITE,700},{R_IRON,1200},{R_COAL,1200},{R_EMBER,40}}, true, "violet fire from the black forest"},
    {{{R_MAPLE,500},{R_IRON,2500},{R_GOLD,800},{R_EMBER,80}}, true, "cuts stone and iron, throws fire waves"},
    {{{R_COPPER,4000},{R_TIN,900},{R_QUARTZ,700},{R_EMBER,90}}, true, "lightning that jumps from stone to stone"},
    {{{R_BAMBOO,900},{R_COAL,2000},{R_SULFUR,250},{R_COPPER,1500},{R_EMBER,100}}, true, "rockets that explode in every color"},
    {{{R_MANGROVE,500},{R_COAL,4000},{R_SULFUR,400},{R_GLASS,400},{R_EMBER,120}}, true, "sticky fire that eats into stone"},
    {{{R_GARNET,900},{R_IRON,2500},{R_MAPLE,600},{R_EMBER,120}}, true, "a big red blast that goes through stone"},
    {{{R_REDWOOD,1200},{R_IRON,4000},{R_STONE,6000},{R_SULFUR,500},{R_AMBER,150}}, true, "hits the ground: a wave of lava"},
    {{{R_TOPAZ,600},{R_GLASS,900},{R_GOLD,900},{R_EMBER,150}}, true, "a thin yellow laser"},
    {{{R_PALM,1000},{R_IRON,5000},{R_COPPER,4000},{R_SILVER,600},{R_EMBER,200}}, true, "18 burning bullets per second"},
    {{{R_MALACHITE,500},{R_TURQUOISE,500},{R_GLASS,2000},{R_SILVER,400},{R_EMBER,200}}, true, "dance! it burns in every color"},
    {{{R_JADE,600},{R_BAMBOO,1000},{R_GOLD,2000},{R_IRON,4000},{R_EMBER,250}}, true, "five green fires that fly around you"},
    {{{R_MOONSTONE,700},{R_IRON,5000},{R_TITAN,800},{R_EMBER,250}}, true, "a little moon that never stops jumping"},
    {{{R_IRON,6000},{R_GOLD,2500},{R_COPPER,3000},{R_EMBER,300},{R_CROWN,1}}, true, "cuts granite, crystal, titanium and obsidian"},
    {{{R_PLATINUM,900},{R_COBALT,900},{R_IRON,8000},{R_EMBER,300},{R_STING,1}}, true, "tunnels through granite like butter"},
    {{{R_IRON,5000},{R_CRYSTAL,2000},{R_SAPPHIRE,400},{R_SILVER,800},{R_CORAL,400}}, true, "a storm that follows your mouse"},
    {{{R_ONYX,900},{R_TITAN,2500},{R_AMETHYST,300},{R_EMBER,500},{R_SILK,1}}, true, "a long whip of burning silk"},
    {{{R_GOLD,6000},{R_TITAN,3000},{R_RUBY,400},{R_AMBER,400},{R_ACACIA,1500},{R_EMBER,600}}, true, "fire birds that hunt monsters"},
    {{{R_SALT,600},{R_AMBER,300},{R_GLASS,1500},{R_GOLD,3000},{R_DIAMOND,150}}, true, "a laser made of sunlight"},
    {{{R_ONYX,1200},{R_COBALT,900},{R_BAOBAB,1500},{R_TITAN,3000}}, true, "black, sharp and it always comes back"},
    {{{R_JADE,1200},{R_CHERRY,1500},{R_BAMBOO,1500},{R_EMERALD,300},{R_TITAN,3000},{R_EMBER,500}}, true, "a dragon that eats its way to your mouse"},
    {{{R_COBALT,1500},{R_PLATINUM,1000},{R_LAPIS,600},{R_CRYSTAL,5000}}, true, "a thunderstorm in your hands"},
    {{{R_ICE,6000},{R_SAPPHIRE,700},{R_BIRCH,2000},{R_DIAMOND,300},{R_CRYSTAL,4000}}, true, "fire so cold that it burns"},
    {{{R_METEORITE,500},{R_EBONY,1000},{R_AMETHYST,600},{R_LAPIS,500},{R_TITAN,4000}}, true, "calls burning stones from the sky"},
    {{{R_TITAN,8000},{R_CRYSTAL,8000},{R_OBSIDIAN,1500},{R_RUBY,400},{R_SALT,500},{R_FROST,1},{R_MAGMA,1}}, true, "nothing can stop it. not even black ice"},
    {{{R_TANZANITE,900},{R_ONYX,2500},{R_TITAN,8000},{R_AMETHYST,800},{R_INK,1}}, true, "ghost fire from the deep sea"},
    {{{R_SULFUR,1500},{R_OBSIDIAN,3000},{R_RUBY,700},{R_EBONY,1500},{R_AMBER,700},{R_TITAN,8000}}, true, "throws big sticky balls of lava"},
    {{{R_URANIUM,900},{R_SILVER,3000},{R_MANGROVE,1500},{R_EMERALD,700},{R_TITAN,10000}}, true, "green nuclear fire"},
    {{{R_SAPPHIRE,1200},{R_AMETHYST,1200},{R_PEARL,300},{R_CORAL,1200},{R_REDWOOD,3000},{R_CRYSTAL,10000}}, true, "a giant tornado of violet fire"},
    {{{R_SCALE,1},{R_TOPAZ,2000},{R_GARNET,3000},{R_PLATINUM,1500},{R_RUBY,900},{R_TITAN,12000}}, true, "real dragons. two of them"},
    {{{R_OPAL,900},{R_RUBY,600},{R_AMBER,600},{R_EMERALD,600},{R_LAPIS,600},{R_AMETHYST,600},{R_SALT,1000}}, true, "every color burns"},
    {{{R_RUBY,1200},{R_GOLD,20000},{R_ROSEWOOD,2500},{R_BAOBAB,2500},{R_PEARL,400},{R_EMBER,1500}}, true, "three golden birds with every shot"},
    {{{R_METEORITE,1500},{R_URANIUM,1200},{R_EBONY,3000},{R_OPAL,800},{R_DIAMOND,900},{R_OBSIDIAN,5000}}, true, "eats everything, then it explodes"},
    {{{R_SALT,2500},{R_EMERALD,1500},{R_ROSEWOOD,3000},{R_DIAMOND,1200},{R_METEORITE,1500},{R_GOLD,25000}}, true, "a star falls down on your mouse"},
    {{{R_SALT,4000},{R_EMERALD,2500},{R_ROSEWOOD,5000},{R_DIAMOND,2000},{R_PEARL,800},{R_EMBER,3000},{R_ZERO,1}}, true, "your own little sun. it burns the earth"},
    {{{R_RUST,6000},{R_OLIVINE,2500},{R_DRYICE,2500},{R_ACID,2500},{R_METALSNOW,2000},{R_GRAPHITE,3000}}, true, "throws little red planets"},
    {{{R_RINGICE,8000},{R_HELIUM,4000},{R_AMMONIA,6000},{R_HYDROGEN,3000},{R_COREIRON,2000},{R_GOLD,40000}}, true, "rings of fire that fly around you"},
    {{{R_BLUEDIAMOND,1500},{R_NITROGEN,8000},{R_METHANE,8000},{R_SUPERICE,2000},{R_DIAMOND,3000}}, true, "blue light that cuts everything"},
    {{{R_STARCORE,2000},{R_PLASMA,10000},{R_METALH,4000},{R_SUPERICE,3000},{R_BLUEDIAMOND,2500},{R_COREIRON,5000},{R_HELIUM,6000}}, true, "the beginning of everything. the best weapon of all"},
    {{}, false, ""},
    {{}, false, ""},
    {{}, false, ""},
    {{}, false, ""},
    {{}, false, ""},
    {{}, false, ""},
    {{}, false, ""},
    {{}, false, ""} };
struct GearInfo { const char* name; const char* desc; int max, res; float much; }; // res = the special ingredient, much = how much of it
const GearInfo GEARS[GE_COUNT] = { {"fuel tank","+25% firing time",5,R_COAL,1}, {"coolant","cools down faster",5,R_ICE,1}, {"jet boots","fly faster, smash trees",5,R_FIBER,1.5f}, {"lamp","more light in caves",4,R_GLASS,1}, {"magnet","collects from further away",4,R_COPPER,1}, {"armor","-13% damage",5,R_IRON,1}, {"heart","+20 health",5,R_EMBER,0.15f}, {"boat","cross the sea, faster",3,R_WOOD,1}, {"claim wand","protects what you build (v)",1,R_WOOD,1} };
struct NewThing { int kind = -1, id = 0; float t = 0; } newThing; // the big "new weapon" picture
struct Forging { int kind = -1, id = 0; float t = 0; int hits = 0; Vector2 at{0,0}; } forging; float craftAnim = 0, mapAnim = 0, craftScroll = 0, craftWant = 0; int buildBlock = 0; std::unordered_map<int, uint8_t> tiles; int forges = 0; // tiles = what the player built: low 4 bits = the wall or object, high 4 bits = the floor under it, 15 = nothing
std::vector<Cost> costOf(int kind, int id){ // kind: 0 weapon, 1 gear, 2 bombs, 3 chili
    std::vector<Cost> v; if (kind == 0) for (auto& c : WEAPON_COST[id].cost){ if (c.n) v.push_back(c); }
    if (kind == 1 && id == GE_WAND) return {{R_WOOD,200},{R_FIBER,150},{R_STONE,100}};
    if (kind == 1 && id == GE_BOAT){ int l = SV.gear[id]; if (l == 0) return {{R_WOOD,800},{R_FIBER,300},{R_SCRAP,25}}; if (l == 1) return {{R_WOOD,1500},{R_COPPER,800},{R_IRON,800}}; return {{R_COAL,3000},{R_TITAN,800},{R_EMBER,100}}; }
    if (kind == 1){ int l = std::min(SV.gear[id], 4); static const Cost T[5][3] = { {{R_WOOD,300},{R_SCRAP,12}}, {{R_STONE,1500},{R_COPPER,500},{R_SCRAP,30}}, {{R_IRON,1500},{R_COPPER,1200},{R_EMBER,60}}, {{R_GOLD,1500},{R_CRYSTAL,1000},{R_EMBER,140}}, {{R_TITAN,2500},{R_OBSIDIAN,400},{R_EMBER,280}} }; static const int M[5] = {100,400,1000,2000,3500}; for (auto& c : T[l]) if (c.n) v.push_back(c);
        int n = std::max(3, (int)(M[l]*GEARS[id].much)); bool had = false; for (auto& c : v) if (c.res == GEARS[id].res){ c.n += n; had = true; } if (!had) v.push_back({GEARS[id].res, n}); }
    if (kind == 2) v = {{R_COAL,60},{R_FIBER,40},{R_SCRAP,6}}; if (kind == 3) v = {{R_FIBER,120},{R_EMBER,8}}; return v;
}
const int COMMON[] = {R_WOOD, R_PINE, R_BIRCH, R_PALM, R_ACACIA}; // "wood" in a price = any of these. the special woods are never taken for that
long long have(int r){ if (r != R_WOOD) return SV.res[r]; long long n = 0; for (int k : COMMON) n += SV.res[k]; return n; }
bool canPay(const std::vector<Cost>& v){ long long extra = 0; for (auto& c : v){ if (have(c.res) < c.n) return false; if (c.res == R_WOOD) extra += c.n; else for (int k : COMMON) if (k == c.res) extra += c.n; } return extra <= have(R_WOOD); }
void pay(const std::vector<Cost>& v){ for (auto& c : v) if (c.res != R_WOOD) SV.res[c.res] -= c.n; for (auto& c : v) if (c.res == R_WOOD){ long long n = c.n; for (int k : COMMON){ long long q = std::min(n, SV.res[k]); SV.res[k] -= q; n -= q; } } }
bool nearForge(){ for (int i : glows) if (G.map.mat[i] == M_FORGE && len(cellPos(G.map, nullptr, i) - G.pos) < 72) return true; return false; }
bool needsForge(int kind, int id){ return kind == 0 ? WEAPON_COST[id].forge : (kind == 1 && SV.gear[id] >= 2); }
bool isMax(int kind, int id){ return kind == 0 ? G.owned[id] : (kind == 1 && SV.gear[id] >= GEARS[id].max); }
void syncGear(){ G.upg[0] = SV.gear[GE_TANK]; G.upg[1] = SV.gear[GE_COOL]; }
void startCraft(int kind, int id, Vector2 at){ if (forging.kind >= 0 || (kind == 0 && !isWep(id)) || isMax(kind, id) || (needsForge(kind, id) && !nearForge())) return; auto c = costOf(kind, id); if (!canPay(c)) return; pay(c); forging = {kind, id, 0, 0, at}; }
struct UiSpark { Vector2 p, v; float age, life, s; Color c; }; std::vector<UiSpark> uiSparks;
void uiBurst(Vector2 p, int n, float speed, Color c){ for (int k = 0; k < n; k++) uiSparks.push_back({p, rndDir()*(speed*(0.3f + 0.7f*frand())), 0, 0.4f + 0.5f*frand(), 2 + 3*frand(), c}); }
void stepForging(float dt){ // three hits with the hammer, then it is yours
    for (auto& s : uiSparks){ s.age += dt; s.v = s.v*expf(-2*dt); s.v.y += 500*dt; s.p = s.p + s.v*dt; } uiSparks.erase(std::remove_if(uiSparks.begin(), uiSparks.end(), [](const UiSpark& s){ return s.age > s.life; }), uiSparks.end()); if (newThing.kind >= 0){ newThing.t += dt; if (newThing.t > 3) newThing.kind = -1; }
    if (forging.kind < 0) return; forging.t += dt; float u = GetScreenHeight()/1080.f; int kind = forging.kind, id = forging.id; if (forging.hits < 3 && forging.t > 0.12f + forging.hits*0.2f){ forging.hits++; sfx(SX_ANVIL, 0.8f, forging.hits*2.f); uiBurst(forging.at, 22, 520*u, Color{255,190,80,255}); }
    if (forging.t < 0.72f) return; forging.kind = -1; uiBurst(forging.at, 60, 800*u, Color{255,236,170,255}); sfx(kind == 0 ? SX_WIN : SX_GOAL);
    if (kind == 0){ G.owned[id] = true; newSlot(id); equip(id); newThing = {0, id, 0}; craftOpen = false; A.happy = 3; jolt(0.6f); } if (kind == 1){ SV.gear[id]++; syncGear(); if (id == GE_WAND) toastSay(say("press v to use your wand", "tap build, then the wand"), 3); if (id == GE_HEART) SV.hp = maxHp(); } if (kind == 2) SV.bombs += 3; if (kind == 3) SV.chili += 2;
}

// ---------------- building ----------------
static inline int tileKey(int ex, int ey){ return (ey/TS)*(WW/TS) + (((ex%WW)+WW)%WW)/TS; }
Vector2 tileAt(Vector2 p){ return { floorf(p.x/TS)*TS, floorf(p.y/TS)*TS }; } // the window always sits on the block grid
static inline int wallOf(uint8_t t){ return t & 15; } static inline int floorOf(uint8_t t){ return t >> 4; }
uint8_t tileNow(Vector2 c){ auto it = tiles.find(tileKey(SV.ox + (int)c.x, SV.oy + (int)c.y)); return it == tiles.end() ? 255 : it->second; }
bool wallAt(Vector2 c){ if (wallOf(tileNow(c)) == 15 || c.x < 0 || c.y < 0 || c.x > W-TS || c.y > H-TS) return false; for (int k = 0; k < TS*TS; k++){ int m = G.map.mat[((int)c.y + k/TS)*W + (int)c.x + k%TS]; if (m && !isPlant(m)) return true; } return false; } // false when it burned down
void wallGone(int b, int ex, int ey){ // a forge or a campfire that is not there anymore
    if (b == BL_FORGE) forges--; if (b != BL_FIRE) return; int mx = ((ex%WW)+WW)%WW + 4, my = ey + 4;
    for (size_t k = 0; k < SV.camps.size(); k++) if (abs(SV.camps[k].x-mx) < 6 && abs(SV.camps[k].y-my) < 6 && SV.camps.size() > 1){ SV.camps.erase(SV.camps.begin()+k); SV.home = std::max(0, std::min(SV.home - (SV.home >= (int)k), (int)SV.camps.size()-1)); break; }
}
bool canBuild(int b, Vector2 c){
    if (c.x < 8 || c.y < 8 || c.x > W-16 || c.y > H-16 || len(c + Vector2{4,4} - G.pos) > (G.free ? 400 : 120)) return false;
    if (safeOf((int)c.y*W + (int)c.x) == 2) return false; if (BLOCKS[b].floor){ int same = 0; for (int y = 0; y < TS; y++) for (int x = 0; x < TS; x++) same += ground.mat[((int)c.y+y)*W + (int)c.x+x] == tileCell(b, x, y); return same < 40; }
    for (int y = 0; y < TS; y++) for (int x = 0; x < TS; x++){ int m = G.map.mat[((int)c.y+y)*W + (int)c.x+x]; if (m && !isPlant(m) && m != M_SNOW) return false; } Vector2 q = { std::clamp(G.pos.x, c.x, c.x+TS), std::clamp(G.pos.y, c.y, c.y+TS) }; return len(q - G.pos) > PR - 0.5f;
}
void removeTile(Vector2 c, bool wall){ // takes away the wall or the floor. you get back what is left of it
    if (c.x < 0 || c.y < 0 || c.x > W-TS || c.y > H-TS || len(c + Vector2{4,4} - G.pos) > (G.free ? 410 : 130)) return; int ex = SV.ox + (int)c.x, ey = SV.oy + (int)c.y, key = tileKey(ex, ey); uint8_t t = tileNow(c); if (wall != wallAt(c) || safeOf((int)c.y*W + (int)c.x) == 2) return;
    if (!wall && wallOf(t) != 15){ wallGone(wallOf(t), ex, ey); t |= 15; if (t == 255) tiles.erase(key); else tiles[key] = t; } int b = wall ? wallOf(t) : floorOf(t), left = 0, all = 0; if (b == 15) return;
    t |= wall ? 15 : 240; if (t == 255) tiles.erase(key); else tiles[key] = t; static Land fresh; if (!wall) makeLand(((ex%WW)+WW)%WW/CS, ey/CS, fresh);
    for (int y = 0; y < TS; y++) for (int x = 0; x < TS; x++){ int i = ((int)c.y+y)*W + (int)c.x+x, q = ((ey+y)%CS)*CS + (((ex+x)%CS)+CS)%CS; if (BLOCKS[b].floor){ all++; left++; setFloor(i, fresh.fl[q]); } else if (int m = tileCell(b, x, y)){ all++; if (G.map.mat[i] == m || (b == BL_FIRE && G.map.mat[i])){ left++; clearCell(G.map, i); } } markPiece(i); }
    netTile(key); for (auto& k : BLOCKS[b].cost) if (k.n) spawnLoot(c + Vector2{4,4}, k.res, k.n*left/std::max(1, all), {0,0}); sfx(SX_THUD, 0.6f, 4); if (wall) wallGone(b, ex, ey);
}
void placeTile(Vector2 c){
    int b = buildBlock; if (!canBuild(b, c)) return; std::vector<Cost> v; for (auto& k : BLOCKS[b].cost) if (k.n) v.push_back(k); static float said = -9; if (G.free) v.clear(); if (!canPay(v)){ if (gameTime - said > 1.5f){ said = gameTime; std::string s = "you need"; for (auto& k : v) if (SV.res[k.res] < k.n) s += " " + std::to_string(k.n) + " " + RES[k.res].name; toastSay(s, 1.4f); sfx(SX_NO); } return; }
    pay(v); int ex = SV.ox + (int)c.x, ey = SV.oy + (int)c.y; uint8_t t = tileNow(c); if (BLOCKS[b].floor) t = (uint8_t)((t & 15) | b << 4); else { if (wallOf(t) != 15) wallGone(wallOf(t), ex, ey); t = (uint8_t)((t & 240) | b); } tiles[tileKey(ex, ey)] = t; SV.stat[ST_BUILT]++; landAt(((ex%WW)+WW)%WW/CS, ey/CS).built = true; netTile(tileKey(ex, ey));
    for (int y = 0; y < TS; y++) for (int x = 0; x < TS; x++){ int i = ((int)c.y+y)*W + (int)c.x+x, m = tileCell(b, x, y); if (isPlant(G.map.mat[i])) destroyCell(G.map, nullptr, i, rndDir()*24, 0); if (BLOCKS[b].floor) setFloor(i, m); else { if (G.map.mat[i]) clearCell(G.map, i); if (m){ setCell(i, m); if (emits(m)) glows.push_back(i); } } markPiece(i); }
    for (int k = 0; k < (BLOCKS[b].floor ? 6 : 14); k++){ int e = k%4; Vector2 p = c + Vector2{ e == 0 ? 0.f : (e == 1 ? 8.f : 8*frand()), e == 2 ? 0.f : (e == 3 ? 8.f : 8*frand()) }; addBit(B_CHIP, p, norm(p - c - Vector2{4,4})*(18 + 26*frand()), 0.3f + 0.3f*frand(), 1, Color{214,206,190,255}); } jolt(0.05f); sfx(SX_THUD, 0.7f);
    if (b == BL_FIRE){ SV.camps.push_back({((ex%WW)+WW)%WW + 4, ey + 4}); SV.home = (int)SV.camps.size()-1; toastSay("a new campfire. you come back here, and you can travel to it (m)", 3); sfx(SX_GOAL); } if (b == BL_FORGE){ forges++; toastSay("a forge! stand next to it to craft the big weapons", 3); sfx(SX_GOAL); }
}

#include "claims.h"

// ---------------- places, the map and goals ----------------
std::string placeName; float placeT = 0; Texture2D earthTex{}; bool earthTexOld = true; std::vector<Color> earthPix;
int nearestPlace(const Spot2* list, int n, Vector2 e, float& d){ int best = -1; d = 1e9f; for (int k = 0; k < n; k++){ Vector2 p = lonlat(list[k].lon, list[k].lat); float q = len({wrapD(p.x-e.x), p.y-e.y}); if (q < d){ d = q; best = k; } } return best; }
int famous(){ int n = 0; for (auto& m : MARKS) n += m.kind < LM_NASA; return n; } const int NFAMOUS = famous(); double famousFound(){ double n = 0; for (size_t k = 0; k < sizeof MARKS/sizeof *MARKS && k < SV.mark.size(); k++) n += SV.mark[k] && MARKS[k].kind < LM_NASA; return n; } int biomesSeen(){ int n = 0; for (int k = 0; k < BI_COUNT; k++) n += SV.biomes>>k & 1; return n; }
const int NCITY = (int)(sizeof CITIES/sizeof *CITIES), NMARK = (int)(sizeof MARKS/sizeof *MARKS), NVOLC = (int)(sizeof VOLCANOS/sizeof *VOLCANOS);
const char* regionAt(float lon, float lat, int biome){ for (auto& r : REGIONS){ float dx = remainderf(lon-r.lon, 360)/r.rx, dy = (lat-r.lat)/r.ry; if (dx*dx+dy*dy < 1.3f && biome == r.biome) return r.name; } return biome == BI_REEF ? BIOME_NAME[BI_REEF] : ""; }
std::string whereAmI(Vector2 e){
    if (planet){ for (auto& s : SPOTS) if (s.planet == planet && spotDist(s, e.x, e.y) < 1.05f) return s.name; return PLANETS[planet].name; }
    float d; int k = nearestPlace(MARKS, NMARK, e, d); if (d < 90) return MARKS[k].name; k = nearestPlace(CITIES, NCITY, e, d); if (d < cityR(CITIES[k].kind)*1.15f) return CITIES[k].name; k = nearestPlace(VOLCANOS, NVOLC, e, d); if (d < 62 + 26*VOLCANOS[k].kind) return VOLCANOS[k].name; int i = earthDot(e.x, e.y); float lon = e.x/DEG - 180, lat = 90 - e.y/DEG;
    if (E.high[i] > 0.44f){ float best = 1e9f; const char* n = ""; for (auto& r : RANGES){ auto p = readPath(r.line); for (size_t j = 0; j+1 < p.size(); j++){ float q = segDist({lon,lat}, p[j], p[j+1])/r.wide; if (q < best){ best = q; n = r.name; } } } return n; }
    if (E.coast[i] < -40){ if (E.biome[i] == BI_REEF) return regionAt(lon, lat, BI_REEF); k = nearestPlace(SEAS, (int)(sizeof SEAS/sizeof *SEAS), e, d); return SEAS[k].name; } if (const char* n = regionAt(lon, lat, E.biome[i])) if (*n) return n;
    return lat < -60 ? "antarctica" : BIOME_NAME[E.biome[i]];
}
Color planetDot(int p, int x, int y){ // the color of one dot on the map of another planet
    float ex = (x + 0.5f)*ES, ey = (y + 0.5f)*ES, h = planetHigh(p, ex, ey); if (h <= 0.5f) return FLOORS[planetFloor(p, ex, ey)].col; const Vector3& r = PLANETS[p].roof; float l = 255*(0.75f + 0.45f*clamp01(h*1.2f - 0.4f)); auto c = [&](float v){ return (unsigned char)std::min(255.f, v*l); }; return { c(r.x), c(r.y), c(r.z), 255 };
}
Color earthColor(int x, int y){ // one dot of the map of the earth
    static const Color B[BI_COUNT] = {{40,96,160,255},{98,166,72,255},{66,126,60,255},{38,112,48,255},{190,172,84,255},{224,190,124,255},{200,108,62,255},{164,170,90,255},{52,104,72,255},{132,134,106,255},{230,238,248,255},{140,160,80,255},{244,166,200,255},
        {168,196,84,255},{120,168,60,255},{84,74,52,255},{222,112,48,255},{132,58,60,255},{44,60,58,255},{88,104,62,255},{244,230,226,255},{160,124,206,255},{236,92,120,255},{206,116,74,255},{196,150,96,255},{146,106,130,255},{48,132,92,255},{58,56,68,255},{70,196,200,255}};
    int i = y*EW+x; float c = E.coast[i]; Color k = c < 0 ? (E.biome[i] == BI_REEF && c > -700 ? Color{58,164,184,255} : (c < -300 ? Color{24,64,124,255} : Color{46,104,166,255})) : B[E.biome[i]]; if (c > 0 && E.high[i] > 0.42f){ float s = E.high[i] - E.high[y*EW + (x+1)%EW]; bool snow = E.high[i] > 0.95f || (E.biome[i] >= BI_TAIGA && E.biome[i] <= BI_ICE); k = snow ? Color{226,232,244,255} : Color{124,112,112,255}; k = lerpC(k, s > 0 ? BLACK : WHITE, std::min(0.45f, fabsf(s)*3)); } if (c > 0 && c < 40) k = lerpC(k, Color{240,226,170,255}, 0.45f); return k;
}
std::vector<Color> planetPix; int planetRows = 0; // the map of the planet you are on. it is worked out a few rows per frame, planetRows = how many are ready
void earthPixel(int x, int y){ // places you have not seen yet are dark
    int i = y*EW+x; if (planet){ Color c = y < planetRows ? planetPix[i] : Color{40,40,60,255}; if (!SV.seen[i]) c = {(unsigned char)(18 + c.r*0.25f), (unsigned char)(18 + c.g*0.25f), (unsigned char)(28 + c.b*0.25f), 255}; earthPix[i] = c; return; }
    Color k = earthColor(x, y); float c = E.coast[i]; if (!SV.seen[i]){ k = c < 0 ? Color{15,23,46,255} : Color{(unsigned char)(20 + k.r*0.27f),(unsigned char)(23 + k.g*0.27f),(unsigned char)(38 + k.b*0.25f),255}; } earthPix[i] = k;
}
void makeEarthPicture(){
    if (earthPix.empty()) earthPix.resize(EW*EH); for (int y = 0; y < EH; y++) for (int x = 0; x < EW; x++) earthPixel(x, y);
    if (!earthTex.id){ Image im = { earthPix.data(), EW, EH, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8 }; earthTex = LoadTextureFromImage(im); SetTextureFilter(earthTex, TEXTURE_FILTER_POINT); SetTextureWrap(earthTex, TEXTURE_WRAP_REPEAT); } else UpdateTexture(earthTex, earthPix.data()); earthTexOld = false;
}
void stepPlanetMap(double most){ // most = how many seconds it may take
    if (!planet || planetRows >= EH || earthTexOld || !earthTex.id) return; planetPix.resize(EW*EH); double t0 = GetTime(); int from = planetRows; do { for (int x = 0; x < EW; x++) planetPix[planetRows*EW + x] = planetDot(planet, x, planetRows); planetRows++; } while (planetRows < EH && GetTime() - t0 < most);
    for (int y = from; y < planetRows; y++) for (int x = 0; x < EW; x++) earthPixel(x, y); UpdateTextureRec(earthTex, {0, (float)from, (float)EW, (float)(planetRows - from)}, &earthPix[from*EW]);
}
void lookAround(float dt){ // new places, new parts of the map
    static float t = 0; t += dt; placeT += dt; if (t < 0.3f) return; t = 0; Vector2 e = earthPos(G.pos); int cx = (int)(e.x/ES), cy = (int)(e.y/ES); bool fresh = false;
    for (int y = -8; y <= 8; y++) for (int x = -10; x <= 10; x++){ if (x*x*0.7f + y*y > 62 || cy+y < 0 || cy+y >= EH) continue; uint8_t& s = SV.seen[(cy+y)*EW + (cx+x+EW)%EW]; if (!s){ s = 1; SV.seenN++; fresh = true; if (!earthPix.empty()) earthPixel((cx+x+EW)%EW, cy+y); } }
    if (fresh && earthTex.id){ int x0 = cx-10, y0 = std::max(0, cy-8), w = 21, h = std::min(EH, cy+9) - y0; if (x0 < 0 || x0+w > EW) UpdateTexture(earthTex, earthPix.data()); else { static std::vector<Color> part; part.resize(w*h); for (int y = 0; y < h; y++) memcpy(&part[y*w], &earthPix[(y0+y)*EW + x0], w*sizeof(Color)); UpdateTextureRec(earthTex, {(float)x0,(float)y0,(float)w,(float)h}, part.data()); } }
    if (planet){ std::string n = whereAmI(e); if (n != placeName){ placeName = n; placeT = 0; } return; }
    { int i = earthDot(e.x, e.y), b = E.biome[i]; if ((E.coast[i] > 0 || b == BI_REEF) && b != BI_OCEAN && !(SV.biomes>>b & 1)){ SV.biomes |= 1u<<b; if (SV.time > 5){ toastSay(std::string("a new climate: ") + BIOME_NAME[b], 2.6f); sfx(SX_FOUND, 0.7f); A.happy = 1; } } }
    std::string n = whereAmI(e); if (n != placeName){ placeName = n; placeT = 0; } float d; int k = nearestPlace(CITIES, NCITY, e, d); if (d < cityR(CITIES[k].kind) && !SV.city[k]){ SV.city[k] = 1; toastSay(std::string("you found ") + CITIES[k].name + "!", 2.6f); sfx(SX_FOUND); A.happy = 1.5f; }
    k = nearestPlace(MARKS, NMARK, e, d); if (d < 95 && !SV.mark[k]){ SV.mark[k] = 1; toastSay(std::string("famous place: ") + MARKS[k].name, 3); sfx(SX_FOUND); A.happy = 2; if (MARKS[k].kind < LM_LAIR) for (int j = 0; j < 12; j++) spawnLoot(G.pos + rndDir()*10, R_GOLD, 25, rndDir()*70); }
}
struct Goal { const char* text; const char* hint; double need; double (*now)(); int gift, much, mark; }; // mark = the place it is about (number in MARKS), or -1
double countOf(const std::vector<uint8_t>& v, int n){ double c = 0; for (int k = 0; k < n && k < (int)v.size(); k++) c += v[k]; return c; }
int stoneKinds(){ int n = 0; for (int r = R_SALT; r <= R_TANZANITE; r++) n += SV.res[r] > 0 && (r <= R_PEARL || r >= R_TIN); return n; } int weaponsMade(){ int n = 0; for (int k = 0; k < NW; k++) n += G.owned[k] && isWep(k); return n; }
// ---- the way to space. nasa opens when every dot of the earth map has been seen
int markOf(int kind){ for (int k = 0; k < NMARK; k++) if (MARKS[k].kind == kind) return k; return 0; } const int NASA_MARK = markOf(LM_NASA), PARTS = 6; int partsDone(){ int n = 0; for (int k = 0; k < PARTS; k++) n += SV.parts>>k & 1; return n; } bool rocketDone(){ return partsDone() == PARTS; } int landedOn(int p){ return (SV.landed>>p & 1) && !(wipe.on && wipe.fly == p); } int planetsSeen(){ int n = 0; for (int k = PL_MERCURY; k <= PL_NEPTUNE; k++) n += landedOn(k); return n; } // it only counts after the landing
int countSeen(const std::vector<uint8_t>& v){ int n = 0; for (uint8_t q : v) n += q != 0; return n; } int earthSeenN = 0; int earthSeen(){ return planet ? earthSeenN : SV.seenN; } bool earthDone(){ return SV.nasa || SV.parts || earthSeen() >= EW*EH; } // earthSeenN = the dots of the earth while you are somewhere else
std::string seenText(){ double p = floor(SV.seenN*1000.0/(EW*EH))/10; return TextFormat("%.1f", !planet && earthDone() ? 100.0 : p); } // never says 100 too early
const float GATE = 122; // how far the closed gate is from the rocket
const uint8_t GOAL_ORDER[] = {0,1,2,3,4,5,6,7,8,9,43,26,37,10,28,38,11,24,25,12,27,39,13,29,40,14,15,16,17,18,19,20,21,22,23,30,31,32,33,34,35,36,41,42}; // which goal comes next. the numbers are saved, so new goals go at the end of GOALS and get a place here
int woodKinds(){ int n = 0; for (int r = 0; r < R_COUNT; r++) n += isWoodRes(r) && SV.res[r] > 0; return n; }
const Goal GOALS[] = {
    {"burn a tree","aim with the mouse, hold left click",30,[]{ return SV.stat[ST_WOOD]; },R_FIBER,20,-1}, {"collect 400 wood","burn more trees, fire jumps to the next one",400,[]{ return SV.stat[ST_WOOD]; },R_SCRAP,6,-1}, {"smash 3 crates","there is a cabin close to your campfire",3,[]{ return SV.stat[ST_CRATES]; },R_SCRAP,12,-1}, {"craft the classic flamethrower","press e",1,[]{ return (double)G.owned[WP_CLASSIC]; },R_COAL,15,-1},
    {"collect 500 stone","now you can burn rock. fly south to the alps",500,[]{ return (double)SV.res[R_STONE]; },R_COPPER,50,-1}, {"collect 200 copper and 200 coal","veins are inside the mountains. a vein melts in a chain",400,[]{ return (double)(std::min(200LL, SV.res[R_COPPER]) + std::min(200LL, SV.res[R_COAL])); },R_COPPER,100,-1}, {"build a forge","press b or right click",1,[]{ return (double)forges; },R_COAL,150,-1}, {"craft the industrial flamethrower","press e next to your forge",1,[]{ return (double)G.owned[WP_INDUSTRIAL]; },R_EMBER,20,-1},
    {"burn 10 cave monsters","they only live in the dark",10,[]{ return SV.stat[ST_MOBS]; },R_EMBER,30,-1}, {"beat the slime king","light the purple altar deep in the alps",1,[]{ return (double)(SV.bosses&1); },R_GOLD,500,14}, {"craft the plasma torch","iron and gold are deep in the mountains",1,[]{ return (double)G.owned[WP_PLASMA]; },R_CRYSTAL,500,-1}, {"beat the frost worm","its lair is in the himalaya",1,[]{ return (double)(SV.bosses>>1&1); },R_TITAN,1000,15}, {"beat the magma heart","inside the volcano krakatoa",1,[]{ return (double)(SV.bosses>>2&1); },R_OBSIDIAN,400,16}, {"craft the inferno cannon","it needs rubies and pink himalayan salt",1,[]{ return (double)G.owned[WP_INFERNO]; },R_EMBER,150,-1}, {"beat absolute zero","at the south pole. bring chilis",1,[]{ return (double)(SV.bosses>>3&1); },R_GOLD,5000,17},
    {"visit 5 cities","",5,[]{ return countOf(SV.city, NCITY); },R_GLASS,300,-1}, {"visit 25 cities","",25,[]{ return countOf(SV.city, NCITY); },R_TITAN,1000,-1}, {"find 3 famous places","pyramids, stonehenge, area 51 ...",3,[]{ return famousFound(); },R_GOLD,500,-1}, {"find all famous places","one of them is under the sea",(double)NFAMOUS,[]{ return famousFound(); },R_CRYSTAL,5000,-1}, {"catch the fever 5 times","burn a lot without a break",5,[]{ return SV.stat[ST_FEVER]; },R_EMBER,60,-1}, {"open 10 chests","",10,[]{ return SV.stat[ST_CHESTS]; },R_GOLD,600,-1}, {"fly once around the earth","",1,[]{ return (double)(fabsf(SV.lonTrip)/WW); },R_CRYSTAL,2000,-1}, {"collect 1000 crystals","",1000,[]{ return (double)SV.res[R_CRYSTAL]; },R_EMBER,80,-1}, {"max out one gear","",1,[]{ double q = 0; for (int k = 0; k < GE_BOAT; k++) q = std::max(q, SV.gear[k]/(double)GEARS[k].max); return q; },R_TITAN,1000,-1},
    {"craft a boat","press e. without it you drown in the sea",1,[]{ return (double)std::min(1, SV.gear[GE_BOAT]); },R_COAL,300,-1}, // number 24, comes before the magma heart (GOAL_ORDER)
    {"collect 300 cherry wood","the sakura woods are in japan. bring a boat",300,[]{ return (double)SV.res[R_CHERRY]; },R_EMBER,60,-1}, {"find 3 kinds of precious stones","open the map (m) and move the mouse over the land",3,[]{ return (double)stoneKinds(); },R_GOLD,400,-1}, {"craft 10 weapons","",10,[]{ return (double)weaponsMade(); },R_EMBER,200,-1}, {"collect 500 pink himalayan salt","in the rock of the himalaya and in tibet",500,[]{ return (double)SV.res[R_SALT]; },R_CRYSTAL,800,-1}, {"visit 10 climates","forest, desert, salt flats, reefs ...",10,[]{ return (double)biomesSeen(); },R_TITAN,500,-1}, {"craft the sun","the best weapon of the earth",1,[]{ return (double)G.owned[WP_SUN]; },R_DIAMOND,2000,-1},
    {"see the whole earth","every dot of the map. the blue arrow on the small map shows what is missing",100,[]{ return earthDone() ? 100.0 : std::min(99.9, floor(earthSeen()*1000.0/(EW*EH))/10); },R_DIAMOND,3000,-1}, {"go to the nasa space center","in florida. the gate is open for you now",1,[]{ return (double)SV.nasa; },R_GOLD,20000,NASA_MARK}, {"build the rocket","press r next to it. it has 6 parts",6,[]{ return (double)partsDone(); },R_EMBER,2000,NASA_MARK},
    {"land on another planet","press r next to your rocket. flying is free now",1,[]{ return (double)planetsSeen(); },R_TITAN,20000,-1}, {"land on all 7 planets","",7,[]{ return (double)planetsSeen(); },R_CRYSTAL,30000,-1}, {"land on the sun","you are made of fire, it can't hurt you",1,[]{ return (double)(landedOn(PL_SUN)); },R_PLASMA,3000,-1},
    {"beat the spider queen","her nest is in the carpathians",1,[]{ return (double)(SV.bosses>>4&1); },R_GARNET,600,bossMark(4)}, {"beat the scorpion king","in the ahaggar mountains, middle of the sahara",1,[]{ return (double)(SV.bosses>>5&1); },R_TOPAZ,800,bossMark(5)}, {"beat the kraken","in the cold sea west of norway. bring a boat",1,[]{ return (double)(SV.bosses>>6&1); },R_MOONSTONE,1500,bossMark(6)}, {"beat the fire dragon","in the drakensberg, south africa",1,[]{ return (double)(SV.bosses>>7&1); },R_TANZANITE,2500,bossMark(7)}, {"visit 100 cities","",100,[]{ return countOf(SV.city, NCITY); },R_PLATINUM,2000,-1}, {"craft 40 weapons","",40,[]{ return (double)weaponsMade(); },R_DIAMOND,3000,-1},
    {"protect what you build","craft the claim wand and mark an area (v)",1,[]{ return (double)std::min<size_t>(1, claims.size()); },R_GLASS,200,-1}
};
const int NGOAL = (int)(sizeof GOALS/sizeof *GOALS); float goalFlash = 0; int goalShown = 0;
void checkGoals(float dt){
    if (G.free){ goalShown = -1; return; } static float t = 0; t += dt; goalFlash = std::max(0.f, goalFlash - dt*0.7f); if (t < 0.4f || deadT >= 0) return; t = 0;
    for (int k = 0; k < NGOAL; k++){ if (SV.goals>>k & 1) continue; if (GOALS[k].now() < GOALS[k].need) continue; SV.goals |= 1ull<<k; goalFlash = 1; toastSay(std::string("goal done: ") + GOALS[k].text, 2.6f); sfx(SX_GOAL); A.happy = 1.5f; for (int j = 0; j < 10; j++) spawnLoot(G.pos + rndDir()*12, GOALS[k].gift, GOALS[k].much/10 + (j < GOALS[k].much%10), rndDir()*80); break; }
    goalShown = -1; static_assert(sizeof GOAL_ORDER == sizeof GOALS/sizeof *GOALS, "every goal needs a place in GOAL_ORDER"); for (int k : GOAL_ORDER) if (goalShown < 0 && !(SV.goals>>k & 1)) goalShown = k;
}


// ---------------- what you see on the screen in survival ----------------
float uS(){ if (TC.on) return std::max(0.4f, std::min(GetScreenHeight()/680.f, GetScreenWidth()/1300.f)); return std::clamp(GetScreenHeight()/1080.f, 0.6f, 2.5f); } // size of the survival menus
void txtO(const char* t, float x, float y, float size, Color c){ float o = std::max(1.f, size*0.07f); for (int e = 0; e < 4; e++) DrawTextEx(fUI, t, {roundf(x)+DX8[e]*o, roundf(y)+DY8[e]*o}, size, size*0.02f, fade(Color{10,8,16,220}, c.a/255.f)); txt(t, x, y, size, c); } // text with an outline
struct Tip { std::string a, b; Color c; float x, y; } tipNow; // the little help window at the mouse, drawn last so nothing covers it
void resTip(int res, const std::string& a, float x, float y){ tipNow = {a, std::string("find it: ") + RES[res].where, RES[res].col, x, y}; }
void drawTip(float u){ if (tipNow.a.empty()) return; float w = std::max((float)tw(tipNow.a.c_str(), 19*u), (float)tw(tipNow.b.c_str(), 16*u)) + 24*u, x = std::clamp(tipNow.x, 6.f, GetScreenWidth() - w - 6.f), y = std::max(6.f, tipNow.y - 62*u); panel({x, y, w, 56*u}); txt(tipNow.a.c_str(), x + 12*u, y + 7*u, 19*u, tipNow.c); txtR(tipNow.b.c_str(), x + 12*u, y + 31*u, 16*u, Color{190,192,210,255}); tipNow.a.clear(); }
void costChips(const std::vector<Cost>& v, float x, float y, float u, bool grey = false){
    for (auto& c : v){ bool ok = have(c.res) >= c.n; icon(c.res, x, y, 24*u, grey ? 0.4f : 1); std::string s = c.n < 10000 ? std::to_string(c.n) : fmt((double)c.n); txtR(s.c_str(), x + 28*u, y + 2*u, 20*u, grey ? Color{120,122,135,255} : (ok ? Color{170,240,170,255} : Color{255,120,100,255})); if (CheckCollisionPointRec(mouseAt(), {x, y, 28*u + tw(s.c_str(), 20*u), 24*u}))resTip(c.res, std::string(RES[c.res].name) + "  " + fmt((double)have(c.res)) + " / " + s, x, y); x += 36*u + tw(s.c_str(), 20*u); }
}
bool craftButton(Rectangle r, int kind, int id, float u, const char* label){
    bool max = isMax(kind, id), forge = needsForge(kind, id) && !nearForge(), pay2 = canPay(costOf(kind, id)), busy = forging.kind == kind && forging.id == id; const char* t = max ? (kind == 0 ? "owned" : "max") : (busy ? "..." : (forge ? "needs forge" : label));
    if (busy) DrawRectangleRounded({r.x, r.y, r.width*clamp01(forging.t/0.72f), r.height}, 0.4f, 8, Color{255,150,40,120}); return button(r, t, !max && !forge && pay2 && forging.kind < 0, (int)(18*u));
}
void drawCraft(){
    int sw = GetScreenWidth(), sh = GetScreenHeight(); float u = uS(), e = easeOut(craftAnim); DrawRectangle(0, 0, sw, sh, Color{0,0,0,(unsigned char)(150*e)}); float w = 1240*u, h = TC.on ? std::min(880*u, sh - 16*u) : 880*u; Rectangle r = { sw/2.f - w/2, sh/2.f - h/2 + (1-e)*50, w, h }; panel(r, e); float x = r.x + 28*u, y = r.y + 20*u; bool forge = nearForge();
    txt("crafting", x, y, 36*u, ACC); const char* f = forge ? "forge is close: everything can be made" : says("tip: the big things need a forge next to you (b to build)"); txtR(f, x + 170*u, y + 12*u, 19*u, forge ? Color{255,190,110,255} : Color{160,162,180,255}); if (button(TC.on ? Rectangle{r.x + r.width - 80*u, r.y + 12*u, 64*u, 52*u} : Rectangle{r.x + r.width - 60*u, r.y + 16*u, 42*u, 42*u}, "x", true, (int)(22*u))) craftOpen = false;
    // all weapons in one list, from the worst to the best. the mouse wheel moves it
    const int LW2 = allWeps(); const float RH = 116*u, top = y + 58*u, seen = TC.on ? h - 206*u : 6*RH - 20*u, most = LW2*RH - 10*u - seen; Rectangle area = { x - 4*u, top, 616*u, seen }; Vector2 mp = mouseAt(); bool inside = CheckCollisionPointRec(mp, area); static bool was = false; if (!was && craftOpen){ int k = 0; while (k < LW2-1 && (G.owned[k] || !canPay(costOf(0, k)))) k++; if (G.owned[k] || !canPay(costOf(0, k))){ k = 0; while (k < LW2-1 && G.owned[k]) k++; } craftScroll = craftWant = std::clamp((k - 1)*RH, 0.f, most); } was = craftOpen; // it opens at the next thing you can make
    if (craftOpen) craftWant += dragIn(area) - wheel()*RH; { static float grab = -1; Rectangle rail = { x + 604*u, top, 16*u, seen }; if (craftOpen && !TC.on && pressedNow() && CheckCollisionPointRec(mp, rail)) grab = 1; if (!mouseHeld()) grab = -1; if (grab > 0) craftWant = clamp01((mp.y - top - 40*u)/(seen - 80*u))*most; } craftWant = std::clamp(craftWant, 0.f, most); craftScroll += (craftWant - craftScroll)*approach(16, uiDt); craftScroll = std::clamp(craftScroll, 0.f, most);
    { float bh = seen*seen/(seen + most); DrawRectangleRounded({x + 606*u, top, 8*u, seen}, 1, 6, Color{60,34,30,255}); DrawRectangleRounded({x + 606*u, top + (seen - bh)*craftScroll/most, 8*u, bh}, 1, 6, ACC); for (int k = 0; k < LW2; k++) if (!G.owned[k] && canPay(costOf(0, k))) DrawRectangleRec({x + 604*u, top + seen*(k + 0.4f)/LW2, 12*u, 5*u}, fade(Color{255,240,150,255}, 0.6f + 0.4f*sinf((float)GetTime()*5))); } // small marks: you can craft these
    BeginScissorMode((int)area.x, (int)area.y, (int)area.width, (int)area.height);
    for (int k = 0; k < LW2; k++){
        float cy = top + k*RH - craftScroll; if (cy > top + seen || cy < top - RH) continue; Rectangle c = { x, cy, 596*u, 106*u }; bool own = G.owned[k], now = G.equipped == k, hov = inside && CheckCollisionPointRec(mp, c); auto cost = costOf(0, k); bool ready2 = !own && canPay(cost) && !(WEAPON_COST[k].forge && !forge); float glow = ready2 ? 0.5f + 0.5f*sinf((float)GetTime()*5) : 0;
        DrawRectangleRounded(c, 0.12f, 8, own ? Color{58,33,26,255} : Color{34,20,20,255}); DrawRectangleRoundedLinesEx(c, 0.12f, 8, 1.6f*u, now ? ACC : lerpC(Color{255,255,255,24}, Color{255,190,80,255}, glow)); DrawCircleGradient((int)(x + 78*u), (int)(cy + 53*u), 56*u, fade(WEAPONS[k].flame, own ? 0.30f : 0.10f), fade(WEAPONS[k].flame, 0));
        drawGunAt(k, {x + (k == 0 ? 42 : 26)*u, cy + (k == 0 ? 60 : 70)*u}, -0.32f, (k == 0 ? 10.f : 7.4f)*u, false, true); if (!own) DrawRectangleRounded({x, cy, 150*u, 106*u}, 0.12f, 8, Color{26,15,15,130}); txtR(TextFormat("%d", k+1), x + 8*u, cy + 5*u, 16*u, Color{170,140,124,255});
        txt(WEAPONS[k].name, x + 158*u, cy + 10*u, 25*u, own ? RAYWHITE : Color{190,192,210,255}); txtR(WEAPON_COST[k].desc, x + 158*u, cy + 40*u, 18*u, Color{150,152,172,255}); int sl = slotOf(k);
        if (!own){ float wide = 0; for (auto& q : cost) wide += 36*u + tw((q.n < 10000 ? std::to_string(q.n) : fmt((double)q.n)).c_str(), 20*u); float fit = std::min(1.f, 436*u/std::max(1.f, wide)); costChips(cost, x + 158*u, cy + 70*u + (1-fit)*12*u, u*fit); } else txtR(now ? (sl >= 0 && !TC.on ? TextFormat("in your hands, on key %d", (sl+1)%10) : "in your hands") : (sl >= 0 ? TextFormat(say("press %d to use it", "in your bag, place %d"), TC.on ? sl+1 : (sl+1)%10) : say("no key yet", "not in your bag")), x + 158*u, cy + 71*u, 18*u, now ? ACC : Color{120,200,130,255});
        if (own && hov && !TC.on){ const char* h = "press 1 to 0 here: put it on that key"; txtR(h, x + 586*u - tw(h, 15*u), cy + 86*u, 15*u, Color{170,150,140,255}); for (int j = 0; j < 10; j++) if (craftOpen && keyHit(keyOf(j))){ int from = slotOf(k), other = G.slot[j]; if (from >= 0) G.slot[from] = other; G.slot[j] = k; sfx(SX_THUD, 0.5f, 9); } }
        Rectangle b = { x + 480*u, cy + 10*u, 106*u, (TC.on ? 48 : 34)*u }; if (!inside) continue; if (!own){ if (craftButton(b, 0, k, u, "craft")) startCraft(0, k, {b.x + b.width/2, b.y + b.height/2}); } else if (!now && button(b, "take", true, (int)(18*u))){ if (sl < 0) newSlot(k); equip(k); } }
    EndScissorMode();
    float gx = x + 624*u; txt("gear", gx, y + (TC.on ? 34 : 30)*u, 22*u, LIGHTGRAY); static float gRoll = 0; Rectangle ga = { gx - 4*u, top, 572*u, seen }; const bool gin = !TC.on || CheckCollisionPointRec(mp, ga); if (TC.on){ float gm = std::max(0.f, (GE_COUNT + 2)*58*u - seen); gRoll = std::clamp(gRoll + dragIn(ga), 0.f, gm); BeginScissorMode((int)ga.x, (int)ga.y, (int)ga.width, (int)ga.height); }
    for (int k = 0; k < GE_COUNT + 2; k++){ // gear, bombs and chili
        bool gear = k < GE_COUNT; int kind = gear ? 1 : (k == GE_COUNT ? 2 : 3), id = gear ? k : 0; float cy = (TC.on ? top - gRoll : y + 62*u) + k*58*u; Rectangle c = { gx, cy, 560*u, 52*u }; DrawRectangleRounded(c, 0.2f, 8, Color{44,26,24,255}); icon(gear ? IC_GEAR + k : (kind == 2 ? IC_BOMB : IC_CHILI), gx + 10*u, cy + 7*u, 38*u);
        const char* n = gear ? GEARS[k].name : (kind == 2 ? "3 bombs" : "2 chilis"); txt(n, gx + 62*u, cy + 4*u, 21*u, RAYWHITE); float nx = gx + 74*u + tw(n, 21*u);
        if (gear) for (int j = 0; j < GEARS[k].max; j++) DrawRectangleRounded({nx + j*15*u, cy + 10*u, 11*u, 11*u}, 0.4f, 4, j < SV.gear[k] ? ACC : Color{88,58,50,255}); else txtR(TextFormat("you have %d", kind == 2 ? SV.bombs : SV.chili), nx, cy + 7*u, 17*u, Color{150,152,172,255});
        bool max = isMax(kind, id); const char* d = gear ? GEARS[k].desc : says(kind == 2 ? "q to throw" : "f to eat, +50 health"); if (max) txtR(d, gx + 62*u, cy + 29*u, 17*u, Color{120,200,130,255}); else { costChips(costOf(kind, id), gx + 62*u, cy + 27*u, u*0.88f); txtR(d, gx + 440*u - tw(d, 15*u), cy + 6*u, 15*u, Color{130,132,152,255}); }
        Rectangle b = { gx + 448*u, cy + 8*u, 102*u, 36*u }; if (craftButton(b, kind, id, u, gear && !((k == GE_BOAT || k == GE_WAND) && !SV.gear[k]) ? "upgrade" : "craft") && gin) startCraft(kind, id, {b.x + b.width/2, b.y + b.height/2}); }
    if (TC.on){ EndScissorMode(); float all = (GE_COUNT + 2)*58*u, bh = seen*seen/all; if (all > seen){ DrawRectangleRounded({gx + 566*u, top, 8*u, seen}, 1, 6, Color{60,34,30,255}); DrawRectangleRounded({gx + 566*u, top + (seen - bh)*gRoll/(all - seen), 8*u, bh}, 1, 6, ACC); } } // there is more below
    { float rx = x, ry = r.y + h - 112*u; DrawRectangleRounded({x - 8*u, ry - 8*u, w - 40*u, 108*u}, 0.14f, 8, Color{24,13,13,255}); int n = 0; for (int k = 0; k < R_COUNT; k++) n += SV.res[k] > 0; float q = 1; for (; q > 0.4f; q -= 0.04f){ float tx = x; int lines = 1; for (int k = 0; k < R_COUNT; k++){ if (!SV.res[k]) continue; float ww = (34*u + tw(fmt((double)SV.res[k]).c_str(), 19*u))*q; if (tx + ww > r.x + w - 40*u){ tx = x; lines++; } tx += ww + 13*u*q; } if (lines*(32*u*q + u) < 100*u) break; } /* so small that everything fits */ for (int k = 0; k < R_COUNT; k++){ if (!SV.res[k]) continue; std::string s = fmt((double)SV.res[k]); float ww = (34*u + tw(s.c_str(), 19*u))*q; if (rx + ww > r.x + w - 40*u){ rx = x; ry += 32*u*q + 1*u; } icon(k, rx, ry, 25*u*q); txt(s.c_str(), rx + 29*u*q, ry + 3*u*q, 19*u*q, RES[k].col); if (CheckCollisionPointRec(mouseAt(), {rx, ry, ww, 28*u*q})) resTip(k, RES[k].name, rx, ry); rx += ww + 13*u*q; } }
    drawTip(u);
}
void drawNewThing(){ // the big moment after you crafted a weapon
    if (newThing.kind < 0) return; int sw = GetScreenWidth(), sh = GetScreenHeight(); float u = uS(), t = newThing.t, in = easeOut(t*3), out = 1 - easeOut((t-2.5f)*2.2f), a = std::min(in, t < 2.5f ? 1.f : out); Vector2 c = { sw/2.f, sh*0.36f }; Color f = WEAPONS[newThing.id].flame;
    DrawRectangle(0, 0, sw, sh, fade(BLACK, 0.45f*a)); BeginBlendMode(BLEND_ADDITIVE); for (int k = 0; k < 14; k++){ float q = k*0.4488f + t*0.35f, L = 420*u*in; Vector2 p = c + Vector2{cosf(q-0.09f), sinf(q-0.09f)}*L, o = c + Vector2{cosf(q+0.09f), sinf(q+0.09f)}*L; DrawTriangle(c, o, p, fade(f, 0.16f*a)); } EndBlendMode();
    float s = (14 + 10*(1-in))*u; drawGunAt(newThing.id, c + Vector2{newThing.id ? -8*s : -7*s, 0}, 0, s, false, true); const char* n = WEAPONS[newThing.id].name; txtO("new weapon", c.x - tw("new weapon", 26*u)/2, c.y + 130*u, 26*u, fade(LIGHTGRAY, a)); txtO(n, c.x - tw(n, 52*u)/2, c.y + 160*u, 52*u, fade(ACC, a)); const char* d = WEAPON_COST[newThing.id].desc; txtO(d, c.x - tw(d, 24*u)/2, c.y + 222*u, 24*u, fade(RAYWHITE, a));
}
Vector2 mapSpot(Rectangle r, Vector2 e){ return { r.x + e.x/WW*r.width, r.y + e.y/WH*r.height }; }
void drawMap(){
    int sw = GetScreenWidth(), sh = GetScreenHeight(); float u = uS(), e = easeOut(mapAnim); if (earthTexOld || !earthTex.id) makeEarthPicture(); DrawRectangle(0, 0, sw, sh, Color{0,0,0,(unsigned char)(190*e)}); float mw = std::min(sw*0.94f, (sh - 150*u)*2), mh = mw/2; Rectangle r = { sw/2.f - mw/2, sh/2.f - mh/2 + 18*u + (1-e)*60, mw, mh }; Vector2 m = mouseAt();
    if (TC.on && button({r.x + r.width - 52*u, r.y - 58*u, 52*u, 48*u}, "x", true, (int)(24*u))) mapOpen = false; txt(PLANETS[planet].name, r.x, r.y - 52*u, 36*u, fade(ACC, e)); const char* tip = G.free ? say("click anywhere to travel there", "tap anywhere to travel there") : says("click a campfire to travel there. move the mouse over the land to see what is there"); txtR(tip, r.x + r.width - (TC.on ? 66*u : 0) - tw(tip, 20*u), r.y - 38*u, 20*u, fade(LIGHTGRAY, e)); DrawRectangleRec({r.x-4*u, r.y-4*u, r.width+8*u, r.height+8*u}, fade(Color{120,62,34,255}, e)); DrawTexturePro(earthTex, {0,0,(float)EW,(float)EH}, r, {0,0}, 0, fade(WHITE, e));
    for (int k = 0; k < 96 && !planet; k++){ float s = sunAt((k+0.5f)/96*WW), x0 = roundf(r.x + k*r.width/96), x1 = roundf(r.x + (k+1)*r.width/96); DrawRectangleRec({x0, r.y, x1-x0, r.height}, fade(Color{4,6,26,255}, 0.42f*(1-s)*e)); } // night
    std::string tag; Vector2 tagAt{0,0}; float best = (TC.on ? 26 : 16)*u; auto hover = [&](Vector2 p, const std::string& s){ float d = len(m - p); if (d < best){ best = d; tag = s; tagAt = p; } };
    for (int k = 0; k < NCITY; k++) if (SV.city[k] && !planet){ Vector2 p = mapSpot(r, lonlat(CITIES[k].lon, CITIES[k].lat)); float s = 4*u; DrawRectangleRec({p.x-s-1, p.y-s-1, 2*s+2, 2*s+2}, BLACK); DrawRectangleRec({p.x-s, p.y-s, 2*s, 2*s}, Color{255,240,210,255}); hover(p, CITIES[k].name); }
    for (int k = 0; k < NMARK; k++){ bool lair = MARKS[k].kind >= LM_LAIR; int b = lair ? MARKS[k].kind - LM_LAIR : 0; bool nasa = k == NASA_MARK, known = SV.mark[k] || nasa || (lair && (SV.goals >> (b == 0 || b == 4 ? 8 : (b == 3 || b == 7 ? 13 : 10)) & 1)); if (!known || planet) continue; Vector2 p = mapSpot(r, lonlat(MARKS[k].lon, MARKS[k].lat)); bool dead = lair && (SV.bosses>>b & 1); icon(lair ? IC_SKULL : nasa ? IC_ROCKET : IC_STAR, p.x - 12*u, p.y - 12*u, 24*u, dead ? 0.4f : 1); hover(p, lair ? (dead ? std::string(BOSS_NAME[b]) + " (beaten)" : std::string(BOSS_NAME[b])) : nasa && !earthDone() ? std::string("nasa space center (closed)") : MARKS[k].name); }
    if (planet){ Vector2 p = mapSpot(r, padOf(planet)); icon(IC_ROCKET, p.x - 13*u, p.y - 22*u, 26*u); for (auto& s : SPOTS) if (s.planet == planet && s.kind){ Vector2 c = lonlat(s.lon, s.lat); if (!SV.seen[std::clamp((int)(c.y/ES), 0, EH-1)*EW + std::clamp((int)(c.x/ES), 0, EW-1)]) continue; Vector2 q = mapSpot(r, c); icon(IC_STAR, q.x - 9*u, q.y - 9*u, 18*u, 0.8f); hover(q, s.name); } }
    if (!planet && !earthDone() && EW*EH - SV.seenN < 9000){ float s = std::max(EW*EH - SV.seenN < 400 ? 13*u : 4*u, r.width/EW), g = 0.5f + 0.5f*sinf((float)GetTime()*6); for (int i = 0; i < EW*EH; i++) if (!SV.seen[i]) DrawRectangleRec({r.x + (i%EW)*r.width/EW - s/2, r.y + (i/EW)*r.height/EH - s/2, s, s}, fade(Color{90,210,255,255}, (0.45f + 0.55f*g)*e)); } // almost done: the last dark dots blink
    int camp = -1; float cb = (TC.on ? 40 : 24)*u; for (int k = 0; k < (int)SV.camps.size(); k++){ Vector2 p = mapSpot(r, {(float)SV.camps[k].x, (float)SV.camps[k].y}); float d = len(m-p); if (d < cb){ cb = d; camp = k; } }
    for (int k = 0; k < (int)SV.camps.size(); k++){ Vector2 p = mapSpot(r, {(float)SV.camps[k].x, (float)SV.camps[k].y}); float s = (k == camp ? 40 : 30)*u*(1 + 0.05f*sinf((float)GetTime()*6 + k)); DrawCircleGradient((int)p.x, (int)p.y, s*1.1f, Color{255,150,40,110}, Color{255,120,30,0}); icon(IC_CAMP, p.x - s/2, p.y - s*0.6f, s); }
    Vector2 me = mapSpot(r, earthPos(G.pos)); float s = 26*u + 3*u*sinf((float)GetTime()*5); DrawCircleV(me, s*0.72f, Color{0,0,0,150}); drawHead(myHead(), {me.x-s/2, me.y-s/2}, s/13, s/13, 0, 0, 0, false, 0);
    if (camp >= 0){ Vector2 e2 = {(float)SV.camps[camp].x, (float)SV.camps[camp].y}; tag = "travel to: " + whereAmI(e2); tagAt = mapSpot(r, e2); if (mapOpen && tapped() && !wipe.on && fight.boss < 0){ mapOpen = false; SV.home = camp; travelTo({e2.x, e2.y + 14}, whereAmI(e2)); } }
    else if (G.free && mapOpen && tapped() && !wipe.on && fight.boss < 0 && CheckCollisionPointRec(m, r)){ Vector2 to = { (m.x - r.x)/r.width*WW, std::clamp((m.y - r.y)/r.height*WH, 40.f, WH - 40.f) }; mapOpen = false; travelTo(to, whereAmI(to)); }
    if (planet && tag.empty() && CheckCollisionPointRec(m, r)){ Vector2 ep = { (m.x - r.x)/r.width*WW, (m.y - r.y)/r.height*WH }; std::string nm = whereAmI(ep); const std::vector<int>& v = PLANETS[planet].res; float w = tw(nm.c_str(), 21*u); for (int k : v) w = std::max(w, 34*u + tw(RES[k].name, 18*u)); w += 28*u; float hh = (40 + v.size()*28)*u; Rectangle q = { std::clamp(TC.on ? m.x - w/2 : m.x + 18*u, 8.f, sw - w - 8.f), TC.on ? std::max(8.f, m.y - hh - 40*u) : std::clamp(m.y + 18*u, 8.f, sh - hh - 8.f), w, hh }; panel(q); txt(nm.c_str(), q.x + 14*u, q.y + 9*u, 21*u, RAYWHITE); for (int k = 0; k < (int)v.size(); k++){ icon(v[k], q.x + 14*u, q.y + (37 + k*28)*u, 23*u); txtR(RES[v[k]].name, q.x + 46*u, q.y + (39 + k*28)*u, 18*u, RES[v[k]].col); } }
    if (!planet && tag.empty() && CheckCollisionPointRec(m, r)){ Vector2 ep = { (m.x - r.x)/r.width*WW, (m.y - r.y)/r.height*WH }; int i = earthDot(ep.x, ep.y), bi = E.biome[i]; if (E.coast[i] > 0 || bi == BI_REEF || E.coast[i] > -120){ // the place under the mouse: its name, its wood and its stones
        static const int8_t WOODS[BI_COUNT] = {R_PALM, R_WOOD, R_WOOD, R_WOOD, R_ACACIA, -1, R_ACACIA, -1, R_PINE, R_PINE, -1, R_WOOD, R_CHERRY, R_BIRCH, R_BAMBOO, R_REDWOOD, R_MAPLE, R_ROSEWOOD, R_EBONY, R_MANGROVE, -1, -1, -1, -1, R_BAOBAB, -1, R_MANGROVE, R_BIRCH, R_CORAL}; int res[9], n = 0; if ((E.coast[i] > 0 || bi == BI_REEF) && WOODS[bi] >= 0) res[n++] = WOODS[bi]; uint8_t g[6]; int ng = gemsAt(ep.x, ep.y, g, 6); for (int k = 0; k < ng; k++) if ((g[k] == M_PEARL) == (E.coast[i] < 0)) res[n++] = DROPS[g[k]].res;
        std::string nm = whereAmI(ep); float w = tw(nm.c_str(), 21*u); for (int k = 0; k < n; k++) w = std::max(w, 34*u + tw(RES[res[k]].name, 18*u)); w += 28*u; float hh = (40 + n*28)*u; Rectangle q = { std::clamp(TC.on ? m.x - w/2 : m.x + 18*u, 8.f, sw - w - 8.f), TC.on ? std::max(8.f, m.y - hh - 40*u) : std::clamp(m.y + 18*u, 8.f, sh - hh - 8.f), w, hh }; panel(q); txt(nm.c_str(), q.x + 14*u, q.y + 9*u, 21*u, RAYWHITE); for (int k = 0; k < n; k++){ icon(res[k], q.x + 14*u, q.y + (37 + k*28)*u, 23*u); txtR(RES[res[k]].name, q.x + 46*u, q.y + (39 + k*28)*u, 18*u, RES[res[k]].col); } } }
    if (!tag.empty()){ float w = tw(tag.c_str(), 22*u) + 28*u; Rectangle q = { std::clamp(tagAt.x - w/2, 8.f, sw - w - 8.f), tagAt.y - 62*u, w, 38*u }; panel(q); txt(tag.c_str(), q.x + 14*u, q.y + 7*u, 22*u, RAYWHITE); }
    if (G.free) return;
    if (planet){ txtR(TextFormat("%s%% of %s seen", seenText().c_str(), PLANETS[planet].name), r.x, r.y + r.height + 14*u, 20*u, fade(LIGHTGRAY, e)); return; } int left = earthDone() ? 0 : EW*EH - SV.seenN; std::string dots = left && left < 60000 ? TextFormat(" (%d dots left)", left) : "";
    txtR(TextFormat("%s%% of the earth seen%s     %d of %d cities     %d of %d famous places     %d of %d climates", seenText().c_str(), dots.c_str(), (int)countOf(SV.city, NCITY), NCITY, (int)famousFound(), NFAMOUS, biomesSeen(), BI_COUNT-1), r.x, r.y + r.height + 14*u, 20*u, fade(LIGHTGRAY, e));
}
// ---------------- the rocket ----------------
// it stands at nasa until you built all 6 parts. after that you can fly to every planet, as often as you want. wipe.fly = where you are flying right now
void enterWorld(Vector2 e); struct RocketPart { const char *name, *desc; std::vector<Cost> cost; };
const RocketPart ROCKET[PARTS] = {
    {"engine","brings the fire",{{R_IRON,80000},{R_COPPER,60000},{R_TITAN,40000},{R_COAL,80000},{R_SULFUR,8000},{R_EMBER,6000}}},
    {"fuel tank","full of ice cold fuel",{{R_ICE,60000},{R_SILVER,20000},{R_CRYSTAL,30000},{R_GLASS,20000},{R_URANIUM,6000}}},
    {"hull","strong enough for space",{{R_IRON,100000},{R_TITAN,60000},{R_STONE,150000},{R_OBSIDIAN,15000},{R_SCRAP,2000},{R_METEORITE,4000}}},
    {"heat shield","so you can land on the sun",{{R_DIAMOND,8000},{R_OBSIDIAN,20000},{R_SALT,8000},{R_AMBER,5000},{R_CORAL,4000}}},
    {"cabin","made of the best woods of the earth",{{R_CHERRY,8000},{R_ROSEWOOD,8000},{R_EBONY,8000},{R_REDWOOD,8000},{R_BAOBAB,8000},{R_BAMBOO,8000},{R_MAPLE,8000}}},
    {"computer","knows the way to every planet",{{R_GOLD,60000},{R_EMERALD,5000},{R_RUBY,5000},{R_SAPPHIRE,5000},{R_JADE,4000},{R_OPAL,3000},{R_PEARL,1500}}},
};
int shipSel = -1; float shipAnim[PARTS] = {}; const float FLY1 = 2.1f, FLY2 = 5.2f, FLY3 = 7.4f; // start, space, landing
bool nasaOpen(){ return earthDone(); }
bool rocketHere(){ return planet || nasaOpen(); }
bool nearShip(){ return G.mode == MODE_SURVIVAL && rocketHere() && !wipe.on && deadT < 0 && len(windowPos(padOf(planet)) - G.pos) < 62; }
bool flying(){ return wipe.on && wipe.fly >= 0; }
void drawRocket(Vector2 b, float s, uint32_t parts, float flame){ // b = the ground under the middle, s = size of one pixel. parts you don't have are only a shadow
    const float T = (float)GetTime(); int part = 0; auto R = [&](float x, float y, float w, float h, Color c){ bool on = parts>>part & 1; if (!on) c = Color{150,170,210,46}; else if (shipAnim[part] > 0) c = lerpC(c, Color{255,220,120,255}, shipAnim[part]); DrawRectangleRec({b.x + x*s, b.y - (y+h)*s, w*s, h*s}, c); };
    const Color O{26,18,34,255}, W1{240,242,250,255}, W2{206,212,228,255}, W3{160,168,192,255}, RD{226,62,48,255}, RD2{166,34,38,255};
    if (flame > 0) for (int k = 0; k < 5; k++){ float l = flame*(20 - k*3.6f)*(0.85f + 0.15f*sinf(T*50 + k*2)), w = 9 - k*1.7f; DrawRectangleRec({b.x - w/2*s, b.y - s, w*s, l*s}, hotColor(0.45f + k*0.13f, 0)); }
    part = 0; R(-4,0,8,2,O); R(-3,1,6,2,Color{92,96,114,255}); R(-5,3,10,3,O); R(-4,3,8,3,Color{70,72,90,255}); R(-4,3,3,3,Color{124,128,150,255});
    part = 2; R(-13,1,3,11,O); R(-12,2,3,9,RD); R(-10,4,3,12,O); R(-9,5,2,10,RD); R(10,1,3,11,O); R(9,2,3,9,RD2); R(7,4,3,12,O); R(7,5,2,10,RD2); // fins
    part = 1; R(-8,6,16,14,O); R(-7,6,14,13,Color{246,150,52,255}); R(-7,6,4,13,Color{255,196,106,255}); R(4,6,3,13,Color{204,104,34,255}); for (int k = 0; k < 3; k++) R(-7,9.f + k*4,14,1,Color{214,116,40,255});
    part = 2; R(-8,19,16,12,O); R(-7,19,14,12,W1); R(-7,19,4,12,WHITE); R(4,19,3,12,W3); R(-7,21,14,3,RD); R(4,21,3,3,RD2); R(-4,26,8,3,W2);
    part = 5; R(-5,26,10,4,O); R(-4,27,8,2,Color{40,90,150,255}); for (int k = 0; k < 4; k++) R(-4.f + k*2,27,1,2,fmodf(T*1.7f + k*0.37f, 1) < 0.5f ? Color{120,255,190,255} : Color{60,150,220,255});
    part = 4; R(-8,31,16,10,O); R(-7,31,14,10,W1); R(4,31,3,10,W3); R(-5,32,10,8,Color{128,72,40,255}); R(-4,32.5f,8,7,O); R(-3.5f,33,7,6,parts>>4 & 1 ? Color{96,190,240,255} : W2); if ((parts>>4 & 1) && flame > 0) drawHead(myHead(), {b.x - 3.25f*s, b.y - 39.3f*s}, s*0.5f, s*0.5f, 0, 0, 0, false, 0); else R(-3,36,2,2,WHITE);
    part = 3; R(-7,41,14,3,O); R(-6,41,12,3,RD); R(-6,44,12,2,O); R(-5,44,10,2,RD); R(-5,46,10,2,O); R(-4,46,8,2,RD); R(-3,48,6,3,O); R(-2,48,4,2,RD); R(-6,41,3,3,Color{255,120,96,255}); R(-4,44,2,4,Color{255,120,96,255}); R(-7,30,14,1.2f,Color{60,52,70,255}); part = 5; R(-0.5f,51,1,4,O); R(-1,55,2,2,sinf(T*5) > 0 ? RED : MAROON);
}
void swapGlobeData(int p){ // puts away the planet you are on and takes out another one. the pieces of land must be packed before
    auto turn = [](Globe& g){ g.packs.swap(packs); g.packAge.swap(packAge); g.tiles.swap(tiles); g.camps.swap(SV.camps); std::swap(g.home, SV.home); g.seen.swap(SV.seen); };
    turn(globes[planet]); planet = p; turn(globes[p]); if (SV.seen.size() != EW*EH || G.free) SV.seen.assign(EW*EH, G.free ? 1 : 0); SV.seenN = countSeen(SV.seen); if (p) earthSeenN = countSeen(globes[0].seen);
    if (SV.camps.empty() && p){ Vector2 a = padOf(p); SV.camps.push_back({(int)a.x + 44, (int)a.y + 4}); } SV.home = std::clamp(SV.home, 0, std::max(0, (int)SV.camps.size()-1)); forges = 0; for (auto& t : tiles) forges += wallOf(t.second) == BL_FORGE;
}
void swapGlobe(int p){ if (p == planet) return; storeAll(); packSome(1<<30); lands.clear(); swapGlobeData(p); earthTexOld = true; planetRows = 0; }
void flyTo(int p){ if (wipe.on || p == planet || fight.boss >= 0) return; const bool jump = G.free && !nearShip(); wipe = Wipe(); if (jump){ wipe.jump = true; wipe.t = FLY1 - 0.45f; } // limitless: you don't have to walk to the rocket
    wipe.on = true; wipe.fly = p; wipe.from = planet; mapOpen = buildOn = craftOpen = false; sfx(SX_WHOOSH, 1, -10); sfx(SX_OVER, 0.6f, -8); }
float flyHigh(){ float t = wipe.t; if (t < FLY1){ float q = clamp01((t - 0.55f)/(FLY1 - 0.55f)); return 460*q*q*q; } if (t < FLY2) return 460; float q = clamp01(1 - (t - FLY2)/(FLY3 - 0.35f - FLY2)); return 460*q*q; } // how high the rocket is
void stepFlight(float dt){
    float before = wipe.t; wipe.t += dt; if (wipe.moved && wipe.t < FLY2 && wipe.t > FLY1 + 0.5f && (tapped() || keyHit(KEY_SPACE) || keyHit(KEY_ENTER))) wipe.t = FLY2;
    if (!wipe.moved && wipe.t > FLY1 + 0.1f){ wipe.moved = true; bool first = !(SV.landed>>wipe.fly & 1); wipe.text = first ? std::string("welcome to ") + PLANETS[wipe.fly].name + "!" : PLANETS[wipe.fly].name; swapGlobe(wipe.fly); SV.landed |= 1u<<planet; enterWorld(padOf(planet) + Vector2{0, 12}); roofR = -30; makeEarthPicture(); }
    if (wipe.jump && !wipe.moved){ G.vel = {0,0}; safeT = 2; return; } bool ground2 = wipe.t < FLY1 || wipe.t > FLY2; Vector2 pad = windowPos(padOf(planet)); G.vel = {0,0}; G.pos = G.pos + (pad + Vector2{0, 12} - G.pos)*approach(6, dt); safeT = 2; hurtCd = 0;
    if (ground2){ float h = flyHigh(); Vector2 at = pad + Vector2{0, 7 - h}; static float acc = 0; acc += dt*150; for (; acc > 1; acc -= 1){ addPuff(P_FIRE, at + Vector2{frandS()*3, 2}, {frandS()*(16 + 130*clamp01(1 - h/26)), std::min(90 + 50*frand(), h*3.5f)}, 0.35f + 0.3f*frand(), 4, 3, 2, 0.9f); if (h < 90 && frand() < 0.5f) addPuff(P_STEAM, pad + Vector2{frandS()*8, 10}, {frandS()*150, frandS()*26}, 0.9f + 0.8f*frand(), 3, 9, 1.6f, 0.6f); if (frand() < 0.3f) addBit(B_HOT, at, {frandS()*60, 40 + 60*frand()}, 0.7f, 1, WHITE, 1); } C.shake = std::max(C.shake, 0.32f*clamp01(1 - h/300)); }
    if (before < FLY2 && wipe.t >= FLY2) sfx(SX_WHOOSH, 1, -7);
    if (wipe.t >= FLY3){ wipe.on = false; wipe.fly = -1; jolt(0.4f); sfx(SX_THUD, 1, -8); sfx(SX_GOAL); A.happy = 2; placeT = 0; toastSay(wipe.text, 3); G.pos = pad + Vector2{0, 24}; unstick(); rings.push_back({pad, 6, 60, 6, Color{255,220,150,255}}); G.autosave = 57; }
}
void stepShip(float dt){ // the gate around nasa, and the parts that glow after you built them
    for (float& a : shipAnim) a = std::max(0.f, a - dt*0.8f); if (planet || wipe.on) return; Vector2 pad = windowPos(padOf(PL_EARTH)), d = G.pos - pad; float l = len(d); static float say2 = 0; say2 -= dt;
    if (nasaOpen()){ if (l < 95 && !SV.nasa) SV.nasa = true; return; } if (l > GATE) return; Vector2 n = l > 1 ? d*(1/l) : Vector2{0,1}; G.pos = pad + n*(GATE + 0.5f); float v = G.vel.x*n.x + G.vel.y*n.y; if (v < 0) G.vel = G.vel - n*(v*1.6f); dashT = 0; for (int k = 0; k < 3; k++) addBit(B_SPARK, G.pos - n*6, n*(40*frand()) + rndDir()*30, 0.4f, 0.9f, Color{120,200,255,255}, 0);
    if (say2 <= 0){ say2 = 4; toastSay(TextFormat("nasa is closed. see the whole earth first: %s%%", seenText().c_str()), 3); sfx(SX_NO); }
}
void drawRocketWorld(bool front){ // front = in front of the player
    if (!rocketHere()) return; Vector2 pad = windowPos(padOf(planet)); if (len(pad - C.p) > 1200) return; if (flying() ? !front : (G.pos.y < pad.y + 6) != front) return; float h = flying() ? flyHigh() : 0; float q = clamp01(1 - h/300); DrawEllipse((int)pad.x, (int)pad.y + 6, 13*q, 4*q, Color{0,0,0,(unsigned char)(90*q)}); drawRocket(pad + Vector2{0, 7 - h}, 1, planet || rocketDone() ? 63 : SV.parts, h > 0 || (flying() && wipe.t < FLY1 && wipe.t > 0.2f) ? 1.f : 0.f);
}
void drawGate(){ if (planet || nasaOpen()) return; Vector2 pad = windowPos(padOf(PL_EARTH)); float l = len(G.pos - pad); if (l > 700) return; float a = 0.35f + 0.65f*clamp01(1 - (l - GATE)/60), g = 0.8f + 0.2f*sinf(gameTime*4); DrawRing(pad, GATE-7, GATE-5.6f, 0, 360, 120, fade(Color{120,200,255,255}, a*g)); DrawRing(pad, GATE-14, GATE-7, 0, 360, 120, fade(Color{70,140,255,255}, a*0.22f*g)); for (int k = 0; k < 24; k++){ float t = k*0.2618f + gameTime*0.12f; Vector2 p = pad + Vector2{cosf(t), sinf(t)}*(GATE - 6.4f); DrawRectangleRec({p.x-1.5f, p.y-1.5f, 3, 3}, fade(Color{210,240,255,255}, a)); } }
// ---- pictures of the planets: small round pixel pictures made from the real maps
Texture2D ballTex[PL_COUNT] = {}; uint32_t ballSeed = 0; const int BALL = 48;
void makeBalls(){
    if (ballSeed == landSeed && ballTex[0].id) return; ballSeed = landSeed; for (int p = 0; p < PL_COUNT; p++){ std::vector<Color> px(BALL*BALL, Color{0,0,0,0});
        for (int y = 0; y < BALL; y++) for (int x = 0; x < BALL; x++){ float u = (x + 0.5f)/BALL*2 - 1, v = (y + 0.5f)/BALL*2 - 1, r2 = u*u + v*v; if (r2 > 1) continue; float z = sqrtf(1 - r2), lat = asinf(v), lon = atan2f(u, z) + (p == PL_EARTH ? 0.2f : p == PL_MARS ? -1.7f : 0.15f); int ex = (int)((lon/6.28319f + 0.5f)*EW + EW)%EW, ey = std::clamp((int)((lat/3.14159f + 0.5f)*EH), 0, EH-1); Color c = p ? planetDot(p, ex, ey) : earthColor(ex, ey); if (p == PL_SATURN && fabsf(v) < 0.06f) c = Color{190,156,100,255};
            float l = p == PL_SUN ? 1.1f + 0.25f*z : 0.35f + 0.85f*clamp01(z*0.55f - u*0.35f - v*0.35f + 0.25f); l = floorf(l*7 + (x+y)%2*0.5f)/7; auto f = [&](unsigned char k){ return (unsigned char)std::min(255.f, k*l); }; px[y*BALL+x] = {f(c.r), f(c.g), f(c.b), 255}; }
        if (ballTex[p].id) UpdateTexture(ballTex[p], px.data()); else { Image im = { px.data(), BALL, BALL, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8 }; ballTex[p] = LoadTextureFromImage(im); SetTextureFilter(ballTex[p], TEXTURE_FILTER_POINT); } }
}
void drawBall(int p, Vector2 c, float d, float a = 1){ // one planet, d = how wide
    if (p == PL_SUN) for (int k = 0; k < 4; k++) DrawCircleV(c, d*(0.54f + k*0.06f + 0.012f*sinf((float)GetTime()*2 + k)), fade(Color{255,150,40,255}, a*(0.22f - k*0.05f))); auto ring = [&](bool front){ if (p != PL_SATURN) return; float s = d/BALL*2; for (float x = -d*1.12f; x < d*1.12f; x += s) for (int k = 0; k < 3; k++){ static const Color K[3] = {{226,204,160,255},{180,156,116,255},{240,226,196,255}}; float R = d*(0.74f + k*0.17f), W2 = d*0.13f, q = 1 - x*x/(R*R); if (q <= 0) continue; float y = sqrtf(q)*R*0.24f, in = R - W2 > fabsf(x) ? sqrtf(1 - x*x/((R-W2)*(R-W2)))*(R-W2)*0.24f : 0, h = std::max(s, y - in); DrawRectangleRec({c.x + x, front ? c.y + in : c.y - in - h, s + 0.5f, h}, fade(K[k], a)); } };
    ring(false); DrawTexturePro(ballTex[p], {0,0,(float)BALL,(float)BALL}, {c.x - d/2, c.y - d/2, d, d}, {0,0}, 0, fade(WHITE, a)); ring(true);
}
void drawStars(Rectangle r, float move, float a, float streak){ for (int k = 0; k < 190; k++){ uint32_t h = hash32(k*7919 + 3); float deep = 0.3f + (h>>20)%100*0.007f, s = std::max(1.f, r.height/540*(deep > 0.8f ? 2.f : 1.2f)), x = r.x + (h%1000)/1000.f*r.width, y = r.y + fmodf((h>>10)%1000/1000.f*r.height + move*deep*r.height, r.height), l = std::min(s + streak*deep*r.height*0.10f, r.y + r.height - y); DrawRectangleRec({x, y, s, l}, fade(k%7 ? Color{226,232,255,255} : Color{255,214,150,255}, a*(0.35f + 0.65f*deep)*(0.8f + 0.2f*sinf((float)GetTime()*3 + k)))); } }
void drawFlight(){ // space between two planets
    float t = wipe.t, a = t < FLY2 ? clamp01((t - FLY1 + 0.45f)/0.45f) : 1 - clamp01((t - FLY2)/0.5f); if (a <= 0) return; makeBalls(); float sw = (float)GetScreenWidth(), sh = (float)GetScreenHeight(), u = uS(), q = clamp01((t - FLY1)/(FLY2 - FLY1)), e = q*q*(3 - 2*q); DrawRectangle(0, 0, (int)sw, (int)sh, fade(Color{6,6,18,255}, a)); drawStars({0,0,sw,sh}, t*0.9f, a, clamp01(sinf(q*3.14159f))); // stars fly by
    float d0 = sh*(0.30f + PLANETS[wipe.from].size*0.004f), d1 = sh*(0.30f + PLANETS[wipe.fly].size*0.004f); drawBall(wipe.from, {sw/2, sh*(1.02f + 1.1f*e)}, d0*(1.7f - 0.9f*e), a); drawBall(wipe.fly, {sw/2, sh*(-0.75f + 0.92f*e)}, d1*(0.35f + 1.1f*e), a); float s = sh/170; Vector2 b = {sw/2 + sinf(t*3)*s*1.4f, sh*0.70f + sinf(t*2.1f)*s*1.5f}; if (t < FLY2 + 0.3f) drawRocket(b, s, 63, 1.2f);
    const char* n = TextFormat("to %s", PLANETS[wipe.fly].name); txtO(n, sw/2 - tw(n, 46*u)/2, sh*0.84f, 46*u, fade(Color{255,230,170,255}, a)); const char* o = PLANETS[wipe.fly].text; txtO(o, sw/2 - tw(o, 24*u)/2, sh*0.84f + 58*u, 24*u, fade(RAYWHITE, a)); const char* z = says("click to skip"); txtR(z, sw - tw(z, 17*u) - 24*u - TC.edge, sh - 40*u, 17*u, fade(GRAY, a));
}
void drawShip(){ // the window of the rocket: first the parts you have to build, then the map of the solar system
    makeBalls(); int sw = GetScreenWidth(), sh = GetScreenHeight(); float u = uS(), e = easeOut(mapAnim), T = (float)GetTime(); Vector2 m = mouseAt(); DrawRectangle(0, 0, sw, sh, Color{4,4,14,(unsigned char)(242*e)}); drawStars({0,0,(float)sw,(float)sh}, T*0.004f, e, 0); float up = (1-e)*60; const bool live = mapOpen && !wipe.on;
    if (TC.on && button({sw - TC.edge - 70*u, 16*u, 54*u, 50*u}, "x", true, (int)(24*u))) mapOpen = false; touchUI({0,0,(float)sw,(float)sh});
    if (!rocketDone()){ // ---- building
        const float W2 = std::min(sw - 2*TC.edge - 30*u, 1240*u), RH = std::min(118*u, (sh - 190*u)/PARTS), x = sw/2.f - W2/2, y = std::max(100*u, sh/2.f - PARTS*RH/2 + 24*u) + up; txt("build the rocket", x, y - 76*u, 38*u, fade(ACC, e)); const char* s = TextFormat("%d of %d parts. you only build it once, then you can fly to all planets for free", partsDone(), PARTS); txtR(s, x, y - 34*u, 20*u, fade(LIGHTGRAY, e)); panel({x, y, 280*u, PARTS*RH - 10*u}, e); drawRocket({x + 140*u, y + PARTS*RH - 60*u}, std::min(8.4f*u, (PARTS*RH - 100*u)/60), SV.parts, 0);
        for (int k = 0; k < PARTS; k++){ const RocketPart& p = ROCKET[k]; bool has = SV.parts>>k & 1, can = !has && canPay(p.cost); Rectangle r = { x + 296*u, y + k*RH, W2 - 296*u, RH - 10*u }; panel(r, e); if (shipAnim[k] > 0) DrawRectangleRounded(r, 0.15f, 8, fade(Color{255,210,110,255}, shipAnim[k]*0.6f)); txt(p.name, r.x + 18*u, r.y + 10*u, 26*u, has ? Color{150,240,150,255} : RAYWHITE); txtR(p.desc, r.x + 34*u + tw(p.name, 26*u), r.y + 16*u, 18*u, Color{160,162,184,255}); costChips(p.cost, r.x + 18*u, r.y + r.height - 38*u, u, has);
            Rectangle b = { r.x + r.width - 134*u, r.y + r.height/2 - 26*u, 118*u, 52*u }; if (button(b, has ? "done" : "build", can && live, (int)(21*u))){ pay(p.cost); SV.parts |= 1u<<k; shipAnim[k] = 1; uiBurst({b.x + b.width/2, b.y + b.height/2}, 90, 520*u, Color{255,190,80,255}); uiBurst({x + 140*u, y + PARTS*RH/2}, 90, 420*u, Color{255,240,190,255}); sfx(SX_GOAL); jolt(0.3f); G.autosave = 57; if (rocketDone()){ shipSel = PL_MARS; toastSay("the rocket is ready! where do you want to fly?", 4); } } }
        drawTip(u); return; }
    // ---- the solar system
    float top = 104*u + up, bh = 178*u, low = sh - bh - 22*u, mid = (top + low)/2 + 6*u, big = std::min(1.f*u, (low - top)/330), x0 = TC.edge + 20*u, W3 = sw - 2*x0; txt("where do you want to fly?", x0 + 10*u, 24*u + up, 38*u, fade(ACC, e)); txtR("your rocket is yours forever: every flight is free", x0 + 10*u, 68*u + up, 20*u, fade(LIGHTGRAY, e)); int over = -1; Vector2 at[PL_COUNT]; float dia[PL_COUNT];
    for (int p = 0; p < PL_COUNT; p++){ const PlanetInfo& I = PLANETS[p]; dia[p] = I.size*1.9f*std::min(big, W3/1840); at[p] = {x0 + I.orbit*W3, mid + (p == PL_SUN ? 0 : sinf(p*2.3f + 0.6f)*34*big)}; } dia[PL_SUN] = 330*big; at[PL_SUN].x = x0 + dia[PL_SUN]*0.10f;
    for (int p = PL_EARTH; p < PL_SUN; p++){ float R = at[p].x - at[PL_SUN].x; for (int k = -30; k <= 30; k++){ float an = k*0.03f; Vector2 q = {at[PL_SUN].x + cosf(an)*R, mid + sinf(an)*R}; if (q.y > top - 10*u && q.y < low && k%2) DrawRectangleRec({q.x, q.y, 2*u, 2*u}, fade(Color{120,130,190,255}, 0.5f*e)); } }
    for (int p = 0; p < PL_COUNT; p++) if (len(m - at[p]) < std::max(dia[p]*0.5f, 26*u) + 6*u && !(p == PL_SUN && m.x > at[p].x + dia[p]*0.55f)) over = p; if (over >= 0 && live && tapped()){ shipSel = over; sfx(SX_TICK); } if (shipSel < 0 || shipSel >= PL_COUNT) shipSel = planet == PL_EARTH ? PL_MARS : PL_EARTH;
    for (int p = 0; p < PL_COUNT; p++){ float d = dia[p]*(p == over ? 1.10f : 1.f); drawBall(p, at[p], d, e); if (p == shipSel) DrawRing(at[p], d*0.5f + (p == PL_SATURN ? d*0.66f : 7*u), d*0.5f + (p == PL_SATURN ? d*0.66f : 7*u) + 3*u, T*40, T*40 + 290, 60, fade(ACC, e)); const char* n = PLANETS[p].name; float f = 20*u, ny = std::min(at[p].y + dia[p]*0.5f + 14*u, low - 30*u), nx = p == PL_SUN ? x0 + 14*u : at[p].x - tw(n, f)/2; txtO(n, std::max(x0, std::min(nx, sw - x0 - tw(n, f))), ny, f, fade(p == shipSel ? ACC : RAYWHITE, e)); if (p == planet){ float s = 26*u; drawHead(myHead(), {at[p].x - s/2 + (p == PL_SUN ? dia[p]*0.2f : 0), at[p].y - s/2 + 2*u*sinf(T*4)}, s/13, s/13, 0, 0, 0, false, 0); } }
    const PlanetInfo& I = PLANETS[shipSel]; Rectangle r = {x0, low + up, W3, bh}; panel(r, e); drawBall(shipSel, {r.x + 92*u, r.y + bh/2}, shipSel == PL_SATURN ? 76*u : shipSel == PL_SUN ? 100*u : 124*u, e); float tx = r.x + 190*u; txt(I.name, tx, r.y + 14*u, 32*u, fade(RAYWHITE, e)); bool been = shipSel == PL_EARTH || (SV.landed>>shipSel & 1); int seen = shipSel == planet ? SV.seenN : shipSel == PL_EARTH ? earthSeen() : been ? countSeen(globes[shipSel].seen) : 0;
    const char* st = shipSel == planet ? "you are here" : been ? TextFormat("%.1f%% seen", floor(seen*1000.0/(EW*EH))/10) : "new!"; txtR(st, tx + tw(I.name, 32*u) + 18*u, r.y + 25*u, 19*u, fade(been ? Color{170,172,192,255} : Color{255,210,90,255}, e)); txtR(I.text, tx, r.y + 54*u, 20*u, fade(LIGHTGRAY, e)); float cx = tx; for (int k : I.res){ icon(k, cx, r.y + 92*u, 28*u, e); txtR(RES[k].name, cx + 34*u, r.y + 96*u, 18*u, fade(RES[k].col, e)); cx += 54*u + tw(RES[k].name, 18*u); }
    { txtR("danger in the caves", tx, r.y + 136*u, 17*u, fade(GRAY, e)); float dx = tx + tw("danger in the caves", 17*u) + 14*u; for (int k = 0; k < 5; k++) icon(IC_SKULL, dx + k*27*u, r.y + 132*u, 23*u, k < I.danger ? e : 0.15f*e); }
    if (button({r.x + r.width - 208*u, r.y + bh/2 - 34*u, 188*u, 68*u}, shipSel == planet ? "you are here" : "fly there", live && shipSel != planet, (int)((shipSel == planet ? 20 : 27)*u))) flyTo(shipSel);
}
Rectangle buildSlot(int k){ float u = uS(), s = 62*u, w = (BL_COUNT+1)*(s + 8*u); return { GetScreenWidth()/2.f - w/2 + k*(s + 8*u), GetScreenHeight() - s - 26*u, s, s }; }
void takeWand(){ if (!SV.gear[GE_WAND]){ toastSay(say("craft the claim wand first  (e). it is cheap", "craft the claim wand first. it is cheap"), 2); sfx(SX_NO); return; } wandOn = true; claimStart = false; sfx(SX_TICK); }
void drawBuildBar(float dt){
    float u = uS(); Rectangle a = buildSlot(0), z = buildSlot(BL_COUNT); panel({a.x - 14*u, a.y - 44*u, z.x + z.width - a.x + 28*u, a.height + 58*u}); static const BlockInfo WI = {"claim wand","",{},false}; const BlockInfo& bi = wandOn ? WI : BLOCKS[buildBlock]; txt(bi.name, a.x, a.y - 36*u, 22*u, ACC); std::vector<Cost> v; for (auto& c : bi.cost) if (c.n && !G.free) v.push_back(c); costChips(v, a.x + tw(bi.name, 22*u) + 18*u, a.y - 37*u, u);
    touchUI({a.x - 14*u, a.y - 44*u, z.x + z.width - a.x + 28*u, a.height + 70*u}); std::string d = wandOn ? wandTip() : bi.desc[0] ? bi.desc : TC.on ? (TC.erase ? "tap what you want to remove" : "tap where you want it") : G.free ? "left click: place   right click: remove   g: done" : "left click: place   right click: remove   b: done"; txtR(d.c_str(), z.x + z.width - tw(d.c_str(), 16*u), a.y - 32*u, 16*u, Color{150,152,172,255});
    for (int k = 0; k < BL_COUNT; k++){ Rectangle r = buildSlot(k); bool on = k == buildBlock && !wandOn; DrawRectangleRounded(r, 0.18f, 6, on ? Color{70,44,24,255} : Color{44,26,24,255}); float c = r.width*0.62f/TS; for (int y = 0; y < TS; y++) for (int x = 0; x < TS; x++){ int m = tileCell(k, x, y); if (!m) continue; Color q = BLOCKS[k].floor ? floorColor(m, x, y, hash2(x,y,4)) : MATS[m].col; q.a = 255; float sh2 = (int)(hash2(x,y,5)%30) - 15; auto f = [&](int o){ return (unsigned char)std::clamp((int)(o + sh2), 0, 255); }; DrawRectangleRec({r.x + r.width*0.19f + x*c, r.y + r.width*0.24f + y*c, c+0.5f, c+0.5f}, {f(q.r),f(q.g),f(q.b),255}); }
        if (!TC.on) txtR(TextFormat("%d", (k+1)%10), r.x + 6*u, r.y + 3*u, 15*u, on ? ACC : Color{150,152,172,255}); if (on) DrawRectangleRoundedLinesEx(r, 0.18f, 6, 2*u, ACC); if (!paused && !craftOpen && !mapOpen && CheckCollisionPointRec(mouseAt(), r) && tapped()){ buildBlock = k; wandOn = claimStart = false; TC.erase = false; sfx(SX_TICK); } }
    { Rectangle r = buildSlot(BL_COUNT); bool own = SV.gear[GE_WAND] > 0; DrawRectangleRounded(r, 0.18f, 6, wandOn ? Color{70,44,24,255} : Color{44,26,24,255}); icon(IC_GEAR + GE_WAND, r.x + r.width*0.2f, r.y + r.height*0.22f, r.width*0.62f, own ? 1.f : 0.3f); if (!TC.on) txtR("v", r.x + 6*u, r.y + 3*u, 15*u, wandOn ? ACC : Color{150,152,172,255}); if (wandOn) DrawRectangleRoundedLinesEx(r, 0.18f, 6, 2*u, ACC); if (!paused && !craftOpen && !mapOpen && CheckCollisionPointRec(mouseAt(), r) && tapped()){ TC.erase = false; takeWand(); } }
    drawTip(u);
}
void drawTileGhost(){ // the block under the mouse, before you place it
    if (!buildOn || wandOn || overUI || paused || craftOpen || mapOpen || (TC.on && !TC.drawing)) return; Vector2 c = tileAt(mouseW); bool ok = canBuild(buildBlock, c), mine = tileNow(c) != 255; float a = 0.55f + 0.15f*sinf(gameTime*7);
    for (int y = 0; y < TS; y++) for (int x = 0; x < TS; x++) if (int m = tileCell(buildBlock, x, y)){ Color q = BLOCKS[buildBlock].floor ? FLOORS[m].col : MATS[m].col; DrawRectangleRec({c.x+x, c.y+y, 1, 1}, fade(ok ? q : Color{255,70,60,255}, ok ? a : 0.35f)); } DrawRectangleLinesEx({c.x-0.4f, c.y-0.4f, TS+0.8f, TS+0.8f}, 0.4f, ok ? Color{180,255,180,255} : (mine ? Color{120,220,255,255} : Color{255,90,80,255}));
}
void drawHud(float dt){
    int sw = GetScreenWidth(), sh = GetScreenHeight(); float u = uS(), slide = (1-easeOut(menuT*2.2f - 0.3f))*150*u + (TC.on && barShown() ? 4000 : 0), T = (float)GetTime(), m = 16*u, L = m + TC.edge; drawAir(u); const bool behind = paused || craftOpen || mapOpen; // a window is open on top: fingers there are not for the things below
    if (hurtCd > 0.2f || SV.hp < maxHp()*0.3f){ float a = std::max(clamp01((hurtCd-0.2f)*2)*0.5f, SV.hp < maxHp()*0.3f && deadT < 0 ? 0.22f + 0.12f*sinf(T*6) : 0.f); int b = (int)(sh*0.22f); Color c = fade(Color{200,20,20,255}, a), z = fade(c, 0); DrawRectangleGradientV(0,0,sw,b,c,z); DrawRectangleGradientV(0,sh-b,sw,b,z,c); DrawRectangleGradientH(0,0,b,sh,c,z); DrawRectangleGradientH(sw-b,0,b,sh,z,c); }
    if (feverT > 0){ float a = std::min(1.f, feverT)*(0.30f + 0.06f*sinf(T*9)); int b = (int)(sh*0.16f); Color c = fade(Color{255,130,20,255}, a), z = fade(c, 0); DrawRectangleGradientV(0,0,sw,b,c,z); DrawRectangleGradientH(0,0,b,sh,c,z); DrawRectangleGradientH(sw-b,0,b,sh,z,c); hudFire.step(paused ? 0 : dt, 0.75f*std::min(1.f, feverT)); hudFire.draw({0, sh - hudFire.h*(float)sw/hudFire.w, (float)sw, hudFire.h*(float)sw/hudFire.w}, 0.9f); }
    // place, time, health, fever
    float pw = 380*u; panel({L, m-slide, pw, (G.free ? 50 : 118)*u}); txt(placeName.c_str(), L + 18*u, m + 11*u - slide, std::min(26*u, 26*u*(pw - 150*u)/std::max(1.f, (float)tw(placeName.c_str(), 26*u))), ACC); float h = hourAt(earthPos(G.pos).x); const char* clock = TextFormat("%02d:%02d", (int)h, (int)(fmodf(h,1)*6)*10); if (!planet) txtR(clock, L + pw - 18*u - tw(clock, 20*u), m + 14*u - slide, 20*u, LIGHTGRAY);
    { Vector2 c = { L + pw - 92*u, m + 24*u - slide }; float s = sunAt(earthPos(G.pos).x); DrawCircleV(c, 8*u, lerpC(Color{170,186,230,255}, Color{255,214,80,255}, s)); if (s < 0.4f) DrawCircleV(c + Vector2{4*u,-3*u}, 7*u, UI_BG); }
    if (G.free && !TC.on) txtO("f flame   b draw   x erase   g blocks   q bomb   m map   r space   space dash", L + 4*u, m + 62*u - slide, 20*u, Color{230,218,208,245});
    if (!G.free){ int hearts = (int)(maxHp()/20); static float shownHp = 100; shownHp += (SV.hp - shownHp)*approach(10, dt); for (int k = 0; k < hearts; k++){ float f = clamp01(shownHp/20 - k), s = 27*u*(1 + (f > 0 && f < 1 ? 0.08f*sinf(T*8) : 0) + 0.25f*std::max(0.f, A.hurt)); float hx = L + 18*u + k*33*u, hy = m + 47*u - slide; DrawTexturePro(iconTex.id ? iconTex : (makeIcons(), iconTex), {IC_HEARTS*10.f,0,9,9}, {hx, hy, 27*u, 27*u}, {0,0}, 0, Color{60,40,60,255}); if (f > 0) DrawTexturePro(iconTex, {IC_HEARTS*10.f,0,9*f,9}, {hx - (s-27*u)/2, hy - (s-27*u)/2, s*f, s}, {0,0}, 0, WHITE); }
    txtR(feverT > 0 ? "FEVER" : "fever", L + 18*u, m + 84*u - slide, 18*u, feverT > 0 ? Color{255,200,90,255} : Color{170,170,190,255}); bar({L + 80*u, m + 88*u - slide, pw - 100*u, 12*u}, fever, feverT > 0 ? lerpC(Color{255,120,20,255}, Color{255,230,120,255}, 0.5f + 0.5f*sinf(T*14))  : Color{255,120,40,255}); }
    // what you carry: only the things you got last, everything is in the craft window (e)
    float ry = m + 132*u, rx = L - slide; static bool show[R_COUNT]; { int room = std::max(4, (int)((sh - (TC.on ? 300 : 150)*u - ry)/(36*u))), n = 0; int o[R_COUNT]; for (int k = 0; k < R_COUNT; k++){ show[k] = false; if (SV.res[k]) o[n++] = k; } std::stable_sort(o, o + n, [](int a, int b){ return resWhen[a] > resWhen[b]; }); for (int k = 0; k < std::min(n, room); k++) show[o[k]] = true; }
    for (int k = 0; k < R_COUNT; k++){ if (!SV.res[k] || !show[k]) continue; float p = chipPulse[k]; std::string s = fmt((double)SV.res[k]); if (ry > sh - (TC.on ? 290 : 150)*u){ ry = m + 132*u; rx += 124*u; } DrawRectangleRounded({rx, ry, 116*u + 6*u*p, 32*u}, 0.4f, 6, lerpC(Color{27,15,15,195}, fade(RES[k].col, 0.75f), p*0.55f)); float is = (24 + 8*p)*u; icon(k, rx + 18*u - is/2, ry + 16*u - is/2, is); txt(s.c_str(), rx + 38*u, ry + (6 - 2*p)*u, (20 + 3*p)*u, lerpC(Color{226,228,240,255}, WHITE, p)); ry += 36*u; }
    // minimap
    float mm = 208*u; Rectangle mr = { sw - mm - L, m - slide, mm, mm }; panel({mr.x - 5*u, mr.y - 5*u, mm + 10*u, mm + 10*u}); if (TC.on){ touchUI(mr); if (tapped() && !behind && CheckCollisionPointRec(mouseAt(), mr)) tapKey(KEY_M); } if (earthTexOld || !earthTex.id){ static float wait = 0; wait += dt; if (!earthTex.id || wait > 0.8f){ wait = 0; makeEarthPicture(); } }
    Vector2 me = earthPos(G.pos); const float ZD = 44; Rectangle src = { me.x/ES - ZD/2, std::clamp(me.y/ES - ZD/2, 0.f, EH-ZD), ZD, ZD }; BeginScissorMode((int)mr.x, (int)mr.y, (int)mm, (int)mm); DrawTexturePro(earthTex, src, mr, {0,0}, 0, WHITE); auto onMini = [&](Vector2 e){ return Vector2{ mr.x + (wrapD(e.x - me.x)/ES + ZD/2)/ZD*mm, mr.y + (e.y/ES - src.y)/ZD*mm }; };
    for (int k = 0; k < NCITY; k++) if (SV.city[k] && !planet){ Vector2 p = onMini(lonlat(CITIES[k].lon, CITIES[k].lat)); DrawRectangleRec({p.x-3*u, p.y-3*u, 6*u, 6*u}, Color{255,240,210,255}); } for (auto& c : SV.camps){ Vector2 p = onMini({(float)c.x,(float)c.y}); icon(IC_CAMP, p.x-9*u, p.y-11*u, 18*u); }
    int gm = goalShown >= 0 && !planet ? GOALS[goalShown].mark : -1; auto edge = [&](Vector2 e){ Vector2 p = onMini(e), c = {mr.x+mm/2, mr.y+mm/2}, d = p - c; float l = std::max(fabsf(d.x), fabsf(d.y)), lim = mm/2 - 12*u; return l > lim ? c + d*(lim/l) : p; }; if (rocketHere()){ Vector2 p = planet ? edge(padOf(planet)) : onMini(padOf(0)); icon(IC_ROCKET, p.x-9*u, p.y-14*u, 18*u); }
    if (!planet && !earthDone() && (goalShown == 31 || SV.seenN > EW*EH*0.9)){ // a blue arrow to the closest place you have not seen
        static float wait = 0; static int at = -1; wait -= dt; if (wait <= 0 || at < 0 || SV.seen[at]){ wait = 1; at = -1; int cx = (int)(me.x/ES), cy = (int)(me.y/ES); float best = 1e9f; for (int d = 0; d < EH && d < best; d++) for (int s = -1; s <= 1; s += 2){ int y = cy + d*s; if (y < 0 || y >= EH || (!d && s > 0)) continue; for (int x = 0; x < EW; x++) if (!SV.seen[y*EW+x]){ int dx = abs(x - cx); dx = std::min(dx, EW - dx); float l = sqrtf((float)(dx*dx + d*d)); if (l < best){ best = l; at = y*EW+x; } } } }
        if (at >= 0){ Vector2 e = {(at%EW + 0.5f)*ES, (at/EW + 0.5f)*ES}, p = edge(e), d = norm(p - Vector2{mr.x+mm/2, mr.y+mm/2}), n = {-d.y, d.x}; float s = (9 + 2*sinf(T*7))*u; DrawTriangle(p + d*s*1.3f + d*(2*u), p - n*(s + 2*u) - d*s, p + n*(s + 2*u) - d*s, BLACK); DrawTriangle(p + d*s, p - n*s*0.8f - d*s*0.7f, p + n*s*0.8f - d*s*0.7f, Color{90,210,255,255}); } }
    if (gm >= 0){ Vector2 p = onMini(lonlat(MARKS[gm].lon, MARKS[gm].lat)), c = {mr.x+mm/2, mr.y+mm/2}, d = p - c; float l = std::max(fabsf(d.x), fabsf(d.y)), lim = mm/2 - 12*u; if (l > lim) p = c + d*(lim/l); icon(gm == NASA_MARK ? IC_ROCKET : IC_SKULL, p.x-9*u, p.y-9*u, 18*u, 0.7f + 0.3f*sinf(T*6)); }
    { Vector2 p = onMini(me); DrawCircleV(p, 5.5f*u, BLACK); DrawCircleV(p, 4*u, Color{255,212,40,255}); Vector2 d = {cosf(A.gun), sinf(A.gun)}; DrawLineEx(p, p + d*(11*u), 2.5f*u, Color{255,240,190,255}); } EndScissorMode();
    // the next goal
    if (goalShown >= 0){ const Goal& g = GOALS[goalShown]; double v = std::min(g.need, g.now()); float gw = 344*u, gh = (g.hint[0] ? 92 : 70)*u; Rectangle r = { sw - gw - L, mr.y + mm + 16*u, gw, gh }; panel(r); if (goalFlash > 0) DrawRectangleRounded(r, 0.2f, 8, fade(Color{255,220,110,255}, goalFlash*0.6f)); float ts = std::min(21*u, 21*u*(gw - 32*u)/std::max(1.f, (float)tw(g.text, 21*u))); txt(g.text, r.x + 16*u, r.y + 11*u, ts, RAYWHITE); if (g.hint[0]){ float hs = std::min(16*u, 16*u*(gw - 32*u)/std::max(1.f, (float)tw(says(g.hint), 16*u))); txtR(says(g.hint), r.x + 16*u, r.y + 38*u, hs, Color{164,166,186,255}); }
        bar({r.x + 16*u, r.y + gh - 22*u, gw - 32*u - 70*u, 9*u}, (float)(v/g.need), Color{255,190,70,255}); std::string s = g.need > 1 ? fmt(v) + "/" + fmt(g.need) : (gm >= 0 ? TextFormat("%.0f px", len({wrapD(lonlat(MARKS[gm].lon,MARKS[gm].lat).x - me.x), lonlat(MARKS[gm].lon,MARKS[gm].lat).y - me.y})) : ""); txtR(s.c_str(), r.x + gw - 16*u - tw(s.c_str(), 16*u), r.y + gh - 26*u, 16*u, LIGHTGRAY); }
    if (nearShip() && !behind && !TC.on && !G.free){ const char* k = rocketDone() ? "press r to fly" : "press r to build the rocket"; float f = 28*u; txtO(k, sw/2.f - tw(k, f)/2, sh - 190*u + 3*u*sinf(T*4), f, Color{255,226,150,255}); }
    // weapons and the heat bar
    if (buildOn) drawBuildBar(dt); else if (!G.free){ int slot[12], n = 0, last = 4; for (int k = 0; k < 10; k++) if (G.slot[k] >= 0) last = std::max(last, k); for (; n <= last; n++) slot[n] = G.slot[n]; const int guns = n; if (!TC.on){ slot[n++] = NW; slot[n++] = NW + 1; } float s = (TC.on ? 54 : n > 9 ? 58 : 66)*u, gap = (n > 9 ? 6 : 8)*u, w = n*s + (n-1)*gap + (TC.on ? 0 : 20*u), x = sw/2.f - w/2, y = sh - s - 18*u + slide; panel({x - 12*u, y - 34*u, w + 24*u, s + 46*u}); touchUI({x - 12*u, y - 12*u, w + 24*u, s + 40*u});
        Color hc = G.overheated ? lerpC(RED, MAROON, 0.5f+0.5f*sinf(T*18)) : lerpC(Color{255,210,60,255}, Color{255,60,30,255}, G.heat); bar({x + (G.overheated ? sinf(T*60)*1.5f : 0), y - 22*u, w, 12*u}, G.heat, hc);
        for (int j = 0; j < n; j++){ const int k = slot[j]; float sx = x + j*(s + gap) + (j >= guns ? 20*u : 0); Rectangle r = { sx, y, s, s }; bool on = k >= 0 && k == G.equipped; if (TC.on && k >= 0 && k < NW && pressedNow() && !behind && CheckCollisionPointRec(mouseAt(), {sx - gap/2, y - 10*u, s + gap, s + 30*u})) tapKey(keyOf(j)); DrawRectangleRounded(r, 0.2f, 6, on ? Color{76,46,24,255} : Color{44,26,24,255}); if (on) DrawRectangleRoundedLinesEx(r, 0.2f, 6, 2.2f*u, ACC);
            if (k < NW){ if (k >= 0){ BeginScissorMode((int)r.x, (int)r.y, (int)r.width, (int)r.height); drawGunAt(k, {sx + (k ? 9 : 4)*u, y + s*0.6f}, -0.35f, (k == 0 ? 4.6f : 3.0f)*u*(1 + (on ? A.pop.x : 0)), false, true); EndScissorMode(); } if (!TC.on) txtR(TextFormat("%d", (j+1)%10), sx + 6*u, y + 3*u, 15*u, on ? ACC : Color{150,152,172,255}); }
            else { int n = k == NW ? SV.bombs : SV.chili; icon(k == NW ? IC_BOMB : IC_CHILI, sx + s*0.21f, y + s*0.18f, s*0.58f, n ? 1 : 0.35f); txtR(k == NW ? "q" : "f", sx + 6*u, y + 3*u, 15*u, Color{150,152,172,255}); std::string c = std::to_string(n); txt(c.c_str(), sx + s - 7*u - tw(c.c_str(), 19*u), y + s - 24*u, 19*u, n ? RAYWHITE : GRAY); } }
        if (G.overheated){ float f = 34*u*(1 + 0.08f*sinf(T*14)); txtO("OVERHEAT!", sw/2.f - tw("OVERHEAT!", f)/2, y - 84*u, f, Color{255,80,60,255}); } }
    if (!TC.on && !G.free){ const char* k = "e craft    b build    m map    c characters    space dash"; float w = (float)tw(k, 17*u); txtR(k, sw - w - m, sh - 34*u + slide, 17*u, Color{170,170,190,200}); }
    // the boss
    if (fight.boss >= 0){ float w = (TC.on ? 500 : 640)*u, a = clamp01(fight.t); const char* n = BOSS_NAME[fight.boss]; txtO(n, sw/2.f - tw(n, 28*u)/2, 96*u, 28*u, fade(RAYWHITE, a)); bar({sw/2.f - w/2, 134*u, w, 18*u}, fight.shown*a, RES[CORE[fight.boss]].col);
        if (fight.title > 0){ float t = 3.4f - fight.title, q = easeOut(t*2.4f)*clamp01(fight.title*1.6f), f = 86*u*(1.3f - 0.3f*easeOut(t*2.4f)); txtO(n, sw/2.f - tw(n, f)/2, sh*0.36f, f, fade(RES[CORE[fight.boss]].col, q)); } }
    if (fight.win >= 0){ float t = fight.win, q = easeOut(t*2)*clamp01((6.5f - t)*1.2f); const char* n = fight.step == 3 ? "you brought the fire back to the earth" : TextFormat("%s is beaten", BOSS_NAME[fight.step]); float f = 54*u; txtO(n, sw/2.f - tw(n, f)/2, sh*0.30f, f, fade(Color{255,220,120,255}, q)); const char* o = fight.step == 3 ? "thank you for playing. the whole earth is yours now, and your fire never gets too hot again" : TextFormat("you got the %s", RES[CORE[fight.step]].name); txtO(o, sw/2.f - tw(o, 26*u)/2, sh*0.30f + 72*u, 26*u, fade(RAYWHITE, q)); }
    if (placeT < 3.2f && menuT > 0.6f && fight.boss < 0 && fight.win < 0){ float q = easeOut(placeT*2)*clamp01((3.2f-placeT)*1.4f), f = 40*u; txtO(placeName.c_str(), sw/2.f - tw(placeName.c_str(), f)/2, sh*0.20f, f, fade(Color{255,244,224,255}, q*0.9f)); }
    if (deadT > 0.3f){ float q = easeOut((deadT-0.3f)*2); const char* n = byWater ? "you drowned" : "you burned out"; txtO(n, sw/2.f - tw(n, 64*u)/2, sh*0.36f, 64*u, fade(Color{255,90,70,255}, q)); const char* o = byWater ? "nothing is lost. a boat keeps you dry" : "nothing is lost"; txtO(o, sw/2.f - tw(o, 28*u)/2, sh*0.36f + 78*u, 28*u, fade(RAYWHITE, q)); }
}
void drawPots(){ // the numbers that count up while you burn
    if (G.free) return;
    float u = uS(); for (int k = 0; k < R_COUNT; k++){ Pot& q = pots[k]; if (q.sum < 1) continue; float a = q.idle < 0.9f ? 1 : 1 - (q.idle-0.9f)/0.6f; if (a <= 0) continue; Vector2 s = GetWorldToScreen2D(q.p, FX.cam); s.y -= (26 + 40*easeOut(q.idle*0.8f))*u + (k%3)*26*u; { Vector2 me = GetWorldToScreen2D(G.pos, FX.cam); float near = clamp01(2 - 2*fabsf(s.x - me.x)/(140*u)), dy = s.y - me.y, gap = (66 + (k%3)*26)*u; if (fabsf(dy) < gap) s.y += ((dy <= 0 ? -gap : gap) - dy)*near; } float f = (20 + std::min(16.f, sqrtf(q.sum)*0.9f))*u*(1 + 0.28f*q.pop); std::string t = "+" + fmt(q.sum); float w = MeasureTextEx(fTitle, t.c_str(), f, 0).x, x = s.x - (w + f)/2, o = std::max(1.f, f*0.08f);
        icon(k, x, s.y - f/2, f, a); for (int e = 0; e < 4; e++) DrawTextEx(fTitle, t.c_str(), {x + f*1.15f + DX8[e]*o, s.y - f/2 + DY8[e]*o}, f, 0, fade(Color{20,10,10,255}, a)); DrawTextEx(fTitle, t.c_str(), {x + f*1.15f, s.y - f/2}, f, 0, fade(RES[k].col, a)); }
}
void drawThings(bool under){ // under = marks on the ground
    if (under){ for (auto& w : warns){ if (w.t < 0) continue; float q = w.life > 0.05f ? w.t/w.life : 1; Color c = w.kind == 1 ? Color{120,210,255,255} : Color{255,96,60,255}; DrawCircleV(w.p, w.r, fade(c, 0.16f)); DrawCircleV(w.p, w.r*q, fade(c, 0.24f)); DrawRing(w.p, w.r-0.9f, w.r, 0, 360, 48, fade(c, 0.9f)); }
        for (auto& b : G.chunks) if (b.mob.kind && (!MOBS[b.mob.kind].ghost || b.mob.kind == MK_FIST)) ellipseF({b.pos.x, b.pos.y + b.h*0.42f + (b.mob.hop > 0 ? 3 : 0)}, b.w*0.42f, b.w*0.16f, Color{0,0,0,80}); return; }
    for (auto& s : shots){ Color c = shotColor(s.kind); float r = s.r; if (s.kind == 1){ Vector2 d = norm(s.v); DrawLineEx(s.p - d*4, s.p + d*3, 2.2f, c); DrawLineEx(s.p - d*2, s.p + d*3, 1, WHITE); } else { DrawRectangleRec({s.p.x-r, s.p.y-r*0.6f, 2*r, 1.2f*r}, c); DrawRectangleRec({s.p.x-r*0.6f, s.p.y-r, 1.2f*r, 2*r}, c); DrawRectangleRec({s.p.x-r*0.5f, s.p.y-r*0.5f, r*0.8f, r*0.8f}, lerpC(c, WHITE, 0.6f)); } }
    for (auto& b : bombs){ float k = fmodf(b.t*6, 1) < 0.5f ? 1.f : 0.f; DrawTexturePro(iconTex.id ? iconTex : (makeIcons(), iconTex), {IC_BOMB*10.f,0,9,9}, {b.p.x-4.5f, b.p.y-4.5f, 9, 9}, {0,0}, 0, lerpC(WHITE, Color{255,120,90,255}, k)); }
    if (meteor.on){ Vector2 at = meteor.to + Vector2{0.55f,-1}*(meteor.t*190); DrawCircleV(at, 7, Color{70,50,60,255}); DrawCircleV(at + Vector2{-1.5f,1.5f}, 5, Color{255,170,60,255}); DrawRing(meteor.to, 19, 20, 0, 360, 40, fade(Color{255,120,60,255}, 0.5f + 0.4f*sinf(gameTime*16))); }
    if (fight.boss >= 0){ float d = len(G.pos - fight.home), a = (0.22f + 0.6f*clamp01((d - ARENA + 45)/60))*clamp01(fight.t); Color c = RES[CORE[fight.boss]].col; DrawRing(fight.home, ARENA+7, ARENA+8.4f, 0, 360, 120, fade(c, a)); DrawRing(fight.home, ARENA+8.4f, ARENA+15, 0, 360, 120, fade(c, a*0.25f)); }
    for (auto& r : rings){ float q = r.r/r.most; DrawRing(r.p, std::max(0.f, r.r - r.w*(1-q)), r.r, 0, 360, 56, fade(r.c, (1-q)*0.9f)); }
}


// ---------------- the sticks and buttons on a phone ----------------
bool touchButton(Rectangle r, const char* t, int ic, float size, bool lit = false){ // true in the moment when a finger touches it
    touchUI(r); bool in = CheckCollisionPointRec(mouseAt(), r), down = in && TC.down; float p = std::max(2.f, floorf(uS()*3)); pixelBlock({r.x, r.y + p, r.width, r.height}, p, Color{0,0,0,90}, Color{0,0,0,90}); pixelBlock(r, p, lit || down ? Color{255,196,84,255} : Color{128,54,26,230}, lit || down ? Color{255,232,140,255} : Color{226,96,28,230}); pixelBlock({r.x+p, r.y+p, r.width-2*p, r.height-2*p}, p, lit || down ? Color{120,44,16,255} : Color{34,14,14,225}, lit || down ? Color{160,60,18,255} : Color{70,24,14,225});
    if (ic >= 0){ float s = std::min(r.width, r.height)*0.62f; icon(ic, r.x + r.width/2 - s/2, r.y + r.height/2 - s/2, s); } if (t[0]) txt(t, r.x + r.width/2 - tw(t, size)/2.f, ic >= 0 ? r.y + r.height - size*1.05f : r.y + r.height/2 - size/2, size, RAYWHITE); return in && pressedNow() && !paused;
}
void drawStick(Vector2 base, Vector2 knob, bool used, Color c){
    float R = stickSize(); DrawCircleV(base, R, fade(Color{20,8,6,255}, used ? 0.30f : 0.20f)); DrawRing(base, R - std::max(2.f, R*0.045f), R, 0, 360, 48, fade(c, used ? 0.85f : 0.40f)); DrawCircleV(knob, R*0.42f, fade(c, used ? 0.80f : 0.32f)); DrawCircleV(knob, R*0.30f, fade(lerpC(c, WHITE, 0.4f), used ? 0.75f : 0.25f));
}
void drawTouch(float dt){
    if (paused || craftOpen || mapOpen || screen != S_GAME) return; bool surv = G.mode == MODE_SURVIVAL; if (surv && (deadT >= 0 || wipe.on)) return;
    float u = uS(), sw = (float)GetScreenWidth() - TC.edge, sh = (float)GetScreenHeight(); Vector2 a = { TC.edge + 132*u, sh - 140*u }, b = { sw - 132*u, sh - 140*u }; if (!buildOn) TC.erase = false;
    drawStick(TC.moving ? TC.moveBase : a, TC.moving ? TC.moveKnob : a, TC.moving, Color{255,214,150,255});
    if (TC.mode != 2) drawStick(TC.aiming ? TC.aimBase : b, TC.aiming ? TC.aimKnob : b, TC.aiming, G.overheated ? Color{255,70,50,255} : Color{255,120,40,255});
    const bool tools = barShown(); float bw = 78*u, bh = 50*u, x = surv && !tools ? sw - 16*u - 208*u - 14*u - bw : sw - 14*u - bw, y = 12*u; if (touchButton({x, y, bw, bh}, "menu", -1, 20*u)) tapKey(KEY_ESCAPE);
    if (surv && !tools){ if (touchButton({x - 86*u, y, bw, bh}, "map", -1, 20*u)) tapKey(KEY_M); if (touchButton({x - 172*u, y, bw, bh}, G.free ? "blocks" : "build", -1, 20*u, buildOn)) tapKey(G.free ? KEY_G : KEY_B); if (G.free){ if (touchButton({x - 258*u, y, bw, bh}, "space", -1, 20*u)) tapKey(KEY_R); if (touchButton({x - 344*u, y, bw, bh}, "tools", -1, 20*u)){ barOpen = true; buildOn = false; sfx(SX_TICK); } } else if (touchButton({x - 258*u, y, bw, bh}, "craft", -1, 20*u)) tapKey(KEY_E); }
    else if (touchButton({TC.edge + 14*u, y, bw, bh}, "tools", -1, 20*u, barOpen)){ barOpen = !barOpen; sfx(SX_TICK); }
    float zy = y + bh + 10*u; if (touchButton({x + bw - 48*u, zy, 48*u, 44*u}, "+", -1, 26*u)) C.want *= 1.25f; if (touchButton({x + bw - 48*u, zy + 52*u, 48*u, 44*u}, "-", -1, 26*u)) C.want /= 1.25f;
    if (!surv) return;
    if (buildOn){ Rectangle z = buildSlot(BL_COUNT); float bx = z.x + z.width + 26*u, w = std::min(150*u, sw - bx - 14*u); if (touchButton({bx, sh - 146*u, w, 56*u}, "remove", -1, 21*u, TC.erase)){ TC.erase = !TC.erase; sfx(SX_TICK); } if (touchButton({bx, sh - 80*u, w, 56*u}, "done", -1, 21*u)) tapKey(G.free ? KEY_G : KEY_B); return; }
    if (!G.free && nearShip() && touchButton({sw/2 + TC.edge/2 - 90*u, sh - 176*u, 180*u, 64*u}, rocketDone() ? "fly" : "rocket", -1, 26*u, true)) tapKey(KEY_R);
    if (touchButton({b.x - 176*u, sh - 92*u, 76*u, 72*u}, "dash", -1, 22*u, dashCd > 0)) tapKey(KEY_SPACE);
    auto many = [&](Rectangle r, int ic, int n){ bool hit = touchButton(r, "", ic, 0); if (G.free) return hit; std::string c = std::to_string(n); txt(c.c_str(), r.x + r.width - 8*u - tw(c.c_str(), 19*u), r.y + r.height - 23*u, 19*u, n ? RAYWHITE : GRAY); return hit; };
    if (many({b.x - 176*u, sh - 176*u, 70*u, 70*u}, IC_BOMB, SV.bombs)) tapKey(KEY_Q); if (!G.free && many({b.x - 150*u, sh - 260*u, 70*u, 70*u}, IC_CHILI, SV.chili)) tapKey(KEY_F);
}

// ---------------- traveling: the screen burns away and you are somewhere else ----------------
void slideThings(Vector2 d){ // the window moved: everything that has a place in it moves too
    int dx = (int)d.x, dy = (int)d.y; size_t n = 0; for (auto l : later){ int x = l.i%W - dx, y = l.i/W - dy; if ((unsigned)x < (unsigned)W && (unsigned)y < (unsigned)H){ l.i = y*W+x; later[n++] = l; } } later.resize(n);
    for (auto& r : rings) r.p = r.p - d; for (auto& b : bombs) b.p = b.p - d; meteor.to = meteor.to - d; for (auto& s : shots) s.p = s.p - d; for (auto& w : warns) w.p = w.p - d; for (auto& q : pots) q.p = q.p - d; for (auto& b : G.chunks) b.mob.safe = b.mob.safe - d;
    fight.home = fight.home - d; for (auto& p : fight.path) p = p - d; if (indoor > 0.05f || fight.boss >= 0) flowTick();
}
void fixAltars(){ // the altar of a boss that is still alive is always there
    if (planet) return; for (int k = 0; k < NBOSS; k++){ if (SV.bosses>>k & 1 || fight.boss == k) continue; const Spot2& s = MARKS[bossMark(k)]; Vector2 p = windowPos(lonlat(s.lon, s.lat)); if (p.x > 20 && p.y > 20 && p.x < W-20 && p.y < H-20 && G.map.mat[(int)p.y*W + (int)p.x] != M_ALTAR) placeAltar(p, false); }
}
void enterWorld(Vector2 e){ // open the window at this place and forget everything that was going on at the old one
    loadEarthShaders(); openWindow(e); later.clear(); rings.clear(); bombs.clear(); meteor.on = false; resetFight(); for (auto& q : pots) q = Pot(); indoor = 0; roofR = -30; fixAltars(); unstick(); G.vel = {0,0}; A.trail.clear(); A.lastGhost = A.lastNozzle = G.pos; C.p = G.pos; Clr.reveal = 9999; placeT = 0; placeName = whereAmI(earthPos(G.pos));
    updateCam(); for (int k = 0; k < 24; k++) lightTick();
}
void travelTo(Vector2 e, const std::string& text){ if (wipe.on) return; wipe.on = true; wipe.moved = false; wipe.t = 0; wipe.to = e; wipe.text = text; sfx(SX_WHOOSH, 1, -7); }
void stepWipe(float dt){
    if (!wipe.on) return; if (wipe.fly >= 0){ stepFlight(dt); return; } wipe.t += dt;
    if (!wipe.moved && wipe.t > 0.46f){ wipe.moved = true; storeAll(); enterWorld(wipe.to); if (deadT >= 0){ deadT = -1; SV.hp = maxHp(); hurtCd = 0; safeT = 2; } if (!wipe.text.empty()) toastSay(wipe.text, 2.6f); sfx(SX_WHOOSH, 0.7f, 2); }
    if (wipe.t > 1.1f) wipe.on = false;
}
void drawWipe(){ // fire rises over the screen and leaves at the top
    if (!wipe.on || wipe.fly >= 0) return; int sw = GetScreenWidth(), sh = GetScreenHeight(); float d = std::max(4.f, sh/90.f), t = wipe.t, top = t < 0.46f ? 1.35f - 1.75f*easeOut(t/0.44f) : -0.4f, low = t < 0.58f ? 1.4f : 1.4f - 1.9f*(t-0.58f)/0.52f;
    for (float x = 0; x < sw; x += d){ float n = vnoise(x*0.012f*1080/sh, t*7, 71)*0.26f + vnoise(x*0.05f*1080/sh, t*13, 72)*0.10f, a = (top + n)*sh, b = std::min((float)sh, (low - n*1.4f + 0.2f)*sh); if (b <= a) continue; a = floorf(a/d)*d; b = floorf(b/d)*d;
        for (int k = 0; k < 5; k++){ static const Color K[5] = {{154,34,26,255},{216,58,16,255},{247,104,18,255},{255,156,32,255},{255,204,66,255}}; float in = k*0.055f*sh*(0.7f + 0.6f*vnoise(x*0.03f, t*9 + k, 73)), y0 = floorf((a+in)/d)*d, y1 = floorf((b-in*0.8f)/d)*d; if (y1 > y0) DrawRectangleRec({x, y0, d+0.5f, y1-y0}, K[k]); } }
}

// ---------------- saving a survival world ----------------
// the file is a list of blocks: 4 letters, the size, then the data. new kinds of blocks can be added later without breaking old worlds
const uint32_t MAGIC_S = 0x534E4950; // PINS
struct Blob { std::vector<uint8_t> v; size_t at = 0; template<class T> void put(const T& x){ const uint8_t* p = (const uint8_t*)&x; v.insert(v.end(), p, p+sizeof(T)); } template<class T> T get(){ T x{}; if (at + sizeof(T) <= v.size()) memcpy(&x, &v[at], sizeof(T)); at += sizeof(T); return x; } bool end() const { return at >= v.size(); } };
std::string cleanUser(const std::string& s);
void putClaim(Blob& b, const Claim& c){ b.put(c.id); b.put(c.owner); b.put((uint8_t)c.planet); b.put(c.x); b.put(c.y); b.put((uint16_t)c.w); b.put((uint16_t)c.h); b.put((uint8_t)c.name.size()); b.v.insert(b.v.end(), c.name.begin(), c.name.end()); }
Claim getClaim(Blob& b){ Claim c; c.id = b.get<uint32_t>(); c.owner = b.get<uint32_t>(); c.planet = b.get<uint8_t>(); c.x = b.get<int>(); c.y = b.get<int>(); c.w = b.get<uint16_t>(); c.h = b.get<uint16_t>(); int n = b.get<uint8_t>(); std::string s; for (int k = 0; k < n && !b.end(); k++) s += (char)b.get<uint8_t>(); c.name = cleanUser(s); if (!okClaim(c)) c.id = 0; return c; }
void putBlock(Blob& f, const char* tag, const Blob& b){ f.v.insert(f.v.end(), tag, tag+4); f.put((uint32_t)b.v.size()); f.v.insert(f.v.end(), b.v.begin(), b.v.end()); }
void putRuns(Blob& b, const std::vector<uint8_t>& v){ b.put((uint32_t)v.size()); for (size_t i = 0; i < v.size();){ uint32_t n = 1; while (i+n < v.size() && v[i+n] == v[i]) n++; b.put(v[i]); b.put(n); i += n; } }
void getRuns(Blob& b, std::vector<uint8_t>& v, size_t want){ size_t all = std::min<size_t>(b.get<uint32_t>(), want), i = 0; std::vector<uint8_t> o(want, 0); while (i < all && !b.end()){ uint8_t c = b.get<uint8_t>(); uint32_t n = b.get<uint32_t>(); if (!n) break; for (uint32_t k = 0; k < n && i < all; k++, i++) o[i] = c != 0; } v.swap(o); }
void putPlanets(Blob& f){ // the rocket and the other planets. runs while the earth is taken out
    for (int p = PL_EARTH + 1; p < PL_COUNT; p++){ const Globe& g = globes[p]; if (!(SV.landed>>p & 1) || g.seen.empty()) continue; { Blob b; b.put(p); b.put(g.home); b.put((int)g.camps.size()); for (auto& c : g.camps){ b.put(c.x); b.put(c.y); } putRuns(b, g.seen); for (auto& t : g.tiles){ b.put(t.first); b.put(t.second); } putBlock(f, "PLNT", b); }
        for (auto& l : g.packs){ Blob b; b.put((uint8_t)p); b.put(l.first); b.put((uint8_t)l.second.built); b.put(l.second.when); b.v.insert(b.v.end(), l.second.data.begin(), l.second.data.end()); putBlock(f, "PLND", b); } }
}
struct Blob; void putModGuns(Blob& f), getModGuns(Blob& b); extern std::vector<std::string> lostGuns;
bool saveSurvival(){
    storeAll(); packSome(1<<30); const int here = planet; Vector2 spot = earthPos(G.pos); if (deadT >= 0 && !SV.camps.empty()){ const Camp& c = SV.camps[std::clamp(SV.home, 0, (int)SV.camps.size()-1)]; spot = {(float)c.x, c.y+14.f}; } if (flying() && wipe.moved) spot = padOf(planet) + Vector2{0, 24};
    if (here) swapGlobeData(PL_EARTH); struct Back { int p; ~Back(){ if (p) swapGlobeData(p); } } back{here}; // the old blocks are always about the earth 
    Blob f; f.put(MAGIC_S); f.put((uint32_t)1); { Blob b; b.put(DEG); putBlock(f, "SIZE", b); } // how big the earth is. has to be the first block
    { Blob b; b.put(SV.parts); b.put(SV.landed); b.put((uint8_t)SV.nasa); b.put(here); b.put(spot.x); b.put(spot.y); putBlock(f, "SHIP", b); }
    { Blob b; Vector2 e = here ? padOf(PL_EARTH) + Vector2{0, 24} : spot; b.put(SV.seed); b.put(SV.time); b.put(e.x); b.put(e.y); b.put(deadT >= 0 ? maxHp() : SV.hp); b.put(SV.bombs); b.put(SV.chili); b.put(SV.home); b.put(SV.bosses); b.put((uint32_t)SV.goals); b.put(SV.lonTrip); b.put(WEAPONS[G.equipped].id); b.put(fever); putBlock(f, "BASE", b); }
    { Blob b; for (int k : G.slot) b.put(k < 0 ? -1 : WEAPONS[k].id); putBlock(f, "SLOT", b); } { Blob b; b.put(SV.biomes); b.put((uint32_t)(SV.goals>>32)); putBlock(f, "MORE", b); }
    { Blob b; for (int id = 0; id < NW; id++) b.put((uint8_t)G.owned[byId(id)]); putBlock(f, "ARMS", b); } { Blob b; for (int g : SV.gear) b.put(g); putBlock(f, "GEAR", b); } { Blob b; for (long long r : SV.res) b.put(r); putBlock(f, "ITEM", b); } { Blob b; for (double s : SV.stat) b.put(s); putBlock(f, "STAT", b); }
    { Blob b; for (auto& c : SV.camps){ b.put(c.x); b.put(c.y); } putBlock(f, "CAMP", b); } { Blob b; putRuns(b, SV.seen); putBlock(f, "SEEN", b); } { Blob b; putRuns(b, SV.city); putBlock(f, "CITY", b); } { Blob b; putRuns(b, SV.mark); putBlock(f, "MARK", b); } { Blob b; for (auto& t : tiles){ b.put(t.first); b.put(t.second); } putBlock(f, "TILE", b); } if (!claims.empty()){ Blob b; for (auto& c : claims) putClaim(b, c); putBlock(f, "CLAM", b); }
    putModGuns(f); putPlanets(f); for (auto& l : packs){ Blob b; b.put(l.first); b.put((uint8_t)l.second.built); b.put(l.second.when); b.v.insert(b.v.end(), l.second.data.begin(), l.second.data.end()); putBlock(f, "LAND", b); }
    FILE* o = fopen((G.savePath + ".new").c_str(), "wb"); if (!o) return false; bool ok = fwrite(f.v.data(), 1, f.v.size(), o) == f.v.size(); ok = fclose(o) == 0 && ok; return ok && swapSave();
}
void clearWorld(){ lostGuns.clear(); planet = PL_EARTH; for (auto& g : globes) g = Globe(); planetRows = 0; earthSeenN = 0; mapKind = 0; shipSel = -1; makeEarth(); tooHard = Hard(); lands.clear(); packs.clear(); packAge.clear(); tiles.clear(); claims.clear(); anySafe = false; wandOn = claimStart = false; forges = 0; SV = Survival(); SV.seen.assign(EW*EH, 0); SV.city.assign(NCITY, 0); SV.mark.assign(NMARK, 0); drowned = cleanWin = false; air = 1; boatIn = 0; swimming = inBoat = byWater = false; fever = feverT = burnRate = 0; deadT = -1; dashT = dashCd = hurtCd = 0; healT = 9; slowT = 0; wipe = Wipe(); newThing.kind = forging.kind = -1; uiSparks.clear(); craftOpen = mapOpen = buildOn = false; craftAnim = mapAnim = 0; meteorWait = 200; goalFlash = 0; goalShown = 0; earthTexOld = true; for (float& c : chipPulse) c = 0; for (double& q : resWhen) q = 0; }
void growWorld(int old, Vector2& at){ // the earth became bigger: everything you made moves to the new place. the land itself is made new
    { std::error_code ec; std::string copy = G.savePath + ".old"; if (!fs::exists(copy, ec)) fs::copy_file(G.savePath, copy, ec); } // keep the old file, just in case
    const float f = DEG/(float)old; const int OW = 360*old; auto far = [&](int ax, int bx){ int d = ((ax - bx)%OW + OW)%OW; return d > OW/2 ? d - OW : d; }; const int hx = (int)((8.6f+180)*old) + 22, hy = (int)((90-48.95f)*old) + 14; std::vector<Camp> was = SV.camps, now; if (was.empty()) was.push_back({hx, hy});
    auto good = [&](int x, int y){ if (y < 200 || y > WH-200) return false; for (int k = 0; k < 25; k++){ int ex = (((x + (k%5-2)*14)%WW)+WW)%WW, ey = y + (k/5-2)*14; Land& L = landAt(ex/CS, ey/CS); int i = (ey%CS)*CS + ex%CS; if (watery(L.fl[i]) || L.fl[i] == FL_LAVA || (L.mat[i] && !isPlant(L.mat[i]))) return false; } return true; }; // dry, and no rock
    for (auto& c : was){ Camp n = { (int)HOME.x + 22, (int)HOME.y + 14 }; if (abs(far(c.x, hx)) > 6 || abs(c.y - hy) > 6){ int bx = (int)(c.x*f)/8*8 + 4, by = (int)(c.y*f)/8*8 + 4; n = {bx, by}; for (int k = 0; k < 900 && !good(n.x, n.y); k++){ float a = k*2.39996f, r = 40*sqrtf((float)k); n = { ((bx + (int)(cosf(a)*r)/8*8)%WW + WW)%WW, by + (int)(sinf(a)*r)/8*8 }; } } now.push_back(n); }
    std::unordered_map<int, uint8_t> old2; old2.swap(tiles); auto put = [&](int ex, int ey, int m, int fl){ ex = ((ex%WW)+WW)%WW; if (ey < 0 || ey >= WH) return; Land& L = landAt(ex/CS, ey/CS); int i = (ey%CS)*CS + ex%CS; if (m >= 0) L.mat[i] = (uint8_t)m; if (fl >= 0) L.fl[i] = (uint8_t)fl; L.changed = L.built = true; L.painted = L.packed = false; };
    for (int pass = 0; pass < 2; pass++) for (auto& q : old2){ int ox = q.first%(OW/TS)*TS, oy = q.first/(OW/TS)*TS, best = 0; float bd = 1e18f; for (int k = 0; k < (int)was.size(); k++){ float dx = (float)far(ox, was[k].x), dy = (float)(oy - was[k].y), d = dx*dx + dy*dy; if (d < bd){ bd = d; best = k; } }
        int nx = ((now[best].x + far(ox, was[best].x))/TS*TS%WW + WW)%WW, ny = (now[best].y + oy - was[best].y)/TS*TS; if (ny < 0 || ny > WH - TS) continue; if (!pass){ for (int y = -TS; y < 2*TS; y++) for (int x = -TS; x < 2*TS; x++) put(nx+x, ny+y, 0, -1); continue; } // first make room, then build
        tiles[tileKey(nx, ny)] = q.second; int w = wallOf(q.second), fl = floorOf(q.second); for (int y = 0; y < TS; y++) for (int x = 0; x < TS; x++) put(nx+x, ny+y, w == 15 ? 0 : tileCell(w, x, y), fl == 15 ? -1 : tileCell(fl, x, y)); }
    SV.camps = now; for (auto& c : SV.camps) c.x = ((c.x%WW)+WW)%WW; SV.lonTrip *= f; SV.home = std::clamp(SV.home, 0, (int)now.size()-1); at = { (float)now[SV.home].x, now[SV.home].y + 14.f };
}
void freeWorld(){ // limitless: you have everything, you know every place, and the rocket is ready
    for (bool& o : G.owned) o = true; for (int k = 0; k < GE_COUNT; k++) SV.gear[k] = GEARS[k].max; syncGear(); SV.hp = maxHp(); SV.nasa = true; SV.parts = 63; SV.seen.assign(EW*EH, 1); SV.seenN = EW*EH; SV.city.assign(NCITY, 1); SV.mark.assign(NMARK, 1); SV.biomes = ~0u; earthTexOld = true; goalShown = -1;
}
bool loadSurvival(const std::string& path){
    Blob f; { FILE* i = fopen(path.c_str(), "rb"); if (!i) return false; fseek(i, 0, SEEK_END); long n = ftell(i); fseek(i, 0, SEEK_SET); f.v.resize(n > 0 ? n : 0); size_t got = n > 0 ? fread(f.v.data(), 1, n, i) : 0; fclose(i); f.v.resize(got); } if (f.v.size() < 8 || f.get<uint32_t>() != MAGIC_S) return false; f.get<uint32_t>();
    freeChunks(); clearWorld(); G.mode = MODE_SURVIVAL; G.savePath = path; { std::string n = fs::path(path).stem().string(); G.free = n.rfind(MODE_PREFIX[MODE_LIMITLESS], 0) == 0; G.worldName = n.substr(strlen(MODE_PREFIX[G.free ? MODE_LIMITLESS : MODE_SURVIVAL])); G.tool = 0; } G.chunks.clear(); G.level = 1; G.totalSolid = G.destroyed = 0; for (bool& o : G.owned) o = false; G.owned[0] = true; G.equipped = 0; Vector2 at = {HOME.x, HOME.y}; float hp = 100; int deg = 128, here = 0; Vector2 hereAt{0,0}; bool hasSlots = false; auto sane = [](double v, double low, double high, double other){ return v >= low && v <= high ? v : other; }; // a damaged file can't break the game
    while (f.at + 8 <= f.v.size()){
        std::string tag((const char*)&f.v[f.at], 4); f.at += 4; uint32_t n = f.get<uint32_t>(); if (f.at + n > f.v.size()) break; Blob b; b.v.assign(f.v.begin()+f.at, f.v.begin()+f.at+n); f.at += n;
        if (tag == "BASE"){ SV.seed = b.get<uint32_t>(); SV.time = sane(b.get<double>(), 0, 1e10, 0); at.x = b.get<float>(); at.y = b.get<float>(); hp = (float)sane(b.get<float>(), 1, 1e4, 100); SV.bombs = (int)sane(b.get<int>(), 0, 1e6, 0); SV.chili = (int)sane(b.get<int>(), 0, 1e6, 0); SV.home = b.get<int>(); SV.bosses = b.get<uint32_t>(); SV.goals |= b.get<uint32_t>(); SV.lonTrip = (float)sane(b.get<float>(), -1e9, 1e9, 0); G.equipped = byId(b.get<int>()); fever = (float)sane(b.get<float>(), 0, 1, 0); }
        if (tag == "SIZE") deg = std::clamp(b.get<int>(), 16, 4096); if (tag == "SLOT"){ hasSlots = true; for (int& s : G.slot){ int id = b.end() ? -1 : b.get<int>(); s = id < 0 ? -1 : byId(id); } } if (tag == "MORE"){ SV.biomes = b.get<uint32_t>(); SV.goals |= (uint64_t)b.get<uint32_t>()<<32; }
        if (tag == "ARMS") for (int id = 0; id < NW && !b.end(); id++){ bool has = b.get<uint8_t>() != 0; int k = byId(id); if (k < WP_MOD1) G.owned[k] = has; } if (tag == "MODW") getModGuns(b); if (tag == "GEAR") for (int k = 0; k < GE_COUNT && !b.end(); k++) SV.gear[k] = std::clamp(b.get<int>(), 0, GEARS[k].max); if (tag == "ITEM") for (int k = 0; k < R_COUNT && !b.end(); k++) SV.res[k] = std::clamp(b.get<long long>(), 0LL, 1000000000000LL); if (tag == "STAT") for (int k = 0; k < ST_COUNT && !b.end(); k++) SV.stat[k] = sane(b.get<double>(), 0, 1e15, 0);
        if (tag == "CLAM" && deg == DEG) while (!b.end()){ Claim c = getClaim(b); if (c.id && (int)claims.size() < CLAIMS_MOST) claims.push_back(c); }
        if (tag == "CAMP") while (!b.end()){ Camp c; c.x = b.get<int>(); c.y = b.get<int>(); if (deg == DEG){ c.x = (int)wrapX((float)c.x); c.y = std::clamp(c.y, 24, WH-24); } SV.camps.push_back(c); } if (tag == "SEEN") getRuns(b, SV.seen, EW*EH); if (tag == "CITY") getRuns(b, SV.city, NCITY); if (tag == "MARK") getRuns(b, SV.mark, NMARK); if (tag == "TILE") while (!b.end()){ int k = b.get<int>(); uint8_t v = b.get<uint8_t>(); int w = wallOf(v), f = floorOf(v); if (v != 255 && (w == 15 || (w < BL_COUNT && !BLOCKS[w].floor)) && (f == 15 || (f < BL_COUNT && BLOCKS[f].floor))){ tiles[k] = v; forges += w == BL_FORGE; } }
        if (tag == "SHIP"){ SV.parts = b.get<uint32_t>() & 63; SV.landed = b.get<uint32_t>(); SV.nasa = b.get<uint8_t>() != 0; here = b.get<int>(); hereAt.x = b.get<float>(); hereAt.y = b.get<float>(); }
        if (tag == "PLNT" && deg == DEG){ int p = b.get<int>(); if (p > 0 && p < PL_COUNT){ Globe& g = globes[p]; g.home = b.get<int>(); int many = std::clamp(b.get<int>(), 0, 100000); g.camps.clear(); for (int k = 0; k < many && !b.end(); k++){ Camp c; c.x = (int)wrapX((float)b.get<int>()); c.y = std::clamp(b.get<int>(), 24, WH-24); g.camps.push_back(c); } getRuns(b, g.seen, EW*EH); while (!b.end()){ int k = b.get<int>(); uint8_t v = b.get<uint8_t>(); int w = wallOf(v), fl = floorOf(v); if (v != 255 && (w == 15 || (w < BL_COUNT && !BLOCKS[w].floor)) && (fl == 15 || (fl < BL_COUNT && BLOCKS[fl].floor))) g.tiles[k] = v; } } }
        if (tag == "PLND" && n >= 14 && deg == DEG){ int pl = b.get<uint8_t>(), key = b.get<int>(); Pack p; p.built = b.get<uint8_t>() != 0; p.when = b.get<double>(); p.data.assign(b.v.begin()+b.at, b.v.end()); if (pl > 0 && pl < PL_COUNT && key >= 0 && key < CW*CH){ if (!p.built) globes[pl].packAge.push_back(key); globes[pl].packs[key] = std::move(p); } }
        if (tag == "LAND" && n >= 13 && deg == DEG){ int key = b.get<int>(); Pack p; p.built = b.get<uint8_t>() != 0; p.when = b.get<double>(); p.data.assign(b.v.begin()+b.at, b.v.end()); if (key >= 0 && key < CW*CH){ if (!p.built) packAge.push_back(key); packs[key] = std::move(p); } } }
    landSeed = SV.seed; if (deg != DEG) growWorld(deg, at);
    if (!(fabsf(at.x) < 1e6f) || !(fabsf(at.y) < 1e6f)) at = HOME; at = { wrapX(at.x), std::clamp(at.y, 8.f, WH-8.f) }; if (SV.camps.empty()) SV.camps.push_back({(int)HOME.x+22, (int)HOME.y+14}); SV.home = std::clamp(SV.home, 0, (int)SV.camps.size()-1); landSeed = SV.seed; SV.hp = std::clamp(hp, 1.f, maxHp()); G.owned[0] = true; if (!G.owned[G.equipped]) G.equipped = 0; for (int k = 0; k < 10; k++) if (G.slot[k] >= 0 && (!G.owned[G.slot[k]] || slotOf(G.slot[k]) != k)) G.slot[k] = -1; if (!hasSlots) bestSlots(); syncGear(); SV.seenN = countSeen(SV.seen); if (G.free) freeWorld();
    if (here > 0 && here < PL_COUNT && rocketDone() && deg == DEG){ swapGlobeData(here); at = fabsf(hereAt.x) < 1e6f && fabsf(hereAt.y) < 1e6f ? Vector2{ wrapX(hereAt.x), std::clamp(hereAt.y, 8.f, WH-8.f) } : padOf(here); } // you were on another planet
    resetEffects(); enterWorld(at); checkGoals(9); if (deg != DEG) toastSay("the earth is bigger now! your things and buildings came with you", 7); return true;
}
extern uint32_t wantSeed;
void newSurvival(){
    clearWorld(); SV.seed = landSeed = wantSeed ? wantSeed : rnd32() | 1; SV.camps.push_back({(int)HOME.x+22, (int)HOME.y+14}); SV.mark.assign(NMARK, 0); for (int k = 0; k < NW; k++) G.owned[k] = k == 0; G.equipped = 0; if (G.free){ freeWorld(); G.equipped = WP_INDUSTRIAL; } bestSlots(); syncGear(); resetEffects(); enterWorld(HOME); goalShown = G.free ? -1 : 0;
}

// ---------------- the little life around you ----------------
void ambient(float dt){
    static float acc = 0; acc += dt*60; float s = sunAt(earthPos(G.pos).x);
    if (planet) for (; acc > 1; acc -= 1){ Vector2 p = C.p + Vector2{frandS()*C.half.x*1.1f, frandS()*C.half.y*1.1f}; int x = (int)p.x, y = (int)p.y; if ((unsigned)x >= (unsigned)W || (unsigned)y >= (unsigned)H) continue; int f = ground.mat[y*W+x]; uint32_t r = rnd32()%100; bool in = roofWin[(y/LC)*LW + x/LC] != 0; if (in && indoor < 0.4f) continue;
        if (f == FL_SUN || f == FL_SUN2 || f == FL_LAVA || f == FL_CAVEHOT){ if (r < (planet == PL_SUN ? 70 : 30)) addBit(B_HOT, p, {frandS()*14, -20 - 26*frand()}, 1 + frand(), 0.9f, WHITE, 0.9f); continue; } if (in){ if (r < 10) addBit(B_ASH, p, {frandS()*4, 3 + 4*frand()}, 2.5f, 0.6f, Color{190,220,250,130}); continue; }
        if (gasPlanet(planet)){ static const Color K[4] = {{255,244,224,170},{255,240,200,170},{220,255,255,180},{190,214,255,190}}; if (r < 44) addBit(B_ASH, p, {(planet == PL_NEPTUNE ? 190.f : 90.f) + 60*frand(), frandS()*6}, 0.9f, 0.9f, planet == PL_SATURN || planet == PL_NEPTUNE ? (r < 3 ? Color{200,250,255,255} : K[planet-PL_JUPITER]) : K[planet-PL_JUPITER]); continue; }
        if (planet == PL_VENUS){ if (r < 30) addBit(B_ASH, p, {30 + 20*frand(), 14 + 10*frand()}, 1.6f, 0.8f, r%3 ? Color{236,220,110,170} : Color{230,230,240,200}); } else if (planet == PL_MARS && r < 24) addBit(B_ASH, p, {50 + 40*frand(), frandS()*8}, 1, 0.8f, f == FL_DRYICE ? Color{255,255,255,180} : Color{232,150,100,150}); }
    for (; acc > 1; acc -= 1){ Vector2 p = C.p + Vector2{frandS()*C.half.x*1.1f, frandS()*C.half.y*1.1f}; int x = (int)p.x, y = (int)p.y; if ((unsigned)x >= (unsigned)W || (unsigned)y >= (unsigned)H) continue; int f = ground.mat[y*W+x]; bool in = roofWin[(y/LC)*LW + x/LC] != 0; uint32_t r = rnd32()%100; int bi = E.biome[earthDot(earthPos(p).x, earthPos(p).y)];
        if (in){ if (indoor < 0.4f) continue; if (f == FL_CAVEHOT || f == FL_LAVA){ if (r < 45) addBit(B_HOT, p, {frandS()*8, -14 - 16*frand()}, 1.2f + frand(), 0.8f, WHITE, 0.8f); } else if (r < 10) addBit(B_ASH, p, {frandS()*4, 3 + 4*frand()}, 2.5f, 0.6f, f == FL_CAVEICE ? Color{190,230,255,150} : Color{190,180,170,90}); continue; }
        if (f == FL_SNOW || f == FL_ICE){ if (r < 60) addBit(B_ASH, p, {-14 + frandS()*8, 20 + 14*frand()}, 2.2f, 0.9f, Color{255,255,255,210}); continue; }
        if (bi == BI_SAKURA && grassy(f)){ if (r < 40) addBit(B_ASH, p, {12 + frandS()*8, 10 + 8*frand()}, 3, 1, r%3 ? Color{250,170,206,235} : Color{255,214,230,235}); continue; }
        if (bi == BI_MAPLE && grassy(f)){ if (r < 26) addBit(B_ASH, p, {10 + frandS()*12, 12 + 8*frand()}, 3, 1.1f, r%3 == 0 ? Color{230,70,40,240} : (r%3 == 1 ? Color{250,150,40,240} : Color{255,206,70,240})); continue; } if (bi == BI_LAVENDER && grassy(f) && s > 0.3f){ if (r < 14) addBit(B_ASH, p, rndDir()*9, 2.4f, 0.9f, r%2 ? Color{255,220,90,235} : Color{190,150,240,220}); continue; }
        if ((bi == BI_FERN || bi == BI_MANGROVE) && grassy(f)){ if (r < (s < 0.3f ? 26 : 8)) addBit(B_ASH, p, rndDir()*7, 2.8f, 1, bi == BI_FERN ? Color{110,240,220,235} : Color{190,255,110,235}); continue; } if (f == FL_BLACKSAND || f == FL_SALT){ if (r < 8) addBit(B_ASH, p, {40 + 30*frand(), frandS()*6}, 1, 0.7f, f == FL_SALT ? Color{255,250,246,170} : Color{120,116,130,170}); continue; }
        if (f == FL_DUNE || f == FL_REDSAND || f == FL_BADLAND){ if (r < 20) addBit(B_ASH, p, {60 + 40*frand(), frandS()*6}, 0.9f, 0.7f, f == FL_DUNE ? Color{244,220,160,150} : Color{226,140,90,150}); continue; }
        if (grassy(f)){ if (s < 0.3f){ if (r < 9) addBit(B_ASH, p, rndDir()*7, 2.6f, 1, Color{206,255,110,235}); } else if (r < 5) addBit(B_ASH, p, {14 + frandS()*8, 8 + 6*frand()}, 2.6f, 0.9f, bi == BI_FOREST ? Color{214,170,70,220} : Color{240,240,220,170}); } }
}
void soundLevels(float dt){ // tells the sound section how loud the fire, the sea and the caves are
    static float acc = 0; acc += dt; if (acc < 0.1f) return; acc = 0; int sea = 0, tree = 0; for (int k = 0; k < 24; k++){ Vector2 d = DIR8[k%8]*(30.f + 45*(k/8)); int x = std::clamp((int)(G.pos.x+d.x), 0, W-1), y = std::clamp((int)(G.pos.y+d.y), 0, H-1); sea += watery(ground.mat[y*W+x]); tree += isPlant(G.map.mat[y*W+x]); }
    float s = sunAt(earthPos(G.pos).x), out = 1 - indoor; int bi = E.biome[earthDot(earthPos(G.pos).x, earthPos(G.pos).y)]; bool bare = bi == BI_DESERT || bi == BI_OUTBACK || bi == BI_ICE || bi == BI_TUNDRA || bi == BI_STEPPE;
    if (planet){ Mix.sea = Mix.night = Mix.birds = Mix.boss = 0; Mix.wind = (gasPlanet(planet) ? 1.f : planet == PL_MERCURY ? 0.15f : 0.8f)*out; Mix.cave = indoor; return; }
    Mix.sea = sea/24.f*out; Mix.wind = (bare ? 0.9f : 0.35f)*out; Mix.cave = indoor; Mix.night = (1-s)*out*(sea < 12 && !bare ? 1.f : 0.f); Mix.birds = s*out*std::min(1.f, tree/4.f); Mix.boss = fight.boss >= 0 ? 1.f : 0.f;
}

// ---------------- one moment of survival ----------------
void uploadGround(){ uploadGrid(ground); }
bool busyNow(){ return fight.boss >= 0 || deadT >= 0 || wipe.on; }
void openFree(int k){ // the buttons of limitless: 0 map, 1 space, 2 blocks
    if (paused || busyNow()) return; sfx(SX_WHOOSH, 0.35f, 6); if (k == 2){ buildOn = true; G.tool = 0; return; } mapOpen = true; mapKind = k; shipSel = -1; }
bool busyMove(){ return deadT >= 0 || wipe.on; } // you are traveling
bool barShown(){ return G.free && !buildOn && !wipe.on && !mapOpen && mapAnim < 0.05f && (barOpen || !TC.on); } // the tools of limitless
bool survivalUI(Vector2 m){ if (craftOpen || mapOpen || paused) return true; if (barShown() && m.y > GetScreenHeight() - 176*bigK() && fabsf(m.x - GetScreenWidth()/2.f) < 435*bigK()) return true; if (buildOn){ Rectangle a = buildSlot(0), z = buildSlot(BL_COUNT); return CheckCollisionPointRec(m, {a.x-14*uS(), a.y-44*uS(), z.x+z.width-a.x+28*uS(), a.height+70*uS()}); } return false; }
void survivalMenus(float dt){ // keys that open and close things. also runs while the game is paused
    bool still = wipe.on || deadT >= 0; if (keyHit(KEY_ESCAPE)){ if (craftOpen) craftOpen = false; else if (mapOpen) mapOpen = false; else if (buildOn) buildOn = false; else paused = !paused; sfx(SX_TICK, 0.7f); }
    if (!paused && !still){ if (keyHit(KEY_E) && !G.free){ craftOpen = !craftOpen; mapOpen = buildOn = false; sfx(SX_WHOOSH, 0.35f, 8); } if (keyHit(KEY_R) && (nearShip() || (mapOpen && mapKind) || (G.free && fight.boss < 0))){ mapOpen = !(mapOpen && mapKind); mapKind = 1; shipSel = -1; craftOpen = buildOn = false; sfx(SX_WHOOSH, 0.35f, 8); } if (keyHit(KEY_M) || keyHit(KEY_TAB)){ mapOpen = !mapOpen; if (mapOpen) mapKind = 0; craftOpen = buildOn = false; sfx(SX_WHOOSH, 0.35f, 5); } } if (still) craftOpen = mapOpen = buildOn = false;
    craftAnim += ((craftOpen ? 1.f : 0.f) - craftAnim)*approach(14, dt); mapAnim += ((mapOpen ? 1.f : 0.f) - mapAnim)*approach(14, dt); if (!paused) stepForging(dt);
}
bool survivalKeys(Vector2& in, bool press){ // returns if the weapon may fire
    if (deadT >= 0 || wipe.on){ in = {0,0}; buildOn = false; return false; } bool right = rightHit();
    static int taking = 0; if (!rightHeld()) taking = 0; // right click takes walls or floors, whatever was there first
    if (keyHit(G.free ? KEY_G : KEY_B) || (right && !buildOn && !overUI && !G.free)){ buildOn = !buildOn; if (G.free) G.tool = 0; sfx(SX_TICK, 0.8f); right = false; }
    if (keyHit(KEY_V)){ if (buildOn && wandOn) buildOn = false; else { takeWand(); if (wandOn){ buildOn = true; if (G.free) G.tool = 0; } } }
    if (buildOn){ for (int k = 0; k < BL_COUNT; k++) if (keyHit(k == 9 ? KEY_ZERO : KEY_ONE+k)){ buildBlock = k; wandOn = claimStart = false; sfx(SX_TICK, 0.7f); } if (wandOn){ if (!overUI) stepWand(right, aimHeld()); } else if (!overUI){ Vector2 c = tileAt(mouseW); if (right) taking = wallAt(c) ? 1 : 2; static Vector2 lastM{0,0}; static int lastBtn = 0; int btn = taking ? 2 : (aimHeld() ? 1 : 0); Vector2 a = btn == lastBtn && len(mouseW - lastM) < 90 ? lastM : mouseW; int n = (int)(len(mouseW - a)/4) + 1; // no holes when you move the mouse fast
        for (int k = 1; k <= n && btn; k++){ c = tileAt(a + (mouseW - a)*(k/(float)n)); if (btn == 2) removeTile(c, taking == 1); else placeTile(c); } lastM = mouseW; lastBtn = btn; } press = false; }
    if (keyHit(KEY_SPACE) && dashCd <= 0){ if (swimming) air = std::max(0.f, air - 0.12f); dashDir = len(in) > 0 ? in : Vector2{cosf(A.gun), sinf(A.gun)}; dashT = 0.17f; dashCd = 0.85f - 0.07f*SV.gear[GE_BOOTS]; sfx(SX_DASH, 0.8f); A.squash.v += 3; rings.push_back({G.pos, 3, 20, 3, Color{255,170,70,255}}); }
    if (keyHit(KEY_Q)){ if (SV.bombs > 0 || G.free){ if (!G.free) SV.bombs--; SV.stat[ST_BOMBS]++; Vector2 d = mouseW - G.pos; float l = std::min(len(d), 130.f); bombs.push_back({G.pos, norm(d)*(l*1.95f), 0.95f}); sfx(SX_WHOOSH, 0.5f, 3); } else { toastSay("no bombs. craft some  (e)", 1.4f); sfx(SX_NO); } }
    if (keyHit(KEY_F) && !G.free){ if (SV.chili > 0 && SV.hp < maxHp()){ SV.chili--; SV.hp = std::min(maxHp(), SV.hp + 50); sfx(SX_EAT); A.happy = 1.4f; for (int k = 0; k < 22; k++) addBit(B_SPARK, G.pos + rndDir()*5, rndDir()*(20 + 50*frand()), 0.5f, 0.9f, Color{255,90,60,255}, 0); } else { toastSay(SV.chili > 0 ? "you are not hurt" : "no chilis. craft some  (e)", 1.4f); sfx(SX_NO); } }
    return press && dashT <= 0;
}
float cruise = 0; // 0..1: flying without shooting gets faster and faster
void stepCruise(float dt){
    bool go = len(G.vel) > 80 && !A.fire && indoor < 0.4f && hurtCd <= 0 && fight.boss < 0 && deadT < 0 && !swimming; cruise = std::clamp(cruise + (go ? dt/2.4f : -dt*2.2f), 0.f, 1.f); playerSpeed = 1.2f*(1 + 0.14f*SV.gear[GE_BOOTS])*(1 + 2.0f*cruise*cruise); if (swimming) playerSpeed = 0.62f; if (webT > 0) playerSpeed *= 0.42f; if (inBoat){ static const float K[4] = {1, 1.05f, 1.25f, 1.5f}; playerSpeed *= K[SV.gear[GE_BOAT]]; }
    playerSpeed *= RULE.speed; if (cruise < 0.5f || !SV.gear[GE_BOOTS] || (G.free && (G.tool || buildOn))) return; Vector2 d = norm(G.vel), c = G.pos + d*5; int n = 0; // with jet boots you smash through trees at full speed
    for (int y = (int)c.y-9; y <= c.y+9; y++) for (int x = (int)c.x-9; x <= c.x+9; x++){ if (!solidW(x, y) || !isPlant(G.map.mat[y*W+x]) || safeOf(y*W+x) || len(Vector2{x+0.5f, y+0.5f} - c) > 9.2f) continue; destroyCell(G.map, nullptr, y*W+x, d*(40 + 70*frand()) + rndDir()*40, 0); n++; }
    if (n > 12) jolt(0.07f); if (cruise > 0.85f && frand() < dt*70) addPuff(P_FIRE, G.pos - d*6 + rndDir()*3, d*-26 + rndDir()*8, 0.3f + 0.2f*frand(), 3.4f, 1, 1, 0.55f);
}
void survivalUpdate(float dt){ // once per frame, after the physics
    claimsTick(dt); stepCruise(dt);
    SV.time += dt; coolFire = SV.bosses>>3 & 1; wildT = A.fire || dashT > 0 ? 0 : wildT + dt; streamWorld(dt); stepWipe(dt); stepShip(dt); stepPlanetMap(flying() ? 0.006 : 0.0025); stepLater(dt); stepLoot(dt); stepHard(dt); stepBombs(dt); stepShots(dt); stepMobs(dt); stepFight(dt); stepSea(dt); stepLife(dt); if (!wipe.on || (wipe.moved && !flying())){ lookAround(dt); checkGoals(dt); } ambient(dt); soundLevels(dt);
    { static float lastX = 0; Vector2 e = earthPos(G.pos); float d = wrapD(e.x - lastX); lastX = e.x; if (fabsf(d) < 40 && !wipe.on){ if (!planet) SV.lonTrip += d; SV.stat[ST_FLOWN] += len(G.vel)*dt; } }
    if (dashT > 0){ Vector2 back = G.pos - dashDir*4; for (int k = 0; k < 3; k++) if (frand() < dt*400) addPuff(P_FIRE, back + rndDir()*3, dashDir*-20 + rndDir()*14, 0.35f + 0.3f*frand(), 4, 2, 1.5f, 0.6f); int t = G.equipped, tier = WEAPONS[t].tier; scorch(G.pos + dashDir*4, 7, dt*(260 + WEAPONS[t].power*0.25f), tier, dashDir*40, (uint8_t)WEAPONS[t].pal); scorchGround(G.pos, 4, 2); hurtMobs(G.pos, 9, 1 + (frand() < dt*240 ? 1 : 0)); }
    int c = std::clamp((int)G.pos.y/LC, 0, LW-1)*LW + std::clamp((int)G.pos.x/LC, 0, LW-1); bool in = roofWin[c] && skyL[c] < (indoor > 0.5f ? 550 : 300); indoor += ((in ? 1.f : 0.f) - indoor)*approach(5, dt); if (in) roofR = std::min(900.f, std::max(roofR, 0.f) + dt*(130 + std::max(roofR, 0.f)*3.2f)); else roofR = std::max(-30.f, roofR - dt*(320 + std::max(0.f, roofR)*3.2f));
    { static bool ready = false; if (G.autosave < 48) ready = false; else { if (!ready) storeAll(); ready = true; packSome(1); } } // get the next autosave ready in small steps
    static float light = 0, ground2 = 0; light += dt; ground2 += dt; if (light > 1/30.f){ light = std::min(light - 1/30.f, 1/30.f); lightTick(); } for (; ground2 > 1/30.f; ground2 -= 1/30.f) groundTick();
}
void drawMobs(){
    BeginShaderMode(ES3.solid); earthUniforms(ES3.solid);
    for (int pass = 0; pass < 2; pass++) for (auto& b : G.chunks){ if (!b.mob.kind || !b.tex.id || !inView(b.pos, b.rad*1.4f + 4) || (pass == 1) != (b.mob.kind == MK_KING || b.mob.kind == MK_WORM || b.mob.kind == MK_ZERO || b.mob.kind == MK_HEART || b.mob.kind == MK_QUEEN || b.mob.kind == MK_SCORP || b.mob.kind == MK_KRAKEN || b.mob.kind == MK_DRAGON)) continue;
        const Mob& m = b.mob; float sx = 1, sy = 1, up = 0, t = m.t; switch (m.kind){ case MK_SLIME: { float q = m.hop > 0 ? sinf(m.hop*3.1416f) : 0; up = q*5; sx = 1 - q*0.14f + (m.cd < 0.18f ? 0.14f : 0) + 0.04f*sinf(t*4); sy = 2 - sx; } break; case MK_BAT: sy = 0.86f + 0.22f*sinf(t*17); up = 2.f*sinf(t*9); break; case MK_SPIDER: sx = 1 + 0.06f*sinf(t*26)*std::min(1.f, len(b.vel)*0.02f); break; case MK_GOLEM: up = std::max(0.f, sinf(t*5))*std::min(1.5f, len(b.vel)*0.06f) + m.hop*2; break;
            case MK_FROST: case MK_EYE: up = 1.6f*sinf(t*2.4f); break; case MK_IMP: up = sinf(clamp01(m.hop)*3.1416f)*4 + sinf(t*5); break; case MK_KING: { float q = m.hop > 0 ? sinf(clamp01(m.hop/0.62f)*3.1416f) : 0; up = q*26; sx = 1 - q*0.10f + (m.hop <= 0 ? 0.05f*sinf(t*5) + 0.10f*clamp01((m.cd < 0.2f ? 0.2f-m.cd : 0)*5) : 0); sy = 2 - sx; } break; case MK_HEART: sx = sy = 1 + 0.10f*m.hop; break; case MK_FIST: up = m.hop > 0 ? sinf(m.hop*2*3.1416f)*14 : 2*sinf(t*2); break; case MK_ZERO: up = 3*sinf(t*1.4f); break; case MK_QUEEN: up = m.hop > 0 ? sinf(clamp01(m.hop/0.6f)*3.1416f)*24 : 0; sx = 1 + 0.05f*sinf(t*16)*std::min(1.f, len(b.vel)*0.02f); sy = 2 - sx; break; case MK_SCORP: sy = 1 + 0.03f*sinf(t*5); break; case MK_CLAW: up = m.hop > 0 ? sinf(m.hop*2.38f*3.1416f)*9 : 0; break; case MK_KRAKEN: sx = 1 + 0.05f*sinf(t*2.4f); sy = 2 - sx; up = 2*sinf(t*1.6f); break; case MK_ARM: sy = 1 + 0.08f*sinf(t*4 + m.part); break; case MK_DRAGON: sy = 1 + 0.12f*sinf(t*7); break; }
        float shake = m.flash > 0.4f ? 0.6f : 0; Color tint{0, (unsigned char)(255*clamp01(m.flash*0.55f)), 255, 255}; Vector2 p = { b.pos.x + frandS()*shake, b.pos.y - up + frandS()*shake };
        DrawTexturePro(b.tex, {0,0,(float)b.w,(float)b.h}, {p.x, p.y, b.w*sx, b.h*sy}, {b.com.x*sx, b.com.y*sy}, b.ang*RAD2DEG, tint); }
    EndShaderMode();
}
void drawRoof(){ if (!ES3.ok) return; BeginShaderMode(ES3.roof); earthUniforms(ES3.roof); DrawTexture(ground.tex, 0, 0, WHITE); EndShaderMode(); }
void drawFriends(); void drawFriendNames(); void drawFriendChip(); void drawFriendsPanel(); void drawFriendsPage(); void friendsUpdate(float dt); void loadLocalName(); extern bool friendsOpen, hostAfter;
void drawSurvival(){
    BeginMode2D(FX.cam); if (!skyTex.id) lightTick(); drawFloor(); drawThings(true); drawSolids(); drawMobs(); drawGems(); drawRoof(); drawFlames(); drawThings(false); drawBits(); drawSpecials(); drawClaims(); drawTileGhost(); EndMode2D();
    addBlend(); DrawTexturePro(FX.light.texture, {0,0,(float)FX.light.texture.width,-(float)FX.light.texture.height}, {0,0,(float)FX.sw,(float)FX.sh}, {0,0}, 0, Color{64,64,64,0}); EndBlendMode();
    BeginMode2D(FX.cam); drawGate(); drawRocketWorld(false); drawFriends(); if (deadT < 0 && !flying()){ drawBoat(); drawPlayer(); drawSwim(); } drawRocketWorld(true); if (hurtCd > 0.35f && deadT < 0 && fmodf(gameTime*14, 1) < 0.4f) drawCharPic(myHead(), 2, {G.pos.x-6.5f, G.pos.y-6.5f+A.bob}, 1, 1, Color{255,255,255,150}); EndMode2D(); drawPots();
}
void survivalScreen(float dt){ // hud and menus
    if (flying()){ drawFlight(); return; } if (mapAnim < 0.6f){ drawFriendNames(); drawHud(dt); drawFriendChip(); } if (craftAnim > 0.02f) drawCraft(); if (mapAnim > 0.02f){ if (mapKind) drawShip(); else drawMap(); } drawNewThing(); for (auto& s : uiSparks){ float q = 1 - s.age/s.life; DrawRectangleRec({s.p.x - s.s/2*uS(), s.p.y - s.s/2*uS(), s.s*uS(), s.s*uS()}, fade(s.c, q)); } drawWipe();
}

// ---------------- achievements. each one gives you a character (CHARS, same order) ----------------
int friendsHere(); int modsOn(); const char* charKey(int k); // charKey = the real name of a character: mods can change the one on the screen
struct Achievement { Mode mode; const char* text; double need; double (*now)(); };
const Achievement ACHS[] = { // number 0 is the smiley, you always have him
    {MODE_SURVIVAL,"always yours",0,[]{ return 0.0; }}, {MODE_SURVIVAL,"burn your first tree",30,[]{ return SV.stat[ST_WOOD]; }}, {MODE_SURVIVAL,"collect 2000 wood",2000,[]{ return SV.stat[ST_WOOD]; }}, {MODE_SURVIVAL,"smash 10 crates",10,[]{ return SV.stat[ST_CRATES]; }}, {MODE_SURVIVAL,"craft the classic flamethrower",1,[]{ return (double)G.owned[1]; }},
    {MODE_SURVIVAL,"carry 1000 stone",1000,[]{ return (double)SV.res[R_STONE]; }}, {MODE_SURVIVAL,"build 50 blocks",50,[]{ return SV.stat[ST_BUILT]; }}, {MODE_SURVIVAL,"burn 25 cave monsters",25,[]{ return SV.stat[ST_MOBS]; }}, {MODE_SURVIVAL,"catch the fever",1,[]{ return SV.stat[ST_FEVER]; }}, {MODE_SURVIVAL,"open 5 chests",5,[]{ return SV.stat[ST_CHESTS]; }},
    {MODE_SURVIVAL,"craft a boat",1,[]{ return (double)std::min(1, SV.gear[GE_BOAT]); }}, {MODE_SURVIVAL,"drown in the sea",1,[]{ return (double)drowned; }}, {MODE_SURVIVAL,"beat the slime king",1,[]{ return (double)(SV.bosses&1); }}, {MODE_SURVIVAL,"beat the frost worm",1,[]{ return (double)(SV.bosses>>1&1); }}, {MODE_SURVIVAL,"beat the magma heart",1,[]{ return (double)(SV.bosses>>2&1); }}, {MODE_SURVIVAL,"beat absolute zero",1,[]{ return (double)(SV.bosses>>3&1); }},
    {MODE_SURVIVAL,"craft the industrial flamethrower",1,[]{ return (double)G.owned[WP_INDUSTRIAL]; }}, {MODE_SURVIVAL,"craft the plasma torch",1,[]{ return (double)G.owned[WP_PLASMA]; }}, {MODE_SURVIVAL,"craft the inferno cannon",1,[]{ return (double)G.owned[WP_INFERNO]; }}, {MODE_SURVIVAL,"visit 5 cities",5,[]{ return countOf(SV.city, NCITY); }}, {MODE_SURVIVAL,"visit 50 cities",50,[]{ return countOf(SV.city, NCITY); }},
    {MODE_SURVIVAL,"find area 51",1,[]{ return SV.mark.size() > 9 ? (double)SV.mark[9] : 0.0; }}, {MODE_SURVIVAL,"find the pyramids",1,[]{ return SV.mark.size() > 0 ? (double)SV.mark[0] : 0.0; }}, {MODE_SURVIVAL,"find santa's cabin",1,[]{ return SV.mark.size() > 10 ? (double)SV.mark[10] : 0.0; }}, {MODE_SURVIVAL,"find all 24 famous places",(double)NFAMOUS,[]{ return famousFound(); }}, {MODE_SURVIVAL,"go once around the earth",1,[]{ return (double)(fabsf(SV.lonTrip)/WW); }},
    {MODE_SURVIVAL,"craft 8 weapons",8,[]{ return (double)weaponsMade(); }}, {MODE_SURVIVAL,"carry 5000 gold",5000,[]{ return (double)SV.res[R_GOLD]; }}, {MODE_LIMITLESS,"limitless: paint 20k pixels",20000,[]{ return (double)painted; }}, {MODE_SURVIVAL,"beat a boss without a hit",1,[]{ return (double)cleanWin; }}, {MODE_SURVIVAL,"get all the others",(double)(NCHAR-2),[]{ return (double)(charsOpen()-1); }},
    {MODE_SURVIVAL,"carry 1000 cherry wood",1000,[]{ return (double)SV.res[R_CHERRY]; }}, {MODE_SURVIVAL,"carry 1000 bamboo",1000,[]{ return (double)SV.res[R_BAMBOO]; }}, {MODE_SURVIVAL,"find 5 kinds of wood",5,[]{ return (double)woodKinds(); }}, {MODE_SURVIVAL,"find all 13 kinds of wood",13,[]{ return (double)woodKinds(); }}, {MODE_SURVIVAL,"see the black sands",1,[]{ return (double)(SV.biomes>>BI_BLACKSAND & 1); }}, {MODE_SURVIVAL,"visit the badlands",1,[]{ return (double)(SV.biomes>>BI_BADLANDS & 1); }},
    {MODE_SURVIVAL,"find a precious stone",1,[]{ return (double)stoneKinds(); }}, {MODE_SURVIVAL,"carry 500 emeralds",500,[]{ return (double)SV.res[R_EMERALD]; }}, {MODE_SURVIVAL,"carry 500 pink salt",500,[]{ return (double)SV.res[R_SALT]; }}, {MODE_SURVIVAL,"carry 300 diamonds",300,[]{ return (double)SV.res[R_DIAMOND]; }}, {MODE_SURVIVAL,"craft the jade dragon",1,[]{ return (double)G.owned[WP_DRAGON]; }}, {MODE_SURVIVAL,"visit 10 climates",10,[]{ return (double)biomesSeen(); }},
    {MODE_SURVIVAL,"visit all 28 climates",(double)(BI_COUNT-1),[]{ return (double)biomesSeen(); }}, {MODE_SURVIVAL,"craft 15 weapons",15,[]{ return (double)weaponsMade(); }}, {MODE_SURVIVAL,"craft 31 weapons",31,[]{ return (double)weaponsMade(); }}, {MODE_SURVIVAL,"craft the sun",1,[]{ return (double)G.owned[WP_SUN]; }}, {MODE_SURVIVAL,"burn 250 monsters",250,[]{ return SV.stat[ST_MOBS]; }}, {MODE_SURVIVAL,"find a mangrove swamp",1,[]{ return (double)(SV.biomes>>BI_MANGROVE & 1); }},
    {MODE_SURVIVAL,"find the lavender and tulip fields",2,[]{ return (double)((SV.biomes>>BI_LAVENDER & 1) + (SV.biomes>>BI_TULIP & 1)); }}, {MODE_SURVIVAL,"carry 200 coral",200,[]{ return (double)SV.res[R_CORAL]; }}, {MODE_SURVIVAL,"carry 300 uranium",300,[]{ return (double)SV.res[R_URANIUM]; }}, {MODE_SURVIVAL,"throw 25 bombs",25,[]{ return SV.stat[ST_BOMBS]; }}, {MODE_SURVIVAL,"carry 50 pearls",50,[]{ return (double)SV.res[R_PEARL]; }}, {MODE_SURVIVAL,"craft the rainbow flamethrower",1,[]{ return (double)G.owned[WP_RAINBOW]; }},
    {MODE_SURVIVAL,"build 500 blocks",500,[]{ return SV.stat[ST_BUILT]; }}, {MODE_SURVIVAL,"fly 500k pixels",500000,[]{ return SV.stat[ST_FLOWN]; }}, {MODE_SURVIVAL,"visit 100 cities",100,[]{ return countOf(SV.city, NCITY); }},
    {MODE_SURVIVAL,"see the whole earth map",100,[]{ return earthDone() ? 100.0 : floor(earthSeen()*100.0/(EW*EH)); }}, {MODE_SURVIVAL,"build the rocket",6,[]{ return (double)partsDone(); }}, {MODE_SURVIVAL,"land on mars",1,[]{ return (double)(landedOn(PL_MARS)); }}, {MODE_SURVIVAL,"land on all 7 planets",7,[]{ return (double)planetsSeen(); }}, {MODE_SURVIVAL,"land on the sun",1,[]{ return (double)(landedOn(PL_SUN)); }}, {MODE_SURVIVAL,"craft the big bang",1,[]{ return (double)G.owned[WP_BANG]; }},
    {MODE_SURVIVAL,"beat the spider queen",1,[]{ return (double)(SV.bosses>>4 & 1); }}, {MODE_SURVIVAL,"beat the scorpion king",1,[]{ return (double)(SV.bosses>>5 & 1); }}, {MODE_SURVIVAL,"beat the kraken",1,[]{ return (double)(SV.bosses>>6 & 1); }}, {MODE_SURVIVAL,"beat the fire dragon",1,[]{ return (double)(SV.bosses>>7 & 1); }},
    {MODE_SURVIVAL,"beat all 8 bosses",8,[]{ int n = 0; for (int k = 0; k < NBOSS; k++) n += SV.bosses>>k & 1; return (double)n; }}, {MODE_SURVIVAL,"craft 50 weapons",50,[]{ return (double)weaponsMade(); }}, {MODE_SURVIVAL,"visit 150 cities",150,[]{ return countOf(SV.city, NCITY); }}, {MODE_SURVIVAL,"play with a friend",1,[]{ return (double)(together() && friendsHere() > 0); }}, {MODE_SURVIVAL,"play with a mod",1,[]{ return (double)(modsOn() > 0); }},
};
static_assert(sizeof ACHS/sizeof *ACHS == sizeof CHARS/sizeof *CHARS, "every character needs an achievement");
struct AchState { bool open = false; double best = 0; } achs[NCHAR]; std::vector<int> achNews; float achT = 0; Screen charsBack = S_MENU; bool inChars(){ return screen == S_CHARS || screen == S_SKIN; } // achNews = the ones that still have to be shown
int charsOpen(){ int n = 1; for (int k = 1; k < NCHAR; k++) n += achs[k].open; return n; }
struct UserName { std::string name; double when = 0; }; std::map<int, UserName> userNames; // the username of each account that was used here. the number comes from the account (nameKey), the newest name wins
std::string cleanUser(const std::string& s){ std::string r; for (unsigned char c : s) if (c < 127 && (isalnum(c) || c == '_' || c == '-') && r.size() < 16) r += (char)tolower(c); return r; }
void saveChars(){ // a small text file: name, best number, unlocked. it belongs to you and not to a world
    const char *path = "saves/characters.txt", *tmp = "saves/characters.txt.new"; FILE* f = fopen(tmp, "w"); if (!f) return; fprintf(f, "wearing %d %d\n", skin, 1); // the 1 = these achievements are from after the old sandbox mode
    for (int k = 1; k < NCHAR; k++) fprintf(f, "%s %.4f %d\n", charKey(k), achs[k].best, (int)achs[k].open);
    for (auto& u : userNames) fprintf(f, "@%s %.0f %d\n", u.second.name.c_str(), u.second.when, u.first); // old versions of the game jump over these lines
    bool ok = !ferror(f); ok = fclose(f) == 0 && ok; std::error_code ec; if (ok) fs::rename(tmp, path, ec);
}
void loadChars(const char* path = "saves/characters.txt", int join = 0){ // join: 1, 2 = add what another device has, never lose anything. 2 = keep wearing this one (if you chose one)
    FILE* f = fopen(path, "r"); if (!f) return; char n[32]; double v; int o, wear = 0, ver = 0, lines = 0;
    while (fscanf(f, "%31s %lf %d", n, &v, &o) == 3){ if (!strcmp(n, "wearing")){ wear = v >= 0 && v < NCHAR ? (int)v : 0; ver = o; } if (!ver && !o && (!strcmp(n, "coin") || !strcmp(n, "asteroid"))) v = 0; // these two had another task before
        if (n[0] == '@'){ std::string s = cleanUser(n+1); UserName& u = userNames[o]; if (!s.empty() && v > u.when && v < 1e12) u = {s, v}; if (u.name.empty()) userNames.erase(o); continue; }
        for (int k = 1; k < NCHAR; k++) if (!strcmp(n, charKey(k))){ v = v >= 0 && v < 1e15 ? v : 0; achs[k].best = join ? std::max(achs[k].best, v) : v; achs[k].open = o != 0 || (join && achs[k].open); lines++; } } fclose(f);
    if (!lines && wear){ achs[wear].open = true; achs[wear].best = ACHS[wear].need; } // one old version forgot to write the list. you can only wear a character that you have, so this one is yours
    if (join != 2 || !skin) skin = wear == 0 || achs[wear].open ? wear : 0;
}
void openChars(Screen back){ charsBack = back; go(S_CHARS); sfx(SX_WHOOSH, 0.35f, 8); }
void checkAchs(float dt){ // looks a few times per second if you did something great
    static float t = 0; t += dt; if (!achNews.empty() && !craftOpen && !mapOpen){ achT += dt; if (achT > 4.2f){ achNews.erase(achNews.begin()); achT = 0; } } if (t < 0.3f) return; t = 0; bool got = false;
    for (int k = 1; k < NCHAR; k++){ AchState& a = achs[k]; if (a.open || ACHS[k].mode != (limitless() ? MODE_LIMITLESS : MODE_SURVIVAL)) continue; a.best = std::max(a.best, ACHS[k].now()); if (a.best < ACHS[k].need) continue; a.best = ACHS[k].need; a.open = got = true; if (achNews.empty()) achT = 0; achNews.push_back(k); }
    if (got){ saveChars(); sfx(SX_WIN, 0.8f); A.happy = 2; }
}
void drawAchNews(){ // slides in from the right: you have a new character
    if (achNews.empty() || craftOpen || mapOpen) return; int k = achNews[0]; UiZoom z(TC.on ? uS() : std::max(0.75f, GetScreenHeight()/1080.f)); float sw = GetScreenWidth()/uiK, sh = GetScreenHeight()/uiK, e = easeOut(achT*3)*(1 - easeOut((achT-3.8f)*2.6f)), w = 430; Rectangle r = { sw - (w + 16 + TC.edge/uiK)*e, sh*0.50f, w, 116 };
    panel(r, 1); DrawRectangleRoundedLinesEx(r, 0.16f, 10, 2.5f, fade(ACC, 0.6f + 0.4f*sinf(achT*7))); float s = 4.6f*(1 + 0.25f*std::max(0.f, 1 - achT*2)); DrawCircleGradient((int)(r.x + 62), (int)(r.y + 62), 66, Color{255,150,40,110}, Color{255,120,30,0}); drawHead(k, {r.x + 62 - 6.5f*s, r.y + 64 - 6.5f*s}, s, s, 0, 0, fmodf(achT, 1.6f) < 0.9f ? 4 : 0, false, 0);
    txtR("achievement! new character:", r.x + 128, r.y + 14, 18, Color{255,206,150,255}); txt(CHARS[k].name, r.x + 128, r.y + 36, 32, ACC); txtR(ACHS[k].text, r.x + 128, r.y + 72, 18, RAYWHITE); txtR(says("press c to see it"), r.x + 128, r.y + 92, 15, Color{196,166,150,255});
}
void drawMe(Rectangle r); std::string friendName(); void saveSkin(); void openSkin(); void netSkin();
void drawChars(){ // the page with all characters
    float k = TC.on ? std::min(GetScreenHeight()/700.f, GetScreenWidth()/1170.f) : std::min(GetScreenHeight()/1080.f, GetScreenWidth()/1720.f); int fw = GetScreenWidth(), fh0 = GetScreenHeight(); float T = (float)GetTime(); menuT += uiDt; float fh = menuFire.h*(float)fw/menuFire.w; menuFire.step(uiDt, 0.45f); menuFire.draw({0, fh0-fh, (float)fw, fh}, 0.45f); drawEmbers(uiDt, fw, fh0, 8);
    UiZoom z(k); float sw = fw/k, sh = fh0/k, e = easeOut(menuT*3); const int COLS = TC.on ? 4 : 6; const float cw = 270, ch = 132, gx = 12, gy = 12; const bool me = charsBack == S_MENU; const int own = RULE.draw > 0; float x0 = sw/2 - (COLS*(cw+gx) - gx)/2, y0 = me ? 214 : 124; Vector2 m = mouseUi(); const float most = std::max(0.f, ((NCHAR + own + COLS-1)/COLS)*(ch+gy) - (sh - y0 - 24)); static float roll = 0, want = 0; if (menuT < 0.05f) roll = want = 0; want = std::clamp(want - wheel()*110 + dragIn({0, (y0-8)*k, (float)fw, (float)fh0})/k, 0.f, most); roll += (want - roll)*approach(14, uiDt); // the mouse wheel moves the page
    txt("characters", x0, 36 - (1-e)*20, 46, fade(ACC, e)); const char* tip = TextFormat(say("%d of %d.  every achievement gives you a new one. click to play with it", "%d of %d. every achievement gives you a new one"), charsOpen(), NCHAR); txtR(tip, x0 + 290, 56, 21, fade(Color{216,190,176,255}, e));
    if (most > 0){ float hh = sh - y0 - 24, bh = hh*hh/(hh + most); DrawRectangleRounded({x0 + COLS*(cw+gx) + 4, y0, 8, hh}, 1, 6, Color{60,34,30,(unsigned char)(200*e)}); DrawRectangleRounded({x0 + COLS*(cw+gx) + 4, y0 + (hh - bh)*roll/most, 8, bh}, 1, 6, fade(ACC, e)); }
    BeginScissorMode(0, (int)((y0-8)*k), fw, (int)((sh - y0 - 8)*k));
    if (own && easeOut(menuT*3) > 0){ /* the first place: your own drawing */
        const float q = easeOut(menuT*3); Rectangle r = { x0, y0 + (1-q)*40 - roll, cw, ch }, edit = { r.x + 118, r.y + 80, 134, 40 }; const bool have = drawn[0].have, on = myHead() == DRAWN, seen = r.y + ch > y0 - 8, in = seen && m.y > y0 - 8, hov = in && CheckCollisionPointRec(m, r), onEdit = CheckCollisionPointRec(m, edit);
        if (seen){ panel(r, q); if (on || hov) DrawRectangleRoundedLinesEx(r, 0.14f, 10, on ? 3.f : 1.6f, fade(on ? ACC : Color{255,210,150,255}, q)); if (on) DrawCircleGradient((int)(r.x+58), (int)(r.y+70), 60, Color{255,150,40,120}, Color{255,120,30,0}); float s = 4.4f; Vector2 d = nobody(mouseAt()) ? Vector2{0,0} : norm(m - Vector2{r.x+58, r.y+72}); if (have) drawHead(DRAWN, {r.x + 58 - 6.5f*s, r.y + 72 - 6.5f*s + (hov ? sinf(T*7)*3 : 0)}, s, s, (int)roundf(d.x*1.3f), (int)roundf(d.y*1.2f), hov ? 4 : 0, fmodf(T, 3.7f) < 0.12f, 0, fade(WHITE, q)); else txt("?", r.x + 46, r.y + 44, 52, fade(ACC, q));
            txt("my skin", r.x + 118, r.y + 14, 23, fade(on ? ACC : RAYWHITE, q)); txtR(on ? "playing" : have ? says("click to play") : "draw your own", r.x + 118, r.y + 46, 17, fade(on ? Color{140,230,120,255} : Color{255,190,110,255}, q));
            if (button(edit, have ? "change it" : "draw", edit.y > y0 - 8, 19)) openSkin(); else if (hov && !onEdit && !on && tapped()){ if (!have) openSkin(); else { wearDrawn = true; saveSkin(); netSkin(); sfx(SX_GOAL, 0.6f); A.happy = 1.5f; A.squash.v += 6; } } } }
    for (int c = 0; c < NCHAR; c++){
        const int at = c + own; float q = easeOut(menuT*3 - (at%COLS + at/COLS*2)*0.03f); if (q <= 0) continue; bool open = c == 0 || achs[c].open, on = myHead() == c; Rectangle r = { x0 + (at%COLS)*(cw+gx), y0 + (at/COLS)*(ch+gy) + (1-q)*40 - roll, cw, ch }; if (r.y > sh || r.y + ch < y0 - 8) continue; bool hov = m.y > y0 - 8 && m.y < sh - 16 && CheckCollisionPointRec(m, r);
        panel(r, q); if (on || (hov && open)) DrawRectangleRoundedLinesEx(r, 0.14f, 10, on ? 3.f : 1.6f, fade(on ? ACC : Color{255,210,150,255}, q)); if (on) DrawCircleGradient((int)(r.x+58), (int)(r.y+70), 60, Color{255,150,40,120}, Color{255,120,30,0});
        float s = 4.4f, bob = hov && open ? sinf(T*7)*3 : 0; Vector2 o = { r.x + 58 - 6.5f*s, r.y + 72 - 6.5f*s + bob }, d = nobody(mouseAt()) ? Vector2{0,0} : norm(m - Vector2{r.x+58, r.y+72}); drawHead(c, o, s, s, open ? (int)roundf(d.x*1.3f) : 0, open ? (int)roundf(d.y*1.2f) : 0, hov && open ? 4 : 0, open && fmodf(T + c*0.37f, 3.7f) < 0.12f, 0, fade(open ? WHITE : Color{62,46,48,255}, q));
        float tx = r.x + 118, w = cw - 130; txt(CHARS[c].name, tx, r.y + 16, 23, fade(open ? (on ? ACC : RAYWHITE) : Color{170,146,140,255}, q));
        std::string t = ACHS[c].text, l1 = t, l2; if (tw(t.c_str(), 17) > w){ size_t cut = t.rfind(' '); while (cut != std::string::npos && cut > 0 && tw(t.substr(0, cut).c_str(), 17) > w) cut = t.rfind(' ', cut-1); if (cut != std::string::npos){ l1 = t.substr(0, cut); l2 = t.substr(cut+1); } } Color tc = fade(open ? Color{206,186,176,255} : Color{160,138,132,255}, q); txtR(l1.c_str(), tx, r.y + 45, 17, tc); txtR(l2.c_str(), tx, r.y + 64, 17, tc);
        if (on) txt("playing", tx, r.y + 98, 17, fade(Color{140,230,120,255}, q)); else if (open) txtR(says("click to play"), tx, r.y + 98, 17, fade(Color{255,190,110,255}, q));
        else if (ACHS[c].need > 1){ double v = c == 30 ? charsOpen()-1 : achs[c].best; // the phoenix counts all the others
            bar({tx, r.y + 92, w, 8}, (float)(v/ACHS[c].need), Color{255,140,40,255}); txtR((fmt(v) + " / " + fmt(ACHS[c].need)).c_str(), tx, r.y + 105, 15, tc); } else txtR("locked", tx, r.y + 98, 17, tc);
        if (hov && open && !on && tapped()){ skin = c; if (wearDrawn){ wearDrawn = false; saveSkin(); } sfx(SX_GOAL, 0.6f); A.happy = 1.5f; A.squash.v += 6; saveChars(); } }
    EndScissorMode();
    if (me) drawMe({x0, 104, COLS*(cw+gx) - gx, 88});
    if (button({x0 + COLS*(cw+gx) - gx - 200, 32, 200, 60}, charsBack == S_GAME ? "back to game" : "back", true, 24) || keyHit(KEY_ESCAPE) || (charsBack == S_GAME && menuT > 0.1f && keyHit(KEY_C))){ saveChars(); go(charsBack); }
}

// ================ 7. online ================
// sign in with an email and a code (no password). worlds and characters are kept online with supabase (the table is in supabase/setup.sql).
// a second thread talks to the internet and never touches game data: it gets a copy (Job) and gives back a list of things to do (Act)
struct Json { char t = 0; std::string s; std::vector<Json> a; std::vector<std::pair<std::string, Json>> o; // t: 0 nothing, s text, n number or true/false, a list, o object
    const Json& operator[](const char* k) const { static const Json none; for (auto& p : o) if (p.first == k) return p.second; return none; } long long num() const { return atoll(s.c_str()); } bool yes() const { return t == 'n' && s == "true"; } };
bool readJson(const char*& p, const char* e, Json& j, int deep = 0){
    auto skip = [&]{ while (p < e && (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t')) p++; }; skip(); if (p >= e || deep > 20) return false;
    if (*p == '"'){ j.t = 's'; p++; while (p < e && *p != '"'){ if (*p != '\\'){ const char* q = p; while (q < e && *q != '"' && *q != '\\') q++; j.s.append(p, q); p = q; continue; } if (++p >= e) return false; char c = *p++;
            if (c == 'u'){ if (e - p < 4) return false; int v = (int)strtol(std::string(p, 4).c_str(), 0, 16); p += 4; j.s += v < 128 ? (char)v : '?'; } else j.s += c == 'n' ? '\n' : c == 't' ? '\t' : c == 'r' ? '\r' : c; } if (p >= e) return false; p++; return true; }
    if (*p == '[' || *p == '{'){ bool ob = *p == '{'; char end = ob ? '}' : ']'; j.t = ob ? 'o' : 'a'; p++; skip(); if (p < e && *p == end){ p++; return true; }
        for (;;){ Json k, v; if (ob){ if (!readJson(p, e, k, deep+1) || k.t != 's') return false; skip(); if (p >= e || *p != ':') return false; p++; } if (!readJson(p, e, v, deep+1)) return false; if (ob) j.o.emplace_back(k.s, std::move(v)); else j.a.push_back(std::move(v)); skip(); if (p >= e) return false; if (*p == end){ p++; return true; } if (*p++ != ',') return false; } }
    j.t = 'n'; while (p < e && (isalnum((unsigned char)*p) || *p == '-' || *p == '+' || *p == '.')) j.s += *p++; return !j.s.empty();
}
Json parseJson(const std::string& s){ Json j; const char* p = s.data(); if (!readJson(p, s.data()+s.size(), j)) return Json(); return j; }
std::string quote(const std::string& s){ std::string r = "\""; for (unsigned char c : s){ if (c == '"' || c == '\\'){ r += '\\'; r += (char)c; } else if (c < 32){ char b[8]; snprintf(b, 8, "\\u%04x", c); r += b; } else r += (char)c; } return r + "\""; }
std::string inUrl(const std::string& s){ std::string r; for (unsigned char c : s){ if (isalnum(c) || c == '-' || c == '_' || c == '.') r += (char)c; else { char b[4]; snprintf(b, 4, "%%%02X", c); r += b; } } return r; }
std::string hashOf(const std::string& s){ uint64_t h = 1469598103934665603ull; for (unsigned char c : s) h = (h ^ c) * 1099511628211ull; char b[20]; snprintf(b, 20, "%016llx", (unsigned long long)h); return b; }
double clockSec(){ return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
std::string packText(const std::string& raw){ int n = 0, m = 0; unsigned char* z = CompressData((const unsigned char*)raw.data(), (int)raw.size(), &n); if (!z) return ""; char* t = EncodeDataBase64(z, n, &m); MemFree(z); if (!t) return ""; std::string r(t, strnlen(t, m)); MemFree(t); return r; }
std::string unpackText(const std::string& t){ int n = 0, m = 0; if (t.empty() || t.size() % 4) return ""; for (unsigned char c : t) if (!isalnum(c) && c != '+' && c != '/' && c != '=') return ""; unsigned char* z = DecodeDataBase64((const unsigned char*)t.c_str(), &n); if (!z) return ""; unsigned char* d = DecompressData(z, n, &m); MemFree(z); if (!d) return ""; std::string r((char*)d, m > 0 ? m : 0); MemFree(d); return r; }

const char* CHARS_FILE = "characters.txt"; const size_t MOST_TEXT = 4000000; // the same limit is in setup.sql
bool syncName(const std::string& n){ // only these files go online, and only these names are accepted from there
    if (n == CHARS_FILE) return true; size_t p = n.rfind("survival_", 0) == 0 ? 9 : n.rfind("limitless_", 0) == 0 ? 10 : 0; if (!p || n.size() < p+5 || n.size() > 70 || n.substr(n.size()-4) != ".sav") return false;
    for (size_t k = p; k < n.size()-4; k++) if (!isalnum((unsigned char)n[k]) && !strchr(" ()_-", n[k])) return false; return n[n.size()-5] != ' '; }
struct Account { std::string email, id, access, refresh; double until = 0; bool in() const { return !refresh.empty(); } } acc;
struct Known { long long rev = 0; std::string hash; bool del = false; long long mtime = 0, size = 0; }; std::map<std::string, Known> known; // how every file was when it was the same here and online
struct Mine { std::string hash, data; long long mtime = 0, size = 0; }; // a file on this pc
enum { J_SEND, J_CODE, J_SYNC, J_OUT, J_WIPE }; enum { ACT_SAME, ACT_GET, ACT_ASK, ACT_GONE, ACT_FORGET };
struct Act { int kind; std::string name; Known k; std::string data, when; bool both = false; };
struct Job { int kind = J_SYNC; std::string url, key, email, code; Account acc; std::map<std::string, Known> known; std::map<std::string, Mine> mine; std::vector<Act> acts; std::string err; bool ok = false, lost = false, again = false; std::atomic<bool> done{false}; };
std::string onlineUrl = ONLINE_URL, onlineKey = ONLINE_KEY; std::unique_ptr<Job> job; std::thread worker; bool syncWant = false; double syncNext = 0, syncLast = -1, codeSent = -100; std::string onlineMsg; bool onlineBad = false;
struct Ask { std::string name, when; long long rev; }; std::vector<Ask> asks; // both changed: you have to choose

// ---- this part runs in the second thread
NetReply talk(Job& j, const char* how, const std::string& path, const std::string& body = "", const char* prefer = 0){
    std::vector<std::string> h = {"apikey: " + j.key, "Content-Type: application/json"}; if (!j.acc.access.empty()) h.push_back("Authorization: Bearer " + j.acc.access); if (prefer) h.push_back(std::string("Prefer: ") + prefer); return netSend(how, j.url + path, h, body); }
const char* whyNot(int st){ return st == 0 ? "no connection. your worlds are safe on this device" : st == 429 ? "too many tries. wait a bit" : "the server has a problem. try again later"; }
void saveAccount(const Account& a){ std::error_code ec; if (!a.in()){ fs::remove("saves/account.dat", ec); return; } std::string z = netLock(a.email + "\n" + a.id + "\n" + a.refresh); if (z.empty()) return; FILE* f = fopen("saves/account.new", "wb"); if (!f) return; bool ok = fwrite(z.data(), 1, z.size(), f) == z.size(); ok = fclose(f) == 0 && ok; if (ok) fs::rename("saves/account.new", "saves/account.dat", ec); }
bool takeSession(Job& j, const std::string& body){ Json s = parseJson(body); if (s["access_token"].s.empty() || s["refresh_token"].s.empty() || s["user"]["id"].s.empty()) return false;
    j.acc.access = s["access_token"].s; j.acc.refresh = s["refresh_token"].s; j.acc.id = s["user"]["id"].s; if (!s["user"]["email"].s.empty()) j.acc.email = s["user"]["email"].s; j.acc.until = clockSec() + std::max(60LL, s["expires_in"].num()) - 60; saveAccount(j.acc); return true; } // saved at once: the old key works only one time
bool freshAccess(Job& j){ if (!j.acc.access.empty() && clockSec() < j.acc.until) return true; j.acc.access.clear(); NetReply r = talk(j, "POST", "/auth/v1/token?grant_type=refresh_token", "{\"refresh_token\":" + quote(j.acc.refresh) + "}"); if (r.status == 200 && takeSession(j, r.body)) return true;
    if (r.status == 400 || r.status == 401 || r.status == 403){ j.lost = true; j.err = "please sign in again"; } else j.err = whyNot(r.status); return false; }
void syncJob(Job& j){
    if (!freshAccess(j)) return; NetReply r = talk(j, "GET", "/rest/v1/saves?select=name,rev,hash,size,deleted,updated_at"); if (r.status != 200){ if (r.status == 401) j.acc.access.clear(); j.err = whyNot(r.status); return; } Json list = parseJson(r.body); if (list.t != 'a'){ j.err = whyNot(500); return; }
    std::map<std::string, const Json*> cloud; std::map<std::string, int> names; for (auto& c : list.a) if (syncName(c["name"].s)) cloud[c["name"].s] = &c, names[c["name"].s]; for (auto& p : j.known) names[p.first]; for (auto& p : j.mine) names[p.first];
    auto act = [&](int kind, const std::string& n, Known k = Known()) -> Act& { j.acts.push_back({kind, n, k}); return j.acts.back(); }; std::string trouble;
    for (auto& nn : names){ const std::string& n = nn.first; auto il = j.mine.find(n); auto is = j.known.find(n); auto ic = cloud.find(n); const Mine* L = il == j.mine.end() ? 0 : &il->second; const Known* S = is == j.known.end() ? 0 : &is->second; const Json* C = ic == cloud.end() ? 0 : ic->second;
        long long rev = C ? (*C)["rev"].num() : 0; bool newL = L && (!S || L->hash != S->hash), newC = C && (!S || rev != S->rev), gone = C && (*C)["deleted"].yes(); const std::string where = "/rest/v1/saves?name=eq." + inUrl(n);
        auto fail = [&](int st){ j.err = whyNot(st); if (st == 401) j.acc.access.clear(); };
        auto up = [&]() -> bool { if (L->data.empty()){ act(ACT_FORGET, n); j.again = true; return true; } std::string t = packText(L->data); if (t.empty() || t.size() > MOST_TEXT){ trouble = "one world is too big for online: " + n; return true; }
            std::string b = "\"hash\":" + quote(L->hash) + ",\"size\":" + std::to_string(L->data.size()) + ",\"deleted\":false,\"data\":\"" + t + "\"}"; NetReply r = C ? talk(j, "PATCH", where + "&rev=eq." + std::to_string(rev) + "&select=rev", "{" + b, "return=representation") : talk(j, "POST", "/rest/v1/saves?select=rev", "{\"name\":" + quote(n) + "," + b, "return=representation");
            if (r.status == 409){ j.again = true; return true; } if (r.status == 400 || r.status == 413){ trouble = "no more space online for: " + n; return true; } if (r.status != 200 && r.status != 201){ fail(r.status); return false; } Json a = parseJson(r.body); if (a.a.empty()){ j.again = true; return true; } // somebody was faster: look again
            Known k; k.rev = a.a[0]["rev"].num(); k.hash = L->hash; k.mtime = L->mtime; k.size = L->size; act(ACT_SAME, n, k); return true; };
        auto down = [&](bool both) -> bool { NetReply r = talk(j, "GET", where + "&select=rev,hash,size,data"); if (r.status != 200){ fail(r.status); return false; } Json a = parseJson(r.body); if (a.a.empty()){ j.again = true; return true; } const Json& f = a.a[0]; std::string raw = unpackText(f["data"].s);
            if ((long long)raw.size() != f["size"].num() || hashOf(raw) != f["hash"].s || raw.empty() || (n != CHARS_FILE && raw.compare(0, 4, n[0] == 's' ? "PINS" : "PINF"))){ trouble = "a file online is damaged: " + n; return true; }
            Known k; k.rev = f["rev"].num(); k.hash = f["hash"].s; k.mtime = L ? L->mtime : 0; k.size = L ? L->size : -1; Act& x = act(ACT_GET, n, k); x.data = std::move(raw); x.both = both; return true; };
        bool ok = true; Known same; same.rev = rev; if (L){ same.hash = L->hash; same.mtime = L->mtime; same.size = L->size; }
        if (!C){ if (L) ok = up(); else act(ACT_FORGET, n); }
        else if (gone){ if (!L){ if (S) act(ACT_FORGET, n); } else if (S && !newL) act(ACT_GONE, n, same); else ok = up(); }
        else if (!L && S && S->del && !newC){ NetReply r = talk(j, "PATCH", where + "&rev=eq." + std::to_string(rev) + "&select=rev", "{\"hash\":\"\",\"size\":0,\"deleted\":true,\"data\":\"\"}", "return=representation"); if (r.status != 200){ fail(r.status); ok = false; } else if (parseJson(r.body).a.empty()) j.again = true; else act(ACT_FORGET, n); }
        else if (!L) ok = down(false);
        else if (L->hash == (*C)["hash"].s) act(ACT_SAME, n, same);
        else if (!newC) ok = up();
        else if (!newL) ok = down(false);
        else if (n == CHARS_FILE) ok = down(true);
        else act(ACT_ASK, n, same).when = (*C)["updated_at"].s;
        if (!ok) return; }
    j.err = trouble; j.ok = trouble.empty();
}
void runJob(Job* jp){ Job& j = *jp; try {
    if (j.kind == J_SYNC) syncJob(j);
    else if (j.kind == J_SEND){ NetReply r = talk(j, "POST", "/auth/v1/otp", "{\"email\":" + quote(j.email) + ",\"create_user\":true}"); j.ok = r.status == 200; if (!j.ok) j.err = r.body.find("not authorized") != std::string::npos || r.body.find("not_authorized") != std::string::npos ? "this email can't get codes yet" : r.status == 400 || r.status == 422 ? "this email does not work" : whyNot(r.status); }
    else if (j.kind == J_CODE){ NetReply r = talk(j, "POST", "/auth/v1/verify", "{\"type\":\"email\",\"email\":" + quote(j.email) + ",\"token\":" + quote(j.code) + "}"); j.acc.email = j.email; j.ok = r.status == 200 && takeSession(j, r.body); if (!j.ok) j.err = r.status >= 400 && r.status < 429 ? "wrong or old code" : whyNot(r.status); }
    else if (j.kind == J_OUT){ if (freshAccess(j)) talk(j, "POST", "/auth/v1/logout?scope=local", "{}"); j.ok = true; }
    else if (j.kind == J_WIPE){ if (freshAccess(j)){ NetReply r = talk(j, "POST", "/rest/v1/rpc/delete_my_account", "{}"); j.ok = r.status == 200 || r.status == 204; if (!j.ok) j.err = whyNot(r.status); } }
    } catch (...) { j.ok = false; j.err = "something went wrong"; } j.done = true; }

// ---- this part runs in the game
void saveKnown(){ FILE* f = fopen("saves/online.new", "wb"); if (!f) return; fprintf(f, "%s\n", acc.id.c_str()); for (auto& p : known) fprintf(f, "%lld %s %d %lld %lld %s\n", p.second.rev, p.second.hash.empty() ? "-" : p.second.hash.c_str(), (int)p.second.del, p.second.mtime, p.second.size, p.first.c_str()); bool ok = !ferror(f); ok = fclose(f) == 0 && ok; std::error_code ec; if (ok) fs::rename("saves/online.new", "saves/online.txt", ec); }
void loadKnown(){ known.clear(); FILE* f = fopen("saves/online.txt", "rb"); if (!f) return; char b[300]; if (fgets(b, 300, f)){ std::string id = b; while (!id.empty() && id.back() <= ' ') id.pop_back(); if (id == acc.id) while (fgets(b, 300, f)){ Known k; char h[40]; int d = 0, at = 0; if (sscanf(b, "%lld %39s %d %lld %lld %n", &k.rev, h, &d, &k.mtime, &k.size, &at) < 5 || !at) continue; std::string n = b + at; while (!n.empty() && n.back() <= ' ') n.pop_back(); k.hash = h[0] == '-' ? "" : h; k.del = d != 0; if (syncName(n)) known[n] = k; } } fclose(f); } // another account = start fresh
bool fileInfo(const std::string& n, long long& t, long long& s){ std::error_code ec; auto w = fs::last_write_time("saves/" + n, ec); if (ec) return false; s = (long long)fs::file_size("saves/" + n, ec); t = (long long)w.time_since_epoch().count(); return !ec; }
bool readAll(const std::string& p, std::string& d){ FILE* f = fopen(p.c_str(), "rb"); if (!f) return false; char b[65536]; size_t n; while ((n = fread(b, 1, sizeof b, f)) > 0) d.append(b, n); bool ok = !ferror(f); fclose(f); return ok; }
void startJob(int kind){
    if (job) return; job.reset(new Job()); job->kind = kind; job->url = onlineUrl; job->key = onlineKey; job->acc = acc;
    if (kind == J_SYNC){ saveChars(); job->known = known; std::error_code ec; for (auto& e : fs::directory_iterator("saves", ec)) try { std::string n = e.path().filename().string(); Mine m; if (!syncName(n) || !fileInfo(n, m.mtime, m.size) || m.size <= 0 || m.size > 60000000) continue; auto k = known.find(n);
            if (k != known.end() && k->second.mtime == m.mtime && k->second.size == m.size && !k->second.hash.empty()) m.hash = k->second.hash; else { if (!readAll("saves/" + n, m.data) || m.data.empty()){ job.reset(); syncNext = clockSec() + 5; return; } m.hash = hashOf(m.data); } job->mine[n] = std::move(m); } catch (...) {} } }
void launch(){ if (job) worker = std::thread(runJob, job.get()); }
bool playing(const std::string& n){ return (screen == S_GAME || (inChars() && charsBack == S_GAME)) && G.savePath == "saves/" + n; }
bool putAway(const std::string& n){ std::error_code ec; fs::create_directories("saves/deleted", ec); std::string s = n.substr(0, n.size()-4), to; int k = 1; do to = "saves/deleted/" + s + (k > 1 ? " " + std::to_string(k) : "") + ".sav"; while (k++ < 9999 && fs::exists(to, ec)); fs::rename("saves/" + n, to, ec); return !ec; } // never really deleted
void onlineDeleted(const std::string& path){ if (!acc.in()) return; Known& k = known[fs::path(path).filename().string()]; k.del = true; k.mtime = 0; saveKnown(); syncWant = true; }
int nameKey(){ return (int)(strtoull(hashOf(acc.id).c_str(), 0, 16) & 0x3fffffff); }
std::string myName(){ auto u = userNames.find(nameKey()); return acc.in() && u != userNames.end() ? u->second.name : ""; }
void setName(const std::string& s){ UserName& u = userNames[nameKey()]; u.when = std::max((double)time(0), u.when + 1); u.name = s; saveChars(); syncWant = true; syncNext = 0; }
void onlineResult(){
    Job& j = *job; if (j.kind != J_SEND){ if (j.acc.in() && !j.lost) acc = j.acc; } onlineMsg = j.err; onlineBad = !j.err.empty();
    if (j.kind == J_CODE && j.ok){ loadKnown(); saveKnown(); asks.clear(); syncLast = -1; syncWant = true; syncNext = 0; sfx(SX_WIN, 0.7f); }
    if (j.kind == J_SEND && j.ok) codeSent = clockSec();
    if (j.lost || j.kind == J_OUT || (j.kind == J_WIPE && j.ok)){ if (j.kind == J_WIPE && j.ok){ userNames.erase(nameKey()); saveChars(); } acc = Account(); saveAccount(acc); asks.clear(); syncWant = false; codeSent = -100; if (j.kind == J_WIPE){ known.clear(); std::error_code ec; fs::remove("saves/online.txt", ec); onlineMsg = "your account is deleted. your worlds are still on this device"; } }
    if (j.kind == J_SYNC && acc.in()){ asks.clear();
        for (auto& a : j.acts){ long long t = 0, s = -1; bool have = fileInfo(a.name, t, s), still = have ? t == a.k.mtime && s == a.k.size : a.k.size < 0;
            if (a.kind == ACT_SAME){ a.k.del = known[a.name].del && !have; if (a.k.del) j.again = true; known[a.name] = a.k; } else if (a.kind == ACT_FORGET) known.erase(a.name); else if (a.kind == ACT_ASK) asks.push_back({a.name, a.when, a.k.rev});
            else if (playing(a.name) || (!still && a.name != CHARS_FILE)) j.again = !playing(a.name) || j.again; // it changed while we were talking. look again next time
            else if (a.kind == ACT_GONE){ if (putAway(a.name)) known.erase(a.name); }
            else if (a.kind == ACT_GET){ std::string p = "saves/" + a.name, tmp = p + ".online"; FILE* f = fopen(tmp.c_str(), "wb"); if (!f) continue; bool ok = fwrite(a.data.data(), 1, a.data.size(), f) == a.data.size(); ok = fclose(f) == 0 && ok; std::error_code ec;
                if (a.name == CHARS_FILE){ if (ok) loadChars(tmp.c_str(), a.both ? 2 : 1); fs::remove(tmp, ec); if (!ok) continue; saveChars(); a.k.mtime = 0; known[a.name] = a.k; j.again = true; }
                else { if (ok) fs::rename(tmp, p, ec); if (!ok || ec){ fs::remove(tmp, ec); continue; } fileInfo(a.name, a.k.mtime, a.k.size); known[a.name] = a.k; } } }
        saveKnown(); static int rounds = 0; if (j.err.empty()) syncLast = clockSec(); if (j.again && j.err.empty() && rounds < 4){ rounds++; syncWant = true; syncNext = 0; } else { rounds = 0; if (!j.err.empty()){ syncWant = true; syncNext = clockSec() + 60; } } }
}
void onlineUpdate(){ // every frame
    if (job && job->done){ worker.join(); onlineResult(); job.reset(); }
    if (acc.in() && syncLast >= 0 && clockSec() - syncLast > 300) syncWant = true; if (!job && acc.in() && syncWant && clockSec() >= syncNext && !(screen == S_GAME && G.mode == MODE_SURVIVAL && busyNow())){ syncWant = false; startJob(J_SYNC); launch(); } }
void onlineStart(){ if (onlineUrl.empty()) return; std::string z; if (!readAll("saves/account.dat", z)) return; z = netUnlock(z); size_t a = z.find('\n'), b = a == std::string::npos ? a : z.find('\n', a+1); if (b == std::string::npos) return; acc.email = z.substr(0, a); acc.id = z.substr(a+1, b-a-1); acc.refresh = z.substr(b+1); if (acc.in()){ loadKnown(); syncWant = true; } }

std::string ago(double s){ if (s < 90) return "just now"; char b[40]; if (s < 5400) snprintf(b, 40, "%.0f minutes ago", s/60); else if (s < 129600) snprintf(b, 40, "%.0f hours ago", s/3600); else snprintf(b, 40, "%.0f days ago", s/86400); return b; }
double utcSec(const std::string& w){ int y, mo, d, h, m, s; if (sscanf(w.c_str(), "%d-%d-%dT%d:%d:%d", &y, &mo, &d, &h, &m, &s) != 6) return 0; y -= mo <= 2; int era = y/400, yo = y - era*400, doy = (153*(mo + (mo > 2 ? -3 : 9)) + 2)/5 + d-1, doe = yo*365 + yo/4 - yo/100 + doy; return (era*146097.0 + doe - 719468)*86400 + h*3600 + m*60 + s; }
void center(const char* t, float x, float y, float f, Color c, bool bold){ if (bold) txt(t, x - tw(t, f)/2.f, y, f, c); else txtR(t, x - MeasureTextEx(fReg, t, f, f*0.02f).x/2, y, f, c); }
void pageBack(){ int sw = GetScreenWidth(), sh = GetScreenHeight(); menuT += uiDt; float fh = menuFire.h*(float)sw/menuFire.w; menuFire.step(uiDt, 0.45f); menuFire.draw({0, sh-fh, (float)sw, fh}, 0.55f); drawEmbers(uiDt, sw, sh, 8); }
void drawAsk(){ // the same world was played on two devices
    pageBack(); UiZoom z(bigK()); float sw = GetScreenWidth()/uiK, sh = GetScreenHeight()/uiK, x = sw/2, y = sh/2 - 200; Ask a = asks[0]; std::string nm = a.name.substr(0, a.name.size()-4); size_t u = nm.find('_'); nm = nm.substr(0, u) + ": " + nm.substr(u+1); double now = (double)time(0); panel({x-330, y, 660, 400}); center("which one do you want?", x, y+26, 34, ACC, true); center(nm.c_str(), x, y+76, 24, RAYWHITE, true); center("this world was played on two devices", x, y+112, 19, Color{216,190,176,255});
    std::string l1 = "saved here " + ago(now - (double)GetFileModTime(("saves/" + a.name).c_str())), l2 = "saved online " + ago(now - utcSec(a.when)); center(l1.c_str(), x-160, y+160, 19, RAYWHITE); center(l2.c_str(), x+160, y+160, 19, RAYWHITE); int pick = 0; if (button({x-300, y+192, 280, 56}, "this device", !job, 22)) pick = 1; if (button({x+20, y+192, 280, 56}, "online", !job, 22)) pick = 2; if (button({x-300, y+264, 600, 56}, "keep both", !job, 22)) pick = 3; center("not sure? keep both: then nothing is lost", x, y+346, 17, Color{186,160,150,255}); if (!pick) return;
    Known k; k.rev = a.rev; bool ok = true; std::string old = "saves/" + a.name;
    if (pick == 1) known[a.name] = k; // the next sync puts this one online
    else { std::error_code ec; if (pick == 2) ok = putAway(a.name); else { std::string s = "saves/" + a.name.substr(0, a.name.size()-4) + " copy", to = s + ".sav"; for (int n = 2; fs::exists(to, ec) && n < 999; n++) to = s + " " + std::to_string(n) + ".sav"; fs::rename(old, to, ec); ok = !ec; } if (ok) known.erase(a.name); }
    if (ok){ asks.erase(asks.begin()); saveKnown(); syncWant = true; syncNext = 0; }
}
bool field(Rectangle r, std::string& s, const char* hint, size_t most, int kind, float f){ // a box to write in. kind: 0 email, 1 numbers, 2 name of a world, 3 username. true = enter
    const bool digits = kind == 1;     auto add = [&](int c){ if (s.size() < most && (digits ? c >= '0' && c <= '9' : kind == 2 ? c > 0 && c < 127 && (isalnum(c) || strchr(" ()_-", c)) : kind == 3 ? !cleanUser(std::string(1, (char)c)).empty() : c > 32 && c < 127)) s += (char)tolower(c); }; for (int c; (c = GetCharPressed()) > 0; ) add(c); if ((keyHit(KEY_BACKSPACE) || IsKeyPressedRepeat(KEY_BACKSPACE)) && !s.empty()) s.pop_back(); if ((IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL)) && keyHit(KEY_V)){ const char* c = GetClipboardText(); for (int k = 0; c && c[k] && k < 200; k++) add((unsigned char)c[k]); }
    if (TC.on){ if (tapped() && CheckCollisionPointRec(mouseUi(), r)) phoneAsk(kind == 2 ? "name of the world" : hint, s, kind == 3 ? 2 : kind); std::string a; if (phoneAnswer(a)){ s.clear(); for (unsigned char c : a) add(c); } }
    DrawRectangleRounded(r, 0.3f, 8, Color{12,8,10,255}); DrawRectangleRoundedLinesEx(r, 0.3f, 8, 2, ACC); float w = (float)tw(s.c_str(), f), x = std::min(r.x + 18, r.x + r.width - 24 - w), y = r.y + r.height/2 - f/2; if (digits) x = r.x + r.width/2 - w/2; BeginScissorMode((int)((r.x+6)*uiK), (int)(r.y*uiK), (int)((r.width-12)*uiK), (int)(r.height*uiK)); if (s.empty()) center(hint, r.x + r.width/2, y, f, Color{130,110,106,255}); else txt(s.c_str(), x, y, f, RAYWHITE); if (fmodf((float)GetTime(), 1) < 0.55f && !s.empty()) DrawRectangleRec({x + w + 3, y, 2, f}, ACC); EndScissorMode(); return keyHit(KEY_ENTER) || keyHit(KEY_KP_ENTER); }
std::string mailText, codeText, userText; extern std::string localName; void saveLocalName(); bool wantName = false, localEdit = false, wipeSure = false, userEdit = false, userLater = false, mailShown = false;
std::string onlineState(){ return job && job->kind == J_SYNC ? "saving online ..." : onlineBad ? onlineMsg : !asks.empty() ? "please choose a world" : syncLast < 0 ? "not saved online yet" : "saved online " + ago(clockSec() - syncLast); }
void drawAccount(){
    pageBack(); UiZoom z(bigK()); float sw = GetScreenWidth()/uiK, sh = GetScreenHeight()/uiK, x = sw/2, y = sh/2 - 220; bool busy = job != nullptr; const Color soft = {216,190,176,255}; if (menuT < 0.05f){ wipeSure = userEdit = userLater = mailShown = localEdit = false; if (wantName){ if (acc.in()) userEdit = true; else localEdit = true; userText = friendName(); } } else wantName = false; panel({x-300, y, 600, 420});
    auto say = [&](float at){ if (!onlineMsg.empty()) center(onlineMsg.c_str(), x, at, 18, onlineBad ? Color{255,130,100,255} : Color{150,230,130,255}); };
    if (localEdit){ center("choose your name", x, y+40, 38, ACC, true); center("your friends see it when you play together", x, y+96, 19, soft); bool en = field({x-240, y+150, 480, 62}, userText, "your name", 16, 3, 28); const std::string s = cleanUser(userText); const bool good = s.size() >= 2; center("2 to 16 letters: a-z, 0-9, _ and -", x, y+228, 17, soft);
        if ((button({x+10, y+274, 230, 56}, "save", good, 22) || en) && good){ localName = s; saveLocalName(); userText.clear(); sfx(SX_WIN, 0.6f); go(S_CHARS); return; } if (button({x-240, y+274, 230, 56}, "cancel", true, 22) || keyHit(KEY_ESCAPE)){ userText.clear(); go(S_CHARS); } return; }
    if (onlineUrl.empty()){ center("online saves", x, y+40, 38, ACC, true); center("coming soon!", x, y+150, 26, RAYWHITE, true); center("your worlds are saved on this device", x, y+196, 19, soft); }
    else if (acc.in() && (userEdit || (myName().empty() && syncLast >= 0 && !userLater))){ center("choose your username", x, y+40, 38, ACC, true); center("this name is shown in the game, not your email", x, y+96, 19, soft); bool en = field({x-240, y+150, 480, 62}, userText, "username", 16, 3, 28); const std::string s = cleanUser(userText); const bool good = s.size() >= 2;
        center("2 to 16 letters: a-z, 0-9, _ and -", x, y+228, 17, soft); if ((button({x+10, y+274, 230, 56}, "save", good, 22) || en) && good){ if (s != myName()) setName(s); userEdit = false; userText.clear(); sfx(SX_WIN, 0.6f); return; }
        if (button({x-240, y+274, 230, 56}, myName().empty() ? "later" : "cancel", true, 22) || keyHit(KEY_ESCAPE)){ userEdit = false; userLater = true; userText.clear(); } return; }
    else if (acc.in()){ const std::string me = myName(); center("your account", x, y+26, 38, ACC, true); center(me.empty() ? "no username yet" : me.c_str(), x, y+80, 28, RAYWHITE, true); std::string st = onlineState(); center(st.c_str(), x, y+120, 18, onlineBad ? Color{255,130,100,255} : soft); center(mailShown ? acc.email.c_str() : "sign in with the same email on another device to play there", x, y+148, 17, soft);
        if (button({x-240, y+182, 480, 52}, "save online now", !busy, 22)){ syncWant = true; syncNext = 0; onlineBad = false; onlineMsg.clear(); }
        if (button({x-240, y+246, 230, 50}, me.empty() ? "choose username" : "change username")){ userEdit = true; userText = me; } if (button({x+10, y+246, 230, 50}, mailShown ? "hide my email" : "show my email")) mailShown = !mailShown;
        if (button({x-240, y+308, 230, 50}, "sign out", !busy)){ startJob(J_OUT); launch(); }
        if (button({x+10, y+308, 230, 50}, wipeSure ? "really delete?" : "delete account", !busy)){ if (wipeSure){ startJob(J_WIPE); launch(); wipeSure = false; } else wipeSure = true; } center(wipeSure ? "this deletes your email and all online worlds forever. this device keeps its worlds" : "signing out keeps your worlds on this device", x, y+376, 15, wipeSure ? Color{255,150,120,255} : soft); }
    else if (codeSent < 0){ center("sign in", x, y+30, 38, ACC, true); center("play on all your devices with the same progress", x, y+86, 19, soft); bool en = field({x-240, y+134, 480, 58}, mailText, "your email", 100, 0, 24), good = mailText.find('@') != std::string::npos && mailText.find('@') > 0 && mailText.rfind('.') != std::string::npos && mailText.rfind('.') > mailText.find('@')+1 && mailText.back() != '.';
        if ((button({x-240, y+210, 480, 56}, busy ? "sending ..." : "send me a code", good && !busy, 22) || en) && good && !busy){ onlineMsg.clear(); codeText.clear(); startJob(J_SEND); job->email = mailText; launch(); } say(y+284); center("new here? this makes your account. no password needed", x, y+328, 16, soft); center("your email is only used to sign in. your worlds are stored online", x, y+352, 16, soft); }
    else { center("write the code", x, y+30, 38, ACC, true); std::string l = "we sent it to " + mailText; center(l.c_str(), x, y+86, 19, soft); bool en = field({x-160, y+130, 320, 66}, codeText, "code", 10, 1, 34), good = codeText.size() >= 6; if ((button({x-240, y+214, 480, 56}, busy ? "one moment ..." : "sign in", good && !busy, 22) || en) && good && !busy){ onlineMsg.clear(); startJob(J_CODE); job->email = mailText; job->code = codeText; launch(); } say(y+286);
        int left = (int)ceil(60 - (clockSec() - codeSent)); std::string again = left > 0 ? "new code in " + std::to_string(left) : "send a new code"; if (button({x-240, y+322, 230, 46}, again.c_str(), left <= 0 && !busy, 18)){ onlineMsg.clear(); codeText.clear(); startJob(J_SEND); job->email = mailText; launch(); } if (button({x+10, y+322, 230, 46}, "other email", !busy, 18)){ codeSent = -100; onlineMsg.clear(); } center("nothing there? look in the spam folder", x, y+384, 15, soft); }
    if (button({x-100, y+440, 200, 48}, "back") || keyHit(KEY_ESCAPE)) go(S_CHARS);
}
bool needSignIn(){ return !acc.in() && !onlineUrl.empty(); }
void drawMe(Rectangle r){ // on top of the characters: your name and your account
    panel(r); std::string n = friendName(); txt(n.empty() ? "no name yet" : n.c_str(), r.x+24, r.y+14, 30, n.empty() ? Color{190,166,156,255} : RAYWHITE); std::string l = !acc.in() ? "sign in to play on all your devices with the same progress" : onlineState(); txtR(l.c_str(), r.x+24, r.y+54, 18, acc.in() && onlineBad ? Color{255,130,100,255} : acc.in() && syncLast >= 0 ? Color{150,230,130,255} : Color{216,190,176,255}); // never the email: other people can see the screen
    if (button({r.x + r.width - 460, r.y+17, 220, 54}, n.empty() ? "choose a name" : "change name", true, 21)){ wantName = true; go(S_ACCOUNT); } if (button({r.x + r.width - 228, r.y+17, 208, 54}, acc.in() ? "my account" : "sign in", true, 21)) go(S_ACCOUNT); }
void onlineSaved(){ if (acc.in()){ syncWant = true; syncNext = 0; } }
std::string onlineLine(){ return acc.in() ? onlineState() : ""; }
#include <unordered_set>
#include "friends.h"
#include <deque>
#include "mods.h"
#include "skin.h"
bool screenAsk(){ return !asks.empty() && acc.in() && (screen == S_MENU || screen == S_SAVES || screen == S_ACCOUNT); }

// ================ 8. main ================
void goFull(bool full){
    int mon = GetCurrentMonitor(); Vector2 mp = GetMonitorPosition(mon); int mw = GetMonitorWidth(mon), mh = GetMonitorHeight(mon);
    if (full){ SetWindowState(FLAG_WINDOW_UNDECORATED); SetWindowSize(mw, mh); SetWindowPosition((int)mp.x, (int)mp.y); }
    else { ClearWindowState(FLAG_WINDOW_UNDECORATED); SetWindowSize(1280, 720); SetWindowPosition((int)mp.x + (mw-1280)/2, (int)mp.y + (mh-720)/2); }
}
Font loadFont(const unsigned char* data, int size, int px){ // mipmaps keep small text smooth
    Font f = LoadFontFromMemory(".ttf", data, size, px, NULL, 0); GenTextureMipmaps(&f.texture); SetTextureFilter(f.texture, TEXTURE_FILTER_TRILINEAR); return f;
}
void loadAll(){
    fUI = loadFont(ui_ttf, ui_ttf_len, 72); fReg = loadFont(uireg_ttf, uireg_ttf_len, 48); fTitle = loadFont(title_ttf, title_ttf_len, 64);
    for (int k=0;k<400;k++) stars.push_back({frand(), frand()});
    startMods(); initEffects(); fs::create_directories("saves"); loadChars(); loadSkin(); loadLocalName(); initSound(); makeEarth(); onlineStart();
}
void phoneEvent(int what){ // the phone shows another app or a message: stop, save, be quiet
    if (soundOn){ if (what) PauseAudioStream(soundOutS); else ResumeAudioStream(soundOutS); } if (!what || !charTex.id) return; bool game = screen == S_GAME || (inChars() && charsBack == S_GAME); if (game && !craftOpen && !mapOpen && screen == S_GAME) paused = true;
    if (what == 2){ if (lobby) closeLobby("the lobby was closed because you left the game"); if (game){ saveGame(); onlineSaved(); } saveChars(); }
}
int main(){
#if defined(PLATFORM_ANDROID) || defined(PLATFORM_IOS)
    phoneStart(); phonePause = phoneEvent; const int SW = 900, SH = 470; InitWindow(0, 0, "pixel inferno"); SetExitKey(0); rngState = hash32((uint32_t)time(0)) | 1;
#else
    ChangeDirectory(GetApplicationDirectory()); if (const char* home = getenv("PIXEL_HOME")) if (DirectoryExists(home)) ChangeDirectory(home); // the launcher says where the saves and mods are. else: saves/ is always next to the exe, no matter where the game is started from
#ifdef __linux__
    if (FILE* f = fopen(".can_write", "wb")){ fclose(f); remove(".can_write"); } else { const char* h = getenv("HOME"); std::error_code ec; std::string d = std::string(h ? h : "/tmp") + "/.local/share/pixel-inferno"; fs::create_directories(d, ec); ChangeDirectory(d.c_str()); } // the game is in a folder where nobody may write (like /opt)
#endif
    SetConfigFlags(FLAG_WINDOW_TRANSPARENT | FLAG_WINDOW_UNDECORATED | FLAG_WINDOW_TOPMOST | FLAG_VSYNC_HINT | FLAG_MSAA_4X_HINT);
    const int SW = 900, SH = 470;
    InitWindow(SW, SH, "pixel inferno"); rngState = hash32((uint32_t)GetRandomValue(1, 1<<30)) | 1;
    { int mon = GetCurrentMonitor(); Vector2 mp = GetMonitorPosition(mon); SetWindowPosition((int)mp.x + (GetMonitorWidth(mon)-SW)/2, (int)mp.y + (GetMonitorHeight(mon)-SH)/2); }
    // run as fast as the screen can show (vsync). the target is only a safety limit if vsync is turned off
    SetExitKey(0); SetTargetFPS(std::max(60, GetMonitorRefreshRate(GetCurrentMonitor())) + 10);
#endif
    Image li = LoadImageFromMemory(".png", logo_png, logo_png_len); logoTex = LoadTextureFromImage(li); UnloadImage(li);
    GenTextureMipmaps(&logoTex); SetTextureFilter(logoTex, TEXTURE_FILTER_TRILINEAR);
    if (!PHONE){ Image ii = LoadImageFromMemory(".png", icon_png, icon_png_len); SetWindowIcon(ii); UnloadImage(ii); }
    // ---- splash: transparent window with the logo, fl-studio style
    const char* steps[] = {"loading fonts", "heating up flamethrowers", "generating pixels", "lighting the fire"};
    float st = 0, total = 2.8f; bool loaded = false;
    std::vector<Ember> sp;
    while (!WindowShouldClose() && st < total){
        float dt = std::min(GetFrameTime(), 1/30.f); st += dt;
        if (!loaded && st > 0.3f){ loadAll(); loaded = true; }
        float in = easeOut(st/0.7f), out = 1 - easeOut((st - (total-0.45f))/0.45f);
        float a = std::min(in, out);
        BeginDrawing(); ClearBackground(PHONE ? Color{8,9,16,255} : BLANK); rlPushMatrix(); if (PHONE){ float k = std::min(GetScreenWidth()/(float)SW, GetScreenHeight()/(float)SH); rlTranslatef((GetScreenWidth() - SW*k)/2, (GetScreenHeight() - SH*k)/2, 0); rlScalef(k, k, 1); }
        float lw = SW*0.92f*(0.92f + 0.08f*in) * (1 + 0.05f*(1-out)), sc = lw / logoTex.width;
        float lx = SW/2.f - lw/2, ly = SH/2.f - logoTex.height*sc/2 - 20;
        static float ember = 0; ember += dt*20; for (; ember > 1; ember -= 1){ Ember e; e.p = { SW*0.12f + frand()*SW*0.2f, ly + logoTex.height*sc*0.55f }; e.v = {(frand()-0.5f)*20, -30-frand()*50}; e.max = e.life = 1+frand(); e.size = 3+(float)GetRandomValue(0,2)*2; sp.push_back(e); }
        for (auto& e : sp){ e.life -= dt; e.p.x += e.v.x*dt; e.p.y += e.v.y*dt; DrawRectangleV(e.p, {e.size,e.size}, fade(lerpC(Color{220,50,20,255}, Color{255,210,80,255}, clamp01(e.life/e.max)), a*e.life/e.max)); }
        sp.erase(std::remove_if(sp.begin(), sp.end(), [](const Ember& e){ return e.life <= 0; }), sp.end());
        DrawTextureEx(logoTex, {lx, ly}, 0, sc, fade(WHITE, a));
        float pr = std::clamp(st / (total - 0.5f), 0.f, 1.f);
        float bw = SW*0.5f, bx = SW/2.f - bw/2, by = SH - 52;
        DrawRectangleRounded({bx, by, bw, 6}, 1, 6, fade(Color{20,20,30,200}, a));
        DrawRectangleRounded({bx, by, bw*easeOut(pr), 6}, 1, 6, fade(Color{255,150,40,255}, a));
        if (loaded){ const char* s2 = steps[std::min(3, (int)(pr*4))]; Vector2 m = MeasureTextEx(fReg, s2, 18, 0.5f);
            DrawTextEx(fReg, s2, {SW/2.f - m.x/2 + 1, by + 15}, 18, 0.5f, fade(Color{0,0,0,200}, a));
            DrawTextEx(fReg, s2, {SW/2.f - m.x/2, by + 14}, 18, 0.5f, fade(Color{255,220,190,255}, a)); }
        rlPopMatrix(); EndDrawing();
    }
    if (!loaded){ if (PHONE) std::_Exit(0); CloseWindow(); return 0; }
    // ---- straight into fullscreen
    bool full = true; if (!PHONE){ ClearWindowState(FLAG_WINDOW_TOPMOST); SetWindowState(FLAG_WINDOW_RESIZABLE); goFull(true); }
    fadeA = 1;
    while (!WindowShouldClose() && !wantQuit){
        if (IsWindowMinimized() || GetScreenHeight() < 100){ BeginDrawing(); EndDrawing(); continue; } // nothing to draw, so the game waits
        float dt = std::min(GetFrameTime(), 1/30.f); uiDt = dt; TC.edge = phoneEdge(); touchFrame(touchMode(), dt); onlineUpdate(); friendsUpdate(dt); modsUpdate();
        if (!PHONE && keyHit(KEY_F11)){ full = !full; goFull(full); }
        bool inGame = screen == S_GAME; if (inGame){ gameUpdate(dt); renderEffects(); }
        BeginDrawing(); ClearBackground(Color{8,9,16,255});
        if (inGame) gameDraw(dt); else if (screenAsk()) drawAsk(); else if (screen == S_MENU) drawMenu(); else if (screen == S_ACCOUNT) drawAccount(); else if (screen == S_FRIENDS) drawFriendsPage(); else if (screen == S_MODS) drawModsPage(); else if (screen == S_CHARS) drawChars(); else if (screen == S_SKIN) drawSkinPage(); else drawSaves();
        // force framebuffer alpha to opaque so the transparent splash window never shows the desktop in-game
        rlSetBlendFactorsSeparate(0 /*ZERO*/, 1 /*ONE*/, 1 /*ONE*/, 0 /*ZERO*/, 0x8006, 0x8006);
        BeginBlendMode(BLEND_CUSTOM_SEPARATE); DrawRectangle(0,0,GetScreenWidth(),GetScreenHeight(),Color{0,0,0,255}); EndBlendMode();
        if (fadeA > 0){ DrawRectangle(0,0,GetScreenWidth(),GetScreenHeight(),Color{8,9,16,(unsigned char)(255*fadeA)}); fadeA = std::max(0.f, fadeA - dt*3.5f); }
        EndDrawing();
    }
    if (lobby) closeLobby(""); if (screen == S_GAME || (inChars() && charsBack == S_GAME)) saveGame(); saveChars();
    if (acc.in() && !(PHONE && WindowShouldClose())){ // the last changes go online before the window closes. a click or esc skips it
        screen = S_MENU; wantQuit = false; syncWant = true; syncNext = 0; double end = clockSec() + 12, from = clockSec(); bool stop = WindowShouldClose();
        while ((job || (syncWant && !onlineBad)) && clockSec() < end && (stop || !WindowShouldClose())){ uiDt = std::min(GetFrameTime(), 1/30.f); touchFrame(0, uiDt); onlineUpdate(); if (clockSec() - from > 0.5 && (keyHit(KEY_ESCAPE) || tapped())) break;
            BeginDrawing(); ClearBackground(Color{8,9,16,255}); pageBack(); { UiZoom z(bigK()); center("saving your worlds online ...", GetScreenWidth()/uiK/2, GetScreenHeight()/uiK/2 - 20, 30, RAYWHITE, true); center(says("click to skip"), GetScreenWidth()/uiK/2, GetScreenHeight()/uiK/2 + 30, 17, Color{190,170,160,255}); } EndDrawing(); } }
    if (PHONE){ closeSound(); phoneQuit(); std::_Exit(0); } // android may keep the program alive, so it has to start clean next time
    closeSound(); CloseWindow(); if (worker.joinable()){ if (!job || !job->done) std::_Exit(0); worker.join(); } return 0; // still talking to a slow server: just leave, everything is saved here
}
