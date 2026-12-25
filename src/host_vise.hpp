// Connects the mod to VISE: game calls, settings, controller, menu, drawing, and two small changes to scripts of the game.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <atomic>
#include <mutex>
#include <thread>
#include <unordered_map>

#include <vise.h>
#include <vise/game_ui.hpp>
#include "../vise/input_pad.hpp"

static const vise_host_api_v1* g_api;
static vise_handle_t g_tick;
static std::string g_folder; // where this plugin is, with a \ at the end
static bool g_idle = false; // the old script is still there

static vise_str_view_t view_of(const std::string& s) { return {s.data(), s.size()}; }
static void log_line(const std::string& line, vise_log_level_t level = VISE_LOG_INFO) { if (g_api) g_api->log(g_api->ctx, level, view_of(line)); }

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
bool available()
{
    int32_t yes = 0;
    return g_api->query_capability(g_api->ctx, view_of("natives"), &yes) == VISE_OK && yes;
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
bool write(u64 at, const void* from, size_t size) // false when it can't be written
{
    SIZE_T done = 0;
    return at >= 0x10000 && WriteProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(at), from, size, &done) && done == size;
}
void log(const std::string& line) { log_line(line); }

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
    invoke(0x5649534553554231ull, args, 2, out, why); // VISE's own subtitle call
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
    put(key, value ? "true" : "false");
}
void remove(const std::string& key) { if (g_settings.erase(key)) save(); }

bool key_down(const char* name)
{
    static const std::map<std::string, int> KEY_CODES = {{"LEFT", VK_LEFT}, {"F7", VK_F7}, {"TAB", VK_TAB}, {"SPACE", VK_SPACE}, {"SHIFT", VK_SHIFT}, {"MOUSE1", VK_LBUTTON}, {"MOUSE2", VK_RBUTTON}};
    DWORD process = 0;
    const HWND window = GetForegroundWindow();
    if (!window || !GetWindowThreadProcessId(window, &process) || process != GetCurrentProcessId())
        return false;
    const auto code = KEY_CODES.find(name);
    return (GetAsyncKeyState(code != KEY_CODES.end() ? code->second : name[0]) & 0x8000) != 0;
}
bool pad_down(const char* name) { return (vise::luau::current_pad_state().buttons & vise::luau::resolve_pad_button(name)) != 0; }
double pad_axis(const char* name) { const int axis = vise::luau::resolve_pad_axis(name); return axis < 0 ? 0 : vise::luau::current_pad_state().axes[static_cast<size_t>(axis)]; }
std::string pad_type() { return std::string(vise::luau::current_pad_type()); }
std::string pad_about() { return std::string(vise::luau::current_pad_backend()) + ", " + std::string(vise::luau::current_pad_name()); }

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

bool slowest(std::string&) { return false; } // that list is of Luau scripts

// The page in VISE's mods menu. Its functions are the first ones of vise-menu's own table (menu extension ABI 1.0).
struct MenuTable {
    u32 size;
    uint16_t abi_major, abi_minor;
    vise_status_t(VISE_CALL* register_submenu)(const char*, const char*, const char*, u64*);
    vise_status_t(VISE_CALL* unregister_submenu)(u64);
    vise_status_t(VISE_CALL* register_action)(const char*, const char*, const char*, void(VISE_CALL*)(void*), void*, u64*);
    vise_status_t(VISE_CALL* register_toggle)(const char*, const char*, const char*, int32_t, void(VISE_CALL*)(void*, int32_t), void*, u64*);
};
struct Item { std::string id, label, about; bool toggle, value; };
static std::string g_page[3];
static std::deque<Item> g_items; // the menu keeps their addresses
static const MenuTable* g_menu;
static u64 g_page_handle;
static bool g_menu_done;
static std::mutex g_presses_lock;
static std::vector<std::pair<std::string, bool>> g_presses; // the menu runs on another thread

static void press(void* item, bool value)
{
    const std::lock_guard<std::mutex> lock(g_presses_lock);
    g_presses.emplace_back(static_cast<Item*>(item)->id, value);
}
static void VISE_CALL on_action(void* item) { press(item, true); }
static void VISE_CALL on_toggle(void* item, int32_t value) { press(item, value != 0); }

