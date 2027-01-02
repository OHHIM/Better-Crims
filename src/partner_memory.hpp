// Your partner is with you again after a load. This is Partner Memory 1.1.2 by kunaiss, https://github.com/kunaiss, as a part of
// Better Crims. SPDX-License-Identifier: MIT
//
// Notes with every save whether your partner was with you, per save slot. When a save
// made together is loaded, your partner is put next to you while the game is still
// coming in, in your group and following you, the state the game itself has when you
// are together. No phone call and no menu. Saves are never changed, only their number is read.
#pragma once
#include <cmath>
#include <cstddef>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include "vise.h"
#ifdef PM_TEST
#include "../tests/test_os.h"
#endif

namespace partner_memory {
using u8 = uint8_t; using u16 = uint16_t; using u32 = uint32_t; using u64 = uint64_t;

// The game's code
constexpr u32 kSaveStart = 0x028B8330;   // (slot, type): every save of the story starts here
constexpr u32 kLoadStart = 0x0289D6D0;   // (slot, ?, ?) -> 0 when that load was taken
constexpr u32 kSaveState = 0x078CCD78, kSaveResult = 0x0692CF3C; // result: 1 busy, 0 saved, 2 failed
constexpr u32 kFileName = 0x078B4880;    // "SARC0015": the save last loaded or written
// Jason and Lucia each have lists of who has frozen them, made them unhittable, taken their collision, hidden them...
// A name is a script and a reason, and a script can only take back its own. While you are apart the game's own script
// has your partner frozen and hidden that way.
constexpr u32 kEntity = 0x00350170;      // (ped handle) -> the game's object
constexpr u32 kLists = 0x051CCAF0;       // (object) -> their record; the lists start at +0x10
constexpr u32 kStrike = 0x019D0A70;      // (lists, which, name): off the list, and applied when it was the last
constexpr u32 kLock = 0x00004B40, kUnlock = 0x04D9DAB0, kNativeLock = 0x0AAD44E0; // what every native holds
constexpr u32 kApartReasons[] = {0x268DC584, 0x994EDFE1, 0x9B210C12}; // what that script gives while you are apart (seen in game)
constexpr u32 kEngineReasons[] = {0xC26B1ED5, 0xEA6EA8E6}; // not a script: until the ground is there
// Focusing on your partner (LT) offers Meet Up, from a script that goes by its own memory of you being apart.
constexpr u32 kLibrary = 0x0A9B3E18;     // everything you can be offered; the rows there are now at +0xBF0
constexpr u32 kBlockRow = 0x036D6610;    // (library, kind): on the list of kinds that are not offered
constexpr u32 kTriggerRow = 0x036C2F30;  // (row): fires OnTriggered delegates (+0x864/+0x868) so the game runs Meet Up
constexpr u32 kBlocked = 0x1B04;         // that list: how many, then the kinds, 16 at most
constexpr u32 kMenuRow = 0xC11A5A52;     // Meet Up / Split Up in the partner menu, that one is right
struct Check { u32 rva; u8 bytes[16]; };
constexpr Check kChecks[] = {
    {kSaveStart, {0x48,0x83,0xEC,0x28,0x31,0xC0,0x89,0x15,0x44,0x4A,0x01,0x05,0x85,0xC9,0xBA,0x0F}},
    {kLoadStart, {0x56,0x57,0x53,0x48,0x83,0xEC,0x20,0x83,0x3D,0xE6,0xA0,0x55,0x07,0x00,0x75,0x28}},
    {kEntity, {0x56,0x48,0x83,0xEC,0x20,0xE8,0x56,0x71,0x0E,0x00,0x48,0x85,0xC0,0x74,0x1E,0x48}},
    {kLists, {0x41,0x56,0x56,0x57,0x55,0x53,0x48,0x8B,0x15,0xAB,0xEC,0x77,0x05,0x8B,0x82,0x48}},
    {kStrike, {0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x55,0x53,0x48,0x83,0xEC,0x48}},
    {kBlockRow, {0x56,0x57,0x48,0x83,0xEC,0x28,0x89,0xD6,0x48,0x89,0xCF,0xE8,0x30,0x00,0x00,0x00}},
    {kTriggerRow, {0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x55,0x53,0x48,0x81,0xEC,0xA8}},
    {kLock, {0x41,0x57,0x41,0x56,0x56,0x57,0x55,0x53,0x48,0x83,0xEC,0x28,0x8B,0x69,0x1C,0x48}},
    {kUnlock, {0x48,0x8B,0x01,0xFF,0x49,0x10,0x75,0x2A,0x49,0xB8,0x00,0x00,0x00,0x00,0xFF,0xFF}},
};
// What the game gives someone who follows you (Better Crims puts your partner back the same way)
constexpr u32 kMoods[] = {0x792C2F10, 0xCE7B653E}, kFollower = 0x8B214D16;
constexpr int kSlots = 64;
constexpr float kPi = 3.14159265f;

struct Handle { u64 a = 0, b = 0; bool operator==(const Handle& o) const { return a == o.a && b == o.b; } };
struct Vec { float x = 0, y = 0, z = 0, w = 0; };

const vise_host_api_v1* g_host = nullptr;
vise_handle_t g_save_hook{}, g_load_hook{};
u8* g_base = nullptr;
char g_ini[512]{};
bool g_on = true, g_started = false;

vise_str_view_t view(const char* t) { vise_str_view_t v{}; v.data = t; v.len = strlen(t); return v; }
void say(vise_log_level_t level, const char* f, ...)
{
    char t[400];
    const int n = snprintf(t, sizeof t, "[BC] together: ");
    va_list a;
    va_start(a, f);
    vsnprintf(t + n, sizeof t - n, f, a);
    va_end(a);
#ifdef PM_TEST
    if (g_host) g_host->log(g_host->ctx, level, view(t));
#else
    log_line(t, level);
#endif
}
#define INFO(...) say(VISE_LOG_INFO, __VA_ARGS__)
#define WARN(...) say(VISE_LOG_WARN, __VA_ARGS__)

bool peek(const void* from, void* to, size_t n)
{
    SIZE_T got = 0;
    return from && ReadProcessMemory(GetCurrentProcess(), from, to, n, &got) && got == n;
}
template <class T> T at(const u8* p, T none = {}) { T v; return peek(p, &v, sizeof v) ? v : none; }

// ---- natives ----------------------------------------------------------------

struct Native { const char* name; u64 hash; bool bad; };
struct Args {
    vise_native_ctx_v1 c{};
    Args() { c.size = sizeof c; }
    Args& i(u64 v) { c.args[c.arg_count++] = v; return *this; }
    Args& f(float v) { u32 b; memcpy(&b, &v, 4); return i(b); }
    Args& h(const Handle& v) { return i(v.a).i(v.b); }
    Args& v(const Vec& p) { memcpy(&c.args[c.arg_count], &p, 16); c.arg_count += 2; return *this; }
};
bool call(Native& n, Args& a)
{
    if (n.bad) return false;
    vise_status_t s = VISE_OK;
    if (!n.hash) s = g_host->resolve_native_name(g_host->ctx, view(n.name), &n.hash);
    if (s == VISE_OK) s = g_host->invoke_native(g_host->ctx, n.hash, &a.c);
    if (s == VISE_OK) return true;
    n.bad = s != VISE_ERR_UNAVAILABLE; // that one is only: not right now
    WARN("%s did not work (%d)", n.name, int(s));
    return false;
}
#define NATIVE(id, name) Native id{name, 0, false}
NATIVE(nPlayer, "PLAYER::GET_PLAYER_PED"); NATIVE(nPartner, "PLAYER::_GET_PARTNER_PED");
NATIVE(nActive, "PLAYER::_IS_SWITCH_PARTNER_ACTIVE"); NATIVE(nPending, "PLAYER::_IS_STORY_PARTNER_PENDING");
NATIVE(nWho, "PLAYER::_GET_PLAYER_CHARACTER_HASH"); NATIVE(nSwap, "PLAYER::_GET_PLAYER_CHARACTER_SWAP_ACTIVE");
NATIVE(nCutscene, "ANIMSCENE::_IS_CUTSCENE_PLAYING");
NATIVE(nMission, "VISE::_IS_MISSION_ACTIVE"); NATIVE(nFadedIn, "CAMERA::IS_SCREEN_FADED_IN");
NATIVE(nExists, "ENTITY::DOES_ENTITY_EXIST");
NATIVE(nDead, "ENTITY::IS_ENTITY_DEAD"); NATIVE(nCoords, "ENTITY::GET_ENTITY_COORDS");
NATIVE(nMove, "ENTITY::SET_ENTITY_COORDS_NO_OFFSET"); NATIVE(nInCar, "PED::IS_PED_IN_ANY_VEHICLE");
NATIVE(nGroup, "PED::_ARE_BOTH_PEDS_IN_SAME_BUDDY_GROUP"); NATIVE(nFollows, "PED::_GET_PED_IS_FOLLOWING_PED");
NATIVE(nStop, "TASK::CLEAR_PED_TASKS_IMMEDIATELY"); NATIVE(nHeading, "ENTITY::GET_ENTITY_HEADING");
NATIVE(nTurn, "ENTITY::SET_ENTITY_HEADING"); NATIVE(nSight, "ENTITY::HAS_ENTITY_CLEAR_LOS_TO_ENTITY");
NATIVE(nGround, "ENTITY::HAS_COLLISION_LOADED_AROUND_ENTITY"); NATIVE(nVisible, "ENTITY::IS_ENTITY_VISIBLE");
NATIVE(nShow, "ENTITY::SET_ENTITY_VISIBLE"); NATIVE(nFrozen, "ENTITY::_IS_ENTITY_FROZEN");
NATIVE(nFreeze, "ENTITY::FREEZE_ENTITY_POSITION"); NATIVE(nSolid, "ENTITY::SET_ENTITY_COLLISION");
NATIVE(nMyGroup, "PED::GET_PED_GROUP_INDEX"); NATIVE(nJoin, "PED::SET_PED_AS_GROUP_MEMBER");
NATIVE(nBuddy, "PED::_BUDDY_ADD_PED"); NATIVE(nEvents, "PED::_SET_BLOCK_EVENTS_FOR_BUDDY_PEDS");
NATIVE(nMood, "PED::_PUSH_MOOD_ON_PED"); NATIVE(nDecide, "EVENT::SET_DECISION_MAKER");
NATIVE(nSetActive, "PLAYER::_SET_IS_SWITCH_PARTNER_ACTIVE"); NATIVE(nMyCar, "PED::GET_VEHICLE_PED_IS_USING");
NATIVE(nSeat, "VEHICLE::IS_VEHICLE_SEAT_FREE"); NATIVE(nSit, "PED::SET_PED_INTO_VEHICLE");
NATIVE(nPerschar, "PERSCHAR::_GET_PERSCHAR_INDEX_FROM_PED_INDEX");
NATIVE(nPerscharPos, "PERSCHAR::_SET_PERSCHAR_POSITION");
NATIVE(nPerscharUpdate, "PERSCHAR::_UPDATE_PERSCHAR_FROM_PED");
NATIVE(nPerscharFreeze, "PERSCHAR::_PERSCHAR_FREEZE_SCHEDULE");
NATIVE(nPerscharUnfreeze, "PERSCHAR::_PERSCHAR_UNFREEZE_SCHEDULE");
NATIVE(nPerscharClaim, "PERSCHAR::_TRY_TO_CLAIM_PERSCHAR_OWNERSHIP");
NATIVE(nPerscharRelease, "PERSCHAR::_RELEASE_PERSCHAR_OWNERSHIP");
NATIVE(nThreadReset, "SCRIPT::SCRIPT_THREAD_ITERATOR_RESET");
NATIVE(nThreadNext, "SCRIPT::SCRIPT_THREAD_ITERATOR_GET_NEXT_THREAD_ID");

bool yes(Native& n, Args a = {}) { return call(n, a) && (a.c.returns[0] & 0xFF) != 0; }
Handle handle(Native& n, Args a = {}) { return call(n, a) ? Handle{a.c.returns[0], a.c.returns[1]} : Handle{}; }
bool exists(const Handle& p) { return (p.a | p.b) && yes(nExists, Args().h(p)); }
bool where(const Handle& p, Vec& out)
{
    Args a;
    a.h(p).i(1);
    if (!call(nCoords, a)) return false;
    memcpy(&out, a.c.returns, 16);
    return out.x != 0 || out.y != 0;
}
float apart(const Vec& a, const Vec& b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z)); }
float number(Native& n, Args a) { float v = 0; if (call(n, a)) memcpy(&v, a.c.returns, 4); return v; }
void act(Native& n, Args a) { call(n, a); }
bool in_car(const Handle& p) { return yes(nInCar, Args().h(p).i(0).i(0).i(0)); }

