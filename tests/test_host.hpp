#include "../src/picture_clock.hpp"
#include "../src/sony_pad.hpp"
// Connects the mod to the pretend game in tests/mod_checks.luau (Luau), so the checks run the same code as the plugin.
#include "lua.h"
#include "lualib.h"
#include "luacode.h"
#include <chrono>
#include <fstream>
#include <iostream>
#include <sstream>
#include <unordered_map>

static lua_State* L;

// The pretend game uses words where the game has numbers (outfit items, looks, joaat): each word gets a number of its own.
static std::unordered_map<std::string, u64> g_number;
static std::unordered_map<u64, std::string> g_word;
static u64 number_of(const std::string& word, u64 from)
{
    auto [at, fresh] = g_number.try_emplace(word, from + g_number.size() + 1);
    if (fresh) g_word[at->second] = word;
    return at->second;
}

static std::string error_text() { std::string s = lua_tostring(L, -1) ? lua_tostring(L, -1) : "?"; lua_pop(L, 1); return s; }
static void field(std::initializer_list<const char*> path)
{
    lua_getglobal(L, "vise");
    for (const char* p : path) { lua_getfield(L, -1, p); lua_remove(L, -2); }
}
static void run_lua(int args, int results) { if (lua_pcall(L, args, results, 0)) luaL_errorL(L, "%s", error_text().c_str()); }

