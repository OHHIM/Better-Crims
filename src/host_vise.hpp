// Connects the mod to VISE: game calls, settings, controller, menu, drawing, and two small changes to scripts of the game.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>

#include <atomic>
#include <mutex>
#include <thread>
#include <unordered_map>

#include <vise.h>
#include <vise/game_backdrop.hpp>
#include <vise/game_ui.hpp>
#include "picture_clock.hpp"
#include "game_write.hpp"
#include "../vise/input_pad.hpp"

static const vise_host_api_v1* g_api;
static vise_handle_t g_tick;
static std::string g_folder; // where this plugin is, with a \ at the end
static bool g_idle = false; // the old script is still there
static std::atomic<bool> g_quiet{false}; // the switch "Debugging" is off: only warnings and errors

static vise_str_view_t view_of(const std::string& s) { return {s.data(), s.size()}; }

// The mod's own log: plugins\crims.log, new at every start. The one from the start before is kept as crims.old.log, so a
// crash can still be read after the game was started again. Every line is written at once, for the same reason.
namespace journal {
static std::mutex g_lock; // lines come from the game's thread, the drawing one and the worker
static FILE* g_file;

static void line(const std::string& text, vise_log_level_t level = VISE_LOG_INFO)
{
    const std::lock_guard<std::mutex> lock(g_lock);
    if (!g_file)
        return;
    SYSTEMTIME t;
    GetLocalTime(&t);
    const size_t from = text.rfind("[BC] ", 0) == 0 ? 5 : 0; // that tag is for vise.log, here every line is ours
    std::fprintf(g_file, "%02d:%02d:%02d.%03d %-5s %s\n", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds,
        level == VISE_LOG_ERROR ? "ERROR" : level == VISE_LOG_WARN ? "WARN" : "INFO", text.c_str() + from);
    std::fflush(g_file);
}

static void open()
{
    const std::string file = g_folder + "crims.log";
    MoveFileExA(file.c_str(), (g_folder + "crims.old.log").c_str(), MOVEFILE_REPLACE_EXISTING);
    const std::lock_guard<std::mutex> lock(g_lock);
    g_file = std::fopen(file.c_str(), "w");
}

static void close()
{
    const std::lock_guard<std::mutex> lock(g_lock);
    if (g_file)
        std::fclose(g_file);
    g_file = nullptr;
}
} // namespace journal

// Into both logs.
static void write_line(const std::string& line, vise_log_level_t level)
{
    journal::line(line, level);
    if (g_api)
        g_api->log(g_api->ctx, level, view_of(line));
}
static void log_line(const std::string& line, vise_log_level_t level = VISE_LOG_INFO)
{
    if (level != VISE_LOG_INFO || !g_quiet)
        write_line(line, level);
}

#include "sony_pad.hpp"

// two small changes to scripts of the game, in memory ---------------------------------------------
//
// tiles: When a weapon wheel opens, the "gamemodes" script (function at 0x9f745) puts long guns that are new on you in its
// tiles: it tries the left tile, then the bottom one, for each gun in the order of the character's own gun list. For some
// pairs that is the wrong way round. This swaps the two tries (4 bytes) while the mod asks for it.
//
// hats: The "story" script (function at 0x2e5381) makes your partner's hat and glasses follow yours. A full mask pushes your
// own off, so it took your partner's off too, and the mod had to put them back seconds later. With the masks switch on, it
// leaves them alone while you wear something over your face: "if they have one, take it off" becomes "if they have one and
// you are not masked, take it off". To make room, the last argument of the call, which was "their hat is not a known one", is
// always yes. It only chooses how the hat is taken off.
//
// Everything is put back when it is not wanted any more and when VISE stops the mod. A place is recognised by the FNV-1a hash
// of the bytes around it; if they are different (another game version, another mod), nothing is written.
// Method learned from Extended Trunk Outfits (MIT, Vausito).
#include "partner_memory.hpp"

namespace patch {
constexpr u32 CODE = 0x180; // in memory a script is its file as it is: code offset X is at base + 0x180 + X
constexpr u32 MOST = 0x240; // bytes looked at in one go

struct Edit { u32 at, size; const u8 *normal, *changed; };
struct Place { u8* base = nullptr; ULONGLONG since = 0; bool told = false; };
struct Patch {
    const char* name;
    u32 spot, spot_len;       // code offset of the bytes around the change
    u64 normal, changed;      // their hash before and after
    u32 check, check_len;     // another part of the same script, to be sure
    u64 check_hash;
    const Edit* edits;        // two
    std::atomic<bool> want{false};
    bool failed = false;
    Place places[8];
};

static const u8 TRY_LEFT[] = {0x57, 0x14}, TRY_BOTTOM[] = {0x94, 0x98};
static const Edit TILE_EDITS[2] = {{0x9fae4, 2, TRY_LEFT, TRY_BOTTOM}, {0x9faef, 2, TRY_BOTTOM, TRY_LEFT}};

// From: (if they have one) ped of this character, their clothes, is it unknown, take off
// To:   (if they have one) skip if you are masked, ped of this character, their clothes, yes, take off
static const u8 HAT_OFF[] = {
    0x89, 0x82, 0x75, 0x1f, 0xcd, 0x85, 0xd3, 0x36, 0x22, 0xa4, 0x1a, 0x1f, 0xcd, 0xc5, 0xf4, 0x8b, 0x22, 0x0b, 0x1a, 0x03,
    0x8b, 0x3d, 0xdc, 0x32, 0xc5, 0xdd, 0x0b, 0xe5, 0xd3, 0xb1};
static const u8 HAT_OFF_UNMASKED[] = {
    0x19, 0xb7, 0xd7, 0x32, 0x25, 0x89, 0x82, 0x75, 0x1f, 0xcd, 0x85, 0xd3, 0x36, 0x22, 0xa4, 0x1a, 0x1f, 0xcd, 0xc5, 0xf4,
    0x8b, 0x22, 0x0b, 0x1a, 0x03, 0x8b, 0x3d, 0x1a, 0x90, 0xb1};
static const u8 GLASSES_OFF[] = {
    0x89, 0x82, 0x75, 0x1f, 0xcd, 0x85, 0xd3, 0x36, 0x22, 0xa4, 0x1a, 0x1f, 0xcd, 0xc5, 0xf4, 0x8b, 0x22, 0x0b, 0x1a, 0x03,
    0x8b, 0x3d, 0xdc, 0x32, 0x51, 0xdd, 0x0b, 0xe5, 0xd3, 0xb1};
static const u8 GLASSES_OFF_UNMASKED[] = {
    0x19, 0xb7, 0xd7, 0x32, 0x25, 0x89, 0x82, 0x75, 0x1f, 0xcd, 0x85, 0xd3, 0x36, 0x22, 0xa4, 0x1a, 0x1f, 0xcd, 0xc5, 0xf4,
    0x8b, 0x22, 0x0b, 0x1a, 0x03, 0x8b, 0x3d, 0x1a, 0x90, 0xb1};
static const Edit HAT_EDITS[2] = {{0x2e627a, sizeof HAT_OFF, HAT_OFF, HAT_OFF_UNMASKED}, {0x2e6406, sizeof GLASSES_OFF, GLASSES_OFF, GLASSES_OFF_UNMASKED}};

static Patch g_tiles{"tiles", 0x9fac0, 128, 0xf3563ce11a53893bull, 0x2842fcb875139a85ull, 0x9f4b9, 256, 0x32adca70a6be1ef1ull, TILE_EDITS};
static Patch g_hats{"hats", 0x2e6200, 0x240, 0xc17e866fa1a9b8afull, 0xd504b3003cc49dffull, 0x2e5478, 256, 0xa49067e8a3ea9460ull, HAT_EDITS};
static Patch* const g_all[] = {&g_tiles, &g_hats};
static std::atomic<bool> g_stop{false};
static std::thread g_worker;

static u64 fnv(const u8* p, u32 n)
{
    u64 x = 0xcbf29ce484222325ull;
    for (u32 i = 0; i < n; i++)
        x = (x ^ p[i]) * 0x100000001b3ull;
    return x;
}

// Never raise an exception, whatever the address.
static bool get(const u8* at, void* to, size_t n) { SIZE_T done = 0; return ReadProcessMemory(GetCurrentProcess(), at, to, n, &done) && done == n; }
static bool put(u8* at, const void* from, size_t n) { SIZE_T done = 0; return WriteProcessMemory(GetCurrentProcess(), at, from, n, &done) && done == n; }

// 0 = not this script, 1 = as the game has it, 2 = changed
static int state(const Patch& p, const u8* base)
{
    u8 b[MOST];
    if (!get(base + CODE + p.spot, b, p.spot_len))
        return 0;
    const u64 h = fnv(b, p.spot_len);
    const int s = h == p.normal ? 1 : h == p.changed ? 2 : 0;
    return s && get(base + CODE + p.check, b, p.check_len) && fnv(b, p.check_len) == p.check_hash ? s : 0;
}

static bool write(const Patch& p, u8* base, bool changed)
{
    bool ok = true;
    for (int i = 0; i < 2; i++)
        ok = put(base + CODE + p.edits[i].at, changed ? p.edits[i].changed : p.edits[i].normal, p.edits[i].size) && ok;
    return ok;
}

static void add_place(Patch& patch, u8* base)
{
    for (const Place& p : patch.places)
        if (p.base == base)
            return;
    for (Place& p : patch.places) {
        if (!p.base) {
            p = {base, GetTickCount64(), false};
            return;
        }
    }
}

// Looks through the memory for the scripts. They always start at a multiple of 1 MB.
static void search()
{
    constexpr ULONG_PTR step = 0x100000;
    constexpr DWORD readable = PAGE_READWRITE | PAGE_EXECUTE_READWRITE | PAGE_READONLY | PAGE_EXECUTE_READ | PAGE_WRITECOPY | PAGE_EXECUTE_WRITECOPY;
    MEMORY_BASIC_INFORMATION m;
    ULONG_PTR a = 0;
    unsigned regions = 0;
    while (!g_stop && VirtualQuery(reinterpret_cast<void*>(a), &m, sizeof m) == sizeof m) {
        const ULONG_PTR b = reinterpret_cast<ULONG_PTR>(m.BaseAddress), e = b + m.RegionSize;
        if (e <= a)
            break;
        if (m.State == MEM_COMMIT && m.Type == MEM_PRIVATE && (m.Protect & readable) && !(m.Protect & PAGE_GUARD)) {
            for (Patch* p : g_all) {
                const ULONG_PTR spot = CODE + p->spot;
                if (e <= spot)
                    continue;
                ULONG_PTR base = b > spot ? (b - spot + step - 1) & ~(step - 1) : step;
                for (; base + spot + p->spot_len <= e; base += step)
                    if (state(*p, reinterpret_cast<u8*>(base)))
                        add_place(*p, reinterpret_cast<u8*>(base));
            }
        }
        a = e;
        if (++regions % 4096 == 0)
            Sleep(1);
    }
}

// Is the script there? Changes it, or puts it back, as wanted.
static bool look_after(Patch& patch)
{
    const ULONGLONG now = GetTickCount64();
    const bool want = patch.want;
    const std::string name = std::string("[BC] ") + patch.name;
    bool here = false;
    for (Place& p : patch.places) {
        if (!p.base)
            continue;
        const int s = state(patch, p.base);
        if (!s) {
            p.base = nullptr;
            continue;
        }
        here = true;
        if (now - p.since < 5000)
            continue; // never write while the game may still be loading it
        if (!p.told) {
            p.told = true;
            log_line(name + ": ready");
        }
        if (!patch.failed && (s == 2) != want) {
            const bool ok = write(patch, p.base, want);
            const int after = state(patch, p.base);
            if (!ok || !after || (after == 2) != want) {
                patch.failed = true;
                log_line(name + ": could not change the script, nothing more is written this session", VISE_LOG_WARN);
            }
        }
    }
    return here;
}

static void work()
{
    ULONGLONG next_search = 0;
    while (!g_stop) {
        bool all = true;
        for (Patch* p : g_all)
            all = look_after(*p) && all;
        if (GetTickCount64() >= next_search) {
            search();
            next_search = GetTickCount64() + (all ? 60000 : 5000);
        }
        Sleep(50);
    }
    for (Patch* patch : g_all) // as the game had it
        for (Place& p : patch->places)
            if (p.base && state(*patch, p.base) == 2)
                write(*patch, p.base, false);
}
} // namespace patch