// ---- what is noted per save ---------------------------------------------------

struct Note { bool known = false, with = false; u32 who = 0; };
const char* slot_key(int slot, char (&k)[16]) { snprintf(k, sizeof k, "slot%02d", slot); return k; }
const char* name_of(u32 who) { return who == 0xD058819F ? "Lucia" : who == 0x072B3FF4 ? "Jason" : "someone"; }
Note read_note(int slot)
{
    char k[16], t[64]{}, with[16]{};
    Note n;
    GetPrivateProfileStringA("saves", slot_key(slot, k), "", t, sizeof t, g_ini);
    if (sscanf(t, "%15[a-z],%x", with, &n.who) == 2) n.known = true, n.with = !strcmp(with, "together");
    return n;
}
void write_note(int slot, bool with, u32 who)
{
    char k[16], t[64];
    snprintf(t, sizeof t, "%s,%08X", with ? "together" : "alone", who);
    if (WritePrivateProfileStringA("saves", slot_key(slot, k), t, g_ini)) INFO("save %d noted: %s, playing %s", slot, with ? "together" : "alone", name_of(who));
    else WARN("save %d could not be noted: %s can't be written", slot, g_ini);
}

// ---- hooks: only keep what happened, the tick does the rest ---------------------

volatile long g_save_slot = -1, g_save_type = 0, g_save_with = 0, g_save_who = 0, g_saves = 0;
volatile long g_load_slot = -1, g_loads = 0;
volatile long g_now_with = -1, g_now_who = 0; // from the last tick; what a save gets
using SaveStart = void (*)(int, int);
using LoadStart = int (*)(int, int, int);
SaveStart g_save_start = nullptr;
LoadStart g_load_start = nullptr;