namespace host {
bool available() { field({"native", "available"}); run_lua(0, 1); const bool yes = lua_toboolean(L, -1); lua_pop(L, 1); return yes; }

bool call(const char* name, const char* sig, const Arg* args, size_t n, Ret& out, std::string& why)
{
    std::vector<std::string> types;
    const std::string all = sig, returns = all.substr(all.find("->") + 2);
    std::stringstream in(all.substr(0, all.find("->")));
    for (std::string t; std::getline(in, t, ',');) types.push_back(t);
    if (types.size() != n) { std::cerr << "argument count of " << name << "\n"; std::exit(3); }
    const int top = lua_gettop(L);
    std::vector<std::pair<int, size_t>> buffers;
    lua_newtable(L); // keeps the buffers
    const int keep = lua_gettop(L);
    field({"native", "call"});
    lua_pushstring(L, name);
    lua_pushstring(L, sig);
    for (size_t i = 0; i < n; i++) {
        const Arg& a = args[i];
        const std::string& t = types[i];
        const Arg::Kind want = t == "h" || t == "v3" ? Arg::Entity : t == "buf" ? Arg::Memory : t == "f32" ? Arg::Real : Arg::Num;
        if (a.kind != want) { std::cerr << "argument " << i + 1 << " of " << name << " is not a " << t << "\n"; std::exit(3); }
        if (t == "h" || t == "v3") {
            const Handle h{a.a, a.b};
            if (a.b == ~0ull) lua_pushstring(L, g_word[a.a].c_str());
            else lua_pushlstring(L, reinterpret_cast<const char*>(&h), 16);
        } else if (t == "buf") {
            const bool object = std::strstr(name, "TASK_FOLLOW_NAV_MESH_TO_COORD") || std::strstr(name, "PLAY_ENTITY_SCRIPTED_ANIM");
            if (object && (a.a & 15) != 8) { std::cerr << name << ": the data behind the head isn't on a multiple of 16, the game crashes\n"; std::exit(3); }
            void* b = lua_newbuffer(L, a.size);
            std::memcpy(b, reinterpret_cast<void*>(a.a), a.size);
            lua_pushvalue(L, -1);
            lua_rawseti(L, keep, static_cast<int>(i) + 1);
        } else if (t == "b") lua_pushboolean(L, a.a != 0);
        else if (t == "f32") lua_pushnumber(L, a.f);
        else if (t == "i32") lua_pushnumber(L, static_cast<int32_t>(static_cast<u32>(a.a)));
        else if (g_word.count(a.a) && (t == "u64" || !std::strncmp(name, "PAD::", 5))) lua_pushstring(L, g_word[a.a].c_str());
        else lua_pushnumber(L, static_cast<double>(static_cast<u32>(a.a)));
    }
    const int nret = returns == "v3" ? 3 : returns == "i32,h" ? 2 : 1;
    const bool fine = lua_pcall(L, static_cast<int>(n) + 2, nret, 0) == 0;
    if (!fine) {
        why = lua_tostring(L, -1) ? lua_tostring(L, -1) : "?";
        // a check inside the pretend game (assert) is a mistake of the mod, "boom" is a game function that fails
        if (why.find("boom") == std::string::npos) { std::cerr << "FAILED inside " << name << ": " << why << "\n"; std::exit(3); }
    } else {
        for (size_t i = 0; i < n; i++) {
            if (types[i] != "buf") continue;
            lua_rawgeti(L, keep, static_cast<int>(i) + 1);
            size_t size = 0;
            std::memcpy(reinterpret_cast<void*>(args[i].a), lua_tobuffer(L, -1, &size), args[i].size);
            lua_pop(L, 1);
        }
        if (returns == "v3") {
            const float v[4] = {float(lua_tonumber(L, -3)), float(lua_tonumber(L, -2)), float(lua_tonumber(L, -1)), 0};
            std::memcpy(out.r, v, 16);
        } else if (returns == "i32,h") {
            out.r[0] = static_cast<u32>(static_cast<int64_t>(lua_tonumber(L, -2)));
            size_t size = 0;
            const char* s = lua_tolstring(L, -1, &size);
            if (size == 16) std::memcpy(out.r + 1, s, 16);
        } else if (returns == "h") {
            size_t size = 0;
            const char* s = lua_tolstring(L, -1, &size);
            if (size == 16) std::memcpy(out.r, s, 16);
            else out.r[0] = number_of(std::string(s, size), 0xF000000000ull), out.r[1] = ~0ull;
        } else if (returns == "u64") {
            const std::string s = lua_tostring(L, -1);
            out.r[0] = s.size() == 18 && s[1] == 'x' ? std::strtoull(s.c_str(), nullptr, 16) : number_of(s, 0xF000000000ull);
        } else if (returns == "f32") {
            const float f = float(lua_tonumber(L, -1));
            std::memcpy(out.r, &f, 4);
        } else if (returns == "b") out.r[0] = lua_toboolean(L, -1);
        else if (returns == "u32" && lua_type(L, -1) == LUA_TSTRING && !lua_isnumber(L, -1)) out.r[0] = number_of(lua_tostring(L, -1), 0xF0000000); // a name stands for its hash
        else if (!returns.empty()) out.r[0] = static_cast<u32>(static_cast<int64_t>(lua_tonumber(L, -1)));
    }
    lua_settop(L, top);
    return fine;
}

bool read(u64 at, void* to, size_t size, bool store)
{
    const int top = lua_gettop(L);
    field({"memory", "read"});
    if (store) lua_pushstring(L, fmt("0x%016llX", static_cast<unsigned long long>(at)).c_str());
    else lua_pushnumber(L, static_cast<double>(at));
    lua_pushnumber(L, static_cast<double>(size));
    run_lua(2, 1);
    size_t got = 0;
    const void* b = lua_tobuffer(L, -1, &got);
    if (b) std::memcpy(to, b, size);
    lua_settop(L, top);
    return b != nullptr;
}

bool starts(u64, const char*) { return true; }
bool write(u64 at, const void* from, size_t size)
{
    uint32_t v = 0;
    std::memcpy(&v, from, std::min<size_t>(size, 4));
    field({"memory", "write"}); lua_pushnumber(L, static_cast<double>(at)); size == 12 ? lua_pushlstring(L, static_cast<const char*>(from), 12) : lua_pushnumber(L, v); lua_pushnumber(L, static_cast<double>(size)); run_lua(3, 0);
    return true;
}
u64 run(u64 at, u64 a, u64 b, u64 c, u64 d)
{
    uint32_t v = static_cast<uint32_t>(b);
    if (b >= 0x700000000000)
        std::memcpy(&v, reinterpret_cast<const void*>(b), 4);
    if (a >= 0x700000000000 && (at & 0xFFFFFFF) == ((0x7FFFF4F80000 + 0x526E340) & 0xFFFFFFF)) // who is asked for: the handle itself
        lua_pushlstring(L, reinterpret_cast<const char*>(a), 16), lua_setglobal(L, "WHO_ASKED");
    if (d >= 0x700000000000 && (at & 0xFFFFFFF) == ((0x7FFFF4F80000 + 0x17AC740) & 0xFFFFFFF)) // the same for the thing in a store a prop belongs to
        lua_pushlstring(L, reinterpret_cast<const char*>(d), 16), lua_setglobal(L, "WHOSE");
    field({"memory", "run"}); lua_pushnumber(L, static_cast<double>(at)); lua_pushnumber(L, static_cast<double>(a)); lua_pushnumber(L, v);
    lua_pushnumber(L, static_cast<double>(b)); lua_pushnumber(L, static_cast<double>(c)); run_lua(5, 1);
    const u64 out = static_cast<u64>(lua_tonumber(L, -1));
    lua_pop(L, 1);
    return out;
}
u64 run_colour(u64 at, u64 a, u32 slot, const float* rgba, float, float)
{
    return run(at, a, slot, u64(rgba[0] * 1000) << 40 | u64(rgba[1] * 1000) << 20 | u64(rgba[2] * 1000), 0);
}
u64 run5(u64 at, u64 a, u64 b, u64 c, u64 d, u64 e)
{
    if (e >= 0x700000000000) {
        uint8_t one = 1;
        std::memcpy(reinterpret_cast<void*>(e), &one, 1);
    }
    return run(at, a, b, c, d);
}
void log(const std::string& line) { field({"log"}); lua_pushstring(L, line.c_str()); run_lua(1, 0); }
double seconds() { field({"time", "clock"}); run_lua(0, 1); const double t = lua_tonumber(L, -1); lua_pop(L, 1); return t; }
void subtitle(const std::string& text) { field({"subtitle", "show"}); lua_pushstring(L, text.c_str()); lua_pushnumber(L, 4000); run_lua(2, 0); }
bool mission() { field({"story", "is_mission_active"}); run_lua(0, 1); const bool yes = lua_toboolean(L, -1); lua_pop(L, 1); return yes; }

bool get(const std::string& key, std::string& value)
{
    field({"storage", "get"}); lua_pushstring(L, key.c_str()); run_lua(1, 1);
    const bool is = lua_type(L, -1) == LUA_TSTRING;
    if (is) value = lua_tostring(L, -1);
    lua_pop(L, 1);
    return is;
}
bool get(const std::string& key) { field({"storage", "get"}); lua_pushstring(L, key.c_str()); run_lua(1, 1); const bool yes = lua_isboolean(L, -1) && lua_toboolean(L, -1); lua_pop(L, 1); return yes; }
void set(const std::string& key, const std::string& value) { field({"storage", "set"}); lua_pushstring(L, key.c_str()); lua_pushstring(L, value.c_str()); run_lua(2, 0); }
void set(const std::string& key, bool value) { field({"storage", "set"}); lua_pushstring(L, key.c_str()); lua_pushboolean(L, value); run_lua(2, 0); }
bool save_file(const char*, const std::string& text) { lua_pushstring(L, text.c_str()); lua_setglobal(L, "SAVED_FILE"); return true; }
bool load_file(const char*, std::string&) { return false; }
int remove_all(const std::string& start) { lua_getglobal(L, "REMOVE_ALL"); lua_pushstring(L, start.c_str()); lua_call(L, 1, 1); const int n = static_cast<int>(lua_tointeger(L, -1)); lua_pop(L, 1); return n; }
void remove(const std::string& key) { field({"storage", "remove"}); lua_pushstring(L, key.c_str()); run_lua(1, 0); }

static bool down(const char* what, const char* name) { field({"input", what}); lua_pushstring(L, name); run_lua(1, 1); const bool yes = lua_toboolean(L, -1); lua_pop(L, 1); return yes; }
bool key_down(const char* name) { return down("is_down", name); }
bool pad_down(const char* name) { return down("pad_is_down", name); }
double pad_axis(const char* name) { field({"input", "pad_axis"}); lua_pushstring(L, name); run_lua(1, 1); const double v = lua_tonumber(L, -1); lua_pop(L, 1); return v; }
std::string pad_type() { field({"input", "pad_type"}); run_lua(0, 1); const std::string s = lua_tostring(L, -1); lua_pop(L, 1); return s; }
std::string pad_about() { return "test"; }
static std::string g_kept;
void keep(const std::string& rows) { g_kept = rows; }
std::string kept() { return g_kept; }
u32 joaat(const std::string& text) { return static_cast<u32>(number_of(text, 0xF0000000)); }
bool slowest(std::string& text)
{
    text = "other 25.0 ms (average 1.00), quick 3.0 ms (average 2.00)"; // only VISE's Luau side has this list
    return true;
}

// The menu goes through VISE's own menu_bridge.luau here, see run_tests.py.
static void menu(const char* f, std::initializer_list<const char*> texts, int value = -1)
{
    lua_getglobal(L, "TEST_MENU"); lua_getfield(L, -1, f); lua_remove(L, -2);
    for (const char* t : texts) lua_pushstring(L, t);
    if (value >= 0) lua_pushboolean(L, value);
    run_lua(static_cast<int>(texts.size()) + (value >= 0), 0);
}
void menu_begin(const char* id, const char* title, const char* about) { menu("begin", {id, title, about}); }
void menu_toggle(const char* id, const char* label, const char* about, bool value) { menu("toggle", {id, label, about}, value); }
static bool g_menu_skip_action;
void menu_action(const char* id, const char* label, const char* about) { if (g_menu_skip_action) return; menu("action", {id, label, about}); }
void menu_number(const char*, const char*, const char*, int, int, int) {}
void menu_page(int page) { g_menu_skip_action = page != 0; }
void menu_list(const char*, const char*, const char*, const std::vector<std::string>&, int) {}
void menu_header(const char*) {}
void menu_label(const char* id, const std::string& label) { lua_getglobal(L, "LABELS"); if (lua_istable(L, -1)) { lua_pushstring(L, label.c_str()); lua_setfield(L, -2, id); } lua_pop(L, 1); }
void menu_pick(const char*, int) {}
void menu_go(int page) { lua_pushnumber(L, page); lua_setglobal(L, "PAGE"); }
std::string pressed_key() { for (const char* k : {"LEFT", "W", "A", "S", "D", "F", "G", "V", "Q", "E", "TAB", "SPACE", "SHIFT", "MOUSE1", "MOUSE2", "ESCAPE", "BACKSPACE"}) if (key_down(k)) return k; return ""; }
bool any_key() { return !pressed_key().empty(); }
static double g_number(const char* field) { lua_getglobal(L, field); const double v = lua_tonumber(L, -1); lua_pop(L, 1); return v; }
void menu_show(const char*, bool value) { lua_pushboolean(L, value); lua_setglobal(L, "FOV_SWITCH"); }
std::string fov(double across) { lua_pushnumber(L, across); lua_setglobal(L, "FOV_NOW"); return ""; }
std::string fov_seen() { return ""; }
std::string swings_start() { return ""; }
std::string picture_clock_start() { lua_pushboolean(L, true); lua_setglobal(L, "PICTURE_CLOCK_PLACED"); return ""; }
void picture_clock(bool on) { lua_pushboolean(L, on); lua_setglobal(L, "PICTURE_CLOCK"); }
PictureClock picture_clock_seen() { return {}; }
void swings_for(u64, u32) {}
Swings swings() { return {}; }
std::string together() { return "off"; }
static std::vector<page::Tab> g_pages;
static std::vector<page::Event> g_page_events;
void page_give(std::vector<page::Tab> tabs, bool, bool) {
    g_pages = tabs; lua_pushinteger(L, static_cast<int>(tabs.size())); lua_setglobal(L, "PAGES");
    std::string texts, on; // every text of the page, and the switches that are on
    for (const page::Tab& t : tabs) for (const page::Row& r : t.rows) { texts += r.label + ": " + r.about + "\n"; if (r.kind == page::SWITCH && r.value) on += r.id + " "; }
    lua_pushstring(L, texts.c_str()); lua_setglobal(L, "PAGE_TEXTS"); lua_pushstring(L, on.c_str()); lua_setglobal(L, "PAGE_ON");
}
std::vector<page::Event> page_events() { return std::exchange(g_page_events, {}); }
int launcher_fov(std::string& where) { where = "VODKA"; return static_cast<int>(g_number("FOV_LAUNCHER")); }
void menu_end() { menu("finish", {}); }
bool menu_is_open() { return g_number("MENU_IS_OPEN") != 0; }
void menu_poll() { menu("poll", {}); }
} // namespace host