// the rest of what the mod needs ------------------------------------------------------------------

namespace host {
std::string together() { return partner_memory::words() + (partner_memory::g_why.empty() ? "" : " (" + partner_memory::g_why + ")"); }
bool available()
{
    int32_t yes = 0;
    const bool is = g_api->query_capability(g_api->ctx, view_of("natives"), &yes) == VISE_OK && yes;
    static int told = -1;
    if (told != is) {
        told = is;
        journal::line(is ? "game functions: ready" : "game functions: not there, the mod waits for them");
    }
    return is;
}

static bool invoke(u64 hash, const Arg* args, size_t n, Ret& out, std::string& why)
{
    vise_native_ctx_v1 c{};
    c.size = sizeof c;
    for (size_t i = 0; i < n; i++) {
        const Arg& a = args[i];
        if (c.arg_count + 2 > VISE_NATIVE_MAX_ARGS) {
            why = "too many arguments";
            return false;
        }
        if (a.kind == Arg::Real) {
            const float f = static_cast<float>(a.f);
            std::memcpy(&c.args[c.arg_count++], &f, 4);
        } else {
            c.args[c.arg_count++] = a.a;
            if (a.kind == Arg::Entity)
                c.args[c.arg_count++] = a.b;
        }
    }
    const vise_status_t status = g_api->invoke_native(g_api->ctx, hash, &c);
    if (status != VISE_OK) {
        why = "status " + std::to_string(status);
        return false;
    }
    for (u32 i = 0; i < std::min(c.return_count, 4u); i++)
        out.r[i] = c.returns[i];
    out.ok = true;
    return true;
}

bool call(const char* name, const char* sig, const Arg* args, size_t n, Ret& out, std::string& why)
{
    static std::unordered_map<std::string, u64> known;
    u64& hash = known[name];
    if (hash == 0 && (g_api->resolve_native_name(g_api->ctx, {name, std::strlen(name)}, &hash) != VISE_OK || hash == 0)) {
        hash = 0;
        why = "no such function";
        return false;
    }
    Arg list[16]{false, false, false, false, false, false, false, false, false, false, false, false, false, false, false, false};
    std::copy(args, args + n, list);
    // an i32 takes the low half of its cell only
    size_t i = 0;
    for (const char* t = sig; i < n && *t && *t != '-'; i++) {
        if (!std::strncmp(t, "i32", 3))
            list[i].a &= 0xFFFFFFFF;
        while (*t && *t != ',' && *t != '-')
            t++;
        if (*t == ',')
            t++;
    }
    return invoke(hash, list, n, out, why);
}

bool read(u64 at, void* to, size_t size, bool) { return at >= 0x10000 && patch::get(reinterpret_cast<const u8*>(at), to, size); }
bool starts(u64 at, const char* bytes)
{
    u8 is[32] = {};
    const size_t n = std::strlen(bytes) / 2;
    if (at < 0x10000 || n > sizeof is || !patch::get(reinterpret_cast<const u8*>(at), is, n))
        return false;
    const auto digit = [](char c) { return c <= '9' ? c - '0' : c - 'a' + 10; };
    for (size_t i = 0; i < n; i++)
        if (is[i] != digit(bytes[i * 2]) * 16 + digit(bytes[i * 2 + 1]))
            return false;
    return true;
}
u64 run(u64 at, u64 a, u64 b, u64 c, u64 d) { return reinterpret_cast<u64 (*)(u64, u64, u64, u64)>(at)(a, b, c, d); }
u64 run_colour(u64 at, u64 a, u32 slot, const float* rgba, float much, float strength) { return reinterpret_cast<u64 (*)(u64, u32, const float*, float, float)>(at)(a, slot, rgba, much, strength); }
u64 run5(u64 at, u64 a, u64 b, u64 c, u64 d, u64 e) { return reinterpret_cast<u64 (*)(u64, u64, u64, u64, u64)>(at)(a, b, c, d, e); }
bool write(u64 at, const void* from, size_t size) { return game_write(at, from, size); } // false when it can't be written
void log(const std::string& line) { write_line(line, VISE_LOG_INFO); } // say() has left out what is only for testing

double seconds()
{
    LARGE_INTEGER now, each;
    QueryPerformanceCounter(&now);
    QueryPerformanceFrequency(&each);
    return static_cast<double>(now.QuadPart) / static_cast<double>(each.QuadPart);
}

void subtitle(const std::string& text)
{
    Ret out;
    std::string why;
    const std::string words = text.substr(0, 512);
    const Arg args[] = {static_cast<u64>(reinterpret_cast<uintptr_t>(words.c_str())), 4000};
    if (!invoke(0x5649534553554231ull, args, 2, out, why) || !out.yes()) // VISE's own subtitle call
        log_line("[BC] text: VISE did not show \"" + words.substr(0, 80) + "\"" + (why.empty() ? "" : ": " + why), VISE_LOG_WARN);
}

bool mission()
{
    Ret out;
    std::string why;
    return invoke(0x5649534553544F02ull, nullptr, 0, out, why) && out.yes(); // VISE's own story call
}

// Settings: plugins\better_crims.json, one line for each. "true" and "false" are switches, the rest is text.
static std::map<std::string, std::string> g_settings; // the value as it is in the file
static std::string settings_file() { return g_folder + "better_crims.json"; }

bool save_file(const char* name, const std::string& text)
{
    FILE* f = std::fopen((g_folder + name).c_str(), "wb");
    if (!f)
        return false;
    const bool all = std::fwrite(text.data(), 1, text.size(), f) == text.size();
    return std::fclose(f) == 0 && all;
}
bool load_file(const char* name, std::string& text)
{
    FILE* f = std::fopen((g_folder + name).c_str(), "rb");
    if (!f)
        return false;
    char part[4096];
    for (size_t got; (got = std::fread(part, 1, sizeof part, f)) > 0;)
        text.append(part, got);
    std::fclose(f);
    return true;
}

static bool load(const std::string& file)
{
    FILE* f = std::fopen(file.c_str(), "rb");
    if (!f)
        return false;
    std::string s(65536, '\0');
    s.resize(std::fread(s.data(), 1, s.size(), f));
    std::fclose(f);
    // flat JSON with plain words only: "key": "text" or "key": true
    for (size_t at = 0; (at = s.find('"', at)) != std::string::npos;) {
        const size_t end = s.find('"', at + 1), colon = end == std::string::npos ? end : s.find(':', end);
        if (colon == std::string::npos)
            break;
        const std::string key = s.substr(at + 1, end - at - 1);
        size_t v = s.find_first_not_of(" \t\r\n", colon + 1);
        if (v == std::string::npos)
            break;
        const size_t stop = s[v] == '"' ? s.find('"', v + 1) : s.find_first_of(",}\r\n", v);
        if (stop == std::string::npos)
            break;
        g_settings[key] = s.substr(v, stop - v + (s[v] == '"' ? 1 : 0));
        at = stop + 1;
    }
    return true;
}

static void save()
{
    const std::string file = settings_file(), fresh = file + ".tmp";
    FILE* f = std::fopen(fresh.c_str(), "wb");
    if (!f)
        return;
    std::string s = "{";
    for (const auto& [key, value] : g_settings)
        s += (s.size() > 1 ? ",\n  \"" : "\n  \"") + key + "\": " + value;
    s += "\n}\n";
    const bool ok = std::fwrite(s.data(), 1, s.size(), f) == s.size();
    if (std::fclose(f) == 0 && ok)
        MoveFileExA(fresh.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING);
}

bool get(const std::string& key, std::string& value)
{
    const auto at = g_settings.find(key);
    if (at == g_settings.end() || at->second.size() < 2 || at->second[0] != '"')
        return false;
    value = at->second.substr(1, at->second.size() - 2);
    return true;
}
bool get(const std::string& key) { const auto at = g_settings.find(key); return at != g_settings.end() && at->second == "true"; }

static void put(const std::string& key, const std::string& value)
{
    std::string& now = g_settings[key];
    if (now != value) {
        now = value;
        save();
    }
}
void set(const std::string& key, const std::string& value) { put(key, "\"" + value + "\""); }
void set(const std::string& key, bool value)
{
    if (key == "bottom_first")
        patch::g_tiles.want = value;
    if (key == "masks")
        patch::g_hats.want = value;
    if (key == "debugging")
        g_quiet = !value;
    put(key, value ? "true" : "false");
}
void remove(const std::string& key) { if (g_settings.erase(key)) save(); }
int remove_all(const std::string& start)
{
    const auto gone = std::erase_if(g_settings, [&](const auto& s) { return s.first.compare(0, start.size(), start) == 0; });
    if (gone != 0)
        save();
    return static_cast<int>(gone);
}

static const std::map<std::string, int>& key_codes()
{
    static const std::map<std::string, int> CODES = [] {
        std::map<std::string, int> m = {{"MOUSE1", VK_LBUTTON}, {"MOUSE2", VK_RBUTTON}, {"MOUSE3", VK_MBUTTON}, {"MOUSE4", VK_XBUTTON1}, {"MOUSE5", VK_XBUTTON2},
            {"BACKSPACE", VK_BACK}, {"TAB", VK_TAB}, {"ENTER", VK_RETURN}, {"SHIFT", VK_SHIFT}, {"CTRL", VK_CONTROL}, {"ALT", VK_MENU}, {"CAPSLOCK", VK_CAPITAL}, {"ESCAPE", VK_ESCAPE}, {"SPACE", VK_SPACE},
            {"PAGEUP", VK_PRIOR}, {"PAGEDOWN", VK_NEXT}, {"END", VK_END}, {"HOME", VK_HOME}, {"LEFT", VK_LEFT}, {"UP", VK_UP}, {"RIGHT", VK_RIGHT}, {"DOWN", VK_DOWN}, {"INSERT", VK_INSERT}, {"DELETE", VK_DELETE},
            {";", VK_OEM_1}, {"=", VK_OEM_PLUS}, {",", VK_OEM_COMMA}, {"-", VK_OEM_MINUS}, {".", VK_OEM_PERIOD}, {"/", VK_OEM_2}, {"`", VK_OEM_3}, {"[", VK_OEM_4}, {"BACKSLASH", VK_OEM_5}, {"]", VK_OEM_6}, {"'", VK_OEM_7}, {"<", VK_OEM_102},
            {"NUM*", VK_MULTIPLY}, {"NUM+", VK_ADD}, {"NUM-", VK_SUBTRACT}, {"NUM.", VK_DECIMAL}, {"NUM/", VK_DIVIDE}};
        for (char c = 'A'; c <= 'Z'; c++)
            m[std::string(1, c)] = c;
        for (int i = 0; i < 10; i++)
            m[std::to_string(i)] = '0' + i, m["NUM" + std::to_string(i)] = VK_NUMPAD0 + i;
        for (int i = 1; i <= 12; i++)
            m["F" + std::to_string(i)] = VK_F1 + i - 1;
        return m;
    }();
    return CODES;
}
static bool in_front() // is the game the window you type in?
{
    DWORD process = 0;
    const HWND window = GetForegroundWindow();
    return window && GetWindowThreadProcessId(window, &process) && process == GetCurrentProcessId();
}
bool key_down(const char* name)
{
    const auto code = key_codes().find(name);
    return code != key_codes().end() && (GetAsyncKeyState(code->second) & 0x8000) != 0 && in_front();
}
std::string pressed_key()
{
    if (in_front())
        for (const auto& [name, code] : key_codes())
            if (GetAsyncKeyState(code) & 0x8000)
                return name;
    return "";
}
bool any_key() { return !pressed_key().empty(); }
// The controller: VISE's, or a PlayStation one read here when VISE has none or only an idle non-PlayStation pad.
static sony::Reader g_sony;
static std::atomic<bool> g_use_sony{false};
static bool pad_active(const vise::luau::PadState& p)
{
    if (p.buttons != 0)
        return true;
    for (const float a : p.axes)
        if (std::abs(a) > 0.25f)
            return true;
    return false;
}
static vise::luau::PadState pad_now()
{
    const vise::luau::PadState& theirs = vise::luau::current_pad_state();
    const bool theirs_ps = theirs.connected && (theirs.type == vise::luau::PadType::DualSense || theirs.type == vise::luau::PadType::DualShock);
    if (theirs_ps || (theirs.connected && pad_active(theirs))) {
        g_use_sony.store(false, std::memory_order_relaxed);
        return theirs;
    }
    sony::Report r;
    bool dualsense = true;
    if (g_sony.poll(r, dualsense)) {
        vise::luau::PadState state = vise::luau::make_pad_state(r.buttons, r.l2, r.r2, r.lx, r.ly, r.rx, r.ry);
        state.connected = true;
        state.type = dualsense ? vise::luau::PadType::DualSense : vise::luau::PadType::DualShock;
        if (!theirs.connected || pad_active(state) || g_use_sony.load(std::memory_order_relaxed)) {
            g_use_sony.store(true, std::memory_order_relaxed);
            return state;
        }
    } else {
        g_use_sony.store(false, std::memory_order_relaxed);
    }
    return theirs.connected ? theirs : vise::luau::PadState{};
}
bool pad_down(const char* name) { return (pad_now().buttons & vise::luau::resolve_pad_button(name)) != 0; }
double pad_axis(const char* name) { const int axis = vise::luau::resolve_pad_axis(name); return axis < 0 ? 0 : pad_now().axes[static_cast<size_t>(axis)]; }
std::string pad_type() { return std::string(vise::luau::pad_type_name(pad_now().type)); }
std::string pad_about()
{
    if (g_use_sony.load(std::memory_order_relaxed))
        return "read by the mod";
    return std::string(vise::luau::current_pad_backend()) + ", " + std::string(vise::luau::current_pad_name());
}

u32 joaat(const std::string& text)
{
    u32 h = 0;
    for (const char ch : text) {
        h += static_cast<u8>(ch >= 'A' && ch <= 'Z' ? ch + 32 : ch);
        h += h << 10;
        h ^= h >> 6;
    }
    h += h << 3;
    h ^= h >> 11;
    return h + (h << 15);
}

void keep(const std::string& rows) { SetEnvironmentVariableA("BETTER_CRIMS_ROWS", rows.empty() ? nullptr : rows.c_str()); }
std::string kept()
{
    char rows[256] = {};
    const DWORD size = GetEnvironmentVariableA("BETTER_CRIMS_ROWS", rows, sizeof rows);
    return size < sizeof rows ? std::string(rows, size) : std::string();
}

bool slowest(std::string&) { return false; } // that list is of Luau scripts

// The first person lens. The game hands its final camera to the renderer in one function (0xF51CB0, the frame in rcx, its vertical
// angle at +0x50); there the angle is changed, and nowhere else, so nothing of the game goes on with a changed one. That place, and
// how to tell the player's own camera from others, are known from Larp-More-Better.
namespace lens {
constexpr u64 HAND_OVER = 0xF51CB0, VIEW_STATE = 0x5073C20, VIEW_KIND = 0x65B7D70, DIRECTOR_KIND = 0x65B6020;
constexpr u64 PLAYERS_DIRECTOR = 0x99FECE8, DIRECTOR = 0x98C14E8, DIRECTORS = 0x98C14F4, CAMERAS = 0x98C15B4, CAMERA_CLASS = 0x98C1590;
constexpr u32 ON_FOOT = 0xA2E92989, DRIVING = 0x1F13C983;
constexpr double TAN_HALF_54 = 0.50952544949442879; // the game's own lens is 54 degrees high
static std::atomic<float> g_want{0}, g_from{0}, g_to{0}; // degrees across a 16:9 screen, 0 is the game's own; the last change
static std::atomic<bool> g_taken{false}; // something else had changed it already
static vise_handle_t g_hook;
static bool g_hooked;
static u8* g_base;
using HandOver = u64 (*)(u8*, u64, u64, u64);
static HandOver g_original;

template <class T> static T at(u64 rva) { return *reinterpret_cast<const T*>(g_base + rva); }

static void change(u8* frame)
{
    const float want = g_want.load(std::memory_order_relaxed);
    if (want <= 0 || !frame)
        return;
    u8* const director = at<u8*>(DIRECTOR);
    if (at<u32>(DIRECTORS) != 1 || at<u32>(CAMERAS) != 1 || !director || director != at<u8*>(PLAYERS_DIRECTOR)
        || *reinterpret_cast<u8**>(director) != g_base + DIRECTOR_KIND || (at<u32>(CAMERA_CLASS) != ON_FOOT && at<u32>(CAMERA_CLASS) != DRIVING))
        return; // a cutscene, a blend, a phone
    const u8* const view = reinterpret_cast<const u8* (*)()>(g_base + VIEW_STATE)();
    if (!view || *reinterpret_cast<u8* const*>(view) != g_base + VIEW_KIND || *reinterpret_cast<const u32*>(view + 0x98) != 2)
        return; // not first person
    float& angle = *reinterpret_cast<float*>(frame + 0x50);
    const float own = *reinterpret_cast<const float*>(director + 0x180 + 0x50);
    if (std::memcmp(&angle, &own, 4) != 0) {
        g_taken = true; // the launcher's own first person was quicker, or another mod
        return;
    }
    if (!(own >= 1 && own <= 130))
        return;
    constexpr double RAD = 3.14159265358979 / 360; // half a degree
    const double wider = std::tan(want * RAD) * 9 / 16 / TAN_HALF_54; // a zoom stays the same number of times
    const float now = static_cast<float>(std::atan(std::tan(own * RAD) * wider) / RAD);
    if (now >= 1 && now <= 130)
        angle = now, g_from = own, g_to = now, g_taken = false;
}

static u64 instead(u8* frame, u64 b, u64 c, u64 d)
{
    change(frame);
    return g_original(frame, b, c, d);
}

static std::string start()
{
    int32_t yes = 0;
    u8* image = nullptr;
    static const u8 STARTS[] = {0x56, 0x57, 0x48, 0x81, 0xEC, 0xF8, 0, 0, 0, 0xC5, 0x78, 0x29, 0xBC, 0x24, 0xE0, 0, 0, 0};
    if (g_api->size < offsetof(vise_host_api_v1, unregister_hook) + sizeof(void*) || g_api->query_capability(g_api->ctx, view_of("hooks"), &yes) != VISE_OK || !yes)
        return "this VISE is too old for it";
    if (!(image = reinterpret_cast<u8*>(image_base())))
        return "the game is not there yet";
    g_base = image;
    vise_hook_desc_v1 hook{};
    hook.size = sizeof hook, hook.target_rva = HAND_OVER, hook.detour = reinterpret_cast<void*>(instead), hook.original = reinterpret_cast<void**>(&g_original);
    hook.expected = STARTS, hook.expected_len = sizeof STARTS;
    const vise_status_t status = g_api->register_hook(g_api->ctx, &hook, &g_hook);
    g_hooked = status == VISE_OK;
    return status == VISE_OK ? "" : status == VISE_ERR_ALREADY_REGISTERED ? "another plugin already changes it" : "VISE did not take the hook (" + std::to_string(static_cast<int>(status)) + ")";
}

static void stop()
{
    g_want = 0;
    if (g_hooked)
        g_api->unregister_hook(g_api->ctx, g_hook);
    g_hooked = false;
}
} // namespace lens

// A smash is a melee action, which the game picks once when they get to the glass (0x1DB0E90, for 0x9E886003). When none fits, how
// they stand, how far away, you with a gun in your hand, there is no smash at all. So your partner gets the one that is asked for.
namespace smash {
constexpr u64 PICK = 0x1DB0E90, PUT = 0xA410B0, ACTIONS = 0xABB6490;
constexpr u32 AT_GLASS = 0x9E886003;
static std::atomic<u64> g_ped{0};
static std::atomic<u32> g_wanted{0}, g_asked{0}, g_found{0}, g_given{0}, g_last{0};
static vise_handle_t g_hook;
static bool g_hooked;
static u8* g_base;
using Pick = u64 (*)(u8**, u8**, u32);
static Pick g_original;

struct Entry { u32 name, none; u8* action; };
static u8* find(u32* name, u8* action) // by its name, or the name of it
{
    u8* const all = *reinterpret_cast<u8**>(g_base + ACTIONS);
    u8* const table = all ? *reinterpret_cast<u8**>(all + 8) : nullptr;
    const Entry* const list = table ? *reinterpret_cast<const Entry**>(table + 0xA0) : nullptr;
    const u32 many = table ? *reinterpret_cast<const uint16_t*>(table + 0xA8) : 0;
    for (u32 i = 0; list && i < many; i++)
        if (action ? list[i].action == action : list[i].name == *name) {
            *name = list[i].name;
            return list[i].action;
        }
    return nullptr;
}

static u64 instead(u8** what, u8** choice, u32 kind)
{
    const u64 wanted = g_ped.load(std::memory_order_relaxed);
    const u8* const about = kind == AT_GLASS && wanted != 0 && what ? *what : nullptr;
    const bool theirs = about && *reinterpret_cast<const u64*>(about + 0x890) == wanted;
    // Beside the action a choice has numbers that belong to it (+0x10 to +0x90). With another action those are as they were before.
    u8 numbers[0x80];
    if (theirs && choice)
        std::memcpy(numbers, reinterpret_cast<const u8*>(choice) + 0x10, sizeof numbers);
    const u64 answer = g_original(what, choice, kind);
    if (!theirs || !choice)
        return answer;
    g_asked++;
    u32 name = 0;
    if (*choice) {
        if (find(&name, *choice))
            g_last = name;
        g_found++;
    }
    name = g_wanted;
    u8* const action = name ? find(&name, nullptr) : nullptr;
    if (action && action != *choice) {
        std::memcpy(reinterpret_cast<u8*>(choice) + 0x10, numbers, sizeof numbers);
        reinterpret_cast<void (*)(u8**, u8*)>(g_base + PUT)(choice, action);
        g_given++;
    }
    return answer;
}

static std::string start()
{
    if (g_hooked)
        return "";
    int32_t yes = 0;
    static const u8 STARTS[] = {0x56, 0x57, 0x48, 0x83, 0xEC, 0x28, 0x44, 0x89, 0x44, 0x24, 0x24, 0x48, 0x89, 0xCF, 0x48, 0x89, 0xD6, 0x48, 0x8B, 0x09};
    static const u8 PUTS[] = {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x39, 0x11, 0x75, 0x08};
    if (g_api->size < offsetof(vise_host_api_v1, unregister_hook) + sizeof(void*) || g_api->query_capability(g_api->ctx, view_of("hooks"), &yes) != VISE_OK || !yes)
        return "this VISE is too old for it";
    if (!(g_base = reinterpret_cast<u8*>(image_base())))
        return "the game is not there yet";
    if (std::memcmp(g_base + PUT, PUTS, sizeof PUTS) != 0)
        return "another version of the game";
    vise_hook_desc_v1 hook{};
    hook.size = sizeof hook, hook.target_rva = PICK, hook.detour = reinterpret_cast<void*>(instead), hook.original = reinterpret_cast<void**>(&g_original);
    hook.expected = STARTS, hook.expected_len = sizeof STARTS;
    const vise_status_t status = g_api->register_hook(g_api->ctx, &hook, &g_hook);
    g_hooked = status == VISE_OK;
    return g_hooked ? "" : "VISE did not take the hook (" + std::to_string(static_cast<int>(status)) + ")";
}

static void stop()
{
    g_ped = 0;
    if (g_hooked)
        g_api->unregister_hook(g_api->ctx, g_hook);
    g_hooked = false;
}
} // namespace smash

std::string swings_start() { return smash::start(); }

// The game writes the times all shaders get once a frame, in 0xFF0120: the angle for swaying (+0x608, the one before at +0x60C), a second
// clock (+0x610) and last, in 0xFFD1B0, the time itself (+0x3A0). Right after that they are written once more, a bit ahead. Which of them
// the wave of the glow uses isn't known (read from code), so all of them go together.
namespace picture {
constexpr u64 WRITE_TIME = 0xFFD1B0, CONSTANTS = 0x8FCF7F8, MAPPED = 0x8FCF840, GAME_MS = 0xABBEF40, GAME_STEP = 0xABBEF4C, OTHER_MS = 0xAB5D010, TIME_SCALE = 0x6DF5B80;
static std::atomic<bool> g_on{false};
static std::atomic<float> g_ahead{0}, g_scale{1};
static std::atomic<u32> g_frames{0};
static vise_handle_t g_hook;
static bool g_hooked;
static u8* g_base;
using Write = void (*)();
static Write g_original;

template <class T> static T at(u64 rva) { return *reinterpret_cast<const T*>(g_base + rva); }

static void change()
{
    static u32 last = 0;
    static double ahead = 0;
    static float angle = 0;
    const u32 now = at<u32>(GAME_MS);
    const float scale = at<float>(TIME_SCALE);
    ahead = clock_ahead(ahead, now != last ? at<float>(GAME_STEP) : 0, scale, g_on.load(std::memory_order_relaxed)); // the same: paused
    last = now, g_ahead = static_cast<float>(ahead), g_scale = scale;
    const float before = std::exchange(angle, static_cast<float>((now + ahead) * 0.0062831854820251465));
    u8* const to = at<u8*>(CONSTANTS);
    if (ahead <= 0 || !to || at<u8>(MAPPED) != 1)
        return;
    const auto put = [&](u32 where, double value) { *reinterpret_cast<float*>(to + where) = static_cast<float>(value); };
    put(0x3A0, (now + ahead) * 0.0001), put(0x608, angle), put(0x60C, before), put(0x610, (at<u32>(OTHER_MS) + ahead) * 0.001);
    g_frames++;
}
static void instead()
{
    g_original();
    change();
}

static std::string start()
{
    if (g_hooked)
        return "";
    int32_t yes = 0;
    static const u8 STARTS[] = {0x41, 0x57, 0x41, 0x56, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x58, 0xC5, 0x78, 0x29, 0x44, 0x24, 0x40};
    if (g_api->size < offsetof(vise_host_api_v1, unregister_hook) + sizeof(void*) || g_api->query_capability(g_api->ctx, view_of("hooks"), &yes) != VISE_OK || !yes)
        return "this VISE is too old for it";
    if (!(g_base = reinterpret_cast<u8*>(image_base())))
        return "the game is not there yet";
    vise_hook_desc_v1 hook{};
    hook.size = sizeof hook, hook.target_rva = WRITE_TIME, hook.detour = reinterpret_cast<void*>(instead), hook.original = reinterpret_cast<void**>(&g_original);
    hook.expected = STARTS, hook.expected_len = sizeof STARTS;
    const vise_status_t status = g_api->register_hook(g_api->ctx, &hook, &g_hook);
    g_hooked = status == VISE_OK;
    return g_hooked ? "" : status == VISE_ERR_ALREADY_REGISTERED ? "another plugin already changes it" : "VISE did not take the hook (" + std::to_string(static_cast<int>(status)) + ")";
}

static void stop()
{
    g_on = false;
    if (g_hooked)
        g_api->unregister_hook(g_api->ctx, g_hook);
    g_hooked = false;
}
} // namespace picture

std::string picture_clock_start() { return picture::start(); }
void picture_clock(bool on) { picture::g_on = on; }
PictureClock picture_clock_seen() { return {picture::g_scale, picture::g_ahead, picture::g_frames}; }
void swings_for(u64 ped, u32 action) { smash::g_wanted = action, smash::g_ped = ped; }
Swings swings() { return {smash::g_asked, smash::g_found, smash::g_given, smash::g_last}; }

std::string fov(double across) // 0 is the game's own. Says why when it can't.
{
    static bool tried = false;
    static std::string why;
    if (across > 0 && !tried)
        why = lens::start(), tried = why != "the game is not there yet";
    lens::g_want = static_cast<float>(why.empty() ? across : 0);
    return why;
}
std::string fov_seen() // what it did last, for the log
{
    char text[96];
    const float from = lens::g_from, to = lens::g_to;
    std::snprintf(text, sizeof text, "%.0f degrees high made %.0f", from, to);
    return lens::g_taken ? "something else changes it first" : to > 0 ? text : "";
}

// The first person FOV of the launcher the game runs in: Larp-More-Better's lmb.toml ([controls] first_person_fov) or VODKA's
// settings.ini ([picture] first_person_fov). Theirs only works in their own first person, not in the game's.
static bool number_in(const std::string& file, const std::string& section, int& value)
{
    std::FILE* in = std::fopen(file.c_str(), "rb");
    std::string line, now;
    bool found = false;
    value = 0;
    char part[512];
    while (in && std::fgets(part, sizeof part, in)) {
        line = part;
        const size_t from = line.find_first_not_of("  \t\r\n");
        if (from == std::string::npos)
            continue;
        if (line[from] == '[') {
            const size_t to = line.find(']', from);
            now = to == std::string::npos ? "" : line.substr(from + 1, to - from - 1);
            continue;
        }
        const std::string key = "first_person_fov";
        const size_t is = line.find('=');
        if (now != section || is == std::string::npos || line.compare(from, key.size(), key) != 0 || line.find_first_not_of(" \t", from + key.size()) != is)
            continue;
        const size_t digit = line.find_first_not_of(" \t\"'", is + 1);
        value = digit == std::string::npos ? 0 : std::atoi(line.c_str() + digit);
        found = true;
    }
    if (in)
        std::fclose(in);
    return found;
}

int launcher_fov(std::string& where)
{
    static std::string file, section, name;
    static bool looked = false;
    if (!looked) {
        looked = true;
        const auto is = [](const std::string& f) { return GetFileAttributesA(f.c_str()) != INVALID_FILE_ATTRIBUTES; };
        std::vector<std::string> lmb;
        // Larp-More-Better's launcher starts the game with --config "...\lmb.toml"
        const std::string line = GetCommandLineA();
        if (size_t at = line.find("--config"); at != std::string::npos && (at = line.find_first_not_of("= \"", at + 8)) != std::string::npos)
            if (const size_t end = line.find(".toml", at); end != std::string::npos)
                lmb.push_back(line.substr(at, end + 5 - at));
        char text[MAX_PATH * 2];
        if (const DWORD n = GetEnvironmentVariableA("LARP_CONFIG", text, sizeof text); n > 0 && n < sizeof text)
            lmb.push_back(text);
        const DWORD n = GetModuleFileNameA(nullptr, text, sizeof text);
        std::string folder(text, n < sizeof text ? n : 0), first;
        for (int up = 0; up < 3 && folder.find_last_of('\\') != std::string::npos; up++) {
            folder.resize(folder.find_last_of('\\'));
            if (up == 0)
                first = folder;
            lmb.push_back(folder + "\\lmb.toml");
        }
        std::string data = first + "\\data";
        if (const DWORD m = GetEnvironmentVariableA("LARP_DATA_DIR", text, sizeof text); m > 0 && m < sizeof text)
            data = text;
        for (const std::string& f : lmb)
            if (file.empty() && is(f))
                file = f, section = "controls", name = "Larp-More-Better";
        if (file.empty() && is(data + "\\7952987A\\settings.ini"))
            file = data + "\\7952987A\\settings.ini", section = "picture", name = "VODKA";
    }
    where = name;
    int value = 0;
    return !file.empty() && number_in(file, section, value) && value >= 50 && value <= 120 ? value : 0;
}

// The page in VISE's mods menu. Its functions are the first ones of vise-menu's own table (menu extension ABI 1.0).
struct MenuTable {
    u32 size;
    uint16_t abi_major, abi_minor;
    vise_status_t(VISE_CALL* register_submenu)(const char*, const char*, const char*, u64*);
    vise_status_t(VISE_CALL* unregister_submenu)(u64);
    vise_status_t(VISE_CALL* register_action)(const char*, const char*, const char*, void(VISE_CALL*)(void*), void*, u64*);
    vise_status_t(VISE_CALL* register_toggle)(const char*, const char*, const char*, int32_t, void(VISE_CALL*)(void*, int32_t), void*, u64*);
    // 1.0 ends here
    vise_status_t(VISE_CALL* unregister_item)(u64);
    vise_status_t(VISE_CALL* set_toggle_state)(u64, int32_t);
    int32_t(VISE_CALL* is_menu_open)(void); // 1.1
    vise_status_t(VISE_CALL* register_int)(const char*, const char*, const char*, int32_t, int32_t, int32_t, int32_t, void(VISE_CALL*)(void*, int32_t), void*, u64*); // 1.2
    vise_status_t(VISE_CALL* register_float)(const char*, const char*, const char*, float, float, float, float, void(VISE_CALL*)(void*, float), void*, u64*);
    vise_status_t(VISE_CALL* register_list)(const char*, const char*, const char*, const char* const*, u32, int32_t, void(VISE_CALL*)(void*, int32_t), void*, u64*);
    vise_status_t(VISE_CALL* register_header)(const char*, const char*, u64*);
    vise_status_t(VISE_CALL* set_int)(u64, int32_t);
    vise_status_t(VISE_CALL* set_float)(u64, float);
    vise_status_t(VISE_CALL* set_list_index)(u64, int32_t);
    vise_status_t(VISE_CALL* register_info)(const char*, const char*, const char*, u64*);
    vise_status_t(VISE_CALL* set_info_text)(u64, const char*);
    vise_status_t(VISE_CALL* set_label)(u64, const char*);
    vise_status_t(VISE_CALL* set_description)(u64, const char*);
    vise_status_t(VISE_CALL* set_visible)(u64, int32_t);
};
constexpr size_t MENU_1_0 = offsetof(MenuTable, unregister_item);
enum Kind { ACTION, TOGGLE, NUMBER, LIST, HEADER };
struct Item { std::string id, label, about; Kind kind; int value, low, high; u64 handle; std::vector<std::string> options = {}; int page = 0; };
static int g_adding, g_showing; // the page rows are added to, the one that is shown
static std::string g_page[3];
static std::deque<Item> g_items; // the menu keeps their addresses
static const MenuTable* g_menu;
static u64 g_page_handle;
static bool g_menu_done, g_was_open;
static std::mutex g_presses_lock;
static std::vector<std::pair<const Item*, int>> g_presses; // the menu runs on another thread

static void press(void* item, int value)
{
    const std::lock_guard<std::mutex> lock(g_presses_lock);
    g_presses.emplace_back(static_cast<const Item*>(item), value);
}
static void VISE_CALL on_action(void* item) { press(item, 1); }
static void VISE_CALL on_value(void* item, int32_t value) { press(item, value); }

void menu_begin(const char* id, const char* title, const char* about) { g_page[0] = id, g_page[1] = title, g_page[2] = about; }
void menu_toggle(const char* id, const char* label, const char* about, bool value) { g_items.push_back({id, label, about, TOGGLE, value, 0, 1, 0, {}, g_adding}); }
void menu_action(const char* id, const char* label, const char* about) { g_items.push_back({id, label, about, ACTION, 0, 0, 0, 0, {}, g_adding}); }
void menu_number(const char* id, const char* label, const char* about, int value, int low, int high) { g_items.push_back({id, label, about, NUMBER, value, low, high, 0, {}, g_adding}); }
void menu_list(const char* id, const char* label, const char* about, const std::vector<std::string>& options, int value) { g_items.push_back({id, label, about, LIST, value, 0, 0, 0, options, g_adding}); }
void menu_header(const char* label) { g_items.push_back({"", label, "", HEADER, 0, 0, 0, 0, {}, g_adding}); }
void menu_page(int page) { g_adding = page; }
static bool full_menu() { return !g_menu || g_menu->size >= sizeof(MenuTable); }
void menu_label(const char* id, const std::string& label)
{
    for (Item& i : g_items)
        if (i.id == id && i.label != label) {
            i.label = label;
            if (i.handle && g_menu && full_menu())
                g_menu->set_label(i.handle, label.c_str());
        }
}
void menu_pick(const char* id, int value)
{
    for (Item& i : g_items)
        if (i.id == id) {
            i.value = value;
            if (i.handle && g_menu && full_menu())
                g_menu->set_list_index(i.handle, value);
        }
}
void menu_go(int page) // VISE has no pages in pages: the rows of the others are hidden
{
    g_showing = page;
    if (g_menu && full_menu())
        for (const Item& i : g_items)
            if (i.handle)
                g_menu->set_visible(i.handle, i.page == page);
}
void menu_show(const char* id, bool value) // the switch as it is now, without a press
{
    for (const Item& i : g_items)
        if (i.id == id && i.handle && g_menu && g_menu->size >= offsetof(MenuTable, is_menu_open))
            g_menu->set_toggle_state(i.handle, value);
}
void menu_end() {}

static void add_menu()
{
    const HMODULE module = GetModuleHandleA("vise-menu.asi");
    const auto table = module ? reinterpret_cast<const MenuTable*(VISE_CALL*)()>(reinterpret_cast<void*>(GetProcAddress(module, "vise_menu_get_ext_v1"))) : nullptr;
    const MenuTable* menu = table ? table() : nullptr;
    if (!menu)
        return; // not loaded yet
    g_menu_done = true;
    const char* page = g_page[0].c_str();
    if (menu->abi_major != 1 || menu->size < MENU_1_0 || menu->register_submenu(page, g_page[1].c_str(), g_page[2].c_str(), &g_page_handle) != VISE_OK) {
        log_line("[BC] menu: VISE did not take the page", VISE_LOG_WARN);
        return;
    }
    g_menu = menu;
    for (Item& i : g_items) {
        if ((i.page != 0 || i.id == "binds" || i.id == "debug_page") && !full_menu())
            continue;
        vise_status_t status = VISE_ERR_NOT_SUPPORTED;
        if (i.kind == TOGGLE)
            status = menu->register_toggle(page, i.label.c_str(), i.about.c_str(), i.value, on_value, &i, &i.handle);
        else if (i.kind == ACTION)
            status = menu->register_action(page, i.label.c_str(), i.about.c_str(), on_action, &i, &i.handle);
        else if (menu->size < sizeof(MenuTable)) // an older menu has no such rows
            ;
        else if (i.kind == HEADER)
            status = menu->register_header(page, i.label.c_str(), &i.handle);
        else if (i.kind == LIST) {
            std::vector<const char*> options;
            for (const std::string& o : i.options)
                options.push_back(o.c_str());
            status = menu->register_list(page, i.label.c_str(), i.about.c_str(), options.data(), static_cast<u32>(options.size()), i.value, on_value, &i, &i.handle);
        } else
            status = menu->register_int(page, i.label.c_str(), i.about.c_str(), i.value, i.low, i.high, 1, on_value, &i, &i.handle);
        if (status != VISE_OK)
            log_line("[BC] menu: '" + i.label + "' was not taken", VISE_LOG_WARN);
    }
    menu_go(0);
    log_line("[BC] menu: ready");
}

bool menu_is_open() { return g_menu && full_menu() && g_menu->is_menu_open() != 0; }

void menu_poll()
{
    if (!g_menu_done && S.clock > 1)
        add_menu();
    if (g_menu && full_menu()) { // it opens on the first page again
        const bool open = g_menu->is_menu_open() != 0;
        if (!open && g_was_open && g_showing != 0)
            menu_go(0);
        g_was_open = open;
    }
    std::vector<std::pair<const Item*, int>> presses;
    {
        const std::lock_guard<std::mutex> lock(g_presses_lock);
        presses.swap(g_presses);
    }
    for (const auto& [item, value] : presses)
        item->kind == NUMBER || item->kind == LIST ? menu_number_event(item->id, value) : menu_event(item->id, value != 0);
}
} // namespace host