void on_save_start(int slot, int type)
{
    g_save_slot = slot < 0 ? 15 : slot;
    g_save_type = type;
    g_save_with = g_now_with;
    g_save_who = g_now_who;
    g_save_start(slot, type);
    InterlockedIncrement(&g_saves);
}
int on_load_start(int slot, int a, int b)
{
    const int r = g_load_start(slot, a, b);
    if (r == 0) g_load_slot = slot, InterlockedIncrement(&g_loads);
    return r;
}

// ---- after a load ---------------------------------------------------------------

enum Step { kIdle, kWait, kTry, kHold };
struct State {
    Step step = kIdle;
    int slot = -1, tries = 0, puts = 0, joins = 0, good = -1;
    u32 who = 0;
    bool with = false, seen = false, done = false, met = false;
    double t = 0, all = 0; // in this step, since the load
    double stable = 0, told = 1, joined = 99, above = 0, pc_sync = 0, met_try = 0;
    Vec to{}, base{};
} S;
bool g_pc_frozen = false;
Handle g_pc_owned{};
int g_pc_owner_thread = 0;
double g_coming = 0; // seconds your partner still counts as on the way
double g_split_since = 0;
long g_saves_done = 0, g_loads_done = 0;
bool g_first = true, g_saving = false, g_resume = false;

// Saves, on a thread of its own: in the pause menu there are no ticks, and you may quit from there.
void watch_saves()
{
    if (g_saves != g_saves_done) {
        g_saves_done = g_saves, g_saving = true;
        INFO("save %ld started (type %ld), you are %s", g_save_slot, g_save_type, g_save_with == 1 ? "together" : g_save_with == 0 ? "alone" : "not in the game yet");
    }
    if (!g_saving) return;
    const u32 state = at<u32>(g_base + kSaveState), result = at<u32>(g_base + kSaveResult, 1);
    if (result == 2) g_saving = false, INFO("save %ld was not written", g_save_slot);
    else if (result == 0 && (state == 0 || state >= 0x13)) {
        g_saving = false;
        if (g_save_with >= 0 && g_save_who && g_save_slot >= 0 && g_save_slot < kSlots) write_note(int(g_save_slot), g_save_with == 1, u32(g_save_who));
    }
}
#ifndef PM_TEST
HANDLE g_stop = nullptr, g_thread = nullptr;
DWORD WINAPI watch_thread(void*)
{
    while (WaitForSingleObject(g_stop, 15) == WAIT_TIMEOUT) watch_saves();
    return 0;
}
#endif