namespace ui {
static void (*g_draw)();
static bool kit(const char* f, bool draw)
{
    lua_getglobal(L, "TEST_KIT");
    if (!lua_istable(L, -1)) { lua_pop(L, 1); return false; }
    if (draw) { lua_getfield(L, -1, "draw"); lua_remove(L, -2); }
    lua_getfield(L, -1, f); lua_remove(L, -2);
    return true;
}
static void color(const Color& c) { lua_newtable(L); for (int i = 0; i < 4; i++) { lua_pushnumber(L, c[i]); lua_rawseti(L, -2, i + 1); } }
static void numbers(std::initializer_list<double> list) { for (double v : list) lua_pushnumber(L, v); }
static int turned(double turn) { if (turn == NO_TURN) return 0; lua_pushnumber(L, turn); return 1; }
bool ready() { lua_getglobal(L, "TEST_KIT"); const bool yes = lua_istable(L, -1); lua_pop(L, 1); return yes; }
bool tick(double dt, void (*draw)()) { g_draw = draw; if (!kit("tick", false)) return true; lua_pushnumber(L, dt); run_lua(1, 0); return true; }
double width() { kit("width", false); run_lua(0, 1); const double w = lua_tonumber(L, -1); lua_pop(L, 1); return w; }
void rect(double x, double y, double w, double h, const Color& c, double turn) { kit("rect", true); numbers({x, y, w, h}); color(c); const int n = turned(turn); run_lua(5 + n, 0); }
void round_rect(double x, double y, double w, double h, double r, const Color& c) { kit("round_rect", true); numbers({x, y, w, h, r}); color(c); run_lua(6, 0); }
void shape(const char* name, double x, double y, double w, double h, const Color& c, double turn) { kit("shape", true); lua_pushstring(L, name); numbers({x, y, w, h}); color(c); const int n = turned(turn); run_lua(6 + n, 0); }
void line(double x1, double y1, double x2, double y2, double thick, const Color& c) { kit("line", true); numbers({x1, y1, x2, y2, thick}); color(c); run_lua(6, 0); }
bool icon(const char* name, double x, double y, double w, double h, const Color& c) { kit("icon", true); lua_pushstring(L, name); numbers({x, y, w, h}); color(c); run_lua(6, 1); const bool yes = lua_toboolean(L, -1); lua_pop(L, 1); return yes; }
void text(const std::string& t, double x, double y, double size, const Color& c) { kit("text", false); lua_pushstring(L, t.c_str()); numbers({x, y}); lua_newtable(L); lua_pushnumber(L, size); lua_setfield(L, -2, "size"); color(c); lua_setfield(L, -2, "color"); run_lua(4, 0); }
double cap_size(double cap) { kit("cap_size", true); lua_pushnumber(L, cap); run_lua(1, 1); const double v = lua_tonumber(L, -1); lua_pop(L, 1); return v; }
void plain(const std::string& t, double left, double top, double size, const Color& c) { text(t, left, top, size, c); }
void banner(const std::string& t, double y, const Color& c) { text(t, width() / 2, y, 17, c); }
void label(const std::string& t, double left, double top, double size) { text(t, left, top, size, {249, 249, 249, 1}); }
double hint(const char* picture, const std::string& t, bool disabled, double right, double top)
{
    kit("hints", false);
    lua_newtable(L); lua_newtable(L);
    lua_pushstring(L, picture); lua_rawseti(L, -2, 1);
    lua_pushstring(L, t.c_str()); lua_rawseti(L, -2, 2);
    lua_pushboolean(L, disabled); lua_setfield(L, -2, "disabled");
    lua_rawseti(L, -2, 1);
    numbers({right, top});
    run_lua(3, 1);
    const double left = lua_tonumber(L, -1); lua_pop(L, 1);
    return left;
}
} // namespace ui