// Drawing in the game's own look: its font, buttons and star, drawn with its own sprite call. VISE makes one picture of the font,
// the buttons and some shapes from the game's files; the measures are those of VISE's UI kit.
namespace ui {
constexpr double HIGH = 1080, K = 1080.0 / 1041; // K: the kit's measures were taken on a picture 1041 high
constexpr u64 STAR_SET = 0x75C5206AEF67001Bull; // the game's picture set with the star
static vise_gameui_api_v1 g_ui;
static const vise_gameui_atlas* g_atlas;
static double g_now, g_ask_atlas, g_ask_screen, g_wide = 1920;
static int g_screen_h = 1080, g_frame = -1, g_faults;
static bool g_star;

bool ready() { return g_atlas != nullptr; }
double width() { return g_wide; }

static Ret ask(const char* name, const char* sig, std::initializer_list<Arg> args)
{
    Ret out;
    std::string why;
    out.ok = host::call(name, sig, args.begin(), args.size(), out, why);
    return out;
}

static void piece(u64 set, u32 texture, double x, double y, double w, double h, const Color& c, double u1, double v1, double u2, double v2, double turn = NO_TURN)
{
    if (w <= 0 || h <= 0)
        return;
    const auto whole = [](double v) { return static_cast<int>(std::floor(v + 0.5)); };
    const Arg args[] = {set, texture, (x + w / 2) / g_wide, (y + h / 2) / HIGH, w / g_wide, h / HIGH, turn == NO_TURN ? 0.0 : turn * 3.14159265358979 / 180,
        whole(c[0]), whole(c[1]), whole(c[2]), whole(c[3] * 255), u1, v1, u2, v2};
    Ret out;
    std::string why;
    // _DRAW_SCRIPT_SPRITE_WITH_UV, by number: not every name is in the game's own table
    if (!host::invoke(0x9F47B86CD5A28148ull, args, std::size(args), out, why) && ++g_faults == 1)
        log_line("[BC] wheel: drawing: " + why, VISE_LOG_WARN);
}

static const vise_gameui_atlas_rect* rect_of(const vise_gameui_atlas_rect* list, u32 n, const char* name)
{
    for (u32 i = 0; i < n; i++)
        if (!std::strcmp(list[i].name, name))
            return &list[i];
    return nullptr;
}
static void from_atlas(double x, double y, double w, double h, const Color& c, double px, double py, double pw, double ph, double turn = NO_TURN)
{
    const double W = g_atlas->width, H = g_atlas->height;
    piece(g_atlas->key, g_atlas->texture_hash, x, y, w, h, c, px / W, py / H, (px + pw) / W, (py + ph) / H, turn);
}
void shape(const char* name, double x, double y, double w, double h, const Color& c, double turn)
{
    if (const auto* r = rect_of(g_atlas->shapes, g_atlas->shape_count, name))
        from_atlas(x, y, w, h, c, r->x, r->y, r->w, r->h, turn);
}
void rect(double x, double y, double w, double h, const Color& c, double turn)
{
    if (const auto* r = rect_of(g_atlas->shapes, g_atlas->shape_count, "white"))
        from_atlas(x, y, w, h, c, r->x + 2, r->y + 2, r->w - 4, r->h - 4, turn);
}
void line(double x1, double y1, double x2, double, double thick, const Color& c) { rect(std::min(x1, x2), y1 - thick / 2, std::abs(x2 - x1), thick, c); } // level ones only
void round_rect(double x, double y, double w, double h, double r, const Color& c)
{
    if (const auto* s = rect_of(g_atlas->shapes, g_atlas->shape_count, "circle")) {
        const double half = s->w / 2.0;
        for (const int right : {0, 1})
            for (const int low : {0, 1})
                from_atlas(right ? x + w - r : x, low ? y + h - r : y, r, r, c, s->x + right * half, s->y + low * half, half, half);
    }
    rect(x + r, y, w - r * 2, h, c);
    rect(x, y + r, r, h - r * 2, c);
    rect(x + w - r, y + r, r, h - r * 2, c);
}
bool icon(const char* name, double x, double y, double w, double h, const Color& c)
{
    if (!std::strcmp(name, "star")) {
        int32_t loaded = 0;
        if (!g_star)
            g_star = g_ui.texture_set_request(g_ui.ctx, STAR_SET, &loaded) == VISE_OK && loaded;
        if (g_star)
            piece(STAR_SET, host::joaat("star"), x, y, w, h, c, 0, 0, 1, 1);
        return g_star;
    }
    const auto* r = rect_of(g_atlas->icons, g_atlas->icon_count, name);
    if (r)
        from_atlas(x, y, w, h, c, r->x, r->y, r->w, r->h);
    return r != nullptr;
}

// The heavy face in the size that fits best on this screen: the smallest at least as big, else the biggest.
static const vise_gameui_atlas_font& font_for(double size)
{
    const double px = size * g_screen_h / HIGH;
    const vise_gameui_atlas_font *best = nullptr, *biggest = nullptr;
    for (const char* face : {"heavy", "plain"}) {
        for (u32 i = 0; i < g_atlas->font_count; i++) {
            const auto& f = g_atlas->fonts[i];
            if (std::strcmp(f.face, face))
                continue;
            if (f.size >= px * 0.95 && (!best || f.size < best->size))
                best = &f;
            if (!biggest || f.size > biggest->size)
                biggest = &f;
        }
        if (biggest)
            break;
    }
    return best ? *best : biggest ? *biggest : g_atlas->fonts[0];
}
static const vise_gameui_glyph* glyph(const vise_gameui_atlas_font& f, u32 code)
{
    const vise_gameui_glyph* other = nullptr;
    for (u32 i = 0; i < f.glyph_count; i++) {
        if (f.glyphs[i].code == code)
            return &f.glyphs[i];
        if (f.glyphs[i].code == '?')
            other = &f.glyphs[i];
    }
    return other;
}
double cap_size(double cap)
{
    const auto ratio = [](const vise_gameui_atlas_font& f) { return (f.cap ? f.cap : f.size * 0.7) / f.size; };
    return cap / ratio(font_for(cap / ratio(font_for(cap / 0.7))));
}
static double measure(const std::string& text, double size, double gap)
{
    const auto& f = font_for(size);
    double w = 0;
    for (const char ch : text)
        if (const auto* g = glyph(f, static_cast<u8>(ch)))
            w += g->advance;
    return w * size / f.size + (text.empty() ? 0 : gap * static_cast<double>(text.size() - 1));
}
static void letters(const std::string& text, double left, double y, double size, const Color& c, double gap)
{
    const auto& f = font_for(size);
    const double scale = size / f.size;
    y -= (f.cap_top ? f.cap_top : f.pad) * scale; // y is where the capitals begin
    for (const char ch : text) {
        const auto* g = glyph(f, static_cast<u8>(ch));
        if (!g)
            continue;
        if (ch != ' ')
            from_atlas(left + g->xoff * scale, y, g->w * scale, g->h * scale, c, g->x, g->y, g->w, g->h);
        left += g->advance * scale + gap;
    }
}
void text(const std::string& t, double x, double y, double size, const Color& c) { letters(t, x - measure(t, size, 0) / 2, y, size, c, 0); }

double hint(const char* picture, const std::string& words, bool disabled, double right, double top)
{
    const double button = 30 * K, size = cap_size(17 * K), edge = 1.5 * K, gap = 1.3 * K;
    double bw = button, bh = button;
    const auto *r = rect_of(g_atlas->icons, g_atlas->icon_count, picture), *a = rect_of(g_atlas->icons, g_atlas->icon_count, "btn_a");
    if (r && a)
        bw = r->w * button / a->h, bh = r->h * button / a->h;
    icon(picture, right - bw, top - 6 * K + (button - bh) / 2, bw, bh, disabled ? OFF : Color{255, 255, 255, 1});
    const double left = right - bw - 10.5 * K - measure(words, size, gap);
    for (const double dy : {-edge, edge})
        for (const double dx : {-edge, edge})
            letters(words, left + dx, top + dy, size, EDGE, gap);
    letters(words, left, top, size, disabled ? OFF : WHITE, gap);
    return left - 17 * K;
}

void plain(const std::string& words, double left, double top, double size, const Color& c) { letters(words, left, top, size, c, 0.6); } // from the left, no edge
void label(const std::string& words, double left, double top, double size)
{
    const double edge = 1.5 * K, gap = 1.3 * K;
    for (const double dy : {-edge, edge})
        for (const double dx : {-edge, edge})
            letters(words, left + dx, top + dy, size, EDGE, gap);
    letters(words, left, top, size, WHITE, gap);
}

void banner(const std::string& words, double y, const Color& c)
{
    const double edge = 1.5 * K, gap = 1.3 * K, size = cap_size(17 * K), left = (g_wide - measure(words, size, gap)) / 2;
    const Color dark{EDGE[0], EDGE[1], EDGE[2], c[3]};
    for (const double dy : {-edge, edge})
        for (const double dx : {-edge, edge})
            if (words.size() <= 30 || dx == dy) // the game draws 400 pieces a frame, and each letter is one
                letters(words, left + dx, y + dy, size, dark, gap);
    letters(words, left, y, size, c, gap);
}

bool tick(double dt, void (*draw)())
{
    g_now += dt;
    if (!g_ui.size) {
        const HMODULE core = GetModuleHandleA("vise_core.dll");
        const auto get = core ? reinterpret_cast<int(VISE_CALL*)(void*, u32)>(reinterpret_cast<void*>(GetProcAddress(core, "vise_core_get_gameui_api"))) : nullptr;
        if (!get || !get(&g_ui, sizeof g_ui)) {
            g_ui.size = 0;
            return get != nullptr;
        }
        if (g_ui.size < offsetof(vise_gameui_api_v1, texture_set_release) + sizeof(void*))
            return false;
    }
    if (!g_atlas) {
        if (g_now < g_ask_atlas)
            return true;
        g_ask_atlas = g_now + 1;
        const char* why = nullptr;
        const vise_status_t status = g_ui.game_atlas(g_ui.ctx, &g_atlas, &why);
        if (status != VISE_OK)
            g_atlas = nullptr;
        if (g_atlas && (!g_atlas->font_count || !g_atlas->width || !g_atlas->height))
            g_atlas = nullptr;
        if (g_atlas)
            log_line("[BC] wheel: drawing with the game's own font and buttons");
        else if (status != VISE_OK && status != VISE_ERR_NOT_FOUND && status != VISE_ERR_UNAVAILABLE) {
            log_line(std::string("[BC] wheel: ") + (why ? why : "no font"), VISE_LOG_WARN);
            return false;
        }
        return true;
    }
    if (g_now >= g_ask_screen) {
        g_ask_screen = g_now + 2;
        Buf<16> w, h;
        if (ask("GRAPHICS::GET_ACTUAL_SCREEN_RESOLUTION", "buf,buf->", {w, h}).ok && w.i(0) >= 320 && w.i(0) <= 16384 && h.i(0) >= 200 && h.i(0) <= 16384)
            g_screen_h = h.i(0), g_wide = HIGH * w.i(0) / h.i(0);
    }
    // sprites last one game frame: two ticks in one frame would draw twice
    const Ret frame = ask("MISC::GET_FRAME_COUNT", "->i32", {});
    if (frame.ok && frame.i() == g_frame)
        return true;
    g_frame = frame.i(-1);
    draw();
    return g_faults < 20;
}
} // namespace ui