void go(Step s) { S.step = s, S.t = 0, S.told = 1; }

int slot_in_name()
{
    char t[32]{};
    if (!peek(g_base + kFileName, t, 31) || memcmp(t, "SARC", 4) || t[4] < '0' || t[4] > '9') return -1;
    const int slot = atoi(t + 4);
    return slot >= 0 && slot < kSlots ? slot : -1;
}

void loaded(int slot, const char* how)
{
    S = State{}, g_resume = false;
    const Note n = read_note(slot);
    if (!n.known) {
        INFO("save %d loaded (%s): nothing noted for it yet, left as the game has it", slot, how);
        return;
    }
    S.slot = slot, S.with = n.with, S.who = n.who;
    INFO("save %d loaded (%s): you were %s, playing %s", slot, how, n.with ? "together" : "alone", name_of(n.who));
    if (n.with) go(kWait);
    else S = State{}; // the game starts you alone by itself
}

// ---- your partner ---------------------------------------------------------------

// Places around you, best first: at your side while the screen is still dark, behind you when you can see it happen.
constexpr int kPlaces = 16;
Vec place(int i, const Vec& me, float heading, bool seen)
{
    static constexpr float dark[8] = {0, -45, 45, -90, 90, -135, 135, 180}, lit[8] = {180, -150, 150, -120, 120, -90, 90, 0};
    const float turn = seen ? lit[i % 8] : dark[i % 8];
    const float a = heading + turn * kPi / 180, d = i < 8 ? 1.5f : 1.0f;
    return {me.x - std::sin(a) * d, me.y + std::cos(a) * d, me.z, 0};
}
void sync_perschar(const Handle& partner, const Vec& pos)
{
    const Handle pc = handle(nPerschar, Args().h(partner));
    if (!(pc.a | pc.b)) return;
    if (!g_pc_frozen) {
        act(nPerscharFreeze, Args().h(pc));
        g_pc_frozen = true;
    }
    if (!(g_pc_owned.a | g_pc_owned.b)) {
        act(nThreadReset, Args());
        Args a;
        const int tid = call(nThreadNext, a) ? int(a.c.returns[0]) : 0;
        // Priority 15 sets arg0.f_160 = 1 (in-place short switch) and cancels remote switch scenes while staying preemptible by missions/Meet Up.
        if (tid && yes(nPerscharClaim, Args().h(pc).i(u64(tid)).i(15))) {
            g_pc_owned = pc;
            g_pc_owner_thread = tid;
            INFO("claimed perschar ownership (thread %d, prio 15)", tid);
        }
    }
    act(nPerscharPos, Args().h(pc).v(pos));
}
void unfreeze_perschar(const Handle& partner)
{
    if (g_pc_owned.a | g_pc_owned.b) {
        act(nPerscharRelease, Args().h(g_pc_owned).i(u64(g_pc_owner_thread)).i(15).i(0).i(255));
        g_pc_owned = {};
        g_pc_owner_thread = 0;
    }
    if (!g_pc_frozen) return;
    g_pc_frozen = false;
    if (!exists(partner)) return;
    const Handle pc = handle(nPerschar, Args().h(partner));
    if (pc.a | pc.b) act(nPerscharUnfreeze, Args().h(pc));
}
void put(const Handle& partner, const Vec& to, float heading)
{
    act(nMove, Args().h(partner).v(to).i(0).i(1).i(1).f(-1));
    act(nTurn, Args().h(partner).f(heading));
    sync_perschar(partner, to);
}
// Takes your partner off those lists. The engine's own names only when they stay on for long.
int g_strikes = 0;
enum Whose { kScripts, kEveryone, kApartOnly };
bool strike(const Handle& partner, Whose whose)
{
    static constexpr const char* names[8] = {"frozen", "unhittable", "no collision", "hidden", "4", "5", "ignored 6", "ignored 7"};
    struct Name { u32 script, reason; } found[8][8];
    int n[8] = {};
    bool any = false;
    const auto lock = reinterpret_cast<void (*)(void*)>(g_base + kLock), unlock = reinterpret_cast<void (*)(void*)>(g_base + kUnlock);
    lock(g_base + kNativeLock);
    Handle h = partner;
    void* object = reinterpret_cast<void* (*)(Handle*)>(g_base + kEntity)(&h);
    u8* record = object ? reinterpret_cast<u8* (*)(void*)>(g_base + kLists)(object) : nullptr;
    u8* lists = record ? record + 0x10 : nullptr;
    for (int which = 0; lists && which < 8; ++which) {
        struct { u32 blocks, count; const u8* at; } list;
        if (!peek(lists + 8 + which * 16, &list, 16) || !list.count || !list.at || list.blocks > 64) continue;
        for (u32 b = 0; b < list.blocks; ++b) {
            struct { u8 used[16]; Name name[16]; } block;
            if (!peek(list.at + b * sizeof block, &block, sizeof block)) break;
            for (int i = 0; i < 16; ++i) {
                if ((block.used[i] & 0x80) || n[which] >= 8) continue;
                const u32 why = block.name[i].reason;
                if ((why == kEngineReasons[0] || why == kEngineReasons[1]) && whose != kEveryone) continue;
                if (whose == kApartOnly && why != kApartReasons[0] && why != kApartReasons[1] && why != kApartReasons[2]) continue;
                found[which][n[which]++] = block.name[i];
            }
        }
    }
    for (int which = 0; which < 8; ++which)
        for (int i = 0; i < n[which]; ++i) {
            u64 name;
            memcpy(&name, &found[which][i], 8);
            reinterpret_cast<void (*)(u8*, int, u64)>(g_base + kStrike)(lists, which, name);
            any = true;
        }
    unlock(g_base + kNativeLock);
    if (any && g_strikes++ < 20)
        for (int which = 0; which < 8; ++which)
            for (int i = 0; i < n[which]; ++i) INFO("your partner was %s (script %08X, reason %08X), not any more", names[which], found[which][i].script, found[which][i].reason);
    if (!record && g_strikes++ < 3) INFO("no lists for your partner");
    return any;
}
// ---- the Meet Up that is still offered ---------------------------------------------