// The reports of a PlayStation controller, as they come over a cable and over Bluetooth.
static void check_pads()
{
    int n = 0;
    const auto expect = [&](std::vector<uint8_t> bytes, size_t size, bool dualsense, bool read, uint16_t buttons, int l2, int r2, int ly, const char* what) {
        bytes.resize(size);
        sony::Report r;
        const bool yes = sony::parse(bytes.data(), size, dualsense, r);
        if (yes != read || (yes && (r.buttons != buttons || r.l2 != l2 || r.r2 != r2 || (r.ly > 20000 ? 1 : r.ly < -20000 ? -1 : 0) != ly))) {
            std::cerr << "FAILED: pad: " << what << ", buttons " << std::hex << r.buttons << "\n";
            std::exit(1);
        }
        std::cout << "ok  pad: " << what << "\n", n++;
    };
    //                 number  sticks           L2   R2  count hat+face  L1..R3
    expect({0x01, 128, 0, 128, 128, 0, 255, 7, 0x28, 0x80}, 64, true, true, 0x1080, 0, 255, 1, "DualSense by cable: stick up, R2, cross, R3");
    expect({0x31, 0x10, 128, 255, 128, 128, 200, 0, 7, 0x02, 0x44}, 78, true, true, 0x0048, 200, 0, -1, "DualSense by Bluetooth: stick down, L2, D-pad right, L3");
    expect({0x01, 128, 128, 128, 128, 0x84, 0x03, 0, 9, 0}, 78, true, true, 0x8302, 9, 0, 0, "DualSense by Bluetooth, short: D-pad down, triangle, L1, R1");
    expect({0x01, 128, 128, 128, 128, 0x10, 0x20, 0, 0, 0}, 64, false, true, 0x4011, 0, 0, 0, "DualShock 4 by cable: D-pad up, square, options");
    expect({0x11, 0xC0, 0, 128, 128, 128, 128, 0x48, 0, 0, 0, 77}, 547, false, true, 0x2000, 0, 77, 0, "DualShock 4 by Bluetooth: circle, R2");
    expect({0x31, 0x10, 128, 128}, 8, true, false, 0, 0, 0, 0, "half a report: not read");
    expect({0x05, 1, 2, 3}, 64, true, false, 0, 0, 0, 0, "another report: not read");
}