#include "game_font.hpp"

// The row in the pause menu and its page. While the game is paused no script runs: choosing the row, the menu's own commands and the
// picture come on other threads, so all of it is behind one lock, and what was changed waits for the next tick.
namespace pause {
static std::mutex g_lock;
static page::Page g_page;
static bool g_given, g_open, g_closing, g_use_popup;
static double g_shut_for;
static page::Picture g_back, g_now;
static std::vector<uint32_t> g_tiles; // VISE takes pictures of up to 1024 x 1024
static std::vector<page::Event> g_events;
static vise_handle_t g_row, g_hud;
static bool g_in_menu, g_drawing;
static std::chrono::steady_clock::time_point g_last;
static std::atomic<bool> g_block_input{false};
static HHOOK g_msg_hook = nullptr;
constexpr int TILE = 1024;
static const char* const PADS[] = {"TRIANGLE", "CIRCLE", "CROSS", "SQUARE", "LB", "RB", "LT", "RT", "L3", "R3", "DPAD_UP", "DPAD_DOWN", "DPAD_LEFT", "DPAD_RIGHT"};

// Borderless Win32 window for Frame Generation safe mode: renders pause_page.hpp's exact 1:1 RGBA picture directly over the
// game's client rect without touching DX12/DLSS-G, and physically blocks all mouse input from reaching the game underneath.
namespace popup {
constexpr UINT MSG_PRESENT = WM_APP + 1, MSG_HIDE = WM_APP + 2, MSG_QUIT = WM_APP + 3;
static std::atomic<HWND> g_hwnd{nullptr};
static std::atomic<bool> g_visible{false};
static std::thread g_thread;
static std::mutex g_buf_lock;
static std::vector<uint32_t> g_bgra;
static int g_w = 0, g_h = 0;
static RECT g_rect{0, 0, 0, 0};

static LRESULT CALLBACK wnd_proc(HWND hw, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_ERASEBKGND:
        return 1;
    case WM_SETCURSOR:
        SetCursor(LoadCursorA(nullptr, IDC_ARROW));
        return TRUE;
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATEANDEAT;
    case WM_PAINT: {
        PAINTSTRUCT ps{};
        const HDC hdc = BeginPaint(hw, &ps);
        if (hdc) {
            const std::lock_guard<std::mutex> lock(g_buf_lock);
            if (!g_bgra.empty() && g_w > 0 && g_h > 0) {
                BITMAPINFO bmi{};
                bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
                bmi.bmiHeader.biWidth = g_w;
                bmi.bmiHeader.biHeight = -g_h;
                bmi.bmiHeader.biPlanes = 1;
                bmi.bmiHeader.biBitCount = 32;
                bmi.bmiHeader.biCompression = BI_RGB;
                RECT cr{};
                GetClientRect(hw, &cr);
                const int cw = cr.right - cr.left, ch = cr.bottom - cr.top;
                if (cw == g_w && ch == g_h) {
                    SetDIBitsToDevice(hdc, 0, 0, static_cast<DWORD>(g_w), static_cast<DWORD>(g_h), 0, 0, 0, static_cast<UINT>(g_h), g_bgra.data(), &bmi, DIB_RGB_COLORS);
                } else if (cw > 0 && ch > 0) {
                    SetStretchBltMode(hdc, HALFTONE);
                    StretchDIBits(hdc, 0, 0, cw, ch, 0, 0, g_w, g_h, g_bgra.data(), &bmi, DIB_RGB_COLORS, SRCCOPY);
                }
            }
        }
        EndPaint(hw, &ps);
        return 0;
    }
    case MSG_PRESENT: {
        RECT r{};
        {
            const std::lock_guard<std::mutex> lock(g_buf_lock);
            r = g_rect;
        }
        if (r.right - r.left >= 320 && r.bottom - r.top >= 200) {
            SetWindowPos(hw, HWND_TOPMOST, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOACTIVATE | SWP_SHOWWINDOW);
            g_visible.store(true, std::memory_order_relaxed);
            InvalidateRect(hw, nullptr, FALSE);
        }
        return 0;
    }
    case MSG_HIDE:
        ShowWindow(hw, SW_HIDE);
        g_visible.store(false, std::memory_order_relaxed);
        return 0;
    case MSG_QUIT:
        DestroyWindow(hw);
        return 0;
    case WM_DESTROY:
        g_hwnd.store(nullptr, std::memory_order_relaxed);
        g_visible.store(false, std::memory_order_relaxed);
        PostQuitMessage(0);
        return 0;
    case WM_CLOSE:
    case WM_KEYDOWN:
    case WM_KEYUP:
    case WM_SYSKEYDOWN:
    case WM_SYSKEYUP:
    case WM_CHAR:
    case WM_MOUSEMOVE:
    case WM_LBUTTONDOWN:
    case WM_LBUTTONUP:
    case WM_RBUTTONDOWN:
    case WM_RBUTTONUP:
    case WM_MBUTTONDOWN:
    case WM_MBUTTONUP:
    case WM_MOUSEWHEEL:
    case WM_MOUSEHWHEEL:
        return 0;
    default:
        return DefWindowProcW(hw, msg, wp, lp);
    }
}

static bool ensure_started()
{
    if (g_hwnd.load(std::memory_order_relaxed))
        return true;
    if (g_thread.joinable())
        return false;
    HANDLE ready_ev = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    g_thread = std::thread([ready_ev]() {
        HMODULE mod = nullptr;
        GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCSTR>(&wnd_proc), &mod);
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof wc;
        wc.style = CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc = wnd_proc;
        wc.hInstance = mod;
        wc.hCursor = LoadCursorA(nullptr, IDC_ARROW);
        wc.lpszClassName = L"BetterCrimsPausePage";
        RegisterClassExW(&wc);
        const HWND hw = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, wc.lpszClassName, L"Better Crims",
            WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, mod, nullptr);
        g_hwnd.store(hw, std::memory_order_relaxed);
        if (ready_ev)
            SetEvent(ready_ev);
        if (!hw)
            return;
        MSG msg{};
        while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        UnregisterClassW(wc.lpszClassName, mod);
    });
    if (ready_ev) {
        WaitForSingleObject(ready_ev, 2000);
        CloseHandle(ready_ev);
    }
    return g_hwnd.load(std::memory_order_relaxed) != nullptr;
}