u32 g_meet[4]{};   // the kinds of row it is, once seen
bool g_blocked = false;
bool has(const char* words, const char* part) { return strstr(words, part) != nullptr; }
void words_of(const u8* prompt, char (&out)[96])
{
    u8 raw[16];
    out[0] = 0;
    if (!peek(prompt + 0xB50, raw, sizeof raw)) return;
    const u8* p = prompt + 0xB50;
    if (!(raw[15] & 0x80)) memcpy(&p, raw, sizeof p);
    for (size_t i = 0; p && i < sizeof out - 1; ++i) {
        if (!peek(p + i, out + i, 1)) { out[i] = 0; return; }
        if (!out[i]) return;
        out[i + 1] = 0;
    }
}
bool trigger_meet_up()
{
    u8* library = at<u8*>(g_base + kLibrary);
    struct { u32 room, count; u8* const* rows; } list;
    if (!library || !peek(library + 0xBF0, &list, sizeof list)) return false;
    u8* rows[128];
    const u32 count = list.rows && list.count <= 128 ? list.count : 0;
    if (!count || !peek(list.rows, rows, count * 8)) return false;
    u8* best = nullptr;
    u32 best_kind = 0;
    char best_words[96]{};
    for (u32 i = 0; i < count; ++i) {
        if (!rows[i] || at<u32>(rows[i] + 0x864) == 0) continue;
        const u8* prompt = at<u8*>(rows[i] + 0x1F0);
        char words[96];
        if (!prompt) continue;
        words_of(prompt, words);
        const u32 kind = at<u32>(rows[i] + 0x24);
        const bool is_focus = has(words, "BLIP_STYLE_PARTNER_TOGETHER");
        const bool is_menu = kind == kMenuRow && !has(words, "Split") && (has(words, "Meet") || has(words, "Head Out"));
        if (!is_focus && !is_menu) continue;
        if (!best || (best_kind == kMenuRow && kind != kMenuRow)) {
            best = rows[i];
            best_kind = kind;
            memcpy(best_words, words, sizeof best_words);
        }
    }
    if (!best) return false;
    // Called on the main tick thread WITHOUT kNativeLock (the script delegate calls natives internally).
    reinterpret_cast<void (*)(u8*)>(g_base + kTriggerRow)(best);
    INFO("triggered Meet Up row %08X (\"%s\") so the game registers your partner", best_kind, best_words);
    return true;
}
void no_meet_up()
{
    u8* library = at<u8*>(g_base + kLibrary);
    struct { u32 room, count; u8* const* rows; } list;
    if (!library || !peek(library + 0xBF0, &list, sizeof list)) return;
    u8* rows[128];
    const u32 count = list.rows && list.count <= 128 ? list.count : 0;
    if (count && !peek(list.rows, rows, count * 8)) return;
    for (u32 i = 0; i < count; ++i) {
        const u8* prompt = rows[i] ? at<u8*>(rows[i] + 0x1F0) : nullptr;
        char words[96];
        if (!prompt) continue;
        words_of(prompt, words);
        if (!has(words, "BLIP_STYLE_PARTNER_TOGETHER")) continue; // its picture, the same in every language
        const u32 kind = at<u32>(rows[i] + 0x24);
        if (!kind || kind == kMenuRow) continue;
        for (u32& known : g_meet) {
            if (known == kind) break;
            if (known) continue;
            known = kind;
            INFO("\"%s\" is still offered as row %08X: not while you are together", words, kind);
            char k[16], t[16];
            snprintf(k, sizeof k, "meet%d", int(&known - g_meet)), snprintf(t, sizeof t, "%08X", kind);
            WritePrivateProfileStringA("learned", k, t, g_ini);
            break;
        }
    }
    if (!g_meet[0] || at<u32>(library + kBlocked, 99) >= 12) return; // room for the game's own
    const auto lock = reinterpret_cast<void (*)(void*)>(g_base + kLock), unlock = reinterpret_cast<void (*)(void*)>(g_base + kUnlock);
    lock(g_base + kNativeLock);
    for (u32 kind : g_meet)
        if (kind) reinterpret_cast<void (*)(u8*, u32)>(g_base + kBlockRow)(library, kind);
    unlock(g_base + kNativeLock);
    g_blocked = true;
}
void meet_up_again()
{
    if (!g_blocked) return;
    g_blocked = false;
    u8* library = at<u8*>(g_base + kLibrary);
    if (!library) return;
    const auto lock = reinterpret_cast<void (*)(void*)>(g_base + kLock), unlock = reinterpret_cast<void (*)(void*)>(g_base + kUnlock);
    lock(g_base + kNativeLock);
    u32 n = at<u32>(library + kBlocked);
    if (n <= 16) {
        u32* kinds = reinterpret_cast<u32*>(library + kBlocked + 4);
        for (u32 i = 0; i < n;) {
            bool ours = false;
            for (u32 kind : g_meet) ours |= kind && kinds[i] == kind;
            if (ours) kinds[i] = kinds[--n]; else ++i;
        }
        memcpy(library + kBlocked, &n, 4);
    }
    unlock(g_base + kNativeLock);
}