int main(int argc, char** argv)
{
    if (argc < 2) return 2;
    check_pads();
    std::ifstream in(argv[1], std::ios::binary);
    std::stringstream text; text << in.rdbuf();
    const std::string source = text.str();
    L = luaL_newstate();
    luaL_openlibs(L);
    const auto give_lua = [](const char* name, lua_CFunction f) { lua_pushcfunction(L, f, name); lua_setglobal(L, name); };
    // AHEAD(ahead, step, scale, on): the mod's own sum for the picture's clock
    give_lua("AHEAD", [](lua_State* l) { lua_pushnumber(l, clock_ahead(luaL_checknumber(l, 1), luaL_checknumber(l, 2), luaL_checknumber(l, 3), lua_toboolean(l, 4) != 0)); return 1; });
    // PAGE_CHANGE(id, value, pad, key): something was changed on the page in the pause menu. PAGE_ROW(id): its value, pad, key
    give_lua("PAGE_CHANGE", [](lua_State* l) {
        for (const auto& t : host::g_pages)
            for (const auto& r : t.rows)
                if (r.id == luaL_checkstring(l, 1))
                    host::g_page_events.push_back({r.id, r.kind, static_cast<int>(lua_tonumber(l, 2)), luaL_optstring(l, 3, ""), luaL_optstring(l, 4, "")});
        return 0;
    });
    give_lua("PAGE_ROW", [](lua_State* l) {
        for (const auto& t : host::g_pages)
            for (const auto& r : t.rows)
                if (r.id == luaL_checkstring(l, 1)) {
                    lua_pushnumber(l, r.value), lua_pushstring(l, r.pad.c_str()), lua_pushstring(l, r.key.c_str());
                    return 3;
                }
        return 0;
    });
    give_lua("NUMBER_AT", [](lua_State* l) { // 4 bytes of the mod's own
        unsigned v = 0;
        std::memcpy(&v, reinterpret_cast<const void*>(static_cast<uintptr_t>(lua_tonumber(l, 1))), 4);
        lua_pushunsigned(l, v);
        return 1;
    });
    give_lua("ADD_TYPE", [](lua_State* l) {
        size_t size = 0;
        const char* object = nullptr;
        std::memcpy(&object, lua_tobuffer(l, 1, &size), 8);
        unsigned name = 0;
        std::memcpy(&name, object + 0x10, 4);
        lua_pushunsigned(l, name);
        return 1;
    });
    give_lua("PUT_NUMBER", [](lua_State* l) {
        const float f = static_cast<float>(lua_tonumber(l, 2));
        const unsigned u = lua_tounsigned(l, 2);
        std::memcpy(reinterpret_cast<void*>(static_cast<uintptr_t>(lua_tonumber(l, 1))), lua_toboolean(l, 3) ? static_cast<const void*>(&f) : &u, 4);
        return 0;
    });
    give_lua("TYPE_AT", [](lua_State* l) { // the name of a script object's type, from the pointer it starts with
        size_t size = 0;
        const char* object = nullptr;
        std::memcpy(&object, lua_tobuffer(l, 1, &size), 8);
        unsigned name = 0;
        std::memcpy(&name, object + 0x18, 4);
        lua_pushunsigned(l, name);
        return 1;
    });
    give_lua("MOD_START", [](lua_State*) { mod_start(); return 0; });
    give_lua("MOD_TICK", [](lua_State* l) { mod_tick(lua_tonumber(l, 1)); return 0; });
    give_lua("MOD_ROWS", [](lua_State* l) { // the orders there are, and what is up for them now
        std::string all;
        for (const auto& [act, words] : S.rows)
            all += "|" + words;
        for (const auto& [act, row] : S.made)
            all += std::string(row.drawn ? "|drawn:" : "|row:") + BINDS[act].id;
        lua_pushstring(l, (all + "|").c_str());
        return 1;
    });
    give_lua("MOD_DRAW", [](lua_State*) { if (ui::g_draw) ui::g_draw(); return 0; });
    give_lua("MENU_PRESS", [](lua_State* l) { menu_event(luaL_checkstring(l, 1), lua_isnoneornil(l, 2) || lua_toboolean(l, 2)); return 0; });
    give_lua("MOD_NUMBER", [](lua_State* l) { menu_number_event(lua_tostring(l, 1), static_cast<int>(lua_tonumber(l, 2))); return 0; });
    give_lua("MOD_MENU", [](lua_State* l) { menu_event(lua_tostring(l, 1), lua_toboolean(l, 2)); return 0; });
    give_lua("MOD_UNLOAD", [](lua_State*) { release_look(); return 0; });
    size_t size = 0;
    char* code = luau_compile(source.data(), source.size(), nullptr, &size);
    const int bad = luau_load(L, "checks", code, size, 0);
    if (bad || lua_pcall(L, 0, 0, 0)) { std::cerr << error_text() << "\n"; return 1; }
    return 0;
}