static void present(const page::Picture& pic, const RECT& rect, bool copy_pixels)
{
    if (!ensure_started())
        return;
    const HWND hw = g_hwnd.load(std::memory_order_relaxed);
    if (!hw)
        return;
    {
        const std::lock_guard<std::mutex> lock(g_buf_lock);
        g_rect = rect;
        if (copy_pixels && !pic.px.empty() && pic.w > 0 && pic.h > 0) {
            g_w = pic.w, g_h = pic.h;
            g_bgra.resize(pic.px.size());
            for (size_t i = 0; i < pic.px.size(); i++) {
                const uint32_t p = pic.px[i];
                g_bgra[i] = ((p & 0xFFu) << 16) | (p & 0xFF00FF00u) | ((p >> 16) & 0xFFu);
            }
        }
    }
    PostMessageW(hw, MSG_PRESENT, 0, 0);
}

static void hide()
{
    if (const HWND hw = g_hwnd.load(std::memory_order_relaxed))
        PostMessageW(hw, MSG_HIDE, 0, 0);
}

static void shutdown()
{
    if (const HWND hw = g_hwnd.load(std::memory_order_relaxed))
        PostMessageW(hw, MSG_QUIT, 0, 0);
    if (g_thread.joinable())
        g_thread.join();
    const std::lock_guard<std::mutex> lock(g_buf_lock);
    g_bgra.clear(), g_bgra.shrink_to_fit();
    g_w = g_h = 0;
}
} // namespace popup