void menu_begin(const char* id, const char* title, const char* about) { g_page[0] = id, g_page[1] = title, g_page[2] = about; }
void menu_toggle(const char* id, const char* label, const char* about, bool value) { g_items.push_back({id, label, about, true, value}); }
void menu_action(const char* id, const char* label, const char* about) { g_items.push_back({id, label, about, false, false}); }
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
    if (menu->abi_major != 1 || menu->size < sizeof(MenuTable) || menu->register_submenu(page, g_page[1].c_str(), g_page[2].c_str(), &g_page_handle) != VISE_OK) {
        log_line("[BC] menu: VISE did not take the page", VISE_LOG_WARN);
        return;
    }
    g_menu = menu;
    for (Item& i : g_items) {
        u64 handle = 0;
        const vise_status_t status = i.toggle ? menu->register_toggle(page, i.label.c_str(), i.about.c_str(), i.value, on_toggle, &i, &handle)
                                              : menu->register_action(page, i.label.c_str(), i.about.c_str(), on_action, &i, &handle);
        if (status != VISE_OK)
            log_line("[BC] menu: '" + i.label + "' was not taken", VISE_LOG_WARN);
    }
    log_line("[BC] menu: ready");
}

void menu_poll()
{
    if (!g_menu_done && S.clock > 1)
        add_menu();
    std::vector<std::pair<std::string, bool>> presses;
    {
        const std::lock_guard<std::mutex> lock(g_presses_lock);
        presses.swap(g_presses);
    }
    for (const auto& [id, value] : presses)
        menu_event(id, value);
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
    } catch (const std::exception& e) {
        log_line(std::string("[BC] stopped: ") + e.what(), VISE_LOG_ERROR);
        g_api->unregister_tick(g_api->ctx, g_tick);
    }
}

static bool there(const std::string& file) { return GetFileAttributesA(file.c_str()) != INVALID_FILE_ATTRIBUTES; }

VISE_PLUGIN_ENTRY(const vise_host_api_v1* host, vise_plugin_info_v1* info)
{
    if (!host || !info || host->abi_major != VISE_ABI_MAJOR)
        return VISE_ERR_ABI_MISMATCH;
    if (host->abi_minor < 2 || host->size < offsetof(vise_host_api_v1, target_image) + sizeof(void*))
        return VISE_ERR_ABI_MISMATCH;
    static const std::string name = "Better Crims", version = VERSION, author = "OhHim";
    info->size = sizeof *info;
    info->abi_major = VISE_ABI_MAJOR;
    info->abi_minor = 2; // nothing newer is used
    info->name = view_of(name), info->version = view_of(version), info->author = view_of(author);
    g_api = host;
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
    // The test version was a script. Both at once would do everything twice.
    if (there(g_folder + "..\\scripts\\BetterCrims.luau")) {
        g_idle = true;
        log_line("[BC] Better Crims does nothing: remove scripts\\BetterCrims.luau, it is the old version of this plugin", VISE_LOG_WARN);
        return VISE_OK;
    }
    if (!host::load(host::settings_file()) && host::load(g_folder + "..\\scripts\\.data\\BetterCrims.json"))
        host::save(); // the settings of the script
    patch::g_tiles.want = host::get("bottom_first");
    patch::g_hats.want = host::get("masks");
    if (GetModuleHandleA("better_crims_tiles.asi"))
        log_line("[BC] tiles: remove plugins\\better_crims_tiles.asi, its work is done here now", VISE_LOG_WARN);
    else
        patch::g_worker = std::thread(patch::work);
    mod_start();
    return host->register_tick(host->ctx, on_tick, nullptr, &g_tick);
}

VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1* host)
{
    if (g_idle)
        return;
    host->unregister_tick(host->ctx, g_tick);
    if (host::g_menu)
        host::g_menu->unregister_submenu(host::g_page_handle);
    patch::g_stop = true;
    if (patch::g_worker.joinable())
        patch::g_worker.join();
    g_api = nullptr;
}