// Your partner is kept frozen and hidden far away while you are apart.
void wake(const Handle& partner)
{
    const bool visible = yes(nVisible, Args().h(partner)), frozen = yes(nFrozen, Args().h(partner));
    INFO("your partner is %s, %s", visible ? "visible" : "hidden", frozen ? "frozen" : "free");
    act(nStop, Args().h(partner).i(0).i(0));
    strike(partner, kScripts);
    if (frozen) act(nFreeze, Args().h(partner).i(0));
    if (!visible) act(nShow, Args().h(partner).i(1));
    if (frozen || !visible) act(nSolid, Args().h(partner).i(1).i(1).i(0));
}
void join(const Handle& me, const Handle& partner)
{
    act(nJoin, Args().h(partner).h(handle(nMyGroup, Args().h(me))));
    act(nEvents, Args().h(me).h(partner).i(1).i(0));
    for (u32 m : kMoods) act(nMood, Args().h(partner).i(m));
    act(nDecide, Args().h(partner).i(kFollower));
    act(nSetActive, Args().i(1));
    if (S.joins && !yes(nGroup, Args().h(me).h(partner))) act(nBuddy, Args().h(me).h(partner)); // the first way was not enough
    ++S.joins, S.joined = 0;
}

void tick(void*, double dt)
{
    if (!(dt > 0)) return;
    if (dt > 0.25) dt = 0.25;
    // Loads. The one before this plugin was there left its name.
    if (g_loads != g_loads_done) {
        g_loads_done = g_loads, g_first = false;
        loaded(int(g_load_slot), "seen");
    } else if (g_first) {
        g_first = false;
        const int slot = slot_in_name();
        const Handle you = handle(nPlayer, Args().i(0));
        // The mod can come in while you play already: switched on, or a new version of it. That is no load, so nobody is moved then.
        if (exists(you) && yes(nFadedIn)) g_resume = true, INFO("you play already, your partner stays where they are");
        else if (slot >= 0) loaded(slot, "at the start");
        else INFO("no save was loaded so far");
    }

    // How it is now
    const Handle me = handle(nPlayer, Args().i(0)), partner = handle(nPartner);
    Vec mine{}, theirs{};
    const bool here = exists(me) && where(me, mine);
    const bool there = here && !(partner == me) && exists(partner) && !yes(nDead, Args().h(partner)) && where(partner, theirs);
    const bool active = yes(nActive), group = there && yes(nGroup, Args().h(me).h(partner));
    const bool follows = there && handle(nFollows, Args().h(partner)) == me;
    const bool my_car = here && in_car(me), their_car = there && in_car(partner);
    const float dist = there ? apart(mine, theirs) : -1;
    const bool same_car = my_car && their_car && dist >= 0 && dist < 4;
    const bool here_now = there && ((dist < 60 && (active || group || follows)) || same_car);
    // After Meet Up the game puts your partner in a car nearby and lets them drive to you: that counts as together too.
    static float dist_before = -1;
    static Vec mine_before{};
    if (there && dist_before > 1500 && dist_before - dist > 1000 && dist < 1000 && apart(mine, mine_before) < 50) g_coming = 180, INFO("your partner is on the way");
    dist_before = dist, mine_before = mine;
    g_coming = here_now || !there || dist > 1200 ? 0 : g_coming - dt;
    const bool with = here_now, counts = with || g_coming > 0;
    Args who_args;
    who_args.i(0);
    const u32 who = call(nWho, who_args) ? u32(who_args.c.returns[0]) : 0;
    const bool mission = yes(nMission) || nMission.bad, /* not to be known: as if */ cutscene = yes(nCutscene), swap = yes(nSwap);

    static int last = -1, lines = 0;
    const int now = there | active << 1 | yes(nPending) << 2 | group << 3 | follows << 4 | with << 5 | mission << 6 | their_car << 7 | (dist >= 0 && dist < 60) << 8;
    if (now != last && lines < 250) {
        last = now, ++lines;
        INFO("partner: %s, active %d, pending %d, group %d, follows %d, car %d, %.0f m%s -> %s", there ? "there" : "none", active, now >> 2 & 1, group, follows, their_car, dist, mission ? ", mission" : "", with ? "together" : "alone");
    }

    // What a save would get. A moment apart (a car change, a door) is not a split.
    g_split_since = counts ? 0 : g_split_since + dt;
    if (here && !swap) {
        if (S.step != kIdle && !S.done) g_now_with = S.with; // on its way back to how it was: a save now must not forget that
        else if (counts) g_now_with = 1;
        else if (g_split_since > 2 || g_now_with < 0) g_now_with = 0;
        g_now_who = long(who);
    }

    if (g_resume && there && who) {
        g_resume = false;
        if (with && active && !mission && g_on) S = State{}, S.with = S.done = S.met = true, S.who = who, S.told = 1e9, S.step = kHold; // they stay visible
    }

    if (S.step != kHold || !active) { meet_up_again(); if (S.step == kIdle) unfreeze_perschar(partner); }

    // Back together
    if (S.step == kIdle) return;
    S.all += dt;
    if (!g_on) { INFO("switched off"); unfreeze_perschar(partner); S = State{}; return; }
    if (S.all > 120 && !S.done) { WARN("not together after two minutes, left as it is (put %d, joined %d)", S.puts, S.joins); unfreeze_perschar(partner); S = State{}; return; }
    if (!here || !there || swap) return;
    if (mission) { INFO("a mission decides who is with you"); unfreeze_perschar(partner); S = State{}; return; }
    if (S.done && who && who != S.who) { unfreeze_perschar(partner); S = State{}; return; } // you changed character
    if (S.who && who && who != S.who) {
        INFO("you play %s now, that save had %s: left as it is", name_of(who), name_of(S.who));
        unfreeze_perschar(partner);
        S = State{};
        return;
    }
    S.t += dt, S.joined += dt;
    S.seen = !cutscene && yes(nFadedIn);
    const float heading = number(nHeading, Args().h(me));

    switch (S.step) {
    case kWait: { // for the ground around you
        if (dist < 6 && S.puts) { go(kHold); return; }
        if (!yes(nGround, Args().h(me)) && S.t < 6) return;
        if (S.puts >= 8) { WARN("the game keeps taking your partner away, left as it is"); S = State{}; return; }
        Handle car;
        if (my_car) {
            car = handle(nMyCar, Args().h(me).i(0));
            if (!exists(car) || !yes(nSeat, Args().h(car).i(0))) return; // once there is a free seat, or you get out
        }
        ++S.puts;
        INFO("putting your partner next to you, from %.0f m away (%.1f s after the load, screen %s)", dist, S.all, S.seen ? "on" : "not on yet");
        wake(partner);
        if (my_car) {
            act(nSit, Args().h(partner).h(car).i(0));
            sync_perschar(partner, mine);
            join(me, partner);
            go(kHold);
            return;
        }
        S.tries = 0, S.good = -1, S.base = mine;
        S.to = place(0, mine, heading, S.seen);
        put(partner, S.to, heading);
        go(kTry);
        return;
    }
    case kTry: { // a few frames later: still there, on your floor, and no wall between you?
        if (S.t < 0.1) return;
        if (apart(mine, S.base) > 3) { --S.puts; go(kWait); return; } // you were moved meanwhile
        Vec flat = theirs;
        flat.z = S.to.z;
        const bool stays = apart(flat, S.to) < 0.8f && std::fabs(theirs.z - mine.z) < 1.0f;
        const bool sight = stays && yes(nSight, Args().h(me).h(partner).i(1).i(0));
        if (stays && S.good < 0) S.good = S.tries;
        bool done = sight;
        if (!done && ++S.tries < kPlaces) {
            S.to = place(S.tries, mine, heading, S.seen);
            put(partner, S.to, heading);
            S.t = 0;
            return;
        }
        if (!done) put(partner, place(S.good < 0 ? 4 : S.good, mine, heading, S.seen), heading);
        INFO("next to you: place %d%s, %.1f m", done ? S.tries : S.good, done ? "" : " (none with a clear view)", dist);
        join(me, partner);
        go(kHold);
        return;
    }
    case kHold: {
        // As long as you are together nobody keeps your partner hidden, also when the game's script does it again.
        if (!S.done) strike(partner, S.t > 4 ? kEveryone : kScripts);
        else if (active && !cutscene) strike(partner, kApartOnly);
        if (active && with) {
            if (!S.met && S.seen && !cutscene && dist < 5.5f && S.t >= S.met_try) {
                S.met_try = S.t + 0.5;
                meet_up_again();
                if (yes(nSight, Args().h(me).h(partner).i(1).i(0)) && trigger_meet_up()) {
                    S.met = true;
                    unfreeze_perschar(partner);
                }
            }
            if (S.met) {
                no_meet_up();
            } else {
                S.pc_sync += dt;
                if (S.pc_sync >= 1.0) { S.pc_sync = 0; sync_perschar(partner, theirs); }
            }
        }
        if (S.t > S.told) {
            S.told = S.done ? 1e9 : S.t + 5;
            INFO("your partner now: visible %d, frozen %d, %.1f m", yes(nVisible, Args().h(partner)), yes(nFrozen, Args().h(partner)), dist);
        }
        if (S.done || (S.met && !active && dist < 60)) {
            if (!active) { INFO("not together any more"); unfreeze_perschar(partner); S = State{}; }
            return;
        }
        // On your head: the game can still move you while it comes in (seen in game: 1.8 m apart for 15 seconds). Off again, to a free place.
        const float level = std::sqrt((theirs.x - mine.x) * (theirs.x - mine.x) + (theirs.y - mine.y) * (theirs.y - mine.y));
        S.above = !my_car && !their_car && level < 0.6f && std::fabs(theirs.z - mine.z) > 0.7f ? S.above + dt : 0;
        if (S.above > 0.3 && S.puts < 8) {
            INFO("your partner is on top of you (%.1f m up), put next to you", theirs.z - mine.z);
            ++S.puts, S.above = 0, S.tries = 0, S.good = -1, S.base = mine;
            S.to = place(0, mine, heading, S.seen);
            put(partner, S.to, heading);
            go(kTry);
            return;
        }
        // The game sets things up for a while after a load, so this stays on it until it has been right for some time.
        const bool good = active && group && follows && dist < 40;
        S.stable = good && S.seen ? S.stable + dt : good ? S.stable : 0;
        if (S.stable > 15) { INFO("together (put %d, joined %d)", S.puts, S.joins); S.done = true; S.told = 0; return; }
        if (dist > 150 || (dist > 12 && !(group && follows))) {
            INFO("your partner is %.0f m away again", dist);
            go(kWait);
            return;
        }
        if (!(active && group && follows) && S.joined > 1) {
            if (S.joins >= 25) { WARN("your partner does not stay in your group"); S = State{}; return; }
            INFO("joining again: active %d, group %d, follows %d", active, group, follows);
            join(me, partner);
        }
        return;
    }
    default: return;
    }
}