// Loads the game's own Settings palms (2048x1024 BC7) from its file ttdb_ui.ttpf, with VISE's own reader for it, and decodes them once
// via software D3D11 WARP (never touching the game's GPU or DX12 swapchain). Not from VISE's memory any more: with frame generation VISE
// leaves out the part the way there went through (seen in game, 1.12.107).
static void load_game_palms()
{
    static bool tried = false;
    if (tried)
        return;
    tried = true;
    const auto from = std::chrono::steady_clock::now();
    vise::core::GameBackdropTexture palms;
    std::string why;
    try {
        const std::filesystem::path file = vise::core::find_ui_texture_pool(std::filesystem::path(g_folder).parent_path().parent_path());
        if (file.empty())
            why = "ttdb_ui.ttpf not found";
        else if (vise::core::load_game_backdrop_from_pool(file, vise::core::kGameBackdropSettingsPalms, palms, why) && (palms.width != 2048 || palms.height != 1024))
            why = "another size";
    } catch (const std::exception& e) {
        why = e.what();
    }
    if (!why.empty())
        return log_line("[BC] pause page: no palms of the game, drawn ones instead: " + why, VISE_LOG_WARN);
    const std::vector<uint8_t>& bc7 = palms.linear_blocks;

    const HMODULE d3d11_dll = LoadLibraryA("d3d11.dll");
    const HMODULE comp_dll = LoadLibraryA("d3dcompiler_47.dll");
    const auto create_dev = d3d11_dll ? reinterpret_cast<PFN_D3D11_CREATE_DEVICE>(reinterpret_cast<void*>(GetProcAddress(d3d11_dll, "D3D11CreateDevice"))) : nullptr;
    const auto compile_fn = comp_dll ? reinterpret_cast<pD3DCompile>(reinterpret_cast<void*>(GetProcAddress(comp_dll, "D3DCompile"))) : nullptr;
    if (!create_dev || !compile_fn) {
        if (comp_dll) FreeLibrary(comp_dll);
        if (d3d11_dll) FreeLibrary(d3d11_dll);
        return;
    }

    ID3D11Device* dev = nullptr;
    ID3D11DeviceContext* ctx = nullptr;
    ID3D11Texture2D *src = nullptr, *rt = nullptr, *stg = nullptr;
    ID3D11ShaderResourceView* srv = nullptr;
    ID3D11RenderTargetView* rtv = nullptr;
    ID3DBlob *vsb = nullptr, *psb = nullptr;
    ID3D11VertexShader* vs = nullptr;
    ID3D11PixelShader* ps = nullptr;

    static const char* const VS_SRC =
        "float4 main(uint id : SV_VertexID) : SV_Position {"
        "  float2 p = float2((id == 1) ? 3.0 : -1.0, (id == 2) ? -3.0 : 1.0);"
        "  return float4(p, 0.0, 1.0);"
        "}";
    static const char* const PS_SRC =
        "Texture2D tex : register(t0);"
        "float4 main(float4 pos : SV_Position) : SV_Target {"
        "  return tex.Load(int3(pos.xy, 0));"
        "}";

    D3D_FEATURE_LEVEL fl = D3D_FEATURE_LEVEL_11_0;
    bool ok = SUCCEEDED(create_dev(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, &fl, 1, D3D11_SDK_VERSION, &dev, nullptr, &ctx));
    if (ok) {
        D3D11_TEXTURE2D_DESC td{};
        td.Width = 2048, td.Height = 1024, td.MipLevels = 1, td.ArraySize = 1;
        td.Format = DXGI_FORMAT_BC7_UNORM, td.SampleDesc.Count = 1, td.Usage = D3D11_USAGE_IMMUTABLE, td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        D3D11_SUBRESOURCE_DATA init{bc7.data(), 512 * 16, 0};
        ok = SUCCEEDED(dev->CreateTexture2D(&td, &init, &src)) && SUCCEEDED(dev->CreateShaderResourceView(src, nullptr, &srv));
    }
    if (ok) {
        D3D11_TEXTURE2D_DESC rd{};
        rd.Width = 2048, rd.Height = 1024, rd.MipLevels = 1, rd.ArraySize = 1;
        rd.Format = DXGI_FORMAT_R8G8B8A8_UNORM, rd.SampleDesc.Count = 1, rd.Usage = D3D11_USAGE_DEFAULT, rd.BindFlags = D3D11_BIND_RENDER_TARGET;
        ok = SUCCEEDED(dev->CreateTexture2D(&rd, nullptr, &rt)) && SUCCEEDED(dev->CreateRenderTargetView(rt, nullptr, &rtv));
    }
    if (ok) {
        D3D11_TEXTURE2D_DESC sd{};
        sd.Width = 2048, sd.Height = 1024, sd.MipLevels = 1, sd.ArraySize = 1;
        sd.Format = DXGI_FORMAT_R8G8B8A8_UNORM, sd.SampleDesc.Count = 1, sd.Usage = D3D11_USAGE_STAGING, sd.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        ok = SUCCEEDED(dev->CreateTexture2D(&sd, nullptr, &stg));
    }
    if (ok) {
        ok = SUCCEEDED(compile_fn(VS_SRC, std::strlen(VS_SRC), nullptr, nullptr, nullptr, "main", "vs_4_0", 0, 0, &vsb, nullptr))
            && SUCCEEDED(compile_fn(PS_SRC, std::strlen(PS_SRC), nullptr, nullptr, nullptr, "main", "ps_4_0", 0, 0, &psb, nullptr))
            && SUCCEEDED(dev->CreateVertexShader(vsb->GetBufferPointer(), vsb->GetBufferSize(), nullptr, &vs))
            && SUCCEEDED(dev->CreatePixelShader(psb->GetBufferPointer(), psb->GetBufferSize(), nullptr, &ps));
    }
    if (ok) {
        D3D11_VIEWPORT vp{0.0f, 0.0f, 2048.0f, 1024.0f, 0.0f, 1.0f};
        ctx->RSSetViewports(1, &vp);
        ctx->OMSetRenderTargets(1, &rtv, nullptr);
        ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        ctx->VSSetShader(vs, nullptr, 0);
        ctx->PSSetShader(ps, nullptr, 0);
        ctx->PSSetShaderResources(0, 1, &srv);
        ctx->Draw(3, 0);
        ctx->CopyResource(stg, rt);
        D3D11_MAPPED_SUBRESOURCE map{};
        if (SUCCEEDED(ctx->Map(stg, 0, D3D11_MAP_READ, 0, &map))) {
            page::g_palms.resize(2048u * 1024u);
            for (int y = 0; y < 1024; y++)
                std::memcpy(page::g_palms.data() + static_cast<size_t>(y) * 2048u, static_cast<const uint8_t*>(map.pData) + static_cast<size_t>(y) * map.RowPitch, 2048u * 4u);
            ctx->Unmap(stg, 0);
            page::g_palms_w = 2048, page::g_palms_h = 1024;
            log_line("[BC] pause page: loaded game's settings palms (2048x1024) in " + std::to_string(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - from).count()) + " ms");
        }
    }
    if (ps) ps->Release();
    if (vs) vs->Release();
    if (psb) psb->Release();
    if (vsb) vsb->Release();
    if (rtv) rtv->Release();
    if (srv) srv->Release();
    if (stg) stg->Release();
    if (rt) rt->Release();
    if (src) src->Release();
    if (ctx) ctx->Release();
    if (dev) dev->Release();
    FreeLibrary(comp_dll);
    FreeLibrary(d3d11_dll);
}