bool hook(const Check& at, void* to, void** original, vise_handle_t* out)
{
    vise_hook_desc_v1 d{};
    d.size = sizeof d;
    d.target_rva = at.rva;
    d.detour = to;
    d.original = original;
    d.expected = at.bytes, d.expected_len = sizeof at.bytes;
    const vise_status_t s = g_host->register_hook(g_host->ctx, &d, out);
    if (s != VISE_OK) WARN("could not hook %08X (%d)", at.rva, int(s)), *out = {};
    return s == VISE_OK;
}

// In a few words, for the debug view.
std::string words()
{
    if (!g_started) return "off";
    static constexpr const char* steps[] = {"nothing to do", "waiting for the ground around you", "looking for a free place next to you", "keeping them with you"};
    char t[200];
    snprintf(t, sizeof t, "%s%s. A save now: %s. This one: %s", steps[S.step], S.done ? " (done)" : "", g_now_with == 1 ? "together" : g_now_with == 0 ? "alone" : "not known yet",
        S.slot < 0 ? "no note used" : S.with ? "together" : "alone");
    return t;
}

void stop()
{
    if (!g_started) return;
    g_started = false;
#ifndef PM_TEST
    if (g_thread) SetEvent(g_stop), WaitForSingleObject(g_thread, INFINITE), CloseHandle(g_thread), g_thread = nullptr; // it only ever waits 15 ms
    if (g_stop) CloseHandle(g_stop), g_stop = nullptr;
#endif
    if (vise_handle_valid(g_save_hook)) g_host->unregister_hook(g_host->ctx, g_save_hook);
    if (vise_handle_valid(g_load_hook)) g_host->unregister_hook(g_host->ctx, g_load_hook);
    g_save_hook = {}, g_load_hook = {};
}