static LRESULT CALLBACK msg_filter(int code, WPARAM wp, LPARAM lp)
{
    if (code == HC_ACTION && wp == PM_REMOVE && g_block_input.load(std::memory_order_relaxed)) {
        auto* const m = reinterpret_cast<MSG*>(lp);
        if (m && ((m->message >= WM_MOUSEFIRST && m->message <= WM_MOUSELAST) || (m->message >= WM_NCMOUSEMOVE && m->message <= WM_NCMBUTTONDBLCLK)
            || (m->message >= WM_KEYFIRST && m->message <= WM_KEYLAST) || m->message == WM_INPUT))
            m->message = WM_NULL;
    }
    return CallNextHookEx(nullptr, code, wp, lp);
}

static HWND game_window()
{
    struct Find { DWORD pid; HWND skip; HWND best = nullptr; } f{GetCurrentProcessId(), popup::g_hwnd.load(std::memory_order_relaxed)};
    EnumWindows([](HWND hw, LPARAM lp) -> BOOL {
        auto* const st = reinterpret_cast<Find*>(lp);
        if (hw == st->skip)
            return TRUE;
        DWORD pid = 0;
        GetWindowThreadProcessId(hw, &pid);
        if (pid != st->pid || !IsWindowVisible(hw) || GetWindow(hw, GW_OWNER) != nullptr)
            return TRUE;
        RECT r{};
        if (GetClientRect(hw, &r) && (r.right - r.left) >= 320 && (r.bottom - r.top) >= 200) {
            st->best = hw;
            return FALSE;
        }
        return TRUE;
    }, reinterpret_cast<LPARAM>(&f));
    return f.best ? f.best : GetForegroundWindow();
}

static bool client_screen_rect(HWND hw, RECT& out)
{
    RECT cr{};
    if (!hw || !GetClientRect(hw, &cr) || (cr.right - cr.left) < 320 || (cr.bottom - cr.top) < 200)
        return false;
    POINT tl{cr.left, cr.top}, br{cr.right, cr.bottom};
    if (!ClientToScreen(hw, &tl) || !ClientToScreen(hw, &br))
        return false;
    out = {tl.x, tl.y, br.x, br.y};
    return true;
}

static void capture_input(bool on)
{
    g_block_input.store(on, std::memory_order_relaxed);
    if (const HMODULE core = GetModuleHandleA("vise_core.dll")) {
        if (const auto cap = reinterpret_cast<void(VISE_CALL*)(int32_t)>(reinterpret_cast<void*>(GetProcAddress(core, "vise_core_set_input_capture"))))
            cap(on ? 1 : 0);
        if (const auto open = reinterpret_cast<void(VISE_CALL*)(int32_t)>(reinterpret_cast<void*>(GetProcAddress(core, "vise_core_set_menu_open"))))
            open(on ? 1 : 0);
    }
    if (on && !g_msg_hook) {
        if (const HWND hw = game_window())
            if (const DWORD tid = GetWindowThreadProcessId(hw, nullptr))
                g_msg_hook = SetWindowsHookExW(WH_GETMESSAGE, msg_filter, nullptr, tid);
    } else if (!on && g_msg_hook) {
        UnhookWindowsHookEx(g_msg_hook);
        g_msg_hook = nullptr;
    }
}

static bool ready() { return font::g_state == 2; }

static int32_t VISE_CALL on_select(void*, vise_handle_t entry)
{
    {
    const std::lock_guard<std::mutex> lock(g_lock);
    if (!g_given || !ready() || g_open)
        return 1;
    page::g_font = font::g_use;
    g_page.before = ~0u, g_page.wants_out = false, g_page.done_all = true;
    g_page.show(0);
    g_open = true, g_closing = false, g_last = std::chrono::steady_clock::now();
    }
    capture_input(true);
    g_api->set_pause_page_active(g_api->ctx, entry, 1);
    log_line("[BC] pause page: open");
    return 1; // not the settings of the game, whose row this one is made from
}
static int32_t VISE_CALL on_command(void*, vise_handle_t, const vise_pause_command_v1*) { return 1; } // the menu behind it stays as it is

static page::Input read_input()
{
    vise::luau::request_pad_polling();
    vise::luau::poll_pad_backend(); // no tick does it now
    page::Input in;
    for (const char* p : PADS)
        if (host::pad_down(p) && in.pad.empty())
            in.pad = p;
    in.key = host::pressed_key();
    const double x = host::pad_axis("LX"), y = host::pad_axis("LY");
    const auto key = [](const char* k) { return host::key_down(k); };
    const auto is = [&](page::Press what, bool down) { in.held |= down ? what : 0; };
    is(page::UP, host::pad_down("DPAD_UP") || y > 0.6 || key("UP")), is(page::DOWN, host::pad_down("DPAD_DOWN") || y < -0.6 || key("DOWN"));
    is(page::LEFT, host::pad_down("DPAD_LEFT") || x < -0.6 || key("LEFT")), is(page::RIGHT, host::pad_down("DPAD_RIGHT") || x > 0.6 || key("RIGHT"));
    is(page::ACCEPT, host::pad_down("CROSS") || key("ENTER")), is(page::BACK, host::pad_down("CIRCLE") || host::pad_down("START") || key("ESCAPE") || key("BACKSPACE"));
    is(page::ONE, host::pad_down("SQUARE") || key("X")), is(page::ALL, host::pad_down("TRIANGLE") || key("F"));
    is(page::PREVIOUS, host::pad_down("LB") || key("Q")), is(page::NEXT, host::pad_down("RB") || key("E"));
    return in;
}

static void clear_tiles(const vise_draw_api_v1* draw)
{
    for (const uint32_t t : g_tiles)
        if (t && draw->destroy_canvas)
            draw->destroy_canvas(draw->ctx, t);
    g_tiles.clear();
    g_now = {}, g_back = {};
}

// True when the menu gets the buttons back: told to VISE without the lock, as it has one of its own.
static bool draw_page(const vise_draw_api_v1* draw)
{
    try {
        const std::lock_guard<std::mutex> lock(g_lock);
        if (!g_open) {
            if (popup::g_visible.load(std::memory_order_relaxed))
                popup::hide();
            if (!g_tiles.empty())
                clear_tiles(draw);
            return false;
        }
        if (!host::in_front()) {
            if (popup::g_visible.load(std::memory_order_relaxed))
                popup::hide();
            g_last = std::chrono::steady_clock::now();
            return false;
        }
        const auto at = std::chrono::steady_clock::now();
        const double dt = std::min(0.1, std::chrono::duration<double>(at - g_last).count());
        g_last = at;
        const page::Input in = read_input();
        if (g_closing) { // the menu gets the buttons back once they are up: else it would close as well
            g_shut_for = in.held ? 0 : g_shut_for + dt;
            if (g_shut_for > 0.15) {
                g_open = false;
                if (popup::g_visible.load(std::memory_order_relaxed))
                    popup::hide();
                log_line("[BC] pause page: closed, " + std::to_string(g_events.size()) + " changes");
                return true;
            }
            return false;
        }
        g_page.step(dt, in);
        for (page::Event& e : g_page.events) {
            g_events.erase(std::remove_if(g_events.begin(), g_events.end(), [&](const page::Event& old) { return old.id == e.id && old.kind == e.kind; }), g_events.end());
            g_events.push_back(e);
        }
        g_page.events.clear();
        if (g_page.wants_out) {
            g_closing = true, g_shut_for = 0;
            return false;
        }
        const bool can_canvas = !g_use_popup && draw && draw->size >= offsetof(vise_draw_api_v1, destroy_canvas) + sizeof(void*) && draw->create_canvas && draw->update_canvas && draw->draw_canvas;
        if (can_canvas) {
            // the picture: in the size of the screen, or as much of it as fits in VISE's 16 pieces
            const double shrink = std::max({1.0, draw->viewport_width / 4096.0, draw->viewport_height / 3072.0});
            const int w = static_cast<int>(draw->viewport_width / shrink), h = static_cast<int>(draw->viewport_height / shrink);
            if (w < 320 || h < 200)
                return false;
            const int across = (w + TILE - 1) / TILE, down = (h + TILE - 1) / TILE;
            if (g_now.w != w || g_now.h != h || g_tiles.empty()) {
                const auto from = std::chrono::steady_clock::now();
                clear_tiles(draw);
                for (int i = 0; i < across * down; i++)
                    g_tiles.push_back(draw->create_canvas(draw->ctx, static_cast<uint32_t>(std::min(TILE, w - i % across * TILE)), static_cast<uint32_t>(std::min(TILE, h - i / across * TILE))));
                if (std::count(g_tiles.begin(), g_tiles.end(), 0u)) {
                    clear_tiles(draw);
                    g_use_popup = true;
                    log_line("[BC] pause page: frame-gen window mode (1:1 renderer)");
                } else {
                    load_game_palms();
                    g_back.w = w, g_back.h = h, g_back.k = h / 1080.0, g_back.px.assign(static_cast<size_t>(w) * static_cast<size_t>(h), 0);
                    page::backdrop(g_back);
                    g_now = g_back;
                    g_page.changed = true;
                    log_line("[BC] pause page: " + std::to_string(w) + "x" + std::to_string(h) + ", made in " + std::to_string(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - from).count()) + " ms");
                }
            }
            if (!g_use_popup) {
                if (g_page.changed) {
                    g_page.changed = false;
                    g_page.draw(g_now, g_back);
                    for (int i = 0; i < across * down; i++) {
                        const int x = i % across * TILE, y = i / across * TILE;
                        const size_t row = static_cast<size_t>(w) * 4, from = (static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)) * 4, high = static_cast<size_t>(std::min(TILE, h - y));
                        draw->update_canvas(draw->ctx, g_tiles[static_cast<size_t>(i)], reinterpret_cast<const uint8_t*>(g_now.px.data()) + from, row * (high - 1) + static_cast<size_t>(std::min(TILE, w - x)) * 4, static_cast<uint32_t>(row));
                    }
                }
                for (int i = 0; i < across * down; i++) {
                    const int x = i % across * TILE, y = i / across * TILE;
                    draw->draw_canvas(draw->ctx, g_tiles[static_cast<size_t>(i)], static_cast<float>(x * shrink), static_cast<float>(y * shrink), static_cast<float>(std::min(TILE, w - x) * shrink), static_cast<float>(std::min(TILE, h - y) * shrink), 1, 1, 1, 1);
                }
                return false;
            }
        } else if (!g_use_popup) {
            g_use_popup = true;
            log_line("[BC] pause page: frame-gen window mode (1:1 renderer)");
        }

        // Frame-gen window path: render the exact same 1:1 pause_page.hpp picture into our borderless Win32 window.
        RECT rc{};
        if (!client_screen_rect(game_window(), rc)) {
            if (!draw || draw->viewport_width < 320 || draw->viewport_height < 200)
                return false;
            rc = {0, 0, static_cast<LONG>(draw->viewport_width), static_cast<LONG>(draw->viewport_height)};
        }
        const int rw = rc.right - rc.left, rh = rc.bottom - rc.top;
        const double shrink = std::max({1.0, rw / 2560.0, rh / 1440.0});
        const int w = static_cast<int>(rw / shrink), h = static_cast<int>(rh / shrink);
        if (w < 320 || h < 200)
            return false;
        if (g_now.w != w || g_now.h != h) {
            const auto from = std::chrono::steady_clock::now();
            load_game_palms();
            g_back.w = w, g_back.h = h, g_back.k = h / 1080.0, g_back.px.assign(static_cast<size_t>(w) * static_cast<size_t>(h), 0);
            page::backdrop(g_back);
            g_now = g_back;
            g_page.changed = true;
            log_line("[BC] pause page (window): " + std::to_string(w) + "x" + std::to_string(h) + ", made in " + std::to_string(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - from).count()) + " ms");
        }
        static RECT last_rc{0, 0, 0, 0};
        const bool rect_moved = rc.left != last_rc.left || rc.top != last_rc.top || rc.right != last_rc.right || rc.bottom != last_rc.bottom;
        if (g_page.changed) {
            g_page.changed = false;
            g_page.draw(g_now, g_back);
            last_rc = rc;
            popup::present(g_now, rc, true);
        } else if (!popup::g_visible.load(std::memory_order_relaxed) || rect_moved) {
            last_rc = rc;
            popup::present(g_now, rc, false);
        }
        return false;
    } catch (...) {
        g_open = false;
        popup::hide();
        return true;
    }
}
static void VISE_CALL on_draw(void*, const vise_draw_api_v1* draw)
{
    if (draw_page(draw)) {
        capture_input(false);
        g_api->set_pause_page_active(g_api->ctx, g_row, 0);
    }
}

// Once the font is there. What VISE doesn't have leaves everything in its own menu, as before.
static std::string add()
{
    if (g_in_menu)
        return "";
    int32_t rows = 0, overlay = 0;
    if (g_api->abi_minor < 10 || g_api->size < offsetof(vise_host_api_v1, set_pause_page_active) + sizeof(void*)
        || g_api->query_capability(g_api->ctx, view_of("pause_menu"), &rows) != VISE_OK || !rows || g_api->query_capability(g_api->ctx, view_of("overlay_draw"), &overlay) != VISE_OK || !overlay)
        return "this VISE has no rows for the pause menu, or draws nothing";
    static const std::string label = "Better Crims";
    vise_pause_entry_desc_v1 row{};
    row.size = sizeof row, row.flags = VISE_PAUSE_ENTRY_FLAG_TOP_LEVEL, row.label = view_of(label), row.on_select = on_select, row.on_command = on_command;
    row.icon_kind = VISE_PAUSE_ICON_STOCK, row.icon_index = 5;
    if (!g_drawing && g_api->register_hud(g_api->ctx, on_draw, nullptr, &g_hud) != VISE_OK)
        return "VISE draws nothing";
    g_drawing = true;
    if (const vise_status_t status = g_api->register_pause_entry(g_api->ctx, &row, &g_row); status != VISE_OK)
        return "VISE did not take the row (" + std::to_string(static_cast<int>(status)) + ")";
    g_in_menu = true;
    return "in the pause menu";
}

static void stop()
{
    capture_input(false);
    popup::shutdown();
    if (g_in_menu)
        g_api->unregister_pause_entry(g_api->ctx, g_row);
    if (g_drawing)
        g_api->unregister_hud(g_api->ctx, g_hud);
    g_in_menu = g_drawing = false;
}
} // namespace pause

void host::page_give(std::vector<page::Tab> tabs, bool xbox, bool keys)
{
    const std::lock_guard<std::mutex> lock(pause::g_lock);
    if (pause::g_open || !pause::g_events.empty())
        return; // it is being changed there
    pause::g_page.tabs = std::move(tabs), pause::g_page.xbox = xbox, pause::g_page.keys = keys, pause::g_given = true;
}
std::vector<page::Event> host::page_events()
{
    const std::lock_guard<std::mutex> lock(pause::g_lock);
    return std::exchange(pause::g_events, {});
}

// the plugin --------------------------------------------------------------------------------------

static void VISE_CALL on_tick(void*, double dt)
{
    try {
        vise_target_image_info_v1 image{};
        image.size = sizeof image;
        static bool told = false;
        if (!told && g_api->target_image(g_api->ctx, &image) == VISE_OK) {
            told = true;
            vise::luau::set_pad_game_image_base(image.base_address);
        }
        vise::luau::request_pad_polling();
        vise::luau::poll_pad_backend();
        mod_tick(dt);
        partner_memory::keep_up(g_api, g_folder, host::get("together"), host::available(), dt);
        static double clock = 0;
        clock += dt;
        if (font::g_state == 0 && clock >= 6)
            font::start();
        static bool added = false;
        if (font::g_state == 2 && !added)
            added = true, log_line("[BC] pause page: " + pause::add());
        if (const std::string news = font::news(); !news.empty())
            log_line("[BC] font: " + news);
    } catch (const std::exception& e) {
        log_line(std::string("[BC] stopped: ") + e.what(), VISE_LOG_ERROR);
        g_api->unregister_tick(g_api->ctx, g_tick);
    }
}

static bool there(const std::string& file) { return GetFileAttributesA(file.c_str()) != INVALID_FILE_ATTRIBUTES; }

VISE_PLUGIN_ENTRY(const vise_host_api_v1* host, vise_plugin_info_v1* info)
{
    if (!host || !info)
        return VISE_ERR_ABI_MISMATCH;
    HMODULE self = nullptr;
    char path[MAX_PATH];
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCSTR>(&g_api), &self);
    const DWORD n = GetModuleFileNameA(self, path, sizeof path);
    if (n == 0 || n >= sizeof path)
        return VISE_ERR_INTERNAL;
    g_folder = path;
    g_folder.resize(g_folder.find_last_of('\\') + 1);
    // With enable_plugin_watch, VISE runs a copy from a folder of its own. The settings stay next to the plugin.
    const std::string copies = "\\.vise-hot\\";
    if (g_folder.size() > copies.size() && g_folder.compare(g_folder.size() - copies.size(), copies.size(), copies) == 0)
        g_folder.resize(g_folder.size() - copies.size() + 1);
    journal::open();
    char game[MAX_PATH] = {};
    GetModuleFileNameA(nullptr, game, sizeof game - 1);
    const char* const exe = std::strrchr(game, '\\'); // only its name: the folder can have yours in it
    SYSTEMTIME t;
    GetLocalTime(&t);
    journal::line(fmt("Better Crims %s, %04d-%02d-%02d, in %s, VISE ABI %u.%u", VERSION, t.wYear, t.wMonth, t.wDay, exe ? exe + 1 : game, static_cast<unsigned>(host->abi_major), static_cast<unsigned>(host->abi_minor)));
    if (host->abi_major != VISE_ABI_MAJOR || host->abi_minor < 2 || host->size < offsetof(vise_host_api_v1, target_image) + sizeof(void*)) {
        journal::line(fmt("not started: this VISE does not fit, the mod needs ABI %u.2 or a newer %u", static_cast<unsigned>(VISE_ABI_MAJOR), static_cast<unsigned>(VISE_ABI_MAJOR)), VISE_LOG_ERROR);
        journal::close();
        return VISE_ERR_ABI_MISMATCH;
    }
    static const std::string name = "Better Crims", version = VERSION, author = "OhHim";
    info->size = sizeof *info;
    info->abi_major = VISE_ABI_MAJOR;
    info->abi_minor = 2; // nothing newer is used
    info->name = view_of(name), info->version = view_of(version), info->author = view_of(author);
    g_api = host;
    std::string able;
    for (const char* what : {"natives", "hooks", "pause_menu", "overlay_draw"}) {
        int32_t yes = 0;
        able += std::string(able.empty() ? "" : ", ") + what + (g_api->query_capability(g_api->ctx, {what, std::strlen(what)}, &yes) == VISE_OK && yes ? " yes" : " no");
    }
    journal::line("VISE has: " + able);
    // The test version was a script. Both at once would do everything twice.
    if (there(g_folder + "..\\scripts\\BetterCrims.luau")) {
        g_idle = true;
        log_line("[BC] Better Crims does nothing: remove scripts\\BetterCrims.luau, it is the old version of this plugin", VISE_LOG_WARN);
        return VISE_OK;
    }
    if (!host::load(host::settings_file()) && host::load(g_folder + "..\\scripts\\.data\\BetterCrims.json"))
        host::save(); // the settings of the script
    g_quiet = !host::get("debugging");
    patch::g_tiles.want = host::get("bottom_first");
    patch::g_hats.want = host::get("masks");
    if (GetModuleHandleA("better_crims_tiles.asi"))
        log_line("[BC] tiles: remove plugins\\better_crims_tiles.asi, its work is done here now", VISE_LOG_WARN);
    else
        patch::g_worker = std::thread(patch::work);
    mod_start();
    partner_memory::keep_up(host, g_folder, host::get("together"), false, 0); // before the first save is loaded
    return host->register_tick(host->ctx, on_tick, nullptr, &g_tick);
}

VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1* host)
{
    if (g_idle) {
        journal::close();
        return;
    }
    host->unregister_tick(host->ctx, g_tick);
    partner_memory::stop();
    if (host::g_menu)
        host::g_menu->unregister_submenu(host::g_page_handle);
    host::lens::stop();
    host::g_sony.stop();
    host::smash::stop();
    host::picture::stop();
    pause::stop();
    vise::luau::shutdown_pad_backend(); // since VISE 1.2.5 it has threads of its own: without this a hot reload can crash
    font::stop();
    patch::g_stop = true;
    if (patch::g_worker.joinable())
        patch::g_worker.join();
    journal::line("stopped");
    journal::close();
    g_api = nullptr;
}