// Is the game's own code there? For the lock a launcher's is fine as well: CNF 2.0 puts a jump to its own over the first 5 bytes. It is
// only called here, never changed.
bool as_it_was(const Check& c, const u8* now)
{
    return memcmp(now, c.bytes, sizeof c.bytes) == 0 || (c.rva == kLock && now[0] == 0xE9 && memcmp(now + 5, c.bytes + 5, sizeof c.bytes - 5) == 0);
}

// Why not, or nothing when it runs.
std::string start(const vise_host_api_v1* host, const std::string& folder)
{
    if (g_started) return "";
    if (host->size < offsetof(vise_host_api_v1, unregister_hook) + sizeof(void*)) return "this VISE is too old for it";
#ifndef PM_TEST
    if (GetModuleHandleA("partner-memory.asi")) return "Partner Memory is there as a plugin of its own, that one does it";
#endif
    g_host = host;
    vise_target_image_info_v1 image{};
    image.size = sizeof image;
    if (host->target_image(host->ctx, &image) != VISE_OK) return "the game is not there yet";
    g_base = reinterpret_cast<u8*>(image.base_address);
    for (const auto& c : kChecks) {
        u8 now[sizeof c.bytes];
        if (!peek(g_base + c.rva, now, sizeof now) || !as_it_was(c, now)) return "another version of the game, or another plugin already changes it";
    }
    if (folder.size() + 32 > sizeof g_ini) return "the folder's name is too long";
    snprintf(g_ini, sizeof g_ini, "%sbetter_crims_saves.ini", folder.c_str());
#ifndef PM_TEST
    CopyFileA((folder + "partner-memory.ini").c_str(), g_ini, TRUE); // the notes of the plugin of its own, once
#endif
    for (int i = 0; i < 4; ++i) {
        char k[16], t[16]{};
        snprintf(k, sizeof k, "meet%d", i);
        GetPrivateProfileStringA("learned", k, "", t, sizeof t, g_ini);
        g_meet[i] = u32(strtoul(t, nullptr, 16));
    }
    S = State{}, g_first = true, g_resume = g_saving = g_pc_frozen = false, g_coming = g_split_since = 0;
    g_pc_owned = {}, g_pc_owner_thread = 0;
    g_now_with = -1;
    g_blocked = g_meet[0] != 0; // the mod can have been taken out while it was hidden
    g_saves_done = g_saves;
    g_loads_done = g_loads;
    const bool save = hook(kChecks[0], reinterpret_cast<void*>(&on_save_start), reinterpret_cast<void**>(&g_save_start), &g_save_hook);
    const bool load = save && hook(kChecks[1], reinterpret_cast<void*>(&on_load_start), reinterpret_cast<void**>(&g_load_start), &g_load_hook);
    g_started = true;
    if (!load) {
        stop();
        return "VISE did not take the hooks";
    }
#ifndef PM_TEST
    g_stop = CreateEventA(nullptr, TRUE, FALSE, nullptr);
    g_thread = g_stop ? CreateThread(nullptr, 0, &watch_thread, nullptr, 0, nullptr) : nullptr;
    if (!g_thread) {
        stop();
        return "no thread for it";
    }
#endif
    return "";
}

// Once a frame, with the switch as it is now.
std::string g_why = "";
bool g_tried = false;
void keep_up(const vise_host_api_v1* host, const std::string& folder, bool want, bool ready, double dt)
{
    if (want && !g_started && !g_tried) {
        g_tried = true, g_why = start(host, folder);
        if (g_why.empty()) INFO("ready");
        else WARN("does nothing: %s", g_why.c_str());
    } else if (!want) {
        if (g_started) S = State{}, meet_up_again(), stop(), INFO("switched off");
        g_tried = false;
    }
    if (g_started && ready) tick(nullptr, dt); // before that a load is only counted
}
} // namespace partner_memory
#undef NATIVE
#undef INFO
#undef WARN
