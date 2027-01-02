// Better Crims 1.8.2 for GTA VI 1.0.2.1, needs VISE.
//   Wheel:   in the trunk wheel, Triangle sets the highlighted long gun as preferred for its slot (left tile: slot 1,
//            bottom tile: slot 2), for the character you play. The wheel shows what is chosen.
//   Trunk:   when you take a long gun out of the trunk, your partner takes out their preferred gun for that slot.
//            When they draw it is left to the game.
//   Clothes: when you change into clothes the police don't recognise at your vehicle, your partner changes out of clothes they do.
//   Loot:    when you fill your stash bag, you hand it to your partner.
//   Boot:    when you put a stash bag in the boot, your partner hands you theirs and you put them in too.
//   First person: R3 while you aim: third person, down the sights, first person, third person. The views are the game's own.
//   Seat:    hold D-pad right for your partner's menu, L2 sends them to the passenger seat, where they wait for you.
// It only calls the game's own functions. What it changes are a few bytes of two game scripts in memory: the order the gun
// tiles are filled in, and that your mask takes off your partner's hat and glasses (see host_vise.hpp). Nothing of the game is written to disk.
// The layout of the gun inventory was learned from Kerosene and Deep Pockets (both MIT).
// This file is the mod itself. host_vise.hpp connects it to VISE, tests/test_host.hpp to a pretend game.

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <deque>
#include <initializer_list>
#include <map>
#include <optional>
#include <random>
#include <set>
#include <tuple>
#include <sstream>
#include <string>
#include <utility>
#include <vector>
#ifdef _WIN32
#include <process.h>
#else
#include <unistd.h>
#endif

using u8 = uint8_t;
using u32 = uint32_t;
using u64 = uint64_t;

// An entity of the game.
struct Handle {
    u64 lo = 0, hi = 0;
    bool operator==(const Handle& o) const { return lo == o.lo && hi == o.hi; }
    bool operator!=(const Handle& o) const { return !(*this == o); }
    bool valid() const { return lo != 0 || hi != 0; }
};

// An id of the game's inventory.
struct Guid {
    std::array<u8, 16> b{};
    bool operator<(const Guid& o) const { return b < o.b; }
    bool operator==(const Guid& o) const { return b == o.b; }
    bool empty() const { return *this == Guid{}; }
};

template <size_t N> struct Buf {
    alignas(16) u8 d[N]{};
    static constexpr size_t size = N;
    u32 u(size_t at) const { u32 v; std::memcpy(&v, d + at, 4); return v; }
    int i(size_t at) const { return static_cast<int>(u(at)); }
    u64 q(size_t at) const { u64 v; std::memcpy(&v, d + at, 8); return v; }
    unsigned h(size_t at) const { uint16_t v; std::memcpy(&v, d + at, 2); return v; }
    void set(size_t at, int v) { std::memcpy(d + at, &v, 4); }
    void set(size_t at, Handle v) { std::memcpy(d + at, &v, 16); }
    Guid guid(size_t at = 0) const { Guid g; std::memcpy(g.b.data(), d + at, 16); return g; }
};

// An object the way the scripts keep it: 8 bytes of head, then N of data, and the data on a multiple of 16. The game reads places in it
// with instructions that crash on any other address.
template <size_t N> struct Object {
    alignas(16) u8 room[(N + 31) / 16 * 16]{};
    static constexpr size_t size = N + 8;
    u8* head() { return room + 8; }
    template <class T> void put(size_t at, T v) { std::memcpy(room + 16 + at, &v, sizeof v); }
};

using Record = Buf<256>;

struct Arg {
    enum Kind { Num, Real, Entity, Memory } kind;
    u64 a = 0, b = 0;
    double f = 0;
    size_t size = 0;
    Arg(bool v) : kind(Num), a(v) {}
    Arg(int v) : kind(Num), a(static_cast<u64>(static_cast<int64_t>(v))) {}
    Arg(u32 v) : kind(Num), a(v) {}
    Arg(u64 v) : kind(Num), a(v) {}
    Arg(double v) : kind(Real), f(v) {}
    Arg(Handle v) : kind(Entity), a(v.lo), b(v.hi) {}
    template <size_t N> Arg(Buf<N>& v) : kind(Memory), a(reinterpret_cast<u64>(v.d)), size(N) {}
    template <size_t N> Arg(Object<N>& v) : kind(Memory), a(reinterpret_cast<u64>(v.head())), size(v.size) {}
    Arg(Guid& v) : kind(Memory), a(reinterpret_cast<u64>(v.b.data())), size(16) {}
};

// What a game function answered. `ok` is false when the call itself failed.
struct Ret {
    bool ok = false;
    u64 r[4]{};
    u32 u(u32 other = 0) const { return ok ? static_cast<u32>(r[0]) : other; }
    int i(int other = 0) const { return ok ? static_cast<int>(static_cast<u32>(r[0])) : other; }
    bool yes() const { return ok && static_cast<u32>(r[0]) != 0; }
    u64 q() const { return ok ? r[0] : 0; }
    float f() const { float v = 0; if (ok) std::memcpy(&v, &r[0], 4); return v; }
    Handle h() const { return ok ? Handle{r[0], r[1]} : Handle{}; }
    std::string text() const { return ok ? std::to_string(i()) : "nil"; }
};

using Color = std::array<double, 4>; // r, g, b in 0..255, a in 0..1
constexpr double NO_TURN = 1e9;

// What the mod needs from outside itself.
#include "pause_page.hpp"

namespace host {
bool available();
bool call(const char* name, const char* sig, const Arg* args, size_t n, Ret& out, std::string& why);
bool read(u64 at, void* to, size_t size, bool store);
bool starts(u64 at, const char* bytes); // is that code of the game still what it was?
u64 run(u64 at, u64 a = 0, u64 b = 0, u64 c = 0, u64 d = 0); // calls a function of the game
u64 run5(u64 at, u64 a = 0, u64 b = 0, u64 c = 0, u64 d = 0, u64 e = 0);
u64 run_colour(u64 at, u64 a, u32 slot, const float* rgba, float much, float strength); // the last two go where the game expects numbers with a point
bool write(u64 at, const void* from, size_t size); // into the game, false when it did not work
void log(const std::string& line);
double seconds();
void subtitle(const std::string& text);
bool mission();
bool get(const std::string& key, std::string& value);
bool get(const std::string& key);
void set(const std::string& key, const std::string& value);
void set(const std::string& key, bool value);
void remove(const std::string& key);
bool save_file(const char* name, const std::string& text); // next to the settings
bool load_file(const char* name, std::string& text);
int remove_all(const std::string& start); // every setting whose name begins like this: how many
bool key_down(const char* name);
bool pad_down(const char* name);
double pad_axis(const char* name);
std::string pad_type();
std::string pad_about();
void keep(const std::string& rows); // with the program, so that a newer version of this plugin finds it
std::string kept();
u32 joaat(const std::string& text);
bool slowest(std::string& text);
void menu_begin(const char* id, const char* title, const char* about);
void menu_toggle(const char* id, const char* label, const char* about, bool value);
void menu_action(const char* id, const char* label, const char* about);
void menu_number(const char* id, const char* label, const char* about, int value, int low, int high);
void menu_show(const char* id, bool value);
void menu_page(int page); // the rows that follow belong to it; 0 is there when the menu opens
void menu_list(const char* id, const char* label, const char* about, const std::vector<std::string>& options, int value);
void menu_header(const char* label);
void menu_label(const char* id, const std::string& label);
void menu_pick(const char* id, int value);
void menu_go(int page);
bool menu_is_open(); // the mod menu
bool any_key(); // any key or mouse button at all
std::string pressed_key(); // the name of one that is down, "" for none
void menu_end();
std::string fov(double across);
std::string fov_seen();
// The swing of a smash: this ped gets the one asked for, whatever the game picks, and also when it picks none.
struct Swings { u32 asked = 0, found = 0, given = 0, last = 0; };
std::string swings_start();
// The page in the pause menu (pause_page.hpp). It has its own copy of the settings and says what was changed when the game goes on.
void page_give(std::vector<page::Tab> tabs, bool xbox, bool keys);
std::vector<page::Event> page_events();
void swings_for(u64 ped, u32 action); // ped 0: nobody
// The clock everything in the picture that moves by itself goes by, also the wave of the glow. On: at normal speed in slow motion.
struct PictureClock { double scale = 1, ahead = 0; u32 frames = 0; }; // how slow the game goes, milliseconds, how often it was written
std::string picture_clock_start(); // says why when it can't
void picture_clock(bool on);
PictureClock picture_clock_seen();
Swings swings();
int launcher_fov(std::string& where);
std::string together(); // what the memory of your partner does (partner_memory.hpp)
void menu_poll();
} // namespace host

// Drawing, in units of a screen that is 1080 high.
namespace ui {
bool ready();
void banner(const std::string& text, double y, const Color& c); // like the words of a hint, in the middle
bool tick(double dt, void (*draw)());
double width();
void rect(double x, double y, double w, double h, const Color& c, double turn = NO_TURN);
void round_rect(double x, double y, double w, double h, double r, const Color& c);
void shape(const char* name, double x, double y, double w, double h, const Color& c, double turn = NO_TURN);
void line(double x1, double y1, double x2, double y2, double thick, const Color& c);
bool icon(const char* name, double x, double y, double w, double h, const Color& c);
void text(const std::string& text, double x, double y, double size, const Color& c); // centred, the heavy face, y is the capitals' top
double cap_size(double cap);
double hint(const char* picture, const std::string& text, bool disabled, double right, double top); // returns its left edge
void plain(const std::string& text, double left, double top, double size, const Color& c); // from the left, without an edge
void label(const std::string& text, double left, double top, double size); // like the words of a hint, from the left
} // namespace ui

constexpr const char* VERSION = "1.13.1";
constexpr u32 JASON = 0x072B3FF4, LUCIA = 0xD058819F;
constexpr u32 LONGARM = 0x92D62A42; // joaat("longarm"), what the game calls every long gun
constexpr int SLOT_1 = 9, SLOT_2 = 10; // where the two long guns are carried: the wheel's left tile, its bottom tile
constexpr u32 SAVED = 0xCBE62F7C; // marks an outfit the player saved
constexpr u32 RECOGNISED = 3; // the police know this person in these clothes; 1 = they don't
constexpr u64 STORE_RVA = 0x78ABA10, RECORD_SIZE = 0x948; // the game's outfit store
constexpr double NEAR_PARTNER = 15, NEAR_VEHICLE = 8; // metres
constexpr double NEVER = -100;
constexpr int NOT_AROUND_PEOPLE = 67; // PCF_DisablePedAvoidance: their walk doesn't go around people or stop behind them
constexpr double WALL_NEAR = 1.05, WALL_GONE = 1.15, EYES = 0.15; // metres from your eyes, and how far they are before your middle
constexpr int THIRD = 0, SIGHTS = 1, FIRST = 2; // the views R3 goes round

static const char* who(u32 character) { return character == JASON ? "Jason" : character == LUCIA ? "Lucia" : nullptr; }

// Long guns by name (names from Kerosene's catalog, MIT).
static const std::map<u32, const char*> GUN_NAME = {
    {0x78F78BAD, "AdB PD-90"}, {0x5EA6E528, "BZI Vatra"}, {0x3B209582, "Deever Tech DSG"}, {0x42A2194A, "Schlamm DW-9"},
    {0x9B877501, "Vom Feuer VF5"}, {0xEDDA1BF8, "Vom Feuer VF5C"}, {0x241C85A2, "Wortham W-10"}, {0x817F229B, "Zhang Wu Type 9"},
    {0xD20C3144, "AdB FRA"}, {0x298D4E30, "Duke 556"}, {0x1CDD313E, "Hillinger Heathen"}, {0x01B42DD9, "Kozlov Hind"},
    {0x5DD5E66D, "Kozlov KZ-59"}, {0xB371B958, "Vom Feuer VF-G1"}, {0xE685E32F, "Hawk & Little Mediator"}, {0xACBF3E81, "Hillinger M306"},
    {0xCF339C0D, "Hillinger M306 TMR"}, {0x77080F3E, "Wortham W-14"}, {0x5694B416, "Wortham W-22"}, {0x73C0E6BD, "Fortune & Son Gorse 425"},
    {0xF238661C, "Fortune & Son Moreland 850"}, {0x2E40179C, "Girardi AZ1200"}, {0xA4C51AAE, "Girardi Super400"}, {0x218CBD7D, "Girardi Verro"},
    {0x8A47693C, "Goodwin Comshot 12"}, {0x62315124, "Kozlov KVGA-12"}, {0x6EE185AC, "Mason & Keen Longshot"}, {0xDD26FA33, "Mason & Keen Shortstraw"},
    {0x3A7F4DE1, "Shrewsbury Drifter"}, {0xF6A49C8C, "Shrewsbury Hobo"}, {0xF6F083A9, "Fairview FF-50"}, {0x2F824957, "Fairview FF-SR"},
    {0x13A8DC79, "Fortune & Son Laird 350"}, {0x3DB03763, "Shrewsbury SM-69"}, {0xC4E9D4ED, "Shrewsbury SMS-01"}, {0xD1882243, "AdB M350"},
    {0xF2FB85F4, "Goodwin LMG 6"}, {0x7115D13A, "Deever Tech GLR40"}, {0x1FEF3CBD, "Hauners H-AT"}, {0x9A605B86, "Hillinger Boomer"},
    {0x9C7767FE, "Arras Bullhead"}, {0xCECD88AB, "Arras Flasher"}, {0xF591E1D5, "Coil Shocker"},
};

static std::string fmt(const char* f, ...)
{
    char b[600];
    va_list a;
    va_start(a, f);
    std::vsnprintf(b, sizeof b, f, a);
    va_end(a);
    return b;
}
static const char* tf(bool v) { return v ? "true" : "false"; }

static std::string name_of(u32 weapon)
{
    const auto g = GUN_NAME.find(weapon);
    return g != GUN_NAME.end() ? g->second : fmt("Gun %08X", weapon);
}

// Two long guns by slot: [1] and [2], 0 = none.
struct Pair {
    u32 g[3]{};
    u32& operator[](int k) { return g[k]; }
    u32 operator[](int k) const { return g[k]; }
    bool has(u32 weapon) const { return weapon != 0 && (g[1] == weapon || g[2] == weapon); }
    int count() const { return (g[1] ? 1 : 0) + (g[2] ? 1 : 0); }
};

struct Found { u64 wrapper = 0, entry = 0; double till = 0, search = 0; }; // entry 0: not there
struct View { bool stars[3]{}; int slot = 0; bool preferred = false; std::string button; bool longgun = false; std::string equip; bool trunk = true; };
struct Queued { u32 who; double at; }; // at < 0: not yet
struct Gun { Guid guid; bool longgun; u32 weapon; };
struct Carried { std::optional<Gun> hand, at[3]; };
struct Owned { u32 weapon; Guid guid; };
struct Fetch { double from, by; bool sent; int had; bool slots[3]; };
struct Stow { double from, by; };
struct Stowed { u32 weapon; double at; };
struct Outfit { u32 hash; u32 handle; bool saved; u32 number; };
struct Worn { std::set<u64> items; int count = 0; bool hot = false; };
struct Change { u32 character; double by; bool forced; bool waiting; int same; double load_by = 0, again = 0; std::set<u32> skipped{}; }; // same: outfits in a row that changed nothing; load_by, again: clothes of it are being loaded; skipped: unloaded slots skipped this change
struct Dressing { u32 character; Handle ped; Outfit outfit; std::optional<int> look; std::vector<u64> body; Change todo; double by; std::optional<Worn> before; std::optional<double> check_at; };
struct Bag { Guid id; Handle entity; const char* where; int fill; bool own = false; }; // own: a thing with an inventory of its own
struct Handing { std::optional<Guid> id; bool forced; double by; std::optional<double> sent; std::set<Guid> theirs; std::string mine, why;     Guid gave = {}; // the bag on its way, and what was in it
    int held = 0;
    std::set<Guid> bags = {}; // yours, and since when they are the same
    double steady = 0;
};
struct SeenBag { int fill; double at; };
struct Stowing {
    Handle vehicle;
    bool forced;
    double by;
    int put = 0; // bags that are in
    std::string why{};
    std::optional<double> sent{}, still{}, moved{}, closing{}; // when: the partner was asked, stands still, the bag was moved
    bool ran = false; // their task was seen running
    int boot = 0; // bags in the boot before this one
    Guid bag{};
    std::array<float, 4> spot{}; // where they stood
    std::set<Guid> done{}; // bags that were moved
};
struct BootSeen { Handle vehicle; int bags, mine; };
struct MineBefore { u32 who; Worn worn; };
struct Head { u64 mask = 0, hat = 0, glasses = 0; std::vector<u32> all; std::set<u32> clothes; }; // all: what is on the head; clothes: the rest
struct MaskEvent { u64 old, now; double at; std::set<u32> clothes; };
struct Masking { bool on; double by; std::vector<u32> seen{}; double since = 0; int tries = 0; std::optional<int> look{}; double load_by = 0; std::optional<double> check{}; u32 active = 0; std::vector<u64> saved{}; };

struct Seating {
    Handle vehicle; bool shuffle; double from, by, next; bool apart = false; int asked = 1, back = 0; double sat = NEVER, other = NEVER;
    bool unlocking = false, car_ordered = false, car_key_cloner = false, car_blocked = false, car_anim = false;
    double car_since = NEVER, car_ordered_at = NEVER, enter_at = NEVER;
    u32 car_action = 0x1FFFF, car_state = 0, car_verdict = 0, car_prop_req = 0;
    Handle car_prop{};
    int car_item = -1;
}; // apart: taken out of your group; other: when you ordered something else; unlocking: locked car, partner goes to passenger door for the unlock prompt

// Your partner empties a store. A thing is a till or a display case: its kind and its number there.
struct Robbing {
    u32 site;
    double from, next = 0;
    struct Told { Handle who; double next = 0, since = 0; int orders = 0, left = -1; };
    std::map<int, Told> tellers = {}; // who was told to empty which till
    double next_tellers = 0;
    int till_turn = 0, last_till = -1;
    // The switch for it, as it was when the order began: whoever is at a till is sent off, and your partner empties the tills.
    bool own = false;
    struct Sent { Handle who; int orders = 0; double next = 0, from = 0; std::vector<std::array<float, 4>> places = {}; bool cowers = false, strays = false; std::map<int, int> told = {}; std::array<float, 4> at = {}; }; // places: where they were sent, the last one counts; told: how often at each till; at: where they were when last looked at
    std::map<u64, Sent> sent_off = {};
    std::set<int> opened = {}; // tills, by your partner
    std::map<int, double> crowded = {}; // somebody was at that till, when last
    std::set<int> guarded = {}; // tills with a guard at them: after all the others
    std::set<int> lain = {}; // tills where someone lies wounded: said once
    double after_till = -100; // when they emptied a till themselves, until the next thing is chosen
    double hands = -100; // when your partner last had their hands in a till
    int in_till = 0; // bundles in the till they are at, when they began
    int over = 0; // money out of it that no bundle was found for yet
    int by_itself = 0; // the hurry at the tills: 1 it came by itself, 2 you decided
    bool as_teller = false; // how the till they are at was asked for
    std::optional<bool> own_way = std::nullopt; // which of the two ways got something out of a till
    std::string till_words = {}; // for the debug view
    bool deaf = false; // to what goes on around them
    std::optional<Handle> collecting = std::nullopt; // money that lies around
    double collect_from = 0, till_done = NEVER;
    std::optional<std::array<float, 4>> stand_at = std::nullopt; // on the floor, for the money
    double next_wait = 0;
    double grab_from = NEVER, walk_money = 0, in_reach = NEVER, asked_bag = 0, walled = NEVER; // in_reach: of the money, since
    int bag_asks = 0;
    std::array<float, 4> asked_from = {}; // where they stood when the bag was asked for
    bool grab_plays = false;
    int money_taken = 0, bundles = 0;
    bool told_money = false;
    std::optional<std::pair<int, int>> now = std::nullopt; // what they are at
    double since = 0; // when they were told, or last got something out
    int left = 0, tries = 0, emptied = 0;
    std::set<std::pair<int, int>> skipped = {}; // didn't work
    double giving = NEVER, full_from = NEVER; // the bag: on its way to you since, full since
    int gives = 0;
    std::set<Guid> had = {}; // your bags before
    int full = 0; // what was in it at first
    double at = 0; // when they started on it
    std::set<std::string> ways = {}; // for the log, each once
    std::string way = {}, doing = {}; // their tasks now
    double idle = NEVER; // since when nothing comes of it
    std::map<std::pair<int, int>, int> visits = {}; // came to nothing so often
    int in_bag = 0, last = 0, grabs = 0, bags_had = 0; // what is in their bag, what the last grab brought, how many of both
    Guid bag = {}; // which one that is
    int step = -1; // of the game's task
    bool whole = false, outside = false; // the glass; where the game sends them
    std::optional<std::array<float, 4>> spot = std::nullopt; // that place
    double walking = NEVER; // since when they walk closer by themselves
    double told = NEVER; // when the glass was told to break
    std::deque<std::vector<u32>> grabbing = {}; // what the last grabs take; a new one can start before the one before is noticed
    double unknown = NEVER; // since when they are at a grab the game says nothing about yet
    u64 how = 0; // what it said about it
    std::vector<u32> owed = {}; // what their bag has to get
    double keeps = 0; // no handover before then: it didn't work, or you have no room
    double moving = NEVER; // the full bag goes to their hand, since
    int moves = 0; // tries
    std::optional<Handle> held = std::nullopt; // the bag that must stay in their hand
    std::set<std::pair<int, int>> noted = {}; // cases where a note was put right, for the log
    int notes = 0; // and how often
    int home = 0; // the interior they were in when they started
    double out_since = NEVER; // out of the store
    bool beyond = false; // the place the game sends them to is behind the case
    std::map<std::pair<int, int>, int> direct = {}; // cases with no way there but through the street: 1 straight there next time, 2 done
    std::optional<std::array<float, 4>> target = std::nullopt; // on their way straight there
    double straight = NEVER; // since
    std::optional<std::array<float, 4>> last_spot = std::nullopt; // the place for this case, also when the task is over
    std::vector<u64> loot = {}; // where the notes of the loot in this case are
    std::pair<int, int> loot_of = {-1, -1};
    double next_loot = 0, next_people = 0;
    bool rush = false; // told to hurry
    int dropped = 0; // pieces, in the hurry
    std::set<std::pair<int, int>> front = {}; // cases that didn't work from behind
    std::set<std::pair<int, int>> street = {}; // cases in the shop window: their front is the street, so only from behind
    double there = NEVER, first = NEVER, ended = NEVER; // for the log: at the case, the first thing taken, the last
    bool ours = false, intact = false; // the game's task is at this case, not still at the one before; its glass was never broken
    double got = NEVER, moved = NEVER, grab_at = NEVER, reach = NEVER; // when it was, when they first walked, when the grab they are at began
    // The way to the other cases, measured while they are busy with this one, so that the next is known when they are done.
    struct Leg { double front = -1, back = -1; bool over_front = false, over_back = false; double around_front = -1, around_back = -1; }; // metres to walk to each side of the case, -1 is not known, FAR no way
    std::map<std::pair<int, int>, Leg> legs = {};
    std::vector<std::pair<std::pair<int, int>, bool>> to_ask = {}; // case, from behind
    int asked = -1; // the game's number for the path it is looking for
    double asked_at = 0;
    std::array<float, 4> asked_to = {};
    bool planned = false;
    int capped = 0; // how fast they may walk now
    // Over what stands in the way instead of around it. 0 not, 1 running at it, 2 climbing, 3 across the top and down.
    int hop = 0;
    double hop_from = 0;
    std::array<float, 4> hop_at = {}; // where it begins
    std::array<double, 2> hop_way = {}; // straight across it
    double hop_deep = 0.8, hop_floor = 0; // how deep it is, and how high their hips are when they stand on the floor
    double swung = NEVER; // since when they swing at the glass
    host::Swings before = {}; // of this case
    bool climbed = false, turned = false, calm = false;
    double hop_look = 0; // when to look again if they can climb
    double turning = NEVER; // to the case, before they start on it
    int climbs = 0; // tries
    std::set<std::pair<int, int>> hopped = {}; // once for each case
    double up = 0, stand = 1; // of this case: metres above their hips, from where they stand for it
    std::array<float, 2> case_at = {};
    u32 swing = 0; // the one for it
    bool broke = false; // its glass, by a swing
    bool planned_way = false; // the way to it was measured, so there is one
    std::map<u64, double> through = {}; // who they can walk through, since
    double swapping = NEVER; // since when the loot tells them to take a new bag, because theirs is full
    u64 grab = 0, aim = 0; // the grab that was seen to, and what it is aimed at
    std::string bags = {};
};

// Your partner at the security of a store, see security.hpp.
struct Securing {
    enum Step { PLAN, TO_DOOR, PICK, THROUGH, TO_THING, OFF, GUARD, PLANT };
    struct Door { Handle prop; u64 id = 0; double wide = 1; std::array<float, 4> middle{}, lock{}, sides[2]{}, front[2]{}; double open = 0; bool locked = false, failed = false, pushed = false; int tool = 0, sort = -1; double size = 0; }; // size: how wide it is, also when that is a garage
    u32 site = 0;
    double from = 0, since = 0, next = 0, next_guard = 0;
    Step step = PLAN;
    std::string doing;
    std::vector<std::pair<int, int>> all;
    std::set<std::pair<int, int>> skipped, put_off; // left out, and left for later as something else was nearer
    std::optional<std::pair<int, int>> now;
    bool look_again = false; // they went through a door: is something else nearer now?
    std::array<float, 4> at{}, goal{}; // the thing, and where they walk
    std::vector<Door> doors;
    int door = -1;
    // Where they are sent, one after the other, until the game finds a way: next to the thing first, then to the closed doors near it.
    struct Try { std::array<float, 4> to{}; int door = -1; int side = 0; bool leads = false; }; // leads: known to lead to the thing
    std::vector<Try> tries;
    int unanswered = 0; // places at the thing the game said neither yes nor no about
    int trying = -1, side = 0, path = -1; // the side of the door they come from; the way that is drawn
    double try_from = NEVER, wait_till = NEVER;
    int round = 0, misses = 0;
    bool route_asked = false, short_way = false; // the way next to the thing ends before it, so a door is first
    std::set<std::pair<u64, int>> bad_sides; // of doors, the same
    std::map<u64, int> used; // how often they went through a door
    std::string behind; // the door that ended it, in words for you
    std::string way_out; // why it isn't shut in by a lock, for the log
    enum { NOT_ASKED, ASKING, ASKED };
    int shut_in = NOT_ASKED; // is the thing behind a locked door? Known before they take a step
    int shut_by = -1; // that door
    std::vector<std::array<float, 4>> ask; // the places at it the game is asked about, while they stand still
    double ask_from = NEVER;
    u32 gun = 0; // for a guard: with guns off the game says they have none
    std::vector<std::array<float, 4>> route;
    double idle = NEVER, far = 0, begun = NEVER, told = NEVER; // standing still since; metres to go; the animation; the event
    std::vector<std::array<float, 4>> stands; // places on the floor to stand at for it, the best first
    bool sighted = false; // at least one of them has the thing in sight, so nothing is done through a wall
    int walk_try = 0; // ways of walking tried
    size_t leg = 0; // the point of the route they are on their way to
    bool played = false, forced = false, calm = false, ordered = false, seen = false, fresh = false, rush = false;
    double ordered_at = NEVER;
    u64 held = 0; // in their hands before it
    bool own = false; // the game's own animation, with its tools
    double done_at = NEVER, left_at = NEVER; // you finished the prompt for the lock; it went away without that
    enum { WARN, FIRE, ASIDE };
    int shooting = WARN; // at a guard: how far they are
    double shoot_from = 0, shot_at = NEVER, aim_from = NEVER, filled = 0, bar_at = NEVER, sign_from = 0; // filled: the bar on the screen, and when it was last drawn
    double full_at = 0; // when it is full, as the shot should fall
    bool aims = false;
    bool aimed_twice = false;
    int unaimed = 0; // how often they never got to aim at this guard
    bool stepping = false; // a step towards that guard turns them, and is ended before they aim
    double turn_from = NEVER, turn_seen = 0, turn_off = 0; // turning to a guard before they aim: since when, last seen to turn, how far off then
    int arounds = 0, hits = 0; // steps to a place with a clear line of sight, for this guard; bullets of your partner in them
    std::vector<std::array<float, 4>> stood; // the places of those steps
    double next_facing = 0; // which way they face while no order is left, for the log
    std::array<float, 4> free_at{}; // where the line to that guard is free
    int asides = 0; // times they went to one, for this guard
    struct Bomb { // your sticky bomb, on a door that only opens with explosives
        u32 request = 0; // the one for their hand is being made
        Handle prop{};
        u64 model = 0;
        std::array<float, 4> at{}, out{}; // where it goes on the door; from the door towards them
        double stepped = NEVER, turning = NEVER; // the last step to its middle; the turn to face it
        bool faces = false;
        double pressed = NEVER, laid = NEVER; // when their hand goes to the door, and when it was put there
        double asked = NEVER, loaded = NEVER; // the model of your own bomb
        bool known = false;
    };
    std::optional<Bomb> bomb;
    double next_aside = 0;
    double next_track = 0, track_from = NEVER; // where everyone is, for the log
    std::array<float, 4> track_zero{}, walls_at{};
    int walls = 0; // 1: to be measured high up, 2: low down
    std::string holds; // what was in your partner's hands last
    std::set<u64> later; // guards it didn't work with once: tried again after the others
    const char* part = ""; // of the guard, where the shot goes
    int part_now = -1, missed = 0; // which one of them that is; shots at this guard that hit nothing of them
    unsigned parts_missed = 0; // those tried without a hit, one bit for each pair
    bool hit = false; // a bullet of your partner reached this guard
    std::array<float, 4> spot{}; // where they aim
    double next_blocked = 0, next_unturned = 0, passing = 0; // passing: since when they walk on for a better place to shoot from
    bool drawn = false, pressed_on = false; // the gun put in their hands; told a second time to fire
    bool single = false, other_side = false; // one door is all: your order to unlock it; tried from its other side as well
    bool asked_straight = false;
    std::optional<Handle> straight; // whom the mod told to walk through people, not around them
    int near = 0; // people at the thing now
    bool from_outside = true; // not at any place or door yet
    std::string answers; // of the places tried
    size_t dictionary = 0; // of those the clip can be in
    double clip_from = NEVER, next_away = 0;
    std::optional<Handle> guard, hunted;
    std::vector<Handle> chosen; // without a panel or recorder: the guards your partner takes, the others are yours
    double line_from = NEVER; // someone stands between them and that guard since
    double breather = 0, next_look = 0, next_people = 0, next_push = 0;
    bool inside = false; // they went through a door: ways found from outside say nothing any more
    bool sent_on = false; // in an open door they stood still in
    bool in_door = false; // a guard came between while they went through a door
    std::map<u64, double> through; // people they can walk through
    bool hunt = false; // no panel or recorder: the guard himself
    double next_walk = 0, hunt_from = 0;
    int unreached = 0;
    std::set<u64> people, wounded, shut; // people looked at, guards dealt with, doors that stay locked
    int opened = 0, panels = 0, tapes = 0, put_away = 0;
};
// Before you give the order: the way in is looked for as soon as you come near a store.
struct Scouting {
    u32 site = 0;
    Securing with; // the thing, the doors and the places, as for the order itself
    size_t at = 0; // the place asked for
    int path = -1, tries = 0;
    double next = 0, from = 0;
    bool over = false;
    struct Way { std::array<float, 4> to{}, from{}; double walk = 0; bool leads = false; }; // from: where your partner was then
    std::vector<Way> ways;
    std::vector<std::array<float, 4>> none; // places without a way
    std::array<float, 4> asked_from{};
    std::optional<std::pair<int, int>> besides; // looked for while they are busy with this one: the way to what comes after it
    double look_again = 0;
    std::string words = "waiting for the store to load";
};
struct State {
    std::optional<Scouting> scouting, scouted; // the second: of the other thing there, from when that was the nearest
    struct Till { int left = -1, full = 0; double fell = -100; std::set<u64> around; };
    std::set<u64> put_down; // guards your partner took out
    struct Loose { u32 site; int till; Handle what; int worth; u32 item; bool given_up; std::array<float, 4> at{}; double seen = 0; }; // money somebody took out of a till
    u32 till_site = 0;
    int till_turn = 0;
    std::map<int, Till> tills;
    std::vector<Loose> loose;
    bool menu_moved = false; // the partner's menu floats in front of you, in first person
    std::string route_words; // of the store you are at, for the menu
    double next_route_words = 0;
    std::array<std::string, 9> pads, keys; // the button and key for each order, see Act
    int asking = -1; // the order the menu waits for a key for
    double asking_from = 0, asked_at = -10, note_until = 0;
    std::string asking_note; // instead of the button, for a moment: why it wasn't taken
    int noted_for = -1;
    double next_page = 0;
    std::string page_told; // what the page in the pause menu knows
    bool asking_free = false; // the key that chose the row is up again
    std::map<std::string, bool> on{{"trunk", false}, {"clothes", false}, {"always", false}, {"loot", false}, {"boot", false}, {"together", false}, {"masks", false}, {"first", false}, {"seat", false}, {"rob", false}, {"secure", false}, {"glow", false}, {"glow_things", false}, {"own_tills", false}, {"secure_page", false}, {"locked_stops", false}, {"no_popups", false}, {"plant", false}, {"map", false}, {"layouts", false}, {"debug", false}, {"debugging", false}}; // off until you turn them on
    std::map<u64, int> tracked; // the number everyone near has in the log and on the live map
    struct Does { std::string text; double next = 0; };
    std::map<int, Does> does; // what each guard did last, by that number
    std::string layout = "off"; // what layouts.hpp is doing
    struct Map { // the live map, see live_map.hpp
        struct Row { std::array<float, 4> at{}; double turn = 0; std::vector<int> far; int round = 0; };
        std::array<Row, 4> rows; // around you high up and low down, and around your partner
        std::array<float, 4> from{};
        double turn = 0, next = 0;
        std::vector<int> found;
        int next_ray = 0, rounds = 0;
        bool running = false;
        std::string words = "off";
    } map;
    bool r3_down = true; // R3 while aiming
    int look = THIRD;
    bool optic = false;
    double aimed = NEVER, leave_first = NEVER, click_till = NEVER;
    bool wall = false; // right in front of you in first person: you can't shoot
    double next_fov = 0;
    double next_wall = 0;
    double next_watch = 0; // of your partner's bags
    struct RushHint { bool on; };
    std::map<u32, int> best_way; // by clip: how that animation could be seen
    struct Alert { double turn, fill, strength; }; // how far round to the right of where you look, in degrees; 0 to 1
    struct Fading { std::array<float, 4> at; double from; };
    std::optional<Fading> fading; // the bar goes away after the shot
    int order_noted = -1; // what the settings say: is there an order?
    bool mend_partner = false;
    std::optional<Alert> alert; // the guard they are about to shoot
    std::vector<Handle> glowing; // the guards your partner chose, while the game has them lit up for us
    std::vector<Handle> no_blue; // of those, the ones kept out of the blue of focus mode by us
    std::vector<Handle> painted; // the guards focus mode paints pink for us
    double blue_said = NEVER, colours_said = NEVER; // for the log: a guard coloured again, and the colours in focus mode
    std::vector<Handle> watched; // the guards that stood in the room at the last order, for the log: who took them down
    double last_shot_ago = 0, order_over = NEVER, shot_said = NEVER; // for the log: your partner's shots, also after an order
    struct Notice { std::string text; double from = 0; };
    std::string hidden_text; // the last one the switch "Hide text popups" kept off the screen
    std::optional<Notice> notice; // a few small words near the bottom of the screen, for a moment
    std::optional<RushHint> rush_hint; // while you aim at your partner with empty hands
    bool rush_down = true;
    struct Side { u64 at; std::array<float, 2> was, is; std::pair<int, int> of; };
    std::optional<Side> side; // the place for a case, turned to the other side of it
    int no_wall = 0;
    double third_by = NEVER; // by when it should be third person
    double l3_at = NEVER, r3_at = NEVER, click_at = NEVER, tap_from = NEVER, ask_at = NEVER; // left stick with the right one is Focus, not a click for the view
    bool game_down = false, blocking = false, reset_cam = false;
    double clock = 0;
    double awake = 0; // the same, but it stands still during cutscenes
    std::deque<std::string> queue; // the log takes 16 lines a tick
    std::map<std::string, std::string> last_status;
    std::map<std::string, bool> broken;
    std::string part = "trunk";
    // the wheel's own data
    u64 image = 0, pool_heap = 0, pool_first = 0, pool_stride = 0;
    std::map<u32, Found> found;
    double trunk_seen = NEVER; // when the trunk wheel was last seen open
    bool wheel_is_open = false; // any page of it, at the last look
    bool was_open = false;
    // the wheel
    bool kit_ok = true;
    std::map<int, std::string> input_from; // of each action, what its last press came from
    int on_keys = -1; // what was used last; -1 until something is
    double last_key = NEVER, next_device = 0;
    std::string button = "triangle";
    std::optional<View> view;
    double next_wheel = 0;
    bool set_down = true, equip_down = true;
    std::optional<Queued> queued; // quick equip was pressed: at the time to take the guns, once the wheel is closed
    bool first_known = false;
    Pair shown;
    u32 shown_for = 0; // whose tiles
    bool was_on[3]{}; // the tile's gun was on you: only then does it leave the tile when it leaves you
    std::optional<double> gone_at[3];
    std::string last_seen; // the highlight at the last look: just after you move it can still be the last tile's gun
    bool wheel_before = false, new_wheel = false;
    double equip_time = NEVER; // when quick equip last took guns
    // guns
    std::map<Guid, int> seen_at; // gun id -> the slot it was last carried in
    std::map<u32, std::map<u32, int>> orders;
    double order_again = 0;
    std::optional<Fetch> fetch;
    std::optional<std::map<u32, double>> my_guns; // weapon -> when it was last on you
    std::map<u32, int> my_slots; // weapon -> the slot it was in
    std::optional<Stow> stow[3]; // slots you emptied into the trunk
    std::optional<Stowed> stowed; // what they were just told to stow
    bool stow_off = false; // a gun got lost: never again this session
    // clothes
    std::optional<Change> change;
    std::optional<Dressing> dressing;
    std::optional<MineBefore> mine_before;
    bool mine_changed = false;
    std::map<u32, u32> last_given;
    std::map<u32, std::map<u32, double>> skip_outfit; // unloaded/broken slots put on cooldown
    std::set<u32> logged_slots;
    bool forced = false; // the button in the menu
    double next_look = 0;
    // bags
    std::map<u32, int> size_known;
    std::map<u32, u32> kit_known; // a piece of clothing > its category
    double items_seen = NEVER, next_mask = 0, next_heads = 0;
    bool items_wheel = false;
    std::optional<u64> my_mask; // the mask that hides your face, 0 for none
    std::set<u32> my_clothes;
    std::optional<MaskEvent> mask_event;
    std::optional<Masking> masking;
    Handle near_boot{}; // the vehicle found by looking around
    double next_search = 0;
    std::set<u32> bag_items{0x0F8B3AA4, 0x970D49AE}; // Lucia's, Jason's: what a stash bag is in an inventory; others are added when seen
    std::optional<Handing> handing;
    std::map<Guid, SeenBag> bags_seen;
    bool forced_bag = false, forced_stow = false; // the buttons in the menu
    std::optional<Stowing> stowing;
    std::optional<BootSeen> boot_seen;
    double mine_less = NEVER, boot_more = NEVER; // when you last had a bag less, and the boot one more
    std::optional<std::set<u32>> bag_places; // the places a stash bag fits in; the game's own list, read once
    // passenger seat
    bool menu_open = false, l2_down = true;
    double right_from = NEVER, right_at = NEVER; // D-pad right: held since, last seen down
    bool compared = false;
    std::map<int, std::string> rows; // orders of ours your partner could get while the menu is open: which one, and its words
    // the page of the menu with ours, see crims_menu.hpp
    struct Row { u32 kind; int prompt; double from; bool drawn; int tries; };
    std::map<int, Row> made; // the rows that are up
    bool crims = false, crims_done = false, crims_down = true, keep_crims = false; // our page is open; no more of ours until the menu closes
    double crims_from = NEVER, next_theirs = 0;
    std::vector<int> theirs; // the game's own rows when the menu opened
    bool swept = false; // rows left by an older version are gone
    std::string kept;
    u32 like = 0, crims_number = 0; // the row ours are placed like; the number of the button
    bool like_floats = true; // whether the game's rows floated before the Crims page took over
    Handle moved_over; // the vehicle your partner drives by the game's order, while L2 had them move over
    int drive_prompt = 0; // "You drive" for them, when the game doesn't have it in the menu then
    bool cross_down = false;
    double menu_at = 0; // when the menu opened
    double wheel_by = NEVER; // on their way back to the wheel
    Handle speaker, listener; // who answers whom, when the first line is over
    u32 answer = 0;
    double answer_from = 0;
    bool other_down = false;
    std::optional<Seating> seating;
    struct Shine { Handle it; bool kept = false, painted = false; double said = NEVER; }; // a thing that glows; we keep focus mode's colour off it; focus mode paints it pink for us
    Shine shine_car, shine_door, shine_loot;
    struct Aim { u32 site = 0; int kind = 0, number = 0; std::array<float, 4> at{}; bool found = false, told = false, linked = false; double next = 0; }; // what your partner goes for in a store. Kind 0: money that lies at till `number`
    std::optional<Aim> lit_loot; // the one that glows now, or would if its thing was found
    bool clock_tried = false, clock_on = false; // see sync_picture_clock
    std::string clock_why;
    double clock_from = 0;
    u32 clock_frames = 0;
    bool quiet = false, quiet_held = false; // see sync_quiet_gun; the trigger is down now
    double quiet_from = 0, quiet_till = NEVER;
    int quiet_pulls = 0;
    Handle picked; // the car the order would be about now
    double next_pick = 0;
    bool shine_yours = false; // that car is the player's own
    std::optional<Securing::Door> meant; // the door your partner opens, or the one the row in the menu is about
    std::array<float, 4> meant_from{}; // where you were when that one was looked up
    std::optional<Securing::Door> lit_door; // the one that glows now: shine_door.it is only good for one frame
    const char* door_why = "";
    bool tri_unlock_down = false;
    double unlock_clear_until = NEVER;
    Handle unlock_clear_veh;
    bool call_out = false, mend_group = true;
    double mend_at = NEVER; // when to see to it that your partner follows you again
    double next_seating = 0, rows_at = NEVER;
    // rob the place
    bool menu_opened = false, r2_down = true;
    // the security of a store
    struct Choice { int act; const char* words; int what; }; // of the page of the security order: on whose button, and which parts of it
    std::vector<Choice> secure_choices; // empty: one order, no page
    bool secure_page = false; // it is open
    std::array<bool, 9> choice_down{};
    std::string chosen_last = "nothing yet";
    std::string lock_last = "nothing yet"; // the order that stopped at a locked door
    bool secure_down = true, unlock_down = true;
    std::optional<Securing> securing;
    struct Planted { // on a door, until you blow it
        u64 door = 0;
        Handle prop{};
        std::array<float, 4> at{}, out{};
        u32 whose = 0; // the one who paid for it
        double blown = NEVER, open_since = NEVER; // blown: the last try
        int tries = 0; // explosions so far, each stronger than the one before
        bool seen = false;
        double since = 0, tap_from = NEVER; // on the door since; your detonate button is down since
        bool tap_off = false, key_down = true; // that press was for something else
    };
    std::optional<Planted> planted;
    // what it is doing, on the screen
    struct Note { double at; std::string text; };
    std::deque<Note> notes;
    std::vector<std::string> facts;
    struct Mark { float at[3]; std::string text; int look; }; // look: 0 a case, 1 the one they are at, 2 put off, 3 skipped, 4 where they walk to
    std::vector<Mark> marks;
    struct Spot { float x = 0, y = 0; std::string text; int look = 0; }; // on the screen; look: 4 the way, 5 the straight line
    std::vector<Spot> spots;
    double next_facts = 0;
    bool debug_key = true;
    std::vector<std::array<float, 4>> way_points;
    std::string path_text;
    int path = -1;
    double path_from = NEVER;
    std::optional<Robbing> robbing;
    struct Limit { u64 at; u32 was, is; size_t size; };
    std::vector<Limit> limits; // of the game's, raised for one grab
    // main
    double next_trunk = 0, next_clothes = 0, next_loot = 0, next_boot = 0, slow_after = 0, next_stats = 10;
    std::map<std::string, double> speed_parts; // what each part of this mod took, in seconds, see note_speed
    double speed_at = 0, speed_time = 0;
    int speed_frames = 0;
    bool speed_first = false;
    u32 played = 0;
    bool drawn = false;
};
static State S;

// One switch over everything that is only for testing: the log, the debug view, the live map, the list of stores.
static bool debugging() { return S.on["debugging"]; }
static void say(const std::string& text)
{
    if (!debugging() && text.rfind("Better Crims ", 0) != 0 && text.find("turned off:") == std::string::npos && text.find("failed") == std::string::npos)
        return;
    if (S.queue.size() < 300)
        S.queue.push_back(("[BC] " + text).substr(0, 250));
    if (S.on["debug"]) {
        static const char* TELLING[] = {"rob: ordered", "rob: over", "rob: nothing comes", "the glass", "their bag is full", "handing you", "rob: you have the bag", "rob: another bag", "secure: ", "can't hand", "sends them outside", "didn't happen", "did not happen", "loot: you filled", "loot: waiting", "loot: handing", "loot: your partner has"};
        if (std::any_of(std::begin(TELLING), std::end(TELLING), [&](const char* t) { return text.find(t) != std::string::npos; })) {
            S.notes.push_back({S.clock, text.substr(text.find(": ") + 2, 74)});
            if (S.notes.size() > 5)
                S.notes.pop_front();
        }
    }
}

// Why the mod is or isn't acting, logged when it changes.
static void status(const std::string& key, const std::string& text)
{
    if (S.last_status[key] != text) {
        S.last_status[key] = text;
        say(key + ": " + text);
    }
}

// Every message of the mod: small words over the bottom of the screen, in the style of the game's own prompts. They take no buttons and
// stop nothing: the game's own hint box covered the screen and held you in place (seen in game). What can't be drawn is a subtitle.
constexpr double NOTICE_FADE = 0.3, NOTICE_TOP = 800; // over the subtitles, also when those have three lines
static double notice_time(const std::string& text) { return text.size() > 30 ? 5.5 : 3.5; }
// fault: something broke or got lost, that is shown with "Hide text popups" on as well.
static void show(const std::string& text, bool fault = false)
{
    if (S.on["no_popups"] && !fault) {
        S.hidden_text = text;
        return say("text, hidden: " + text);
    }
    if (!S.kit_ok || !ui::ready()) {
        say("text: " + text + " (as a subtitle, the mod can't draw here)");
        return host::subtitle(text);
    }
    say("text: " + text);
    std::string words = text;
    for (char& c : words)
        c = c >= 'a' && c <= 'z' ? static_cast<char>(c - 32) : c;
    const bool there = S.notice && S.notice->text == words && S.clock - S.notice->from < notice_time(words) - NOTICE_FADE;
    S.notice = State::Notice{words, there ? S.clock - NOTICE_FADE : S.clock}; // no blinking when it is said again
}

// A game call that fails turns off the half that needed it, instead of trying forever.
static Ret call(const char* name, const char* sig, std::initializer_list<Arg> args = {})
{
    Ret out;
    std::string why;
    out.ok = host::call(name, sig, args.begin(), args.size(), out, why);
    if (!out.ok) {
        out = Ret{};
        if (!S.broken[S.part]) {
            S.broken[S.part] = true;
            say(S.part + " turned off: " + name + " failed: " + why);
            show("Better Crims: " + S.part + " turned off, see crims.log", true);
        }
    }
    return out;
}

static bool exists(Handle entity) { return entity.valid() && call("ENTITY::DOES_ENTITY_EXIST", "h->b", {entity}).yes(); }

static double apart(Handle a, Handle b) // in metres, below 0 when it can't be told
{
    const Ret p = call("ENTITY::GET_ENTITY_COORDS", "h,b->v3", {a, true}), q = call("ENTITY::GET_ENTITY_COORDS", "h,b->v3", {b, true});
    if (!p.ok || !q.ok)
        return -1;
    float x[4], y[4];
    std::memcpy(x, p.r, 16);
    std::memcpy(y, q.r, 16);
    return std::sqrt(std::pow(double(x[0]) - y[0], 2) + std::pow(double(x[1]) - y[1], 2) + std::pow(double(x[2]) - y[2], 2));
}
static bool near_to(Handle a, Handle b, double metres)
{
    const double d = apart(a, b);
    return d >= 0 && d <= metres;
}

static bool in_vehicle(Handle ped) { return call("PED::IS_PED_IN_ANY_VEHICLE", "h,b,b,b->b", {ped, false, false, false}).yes(); }
static bool in_cutscene() { return call("ANIMSCENE::_IS_CUTSCENE_PLAYING", "->b").yes(); }
static bool swapping() { return call("PLAYER::_GET_PLAYER_CHARACTER_SWAP_ACTIVE", "->b").yes(); }
static u32 player_is() { return call("PLAYER::_GET_PLAYER_CHARACTER_HASH", "i32->u32", {0}).u(); }
static Handle player_ped() { return call("PLAYER::GET_PLAYER_PED", "i32->h", {0}).h(); }

// the wheel's own data (only read) ----------------------------------------------------------------

constexpr u64 OBJECTS = 0x9E24948, HEAPS = 0xABC3C30; // the game's table of named script objects, and where they live
constexpr u32 WHEEL_APP = static_cast<u32>(-804434849), WHEEL_ROOT = 0xAAE9639C; // the second is "WeaponWheelRoot"
constexpr int TRUNK_PAGE = 5, NORMAL_PAGE = 4; // the normal weapon wheel
constexpr double JUST_USED = 5; // seconds after the trunk wheel closes in which something new on you came from the trunk

static bool peek(u64 at, void* to, size_t size) { return at >= 0x10000 && host::read(at, to, size, false); }

// Looking a name up is slow, so what stays put is remembered and looked up again only now and then.
constexpr double LOOK_AGAIN = 3, SEARCH_AGAIN = 120; // seconds a found object's handle is trusted, and its place in the names
constexpr double NOT_THERE = 0.5; // seconds before looking again for one that isn't there

static u64 image_base()
{
    if (S.image == 0)
        S.image = call("VISE::_GAME_IMAGE_BASE", "->u64").q();
    return S.image;
}

// Where the pool keeps the address of the object a wrapper stands for, 0 when it has none.
static u64 entry_of(u64 wrapper)
{
    u32 handle = 0;
    if (wrapper == 0 || !peek(wrapper + 0x4C0, &handle, 4) || handle == 0)
        return 0;
    return S.pool_first + ((handle >> 4) & 0xFFFFFF) * S.pool_stride;
}

// The wrapper of a named script object, 0 when there is no such object.
static u64 look_up(u32 name)
{
    if (image_base() == 0)
        return 0;
    Buf<16> map;
    u64 heap = 0;
    if (!peek(S.image + OBJECTS, map.d, 16) || !peek(S.image + HEAPS, &heap, 8))
        return 0;
    if (S.pool_heap != heap) {
        Buf<0x20> pool;
        if (!peek(heap + 0x1608, pool.d, 0x20))
            return 0;
        S.pool_heap = heap, S.pool_first = pool.q(8), S.pool_stride = pool.u(0x14);
    }
    const u32 blocks = map.u(0);
    const u64 first = map.q(8);
    if (blocks > 4096)
        return 0;
    static Buf<10 * 0x190> bytes;
    for (u32 i = 0; i < blocks; i += 10) {
        const u32 many = std::min(10u, blocks - i);
        if (!peek(first + u64(i) * 0x190, bytes.d, many * 0x190))
            continue;
        for (u32 n = 0; n < many * 16; n++) {
            const u32 at = n / 16 * 0x190, k = n % 16;
            if (bytes.u(at + 0x10 + k * 0x18) == name && bytes.d[at + k] < 0x80)
                return bytes.q(at + 0x18 + k * 0x18);
        }
    }
    return 0;
}

// The first `size` bytes of a script object's fields. Objects move, so where it is now is read on every use.
static bool fields(u32 name, void* to, size_t size)
{
    auto known = S.found.find(name);
    if (known == S.found.end() || S.clock >= known->second.till) {
        Found f;
        f.search = S.clock + SEARCH_AGAIN;
        if (known != S.found.end() && known->second.entry != 0 && S.clock < known->second.search)
            f.wrapper = known->second.wrapper, f.search = known->second.search;
        else
            f.wrapper = look_up(name);
        f.entry = entry_of(f.wrapper);
        f.till = S.clock + (f.entry == 0 ? NOT_THERE : LOOK_AGAIN);
        S.found[name] = f;
        known = S.found.find(name);
    }
    u64 at = 0;
    if (known->second.entry == 0 || !peek(known->second.entry, &at, 8))
        return false;
    return peek((at & 0x00FFFFFFFFFFFFFFull) + 8, to, size); // the top byte of the address is a tag
}

// Is the trunk wheel open.
static bool app_open()
{
    Buf<0x18> app;
    S.wheel_is_open = fields(WHEEL_APP, app.d, app.size) && app.d[0x10] == 1;
    return S.wheel_is_open && app.i(0x14) == TRUNK_PAGE;
}

// Is a weapon wheel open at all, on whatever page.
static bool any_wheel()
{
    Buf<0x18> app;
    return fields(WHEEL_APP, app.d, app.size) && app.d[0x10] == 1;
}

// Is the trunk wheel open, and which of its weapon tiles is highlighted.
static bool trunk_wheel(std::optional<int>& tile)
{
    const bool open = app_open();
    if (open && !S.was_open)
        S.found.erase(WHEEL_ROOT); // just opened: what was remembered may be from the last time
    S.was_open = open;
    if (!open)
        return false;
    S.trunk_seen = S.awake;
    Buf<0x104> root;
    if (fields(WHEEL_ROOT, root.d, root.size) && root.d[0x100] == 1)
        tile = root.i(0xF4);
    return true;
}

// The same for the normal weapon wheel. It has the same tiles in the same places.
static bool normal_wheel(std::optional<int>& tile)
{
    Buf<0x18> app;
    if (!S.wheel_is_open || !fields(WHEEL_APP, app.d, app.size) || app.d[0x10] != 1 || app.i(0x14) != NORMAL_PAGE)
        return false;
    if (S.new_wheel)
        S.found.erase(WHEEL_ROOT); // just opened: what was remembered may be from the last time
    Buf<0x104> root;
    if (fields(WHEEL_ROOT, root.d, root.size) && root.d[0x100] == 1)
        tile = root.i(0xF4);
    return true;
}

static bool trunk_just_used() { return S.awake - S.trunk_seen <= JUST_USED; }

// preferred guns ----------------------------------------------------------------------------------

static std::string gun_key(const char* kind, int k, u32 character) { return std::string(kind) + std::to_string(k) + "_" + who(character); }

// The guns saved for a character: "slot" = the ones you chose, "last" = the ones they carried last.
static Pair saved_guns(const char* kind, u32 character)
{
    Pair result;
    for (int k = 1; k <= 2; k++) {
        std::string saved;
        if (host::get(gun_key(kind, k, character), saved))
            result[k] = static_cast<u32>(std::strtoul(saved.c_str(), nullptr, 16));
    }
    return result;
}

static void save_gun(const char* kind, int k, u32 character, u32 weapon) { host::set(gun_key(kind, k, character), fmt("%08X", weapon)); }

constexpr int HIGHLIGHT = -2040681761; // where the game notes the highlighted wheel item, on the player's ped
static int slot_of_tile(int tile) { return tile == 6 ? 1 : tile == 4 ? 2 : 0; } // left, bottom
static u32 highlighted(Handle ped) { return call("PED::_GET_PED_BLACKBOARD_SCRIPT_HASH", "h,i32->u32", {ped, HIGHLIGHT}).u(); }
static bool is_longarm(u32 weapon) { return call("WEAPON::_IS_WEAPON_A_LONGARM", "u32->b", {weapon}).yes(); }

// Triangle: this gun is the slot's preferred gun, or no longer. There is one of each gun, so it can't be in both slots.
static void choose(u32 character, int slot, u32 weapon)
{
    const Pair chosen = saved_guns("slot", character);
    std::string text;
    if (chosen[slot] == weapon) {
        host::remove(gun_key("slot", slot, character));
        text = fmt("%s: no preferred gun for slot %d", who(character), slot);
    } else {
        if (chosen[3 - slot] == weapon)
            host::remove(gun_key("slot", 3 - slot, character));
        save_gun("slot", slot, character, weapon);
        text = fmt("%s: %s is preferred for slot %d", who(character), name_of(weapon).c_str(), slot);
    }
    say("wheel: " + text);
    if (!S.kit_ok || !ui::ready())
        show(text);
}

// Triangle on a PlayStation pad, Y on an Xbox pad, F on the keyboard (VODKA's key for that button).
// Every one of them can be changed in the menu. Without a key of its own an order listens to the controller alone; the launchers
// make controller buttons of the keyboard and mouse, so there it is the key you have for that button.
enum Act { PREFER, EQUIP, VIEW, CRIMS, SEAT, ROB, SECURE, RUSH, UNLOCK, ACTS };
static_assert(std::tuple_size_v<decltype(State::pads)> == ACTS);
struct Bind { const char *id, *name, *pad, *key; std::vector<const char*> pads; };
static const std::vector<const char*> ALL_PADS = {"TRIANGLE", "CIRCLE", "CROSS", "SQUARE", "LB", "RB", "LT", "RT", "L3", "R3", "DPAD_UP", "DPAD_DOWN", "DPAD_LEFT", "DPAD_RIGHT"};
static const Bind BINDS[ACTS] = {
    {"prefer", "Set preferred gun", "TRIANGLE", "F", ALL_PADS},
    {"equip", "Quick equip", "DPAD_LEFT", "LEFT", ALL_PADS},
    {"view", "First person", "R3", "", ALL_PADS},
    {"crims", "Crims menu", "RT", "", {"LT", "RT", "L3", "R3"}}, // the others give the game's own orders in that menu
    {"seat", "Passenger seat", "CROSS", "", {"TRIANGLE", "CIRCLE", "CROSS", "SQUARE"}}, // on a page of ours: the game's rows for these are free
    {"rob", "Rob the place", "TRIANGLE", "", {"TRIANGLE", "CIRCLE", "CROSS", "SQUARE"}},
    {"secure", "Disable the security", "CIRCLE", "", {"TRIANGLE", "CIRCLE", "CROSS", "SQUARE"}},
    {"rush", "Rush", "RT", "", ALL_PADS},
    {"unlock", "Unlock a door", "SQUARE", "", {"TRIANGLE", "CIRCLE", "CROSS", "SQUARE"}},
};
static const char* const PAD[] = {"A", "B", "X", "Y", "LB", "RB", "LT", "RT", "DPAD_UP", "DPAD_DOWN", "DPAD_LEFT", "DPAD_RIGHT"};
// What the game could do with D-pad left in its wheel. Which one it is isn't in the files, so the log says it.
static const char* const WHEEL_ACTIONS[] = {"TRAY_LEFT", "TOGGLE_FLASHLIGHT", "TOGGLE_SUPPRESSOR", "CHANGE_AMMO", "TOGGLE_STATS_ALT", "DROP_TARGET", "ENTER_MODIFY_MODE"};

// "triangle", "y" or "key": the button to show.
static std::string shown_button()
{
    if (S.clock < S.next_device)
        return S.button;
    S.next_device = S.clock + 0.1;
    // Keys first: VODKA also turns keys into pad buttons. The right stick isn't asked: it can be the mouse.
    if (host::any_key())
        S.on_keys = 1, S.last_key = S.clock;
    else if (S.clock - S.last_key > 0.3 && (std::any_of(std::begin(PAD), std::end(PAD), host::pad_down) || std::abs(host::pad_axis("LX")) > 0.3 || std::abs(host::pad_axis("LY")) > 0.3))
        S.on_keys = 0;
    const std::string pad = host::pad_type();
    // "generic" is what it says for a DualSense here: an Xbox pad is known to XInput, a DualSense isn't
    S.button = S.on_keys == 1 || pad == "none" ? "key" : pad == "xbox" || pad == "nintendo" ? "y" : "triangle";
    status("button", S.button + " (pad " + pad + ", " + host::pad_about() + ")");
    return S.button;
}

static bool own_key(Act act) { return !S.keys[act].empty() && (S.on_keys == 1 || S.button == "key"); }

// The game's own names for the buttons, all of them read by its scripts during play. Whatever launcher runs the game has to hand it the
// buttons, or it couldn't be played: so what the game sees counts too, where the launcher's controller can't be seen from outside, or it
// has a keyboard and mouse of its own (Tequila). Up on the D-pad and L3 aren't known.
struct GameButton { const char *pad, *other; std::vector<const char*> actions; };
static const std::vector<GameButton> GAME_BUTTONS = {
    {"TRIANGLE", "Y", {"INPUT_SCRIPT_RUP", "INPUT_CONTEXT_Y"}}, {"CIRCLE", "B", {"INPUT_SCRIPT_RRIGHT", "INPUT_CONTEXT_B"}}, {"CROSS", "A", {"INPUT_SCRIPT_RDOWN", "INPUT_CONTEXT_A"}}, {"SQUARE", "X", {"INPUT_CONTEXT_X"}},
    {"LB", "L1", {"INPUT_SCRIPT_LB"}}, {"RB", "R1", {"INPUT_SCRIPT_RB"}}, {"LT", "L2", {"INPUT_SCRIPT_LT", "INPUT_CONTEXT_LT", "INPUT_AIM"}}, {"RT", "R2", {"INPUT_SCRIPT_RT", "INPUT_CONTEXT_RT", "INPUT_ATTACK"}},
    {"R3", "RS", {"INPUT_SCRIPT_RS"}}, {"DPAD_DOWN", "DOWN", {"INPUT_SCRIPT_PAD_DOWN"}}, {"DPAD_LEFT", "LEFT", {"INPUT_SCRIPT_PAD_LEFT"}}, {"DPAD_RIGHT", "RIGHT", {"INPUT_SCRIPT_PAD_RIGHT"}},
};
static const char* game_sees(const std::string& pad) // the name it is down under, or nullptr
{
    for (const GameButton& b : GAME_BUTTONS)
        if (pad == b.pad || pad == b.other)
            for (const char* action : b.actions)
                if (call("PAD::IS_CONTROL_PRESSED", "i32,u32->b", {0, host::joaat(action)}).yes())
                    return action;
    return nullptr;
}
static bool button_down(const char* pad) { return host::pad_down(pad) || game_sees(pad) != nullptr; }

// Is the button or key for this down? With a key of your own the button that the launcher makes of other keys doesn't count.
static bool is_down(Act act)
{
    const std::string& key = S.keys[act];
    if (!key.empty() && host::key_down(key.c_str())) {
        S.input_from[act] = "your key";
        return true;
    }
    // Its row in the menu, chosen with whatever the game takes for it.
    if (const auto row = S.made.find(act); row != S.made.end() && !row->second.drawn && row->second.prompt > 0 && call("PLAYER::_GET_HAS_INTERACTION_BEEN_COMPLETED", "i32->b", {row->second.prompt}).yes()) {
        S.input_from[act] = "the game: its row was chosen";
        return true;
    }
    if (S.on_keys == 1 && !key.empty())
        return false;
    if (host::pad_down(S.pads[act].c_str())) {
        S.input_from[act] = "the controller";
        return true;
    }
    if (act == VIEW && host::pad_type() != "none") // counted in frames there: one source only
        return false;
    const char* action = game_sees(S.pads[act]);
    if (action)
        S.input_from[act] = std::string("the game: ") + action;
    return action != nullptr;
}
// For the log and the debug view: where the last press for this came from.
static std::string input_from(Act act)
{
    const auto at = S.input_from.find(act);
    return at == S.input_from.end() ? "nothing yet" : at->second;
}
static bool uses(Act act, const char* pad) { return !own_key(act) && S.pads[act] == pad; }

// The words for a button or key: on the screen short, in the menu for every controller.
static std::string key_words(const std::string& key)
{
    static const std::map<std::string, std::string> WORDS = {{"MOUSE1", "LMB"}, {"MOUSE2", "RMB"}, {"MOUSE3", "MMB"}, {"MOUSE4", "M4"}, {"MOUSE5", "M5"}, {"PAGEUP", "PGUP"}, {"PAGEDOWN", "PGDN"}, {"CAPSLOCK", "CAPS"}};
    const auto at = WORDS.find(key);
    return at == WORDS.end() ? key : at->second;
}
static std::string pad_words(const std::string& pad, bool xbox)
{
    static const std::map<std::string, std::pair<const char*, const char*>> WORDS = {{"TRIANGLE", {"TRIANGLE", "Y"}}, {"CIRCLE", {"CIRCLE", "B"}}, {"CROSS", {"CROSS", "A"}}, {"SQUARE", {"SQUARE", "X"}},
        {"LB", {"L1", "LB"}}, {"RB", {"R1", "RB"}}, {"LT", {"L2", "LT"}}, {"RT", {"R2", "RT"}}, {"L3", {"L3", "LS"}}, {"R3", {"R3", "RS"}},
        {"DPAD_UP", {"UP", "UP"}}, {"DPAD_DOWN", {"DOWN", "DOWN"}}, {"DPAD_LEFT", {"LEFT", "LEFT"}}, {"DPAD_RIGHT", {"RIGHT", "RIGHT"}}};
    const auto at = WORDS.find(pad);
    return at == WORDS.end() ? pad : xbox ? at->second.second : at->second.first;
}
static std::string words_for(Act act) { return own_key(act) ? key_words(S.keys[act]) : pad_words(S.pads[act], S.button != "triangle"); }

// The picture for draw_hint, "=words" when there is none.
static std::string picture_for(Act act)
{
    if (S.button == "key" && !S.keys[act].empty())
        return S.keys[act] == "LEFT" ? "left_key" : "=" + key_words(S.keys[act]);
    const std::string& pad = S.pads[act];
    if (S.button == "triangle")
        return pad == "TRIANGLE" ? "triangle" : pad == "DPAD_LEFT" ? "ps_left" : "=" + pad_words(pad, false);
    static const std::map<std::string, const char*> PICTURES = {{"TRIANGLE", "btn_y"}, {"CIRCLE", "btn_b"}, {"CROSS", "btn_a"}, {"SQUARE", "btn_x"}, {"DPAD_LEFT", "btn_dpad_left"}, {"DPAD_RIGHT", "btn_dpad_right"}, {"DPAD_UP", "btn_dpad_up"}, {"DPAD_DOWN", "btn_dpad_down"}};
    const auto at = PICTURES.find(pad);
    return at == PICTURES.end() ? "=" + pad_words(pad, true) : at->second;
}

// Four buttons for the four orders of the Crims page. This order came last: where you had given its button to another one, it takes the
// one that is free.
static void settle_unlock()
{
    if (host::get("pad_unlock"))
        return;
    for (const char* pad : {"SQUARE", "TRIANGLE", "CIRCLE", "CROSS"})
        if (S.pads[SEAT] != pad && S.pads[ROB] != pad && S.pads[SECURE] != pad) {
            S.pads[UNLOCK] = pad;
            return;
        }
}
static void read_binds()
{
    for (int i = 0; i < ACTS; i++) {
        const Bind& b = BINDS[i];
        std::string is;
        const bool known = host::get(std::string("pad_") + b.id, is) && std::any_of(b.pads.begin(), b.pads.end(), [&](const char* p) { return is == p; });
        S.pads[i] = known ? is : b.pad;
        S.keys[i] = host::get(std::string("key_") + b.id, is) ? is : b.key; // "" is a choice too
    }
    settle_unlock();
}

// When a wheel opens, the game puts long guns that are new on you in its tiles: left before bottom, in the order of the
// character's own gun list (gamemodes f_9f745). For a pair whose slot 2 gun comes first in that list, that is the wrong way
// round. While this is true the plugin makes the game fill the bottom tile first.
static void set_first(bool bottom)
{
    if (bottom != S.first_known) {
        S.first_known = bottom;
        host::set("bottom_first", bottom);
        say(std::string("tiles: ") + (bottom ? "bottom" : "left") + " tile first");
    }
}

static Pair carried_slots(Handle ped);
static std::map<u32, int> list_order(u32 me, Handle ped, const Pair& needed);
static void update_first(u32 me, Handle ped, const Pair* mine);
static std::string equip_state(u32 me, Handle ped);
static void take_queued();
constexpr u32 EMPTY_TILE = 0xB46B86D2;

// What the two long gun tiles show. Where a gun hangs on the body does not tell (seen in game: the other way round). So this
// keeps the same books as the game (gamemodes f_9f745): when a wheel opens, a gun you still carry keeps its tile and new ones
// go in the free tiles, in the order of the gun list. In the open wheel a tile shows what you scroll it to.
static void place_guns(u32 me, Handle ped)
{
    const Pair mine = carried_slots(ped);
    if (S.shown_for != me)
        S.shown = {}, S.shown_for = me;
    for (int k = 1; k <= 2; k++)
        if (!mine.has(S.shown[k]))
            S.shown[k] = 0;
    std::vector<u32> fresh;
    for (int k = 1; k <= 2; k++)
        if (mine[k] && !S.shown.has(mine[k]))
            fresh.push_back(mine[k]);
    if (fresh.size() == 2) {
        auto order = list_order(me, ped, mine);
        std::stable_sort(fresh.begin(), fresh.end(), [&](u32 a, u32 b) { return order[a] < order[b]; });
    }
    const int first = S.first_known ? 2 : 1, second = 3 - first;
    for (const u32 weapon : fresh)
        S.shown[S.shown[first] == 0 ? first : second] = weapon;
    for (int k = 1; k <= 2; k++)
        S.was_on[k] = false, S.gone_at[k].reset();
    S.last_seen.clear();
}

static void sync_shown(Handle ped, int tile)
{
    const Pair mine = carried_slots(ped);
    for (int k = 1; k <= 2; k++) {
        const u32 weapon = S.shown[k];
        if (weapon == 0 || mine.has(weapon)) {
            S.was_on[k] = weapon != 0, S.gone_at[k].reset();
        } else if (S.was_on[k]) { // stowed, or only on its way to another gun
            const double since = S.gone_at[k].value_or(S.clock);
            S.gone_at[k] = since;
            if (S.clock - since >= 0.5)
                S.shown[k] = 0, S.gone_at[k].reset(), S.was_on[k] = false;
        }
    }
    const int slot = slot_of_tile(tile);
    const u32 item = slot ? highlighted(ped) : 0;
    const std::string seen = fmt("%d %u", tile, item);
    if (slot && item != 0 && seen == S.last_seen) {
        const u32 weapon = item == EMPTY_TILE ? 0 : item;
        if (weapon != S.shown[slot])
            S.shown[slot] = weapon, S.was_on[slot] = false, S.gone_at[slot].reset();
    }
    S.last_seen = seen;
}

static void log_wheel_actions()
{
    std::string seen;
    for (const char* action : WHEEL_ACTIONS) {
        const std::string name = std::string("INPUT_HUD_QUICK_SELECT_") + action;
        Ret out;
        std::string why;
        const Arg args[] = {0, host::joaat(name)};
        if (host::call("PAD::IS_CONTROL_PRESSED", "i32,u32->b", args, 2, out, why) && (out.ok = true, out.yes()))
            seen += " " + name;
    }
    status("quick equip", seen.empty() ? "the game does nothing known with it" : "the game also sees" + seen);
}

static void sync_wheel()
{
    S.part = "wheel";
    if (S.broken["wheel"] || !S.on["trunk"]) {
        S.view.reset(), S.queued.reset();
        set_first(false);
        return;
    }
    const std::string button = shown_button();
    const bool set = is_down(PREFER), equip = is_down(EQUIP);
    const bool set_pressed = set && !S.set_down, equip_pressed = equip && !S.equip_down;
    S.set_down = set, S.equip_down = equip;
    if (S.clock < S.next_wheel && !(set_pressed || equip_pressed))
        return;
    std::optional<int> tile;
    const bool trunk = trunk_wheel(tile);
    if (S.wheel_is_open != S.wheel_before)
        S.wheel_before = S.new_wheel = S.wheel_is_open;
    const bool open = trunk || normal_wheel(tile);
    S.next_wheel = S.clock + (open ? 0.1 : 0.25);
    S.view.reset();
    if (S.queued && any_wheel())
        S.queued->at = -1;
    else if (S.queued)
        take_queued();
    if ((!tile && !S.new_wheel) || swapping())
        return;
    const u32 me = player_is();
    const Handle ped = player_ped();
    if (!who(me) || !exists(ped))
        return;
    if (S.new_wheel) {
        S.new_wheel = false;
        place_guns(me, ped);
    }
    if (!tile)
        return;
    sync_shown(ped, *tile);
    if (!trunk) { // the normal wheel: only the stars. Its Triangle and D-pad belong to the game
        const Pair chosen = saved_guns("slot", me);
        View v;
        v.trunk = false;
        for (int k = 1; k <= 2; k++)
            v.stars[k] = chosen[k] != 0 && S.shown[k] == chosen[k];
        if (v.stars[1] || v.stars[2])
            S.view = v;
        return;
    }
    int slot = slot_of_tile(*tile);
    u32 weapon = slot ? highlighted(ped) : 0;
    if (weapon == 0 || !is_longarm(weapon))
        slot = 0, weapon = 0;
    if (set_pressed && slot)
        choose(me, slot, weapon);
    if (equip_pressed) {
        log_wheel_actions();
        if (equip_state(me, ped) == "ready") {
            S.queued = Queued{me, -1};
            update_first(me, ped, nullptr);
        }
    }
    if (slot)
        status("tile " + std::to_string(slot), name_of(weapon)); // what the game shows there
    const Pair chosen = saved_guns("slot", me);
    View v;
    for (int k = 1; k <= 2; k++)
        v.stars[k] = chosen[k] != 0 && S.shown[k] == chosen[k];
    v.slot = slot;
    v.preferred = slot != 0 && chosen[slot] == weapon;
    v.button = button;
    v.longgun = slot != 0;
    v.equip = equip_state(me, ped);
    S.view = v;
}

static const Color PINK{253, 138, 180, 1}, INK{32, 32, 44, 0.96}, WHITE{249, 249, 249, 1}, EDGE{2, 2, 4, 1};
static const Color DIM{138, 138, 138, 1}, OFF{103, 103, 103, 1}; // OFF: a button that does nothing now
constexpr double TILES[3][2] = {{0, 0}, {-386, 466}, {-95, 738}}; // the two long gun tiles: left edge from the middle of the screen, top

// On a tile while it shows the gun you chose for it, highlighted or not: a pink star in the top left corner, the size and height
// of the game's own round part signs in the top right one.
static void draw_star(int slot)
{
    const double x = ui::width() / 2 + TILES[slot][0] + 18, y = TILES[slot][1] + 16;
    ui::shape("circle", x - 13, y - 13, 26, 26, INK);
    if (!ui::icon("star", x - 9, y - 9, 18, 18, PINK))
        ui::shape("circle", x - 5, y - 5, 10, 10, PINK); // the game's star is not there (yet)
}

// The game's own row at the bottom right: its height, and where its three buttons begin, from the right edge.
constexpr double ROW_TOP = 1029, ROW_LEFT = 885;

// Words with the button on their right, in the game's look. The game has its own Xbox buttons. It has no others: VODKA draws the
// PlayStation ones and the keys itself, so they are drawn here too, the PlayStation ones with VODKA's proportions. Returns where
// the next one ends.
static double draw_hint(const char* text, double right, const std::string& picture, bool lit, double top = ROW_TOP)
{
    if (picture[0] == '=') { // no picture: its name on a cap, as wide as it needs
        const std::string words = picture.substr(1);
        const double wide = words.size() < 3 ? 28 : 14 + 9.5 * static_cast<double>(words.size()), y = top + 9;
        const double left = ui::hint("", text, !lit, right + 30 - wide, top);
        ui::round_rect(right - wide - 1, y - 14, wide, 28, 6, INK);
        ui::round_rect(right - wide + 1, y - 12, wide - 4, 24, 4, lit ? WHITE : OFF);
        ui::text(words, right - wide / 2 - 1, y - 7, ui::cap_size(14), INK);
        return left;
    }
    const double left = ui::hint(picture.c_str(), text, !lit, right, top);
    const double x = right - 15, y = top + 9;
    const Color& color = lit ? WHITE : OFF;
    if (picture == "triangle") { // as the game's: a light disc in a dark ring, with a dark sign
        ui::shape("circle", x - 15, y - 15, 30, 30, INK);
        ui::shape("circle", x - 13, y - 13, 26, 26, color);
        // No sloping lines: a triangle made of those came out wrong in game. The atlas has one that points down, and half a turn is
        // the same both ways. A dark one with a light one in it leaves the outline. It fills 20 of its picture's 32 rows, in the middle.
        const struct { double half, top, base; const Color& c; } parts[] = {{9.6, -9.6, 7, INK}, {4.4, -3.6, 4, color}};
        for (const auto& t : parts) {
            const double h = (t.base - t.top) * 32 / 20;
            ui::shape("tri_down", x - t.half, y + (t.top + t.base - h) / 2, t.half * 2, h, t.c, 180);
        }
    } else if (picture == "left_key") {
        ui::round_rect(x - 14, y - 14, 28, 28, 6, INK);
        ui::round_rect(x - 12, y - 12, 24, 24, 4, color);
        {
            ui::line(x - 7, y, x + 7, y, 2.2, INK);
            ui::shape("chevron_left", x - 13, y - 8, 16, 16, INK); // not two sloping lines, see the triangle
        }
    } else if (picture == "ps_left") { // four arrows, the left one bright
        const int turns[4][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
        for (const double edge : {1.5, 0.0}) {
            for (const auto& d : turns) {
                const Color& c = edge > 0 ? INK : lit && d[0] == -1 ? WHITE : lit ? DIM : OFF;
                const double from = 6.5, to = 15.3 + edge, half = 4.8 + edge; // from the middle: where its point begins, its end; half its width
                const double along = (from + to) / 2, across = to - from;
                const double w = d[0] != 0 ? across : half * 2, h = d[0] != 0 ? half * 2 : across;
                const double tip = half * 1.414;
                ui::rect(x + d[0] * from - tip / 2, y + d[1] * from - tip / 2, tip, tip, c, 45);
                ui::rect(x + d[0] * along - w / 2, y + d[1] * along - h / 2, w, h, c);
            }
        }
    }
    return left;
}

// Only draws what is in the view: it asks the game nothing.
static void draw_wheel()
{
    if (!S.view)
        return;
    const View& v = *S.view;
    for (int k = 1; k <= 2; k++)
        if (v.stars[k])
            draw_star(k);
    if (!v.trunk)
        return;
    const char* words = v.equip == "done" ? "EQUIPPED" : v.equip == "queued" ? "EQUIPS WHEN YOU CLOSE" : "QUICK EQUIP";
    const double left = draw_hint(words, ui::width() - ROW_LEFT, picture_for(EQUIP), v.equip == "ready");
    draw_hint(v.preferred ? "CLEAR PREFERRED" : "SET AS PREFERRED", left, picture_for(PREFER), v.longgun);
    if (v.slot != 0 && v.preferred) {
        const std::string text = "PREFERRED FOR SLOT " + std::to_string(v.slot);
        const double size = ui::cap_size(15), middle = ui::width() / 2;
        const double edges[5][2] = {{-1.5, -1.5}, {1.5, -1.5}, {-1.5, 1.5}, {1.5, 1.5}, {0, 0}}; // a dark edge, then the words
        for (const auto& d : edges)
            ui::text(text, middle + d[0], 578 + d[1], size, d[0] == 0 ? PINK : EDGE);
    }
}

// The bar the game shows when someone notices you, in our pink: round the middle of the screen on the side they are, with a small arrow that
// points at them, pale at first and filled from the middle to both ends. Measured in a picture of the game's: 434 from the middle, 22 degrees
// long. Made of circles, as a turned picture can't be drawn here.
static void draw_alert(const State::Alert& n)
{
    constexpr double FAR_OUT = 434, HALF = 11, RADIANS = 0.017453292519943295;
    constexpr int STEPS = 64;
    const Color full{255, 95, 165, 0.95 * n.strength}, shine{255, 95, 165, 0.07 * n.strength};
    const auto dot = [&](double degrees, double out, double r, const Color& color) {
        const double x = ui::width() / 2 + std::sin(degrees * RADIANS) * out, y = 540 - std::cos(degrees * RADIANS) * out;
        ui::shape("circle", x - r, y - r, r * 2, r * 2, color);
    };
    for (int i = 0; i <= STEPS; i += 2)
        if (const double at = 2.0 * i / STEPS - 1; std::fabs(at) <= n.fill)
            dot(n.turn + at * HALF, FAR_OUT, 2 + 9 * std::pow(1 - at * at, 0.7), shine);
    for (int i = 0; i <= STEPS; i++) {
        const double at = 2.0 * i / STEPS - 1, r = 0.8 + 3.4 * std::pow(std::max(1 - at * at, 0.0), 0.8);
        dot(n.turn + at * HALF, FAR_OUT, r, std::fabs(at) <= n.fill ? full : Color{235, 225, 232, (0.05 + 0.22 * std::pow(1 - std::fabs(at), 0.4)) * n.strength});
    }
    for (int i = 0; i < 9; i++)
        dot(n.turn, FAR_OUT + 4 + i * 1.7, 8.5 - i * 0.95, full);
}

static void draw_notice()
{
    if (!S.notice)
        return;
    const double age = S.clock - S.notice->from, left = notice_time(S.notice->text) - age;
    ui::banner(S.notice->text, NOTICE_TOP, {PINK[0], PINK[1], PINK[2], std::clamp(std::min(age, left) / NOTICE_FADE, 0.0, 1.0)});
}

static void draw_debug();
static void draw_all()
{
    // The game draws only so many pieces in a frame, and leaves out the last ones: with a long way on the screen the debug view
    // took them all, and this row was gone (seen in game). So that view comes last, and in it the trail.
    const struct Last { ~Last() { draw_debug(); } } last;
    draw_wheel();
    draw_notice();
    if (S.alert)
        draw_alert(*S.alert);
    if (S.rush_hint)
    { // over HAND OVER BAG, in line with it: its button is 54 from the edge, at 969 (measured in a picture)
        draw_hint(S.rush_hint->on ? "SLOW DOWN" : "RUSH", ui::width() - 54 + 16, "=" + words_for(RUSH), true, 924 - 9.5);
    }
    // Rows of ours that the game refuses: over the two faces, the way the game puts its own in that corner.
    double top = 924 - 9.5;
    for (const auto& [act, row] : S.made)
        if (row.drawn)
            draw_hint(act == CRIMS ? "CRIMS..." : S.rows.count(act) ? S.rows[act].c_str() : "", ui::width() - 54 + 16, "=" + words_for(static_cast<Act>(act)), true, top), top -= 44;
}

// guns ------------------------------------------------------------------------------------------

static std::optional<Gun> read_gun(Handle ped, Guid guid, int point)
{
    if (guid.empty())
        return std::nullopt;
    Buf<16> weapon;
    call("WEAPON::GET_CURRENT_PED_WEAPON", "h,buf,i32,b->b", {ped, weapon, point, false});
    const bool longgun = call("WEAPON::_GET_WEAPONTYPE_OF_PED_WEAPON_GUID", "h,buf->u32", {ped, guid}).u() == LONGARM;
    return Gun{guid, longgun, weapon.u(0)};
}

static Carried carried(Handle ped)
{
    Carried result;
    for (int k = 1; k <= 2; k++) {
        const int slot = k == 1 ? SLOT_1 : SLOT_2;
        Guid guid;
        if (call("WEAPON::GET_PED_WEAPON_GUID_AT_ATTACH_POINT", "h,buf,i32,b->b", {ped, guid, slot, false}).yes()) {
            result.at[k] = read_gun(ped, guid, slot);
            if (result.at[k])
                S.seen_at[guid] = k;
        }
    }
    Guid guid;
    if (call("WEAPON::_GET_CURRENT_PED_WEAPON_GUID", "h,buf->b", {ped, guid}).yes())
        result.hand = read_gun(ped, guid, 0);
    return result;
}

// The slot the long gun in someone's hands came from. A drawn gun leaves its slot empty.
static int slot_in_hand(const Carried& guns)
{
    if (!guns.hand || !guns.hand->longgun)
        return 0;
    if (guns.at[1] && !guns.at[2])
        return 2;
    if (guns.at[2] && !guns.at[1])
        return 1;
    const auto seen = S.seen_at.find(guns.hand->guid);
    return seen != S.seen_at.end() ? seen->second : guns.at[1] ? 0 : 1;
}

// trunk -----------------------------------------------------------------------------------------

constexpr u32 NODE = 0x4F31C2D3; // a character in the inventory
static u32 node_slot(u32 character) { return character == JASON ? 0xD07C7F8D : 0xDEA71BFA; }
constexpr u32 WARDROBE = 0x350BCC77, WARDROBE_SLOT = 0x3DABBFA7;
constexpr u32 LOCKER = 0x7A2BBA25, LOCKER_SLOT = 0x7A78C04D; // the guns a character owns, carried or in the trunk

static std::vector<Record> children(int inventory, const Record& record)
{
    std::vector<Record> list;
    Guid guid = record.guid();
    const int many = static_cast<int>(std::min(record.u(0x38), 512u));
    for (int i = 0; i < many; i++) {
        Record child;
        if (call("INVENTORY::_INVENTORY_GET_INVENTORY_ITEM_CHILD", "i32,buf,i32,buf->b", {inventory, guid, i, child}).yes())
            list.push_back(child);
    }
    return list;
}
static u32 item_of(const Record& record) { return record.u(0x10); }
static u32 place_of(const Record& record) { return record.u(0x24); }

using OwnedList = std::optional<std::vector<Owned>>;

// Every long gun a character owns, whether it is on them or in the trunk.
static OwnedList owned_long_guns(u32 character, int inventory)
{
    Guid none, guid;
    Record record;
    if (!call("INVENTORY::INVENTORY_GET_GUID_FROM_ITEMID", "i32,buf,u32,u32,buf->b", {inventory, none, WARDROBE, WARDROBE_SLOT, guid}).yes())
        return std::nullopt;
    for (int n = 0; n < 8; n++) { // up to the top of the inventory
        if (!call("INVENTORY::INVENTORY_GET_INVENTORY_ITEM", "i32,buf,buf,b->b", {inventory, guid, record, false}).yes())
            return std::nullopt;
        const Guid parent = record.guid(0x14);
        if (parent.empty())
            break;
        guid = parent;
    }
    for (const Record& node : children(inventory, record)) {
        if (item_of(node) != NODE || place_of(node) != node_slot(character))
            continue;
        for (const Record& locker : children(inventory, node)) {
            if (item_of(locker) != LOCKER)
                continue;
            std::vector<Owned> guns;
            for (const Record& entry : children(inventory, locker))
                if (place_of(entry) == LOCKER_SLOT && is_longarm(item_of(entry)))
                    guns.push_back({item_of(entry), entry.guid()});
            return guns;
        }
    }
    return std::nullopt;
}

// Assigns one of their own guns to them. It is the step the trunk itself does (which the game only allows for the
// character you play). The public name of this call is a guess that says "remove": the game's code shows it assigns.
static void take_out(int inventory, std::vector<Owned>& guns)
{
    for (Owned& g : guns) {
        const Ret ticket = call("INVENTORY::_REMOVE_INVENTORY_GUID_FOR_MOVE", "i32,buf->i32", {inventory, g.guid});
        say("trunk: asked for " + name_of(g.weapon) + ", ticket " + ticket.text());
    }
}

// The long guns someone has on them, by slot.
static Pair carried_slots(Handle ped)
{
    const Carried guns = carried(ped);
    const int hand = slot_in_hand(guns);
    Pair list;
    for (int k = 1; k <= 2; k++) {
        const auto& g = guns.at[k] ? guns.at[k] : guns.hand;
        if (guns.at[k] || hand == k)
            list[k] = g->weapon;
    }
    return list;
}

static void remember(u32 character, const Pair& now)
{
    const Pair before = saved_guns("last", character);
    for (int k = 1; k <= 2; k++)
        if (now[k] && before[k] != now[k])
            save_gun("last", k, character, now[k]);
}

static OwnedList guns_of(u32 character, Handle ped, int& inventory)
{
    const Ret id = call("INVENTORY::_INVENTORY_GET_INVENTORY_ID_FROM_PED", "h->i32", {ped});
    inventory = id.i();
    if (inventory == 0 || inventory == -1)
        return std::nullopt;
    return owned_long_guns(character, inventory);
}

static Owned* find_gun(OwnedList& owned, u32 weapon)
{
    if (owned)
        for (Owned& g : *owned)
            if (g.weapon == weapon)
                return &g;
    return nullptr;
}

// weapon -> its place in the character's own gun list. Reading the list is slow, so it is kept until a gun is missing from it.
static std::map<u32, int> list_order(u32 me, Handle ped, const Pair& needed)
{
    const auto known = S.orders.find(me);
    bool complete = known != S.orders.end();
    for (int k = 1; k <= 2; k++)
        complete = complete && (needed[k] == 0 || known->second.count(needed[k]));
    if (complete || S.clock < S.order_again)
        return known != S.orders.end() ? known->second : std::map<u32, int>{};
    S.order_again = S.clock + 3;
    int inventory;
    const OwnedList owned = guns_of(me, ped, inventory);
    std::map<u32, int> order;
    int n = 0;
    if (owned)
        for (const Owned& g : *owned)
            order[g.weapon] = ++n;
    return S.orders[me] = order;
}

// Should the bottom tile be filled first? Only while you carry both guns you chose, or quick equip is about to bring them.
static void update_first(u32 me, Handle ped, const Pair* mine)
{
    const Pair chosen = saved_guns("slot", me);
    std::map<u32, int> order;
    if (chosen.count() == 2)
        order = list_order(me, ped, chosen);
    if (!order.count(chosen[1]) || !order.count(chosen[2])) {
        set_first(false);
        return;
    }
    const bool both = mine && mine->has(chosen[1]) && mine->has(chosen[2]);
    set_first(order[chosen[1]] > order[chosen[2]] && (both || S.queued || S.clock - S.equip_time < 5));
}

// What quick equip would do now: "none" chosen, "done" (you carry them all), "queued" or "ready".
static std::string equip_state(u32 me, Handle ped)
{
    const Pair chosen = saved_guns("slot", me);
    if (chosen.count() == 0)
        return "none";
    const Pair mine = carried_slots(ped);
    for (int k = 1; k <= 2; k++)
        if (chosen[k] && !mine.has(chosen[k]))
            return S.queued ? "queued" : "ready";
    return "done";
}

// Quick equip: your own preferred guns, into the slots that are empty.
static void take_preferred(u32 me, Handle ped)
{
    const Pair chosen = saved_guns("slot", me);
    if (chosen.count() == 0)
        return;
    const Pair mine = carried_slots(ped);
    int inventory;
    OwnedList owned = guns_of(me, ped, inventory);
    std::vector<Owned> taking;
    std::string why;
    for (int k = 1; k <= 2; k++) {
        const u32 weapon = chosen[k];
        if (weapon == 0 || mine.has(weapon))
            continue;
        const Owned* g = find_gun(owned, weapon);
        if (mine[k])
            why = "Stow the gun in slot " + std::to_string(k) + " first";
        else if (!g)
            why = name_of(weapon) + " is not in the trunk";
        else
            taking.push_back(*g);
    }
    say(fmt("trunk: quick equip, taking %d of your preferred guns", static_cast<int>(taking.size())) + (why.empty() ? "" : " (" + why + ")"));
    if (!taking.empty()) {
        S.equip_time = S.clock;
        take_out(inventory, taking);
    }
    if (!why.empty())
        show(why);
}

// Seen in game: a gun taken out while the wheel is open is put back within a second or so, one taken as it closes stays. It
// looks like the open wheel keeps applying what its tiles say. So the guns are taken a moment after the wheel is closed.
static void take_queued()
{
    Queued& q = *S.queued;
    if (q.at < 0)
        q.at = S.clock + 0.3;
    if (S.clock < q.at)
        return;
    const u32 character = q.who;
    S.queued.reset();
    const Handle ped = player_ped();
    if (player_is() == character && !swapping() && exists(ped))
        take_preferred(character, ped);
}

// The step the trunk itself does for "none" (which the game only allows for the character you play). If the game can't find
// the gun it acts on everything they carry instead, so only guns just read from their own list may be given to it.
static void put_back(u32 partner, Handle ped, u32 weapon)
{
    int inventory;
    OwnedList owned = guns_of(partner, ped, inventory);
    Owned* g = find_gun(owned, weapon);
    if (!g) {
        say("trunk: " + name_of(weapon) + " is not in " + who(partner) + "'s list, left alone");
        return;
    }
    const Ret ticket = call("INVENTORY::_REMOVE_INVENTORY_ITEMS_BY_GUID", "i32,buf->i32", {inventory, g->guid});
    say(fmt("trunk: %s stows %s, ticket %s", who(partner), name_of(weapon).c_str(), ticket.text().c_str()));
    S.stowed = Stowed{weapon, S.awake + 2};
}

static void sync_stow(u32 partner, Handle ped, const Pair& theirs)
{
    if (S.stowed) {
        const Stowed last = *S.stowed;
        if (S.awake < last.at)
            return;
        S.stowed.reset();
        int inventory;
        OwnedList owned = guns_of(partner, ped, inventory);
        const bool safe = find_gun(owned, last.weapon) != nullptr;
        say(fmt("trunk: %s is %s and %s", name_of(last.weapon).c_str(), theirs.has(last.weapon) ? "still on them" : "off them",
            safe ? "still owned" : owned ? "GONE from their guns" : "not checked, their guns could not be read"));
        if (owned && !safe) {
            S.stow_off = true;
            show(std::string(who(partner)) + "'s " + name_of(last.weapon) + " got lost: load your last save", true);
        }
    }
    for (int k = 1; k <= 2; k++) {
        const auto todo = S.stow[k];
        if (!todo)
            continue;
        if (S.stow_off || S.awake > todo->by) {
            S.stow[k].reset();
        } else if (S.awake >= todo->from && !(S.fetch && S.fetch->sent)) {
            S.stow[k].reset();
            const u32 pick = saved_guns("slot", partner)[k];
            const u32 weapon = theirs.has(pick) ? pick : theirs[k];
            if (weapon) {
                put_back(partner, ped, weapon);
                return; // one at a time
            }
        }
    }
}

// Did a gun that is new on you come from the trunk? If not, `why` says why.
static bool from_trunk(Handle my_ped, std::string& why)
{
    if (trunk_just_used())
        return true;
    const Handle vehicle = call("PLAYER::GET_PLAYERS_LAST_VEHICLE", "->h").h();
    if (!exists(vehicle)) {
        why = "the trunk wheel was not open and there is no last vehicle";
        return false;
    }
    why = "the trunk wheel was not open and your vehicle is not near";
    return near_to(my_ped, vehicle, NEAR_VEHICLE);
}

static void sync_trunk(u32 me, Handle my_ped, u32 partner, std::optional<Handle> partner_ped)
{
    const Pair mine = carried_slots(my_ped);
    remember(me, mine);
    update_first(me, my_ped, &mine);
    const bool knew = S.my_guns.has_value();
    if (!knew)
        S.my_guns.emplace();
    auto& known = *S.my_guns;
    const auto last_on_me = [&](u32 weapon) { const auto t = known.find(weapon); return t != known.end() ? t->second : NEVER; };
    for (int k = 1; k <= 2; k++) {
        const u32 weapon = mine[k];
        if (!weapon)
            continue;
        // a gun being drawn is on nobody for a moment, so only one that was gone for a while counts
        if (knew && S.awake - last_on_me(weapon) > 3) {
            std::string why;
            if (from_trunk(my_ped, why)) {
                Fetch f{S.awake + 1.5, S.awake + 30, false, 0, {}};
                if (S.fetch && !S.fetch->sent)
                    std::copy(std::begin(S.fetch->slots), std::end(S.fetch->slots), f.slots);
                f.slots[k] = true;
                S.fetch = f;
                say(fmt("trunk: you took out a long gun: %s, slot %d", name_of(weapon).c_str(), k));
            } else {
                say("trunk: new long gun " + name_of(weapon) + " not counted: " + why);
            }
        }
        known[weapon] = S.awake;
    }
    const auto slots_before = S.my_slots;
    for (const auto& [weapon, k] : slots_before) {
        if (S.awake - last_on_me(weapon) > 1) {
            S.my_slots.erase(weapon);
            if (mine[k] == 0 && trunk_just_used()) {
                // when you stow both, the game has them do the same: only step in if it didn't
                S.stow[k] = Stow{S.awake + (mine.count() == 0 ? 3 : 0.5), S.awake + 30};
                say(fmt("trunk: you stowed %s from slot %d", name_of(weapon).c_str(), k));
            }
        }
    }
    for (int k = 1; k <= 2; k++)
        if (mine[k])
            S.my_slots[mine[k]] = k, S.stow[k].reset();
    if (!partner_ped)
        return;
    const Pair theirs = carried_slots(*partner_ped);
    remember(partner, theirs);
    if (!(in_vehicle(my_ped) || in_vehicle(*partner_ped)))
        sync_stow(partner, *partner_ped, theirs);
    if (!S.fetch || S.awake < S.fetch->from)
        return;
    const Fetch todo = *S.fetch;
    const std::string name = who(partner);
    if (todo.sent) {
        if (theirs.count() > todo.had) {
            say(name + " took out " + std::to_string(theirs.count() - todo.had) + " long gun(s)");
            S.fetch.reset();
        } else if (S.awake > todo.by) {
            say("trunk: the game took the request, but " + name + " has no more long guns than before");
            show(name + " could not take a long gun out");
            S.fetch.reset();
        }
        return;
    }
    if (S.awake > todo.by) {
        S.fetch.reset();
        return;
    }
    if (in_vehicle(my_ped) || in_vehicle(*partner_ped))
        return;
    S.fetch.reset();
    int inventory;
    OwnedList owned = guns_of(partner, *partner_ped, inventory);
    if (!owned) {
        say("trunk: " + name + "'s guns could not be read");
        show("Could not read " + name + "'s guns");
        return;
    }
    // for each slot: the gun you chose, else the one they carried last in it. Never anything else.
    const Pair chosen = saved_guns("slot", partner), last = saved_guns("last", partner);
    const int room = 2 - theirs.count();
    std::vector<Owned> taking;
    std::set<u32> used;
    bool settled = false; // a slot whose gun they take or already carry
    const auto settle = [&](u32 weapon) {
        if (weapon == 0 || used.count(weapon))
            return false;
        if (theirs.has(weapon)) {
            used.insert(weapon);
            return true;
        }
        const Owned* g = find_gun(owned, weapon);
        if (g && static_cast<int>(taking.size()) < room) {
            used.insert(weapon);
            taking.push_back(*g);
            return true;
        }
        return false;
    };
    for (int k = 1; k <= 2; k++)
        if (todo.slots[k] && mine[k] && (settle(chosen[k]) || settle(last[k])))
            settled = true;
    say(fmt("trunk: %s owns %d long gun(s), carries %d, takes %d", name.c_str(), static_cast<int>(owned->size()), theirs.count(), static_cast<int>(taking.size())));
    if (!taking.empty()) {
        take_out(inventory, taking);
        S.fetch = Fetch{S.awake + 0.5, S.awake + 5, true, theirs.count(), {}};
    } else if (!settled && room > 0) {
        show(fmt("Choose %s's guns: play as %s and press Triangle in the trunk", name.c_str(), name.c_str()));
    }
}

// clothes ---------------------------------------------------------------------------------------

// Every outfit slot of a character, however many there are. Nothing when the list does not look right.
static std::optional<std::vector<Outfit>> outfits_of(u32 character)
{
    const u64 base = call("VISE::_GAME_IMAGE_BASE", "->u64").q();
    Buf<16> head;
    if (base == 0 || !host::read(base + STORE_RVA, head.d, 16, true))
        return std::nullopt;
    const unsigned count = head.h(8);
    if (count == 0 || count > 16)
        return std::nullopt;
    for (unsigned i = 0; i < count; i++) {
        Buf<32> record;
        if (!host::read(head.q(0) + i * RECORD_SIZE, record.d, 32, true) || record.u(0) != character)
            continue;
        const unsigned slots = record.h(0x18);
        static Buf<250 * 16> rows;
        if (slots == 0 || slots > 250 || !host::read(record.q(0x10), rows.d, slots * 16, true))
            return std::nullopt;
        std::vector<Outfit> list;
        for (unsigned s = 0; s < slots; s++)
            list.push_back({rows.u(s * 16), rows.u(s * 16 + 4), rows.u(s * 16 + 8) == SAVED, rows.u(s * 16 + 12) + 1});
        return list;
    }
    return std::nullopt;
}

// Does the law recognise this person in these clothes? Asked the way the game's trunk asks it for its heat sign (gamemodes f_7fff9).
static bool recognised(Handle ped, int clothes)
{
    const bool incident = call("LAW::IS_LAW_INCIDENT_ACTIVE", "h,i32,b->b", {ped, 0, false}).yes();
    return call("LAW::_GET_RECOGNITION_BY_LAW_OF_PED_WITH_OUTFIT", "h,i32,u32,b,b,b,b->u32", {ped, clothes, 0u, incident, false, true, false}).u() == RECOGNISED;
}

static std::vector<u64> items_in(int clothes)
{
    std::vector<u64> list;
    for (int i = 0; i < 256; i++) {
        const u64 item = call("VISE::_GET_OUTFIT_COLLECTION_ITEM", "i32,i32->u64", {clothes, i}).q();
        if (item == 0)
            break;
        list.push_back(item);
    }
    return list;
}
static void release(int collection) { call("MISC::_RELEASE_OUTFIT_COLLECTION", "i32->", {collection}); }

// What someone wears now: its items, and whether the law recognises them in it. The outfit number doesn't always change with
// the clothes (seen in game), so the clothes themselves are compared.
static std::optional<Worn> worn_by(Handle ped, bool ask)
{
    const Ret c = call("MISC::_REQUEST_OUTFIT_COLLECTION", "->i32");
    if (!c.ok)
        return std::nullopt;
    std::optional<Worn> worn;
    if (call("MISC::_COPY_PED_OUTFIT_TO_COLLECTION", "h,i32->b", {ped, c.i()}).yes()) {
        const std::vector<u64> list = items_in(c.i());
        worn = Worn{{list.begin(), list.end()}, static_cast<int>(list.size()), ask && recognised(ped, c.i())};
    }
    release(c.i());
    return worn;
}

static void differences(const Worn& a, const Worn& b, int& gone, int& fresh)
{
    gone = fresh = 0;
    for (const u64 item : a.items)
        gone += b.items.count(item) ? 0 : 1;
    for (const u64 item : b.items)
        fresh += a.items.count(item) ? 0 : 1;
}

// The next saved outfit after the one they wear, wrapping round, that is non-empty and the law doesn't recognise.
// Resolves each slot through PERSCHAR::_GET_HANDLE_OF_PERSCHAR_OUTFIT so ExtendedShops's hook sees the request and
// supplies/loads NPC-clothing outfits, skips empty saved slots, and avoids slots that recently failed to load while
// other working saved outfits exist.
static std::optional<Outfit> next_outfit(u32 character, Handle ped, std::string& why, const std::set<u32>& skipped, int* others_left = nullptr)
{
    const auto list = outfits_of(character);
    if (!list) {
        why = "the outfit list could not be read";
        return std::nullopt;
    }
    const u32 now = call("PERSCHAR::_GET_ACTIVE_PERSCHAR_OUTFIT_HASH", "u32,b->u32", {character, false}).u();
    std::vector<Outfit> saved;
    const auto given = S.last_given.find(character);
    u32 at = given != S.last_given.end() ? given->second : 0;
    for (const Outfit& o : *list) {
        if (o.saved && o.hash != 0) {
            saved.push_back(o);
            if (o.hash == now)
                at = o.number;
        }
    }
    std::stable_sort(saved.begin(), saved.end(), [&](const Outfit& a, const Outfit& b) {
        return (a.number > at) != (b.number > at) ? a.number > at : a.number < b.number;
    });
    const auto& cool = S.skip_outfit[character];
    int nonempty = 0;
    std::string summary;
    std::vector<Outfit> ready, cooled;
    for (Outfit o : saved) {
        const Ret live = call("PERSCHAR::_GET_HANDLE_OF_PERSCHAR_OUTFIT", "u32,u32->i32", {character, o.hash});
        if (live.ok && live.u() != 0 && (live.u() & 0xFFFF) != 0xFFFF)
            o.handle = live.u();
        const bool valid = o.handle != 0 && (o.handle & 0xFFFF) != 0xFFFF;
        const size_t n = valid ? items_in(static_cast<int>(o.handle)).size() : 0;
        const auto it = cool.find(o.hash);
        const bool on_cool = it != cool.end() && S.clock < it->second;
        summary += fmt(" #%u(%zu%s%s)", o.number, n, o.hash == now ? ",now" : "", on_cool ? ",skip" : "");
        if (n == 0)
            continue;
        nonempty++;
        if (o.hash == now || skipped.count(o.hash) || recognised(ped, static_cast<int>(o.handle)))
            continue;
        if (on_cool)
            cooled.push_back(o);
        else
            ready.push_back(o);
    }
    const auto& pool = !ready.empty() ? ready : cooled;
    if (S.logged_slots.insert(character).second || pool.empty())
        say(fmt("clothes: %s saved slots:%s", who(character), summary.empty() ? " none" : summary.c_str()));
    if (!pool.empty()) {
        if (others_left)
            *others_left = static_cast<int>(pool.size()) - 1;
        return pool.front();
    }
    why = saved.empty() ? "no saved outfits" : nonempty == 0 ? "all saved outfits are empty" : !skipped.empty() ? "no other saved outfit could be loaded" : "the police recognise every saved outfit";
    return std::nullopt;
}

// A ped's body (head, skin, hair, shape) is some 40 items of the same kind as clothes, and what is put on a ped replaces all of
// it. A saved outfit has only the clothes: put on alone, it leaves clothes without a person (seen in game). So, as the game's
// own scripts do, the body and the outfit are put together first. No body, no change.
constexpr u32 BODY = 0x3DB5F65A; // where the game keeps a character's body
constexpr size_t BODY_MIN = 20; // fewer items than this is not one
// The game only takes clothes that are loaded. Clothes that a shop mod brings in from other people come and go (seen in game,
// 25 Dec 2026: refused, and taken a moment later), so then they are asked for and tried again for a while.
constexpr const char* NOT_LOADED = " items are not loaded";
constexpr double LOAD_WAIT = 20, SKIP_WAIT = 4, OUTFIT_COOLDOWN = 300;
static std::optional<int> put_together(u32 character, Handle ped, const Outfit& outfit, std::vector<u64>& body, std::string& why)
{
    const Ret made = call("MISC::_REQUEST_OUTFIT_COLLECTION", "->i32");
    if (!made.ok) {
        why = "no room for it";
        return std::nullopt;
    }
    const int look = made.i();
    const std::vector<u64> clothes = items_in(static_cast<int>(outfit.handle));
    const bool full_outfit = clothes.size() >= BODY_MIN;
    bool from_body = false;
    if (!full_outfit) {
        // Clothes-only overlay: start from the game's clean stored body (0x3DB5F65A) so items from the
        // previous outfit never leak into look; fall back to the ped's appearance if BODY is unavailable.
        const Ret kept = call("PERSCHAR::_GET_HANDLE_OF_PERSCHAR_OUTFIT", "u32,u32->i32", {character, BODY});
        const std::vector<u64> kept_list = kept.ok && (kept.u() & 0xFFFF) != 0xFFFF ? items_in(kept.i()) : std::vector<u64>{};
        if (kept_list.size() >= BODY_MIN) {
            for (const u64 item : kept_list)
                call("MISC::_INSERT_OUTFIT_COLLECTION_ITEM", "i32,u64->b", {look, item});
            body = items_in(look);
            from_body = body.size() >= BODY_MIN;
        }
        if (!from_body && call("MISC::_COPY_APPEARANCE_OF_PED_TO_OUTFIT_COLLECTION", "h,i32->b", {ped, look}).yes())
            body = items_in(look);
    }
    if (!full_outfit && body.size() < BODY_MIN) {
        why = "their body could not be read";
    } else if (clothes.empty()) {
        why = "the outfit is empty";
    } else {
        std::vector<u64> refused_items;
        for (const u64 item : clothes) {
            if (!call("MISC::_INSERT_OUTFIT_COLLECTION_ITEM", "i32,u64->b", {look, item}).yes())
                refused_items.push_back(item);
        }
        const std::vector<u64> list = items_in(look);
        if (full_outfit)
            body = list;
        const std::set<u64> have(list.begin(), list.end());
        int refused = 0, missing = 0, body_kept = 0;
        u64 first_refused = 0;
        for (const u64 item : body)
            body_kept += have.count(item) ? 1 : 0;
        for (const u64 item : refused_items) {
            if (!have.count(item)) {
                if (first_refused == 0)
                    first_refused = item;
                refused++;
            }
        }
        for (const u64 item : clothes)
            missing += have.count(item) ? 0 : 1;
        if (body_kept < static_cast<int>(BODY_MIN))
            why = "their body could not be kept";
        else if (refused > 0)
            why = std::to_string(refused) + NOT_LOADED + fmt(" (first %016llX)", static_cast<unsigned long long>(first_refused));
        else if (missing >= static_cast<int>(clothes.size()))
            why = std::to_string(missing) + NOT_LOADED;
        else if (missing > 0)
            say(fmt("clothes: outfit %u had %d item(s) replaced by another item in the same outfit, continuing", outfit.number, missing));
    }
    if (full_outfit)
        say(fmt("clothes: %s's outfit %u has %d items (full)", who(character), outfit.number, static_cast<int>(clothes.size())) + (why.empty() ? "" : ": " + why));
    else
        say(fmt("clothes: %s's body has %d items (%s), outfit %u has %d", who(character), static_cast<int>(body.size()), from_body ? "clean" : "ped", outfit.number, static_cast<int>(clothes.size())) + (why.empty() ? "" : ": " + why));
    if (!why.empty()) {
        release(look);
        return std::nullopt;
    }
    return look;
}

// Only what the mod made itself, and only when it is no longer needed: releasing it drops the loaded look.
static void release_look()
{
    if (S.dressing && S.dressing->look) {
        release(*S.dressing->look);
        S.dressing->look.reset();
    }
}

// Puts it on them, the way VISE documents in "Dressing a Ped From an Outfit Collection". Setting the outfit number alone
// changes no clothes.
static void dress()
{
    Dressing& d = *S.dressing;
    const std::string name = who(d.character);
    if (d.check_at) {
        if (S.clock >= *d.check_at - 1.5)
            release_look();
        if (S.clock < *d.check_at)
            return;
        release_look();
        const Dressing done = std::move(d);
        S.dressing.reset();
        const auto after = worn_by(done.ped, true);
        if (!after || !done.before)
            return;
        int gone, fresh, lost = 0;
        differences(*done.before, *after, gone, fresh);
        for (const u64 item : done.body)
            lost += after->items.count(item) ? 0 : 1;
        say(fmt("clothes: 3 seconds later %s wears %d items, %d gone, %d new, %d of the body lost, recognised: %s", name.c_str(), after->count, gone, fresh, lost, tf(after->hot)));
        if (lost > static_cast<int>(done.body.size()) / 2.0) {
            S.broken["clothes"] = true;
            say("clothes turned off: the body did not stay on");
            show("Something went wrong with " + name + "'s look: load your last save. Clothes turned off.", true);
        } else if (fresh == 0 && gone == 0) {
            // Two saved outfits can be the same clothes (seen in game), so go on to the next one. Not again and again.
            Change todo = done.todo;
            todo.same++;
            if (todo.same < 3) {
                say("clothes: outfit " + std::to_string(done.outfit.number) + " is what " + name + " already wears, on to the next");
                todo.by = S.clock + (todo.forced ? 5 : 60);
                if (!S.change)
                    S.change = todo;
            } else {
                S.broken["clothes"] = true;
                say("clothes turned off: three outfits were accepted but nothing changed");
                show(name + "'s clothes did not change: clothes turned off, see crims.log", true);
            }
        }
        return;
    }
    const Ret request = call("MISC::_GET_APPEARANCE_OF_OUTFIT_COLLECTION", "i32->h", {*d.look});
    if (!request.ok || !call("MISC::_HAS_OUTFIT_REQUEST_LOADED", "h->b", {request.h()}).yes()) {
        if (S.clock > d.by) {
            const u32 number = d.outfit.number;
            release_look();
            S.dressing.reset();
            say("clothes: outfit " + std::to_string(number) + " did not load in 5 seconds");
            show(name + "'s outfit did not load");
        }
        return;
    }
    // the game's order: the stored number, the clothes, the active number
    call("PERSCHAR::_SET_ACTIVE_PERSCHAR_OUTFIT_HASH", "u32,u32,b->", {d.character, d.outfit.hash, true});
    const bool ok = call("INVENTORY::_APPLY_INVENTORY_ITEM_TO_PED", "h,h,b->b", {d.ped, request.h(), false}).yes();
    if (ok) {
        call("PERSCHAR::_SET_ACTIVE_PERSCHAR_OUTFIT_HASH", "u32,u32,b->", {d.character, d.outfit.hash, false});
        S.last_given[d.character] = d.outfit.number;
    }
    say(fmt("clothes: %s puts on saved outfit %u (%08X): %s", name.c_str(), d.outfit.number, d.outfit.hash, tf(ok)));
    d.check_at = S.clock + 3; // keep look alive while the game finishes applying it; released when check_at fires
}

// Returns true when there is nothing left to do.
static bool change_partner(Change& todo, Handle ped)
{
    if (S.clock < todo.again)
        return false;
    const std::string name = who(todo.character);
    const auto worn = worn_by(ped, true);
    if (!todo.forced && !S.on["always"] && worn && !worn->hot) {
        say("clothes: " + name + " is not recognised, nothing to change");
        return true;
    }
    if (!todo.forced && call("LAW::_ARE_ANY_LAW_PEDS_AWARE_OF_PED", "h->b", {ped}).yes()) {
        if (!todo.waiting) {
            todo.waiting = true;
            say("clothes: police can see " + name + ", waiting");
        }
        return false;
    }
    std::string why;
    int others_left = 0;
    const auto outfit = next_outfit(todo.character, ped, why, todo.skipped, &others_left);
    if (!outfit) {
        say("clothes: " + name + ": " + why);
        show(name + " can't change: " + why);
        return true;
    }
    std::vector<u64> body;
    const auto look = put_together(todo.character, ped, *outfit, body, why);
    if (!look && why.find(NOT_LOADED) != std::string::npos) {
        const double wait = others_left > 0 ? SKIP_WAIT : LOAD_WAIT;
        if (todo.load_by == 0)
            todo.load_by = S.clock + wait, todo.by = std::max(todo.by, todo.load_by + 1);
        if (S.clock < todo.load_by) {
            call("PERSCHAR::_GET_HANDLE_OF_PERSCHAR_OUTFIT", "u32,u32->i32", {todo.character, outfit->hash});
            call("VISE::_LOAD_OUTFIT_COLLECTION", "i32->b", {static_cast<int>(outfit->handle)}); // only loads; it is the game's, so it is never released
            todo.again = S.clock + 1;
            return false;
        }
        if (others_left > 0) {
            say(fmt("clothes: skipping outfit %u (%s), trying next", outfit->number, why.c_str()));
            todo.skipped.insert(outfit->hash);
            S.skip_outfit[todo.character][outfit->hash] = S.clock + OUTFIT_COOLDOWN;
            todo.load_by = 0;
            todo.again = 0;
            return false;
        }
    }
    if (!look) {
        S.last_given[todo.character] = outfit->number; // don't stay stuck on a broken slot next time
        show(name + " can't change: " + why);
        return true;
    }
    if (!call("VISE::_LOAD_OUTFIT_COLLECTION", "i32->b", {*look}).yes()) {
        release(*look);
        say("clothes: the game refused to load outfit " + std::to_string(outfit->number));
        show(name + "'s outfit could not be loaded");
        return true;
    }
    S.dressing = Dressing{todo.character, ped, *outfit, look, body, todo, S.clock + 5, worn, std::nullopt};
    return true;
}

// What is on the head: the game's categories for it (gamemodes f_7a7e7), and which of them are masks, hats, glasses (shared f_1e1766).
constexpr u32 MASKS[] = {0x7505EF42, 0xBF718B3A, 0xB8F8D0AE}, HATS[] = {0x9925C067}; // masks, gaiters, bandanas; hats
constexpr u32 GLASSES[] = {0xD49A5421, 0xAA762282, 0x05CB9F45, 0x7A4CDFC3};
constexpr u32 OTHER_HEAD[] = {0x119F1244, 0xC2670CD3, 0x6BC93976, 0xBC87A0F7, 0xA490A55A, 0xEABE0032, 0xFAF8F32F, 0xF9AD1A06};
template <size_t N> static bool one_of(const u32 (&list)[N], u32 x) { return std::find(std::begin(list), std::end(list), x) != std::end(list); }

static u32 category_of(u32 kit)
{
    const auto known = S.kit_known.find(kit);
    if (known != S.kit_known.end())
        return known->second;
    return S.kit_known[kit] = call("MISC::_GET_KIT_CATEGORY", "u32->u32", {kit}).u();
}
static bool on_head(u32 kit)
{
    const u32 c = category_of(kit);
    return one_of(MASKS, c) || one_of(HATS, c) || one_of(GLASSES, c) || one_of(OTHER_HEAD, c);
}

// Taking off a hat and glasses is two items too, but no change of clothes.
static bool besides_head(const Worn& a, const Worn& b)
{
    for (const auto& [x, y] : {std::pair(&a, &b), std::pair(&b, &a)})
        for (const u64 item : x->items)
            if (!y->items.count(item) && !on_head(static_cast<u32>(item)))
                return true;
    return false;
}

// Did you change your clothes at the vehicle? A hat, a mask or a gun's sling is one item; an outfit is more.
static void watch_me(u32 me, Handle my_ped, u32 partner)
{
    if (S.clock < S.next_look)
        return;
    S.next_look = S.clock + 1;
    const auto worn = worn_by(my_ped, false);
    if (!worn)
        return;
    const auto before = S.mine_before;
    S.mine_before = MineBefore{me, *worn};
    if (before && before->who == me) {
        int gone, fresh;
        differences(before->worn, *worn, gone, fresh);
        if (std::max(gone, fresh) >= 2 && besides_head(before->worn, *worn)) {
            const Handle vehicle = call("PLAYER::GET_PLAYERS_LAST_VEHICLE", "->h").h();
            const bool there = S.awake - S.trunk_seen <= 10 || in_vehicle(my_ped) || (exists(vehicle) && near_to(my_ped, vehicle, NEAR_VEHICLE));
            say(fmt("clothes: you changed, %d items gone, %d new%s", gone, fresh, there ? "" : ", not at your vehicle"));
            S.mine_changed = there;
            return; // look again when it is all on
        }
    }
    if (S.mine_changed && !any_wheel()) {
        S.mine_changed = false;
        const auto now = worn_by(my_ped, true);
        if (now && now->hot)
            say("clothes: the police recognise your new clothes, so your partner stays as they are");
        else if (!S.change || S.change->character != partner)
            S.change = Change{partner, S.clock + 60, false, false, 0};
        else
            S.change->by = std::max(S.change->by, S.clock + 60);
    }
}

static void sync_clothes(u32 me, Handle my_ped, u32 partner, std::optional<Handle> partner_ped)
{
    if (S.on["clothes"] || S.on["always"])
        watch_me(me, my_ped, partner);
    const bool here = partner_ped && !in_vehicle(*partner_ped);
    if (S.forced) {
        S.forced = false;
        if (here)
            S.change = Change{partner, S.clock + 5, true, false, 0};
        else
            show(std::string(who(partner)) + " is not next to you");
    }
    if (S.dressing) {
        if (S.dressing->character == partner && partner_ped) {
            dress();
        } else if (S.dressing->character != partner || S.clock > S.dressing->by + 5) {
            release_look();
            S.dressing.reset(); // you swapped character, or they are gone
        }
        return;
    }
    if (!S.change)
        return;
    if (S.change->character != partner || S.clock > S.change->by || (here && change_partner(*S.change, *partner_ped)))
        S.change.reset();
}

// masks -----------------------------------------------------------------------------------------

// When you put a mask, a hat or glasses on or off in the wheel, the game has your partner do the same, one kind at a time (seen
// in game). So under your full mask they wear only their gaiter. This adds their hat and glasses, and takes all of it off
// again with your mask.
constexpr double ITEMS_USED = 6; // seconds after the wheel's Items tab in which a mask on you is your own doing
constexpr double MASK_WAIT = 10, SETTLED = 1.5; // seconds: for the game to do its part, and for nothing to change any more

static u32 word(const char* text) { return host::joaat(text); }

static bool face_hidden(Handle ped) { return call("PED::_IS_PED_WEARING_ITEM_WITH_TAG", "h,u32,u32->b", {ped, word("pedappearance"), word("face_concealed")}).yes(); }

static std::optional<Head> head_of(Handle ped)
{
    const auto worn = worn_by(ped, false);
    if (!worn)
        return std::nullopt;
    Head head;
    for (const u64 item : worn->items) {
        const u32 kit = static_cast<u32>(item), c = category_of(kit);
        if (!on_head(kit)) {
            head.clothes.insert(kit);
            continue;
        }
        head.all.push_back(kit);
        if (one_of(MASKS, c))
            head.mask = item;
        else if (one_of(HATS, c))
            head.hat = item;
        else if (one_of(GLASSES, c))
            head.glasses = item;
    }
    return head;
}

// The categories a piece pushes off, by the game's own list. The game adds them to a script array; this one is made by hand as
// the game lays it out (0x143EB1D10, 0x140E5EEE0): how many, room for how many, their size, a type that says "plain numbers".
static std::vector<u32> pushes_off(u64 item)
{
    constexpr u32 ROOM = 0x800; // the game itself never has more, so it never has to make the array bigger
    alignas(16) static u8 type[0x80], array[0x28 + ROOM * 4];
    std::memset(type, 0, sizeof type);
    std::memset(array, 0, 0x28);
    type[0x6C] = 1, type[0x70] = 4;
    const u32 room = ROOM, size = 4;
    const u64 type_at = reinterpret_cast<u64>(type), array_at = reinterpret_cast<u64>(array);
    std::memcpy(array + 0x0C, &room, 4);
    std::memcpy(array + 0x10, &size, 4);
    std::memcpy(array + 0x20, &type_at, 8);
    Buf<16> category, cell;
    std::memcpy(cell.d, &array_at, 8);
#ifdef BETTER_CRIMS_TEST
    Buf<64> list; // the pretend game can't follow the address
    call("MISC::_GET_GARMENT_CATEGORY_AND_CONFLICTS", "u64,buf,buf->b", {item, category, list});
    std::memcpy(array + 8, list.d, 4);
    std::memcpy(array + 0x28, list.d + 4, 60);
#else
    if (!call("MISC::_GET_GARMENT_CATEGORY_AND_CONFLICTS", "u64,buf,buf->b", {item, category, cell}).yes())
        return {};
#endif
    u32 count;
    std::memcpy(&count, array + 8, 4);
    std::vector<u32> out(std::min(count, ROOM));
    if (!out.empty())
        std::memcpy(out.data(), array + 0x28, out.size() * 4);
    return out;
}
static bool go_together(u64 a, u64 b)
{
    for (const auto& [x, y] : {std::pair(a, b), std::pair(b, a)})
        for (const u32 c : pushes_off(x))
            if (c == category_of(static_cast<u32>(y)))
                return false;
    return true;
}

// Does this mask leave no room for a hat or for glasses?
static bool full_mask(u64 mask)
{
    for (const u32 c : pushes_off(mask))
        if (one_of(HATS, c) || one_of(GLASSES, c))
            return true;
    return false;
}

// The last hat and glasses of each of them, kept in the settings.
static std::string head_key(const char* what, u32 character) { return std::string(what) + "_" + who(character); }
static void remember_head(u32 character, const Head& head)
{
    for (const auto& [what, item] : {std::pair("hat", head.hat), std::pair("glasses", head.glasses)}) {
        if (item == 0)
            continue;
        const std::string text = fmt("%016llX", static_cast<unsigned long long>(item));
        std::string before;
        if (!host::get(head_key(what, character), before) || before != text)
            host::set(head_key(what, character), text);
    }
}
static u64 last_worn(const char* what, u32 character)
{
    std::string text;
    return host::get(head_key(what, character), text) ? std::strtoull(text.c_str(), nullptr, 16) : 0;
}

static void end_masking()
{
    if (S.masking && S.masking->look)
        release(*S.masking->look);
    S.masking.reset();
}

// What they wear now, with these pieces added and those taken out, asked to be loaded. The way VISE documents it.
static bool start_look(Masking& m, u32 character, Handle ped, const std::vector<u64>& add, const std::vector<u32>& out)
{
    const Ret made = call("MISC::_REQUEST_OUTFIT_COLLECTION", "->i32");
    if (!made.ok)
        return false;
    const int look = made.i();
    std::string why;
    if (!call("MISC::_COPY_PED_OUTFIT_TO_COLLECTION", "h,i32->b", {ped, look}).yes() || items_in(look).size() < BODY_MIN)
        why = "what they wear could not be read"; // never put a look on them without a body
    for (const u32 kit : out)
        if (why.empty() && !call("MISC::_REMOVE_OUTFIT_COLLECTION_ITEM", "i32,u32->b", {look, kit}).yes())
            why = fmt("%08X could not be taken out", kit);
    int added = 0;
    for (const u64 item : add)
        added += why.empty() && call("MISC::_INSERT_OUTFIT_COLLECTION_ITEM", "i32,u64->b", {look, item}).yes() ? 1 : 0;
    if (why.empty() && out.empty() && added == 0)
        why = "the game did not take their hat or glasses";
    if (why.empty() && !call("VISE::_LOAD_OUTFIT_COLLECTION", "i32->b", {look}).yes())
        why = "the game refused to load it";
    if (!why.empty()) {
        release(look);
        say("masks: " + why);
        return false;
    }
    m.look = look, m.load_by = S.clock + 5;
    m.active = call("PERSCHAR::_GET_ACTIVE_PERSCHAR_OUTFIT_HASH", "u32,b->u32", {character, false}).u();
    const Ret kept = call("PERSCHAR::_GET_HANDLE_OF_PERSCHAR_OUTFIT", "u32,u32->i32", {character, m.active});
    m.saved = kept.ok && (kept.u() & 0xFFFF) != 0xFFFF ? items_in(kept.i()) : std::vector<u64>{};
    return true;
}

static void mask_partner(u32 partner, Handle ped)
{
    Masking& m = *S.masking; // gone after end_masking
    const std::string name = who(partner);
    if (m.look) {
        const Ret request = call("MISC::_GET_APPEARANCE_OF_OUTFIT_COLLECTION", "i32->h", {*m.look});
        if (request.ok && call("MISC::_HAS_OUTFIT_REQUEST_LOADED", "h->b", {request.h()}).yes()) {
            const bool ok = call("INVENTORY::_APPLY_INVENTORY_ITEM_TO_PED", "h,h,b->b", {ped, request.h(), false}).yes();
            say(fmt("masks: %s puts it %s: %s", name.c_str(), m.on ? "on" : "off", tf(ok)));
            release(*m.look);
            m.look.reset(), m.check = S.clock + 2.5;
        } else if (S.clock > m.load_by) {
            say("masks: it did not load in 5 seconds");
            end_masking();
        }
        return;
    }
    if (m.check && S.clock < *m.check)
        return;
    const auto head = head_of(ped);
    if (!head)
        return;
    if (m.check) { // the outfit they had on must not have been changed for good
        m.check.reset();
        const Ret kept = call("PERSCHAR::_GET_HANDLE_OF_PERSCHAR_OUTFIT", "u32,u32->i32", {partner, m.active});
        if (!m.saved.empty() && kept.ok && (kept.u() & 0xFFFF) != 0xFFFF && items_in(kept.i()) != m.saved)
            say(fmt("masks: outfit %08X itself changed", m.active));
    }
    if (head->all != m.seen)
        m.seen = head->all, m.since = S.clock;
    const bool hidden = face_hidden(ped), late = S.clock > m.by;
    if (m.on != hidden && !late)
        return; // the game has not done its part yet
    if (S.clock - m.since < SETTLED)
        return;
    if (m.on && (!hidden || head->mask == 0)) {
        say("masks: " + name + " put no mask on");
        end_masking();
        return;
    }
    std::vector<u64> add;
    std::vector<u32> out;
    if (m.on) {
        u64 hat = head->hat;
        if (hat == 0 && (hat = last_worn("hat", partner)) != 0 && go_together(hat, head->mask) && (head->glasses == 0 || go_together(hat, head->glasses)))
            add.push_back(hat);
        else if (head->hat == 0)
            hat = 0;
        const u64 glasses = head->glasses ? 0 : last_worn("glasses", partner);
        if (glasses != 0 && go_together(glasses, head->mask) && (hat == 0 || go_together(glasses, hat)))
            add.push_back(glasses);
    } else {
        for (const u32 kit : head->all)
            if (const u32 c = category_of(kit); one_of(MASKS, c) || one_of(HATS, c) || one_of(GLASSES, c))
                out.push_back(kit);
    }
    say(fmt("masks: %s has mask %08X, hat %08X, glasses %08X; %d to add, %d to take off", name.c_str(), static_cast<u32>(head->mask), static_cast<u32>(head->hat), static_cast<u32>(head->glasses), static_cast<int>(add.size()), static_cast<int>(out.size())));
    if ((add.empty() && out.empty()) || m.tries >= 2 || !start_look(m, partner, ped, add, out))
        end_masking();
    else
        m.tries++;
}

static void sync_masks(u32 me, Handle my_ped, u32 partner, std::optional<Handle> partner_ped)
{
    // is the Items tab of the weapon wheel or the trunk wheel open
    const bool open = any_wheel();
    if (open && !S.items_wheel)
        S.found.erase(WHEEL_ROOT); // just opened: what was remembered may be from the last time
    S.items_wheel = open;
    Buf<0x104> root;
    if (open && fields(WHEEL_ROOT, root.d, root.size) && root.d[0x103] == 1)
        S.items_seen = S.awake;
    if (S.clock < S.next_mask)
        return;
    S.next_mask = S.clock + 0.25;

    if (S.mask_event) {
        if (S.clock < S.mask_event->at)
            return;
        const MaskEvent event = *S.mask_event;
        S.mask_event.reset();
        const auto mine = head_of(my_ped);
        if (!mine)
            return;
        S.my_mask = face_hidden(my_ped) ? mine->mask : 0;
        S.my_clothes = mine->clothes;
        int changed = 0;
        for (const u32 kit : mine->clothes)
            changed += event.clothes.count(kit) ? 0 : 1;
        for (const u32 kit : event.clothes)
            changed += mine->clothes.count(kit) ? 0 : 1;
        const u64 now = *S.my_mask, mask = now ? now : event.old;
        const bool full = mask != 0 && full_mask(mask);
        say(fmt("masks: your mask %08X is %s, %s, %d other clothes changed", static_cast<u32>(mask), now ? "on" : "off", full ? "a full one" : "it leaves room for a hat and glasses", changed));
        end_masking();
        if (full && changed < 3)
            S.masking = Masking{now != 0, S.clock + MASK_WAIT};
        return;
    }
    const bool hidden = face_hidden(my_ped), was = S.my_mask && *S.my_mask != 0, used = S.awake - S.items_seen <= ITEMS_USED;
    if (S.clock >= S.next_heads || used || hidden != was) {
        S.next_heads = S.clock + 3;
        const auto mine = head_of(my_ped);
        if (!mine)
            return;
        const u64 now = hidden ? mine->mask : 0;
        if (S.my_mask && now != *S.my_mask && used) {
            S.mask_event = MaskEvent{*S.my_mask, now, S.clock + 0.75, S.my_clothes}; // let everything come on first
            return;
        }
        S.my_mask = now;
        S.my_clothes = mine->clothes;
        remember_head(me, *mine);
        if (partner_ped && !S.masking)
            if (const auto theirs = head_of(*partner_ped))
                remember_head(partner, *theirs);
    }
    if (S.masking && !S.dressing && !S.change) {
        if (partner_ped)
            mask_partner(partner, *partner_ped);
        else if (S.clock > S.masking->by)
            end_masking();
    }
}

// loot bag --------------------------------------------------------------------------------------

// How full a stash bag is, worked out as the game does it (shared.zscript f_63c47a, f_e4d49): every kind of loot has a size, a
// bag holds 100000, and from 98800 the game counts it as full.
constexpr int STASH_BAG = 1; // a carry type
constexpr u32 LOOT_SLOT = 0xE2F17C38, DUFFLE_BACK = 0x831E3BE5; // a bag's slot for loot, joaat("human_duffle_back")
constexpr int HOLDS = 100000, FULL = 98800;
constexpr int NEARLY = 95000; // his wish: between two tills their bag goes to you from here on
constexpr int A_BAG = 3; // what to hand over: 3 is the game's own "Hand Over Bag" (1 is "Hand Over Item"), from your hand or your back
static double percent(int fill) { return fill * 100.0 / HOLDS; }

static int size_of(u32 item)
{
    static const std::pair<u32, int> SIZES[] = { // what the loot is tagged as and its size, in the game's order: the first match counts
        {0x58229D71, 100}, {0xC4836E43, 130}, {0xA26A31FF, 200}, {0x3ECCEAC2, 400}, {0x8D2B51EB, 1000}, {0x3F31C960, 1900},
        {0xA2497C27, 2000}, {0x341B1FCC, 3000}, {0x57ADE6F1, 5000}, {0x645834EA, 6250}, {0xE8B60903, 8000}, {0x244693E3, 8500},
        {0x3EB51C2C, 8333}, {0x907E0278, 10000}, {0x69C14280, 12500}, {0x1CCC1B16, 15000}, {0x598C1565, 20000},
        {0xC53769A2, 30000}, {0xC656D24C, 100000},
    };
    const auto known = S.size_known.find(item);
    if (known != S.size_known.end())
        return known->second;
    int size = 0;
    for (const auto& s : SIZES) {
        if (call("ITEMDATABASE::_ITEMDATABASE_DOES_ITEM_HAVE_TAG", "u32,u32,b->b", {item, s.first, false}).yes()) {
            size = s.second;
            break;
        }
    }
    return S.size_known[item] = size;
}

static std::optional<Bag> read_bag(Handle entity, const char* where, bool with_own = false)
{
    if (!exists(entity))
        return std::nullopt;
    const Ret kind = call("ENTITY::_GET_CARRIABLE_ENTITY_CARRY_TYPE", "h->i32", {entity});
    if (!kind.ok || kind.i() != STASH_BAG)
        return std::nullopt;
    Buf<16> inventory;
    Guid guid;
    call("ENTITY::_GET_INFO_FOR_ITEM_ON_ENTITY", "h,buf,buf->", {entity, inventory, guid});
    int inv = inventory.i(0);
    const bool own = guid.empty();
    if (own) { // no item of who carries it: a character the game plays has a bag with an inventory of its own, as one on the floor
        if (!with_own)
            return std::nullopt;
        inv = call("INVENTORY::_INVENTORY_GET_INVENTORY_ID_FROM_OBJECT", "h->i32", {entity}).i(-1);
        if (inv == -1 || inv == 0)
            return std::nullopt;
        call("INVENTORY::_INVENTORY_IS_INVENTORY_ROOT_GUID", "i32,buf->", {inv, guid}); // gives it
        if (guid.empty())
            return std::nullopt;
    }
    const Ret kinds = call("INVENTORY::INVENTORY_GET_CHILDREN_IN_SLOT_COUNT", "i32,buf,u32->i32", {inv, guid, LOOT_SLOT});
    if (!kinds.ok)
        return std::nullopt;
    int fill = 0;
    for (int i = 0; i < std::min(kinds.i(), 64); i++) {
        Buf<64> item;
        if (call("INVENTORY::_INVENTORY_GET_CHILDREN_IN_SLOT_ITEM", "i32,buf,u32,i32,buf->b", {inv, guid, LOOT_SLOT, i, item}).yes())
            fill += size_of(item.u(0x10)) * item.i(0x30);
    }
    if (own && fill == 0) { // not in the place a player's bag has for loot: wherever it is in there
        std::string in;
        std::vector<std::pair<Guid, int>> look = {{guid, 0}};
        for (size_t n = 0; n < look.size() && look.size() < 100; n++)
            for (int i = 0; i < 64; i++) {
                Record item;
                auto [parent, deep] = look[n];
                if (!call("INVENTORY::_INVENTORY_GET_INVENTORY_ITEM_CHILD", "i32,buf,i32,buf->b", {inv, parent, i, item}).yes())
                    break;
                const int many = std::max(1, item.i(0x30));
                fill += size_of(item.u(0x10)) * many;
                if (in.size() < 170)
                    in += fmt(" %d:%08X in %08X x%d", deep, item.u(0x10), item.u(0x24), item.i(0x30));
                if (deep < 3)
                    look.push_back({item.guid(), deep + 1});
            }
        status("bag inside", in.empty() ? "nothing" : fmt("%.1f%%", percent(fill)) + in);
    }
    Buf<64> record;
    if (call("INVENTORY::INVENTORY_GET_INVENTORY_ITEM", "i32,buf,buf,b->b", {inv, guid, record, false}).yes())
        S.bag_items.insert(record.u(0x10));
    return Bag{guid, entity, where, fill, own};
}

static std::vector<Bag> bags_of(std::optional<Handle> ped, bool with_own = false)
{
    std::vector<Bag> list;
    if (!ped)
        return list;
    const std::optional<Bag> all[] = {
        read_bag(call("ENTITY::_GET_ENTITY_ATTACHED_TO_PED_LEFT_HAND", "h->h", {*ped}).h(), "left hand", with_own),
        read_bag(call("ENTITY::_GET_ENTITY_ATTACHED_TO_PED_RIGHT_HAND", "h->h", {*ped}).h(), "right hand", with_own),
        read_bag(call("ENTITY::_GET_ENTITY_ATTACHED_AT_SLOT", "h,u32->h", {*ped, DUFFLE_BACK}).h(), "back", with_own),
    };
    for (const auto& bag : all)
        if (bag)
            list.push_back(*bag);
    return list;
}

static std::string bag_list(const std::vector<Bag>& bags)
{
    std::string text;
    for (const Bag& b : bags)
        text += (text.empty() ? "" : ", ") + fmt("%s %.1f%%", b.where, percent(b.fill));
    return text;
}

constexpr double REMEMBER = 5; // seconds a bag may be out of sight, while it goes from hand to back
constexpr double WAIT = 30, STARTED = 1, ARRIVE = 8; // seconds: to get it done after filling a bag, for a handover to have started, and to finish
constexpr u32 INTERACTION = 0x31; // the script task a handover is

static Ret task_state(Handle ped) { return call("TASK::GET_SCRIPT_TASK_STATUS", "h,u32,b->i32", {ped, INTERACTION, false}); }
static bool under_way(const Ret& state) { return state.ok && (state.i() == 0 || state.i() == 1); } // queued, running; 7 = there is none
static bool may_give(Handle from, Handle to) { return call("TASK::_HAS_SOCIAL_INTERACTION_OPTION", "h,h,i32->b", {from, to, A_BAG}).yes(); }
static bool can_give_now(Handle from, Handle to) { return call("TASK::_IS_HANDOVER_POSSIBLE", "h,h->b", {from, to}).yes(); }
static bool interruptible(Handle ped) { return call("TASK::_IS_LOOT_TASK_INTERRUPTIBLE", "h,b->b", {ped, true}).yes(); }
static void give(Handle from, Handle to) { call("TASK::_HANDOVER_ITEM_TO_PED", "h,h,i32->", {from, to, A_BAG}); }

constexpr double THROW = 5; // metres
static std::optional<Handle> show_bag(Handle ped);
static bool back_taken(Handle ped) { return show_bag(ped).has_value(); }
static std::set<Guid> bag_list_ids(const std::vector<Bag>& bags)
{
    std::set<Guid> ids;
    for (const Bag& b : bags)
        ids.insert(b.id);
    return ids;
}

static void hand_over(Handle my_ped, std::optional<Handle> partner_ped, const std::vector<Bag>& mine)
{
    Handing& h = *S.handing;
    if (h.sent) {
        // a bag they didn't have before; the game gives a bag a new id when it changes hands (seen in game)
        for (const Bag& got : bags_of(partner_ped)) {
            if (!h.theirs.count(got.id)) {
                say(fmt("loot: your partner has the bag, %s, %.1f%% full, after %.1f seconds; you had: %s", got.where, percent(got.fill), S.clock - *h.sent, h.mine.c_str()));
                S.handing.reset();
                return;
            }
        }
        if (std::none_of(mine.begin(), mine.end(), [&](const Bag& b) { return b.id == h.gave; })) { // in the air, or on the floor
            if (S.clock < *h.sent + 4)
                return;
            say(fmt("loot: the bag is gone from you and your partner doesn't have it after %.1f seconds: it fell. Not tried again", S.clock - *h.sent));
            S.handing.reset();
            return;
        }
        for (const Bag& b : mine) // in the air it is still yours, with nothing in it (seen in game)
            if (b.id == h.gave && b.fill < h.held && S.clock < *h.sent + 4)
                return;
        // While you are busy the game can drop it without a word (seen in game, in a robbery). Then ask again.
        const Ret state = task_state(my_ped);
        if (S.clock < *h.sent + (under_way(state) ? ARRIVE : STARTED))
            return;
        say("loot: that handover did not happen (state " + state.text() + ")");
        h.sent.reset();
    }
    const Bag* bag = nullptr;
    bool another = false;
    for (const Bag& b : mine) {
        if (!h.id || b.id == *h.id)
            bag = bag ? bag : &b;
        else
            another = another || (std::strcmp(b.where, "back") != 0 && b.fill < FULL);
    }
    std::string why;
    if (!bag)
        why = "you have no stash bag";
    else if (h.id && std::strcmp(bag->where, "back") == 0 && another)
        why = "you already took out another bag"; // the game picks the one in your hand, and that one is not full
    else if (h.bags != bag_list_ids(mine))
        h.bags = bag_list_ids(mine), h.steady = S.clock, why = "your bags just changed"; // while you loot, a new one comes to your hand
    else if (S.clock - h.steady < 1)
        why = "your bags just changed";
    else if (!partner_ped)
        why = "your partner is not with you";
    else if (!may_give(my_ped, *partner_ped))
        why = "your partner can't take another bag";
    else if (back_taken(*partner_ped))
        why = "your partner has a bag of their own on their back"; // yours would fall to the floor (seen in game)
    else if (apart(my_ped, *partner_ped) > THROW)
        why = "your partner is too far away";
    else if (!can_give_now(my_ped, *partner_ped))
        why = "not possible right now";
    else if (!interruptible(my_ped))
        why = "you are busy looting";
    if (h.why != why && !why.empty()) {
        const std::string theirs = bag_list(bags_of(partner_ped));
        say("loot: waiting: " + why + " (your partner has: " + (theirs.empty() ? "no bag" : theirs) + ")");
    }
    h.why = why;
    if (S.clock > h.by) {
        say("loot: no handover: " + (why.empty() ? "it did not happen" : why));
        if (h.forced)
            show("Can't hand over the bag: " + (why.empty() ? "try again" : why));
        S.handing.reset();
        return;
    }
    if (!why.empty())
        return;
    const double metres = apart(my_ped, *partner_ped);
    for (const Bag& b : bags_of(partner_ped))
        h.theirs.insert(b.id);
    h.sent = S.clock, h.gave = bag->id, h.held = bag->fill;
    h.mine = bag_list(mine);
    say(fmt("loot: handing over a bag, you have: %s, partner at %.1f m", h.mine.c_str(), metres));
    give(my_ped, *partner_ped);
}

static void sync_loot(Handle my_ped, std::optional<Handle> partner_ped)
{
    const std::vector<Bag> mine = bags_of(my_ped);
    for (const Bag& bag : mine) {
        const auto before = S.bags_seen.find(bag.id);
        const bool known = before != S.bags_seen.end();
        if (!known || before->second.fill != bag.fill)
            say(fmt("loot: bag, %s: %.1f%% full (%d of %d)%s", bag.where, percent(bag.fill), bag.fill, HOLDS, known ? "" : ", first seen"));
        // Only this: a bag you were carrying gets loot added and is full by that. Not one that already was when you got it.
        if (S.on["loot"] && known && before->second.fill < FULL && bag.fill >= FULL && !S.handing && !S.stowing) {
            say("loot: you filled your bag");
            S.handing = Handing{bag.id, false, S.clock + WAIT, std::nullopt, {}, "", ""};
        }
        S.bags_seen[bag.id] = SeenBag{bag.fill, S.clock};
    }
    for (auto seen = S.bags_seen.begin(); seen != S.bags_seen.end();)
        seen = S.clock - seen->second.at > REMEMBER ? S.bags_seen.erase(seen) : std::next(seen);
    if (S.forced_bag) {
        S.forced_bag = false;
        if (!S.handing)
            S.handing = Handing{std::nullopt, true, S.clock + 3, std::nullopt, {}, "", ""};
    }
    if (S.handing)
        hand_over(my_ped, partner_ped, mine);
}

// bags in the boot -------------------------------------------------------------------------------

// Your partner plays the game's own "stow" (the trunk wheel's action, gamemodes f_deed8). For you the game's trunk script then
// moves the bag. For a partner it can't: it looks the bag's owner up from the bag itself (gamemodes f_21e7ce, shared f_726c32),
// a carried bag has no inventory of its own, and it quits without a word. So the mod does that last step, with the same single
// call the game ends in for your own bags (shared f_693dc0): the bag moves with all that is in it, or not at all.
constexpr u32 BOOT_SLOT = 0x23C538BE; // a vehicle's slot for its boot
constexpr int BOOT_DOOR = 5, CLOSE = 0, PUT_IN = 3; // the boot's door, the actions
constexpr double STOW_ALL = 60; // seconds for all of it, counted again from every bag that is in
constexpr double STOW_STEP = 12; // seconds one bag may take. Nothing is ever asked twice for a bag.
constexpr double AT_BOOT = 6, BAG_LEAVES = 1.1; // metres from the middle of the vehicle, at most; seconds your partner stands still at the boot until their hand is in it

// What kind of thing an item is: the item database lists places by kind.
static u32 kind_of(u32 item)
{
    Buf<48> info;
    return call("ITEMDATABASE::ITEMDATABASE_FILLOUT_ITEM_INFO", "u32,buf,u32->b", {item, info, 0u}).yes() ? info.u(4) : 0;
}

static bool fits_a_bag(u32 place)
{
    if (!S.bag_places) {
        const u32 kind = kind_of(0x0F8B3AA4);
        std::set<u32> places;
        const int many = std::min(call("ITEMDATABASE::_ITEMDATABASE_GET_FITS_SLOT_COUNT", "u32,u32->i32", {kind, 0u}).i(), 64);
        for (int i = 0; i < many; i++) {
            Buf<16> out;
            if (call("ITEMDATABASE::_ITEMDATABASE_GET_FITS_SLOT_INFO", "u32,i32,buf,u32->b", {kind, i, out, 0u}).yes())
                places.insert(out.u(0));
        }
        S.bag_places = places;
    }
    return S.bag_places->count(place) != 0;
}

// A vehicle's boot: how many stash bags are in it, how many more fit, and the first free place for one. Nothing when it has no
// boot or it can't be read. What the game's own wheel looks at before "Stow".
struct Boot { int inventory; Guid guid; int bags = 0, free = 0; u32 place = 0; };

static std::optional<Boot> read_boot(Handle vehicle)
{
    Buf<16> inventory;
    Guid guid;
    Record record;
    call("ENTITY::_GET_INFO_FOR_ITEM_ON_ENTITY", "h,buf,buf->", {vehicle, inventory, guid});
    const int inv = inventory.i(0);
    if (guid.empty() || !call("INVENTORY::_INVENTORY_GET_CHILDREN_IN_SLOT_ITEM", "i32,buf,u32,i32,buf->b", {inv, guid, BOOT_SLOT, 0, record}).yes())
        return std::nullopt;
    Boot boot{inv, record.guid()};
    for (const Record& thing : children(inv, record))
        boot.bags += S.bag_items.count(item_of(thing)) ? 1 : 0;
    const u32 kind = kind_of(item_of(record));
    const int many = std::min(call("ITEMDATABASE::_ITEMDATABASE_GET_HAS_SLOT_COUNT", "u32,u32->i32", {kind, 0u}).i(), 64);
    for (int i = 0; i < many; i++) {
        Buf<16> out;
        if (!call("ITEMDATABASE::_ITEMDATABASE_GET_HAS_SLOT_INFO", "u32,i32,buf,u32->b", {kind, i, out, 0u}).yes() || !fits_a_bag(out.u(0)))
            continue;
        const Ret used = call("INVENTORY::INVENTORY_GET_CHILDREN_IN_SLOT_COUNT", "i32,buf,u32->i32", {inv, boot.guid, out.u(0)});
        if (used.ok && used.i() == 0 && boot.free++ == 0)
            boot.place = out.u(0);
    }
    return boot;
}

static Buf<96> storage(Handle vehicle, int action, Handle bag = {})
{
    Buf<96> data;
    data.set(0x04, action);
    data.set(0x10, vehicle);
    data.set(0x34, 2);
    data.set(0x44, bag);
    return data;
}

static void stop_stowing(const std::string& text, const char* message = nullptr)
{
    say("boot: " + text);
    if (message && S.stowing && S.stowing->forced)
        show(message);
    S.stowing.reset();
}

// Moves a bag out of its owner's inventory into the boot.
static bool move_bag(Bag bag, Boot boot)
{
    Buf<16> inventory, out;
    Guid guid;
    call("ENTITY::_GET_INFO_FOR_ITEM_ON_ENTITY", "h,buf,buf->", {bag.entity, inventory, guid});
    const int from = inventory.i(0);
    if (guid != bag.id || from == boot.inventory || boot.place == 0) {
        say(fmt("boot: not moved: inventory %08X to %08X, place %08X", static_cast<u32>(from), static_cast<u32>(boot.inventory), boot.place));
        return false;
    }
    const bool ok = call("INVENTORY::_INVENTORY_TRANSFER_ITEM", "i32,i32,buf,i32,buf,u32,buf->b", {from, boot.inventory, guid, 1, boot.guid, boot.place, out}).yes();
    say(fmt("boot: moved from inventory %08X to %08X, place %08X: %s", static_cast<u32>(from), static_cast<u32>(boot.inventory), boot.place, ok ? "yes" : "refused"));
    return ok;
}

// Moving a bag leaves what you see of it on the one who had it. The game's trunk script then takes that away (gamemodes f_2bf32);
// these are its calls.
static void take_away(Handle bag)
{
    if (!exists(bag))
        return;
    if (!call("TASK::GET_IS_CARRIABLE_ENTITY", "h->b", {bag}).yes()) {
        say("boot: the empty bag on your partner can't be taken away");
        return;
    }
    call("ENTITY::SET_ENTITY_AS_MISSION_ENTITY", "h,b,b->", {bag, true, true});
    call("ENTITY::SET_ENTITY_VISIBLE", "h,b->", {bag, false});
    Buf<16> ref;
    ref.set(0, bag);
    call("ENTITY::_DELETE_CARRIABLE", "buf->", {ref});
    say(fmt("boot: the bag on your partner is taken away: %s", exists(bag) ? "not yet" : "yes"));
}

// What is left of a bag whose contents are in a boot already: you see it, but no inventory has it.
static bool is_leftover(Bag bag)
{
    Buf<16> inventory;
    Guid guid;
    Buf<64> record;
    call("ENTITY::_GET_INFO_FOR_ITEM_ON_ENTITY", "h,buf,buf->", {bag.entity, inventory, guid});
    const Ret there = call("INVENTORY::INVENTORY_GET_INVENTORY_ITEM", "i32,buf,buf,b->b", {inventory.i(0), guid, record, false});
    return bag.fill == 0 && !guid.empty() && there.ok && !there.yes();
}

// One bag at a time: your partner is asked to stow it, once; when they stand at the boot the bag is moved, once; then the boot
// must have one more. Your own hands and bags are never used.
static void put_in_boot(std::optional<Handle> partner_ped)
{
    Stowing& s = *S.stowing; // gone after stop_stowing
    std::string why;
    if (!exists(s.vehicle)) {
        stop_stowing("the vehicle is gone");
        return;
    }
    if (!partner_ped)
        why = "your partner is not with you";
    else if (in_vehicle(*partner_ped))
        why = "your partner is in a vehicle";
    if (s.closing) {
        // Someone who opens the boot closes it: the missions do that with the same two calls.
        if (S.clock > *s.closing) {
            const bool open = call("VEHICLE::GET_VEHICLE_DOOR_ANGLE_RATIO", "h,i32->f32", {s.vehicle, BOOT_DOOR}).f() > 0.1f;
            if (why.empty() && open && S.awake - S.trunk_seen > 0.4) {
                Buf<96> data = storage(s.vehicle, CLOSE);
                call("TASK::_TASK_VEHICLE_DOOR_INTERACT", "h,buf,i32,b->b", {*partner_ped, data, BOOT_DOOR, false});
            }
            stop_stowing(fmt("done, %d bag(s); the boot was %s", s.put, open ? "open" : "closed"));
        }
        return;
    }
    std::vector<Bag> theirs;
    for (const Bag& b : bags_of(partner_ped))
        if (!s.done.count(b.id))
            theirs.push_back(b);
    const auto boot = read_boot(s.vehicle);
    const Bag* bag = nullptr;
    for (const Bag& b : theirs)
        if (s.sent && b.id == s.bag)
            bag = &b;
    if (s.sent) {
        const bool busy = partner_ped && under_way(task_state(*partner_ped));
        s.ran = s.ran || busy;
        if ((s.moved || !bag) && boot && boot->bags > s.boot) {
            if (s.done.insert(s.bag).second) {
                say(fmt("boot: the bag is in, the boot has %d", boot->bags));
                if (bag)
                    take_away(bag->entity);
            }
            if (busy && S.clock < *s.sent + 2 * STOW_STEP)
                return; // let them finish
            s.put++, s.by = S.clock + STOW_ALL;
            s.sent.reset(), s.still.reset(), s.moved.reset(), s.ran = false;
        } else if (s.moved || !bag) {
            if (!s.moved)
                s.moved = S.clock; // it left them without the mod: the boot may still get it
            if (S.clock > *s.moved + 5)
                stop_stowing(fmt("stopped: the boot does not have one more (%d, was %d); your partner %s the bag", boot ? boot->bags : -1, s.boot, bag ? "still has" : "no longer has"), "The bag did not go in the boot");
        } else if (!why.empty()) {
            stop_stowing("stopped: " + why, ("Your partner can't stow the bag: " + why).c_str());
        } else {
            const double far = apart(*partner_ped, s.vehicle);
            const Ret here = call("ENTITY::GET_ENTITY_COORDS", "h,b->v3", {*partner_ped, true});
            std::array<float, 4> spot{};
            std::memcpy(spot.data(), here.r, 16);
            if (!busy || !s.still || std::hypot(spot[0] - s.spot[0], spot[1] - s.spot[1]) > 0.25)
                s.spot = spot, s.still = S.clock; // still on their way
            const bool open = call("VEHICLE::GET_VEHICLE_DOOR_ANGLE_RATIO", "h,i32->f32", {s.vehicle, BOOT_DOOR}).f() > 0.1f;
            const bool now = (busy && open && far >= 0 && far <= AT_BOOT && S.clock >= *s.still + BAG_LEAVES) || (!busy && (s.ran || S.clock > *s.sent + 2)) || S.clock > *s.sent + STOW_STEP;
            if (!now)
                return;
            say(fmt("boot: %.1f s after asking, your partner is %.1f m from the middle of the vehicle, their task %s", S.clock - *s.sent, far, busy ? "runs" : s.ran ? "has ended" : "did not start"));
            if (far < 0 || far > NEAR_VEHICLE)
                stop_stowing("stopped: your partner did not get to the boot", "Your partner can't get to the boot");
            else if (!boot || boot->free <= 0 || !move_bag(*bag, *boot))
                stop_stowing("stopped: the bag stays with your partner", "The bag did not go in the boot");
            else
                s.moved = S.clock;
        }
        return;
    }
    if (why.empty()) {
        const bool full = boot && boot->free <= 0;
        if (theirs.empty() || full) {
            if (s.put > 0)
                s.closing = S.clock + 0.5;
            else if (full && !theirs.empty())
                stop_stowing("the boot is full", "The boot is full");
            else
                stop_stowing("your partner has no bag", "Your partner has no stash bag");
            return;
        }
        if (!boot) {
            why = "this vehicle has no boot to use";
        } else if (S.awake - S.trunk_seen < 0.4) {
            why = "you are still at the boot"; // your own bags go first
        } else if (!near_to(*partner_ped, s.vehicle, NEAR_PARTNER)) {
            why = "your partner is too far away";
        } else if (!interruptible(*partner_ped)) {
            why = "your partner is busy";
        } else if (is_leftover(theirs[0])) {
            say("boot: your partner still shows a bag that is no longer theirs");
            s.done.insert(theirs[0].id);
            take_away(theirs[0].entity);
            return;
        } else {
            s.sent = S.clock, s.boot = boot->bags, s.bag = theirs[0].id;
            Buf<96> data = storage(s.vehicle, PUT_IN, theirs[0].entity);
            const bool ok = call("TASK::_TASK_VEHICLE_STORAGE_INTERACTION", "h,buf->b", {*partner_ped, data}).yes();
            say(fmt("boot: your partner stows a bag, %s, %.1f%% full; they have %d, the boot has %d and room for %d; asked: %s", theirs[0].where, percent(theirs[0].fill), static_cast<int>(theirs.size()), boot->bags, boot->free, ok ? "yes" : "no"));
            return;
        }
    }
    if (s.why != why)
        say("boot: waiting: " + why);
    s.why = why;
    if (S.clock > s.by)
        stop_stowing("given up: " + why, ("Your partner can't stow the bag: " + why).c_str());
}

// The vehicles near you, nearest first, found the way the game's scripts do it (gamemodes f_2470c7): the game puts the vehicles
// around a point in a set, the set is read and thrown away.
// Never use VEHICLE::GET_CLOSEST_VEHICLE for this: it crashed the game (1.1.0, 24 Dec 2026), and the game's scripts don't use it.
static std::vector<Handle> things_near(Handle my_ped, double metres, int kind)
{
    std::vector<Handle> list;
    const Ret here = call("ENTITY::GET_ENTITY_COORDS", "h,b->v3", {my_ped, true});
    if (!here.ok)
        return list;
    const Ret set = call("ITEMSETS::CREATE_ITEMSET", "b->i32", {true});
    if (!set.ok || !call("ITEMSETS::IS_ITEMSET_VALID", "i32->b", {set.i()}).yes())
        return list;
    std::vector<std::pair<double, Handle>> found;
    const int many = std::min(call("ENTITY::_GET_ENTITIES_NEAR_POINT", "v3,f32,i32,i32->i32", {here.h(), metres, set.i(), kind}).i(), 128);
    for (int i = 0; i < many; i++) {
        const Ret item = call("ITEMSETS::GET_INDEXED_ITEM_IN_ITEMSET", "i32,i32->i32", {i, set.i()});
        if (!item.ok || !call("MISC::_DOES_ITEM_HAVE_VALID_BASE", "i32->b", {item.i()}).yes())
            continue;
        const Handle vehicle = call("MISC::_GET_ENTITY_FROM_ITEM", "i32->h", {item.i()}).h();
        const double far = exists(vehicle) ? apart(my_ped, vehicle) : -1;
        if (far >= 0 && far <= metres)
            found.push_back({far, vehicle});
    }
    call("ITEMSETS::DESTROY_ITEMSET", "i32->", {set.i()});
    std::sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    for (const auto& [far, vehicle] : found)
        list.push_back(vehicle);
    return list;
}

static std::vector<Handle> vehicles_near(Handle my_ped, double metres) { return things_near(my_ped, metres, 2); }

static Handle nearest_boot(Handle my_ped)
{
    for (Handle vehicle : vehicles_near(my_ped, NEAR_VEHICLE))
        if (read_boot(vehicle))
            return vehicle;
    return {};
}

// The vehicle whose boot you use: the nearest one with a boot, also one you never sat in. If that can't be told, the one you or
// your partner used last.
static Handle boot_vehicle(Handle my_ped, std::optional<Handle> partner_ped)
{
    const auto usable = [&](Handle v) { return exists(v) && near_to(my_ped, v, NEAR_VEHICLE); };
    if (S.forced_stow || S.clock >= S.next_search || (S.near_boot.valid() && !usable(S.near_boot))) {
        S.next_search = S.clock + 1;
        S.near_boot = {};
        if (!S.broken["vehicle search"]) {
            const std::string part = std::exchange(S.part, "vehicle search"); // if it fails, only this goes off
            S.near_boot = nearest_boot(my_ped);
            S.part = part;
        }
    }
    const char* from = "nearest";
    Handle vehicle = S.near_boot;
    if (!vehicle.valid()) {
        from = "last";
        vehicle = call("PLAYER::GET_PLAYERS_LAST_VEHICLE", "->h").h();
    }
    if (!usable(vehicle)) {
        from = "last used";
        vehicle = call("PED::_GET_LAST_VEHICLE_PED_WAS_USING", "h->h", {my_ped}).h();
        if (!usable(vehicle) && partner_ped)
            vehicle = call("PED::_GET_LAST_VEHICLE_PED_WAS_USING", "h->h", {*partner_ped}).h();
    }
    if (!usable(vehicle))
        return {};
    status("boot vehicle", from);
    return vehicle;
}

static void sync_boot(Handle my_ped, std::optional<Handle> partner_ped)
{
    if (S.stowing)
        put_in_boot(partner_ped);
    if (S.stowing && !S.forced_stow) {
        S.boot_seen.reset();
        return;
    }
    const Handle vehicle = boot_vehicle(my_ped, partner_ped);
    if (!vehicle.valid()) {
        S.boot_seen.reset();
        if (S.forced_stow) {
            S.forced_stow = false;
            show("Your vehicle is not close enough");
        }
        return;
    }
    const auto start = [&](bool forced) { S.stowing = Stowing{vehicle, forced, S.clock + STOW_ALL}; };
    if (S.forced_stow) {
        S.forced_stow = false;
        if (!S.stowing)
            start(true);
        return;
    }
    if (!S.on["boot"] || S.stowing) {
        S.boot_seen.reset();
        return;
    }
    // You put a bag in: you have one less and the boot has one more. A bag you drop or give away is only the first.
    const auto boot = read_boot(vehicle);
    const int mine = static_cast<int>(bags_of(my_ped).size());
    const auto before = S.boot_seen;
    if (boot)
        S.boot_seen = BootSeen{vehicle, boot->bags, mine};
    else
        S.boot_seen.reset();
    if (boot && before && before->vehicle == vehicle) {
        if (mine < before->mine)
            S.mine_less = S.clock;
        if (boot->bags > before->bags)
            S.boot_more = S.clock;
        if (S.clock - S.mine_less < 5 && S.clock - S.boot_more < 5) {
            S.mine_less = S.boot_more = NEVER;
            say(fmt("boot: you put a bag in, it has %d", boot->bags));
            start(false);
        }
    }
}

// menu ------------------------------------------------------------------------------------------

// The first person FOV: the launcher's, when it has one and you want that, else the number in the menu.
constexpr int GAME_FOV = 84; // the game's own, across a 16:9 screen

constexpr int MENU_X = 65, MENU_Y = 40;
static int menu_part(const char* id, int normal);
static int own_fov()
{
    std::string text;
    const int is = host::get("fov", text) ? std::atoi(text.c_str()) : 0;
    return is >= 60 && is <= 120 ? is : GAME_FOV;
}

static void sync_fov()
{
    if (S.clock < S.next_fov)
        return;
    S.next_fov = S.clock + 1;
    std::string where;
    const int theirs = host::get("fov_alone") ? 0 : host::launcher_fov(where);
    const int want = theirs ? theirs : own_fov();
    const std::string why = host::fov(want == GAME_FOV ? 0 : want);
    status("fov", fmt("%d degrees, %s%s%s", want, theirs ? ("from " + where).c_str() : want == GAME_FOV ? "the game's own" : "from the menu", why.empty() ? "" : ", but ", why.c_str()));
    if (const std::string seen = host::fov_seen(); !seen.empty())
        status("fov seen", seen);
}

static std::string pad_name(const std::string& pad) // for the menu: on every controller
{
    const std::string one = pad_words(pad, false), other = pad_words(pad, true);
    return one == other ? "D-pad " + one : one + " / " + other;
}
static std::string bind_row(int act)
{
    return std::string(BINDS[act].name) + ": " + (S.asking == act ? "press any button or key" : !S.asking_note.empty() && S.noted_for == act ? S.asking_note : pad_name(S.pads[act]) + (S.keys[act].empty() ? "" : ", key " + S.keys[act]));
}

static void show_binds()
{
    for (int i = 0; i < ACTS; i++)
        host::menu_label((std::string("bind_") + BINDS[i].id).c_str(), bind_row(i));
}

// Shown at the same time, so they can't share a button or key: which other one has it? ACTS for none.
static int clash(int act, const std::string& is, bool key)
{
    for (const auto& [a, b] : {std::pair{SEAT, ROB}, std::pair{SEAT, SECURE}, std::pair{ROB, SECURE}, std::pair{PREFER, EQUIP}, std::pair{UNLOCK, SEAT}, std::pair{UNLOCK, ROB}, std::pair{UNLOCK, SECURE}})
        if (act == a || (act == b && (a != UNLOCK || key || host::get("pad_unlock")))) // that one gives way, unless you chose its button
            if (const int other = act == a ? b : a; (key ? S.keys[other] : S.pads[other]) == is)
                return other;
    return ACTS;
}

static void save_bind(int act, const std::string& is, bool key)
{
    (key ? S.keys : S.pads)[act] = is;
    host::set(std::string(key ? "key_" : "pad_") + BINDS[act].id, is);
    settle_unlock();
    say(fmt("buttons: %s is %s %s", BINDS[act].name, key ? "key" : "button", is.empty() ? "none" : is.c_str()));
}

// A row was chosen: the next button, key or mouse button you press is it. Nothing else changes. Escape leaves it, Backspace makes
// this one as it was at first.
static void ask_key()
{
    if (!S.asking_note.empty() && S.clock > S.note_until)
        S.asking_note.clear(), show_binds();
    if (S.asking < 0)
        return;
    const std::string key = host::pressed_key(); // first: the launchers also make a button of a key
    std::string pad;
    if (key.empty())
        for (const char* p : ALL_PADS)
            if (host::pad_down(p)) {
                pad = p;
                break;
            }
    if (key.empty() && pad.empty())
        S.asking_free = true;
    const bool late = S.clock - S.asking_from > 10;
    if (!late && ((key.empty() && pad.empty()) || !S.asking_free))
        return;
    const int act = S.asking;
    const Bind& b = BINDS[act];
    S.asking = -1, S.asked_at = S.clock;
    if (!late && key == "BACKSPACE") {
        host::remove(std::string("pad_") + b.id), host::remove(std::string("key_") + b.id);
        read_binds();
    } else if (!late && key != "ESCAPE") {
        const bool is_key = !key.empty();
        const std::string& is = is_key ? key : pad;
        const int other = clash(act, is, is_key);
        if (other != ACTS)
            S.asking_note = "taken by " + std::string(BINDS[other].name);
        else if (!is_key && std::none_of(b.pads.begin(), b.pads.end(), [&](const char* p) { return is == p; }))
            S.asking_note = act == CRIMS ? "only L2, R2, L3 or R3 work here" : "only Triangle, Circle, Cross or Square work here";
        else
            save_bind(act, is, is_key);
        S.noted_for = act, S.note_until = S.clock + 3;
    }
    show_binds();
}

static void menu_number_event(const std::string& id, int value)
{
    if (id == "menu_x" || id == "menu_y")
        return host::set(id, std::to_string(value));
    if (id != "fov")
        return;
    host::set("fov", std::to_string(value));
    S.next_fov = 0;
    std::string where;
    if (!host::get("fov_alone") && host::launcher_fov(where)) // you want this number, not theirs
        host::set("fov_alone", true), host::menu_show("fov_launcher", false);
}

static void clear_routes();
static void press_survey(bool guards);
static bool warp_event(const std::string& id);
static void press_bomb_test();
static void press_blow_test();
static void menu_event(const std::string& id, bool value)
{
    for (int i = 0; i < ACTS; i++)
        if (id == std::string("bind_") + BINDS[i].id) {
            if (S.asking >= 0 || S.clock - S.asked_at < 0.4)
                return; // the button you press for it can also be the one that chooses a row
            S.asking = i, S.asking_note.clear(), S.asking_from = S.clock, S.asking_free = false;
            return show_binds();
        }
    if (id == "binds" || id == "binds_back") {
        S.asking = -1;
        show_binds();
        host::menu_go(id == "binds" ? 1 : 0);
    } else if (id == "debug_page" || id == "debug_back") {
        host::menu_go(id == "debug_page" ? 2 : 0);
    } else if (id == "route_clear") {
        clear_routes();
    } else if (warp_event(id)) {
    } else if (id == "bomb_test") {
        press_bomb_test();
    } else if (id == "blow_test") {
        press_blow_test();
    } else if (id == "survey") {
        press_survey(false);
    } else if (id == "survey_guards") {
        press_survey(true);
    } else if (id == "binds_reset") {
        for (const Bind& b : BINDS)
            host::remove(std::string("pad_") + b.id), host::remove(std::string("key_") + b.id);
        S.asking = -1;
        read_binds(), show_binds();
        say("buttons: as they were");
    } else if (id == "fov_launcher") {
        host::set("fov_alone", !value);
        S.next_fov = 0;
    } else if (id == "dress") {
        S.forced = true, S.broken["clothes"] = false;
    } else if (id == "bag") {
        S.forced_bag = true, S.broken["loot"] = false;
    } else if (id == "stowbag") {
        S.forced_stow = true, S.broken["boot"] = false;
    } else if (S.on.count(id)) {
        if (id == "debugging") {
            S.last_status.clear(); // turned on: how things stand is written again
            if (!value)
                say("debugging off: nothing more is written");
        }
        S.on[id] = value;
        S.broken[id == "always" ? "clothes" : id] = false;
        host::set(id, value);
        say(id + (value ? " on" : " off"));
    }
}

// The same settings for the page in the pause menu. Told again when something changed.
static void give_page()
{
    using page::HEADER; using page::SWITCH; using page::SLIDER; using page::BUTTON;
    const auto on = [](const char* id, const char* label, const char* about) { return page::Row{SWITCH, id, label, about, S.on[id], 0, 1, 0}; };
    page::Tab partner{"Partner", {
        {HEADER, "", "Guns and clothes", ""},
        on("trunk", "Take long guns from the trunk", "Your partner takes out the gun you set for that slot. Play as them and use Set preferred gun in the trunk wheel to choose it. Quick equip takes out your own."),
        on("clothes", "Change out of known clothes", "When you change at your vehicle into clothes the police don't recognise, and they know your partner's, your partner puts on a saved outfit they don't."),
        on("always", "Always change with you", "Your partner changes every time you do at your vehicle, also when their own clothes are fine. Works with or without the switch above."),
        on("masks", "Hat and glasses with a gaiter", "You put on a full mask, your partner a gaiter or bandana: they also put on the hat and glasses they wore last. You take your mask off: all of theirs comes off."),
        {HEADER, "", "Bags", ""},
        on("loot", "Hand over full bags", "The moment you fill your stash bag, you hand it to your partner. Not in missions."),
        on("boot", "Partner stows bags too", "When you put a stash bag in the boot, your partner puts theirs in as well."),
        on("together", "Together after a load", "Remembers with every save if your partner was with you. Load it and they are next to you again. Works for saves you make from now on. Not in missions. By kunaiss."),
        {HEADER, "", "Orders", ""},
        on("seat", "Passenger seat", "On the Crims page of your partner's menu: they get into the passenger seat of the car you stand next to, or else the last one you used, and wait for you. Not in missions."),
        on("rob", "Rob the place", "On the Crims page of your partner's menu, in stores: they smash the cases and fill their bag until nothing is left, and hand you the bag when it is full. Not in missions."),
        on("own_tills", "Partner empties the tills", "With Rob the place: your partner sends whoever stands at a till away and empties it, after the money on the counter and the display cases."),
        on("secure", "Disable the security", "On the Crims page of your partner's menu, in stores with an alarm or a camera recorder: they open locked doors on the way with a snap gun, switch the alarm off and take the tape. No gun in their hands. A guard in the back gets a shot in the leg. Not in missions."),
        on("secure_page", "Choose what to disable", "With Disable the security: the row opens a page, and you choose the alarm, the tape or the guards. Your partner does only that. With one thing in the store it stays one order."),
        on("locked_stops", "Stop at a locked door", "With Disable the security: is the alarm or the tape behind a locked door, your partner drops that order and you are told why. Have the door opened first, with its own order, and then order it again. Off: they open a lock on their way, with you."),
        on("plant", "Sticky bomb on a door", "With Disable the security: at a door that only opens with explosives, your partner puts one of your sticky bombs on it. You blow it with a short press of right on the D-pad (your detonate key on a keyboard) or with the same row."),
        on("glow", "Glow on the guard", "The guards your partner takes out glow pink, until they are down."),
        on("glow_things", "Glow on what your partner goes for", "The car your partner would take the passenger seat of glows pink while their menu is open, and until they sit in it. So does the locked door they are to open, also one for a sticky bomb, until it is open. While they disable the security: the alarm or the camera recorder they are going for. While they rob a store: the till, the money or the display case they are going for, one at a time."),
        {HEADER, "", "On the screen", ""},
        on("no_popups", "Hide text popups", "The short messages of this mod on the screen, like Alarm off or Unlock cancelled, are not shown. Prompts, the glow and the warning bar stay. You are still told when something broke or got lost.")}};
    page::Tab camera{"Camera", {
        {HEADER, "", "First person", ""},
        on("first", "First person", "Click R3 to go to first person and back. While you aim it goes round: third person, down the sights or scope, first person. Hold R3 to look behind."),
        {SLIDER, "fov", "Field of view", "How wide you see in first person, in degrees across a 16:9 screen. 84 is the game's own. Zooming in while you aim stays as strong as it was.", own_fov(), 60, 120, GAME_FOV},
        {SWITCH, "fov_launcher", "Same as your launcher", "When you set a first person field of view in Larp-More-Better or VODKA, that one is used. Moving the slider above turns this off.", !host::get("fov_alone"), 0, 1, 1},
        {HEADER, "", "Your partner's menu in first person", ""},
        {SLIDER, "menu_x", "From the left", "Where the menu floats in first person, in percent of the screen's width.", menu_part("menu_x", MENU_X), 5, 95, MENU_X},
        {SLIDER, "menu_y", "From the top", "Where the menu floats in first person, in percent of the screen's height.", menu_part("menu_y", MENU_Y), 5, 95, MENU_Y}}};
    page::Tab debug{"Debug", {
        {HEADER, "", std::string("Better Crims ") + VERSION, ""},
        on("debugging", "Debugging", "For testing, off for normal play. Writes everything the mod does to crims.log and lets the rest of this page work. Off: only the version and what stopped working is written. For a report: turn it on, do it again, send crims.log."),
        on("debug", "Show what they are doing", "In a store: their order, the places and doors they try, their way and their bag on the screen. The End key does the same. Off again after a restart."),
        on("map", "Live map", "Writes down where you, your partner, the guards and the people near you are, and the walls around you, for the Live page on this computer. It only looks, nothing in the game changes. Not in missions and cutscenes."),
        on("layouts", "Save store layouts", "For testing: when you are in a store on foot, its floor, walls, doors, alarm, recorder and tills are written to a file next to the settings, once for each store, and where everyone stands at an order for the security goes into crims.log. It only looks, nothing in the game changes."),
        {HEADER, "", "Go to a store", ""},
        {page::ACTION, "warp_bank", "Go to the nearest bank", "For testing: puts you and your partner inside the nearest one you aren't at yet. On foot, and not in a mission."},
        {page::ACTION, "warp_payday", "Go to the nearest payday loan store", "For testing: puts you and your partner inside the nearest one you aren't at yet. On foot, and not in a mission."},
        {page::ACTION, "warp_pawn", "Go to the nearest pawn shop", "For testing: puts you and your partner inside the nearest one you aren't at yet. On foot, and not in a mission."},
        {page::ACTION, "warp_jewelry", "Go to the nearest jewelry store", "For testing: puts you and your partner inside the nearest one you aren't at yet. On foot, and not in a mission."},
        {HEADER, "", "Sticky bombs", ""},
        {page::ACTION, "blow_test", "Blow the bomb door near you", "For testing: at a door that only opens with explosives. Get 10 metres back and an explosion goes off at the door, to see if that opens it. A real one, and it counts as yours: save first. With a sticky bomb in your hand it also writes down how you hold it."},
        {page::ACTION, "bomb_test", "Put two sticky bombs on the wall", "For testing: makes a bomb in two ways on the wall in front of you, and writes down where each one goes. Hold a sticky bomb in your hand and stand 1 to 3 metres from a wall. Real bombs: get back before you blow them."},
        {HEADER, "", "The way to a store's security", ""},
        {page::ACTION, "route_clear", "Clear the routes and look again", "Forgets the ways in that were found at the store you are at, and looks for them again from where your partner is. Now: " + S.route_words + "."}}};
    page::Tab buttons{"Buttons", {{HEADER, "", "Controller, keyboard and mouse", ""}}};
    static const char* const WHAT[ACTS] = {
        "In the weapon wheel at the trunk: the long gun you look at becomes the one for that slot.", "In the weapon wheel at the trunk: takes out the guns you set.",
        "To first person and back. With R3 it also goes round the sights while you aim, any other button only switches between third and first person.",
        "In your partner's menu: opens the page with the orders of this mod. On a controller only the triggers and stick clicks work here, the others give the game's own orders in that menu.",
        "On the Crims page of your partner's menu.", "On the Crims page of your partner's menu, in a store.", "On the Crims page of your partner's menu, in a store with an alarm or a camera recorder.",
        "Look at your partner with L2 while they rob: they hurry, or slow down again.",
        "On the Crims page of your partner's menu, near a locked door of a store. They unlock the one you look at, and nothing else."};
    static const std::vector<int> RIVALS[ACTS] = {{EQUIP}, {PREFER}, {}, {}, {ROB, SECURE}, {SEAT, SECURE}, {SEAT, ROB}, {}, {SEAT, ROB, SECURE}};
    for (int i = 0; i < ACTS; i++) {
        page::Row row{BUTTON, BINDS[i].id, BINDS[i].name, std::string(WHAT[i]) + " Choose this row, then press the button, key or mouse button you want."};
        row.pad = S.pads[i], row.key = S.keys[i], row.normal_pad = BINDS[i].pad, row.normal_key = BINDS[i].key;
        if (BINDS[i].pads.size() < ALL_PADS.size())
            row.pads.assign(BINDS[i].pads.begin(), BINDS[i].pads.end());
        for (int other : RIVALS[i])
            row.rivals.push_back(BINDS[other].id);
        buttons.rows.push_back(row);
    }
    host::page_give({partner, camera, buttons, debug}, S.button == "y", S.button == "key");
}

// What was changed on that page while the game was paused.
static void sync_page()
{
    for (const page::Event& e : host::page_events()) {
        S.next_page = 0;
        if (e.kind == page::SLIDER) {
            menu_number_event(e.id, e.value);
        } else if (e.kind == page::SWITCH) {
            menu_event(e.id, e.value != 0);
            host::menu_show(e.id.c_str(), e.value != 0);
        } else if (e.kind == page::ACTION) {
            menu_event(e.id, true);
        } else if (e.kind == page::BUTTON) {
            for (int i = 0; i < ACTS; i++)
                if (e.id == BINDS[i].id) {
                    if (e.pad != S.pads[i])
                        save_bind(i, e.pad, false);
                    if (e.key != S.keys[i])
                        save_bind(i, e.key, true);
                }
            show_binds();
        }
    }
    if (S.clock < S.next_page)
        return;
    S.next_page = S.clock + 0.5;
    std::string now = S.button + (host::get("fov_alone") ? " alone " : " ") + std::to_string(own_fov()) + S.route_words + std::to_string(menu_part("menu_x", MENU_X)) + "/" + std::to_string(menu_part("menu_y", MENU_Y));
    for (const auto& [id, is] : S.on)
        now += is ? '1' : '0';
    for (int i = 0; i < ACTS; i++)
        now += " " + S.pads[i] + "/" + S.keys[i];
    if (now != S.page_told)
        S.page_told = now, give_page();
}

static void make_menu()
{
    host::menu_begin("better_crims", "Better Crims", "Your partner's guns and clothes follow yours.");
    host::menu_action("binds", "Buttons and keys...", "Choose the controller button and the key for everything this mod does. The prompts on the screen stay where they are.");
    host::menu_toggle("trunk", "Take long guns from the trunk", "They take out the gun you set for that slot: play as them and press Triangle (Y, F) in the trunk wheel. D-pad left takes out your own.", S.on["trunk"]);
    host::menu_toggle("clothes", "Change out of known clothes", "When you change at your vehicle into clothes the police don't recognise, and they know your partner's, your partner puts on a saved outfit they don't.", S.on["clothes"]);
    host::menu_toggle("always", "Always change with you", "Every time you change at your vehicle into clothes the police don't recognise, your partner puts on a saved outfit they don't, also when their own clothes are fine. Works with or without the switch above.", S.on["always"]);
    host::menu_action("dress", "Change partner's outfit now", "Your partner puts on their next saved outfit the police don't recognise. Stand next to them.");
    host::menu_toggle("masks", "Hat and glasses with a gaiter", "You put on a full mask, your partner a gaiter or bandana: they also put on the hat and glasses they wore last. You take your mask off: all of theirs comes off.", S.on["masks"]);
    host::menu_toggle("loot", "Hand over full bags", "The moment you fill your stash bag, you hand it to your partner. Not in missions.", S.on["loot"]);
    host::menu_action("bag", "Hand over your bag now", "Gives a stash bag, from your hand or your back, to your partner. Stand next to them.");
    host::menu_toggle("boot", "Partner stows bags too", "When you put a stash bag in the boot, your partner puts theirs in as well.", S.on["boot"]);
    host::menu_toggle("together", "Partner next to you after a load", "Remembers with every save if your partner was with you. Load it and they are next to you again. Works for saves you make from now on. Not in missions. By kunaiss.", S.on["together"]);
    host::menu_action("stowbag", "Partner stows their bags now", "Your partner puts their stash bags in the boot of the vehicle nearest to you.");
    host::menu_toggle("first", "First person with R3", "Click R3 to go to first person and back. While you aim it goes round: third person, down the sights or scope, first person. Hold R3 to look behind.", S.on["first"]);
    host::menu_number("fov", "First person FOV", "How wide you see in first person, in degrees across a 16:9 screen. 84 is the game's own. Zooming in while you aim stays as strong as it was.", own_fov(), 60, 120);
    host::menu_toggle("fov_launcher", "Same FOV as your launcher", "When you set a first person FOV in Larp-More-Better or VODKA, that one is used. Moving the slider above turns this off.", !host::get("fov_alone"));
    host::menu_toggle("seat", "Send partner to the passenger seat", "Hold D-pad right for your partner's menu, press R2 for Crims, then Cross: they get into the passenger seat of the car you stand next to, or else the last one you used, and wait for you. The same again: they get out. Not in missions.", S.on["seat"]);
    host::menu_toggle("rob", "Tell your partner to rob the place", "In a store, hold D-pad right for your partner's menu, press R2 for Crims, then Triangle: they empty the display cases and tills into their stash bag until nothing is left, and hand you the bag when it is full. The same again, or any other order: they stop. Not in missions.", S.on["rob"]);
    host::menu_toggle("own_tills", "Partner empties the tills", "With the order to rob the place: they send whoever stands at a till away and empty it, after the money on the counter and the display cases.", S.on["own_tills"]);
    host::menu_toggle("secure", "Tell your partner to disable the security", "In a store with an alarm or a camera recorder, hold D-pad right for your partner's menu, press R2 for Crims, then Circle: they open locked doors on the way with a snap gun, switch the alarm off and take the tape out of the recorder. No gun in their hands. A guard in the back gets a shot in the leg and lives. The same again, or any other order: they stop. Not in missions.", S.on["secure"]);
    host::menu_toggle("secure_page", "Choose what to disable", "With the order to disable the security: the row on the Crims page opens a page of its own, and you choose the alarm, the tape or the guards. Your partner does only that. With one thing in the store it stays one order.", S.on["secure_page"]);
    host::menu_toggle("locked_stops", "Stop at a locked door", "With the order to disable the security: is the alarm or the tape behind a locked door, your partner drops that order and you are told why. Have the door opened first, with its own order, and then order it again. Off: they open a lock on their way, with you.", S.on["locked_stops"]);
    host::menu_toggle("plant", "Sticky bomb on a door", "With the order to disable the security: at a door that only opens with explosives, the row on the Crims page is PLANT A STICKY BOMB. Your partner puts one of your sticky bombs on it, and you blow it with a short press of right on the D-pad (your detonate key on a keyboard) or with the same row (BLOW THE BOMB).", S.on["plant"]);
    host::menu_toggle("glow", "Glow on the guard they shoot", "The guards your partner takes out glow pink, until they are down.", S.on["glow"]);
    host::menu_toggle("glow_things", "Glow on what your partner goes for", "The car your partner would take the passenger seat of glows pink while their menu is open, and until they sit in it. So does the locked door they are to open, also one for a sticky bomb, until it is open. While they disable the security: the alarm or the camera recorder they are going for. While they rob a store: the till, the money or the display case they are going for, one at a time.", S.on["glow_things"]);
    host::menu_toggle("no_popups", "Hide text popups", "The short messages of this mod on the screen, like Alarm off or Unlock cancelled, are not shown. Prompts, the glow and the warning bar stay. You are still told when something broke or got lost.", S.on["no_popups"]);
    host::menu_number("menu_x", "Partner's menu in first person: from the left", "Where it floats in first person, in percent of the screen's width.", menu_part("menu_x", MENU_X), 5, 95);
    host::menu_number("menu_y", "Partner's menu in first person: from the top", "Where it floats in first person, in percent of the screen's height.", menu_part("menu_y", MENU_Y), 5, 95);
    host::menu_action("debug_page", "Debug...", "For testing: what your partner does in a store on the screen, and the ways to the security.");
    host::menu_page(1);
    host::menu_action("binds_back", "< Back", "To the rest of Better Crims.");
    for (int i = 0; i < ACTS; i++)
        host::menu_action((std::string("bind_") + BINDS[i].id).c_str(), bind_row(i).c_str(), i == CRIMS
            ? "Choose this row, then press the button, key or mouse button you want. On a controller: L2, R2, L3 or R3, the others give the game's own orders in that menu. Escape: leave it. Backspace: as it was at first."
            : i == SEAT || i == ROB || i == SECURE || i == UNLOCK ? "On the Crims page of your partner's menu. Choose this row, then press the button, key or mouse button you want. On a controller: Triangle, Circle, Cross or Square. Escape: leave it. Backspace: as it was at first."
            : i == VIEW ? "Choose this row, then press the button, key or mouse button you want. With R3 it also goes round the sights while you aim, any other only switches between third and first person. Escape: leave it. Backspace: as it was at first."
            : "Choose this row, then press the button, key or mouse button you want. Escape: leave it. Backspace: as it was at first.");
    host::menu_action("binds_reset", "Back to the normal buttons", "All buttons and keys as they were when you installed the mod.");
    host::menu_page(2);
    host::menu_action("debug_back", "< Back", "To the rest of Better Crims.");
    host::menu_action("version_info", (std::string("Version: ") + VERSION).c_str(), "Currently loaded Better Crims build.");
    host::menu_toggle("debugging", "Debugging", "For testing, off for normal play. Writes everything the mod does to crims.log and lets the rest of this page work. Off: only the version and what stopped working is written. For a report: turn it on, do it again, send crims.log.", S.on["debugging"]);
    host::menu_toggle("debug", "Show what your partner is doing in a store", "For testing: the order, the case they are at, their way there, their tasks and their bag, on the screen. The End key does the same. Off again after a restart.", S.on["debug"]);
    host::menu_toggle("map", "Live map", "Writes down where you, your partner, the guards and the people near you are, and the walls around you, for the Live page on this computer. It only looks, nothing in the game changes. Not in missions and cutscenes.", S.on["map"]);
    host::menu_toggle("layouts", "Save store layouts", "For testing: when you are in a store on foot, its floor, walls, doors, alarm, recorder and tills are written to a file next to the settings, once for each store, and where everyone stands at an order for the security goes into crims.log. It only looks, nothing in the game changes.", S.on["layouts"]);
    host::menu_action("route_info", "Route: no store near", "The store you are at, and its way in to the alarm.");
    host::menu_action("route_clear", "Clear the routes and look again", "Forgets the ways in that were found at the store you are at, and looks for them again from where your partner is.");
    host::menu_action("warp_bank", "Go to the nearest bank", "For testing: puts you and your partner inside the nearest one you aren't at yet. On foot, and not in a mission.");
    host::menu_action("warp_payday", "Go to the nearest payday loan store", "For testing: puts you and your partner inside the nearest one you aren't at yet. On foot, and not in a mission.");
    host::menu_action("warp_pawn", "Go to the nearest pawn shop", "For testing: puts you and your partner inside the nearest one you aren't at yet. On foot, and not in a mission.");
    host::menu_action("warp_jewelry", "Go to the nearest jewelry store", "For testing: puts you and your partner inside the nearest one you aren't at yet. On foot, and not in a mission.");
    host::menu_action("blow_test", "Blow the bomb door near you", "For testing: at a door that only opens with explosives. Get 10 metres back and an explosion goes off at the door, to see if that opens it. A real one, and it counts as yours: save first. With a sticky bomb in your hand it also writes down how you hold it.");
    host::menu_action("bomb_test", "Put two sticky bombs on the wall", "For testing: makes a bomb in two ways on the wall in front of you, and writes down where each one goes. Hold a sticky bomb in your hand and stand 1 to 3 metres from a wall. Real bombs: get back before you blow them.");
    host::menu_action("survey_guards", "Survey the security", "Takes you past the banks, cash places, jewellers, pawn and gun shops, and every other store where a guard was seen, and waits at each until its people are there. About half a minute each. On foot, and save your game first. Choose it again to stop.");
    host::menu_action("survey", "Survey every store", "Takes you past every store that can be robbed, a few seconds each, and writes down what is in them and what guards them (better_crims_stores.json, next to the settings). On foot. Save your game first. Choose it again to stop: you are put back where you were, and the next time it goes on with the rest.");
    host::menu_page(0);
    host::menu_end();
}

// first person ----------------------------------------------------------------------------------

// Every optic of the game, from red dots to 4-12x scopes (from Kerosene's catalog, MIT). Looking through one, the game goes to
// first person by itself.
static const u32 OPTICS[] = {
    0x00078A6C, 0x00F483A4, 0x01E09218, 0x022E369B, 0x0305A9C6, 0x03D56A68, 0x04280A02, 0x04FB457E, 0x055ADE9A, 0x05FBDEFF, 0x061F75EC, 0x06518B3D, 0x067CCCDF, 0x06C83100,
    0x06F68DE5, 0x08C0F9C8, 0x08EDAA1F, 0x096A15BF, 0x0A128596, 0x0A4C99C9, 0x0B99700F, 0x0C13DBD0, 0x0D580EB6, 0x0D7B4FFD, 0x0E64BAEC, 0x0F8913C2, 0x0FACEDD0, 0x0FC70E3E,
    0x1129278F, 0x1164DE7A, 0x11C09FFE, 0x129787EC, 0x12D2EDE0, 0x1333EDDF, 0x14838762, 0x15CE76F0, 0x162DBE45, 0x1686AEBF, 0x1763698F, 0x18ACBE3F, 0x18C1B17B, 0x192405A9,
    0x1B24BF48, 0x1BFCC6A7, 0x1C0B3D46, 0x1C325BD4, 0x1D83B41C, 0x1F2C7A09, 0x203FD78F, 0x20432343, 0x205952A4, 0x2086F623, 0x20905EE8, 0x221ECE68, 0x234495A2, 0x23691E27,
    0x23E84644, 0x2744AC1C, 0x27BFC105, 0x2A496CE7, 0x2A89861A, 0x2A8D63C8, 0x2ACCDB99, 0x2AF45265, 0x2AF93232, 0x2C0F0689, 0x2D6BFE47, 0x2EE4D6DE, 0x2EFD6825, 0x2FC5EE7B,
    0x30ACCF80, 0x32A6C9BA, 0x33780F52, 0x33ABBB3F, 0x3479CD71, 0x34961F54, 0x36C5F7E8, 0x37290385, 0x37F7F2DA, 0x3899B971, 0x3B05EA11, 0x3B8CDCF6, 0x3C38CDFC, 0x3E8E8C0C,
    0x3EAC6B7F, 0x3FB2591A, 0x40119E5E, 0x41671A99, 0x41B67FE9, 0x42B7BB97, 0x42BC3946, 0x42D80DBA, 0x43ADD3E3, 0x43FA6974, 0x456E08DB, 0x45E3C0DC, 0x45F9B013, 0x46525146,
    0x4660E404, 0x4802A538, 0x48C419AE, 0x495A2906, 0x499F8C76, 0x4A4B65AE, 0x4A914336, 0x4B37022E, 0x4C44117A, 0x4D521C5E, 0x4E333AA1, 0x4F279F29, 0x509A7F05, 0x517353FC,
    0x5190D457, 0x51E8FD87, 0x520B7BAF, 0x532474F4, 0x53345927, 0x533BBE42, 0x538C9039, 0x54A56563, 0x54E99652, 0x55E28199, 0x568DE695, 0x56B95BDD, 0x5723461F, 0x575FFEE9,
    0x5AD9592B, 0x5B2282C2, 0x5C5400FD, 0x5D09423C, 0x5D6D3BB4, 0x5ED6296C, 0x608F5DE7, 0x61141D6E, 0x61D60133, 0x626E17A2, 0x6284A2E1, 0x63052D27, 0x630FD4CC, 0x633032DF,
    0x6372841F, 0x63CFF8D5, 0x663CE452, 0x66535FDD, 0x669A40E5, 0x66D92116, 0x67479599, 0x68023A01, 0x68159061, 0x68959A87, 0x68DDAE1F, 0x68EF94E5, 0x691A225D, 0x69EB4CC8,
    0x6C4A7835, 0x6C65FC44, 0x6CBA5EA3, 0x6D9B07DD, 0x6EBDC7CA, 0x6FAE7D22, 0x6FB2A4F7, 0x7168AF4E, 0x7245024F, 0x725DF018, 0x73C8C3F9, 0x74EE30E6, 0x7579A82D, 0x76863305,
    0x76ED57D7, 0x77B7FB86, 0x7859EF69, 0x789A02A1, 0x78DCC30C, 0x78E74079, 0x799A1CB0, 0x79AB338C, 0x79C256CF, 0x7A9C3FAE, 0x7AF81535, 0x7B3D4A9F, 0x7BD36CBA, 0x7CA879D1,
    0x7D4DEF8C, 0x7DC805E8, 0x7DCDE75B, 0x7E669066, 0x7E74BEAD, 0x7F6386D3, 0x7F74BF3B, 0x801F8162, 0x8058C98C, 0x84482E1A, 0x84F820C8, 0x85E75ED4, 0x866B8B8C, 0x8774A21B,
    0x87BF6552, 0x87D64DEB, 0x88D2D81B, 0x895DF602, 0x896121C8, 0x8A46FDAD, 0x8A5871F3, 0x8C335A2A, 0x8CDDEDE0, 0x8D365ABE, 0x8D379DBB, 0x8D5EAA54, 0x8DB9ECC6, 0x8EFA1EB4,
    0x8F2F8FAE, 0x8FDC54D3, 0x9020F307, 0x910AC650, 0x914C31DC, 0x916FAD3A, 0x926A6E30, 0x92DBC9D2, 0x93DB0BEE, 0x9638EAB0, 0x977DDC41, 0x97B06D17, 0x98442E86, 0x98991C9E,
    0x9B60E368, 0x9C7FC896, 0x9CFB47DA, 0x9D4BE927, 0x9DD88DB8, 0x9E225910, 0x9E3C13CF, 0xA2BEB528, 0xA2F43154, 0xA31BD57B, 0xA4226C5F, 0xA481E6C8, 0xA482D10E, 0xA5AFD0E1,
    0xA774730F, 0xA7AC5E5E, 0xA812A3D3, 0xA822D0DB, 0xA8DFD5A5, 0xA9DACC64, 0xAA4904FD, 0xAB0593C1, 0xAB1EBC39, 0xAB5569DC, 0xAB71A591, 0xAC021A7D, 0xAC971C8D, 0xAD71875D,
    0xB0AC5103, 0xB0AC74F1, 0xB1AB7329, 0xB279B411, 0xB3024837, 0xB3B79AE6, 0xB3D80CAA, 0xB41CE0E8, 0xB45A5EA5, 0xB652EDC8, 0xB71337D8, 0xB7DDE8F1, 0xB87F4E0D, 0xB88E0972,
    0xB932301A, 0xBA4AF87B, 0xBAB3BC99, 0xBAC978DE, 0xBB041073, 0xBB392B7A, 0xBBAD85B3, 0xBBBB1C1F, 0xBD02787A, 0xBE44E285, 0xBE509DBD, 0xBEF9001E, 0xC0C350A4, 0xC18F7831,
    0xC1C930D7, 0xC231D23C, 0xC2518A2A, 0xC392CCED, 0xC46E2FAE, 0xC4945EFB, 0xC5170D1E, 0xC5EDD58D, 0xC64FF80B, 0xC68531B3, 0xC703F56B, 0xC7489E2B, 0xC7D07A01, 0xC7EBD7F7,
    0xC876581E, 0xC883EE49, 0xC90B8B1F, 0xC94CF542, 0xC9A22553, 0xCB378A7C, 0xCB806816, 0xCCAA0C52, 0xCD89636A, 0xCEE0EA19, 0xCEFBB8B9, 0xCF6DACBE, 0xD05623F7, 0xD0653D95,
    0xD08776A7, 0xD109EFEC, 0xD143E0A1, 0xD23D2DBB, 0xD27763CA, 0xD2CEE423, 0xD3F32681, 0xD415C88B, 0xD4BD8258, 0xD4CFC164, 0xD51E03B0, 0xD615744A, 0xD63294AC, 0xD666D93D,
    0xD7287582, 0xD793DBA1, 0xD915F0C2, 0xD91FD546, 0xD9BAC15C, 0xDA252D52, 0xDA9C96B2, 0xDC1E3E4B, 0xDD622ED1, 0xDD660723, 0xDDDB7786, 0xDFB3D1E8, 0xE02B8400, 0xE122606C,
    0xE234CFBD, 0xE29493A0, 0xE2FF7975, 0xE39A82FC, 0xE3D4F124, 0xE3E8D941, 0xE421A649, 0xE4A12839, 0xE50A1916, 0xE5B92291, 0xE67F1983, 0xE6CC2AA6, 0xE749A62D, 0xE7574F43,
    0xE76971D9, 0xE7ADD0FE, 0xE821DA9A, 0xE8C76D3B, 0xE90AA12F, 0xE9D40D23, 0xEA02B564, 0xEA4D9BEE, 0xEA5FE62F, 0xEAADC212, 0xEAF1F643, 0xEB51E1F7, 0xEB644A7B, 0xEBB3A3BE,
    0xEE582BCD, 0xEE8220AD, 0xEE83328A, 0xEEE71C64, 0xEF669AE7, 0xF019B910, 0xF0C0E3AD, 0xF1567D17, 0xF2E36939, 0xF3024398, 0xF37E5781, 0xF3F1E073, 0xF414BF6D, 0xF434376A,
    0xF4CB297C, 0xF53E201B, 0xF542FFDD, 0xF63E76D3, 0xF65CA880, 0xF6D43B1A, 0xF6E2CCBC, 0xF7843C7A, 0xF84AAC64, 0xFA933EE2, 0xFAB85DB7, 0xFB226B37, 0xFB3E73F1, 0xFBAD0F34,
    0xFBC0BC24, 0xFBDA80B4, 0xFC6C07BD, 0xFDFF618B, 0xFE6AD419,
};

static bool has_optic(Handle ped)
{
    const int inventory = call("INVENTORY::_INVENTORY_GET_INVENTORY_ID_FROM_PED", "h->i32", {ped}).i();
    Guid guid;
    Record gun;
    if (!call("WEAPON::_GET_CURRENT_PED_WEAPON_GUID", "h,buf->b", {ped, guid}).yes() || !call("INVENTORY::INVENTORY_GET_INVENTORY_ITEM", "i32,buf,buf,b->b", {inventory, guid, gun, false}).yes())
        return false;
    std::vector<Record> level{gun};
    for (int depth = 0; depth < 3; depth++) { // parts can hold parts
        std::vector<Record> next;
        for (const Record& holder : level) {
            for (const Record& part : children(inventory, holder)) {
                if (part.d[0x28] == 0)
                    continue; // owned, not fitted
                if (std::binary_search(std::begin(OPTICS), std::end(OPTICS), item_of(part)))
                    return true;
                if (part.u(0x38) > 0)
                    next.push_back(part);
            }
        }
        level = std::move(next);
    }
    return false;
}

static bool in_first() { return call("CAMERA::_IS_IN_FULL_FIRST_PERSON_MODE", "->b").yes(); }
static void show_first(bool on)
{
    call("CAMERA::_SET_VIEW_MODE_FIRST_PERSON", "b->", {on});
    if (!on) {
        // Snap third-person camera forward so an R3 tap's Look Behind or stale yaw doesn't start it facing backward.
        call("CAMERA::_RESET_GAMEPLAY_CAM_HEADING_AND_PITCH", "->");
        S.reset_cam = true;
    } else {
        S.reset_cam = false;
    }
}

static void go_to(int view, const char* why)
{
    static const char* const NAMES[] = {"third person", "down the sights", "first person"};
    S.look = view;
    S.third_by = view == THIRD ? S.clock + 1 : NEVER;
    say(std::string("first: ") + NAMES[view] + why);
}

// R3 while you aim goes round: third person, down the sights, first person with the gun lower, third person.
// The game does part of it: each click it sees raises or lowers the sights, of every gun. Raised sights of an optic also bring
// first person, iron sights don't. So the first click is the game's (with iron sights, first person is asked for too), the
// second also (it lowers the sights) while first person is kept, and the third is kept from the game: it only ends first person.
// The first two count when the game saw them, not when the stick went down, or the two get out of step.
// Not aiming, a short click goes from third to first person and back. Held, it stays the game's look behind.
static void sync_first()
{
    S.part = "first";
    const bool own = own_key(VIEW) || S.pads[VIEW] != "R3"; // a button of yours: R3 stays all the game's
    const bool down = own ? is_down(VIEW) : host::pad_down("R3"), pressed = down && !S.r3_down;
    S.r3_down = down;
    if (down)
        S.r3_at = S.clock;
    if (host::pad_down("L3"))
        S.l3_at = S.clock;
    const bool left = S.clock - S.l3_at < 0.2;
    if (S.broken["first"])
        return;
    if (S.menu_open) { // your partner's menu has the buttons now
        S.tap_from = S.click_at = S.ask_at = NEVER;
        return;
    }
    if (S.third_by != NEVER && S.clock >= S.third_by) { // back in it all the same: that is not this plugin
        S.third_by = NEVER;
        const Handle ped = player_ped();
        if (S.look == THIRD && exists(ped) && !in_vehicle(ped) && !in_cutscene() && in_first()) {
            say("first: something else holds it in first person");
            show("Your launcher's own first person is on. In VODKA, F7 turns it off");
        }
    }
    if (!S.on["first"]) {
        if (S.look != THIRD) {
            S.look = THIRD;
            show_first(false);
        }
        return;
    }
    if (S.reset_cam && !in_first()) {
        call("CAMERA::_RESET_GAMEPLAY_CAM_HEADING_AND_PITCH", "->");
        S.reset_cam = false;
    }
    if (own) { // third person and first person, also while you aim
        S.tap_from = S.click_at = NEVER;
        if (S.look == SIGHTS)
            S.look = THIRD;
        if (pressed && !in_cutscene() && !swapping() && !any_wheel()) {
            const Handle ped = player_ped();
            const bool drives = exists(ped) && in_vehicle(ped);
            go_to((drives ? in_first() : S.look == FIRST) ? THIRD : FIRST, ", your own button");
            S.leave_first = S.look == THIRD ? S.clock + 0.4 : NEVER;
        }
        if (S.look == FIRST && !in_first())
            show_first(true);
        else if (S.look == THIRD && S.leave_first != NEVER && S.clock < S.leave_first && in_first())
            show_first(false);
        return;
    }
    if (pressed)
        S.tap_from = S.clock;
    if (left)
        S.tap_from = NEVER; // Focus
    if (S.look == THIRD && S.clock - S.r3_at > 0.25 && S.clock >= S.leave_first)
        return;
    const Handle ped = player_ped();
    if (!exists(ped))
        return;
    if (call("PLAYER::IS_PLAYER_FREE_AIMING", "i32->b", {0}).yes())
        S.aimed = S.clock;
    // It flickers while you reload, and after a change of view the game says no for up to a second or so, with the button still held.
    // A click then is one for the view you aim in, not the other round (seen in Darner: the views came in any order).
    const bool holds = S.clock - S.aimed < 2 && (host::pad_down("LT") || host::key_down("MOUSE2")) && !in_vehicle(ped) && call("WEAPON::IS_PED_ARMED", "h,i32->b", {ped, 7}).yes();
    const bool free_aim = S.clock == S.aimed, aiming = S.clock - S.aimed < 0.35 || holds;
    static const u32 RAISE = host::joaat("INPUT_ACCURATE_AIM");
    const bool game = aiming && call("PAD::IS_CONTROL_PRESSED", "i32,u32->b", {0, RAISE}).yes(), seen = game && !S.game_down;
    S.game_down = game;
    // Your click has to reach the game too: it goes down the sights by itself. What it misses while it changes the view, it gets again.
    if (pressed && aiming && S.look != FIRST && !left && !in_vehicle(ped) && !in_cutscene() && !swapping() && !any_wheel())
        S.ask_at = S.clock;
    if (S.ask_at != NEVER && (game || left || !aiming || S.look == FIRST || S.clock - S.ask_at > 1))
        S.ask_at = NEVER;
    if (S.ask_at != NEVER && S.clock - S.ask_at > 0.12 && free_aim)
        call("PAD::SET_CONTROL_VALUE_NEXT_FRAME", "i32,u32,f32->b", {0, RAISE, 1.0});

    if (aiming) {
        S.tap_from = NEVER;
    } else if (S.tap_from != NEVER) {
        const bool free = !in_cutscene() && !swapping() && !any_wheel();
        if (!free || S.clock - S.tap_from > 0.3) {
            S.tap_from = NEVER; // held: look behind
            say(free ? "first: R3 held, that is look behind" : "first: R3 not used here");
        } else if (!down) { // never block INPUT_LOOK_BEHIND meanwhile: the game only starts it on a fresh press
            S.tap_from = NEVER;
            const bool drives = in_vehicle(ped); // there the game can have changed the view by itself
            go_to((drives ? in_first() : S.look == FIRST) ? THIRD : FIRST, drives ? ", in a vehicle" : ", not aiming");
            S.leave_first = S.look == THIRD ? S.clock + 0.4 : NEVER;
            S.click_till = S.click_at = NEVER;
        }
    }

    if (S.look == SIGHTS && !aiming) {
        go_to(THIRD, ", you stopped aiming");
        S.leave_first = S.clock + 0.4;
    } else if (S.look == FIRST) {
        if (pressed && aiming && !left && !in_vehicle(ped) && !in_cutscene() && !swapping() && !any_wheel()) {
            S.click_at = S.clock + 0.25; // it counts when you let go, or after this long: both sticks never go down at once
            S.click_till = NEVER;
        } else if (S.click_at != NEVER && left) {
            S.click_at = NEVER; // Focus
        } else if (S.click_at != NEVER && (!down || S.clock >= S.click_at)) {
            S.click_at = NEVER;
            go_to(THIRD, S.optic ? ", with an optic" : "");
            S.leave_first = S.clock + 0.4;
            S.blocking = true;
        }
    } else if (seen && !in_vehicle(ped) && !in_cutscene() && !swapping() && !any_wheel()) {
        if (S.look == THIRD)
            S.optic = has_optic(ped);
        go_to(S.look == THIRD ? SIGHTS : FIRST, S.optic ? ", with an optic" : "");
        S.leave_first = S.click_at = NEVER;
        S.click_till = S.clock + 0.4;
    }

    if (S.look == FIRST) {
        // The click that got here has to be over for the game before the next ones are kept from it.
        if (S.clock < S.click_till && !game && !down)
            S.click_till = NEVER;
        if (aiming && S.clock >= S.click_till)
            call("PAD::DISABLE_CONTROL_ACTION", "i32,u32,b->", {0, RAISE, true});
    } else if (S.blocking) { // the rest of the click that ended it, which the game sees a little later
        S.blocking = S.look == THIRD && S.clock - S.r3_at < 0.08;
        if (S.blocking && aiming)
            call("PAD::DISABLE_CONTROL_ACTION", "i32,u32,b->", {0, RAISE, true});
    }
    if (S.look == FIRST || (S.look == SIGHTS && !S.optic)) {
        if (!in_first())
            show_first(true);
    } else if (S.look == THIRD && S.clock < S.leave_first && in_first()) {
        show_first(false);
    }
}

// Is a wall, a door or something else solid right in front of your gun? One line through the world, from you to just past
// where the muzzle is. People and vehicles don't count: you must be able to shoot those from up close.
static bool wall_ahead(Handle ped, double reach)
{
    const Ret eye = call("CAMERA::GET_FINAL_RENDERED_CAM_COORD", "->v3"), turn = call("CAMERA::GET_FINAL_RENDERED_CAM_ROT", "i32->v3", {2}), body = call("ENTITY::GET_ENTITY_COORDS", "h,b->v3", {ped, true});
    if (!eye.ok || !turn.ok || !body.ok)
        return false;
    float at[4], angle[4], from[4], to[4]{};
    std::memcpy(at, eye.r, 16), std::memcpy(angle, turn.r, 16), std::memcpy(from, body.r, 16);
    const double pitch = angle[0] * 0.017453292519943295, yaw = angle[2] * 0.017453292519943295;
    // From your middle, not your eyes: they move when the gun goes up or down, and then the answer would change by itself. They
    // can also be inside a thin wall. Only leaning out past a corner, with the wall beside you, it is the eyes.
    const double beside = (at[0] - from[0]) * std::cos(yaw) + (at[1] - from[1]) * std::sin(yaw);
    if (std::abs(beside) > 0.45)
        from[0] = at[0], from[1] = at[1];
    else
        reach += EYES;
    from[2] = at[2], from[3] = 0;
    to[0] = static_cast<float>(from[0] - std::sin(yaw) * std::cos(pitch) * reach);
    to[1] = static_cast<float>(from[1] + std::cos(yaw) * std::cos(pitch) * reach);
    to[2] = static_cast<float>(at[2] + std::sin(pitch) * reach);
    Handle a, b;
    std::memcpy(&a, from, 16), std::memcpy(&b, to, 16);
    const int probe = call("SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE", "v3,v3,i32,h,i32->i32", {a, b, -1, ped, 7}).i();
    if (probe <= 0)
        return false;
    Buf<16> hit, end, side, what;
    if (call("SHAPETEST::GET_SHAPE_TEST_RESULT", "i32,buf,buf,buf,buf,b->i32", {probe, hit, end, side, what, false}).i() != 2 || hit.d[0] == 0)
        return false;
    const Handle thing{what.q(0), what.q(8)};
    return !exists(thing) || (!call("ENTITY::IS_ENTITY_A_PED", "h->b", {thing}).yes() && !call("ENTITY::IS_ENTITY_A_VEHICLE", "h->b", {thing}).yes()
        && !call("ENTITY::IS_ENTITY_ATTACHED", "h->b", {thing}).yes()); // attached: carried by someone, like your own gun
}

// In first person the gun can reach through a wall you stand at, so there it doesn't fire.
static void sync_wall()
{
    S.part = "first";
    const bool was = S.wall;
    if (!S.on["first"] || S.broken["first"] || S.look == THIRD || S.clock - S.aimed >= 0.35) {
        S.wall = false, S.next_wall = 0;
    } else if (S.clock >= S.next_wall) { // ten times a second, and only while you aim in first person
        S.next_wall = S.clock + 0.1;
        const Handle ped = player_ped();
        // A little further to let go, and only the second time there is nothing, so it doesn't flicker.
        const bool wall = exists(ped) && !in_vehicle(ped) && wall_ahead(ped, S.wall ? WALL_GONE : WALL_NEAR);
        S.no_wall = wall ? 0 : S.no_wall + 1;
        S.wall = wall || (S.wall && S.no_wall < 2);
    }
    if (S.wall != was)
        say(S.wall ? "first: a wall in front of you, no shots" : "first: no wall any more");
    static const u32 ATTACK = host::joaat("INPUT_ATTACK");
    if (S.wall)
        call("PAD::DISABLE_CONTROL_ACTION", "i32,u32,b->", {0, ATTACK, true});
}

// passenger seat --------------------------------------------------------------------------------

// Your partner's menu (hold D-pad right) is a row of prompts, each on a button of its own (story f_8eb15). L2, R2, L3 and R3 are free
// there. Ours are on a page of their own, as "Hand over..." has one (crims_menu.hpp).
//
// The order is the game's own for "get in as a passenger" (story f_2bc098, f_2bc15a), but for the front seat instead of any: the
// same time, speeds and flags, asked again when it got lost. Someone who follows you gets out again when you are not in a vehicle
// yourself. So, as "You Drive" does (story f_1e093f, f_162181, f_1e07f1), your partner is taken out of your group, sits still,
// and is put back into it when you get in or want something else.
constexpr u32 R2_ROW = 0x0649069F; // the game has it for R2, and doesn't use it in this menu
constexpr u32 R2_NAMES[] = {0x9F545861, 0x07B8BEAF}; // INPUT_CONTEXT_RT; the row's own is switched off there (seen in game)
constexpr u32 MENU_ROWS[] = {0xC11A5A52, 0x8EF9F631, 0x0E235304, 0x2FE1502C, 0x4556828D, 0x98E6E599}; // the prompts it can have
constexpr u32 CROSS_PROMPT = 0x0E235304; // the row "You drive" is on
constexpr u64 PROMPTS = 0x98F84A0; // the game's table of prompts, by handle (0x8BC570)
constexpr u64 PLACES = 0xA9B3E18; // where scripts want a prompt to be, by its definition (0x36D7700)
constexpr u64 LOCK = 0xAAD44E0; // what every function for scripts holds while it works
constexpr u64 GET_CONTROLS = 0xA335F0, SET_BUTTON = 0x570FFE0, ENTER_LOCK = 0x4B40, LEAVE_LOCK = 0x4D9DAB0;
constexpr struct { u64 at; const char* bytes; } GAME_CODE[] = {
    {GET_CONTROLS, "4883ec2889ca488b0d"}, {SET_BUTTON, "56574883ec284889d74889ce0fb702663b81e8020000"},
    // not the lock's: the loader changes code there, and with these two in place it is the same game
};
constexpr u32 CONTROL_SIZE = 0x160, CONTROL_NAME = 0x128, MOST_CONTROLS = 2000;
constexpr u32 PROMPT_KIND = 0x24, PROMPT_BUTTON = 0x2E8; // in a prompt
constexpr int ANY_LABEL = 1252969507; // a prompt starts with a text of the game, ours takes its place
constexpr u32 MENU_OPEN[] = {0x9BF22E99, 0x7C3F462F}; // the screen effects the menu plays while it is open
constexpr u32 IN_MENU[] = {0x64BC5360, 0x604C441D}; // flags the menu's own prompts get
constexpr u32 LUCIA_PROMPTS = 0x06663381, JASON_PROMPTS = 0x1EF4649D; // under whose name a prompt goes
constexpr u32 MOODS[] = {0x792C2F10, 0xCE7B653E}, FOLLOWER = 0x8B214D16; // of someone who follows you: moods, decision maker
constexpr int WHEEL = -1, FRONT = 0;
constexpr int GET_IN_TIME = 20000, GET_IN_FLAGS = 65;
constexpr double ASK_AGAIN = 2, FAR_OFF = 15; // seconds; metres from which the game has other plans with a partner who waits

static bool sits_in(Handle ped, Handle vehicle) { return call("PED::IS_PED_IN_VEHICLE", "h,h,b,b,b->b", {ped, vehicle, false, false, true}).yes(); }
static int seat_of(Handle ped) { return call("PED::GET_SEAT_PED_IS_USING", "h->i32", {ped}).i(-3); }
static bool alive(Handle ped) { return exists(ped) && !call("ENTITY::IS_ENTITY_DEAD", "h->b", {ped}).yes(); }
static Handle partner_now() { return call("PLAYER::_GET_PARTNER_PED", "->h").h(); }

// your group

static bool follows(Handle my_ped, Handle partner)
{
    return call("PED::_ARE_BOTH_PEDS_IN_SAME_BUDDY_GROUP", "h,h->b", {my_ped, partner}).yes() && call("PED::_GET_PED_IS_FOLLOWING_PED", "h->h", {partner}).h() == my_ped;
}

static void leave_group(Handle my_ped, Handle partner)
{
    host::set("seat_apart", true); // so it is mended the next time, whatever happens to the mod or the game
    call("PED::_REMOVE_FOLLOWER_FROM_PED", "h,h,b,b->", {my_ped, partner, true, true});
    call("PED::REMOVE_PED_FROM_GROUP", "h->", {partner});
    for (u32 mood : MOODS)
        call("PED::_REMOVE_MOOD_FROM_PED", "h,u32->", {partner, mood});
    call("EVENT::SET_DECISION_MAKER_TO_DEFAULT", "h->", {partner});
}

static void join_group(Handle my_ped, Handle partner)
{
    if (!follows(my_ped, partner)) {
        call("PED::SET_PED_AS_GROUP_MEMBER", "h,h->", {partner, call("PED::GET_PED_GROUP_INDEX", "h->h", {my_ped}).h()});
        call("PED::_SET_BLOCK_EVENTS_FOR_BUDDY_PEDS", "h,h,b,b->", {my_ped, partner, true, false});
    }
    for (u32 mood : MOODS)
        call("PED::_PUSH_MOOD_ON_PED", "h,u32->", {partner, mood});
    call("EVENT::SET_DECISION_MAKER", "h,u32->", {partner, FOLLOWER});
}

// The end of an order: your partner follows you again, unless the game has already seen to that or has other plans with them.
static void mend()
{
    if (S.mend_at == NEVER || S.clock < S.mend_at || in_cutscene() || swapping())
        return;
    const Handle my_ped = player_ped(), partner = partner_now();
    const char* what = nullptr;
    if (host::mission())
        what = "a mission decides";
    else if (!call("PLAYER::_IS_SWITCH_PARTNER_ACTIVE", "->b").yes() || !alive(my_ped) || !alive(partner) || my_ped == partner)
        what = "your partner is not with you";
    else if (in_vehicle(partner) && seat_of(partner) == WHEEL)
        what = "your partner drives";
    if (what == nullptr && call("PED::GET_VEHICLE_PED_IS_ENTERING", "h,b->h", {partner, false}).h().valid()) {
        S.mend_at = S.clock + 1; // on their way to a seat the game sent them to
        return;
    }
    if (what == nullptr) {
        // The game may still count them as someone who follows you. Sitting still has to end all the same: it is an order without
        // an end, and as long as they have it they do nothing else (1.8.1).
        const bool followed = follows(my_ped, partner);
        call("TASK::CLEAR_PED_TASKS", "h,b,b->", {partner, true, false});
        if (S.mend_group)
            join_group(my_ped, partner);
        if (S.call_out && in_vehicle(partner) && !in_vehicle(my_ped))
            call("TASK::TASK_LEAVE_ANY_VEHICLE", "h,i32,i32->", {partner, 0, 0});
        what = !S.mend_group ? "didn't follow you before either" : followed ? "sits still no longer, followed you all along" : "follows you again";
    }
    S.mend_at = NEVER, S.call_out = false;
    host::set("seat_apart", false);
    say(std::string("seat: ") + what);
}

static void drop_car_unlock(u32& handle, Handle my_ped);
static void stop_car_work(Handle partner, Seating& s);

static void end_seating(const std::string& why, double wait = 0)
{
    say("seat: over, " + why);
    drop_car_unlock(S.seating->car_action, player_ped());
    stop_car_work(partner_now(), *S.seating);
    if (S.seating->apart || S.seating->sat != NEVER)
        S.mend_at = S.clock + wait, S.mend_group = S.seating->apart;
    S.seating.reset();
}

// the vehicle

// Can your partner sit next to the wheel of this one?
static const char* const DRIVEN = "a stranger drives";
static const char* no_place(Handle vehicle, Handle partner) // why not, or nullptr
{
    if (!exists(vehicle) || !call("VEHICLE::IS_VEHICLE_DRIVEABLE", "h,b,b->b", {vehicle, false, false}).yes())
        return "doesn't drive";
    if (call("VEHICLE::GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS", "h->i32", {vehicle}).i() < 1)
        return "one seat";
    if (!call("VEHICLE::IS_VEHICLE_SEAT_FREE", "h,i32->b", {vehicle, FRONT}).yes())
        return "someone in the seat";
    const Handle driver = call("VEHICLE::GET_DRIVER_OF_VEHICLE", "h->h", {vehicle}).h();
    return !driver.valid() || driver == partner ? nullptr : DRIVEN; // only when you stand right at it, see can_order
}
static bool has_place(Handle vehicle, Handle partner) { return no_place(vehicle, partner) == nullptr; }

constexpr u32 OWN_CAR = 0x1857A152; // the mark the game puts on your own vehicles
static bool own_car(Handle vehicle) { return call("MAP::GET_BLIP_FROM_ENTITY", "h,u32->i32", {vehicle, OWN_CAR}).i() != 0; }
// From you to the outside of a vehicle, in metres, below 0 when it can't be told. Its middle says little: a long one you touch can have
// it further away than a small one a few steps off.
static double to_body(Handle my_ped, Handle vehicle)
{
    Buf<16> low, high;
    const Ret model = call("ENTITY::GET_ENTITY_MODEL", "h->u64", {vehicle});
    const Ret size = call("MISC::GET_MODEL_DIMENSIONS", "u64,buf,buf->", {model.q(), low, high});
    const Ret here = call("ENTITY::GET_ENTITY_COORDS", "h,b->v3", {my_ped, true});
    const Ret from = call("ENTITY::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS", "h,v3->v3", {vehicle, here.h()}); // you, seen from its middle
    if (!model.ok || !size.ok || !here.ok || !from.ok)
        return -1;
    float at[3], a[3], b[3];
    std::memcpy(at, from.r, 12), std::memcpy(a, low.d, 12), std::memcpy(b, high.d, 12);
    double sum = 0;
    for (int i = 0; i < 3; i++)
        sum += std::pow(std::max({0.0, double(a[i]) - at[i], double(at[i]) - b[i]}), 2);
    return std::sqrt(sum);
}
// The one you stand right at, whoever sits in it. Not one that drives past, a wreck or one without a second seat.
static Handle right_at(Handle my_ped)
{
    constexpr double RIGHT_AT = 2, DRIVES = 2; // metres, metres a second
    Handle best{};
    double nearest = RIGHT_AT;
    for (const Handle& vehicle : vehicles_near(my_ped, 12))
        if (const double way = to_body(my_ped, vehicle); way >= 0 && way < nearest && call("VEHICLE::IS_VEHICLE_DRIVEABLE", "h,b,b->b", {vehicle, false, false}).yes() &&
            call("VEHICLE::GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS", "h->i32", {vehicle}).i() >= 1 && call("ENTITY::GET_ENTITY_SPEED", "h->f32", {vehicle}).f() < DRIVES)
            best = vehicle, nearest = way;
    return best;
}
// Would the order send them there? Next to a stranger only when you stand right at that car.
static bool can_order(Handle my_ped, Handle partner, Handle vehicle)
{
    const char* const why = no_place(vehicle, partner);
    return !why || (why == DRIVEN && vehicle == right_at(my_ped));
}
// Which vehicle L2 is about: the one your partner drives, else the one you stand right at, whoever sits in it: he stood at a car with a
// driver and the one behind it was taken (seen in game, 1.12.100). Else the one next to you, also when you never sat in it, else the
// one you used last if that is near, else the nearest one you stand by. The one you used last further away only up to 40 m, or when it is
// your own: they ran 140 m to a car he had left behind (seen in game). Else the nearest of yours.
static Handle seat_vehicle(Handle my_ped, Handle partner)
{
    if (in_vehicle(partner))
        return seat_of(partner) == WHEEL ? call("PED::GET_VEHICLE_PED_IS_USING", "h,b->h", {partner, false}).h() : Handle{};
    if (const Handle one = right_at(my_ped); one.valid())
        return one;
    Handle last = call("PED::_GET_LAST_VEHICLE_PED_WAS_USING", "h->h", {my_ped}).h();
    if (!exists(last))
        last = call("PLAYER::GET_PLAYERS_LAST_VEHICLE", "->h").h();
    if (exists(last)) {
        constexpr double BESIDE = 4.5, BY_YOU = 10, LEFT_BEHIND = 40; // metres to its middle
        const double far = apart(my_ped, last);
        Handle other{};
        double nearest = BY_YOU;
        for (const Handle& vehicle : vehicles_near(my_ped, BY_YOU))
            if (const double way = apart(my_ped, vehicle); !(vehicle == last) && way >= 0 && way < nearest && has_place(vehicle, partner))
                other = vehicle, nearest = way;
        if (other.valid() && (nearest < BESIDE ? far < 0 || nearest < far : far > BY_YOU))
            return other;
        if (far <= LEFT_BEHIND || own_car(last))
            return last;
    }
    Handle best{};
    std::pair<bool, double> how{true, 0};
    for (const Handle& vehicle : vehicles_near(my_ped, 40)) {
        const double way = apart(my_ped, vehicle);
        const bool yours = own_car(vehicle);
        if (way < 0 || (!yours && way > 10) || !has_place(vehicle, partner))
            continue;
        if (const std::pair<bool, double> now{!yours, way}; !best.valid() || now < how)
            best = vehicle, how = now;
    }
    return best;
}

// the prompt

static void remove_prompt()
{
    S.rows.erase(SEAT);
    if (S.drive_prompt > 0 && call("PLAYER::IS_PLAYER_CONTROL_ON", "i32->b", {S.drive_prompt}).yes()) // it really asks whether a prompt exists
        call("PLAYER::_UNREGISTER_STANDALONE_INTERACTION", "i32->", {S.drive_prompt});
    S.drive_prompt = 0;
}

// Where a prompt is in memory, 0 when it can't be told. The way the game looks a handle up (0x8BC570).
static u64 prompt_object(int prompt)
{
    u64 table = 0, object = 0;
    Buf<0x38> t;
    if (image_base() == 0 || !peek(S.image + PROMPTS, &table, 8) || !peek(table, t.d, 0x38))
        return 0;
    const u32 handle = static_cast<u32>(prompt), index = handle >> 8;
    u32 use = 0;
    if (!peek(t.q(0x28) + u64(index) * 4, &use, 4) || (t.u(0x30) & ~use) != 0 || (((handle << 24) ^ use) & 0x7F000000) != 0)
        return 0;
    return peek(t.q(0) + u64(index) * t.u(8) + 0x18, &object, 8) ? object : 0;
}

// Gives a prompt of ours another button, by the names of its control, and switches that control on for this frame. Only if
// everything there is as it should be.
static bool give_button(int prompt, u32 made_from, const u32 (&names)[2], u32& number, const char* part)
{
    const u64 object = prompt_object(prompt);
    u32 kind = 0, now = 0, name = 0;
    u64 list = 0;
    const auto name_of = [&](u32 at) { return peek(list + u64(at) * CONTROL_SIZE + CONTROL_NAME, &name, 4) ? name : 0; };
    const auto is_it = [&](u32 at) { return name_of(at) == names[0] || name == names[1]; };
    if (object == 0 || !peek(object + PROMPT_KIND, &kind, 4) || !peek(object + PROMPT_BUTTON, &now, 4) || kind != made_from) {
        status(part, fmt("not given: prompt %s, kind %08X", object ? "found" : "not found", kind));
        return false;
    }
    for (const auto& code : GAME_CODE)
        if (!host::starts(S.image + code.at, code.bytes)) {
            status(part, fmt("not given: other code at %X", static_cast<u32>(code.at)));
            return false;
        }
    const u64 controls = host::run(S.image + GET_CONTROLS, 0, 0);
    const u32 before = now & 0xFFFF;
    if (controls == 0 || !peek(controls + 0x308, &list, 8) || name_of(before) == 0) {
        status(part, fmt("not given: controls %s, number %u is %08X", controls ? "found" : "not found", before, name));
        return false;
    }
    if (number == 0 || !is_it(number)) {
        number = 0;
        for (u32 i = 1; i < MOST_CONTROLS && number == 0; i++)
            if (is_it(i))
                number = i;
    }
    if (number == 0) {
        status(part, fmt("not given: %08X is not among the controls", names[0]));
        return false;
    }
    name_of(number);
    call("PAD::ENABLE_CONTROL_ACTION", "i32,u32,b->", {0, name, true}); // for this frame
    const u32 wanted = (now & 0x00FF0000) | number; // the same pad
    if ((now & 0x00FFFFFF) != wanted) {
        host::run(S.image + ENTER_LOCK, S.image + LOCK, 0);
        host::run(S.image + SET_BUTTON, object, reinterpret_cast<uintptr_t>(&wanted));
        host::run(S.image + LEAVE_LOCK, S.image + LOCK, 0);
    }
    const bool done = peek(object + PROMPT_BUTTON, &now, 4) && (now & 0xFFFF) == number;
    status(part, done ? fmt("number %u, name %08X", number, name) : std::string("not given: it stayed as it was"));
    return done;
}

// The game's own names for the buttons an order in that menu can have. By default the one it was tried with.
static bool give_act(int prompt, u32 kind, Act act, u32& number, const u32 (&first)[2], const char* part)
{
    static const std::map<std::string, std::array<const char*, 2>> NAMES = {{"LT", {"INPUT_CONTEXT_LT", "INPUT_FRONTEND_LT"}}, {"RT", {"INPUT_CONTEXT_RT", "INPUT_FRONTEND_RT"}}, {"L3", {"INPUT_FRONTEND_LS", "INPUT_GAME_MENU_LS"}}, {"R3", {"INPUT_FRONTEND_RS", "INPUT_GAME_MENU_RS"}}};
    if (S.pads[act] == BINDS[act].pad)
        return give_button(prompt, kind, first, number, part);
    const auto at = NAMES.find(S.pads[act]);
    if (at == NAMES.end())
        return false;
    const u32 names[2] = {host::joaat(at->second[0]), host::joaat(at->second[1])};
    return give_button(prompt, kind, names, number, part);
}

// A prompt of this kind the game has right now. 0 for none.
static u64 find_prompt(u32 kind)
{
    u64 table = 0, object = 0;
    Buf<0x38> t;
    if (image_base() == 0 || !peek(S.image + PROMPTS, &table, 8) || !peek(table, t.d, 0x38))
        return 0;
    Buf<256> use;
    for (u32 i = 0; i < 4096; i++) {
        if (i % 64 == 0 && !peek(t.q(0x28) + u64(i) * 4, use.d, 256))
            break;
        u32 is = 0;
        if ((t.u(0x30) & ~use.u(i % 64 * 4)) != 0 || !peek(t.q(0) + u64(i) * t.u(8) + 0x18, &object, 8) || object == 0)
            continue;
        if (peek(object + PROMPT_KIND, &is, 4) && is == kind)
            return object;
    }
    return 0;
}

// Keeps ours where the others are. Whether a row floats next to your partner or stands in the corner is a flag the game keeps for
// every kind of row (story f_8eb15 sets or clears it for its own). It stays on a kind from the last time, so ours is put right here.
static u64 row_record(u32 kind)
{
    u64 places = 0, table = 0, node = 0, record = 0;
    u32 size = 0, key = 0;
    if (image_base() == 0 || !peek(S.image + PLACES, &places, 8) || !peek(places + 0x7CD0, &table, 8) || !peek(places + 0x7CD8, &size, 4) || size == 0 || !peek(table + u64(kind % size) * 8, &node, 8))
        return 0;
    for (int i = 0; i < 64 && node != 0 && peek(node, &key, 4); i++) { // as the game looks it up (0x504440)
        if (key == kind)
            return peek(node + 8, &record, 8) ? record : 0;
        if (!peek(node + 0x10, &node, 8))
            break;
    }
    return 0;
}

static void place_prompt(const std::vector<u32>& extra = {})
{
    constexpr u32 FLOATS = 4, HOLD = 0x98E6E599; // the row of D-pad right itself is always in the corner
    constexpr u64 SPOT = 0x40, FLAGS = 0x50;
    std::optional<bool> floats;
    float at[3] = {};
    if (!S.crims) {
        for (u32 kind : MENU_ROWS) {
            const bool mine = (S.drive_prompt > 0 && kind == CROSS_PROMPT) || (S.like != 0 && kind != S.like);
            u32 flags = 0;
            if (const u64 record = kind == HOLD || mine || (S.like == 0 && find_prompt(kind) == 0) ? 0 : row_record(kind); record != 0 && peek(record + FLAGS, &flags, 4)) {
                floats = (flags & FLOATS) != 0;
                S.like_floats = *floats;
                peek(record + SPOT, at, 12);
                break;
            }
        }
        if (!S.menu_moved)
            status("seat place", !floats ? "none of the game's rows to go by" : fmt("%s, like the others, at %.0f %.0f %.0f", *floats ? "floating" : "in the corner", at[0], at[1], at[2]));
    }
    const bool wanted = S.crims ? S.like_floats : floats.value_or(true);
    std::vector<u32> ours = extra;
    if (S.drive_prompt > 0)
        ours.push_back(CROSS_PROMPT);
    for (const auto& [act, row] : S.made)
        if (!row.drawn && (S.crims || row.kind != S.like))
            ours.push_back(row.kind);
    for (u32 kind : ours) {
        u32 flags = 0;
        const u64 record = row_record(kind);
        if (record == 0 || !peek(record + FLAGS, &flags, 4) || ((flags & FLOATS) != 0) != wanted) {
            if (wanted)
                call("PLAYER::_ALTER_PLAYER_ACTION_SET_FLAG", "u64,u64,u64,u64,u64,u64,i32,b->", {u64(kind), u64(0), u64(0), u64(0), u64(0), u64(0), static_cast<int>(FLOATS), false});
            else
                call("PLAYER::_ALTER_PLAYER_ACTION_CLEAR_FLAG", "u64,u64,u64,u64,u64,u64,i32->", {u64(kind), u64(0), u64(0), u64(0), u64(0), u64(0), static_cast<int>(FLOATS)});
        }
        // The call for the place does nothing for a whole kind of row, so if the game's have one, ours gets it directly.
        float now[3] = {};
        if (const u64 place = row_record(kind); wanted && !S.menu_moved && place != 0 && (at[0] != 0 || at[1] != 0) && peek(place + SPOT, now, 12) && std::memcmp(now, at, 12) != 0)
            host::write(place + SPOT, at, 12);
    }
}

// The menu floats at the bone of your head, 38 cm to the right (as story f_8e9ff). In first person that is beside your eyes, so it went
// round the screen (seen in game). Every kind of row can have a place of its own, zero in the game's (record +0x40, read at 0x5040B0): in
// first person the rows get one in front of the camera, and it still floats.
static bool on_screen(const float* at, float& x, float& y);
static int menu_part(const char* id, int normal) // of the screen's width or height, in percent
{
    std::string text;
    return host::get(id, text) ? std::clamp(std::atoi(text.c_str()), 5, 95) : normal;
}
// What is on the screen already: a row (prompt +0x1F0) has its own copy of the point (+0xF0, used with bit 9 of +0xC8), and the picture
// its rows share has another, in what it hangs on (+0xB0): a point in the world (its kind 0x66E0090, the point at +0x10) or something of
// a person. The game brings them up to date when a row changes, not when you turn round, so here every tick.
static void move_anchor(const float (&to)[3])
{
    constexpr u64 ROWS_SHOWN = 0x74F8B10, PICTURES = 0x999ABD0, PICTURE_OF = 0xF3CD40, PICTURE = 0xC1A850, POINT_KIND = 0x66E0090;
    static std::vector<std::pair<u32, u64>> rows;
    static double next = 0;
    if (S.clock >= next || next > S.clock + 1) {
        next = S.clock + 0.2, rows.clear();
        for (u32 kind : MENU_ROWS)
            if (const u64 prompt = kind == 0x98E6E599 ? 0 : find_prompt(kind); prompt != 0)
                rows.push_back({kind, prompt});
        if (const u64 prompt = find_prompt(R2_ROW); prompt != 0)
            rows.push_back({R2_ROW, prompt});
    }
    const bool known = host::starts(S.image + PICTURE_OF, "5657534883ec2048") && host::starts(S.image + PICTURE, "564883ec30488d74");
    u64 shown = 0, pictures = 0;
    if (!known || !peek(S.image + ROWS_SHOWN, &shown, 8) || !peek(S.image + PICTURES, &pictures, 8) || shown == 0 || pictures == 0)
        return status("menu anchor", "other code: only the rows' own place");
    int tiles = 0, points = 0, others = 0;
    u64 other = 0;
    std::set<u64> done;
    for (const auto& [kind, prompt] : rows) {
        u32 is = 0;
        u64 tile = 0, flags = 0;
        if (!peek(prompt + PROMPT_KIND, &is, 4) || is != kind || !peek(prompt + 0x1F0, &tile, 8) || tile == 0 || !peek(tile + 0xC8, &flags, 8))
            continue;
        tiles++;
        if ((flags & 0x200) != 0)
            host::write(tile + 0xF0, to, 12);
        const u32 id = static_cast<u32>(host::run(S.image + PICTURE_OF, shown, tile));
        const u64 picture = id == 0 ? 0 : host::run(S.image + PICTURE, pictures, id);
        u64 anchor = 0, what = 0;
        if (picture == 0 || !peek(picture + 0xB0, &anchor, 8) || anchor == 0 || !done.insert(anchor).second || !peek(anchor, &what, 8))
            continue;
        if (what == S.image + POINT_KIND)
            points += host::write(anchor + 0x10, to, 12);
        else
            others++, other = what - S.image;
    }
    status("menu anchor", fmt("%d rows shown, hanging on %d points%s", tiles, points, others ? fmt(" and %d others (%llX)", others, static_cast<unsigned long long>(other)).c_str() : ""));
}

static void place_menu()
{
    constexpr u64 SPOT = 0x40;
    // Before the menu opens: its rows share one place, made with the first of them (0x1BBCA10), and that one stays a point or a head.
    const bool first = (S.on["first"] || S.on["seat"] || S.on["rob"] || S.on["secure"]) && in_first();
    if (!first && !S.menu_moved)
        return;
    float to[3] = {};
    if (first) {
        const Ret eye = call("CAMERA::GET_FINAL_RENDERED_CAM_COORD", "->v3"), turn = call("CAMERA::GET_FINAL_RENDERED_CAM_ROT", "i32->v3", {2});
        float at[4], angle[4];
        std::memcpy(at, eye.r, 16), std::memcpy(angle, turn.r, 16);
        const double pitch = angle[0], yaw = angle[2], far = 2; // in radians already
        const double ahead[3] = {-std::sin(yaw) * std::cos(pitch), std::cos(yaw) * std::cos(pitch), std::sin(pitch)}, right[3] = {std::cos(yaw), std::sin(yaw), 0},
            up[3] = {std::sin(yaw) * std::sin(pitch), -std::cos(yaw) * std::sin(pitch), std::cos(pitch)};
        const auto place = [&](double r, double u, float (&out)[4]) {
            for (int i = 0; i < 3; i++)
                out[i] = static_cast<float>(at[i] + ahead[i] * far + right[i] * r + up[i] * u);
        };
        // How much of the screen 20 cm there are, whatever the field of view is now.
        float a[4]{}, b[4]{}, c[4]{}, x[3] = {}, y[3] = {};
        place(0, 0, a), place(0.2, 0, b), place(0, 0.2, c);
        if (!eye.ok || !turn.ok || !on_screen(a, x[0], y[0]) || !on_screen(b, x[1], y[1]) || !on_screen(c, x[2], y[2]) || std::abs(x[1] - x[0]) < 0.001 || std::abs(y[2] - y[0]) < 0.001)
            x[0] = 0.5F, x[1] = 0.55F, y[0] = 0.5F, y[2] = 0.41F; // can't be asked now: about what it is at 100 degrees
        const double r = (menu_part("menu_x", MENU_X) / 100.0 - x[0]) / (x[1] - x[0]) * 0.2, u = (menu_part("menu_y", MENU_Y) / 100.0 - y[0]) / (y[2] - y[0]) * 0.2;
        float spot[4]{};
        place(r, u, spot);
        std::memcpy(to, spot, 12);
        if (S.menu_open)
            status("menu point", on_screen(spot, x[0], y[0]) ? "on the screen" : "off the screen");
    }
    std::vector<u32> kinds{R2_ROW};
    for (u32 kind : MENU_ROWS)
        if (kind != 0x98E6E599) // D-pad right itself is always in the corner
            kinds.push_back(kind);
    int many = 0;
    for (u32 kind : kinds) {
        float now[3] = {};
        if (const u64 record = row_record(kind); record != 0 && peek(record + SPOT, now, 12) && std::memcmp(now, to, 12) != 0)
            host::write(record + SPOT, to, 12), many++;
    }
    S.menu_moved = first;
    if (first && S.menu_open)
        move_anchor(to);
    status("menu place", first ? "in front of you, first person" : "at your head, as the game does");
}

// Makes a prompt one of your partner's menu, as the menu does with its own.
static std::string with_key(const char* words, Act act) { return own_key(act) ? std::string(words) + " [" + key_words(S.keys[act]) + "]" : words; }

static void dress_prompt(int prompt, const char* words)
{
    call("PLAYER::_SET_PLAYER_ACTION_PROMPT_PROCESS_HASH", "i32,u32->", {prompt, player_is() == JASON ? LUCIA_PROMPTS : JASON_PROMPTS});
    call("PLAYER::_SET_PLAYER_ACTION_PROMPT_LABEL", "i32,u32->", {prompt, static_cast<u32>(ANY_LABEL)});
    Buf<64> text;
    std::snprintf(reinterpret_cast<char*>(text.d), 64, "%s", words);
    call("VISE::_SET_INTERACTION_PROMPT_TEXT", "i32,buf->", {prompt, text});
    for (u32 flag : IN_MENU)
        call("PLAYER::_ADD_INTERACTION_OPTION_FLAG", "i32,u32->", {prompt, flag});
}

static int new_prompt(u32 kind, Handle my_ped)
{
    return call("PLAYER::_REGISTER_STANDALONE_INTERACTION", "i32,v3,h,v3,b,b,i32,b->i32", {kind, Handle{}, my_ped, Handle{}, true, false, 0, false}).i();
}

// The game's own rows in the menu a moment after it opened, for the log.
static void note_rows(Handle my_ped, Handle partner)
{
    std::string all;
    const auto add = [&](const char* whose, u64 object) {
        Buf<0x100> o;
        u32 name = 0, button = 0;
        float at[3] = {};
        if (object == 0 || !peek(object, o.d, 0x100))
            return;
        peek(object + 0x708, &name, 4), peek(object + PROMPT_BUTTON, &button, 4), peek(object + 0x40, at, 12);
        all += fmt(" | %s %08X %d/%d/%d %08X %08X %08X name %08X button %u at %.0f %.0f", whose, o.u(0x24), o.i(0x70), o.i(0x78), o.i(0x84), o.u(0x88), o.u(0x8C), o.u(0xD4), name, button & 0xFFFF, at[0], at[1]);
    };
    for (u32 kind : MENU_ROWS)
        if (const u64 object = find_prompt(kind); object != 0)
            add("game", object);
    const std::string where = fmt("partner %.0f m away%s", apart(my_ped, partner), in_vehicle(partner) ? ", in a vehicle" : "");
    for (size_t i = 0; i < all.size(); i += 200)
        status("rows " + std::to_string(i / 200), (i == 0 ? where : std::string()) + all.substr(i, 200));
}

// what you say

// The lines of the game's own "Regroup" (story f_13905e, f_332d3c): what you say, what your partner answers.
struct Lines { u32 ask, answer, answer_too; };
constexpr Lines COME = {0x88AA3634, 0xD95C4C2E, 0xD95C4C2E}, COME_CHASED = {0x09770C1E, 0x0C2CD582, 0x5818D4A2}; // on foot
constexpr Lines OUT = {0xC1887A1D, 0xD95C4C2E, 0xD95C4C2E}, OUT_CHASED = {0xEFB4ACD4, 0x0C2CD582, 0x5818D4A2}; // they sit in a vehicle

constexpr Lines DRIVE = {0x4A3A54B2, 0xBD83D4B3, 0xBD83D4B3}; // "You drive" (f_2bc96a)

static bool chased(Handle my_ped) { return call("LAW::IS_LAW_INCIDENT_ACTIVE", "h,i32,b->b", {my_ped, 0, false}).yes(); }
static bool speaks(Handle ped) { return call("AUDIO::IS_ANY_SPEECH_PLAYING", "h->b", {ped}).yes() || call("AUDIO::_IS_PED_IN_ANY_CONVERSATION", "h,i32->b", {ped, 0}).yes(); }

// A line with the settings the game's scripts start from (shared f_1bb42). Whatever has no recording stays silent.
static void speak(Handle ped, Handle to, u32 line, bool urgent)
{
    Buf<0x58> p; // the settings start at 8, behind the head of the script object they are in there
    const auto put = [&](u32 at, u32 v) { std::memcpy(p.d + 8 + at, &v, 4); };
    put(0x8, line), put(0x10, 0xFFFFFFFF), put(0x14, 0xA7D938A5);
    put(0x18, urgent ? 3 : 1), put(0x1C, 4), put(0x20, 2);
    std::memcpy(p.d + 8 + 0x24, &to, 16);
    put(0x34, 2), put(0x38, 2), put(0x3C, 0x00010101);
    say(fmt("voice: line %08X %s", line, call("AUDIO::PLAY_PED_AMBIENT_SPEECH_NATIVE", "h,buf->b", {ped, p}).yes() ? "said" : "not said"));
}

static void talk(Handle my_ped, Handle partner, const Lines& calm, const Lines& hurried)
{
    if (speaks(my_ped) || speaks(partner)) // the game doesn't interrupt either
        return;
    const bool urgent = chased(my_ped);
    const Lines& lines = urgent ? hurried : calm;
    speak(my_ped, partner, lines.ask, urgent);
    S.speaker = partner, S.listener = my_ped, S.answer_from = S.clock + 0.7;
    S.answer = std::fmod(S.clock, 2) < 1 ? lines.answer : lines.answer_too;
}

static void answer()
{
    if (S.answer == 0 || S.clock < S.answer_from)
        return;
    const bool here = alive(S.speaker) && alive(S.listener) && !in_cutscene() && !swapping();
    if (here && speaks(S.listener) && S.clock < S.answer_from + 5)
        return;
    if (here && !speaks(S.speaker) && !speaks(S.listener))
        speak(S.speaker, S.listener, S.answer, chased(S.listener));
    S.answer = 0;
}

// the order

// 20 seconds, as the game gives them, and more when it is a long way.
static int get_in_time(Handle partner, Handle vehicle) { return GET_IN_TIME + static_cast<int>(std::max(0.0, apart(partner, vehicle) - 10) * 1000); }

// Car door unlock prompts & actions (game_scarlett_master.exe):
// Slim jim (0xF556F2B6) is spawned by 0x43037A0 -> 0x4303BC0; key cloner (0x18476421) by 0x46B5570 -> 0x36F5EE0.
// Both register in CPlayerActionManager [PLACES] (lock at +0x40188) and allocate from [ACTION_POOL].
// Key cloner animation + prop: CTaskKeyCloner (0x46B5AC0 -> 0x384F830, 0x46B62E0 -> 0xD92EB0(req, 0xF, 0x16) + 0xD93A80, stop 0x46B5A40).
// Full vehicle key unlock (matching 0x36F60C0): 0x1A57870(veh, 1) + comp 0x50572A0 bit 12 & 0x57F6890 bit 13 + 0x5883EB0.
constexpr u32 SLIMJIM_DEF = 0xF556F2B6, KEYCLONER_DEF = 0x18476421, NO_ACTION = 0x1FFFF;
constexpr u32 SLIMJIM_DICT = 0x2D99A53D, SLIMJIM_CLIP = 0x740AB653; // gameplay@vehicles@car@enter@standard@default@front_right@normal / breakin_slimjim_loop
constexpr u64 SLIMJIM_PROP = 0x11860308621B2B93ULL; // model_hash64("prop_am_ped_door_shim_01a")
constexpr u32 PH_R_HAND = 0x81D2D8BE; // joaat("PH_R_Hand")
constexpr u64 ACTION_POOL = 0xA9B3F48;
constexpr u64 VEHICLE_PTR = 0xD35050, PED_PTR_RVA = 0x526E340, PARAMS_INIT = 0x5071840, PARAMS_VEH = 0x46B5A90;
constexpr u64 ACTION_FIND = 0xD22BB0, ACTION_ADD = 0x54BA4B0, ACTION_DEL = 0x12E5B40;
constexpr u64 SLIMJIM_NEW = 0x4303BC0, SLIMJIM_MODE = 0x36E89E0;
constexpr u64 DEF_FIND = 0x417E10, POOL_FULL = 0xD229D0, KEYCLONER_CTOR = 0x36F5EE0, POOL_ALLOC_HOOK = 0x4C030;
constexpr u64 KEYCLONER_ABORT = 0x36F58F0, SLIMJIM_ABORT = 0x36F47E0;
constexpr u64 TOOL_PREP = 0x384F830, ITEM_REQ_INIT = 0xD92EB0, ITEM_REQ_COPY = 0x53C60B0, ITEM_START = 0xD93A80, ITEM_STOP = 0x46B5A40;
constexpr u64 VEH_UNLOCK_1 = 0x1A57870, VEH_KEY_COMP = 0x50572A0, VEH_KEY_SET = 0x5883EB0, VEH_KEY_CLEAR13 = 0x57F6890;
constexpr struct { u64 at; const char* bytes; } CAR_LOCK_CODE[] = {
    {VEHICLE_PTR, "564883ec20e8762270ff4885c0741e48"},
    {PED_PTR_RVA, "564883ec20e8868f1cfb4885c0741e48"},
    {PARAMS_INIT, "c5f857c04889c8c5f829018b491083e1"},
    {PARAMS_VEH, "4883ec384885d27416c5f857c04c8d44"},
    {ACTION_FIND, "415741565657534883ec304989ce4c89"},
    {ACTION_ADD, "565755534883ec288b82880000004189"},
    {ACTION_DEL, "41b101e9083d22ff"},
    {SLIMJIM_NEW, "41565657534883ec284889cfb9b6f256"},
    {SLIMJIM_MODE, "4883ec28488b05f5b23e07488b480848"},
    {DEF_FIND, "560fb715a8c0590a4885d274524c8b05"},
    {POOL_FULL, "488b057115c9094885c0740a8b480c3b"},
    {KEYCLONER_CTOR, "56574883ec284d89c14989d0ba216447"},
    {KEYCLONER_ABORT, "488d81800900004c8d41304889c1e9dd"},
    {SLIMJIM_ABORT, "56574883ec284889d64889cfe81f0000"},
    {POOL_ALLOC_HOOK, "415741565657534883ec204889d7482b"},
    {TOOL_PREP, "56574883ec384885c90f84910000008b"},
    {ITEM_REQ_INIT, "5657534883ec204489c689d74889cbe8"},
    {ITEM_REQ_COPY, "56574883ec58c5f829742440448b4210"},
    {ITEM_START, "5657534883ec30488b41204889cf48"},
    {ITEM_STOP, "56574883ec284885c974358b3a4889d6"},
    {VEH_UNLOCK_1, "564883ec2084d2750f31d24531c04883"},
    {VEH_KEY_COMP, "89c82500003e003d00000400753a81e1"},
    {VEH_KEY_SET, "f64112087501c388517debfa"},
    {VEH_KEY_CLEAR13, "4883ec28e8070a86ff4885c0741c8b48"},
};

static bool car_lock_code_ok()
{
    if (image_base() == 0)
        return false;
    for (const auto& code : CAR_LOCK_CODE)
        if (!host::starts(S.image + code.at, code.bytes)) {
            say(fmt("seat: car unlock unavailable, other code at %X", static_cast<u32>(code.at)));
            return false;
        }
    return true;
}

static u64 action_at(u32 handle)
{
    if (handle == NO_ACTION || image_base() == 0)
        return 0;
    u64 pool = 0;
    Buf<0x38> p;
    if (!peek(S.image + ACTION_POOL, &pool, 8) || !peek(pool, p.d, 0x38) || p.q(0) == 0 || p.q(0x28) == 0)
        return 0;
    const u32 idx = handle & 0x1FFFFu;
    u32 fl = 0;
    if (!peek(p.q(0x28) + u64(idx) * 4, &fl, 4) || (handle ^ fl) > 0x1FFFFu || (fl & p.u(0x30)) != p.u(0x30))
        return 0;
    return p.q(0) + u64(idx) * p.u(8);
}

static u32 action_handle(u64 act)
{
    u64 pool = 0;
    Buf<0x38> p;
    if (act == 0 || image_base() == 0 || !peek(S.image + ACTION_POOL, &pool, 8) || !peek(pool, p.d, 0x38) || p.q(0) == 0 || p.u(8) == 0 || act < p.q(0))
        return NO_ACTION;
    const u64 idx = (act - p.q(0)) / p.u(8);
    u32 fl = 0;
    if (idx >= 0x1FFFE || !peek(p.q(0x28) + idx * 4, &fl, 4))
        return NO_ACTION;
    return (fl & 0xFFFE0000u) | static_cast<u32>(idx);
}

static u64 alloc_action()
{
#ifdef BETTER_CRIMS_TEST
    return host::run(S.image + ACTION_POOL, 0, 0);
#else
    u64 pool = 0;
    Buf<0x38> p;
    if (!peek(S.image + ACTION_POOL, &pool, 8) || !peek(pool, p.d, 0x38) || p.q(0) == 0 || p.q(0x28) == 0)
        return 0;
    auto* head_ptr = reinterpret_cast<std::atomic<u64>*>(pool + 0x20);
    auto* flags = reinterpret_cast<u32*>(p.q(0x28));
    u64 head = head_ptr->load(std::memory_order_relaxed);
    u32 idx = 0;
    for (;;) {
        idx = static_cast<u32>(head);
        if (idx == 0x1FFFE)
            return 0;
        const u32 next = flags[idx] & 0x1FFFFu;
        const u64 desired = (head & 0xFFFFFFFF00000000ULL) | next;
        if (head_ptr->compare_exchange_weak(head, desired, std::memory_order_acq_rel, std::memory_order_relaxed))
            break;
    }
    reinterpret_cast<std::atomic<u32>*>(pool + 0x10)->fetch_add(1, std::memory_order_relaxed);
    flags[idx] |= p.u(0x30);
    const u64 slot = p.q(0) + u64(idx) * p.u(8);
    if (p.q(0x18) != 0)
        host::run(S.image + POOL_ALLOC_HOOK, pool, slot);
    return slot;
#endif
}

static void drop_car_unlock(u32& handle, Handle my_ped)
{
    if (handle == NO_ACTION)
        return;
    u64 mgr = 0;
    const u64 act = action_at(handle);
    handle = NO_ACTION;
    if (act == 0 || image_base() == 0)
        return;
    u64 vtbl = 0, abort_fn = 0;
    if (peek(act, &vtbl, 8) && vtbl != 0 && peek(vtbl + 0x528, &abort_fn, 8)
        && (abort_fn == S.image + KEYCLONER_ABORT || abort_fn == S.image + SLIMJIM_ABORT)) {
        u64 ped = 0;
        if (alive(my_ped)) {
            alignas(16) Handle ph = my_ped;
            ped = host::run(S.image + PED_PTR_RVA, reinterpret_cast<uintptr_t>(&ph));
        }
        host::run(abort_fn, act, ped);
    }
    if (peek(S.image + PLACES, &mgr, 8) && mgr != 0)
        host::run(S.image + ACTION_DEL, mgr, act, 0);
}

static int start_keycloner_action(Handle partner, Handle vehicle)
{
    if (!car_lock_code_ok())
        return -1;
    alignas(16) Handle ph = partner, vh = vehicle;
    const u64 ped = host::run(S.image + PED_PTR_RVA, reinterpret_cast<uintptr_t>(&ph));
    const u64 veh = host::run(S.image + VEHICLE_PTR, reinterpret_cast<uintptr_t>(&vh));
    if (ped == 0 || veh == 0)
        return -1;
    host::run(S.image + TOOL_PREP, ped);
    alignas(16) u8 params[0x40]{};
    host::run(S.image + PARAMS_INIT, reinterpret_cast<uintptr_t>(params));
    host::run(S.image + PARAMS_VEH, reinterpret_cast<uintptr_t>(params), veh);
    alignas(16) u8 req[0x120]{};
    host::run(S.image + ITEM_REQ_INIT, reinterpret_cast<uintptr_t>(req), 0xF, 0x16);
    req[0x48] = 0;
    req[0x53] = 1;
    u32 blend = 0x3E800000u; // 0.25f
    std::memcpy(req + 0x6C, &blend, 4);
    req[0x58] = 1;
    u32 rflags = 0;
    std::memcpy(&rflags, req + 0x78, 4);
    rflags |= 0x4040u;
    std::memcpy(req + 0x78, &rflags, 4);
    std::memcpy(req + 0x90, params, 0x15);
    host::run(S.image + ITEM_REQ_COPY, reinterpret_cast<uintptr_t>(req + 0xA8), reinterpret_cast<uintptr_t>(params + 0x18));
    std::memcpy(req + 0xC0, params + 0x30, 8);
    const u64 item = host::run(S.image + ITEM_START, ped, reinterpret_cast<uintptr_t>(req));
    int item_id = -1;
    if (item != 0)
        peek(item + 0x2BC, &item_id, 4);
    say(fmt("seat: key cloner action %s (item %d)", item_id != -1 ? "started" : "unavailable, using door animation", item_id));
    return item_id;
}

static void play_slimjim_anim(Handle partner)
{
    Object<0x98> how;
    how.put(0x0, SLIMJIM_DICT), how.put(0x4, SLIMJIM_CLIP), how.put(0xC, 1.0F), how.put(0x10, 1.0F),
        how.put(0x18, 0.25F), how.put(0x1C, 0.25F), how.put(0x20, -1), how.put(0x30, u64(1)), how.put(0x38, 1), how.put(0x48, -1.0F);
    call("TASK::PLAY_ENTITY_SCRIPTED_ANIM", "h,buf->", {partner, how});
}

static void stop_car_work(Handle partner, Seating& s)
{
    if (s.car_prop_req != 0) {
        call("VISE::_CREATE_RELEASE", "u32->b", {s.car_prop_req});
        s.car_prop_req = 0;
    }
    if (s.car_prop.valid()) {
        Buf<16> hbuf;
        std::memcpy(hbuf.d, static_cast<const void*>(&s.car_prop), 16);
        call("OBJECT::DELETE_OBJECT", "buf->", {hbuf});
        s.car_prop = Handle{};
    }
    if (s.car_item != -1 && alive(partner) && car_lock_code_ok()) {
        alignas(16) Handle ph = partner;
        const u64 ped = host::run(S.image + PED_PTR_RVA, reinterpret_cast<uintptr_t>(&ph));
        int id = s.car_item;
        if (ped != 0)
            host::run(S.image + ITEM_STOP, ped, reinterpret_cast<uintptr_t>(&id));
    }
    s.car_item = -1;
    if (s.car_anim && alive(partner))
        call("TASK::CLEAR_PED_TASKS", "h,b,b->", {partner, true, false});
    s.car_anim = false;
    if (s.car_blocked && alive(partner))
        call("PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS", "h,b->", {partner, false});
    s.car_blocked = false;
}

static void unlock_car_full(Handle vehicle)
{
    call("VEHICLE::SET_VEHICLE_DOORS_LOCKED", "h,i32->", {vehicle, 1});
    call("VEHICLE::_SET_VEHICLE_NEEDS_KEYS", "h,b->", {vehicle, false});
    if (!car_lock_code_ok())
        return;
    alignas(16) Handle vh = vehicle;
    const u64 veh = host::run(S.image + VEHICLE_PTR, reinterpret_cast<uintptr_t>(&vh));
    if (veh == 0)
        return;
    host::run(S.image + VEH_UNLOCK_1, veh, 1);
    u32 vid = 0;
    if (!peek(veh + 0x9C, &vid, 4))
        return;
    const u64 comp = host::run(S.image + VEH_KEY_COMP, vid);
    if (comp != 0) {
        host::run(S.image + VEH_KEY_SET, comp, 1);
        u32 flags = 0;
        if (peek(comp + 0x10, &flags, 4) && (flags & 0x1000u) != 0) {
            flags &= ~0x1000u;
            host::write(comp + 0x10, &flags, 4);
            u64 a = 0, b = 0, cb = 0;
            if (peek(comp + 0x18, &a, 8) && peek(comp + 0x28, &b, 8) && (a | b) != 0 && peek(comp + 0x30, &cb, 8) && cb != 0)
                host::run(cb, comp + 0x18, 0xC);
        }
        host::run(S.image + VEH_KEY_CLEAR13, vid);
    }
}

static u32 start_car_unlock(Handle vehicle, bool key_cloner)
{
    if (!car_lock_code_ok())
        return NO_ACTION;
    u64 mgr = 0;
    if (!peek(S.image + PLACES, &mgr, 8) || mgr == 0)
        return NO_ACTION;
    alignas(16) Handle vh = vehicle;
    const u64 veh = host::run(S.image + VEHICLE_PTR, reinterpret_cast<uintptr_t>(&vh));
    if (veh == 0) {
        say("seat: car unlock failed, vehicle pointer not found");
        return NO_ACTION;
    }
    alignas(16) u8 params[0x40]{};
    host::run(S.image + PARAMS_INIT, reinterpret_cast<uintptr_t>(params));
    host::run(S.image + PARAMS_VEH, reinterpret_cast<uintptr_t>(params), veh);
    const u32 def_hash = key_cloner ? KEYCLONER_DEF : SLIMJIM_DEF;
    const u32 mode = key_cloner ? 0u : ((host::run(S.image + SLIMJIM_MODE) & 0xFF) ? 2u : 1u);
    host::run(S.image + ENTER_LOCK, mgr + 0x40188);
    u8 f1 = 0, f2 = 0;
    u64 act = host::run5(S.image + ACTION_FIND, mgr, def_hash, reinterpret_cast<uintptr_t>(params), reinterpret_cast<uintptr_t>(&f1), reinterpret_cast<uintptr_t>(&f2));
    if (f2 == 1) {
        if (key_cloner) {
            const u64 def = host::run(S.image + DEF_FIND, KEYCLONER_DEF);
            if (def != 0 && (host::run(S.image + POOL_FULL) & 0xFF) == 0) {
                const u64 slot = alloc_action();
                act = slot != 0 ? host::run(S.image + KEYCLONER_CTOR, slot, def, reinterpret_cast<uintptr_t>(params)) : 0;
            } else {
                act = 0;
            }
        } else {
            act = host::run(S.image + SLIMJIM_NEW, reinterpret_cast<uintptr_t>(params), mode);
        }
    }
    if (act != 0)
        host::run(S.image + ACTION_ADD, mgr, act, f1, f2);
    host::run(S.image + LEAVE_LOCK, mgr + 0x40188);
    const u32 h = action_handle(act);
    say(fmt("seat: %s prompt (%08X) %s (handle %08X)", key_cloner ? "key cloner" : "slim jim", def_hash, h != NO_ACTION ? "started" : "failed", h));
    return h;
}

static bool car_locked(Handle vehicle)
{
    if (call("VEHICLE::_VEHICLE_IS_KEY_LOCKED", "h->b", {vehicle}).yes())
        return true;
    const int lock = call("VEHICLE::GET_VEHICLE_DOOR_LOCK_STATUS", "h->i32", {vehicle}).i();
    return lock == 2 || lock == 3 || lock == 7 || lock == 8 || lock == 10;
}

static std::array<float, 4> entity_spot(Handle entity)
{
    std::array<float, 4> out{};
    const Ret p = call("ENTITY::GET_ENTITY_COORDS", "h,b->v3", {entity, true});
    if (p.ok)
        std::memcpy(out.data(), p.r, 16);
    return out;
}

static std::array<float, 4> pside_door(Handle partner, Handle vehicle)
{
    std::array<float, 4> out{};
    const Ret ep = call("VEHICLE::_GET_ENTRY_POINT_POSITION", "h,h,i32->v3", {partner, vehicle, FRONT});
    if (ep.ok) {
        std::memcpy(out.data(), ep.r, 16);
        if (out[0] != 0.0F || out[1] != 0.0F)
            return out;
    }
    out = entity_spot(vehicle);
    const double h = call("ENTITY::GET_ENTITY_HEADING", "h->f32", {vehicle}).f();
    // Right (passenger) side = (cos(h), sin(h)), forward = (-sin(h), cos(h)).
    out[0] += static_cast<float>(std::cos(h) * 1.35 - std::sin(h) * 0.25);
    out[1] += static_cast<float>(std::sin(h) * 1.35 + std::cos(h) * 0.25);
    return out;
}

static double pside_heading(Handle vehicle)
{
    const double h = call("ENTITY::GET_ENTITY_HEADING", "h->f32", {vehicle}).f();
    return std::fmod(h + 1.57079632679 + 6.28318530718, 6.28318530718); // face directly into passenger (right) door
}

static Handle as_vec(const std::array<float, 4>& p)
{
    Handle h{};
    std::memcpy(static_cast<void*>(&h), p.data(), 12);
    return h;
}

static void clear_partner_phone(Handle partner)
{
    if (call("MOBILE::_IS_PED_MOBILE_PHONE_ACTIVE", "h->b", {partner}).yes())
        call("MOBILE::_DESTROY_MOBILE_PHONE_FOR_PED", "h,b,b->", {partner, true, true});
    call("TASK::CLEAR_PED_SECONDARY_TASK", "h->", {partner});
    if (car_lock_code_ok()) {
        alignas(16) Handle ph = partner;
        if (const u64 ped = host::run(S.image + PED_PTR_RVA, reinterpret_cast<uintptr_t>(&ph)); ped != 0)
            host::run(S.image + TOOL_PREP, ped);
    }
}

static void attach_slimjim_prop(Handle partner, Seating& s)
{
    if (!s.car_prop.valid() && s.car_prop_req == 0) {
        if (call("STREAMING::HAS_MODEL_LOADED", "u64->b", {SLIMJIM_PROP}).yes()) {
            s.car_prop_req = call("VISE::_CREATE_OBJECT_TRACKED", "u64,v3,b->u32", {SLIMJIM_PROP, as_vec(entity_spot(partner)), false}).u();
            if (s.car_prop_req == 0)
                say("seat: slim jim prop spawn request returned 0");
        }
    }
    if (s.car_prop_req != 0) {
        const Ret r = call("VISE::_CREATE_RESULT", "u32->i32,h", {s.car_prop_req});
        if (r.ok && r.i() == 2) {
            const Handle obj{r.r[1], r.r[2]};
            call("VISE::_CREATE_RELEASE", "u32->b", {s.car_prop_req});
            s.car_prop_req = 0;
            call("STREAMING::SET_MODEL_AS_NO_LONGER_NEEDED", "u64->", {SLIMJIM_PROP});
            if (obj.valid()) {
                s.car_prop = obj;
                int bone = call("ENTITY::GET_ENTITY_BONE_INDEX_BY_NAME", "h,u32->i32", {partner, PH_R_HAND}).i(-1);
                if (bone < 0)
                    bone = call("PED::GET_PED_BONE_INDEX", "h,i32->i32", {partner, 28422}).i(-1);
                if (bone < 0)
                    bone = call("PED::GET_PED_BONE_INDEX", "h,i32->i32", {partner, 57005}).i(-1);
                constexpr std::array<float, 4> SLIMJIM_ROT = {1.5707963f, 0.0f, 0.0f, 0.0f}; // +90 deg X (rad) so blade sits vertically in PH_R_Hand
                call("ENTITY::ATTACH_ENTITY_TO_ENTITY", "h,h,i32,v3,v3,b,b,b,b,i32->", {s.car_prop, partner, bone, Handle{}, as_vec(SLIMJIM_ROT), false, false, false, false, 2});
                say(fmt("seat: slim jim prop attached (bone %d)", bone));
            }
        } else if (r.ok && (r.i() == 0 || r.i() == 3)) {
            say(fmt("seat: slim jim prop spawn failed (state %d)", r.i()));
            call("VISE::_CREATE_RELEASE", "u32->b", {s.car_prop_req});
            s.car_prop_req = 0;
        }
    }
}

static double seat_speed(Handle my_ped, Handle partner, Handle vehicle)
{
    return chased(my_ped) || apart(partner, vehicle) > 6.0 ? 3.0 : 2.0; // sprint if > 6 m or chased, else jog
}

static void walk_to_pside(Handle my_ped, Handle partner, Handle vehicle)
{
    const double speed = seat_speed(my_ped, partner, vehicle);
    const std::array<float, 4> to = pside_door(partner, vehicle);
    call("TASK::TASK_GO_TO_COORD_ANY_MEANS", "h,v3,f32,h,b,u32,f32->", {partner, as_vec(to), speed, Handle{}, false, 1065091u, -1.0});
}

static void send_in(Handle my_ped, Handle partner, Handle vehicle, int flags = GET_IN_FLAGS)
{
    const double speed = seat_speed(my_ped, partner, vehicle);
    call("TASK::TASK_ENTER_VEHICLE", "h,h,i32,i32,f32,i32->", {partner, vehicle, get_in_time(partner, vehicle), FRONT, speed, flags});
}

static void end_robbing(const std::string& why, bool stop = true);
static void end_securing(const std::string& why, bool stop = true);
static void order_seat(Handle my_ped, Handle partner)
{
    if (S.seating && S.seating->unlocking) {
        end_seating("you cancelled the unlock", 0);
        show("Unlock cancelled");
        return;
    }
    if (in_vehicle(partner) && seat_of(partner) != WHEEL) { // whoever sent them there
        talk(my_ped, partner, OUT, OUT_CHASED);
        const bool apart = host::get("seat_apart") || !follows(my_ped, partner);
        if (S.seating)
            end_seating("you called them out");
        else
            say("seat: you called them out");
        S.call_out = true, S.mend_group = apart, S.mend_at = S.clock;
        return;
    }
    const Handle vehicle = seat_vehicle(my_ped, partner); // the prompt may be a few seconds old
    if (!can_order(my_ped, partner, vehicle)) {
        show("No free passenger seat in that vehicle");
        return;
    }
    const bool shuffle = sits_in(partner, vehicle), following = follows(my_ped, partner);
    const bool was_apart = S.mend_at != NEVER || (S.seating && S.seating->apart); // by an order before this one
    if (S.seating)
        end_seating("new seat order");
    const bool locked = !shuffle && car_locked(vehicle);
    say(fmt("seat: ordered, %s, %s, your partner is %.1f m from the vehicle%s", shuffle ? "from the wheel" : "on foot", following ? "follows you" : "doesn't follow you", apart(partner, vehicle), locked ? ", car is locked" : ""));
    if (following)
        leave_group(my_ped, partner);
    S.mend_at = NEVER;
    if (shuffle) {
        call("TASK::TASK_SHUFFLE_TO_NEXT_VEHICLE_SEAT", "h,h,i32->", {partner, vehicle, FRONT});
    } else if (locked) {
        say(fmt("seat: locked car %08X (lock %d, has keys %s, key locked %s), walking to passenger door",
            call("ENTITY::GET_ENTITY_MODEL", "h->u32", {vehicle}).u(), call("VEHICLE::GET_VEHICLE_DOOR_LOCK_STATUS", "h->i32", {vehicle}).i(),
            tf(call("VEHICLE::_SUPPORTS_VEHICLE_KEYS", "h->b", {vehicle}).yes()), tf(call("VEHICLE::_VEHICLE_IS_KEY_LOCKED", "h->b", {vehicle}).yes())));
        walk_to_pside(my_ped, partner, vehicle);
    } else {
        send_in(my_ped, partner, vehicle);
    }
    talk(my_ped, partner, COME, COME_CHASED);
    S.seating = Seating{vehicle, shuffle, S.clock, S.clock + get_in_time(partner, vehicle) / 1000.0, S.clock + ASK_AGAIN, following || was_apart};
    if (locked)
        S.seating->unlocking = true, S.seating->car_since = S.clock;
}

// Sees to it that they get there, and that they wait there until you get in.
static void follow_seating(Handle my_ped, Handle partner)
{
    Seating& s = *S.seating;
    if (!alive(partner) || !alive(my_ped))
        return end_seating("someone is dead or gone", 2);
    if (!exists(s.vehicle) || !call("VEHICLE::IS_VEHICLE_DRIVEABLE", "h,b,b->b", {s.vehicle, false, false}).yes())
        return end_seating("the vehicle is wrecked");
    if (in_vehicle(my_ped))
        return end_seating("you got in");
    if (s.unlocking) {
        if (s.other != NEVER)
            return end_seating("you ordered something else", 2);
        if (s.enter_at != NEVER) {
            if (S.clock < s.enter_at)
                return;
            s.unlocking = false, s.enter_at = NEVER, s.by = S.clock + get_in_time(partner, s.vehicle) / 1000.0, s.next = S.clock + ASK_AGAIN;
            // Flag 1 (resume if interrupted) without bit 64 (warp if blocked) so partner opens the door instead of teleporting in.
            send_in(my_ped, partner, s.vehicle, 1);
            return;
        }
        if (!car_locked(s.vehicle)) {
            drop_car_unlock(s.car_action, my_ped);
            stop_car_work(partner, s);
            say("seat: car is unlocked, getting in");
            s.enter_at = S.clock + 0.35;
            return;
        }
        call("STREAMING::REQUEST_ANIM_DICT", "u32->", {SLIMJIM_DICT});
        call("STREAMING::REQUEST_MODEL", "u64->", {SLIMJIM_PROP});
        if (!s.car_ordered) {
            const std::array<float, 4> here = entity_spot(partner), door = pside_door(partner, s.vehicle);
            const double dist = std::hypot(double(here[0]) - door[0], double(here[1]) - door[1]);
            if (dist > 1.15) {
                if (S.clock >= s.by) {
                    show("Your partner couldn't reach the passenger door");
                    return end_seating("couldn't reach passenger door");
                }
                if (S.clock >= s.next) {
                    s.next = S.clock + ASK_AGAIN;
                    walk_to_pside(my_ped, partner, s.vehicle);
                }
                return;
            }
            call("TASK::CLEAR_PED_TASKS", "h,b,b->", {partner, true, false});
            call("PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS", "h,b->", {partner, true});
            s.car_blocked = true;
            call("TASK::TASK_ACHIEVE_HEADING", "h,f32,i32->", {partner, pside_heading(s.vehicle), 750});
            const bool key_cloner = call("VEHICLE::_SUPPORTS_VEHICLE_KEYS", "h->b", {s.vehicle}).yes();
            s.car_ordered = true, s.car_ordered_at = S.clock, s.car_key_cloner = key_cloner;
            s.car_action = start_car_unlock(s.vehicle, key_cloner);
            if (s.car_action == NO_ACTION) {
                show("Car is locked");
                return end_seating("car unlock prompt failed", 1);
            }
            if (key_cloner)
                s.car_item = start_keycloner_action(partner, s.vehicle);
            else {
                clear_partner_phone(partner);
                attach_slimjim_prop(partner, s);
            }
            return;
        }
        if (!s.car_key_cloner) {
            if (call("MOBILE::_IS_PED_MOBILE_PHONE_ACTIVE", "h->b", {partner}).yes()) {
                call("MOBILE::_DESTROY_MOBILE_PHONE_FOR_PED", "h,b,b->", {partner, true, true});
                call("TASK::CLEAR_PED_SECONDARY_TASK", "h->", {partner});
            }
            attach_slimjim_prop(partner, s);
        }
        // Keep partner oriented into the passenger door playing the unlock animation (never sideways or wandering off).
        if (s.car_item == -1 && !s.car_anim && S.clock - s.car_ordered_at >= 0.55) {
            if (call("STREAMING::HAS_ANIM_DICT_LOADED", "u32->b", {SLIMJIM_DICT}).yes()) {
                call("ENTITY::SET_ENTITY_HEADING", "h,f32->", {partner, pside_heading(s.vehicle)});
                play_slimjim_anim(partner);
                s.car_anim = true;
                say("seat: slim jim animation started");
            } else if (S.clock >= s.next) {
                s.next = S.clock + 1.0;
                call("TASK::TASK_STAND_STILL", "h,i32->", {partner, -1});
            }
        }
        const u64 act = action_at(s.car_action);
        if (act == 0) {
            s.car_action = NO_ACTION;
            say("seat: car unlock prompt ended without unlocking, car stays locked");
            return end_seating("car still locked", 1);
        }
        u8 done = 0;
        u32 state = 0, verdict = 0;
        peek(act + 0xB00, &done, 1);
        peek(act + 0x9D8, &state, 4);
        peek(act + 0x70, &verdict, 4);
        if (verdict != s.car_verdict || state != s.car_state) {
            s.car_verdict = verdict, s.car_state = state;
            say(fmt("seat: car unlock prompt state %u, verdict %u, done %u", state, verdict, static_cast<unsigned>(done)));
        }
        if (done != 0) {
            const bool cancelled = (state & ~1u) == 4; // 0x36F4A70: 4 or 5 = cancelled/failed
            drop_car_unlock(s.car_action, my_ped);
            stop_car_work(partner, s);
            if (cancelled) {
                say(fmt("seat: car unlock left (state %u), car stays locked", state));
                return end_seating("unlock left", 1);
            }
            unlock_car_full(s.vehicle);
            say(fmt("seat: car unlock finished (state %u), unlocked (lock %d, key locked %s), getting in", state,
                call("VEHICLE::GET_VEHICLE_DOOR_LOCK_STATUS", "h->i32", {s.vehicle}).i(), tf(call("VEHICLE::_VEHICLE_IS_KEY_LOCKED", "h->b", {s.vehicle}).yes())));
            s.enter_at = S.clock + 0.35;
            return;
        }
        return;
    }
    const bool in = sits_in(partner, s.vehicle);
    const int seat = in ? seat_of(partner) : -3;
    if (s.sat != NEVER) {
        // Far from you the game sends them on their way again, a second or so after they sat down (1.8.6). So there they are told
        // to sit still over and over, and if they got out all the same, to get back in. Not when you want something else of them,
        // and not in a fight.
        const double far = apart(my_ped, partner);
        const bool hold = far > FAR_OFF && s.other == NEVER && !call("PED::IS_PED_IN_COMBAT", "h,h->b", {partner, Handle{}}).yes();
        if (seat == FRONT && hold)
            call("TASK::TASK_STAND_STILL", "h,i32->", {partner, -1});
        if (seat != FRONT && !in && hold && s.back < 3) {
            say(fmt("seat: your partner got out after %.1f seconds, %.0f m from you, back in", S.clock - s.sat, far));
            s.back++, s.apart = true, s.sat = NEVER, s.shuffle = false, s.next = S.clock, s.by = S.clock + get_in_time(partner, s.vehicle) / 1000.0;
            leave_group(my_ped, partner);
            return;
        }
        if (seat != FRONT)
            return end_seating(fmt("your partner %s after %.1f seconds", in ? fmt("moved to seat %d", seat).c_str() : "got out", S.clock - s.sat), 2);
        if (s.other != NEVER && S.clock >= s.other)
            return end_seating("you ordered something else");
        return;
    }
    if (seat == FRONT) {
        s.sat = S.clock;
        if (s.shuffle)
            S.moved_over = s.vehicle;
        say(fmt("seat: your partner sits in the passenger seat after %.1f seconds, asked %d times", S.clock - s.from, s.asked));
        call("TASK::TASK_STAND_STILL", "h,i32->", {partner, -1});
        return;
    }
    if (s.other != NEVER)
        return end_seating("you ordered something else", 2);
    const bool taken = !call("VEHICLE::IS_VEHICLE_SEAT_FREE", "h,i32->b", {s.vehicle, FRONT}).yes();
    const bool going = call("AITRANSPORT::IS_PED_ENTERING_TRANSPORT", "h,h,b->b", {partner, s.vehicle, false}).yes();
    if (S.clock >= s.by || (taken && !going && S.clock >= s.next)) {
        show("Your partner couldn't get into the passenger seat");
        end_seating(fmt("not done after %.0f seconds, seat %s, asked %d times", S.clock - s.from, taken ? "taken" : "free", s.asked));
    } else if (!s.shuffle && !in && !going && S.clock >= s.next) {
        s.next = S.clock + ASK_AGAIN;
        s.asked++;
        call("TASK::CLEAR_PED_TASKS", "h,b,b->", {partner, true, false});
        send_in(my_ped, partner, s.vehicle);
    }
}

// "You drive" after they moved over. For the game that order still runs, so asking for it again does nothing. They go back to
// the wheel and wait there, and the order goes on where it was.
static void back_to_wheel(bool chosen)
{
    if (!S.moved_over.valid())
        return;
    const Handle my_ped = player_ped(), partner = partner_now();
    const bool there = exists(S.moved_over) && alive(partner) && sits_in(partner, S.moved_over);
    const int seat = there ? seat_of(partner) : -3;
    if (!there || host::mission() || swapping() || in_vehicle(my_ped)) {
        S.moved_over = Handle{}, S.wheel_by = NEVER;
        return;
    }
    if (seat == WHEEL) {
        say("seat: your partner is back at the wheel");
        call("TASK::TASK_STAND_STILL", "h,i32->", {partner, -1});
        S.moved_over = Handle{}, S.wheel_by = NEVER;
    } else if (chosen && S.wheel_by == NEVER) {
        if (!call("VEHICLE::IS_VEHICLE_SEAT_FREE", "h,i32->b", {S.moved_over, WHEEL}).yes())
            return;
        say("seat: back to the wheel");
        S.seating.reset();
        S.mend_at = NEVER; // the game has them follow you again when the order ends
        S.wheel_by = S.clock + 6;
        talk(my_ped, partner, DRIVE, DRIVE);
        call("TASK::TASK_SHUFFLE_TO_NEXT_VEHICLE_SEAT", "h,h,i32->", {partner, S.moved_over, WHEEL});
    } else if (S.wheel_by != NEVER && S.clock > S.wheel_by) {
        say(fmt("seat: they didn't get back to the wheel, seat %d", seat));
        S.wheel_by = NEVER;
    }
}

static void offer_drive(Handle my_ped)
{
    if (!S.menu_open || S.crims || !S.moved_over.valid() || S.drive_prompt != 0 || S.clock - S.menu_at < 0.25)
        return;
    const bool has = find_prompt(CROSS_PROMPT) != 0;
    say(fmt("seat: \"You drive\" is %s", has ? "in the menu" : "not in the menu, the mod adds it"));
    if (has) {
        S.drive_prompt = -1;
        return;
    }
    S.drive_prompt = new_prompt(CROSS_PROMPT, my_ped);
    if (S.drive_prompt != 0)
        dress_prompt(S.drive_prompt, "YOU DRIVE");
    else
        S.drive_prompt = -1;
}

// Is your partner's menu open?
static void sync_menu()
{
    S.part = "menu";
    const bool right = button_down("DPAD_RIGHT"), was = S.menu_open;
    S.menu_opened = false;
    if (!right)
        S.right_from = NEVER;
    else if (S.right_from == NEVER)
        S.right_from = S.clock;
    if (S.broken["menu"] || !((S.on["seat"] && !S.broken["seat"]) || (S.on["rob"] && !S.broken["rob"]) || (S.on["secure"] && !S.broken["secure"]))) {
        S.menu_open = false;
        return;
    }
    const bool effect = call("GRAPHICS::_IS_ANIMPOSTFX_STACKHASH_PLAYING", "u32->b", {MENU_OPEN[0]}).yes() || call("GRAPHICS::_IS_ANIMPOSTFX_STACKHASH_PLAYING", "u32->b", {MENU_OPEN[1]}).yes();
    // On a controller it is open for as long as you hold the button: the effect may end before that, or fade after it.
    if (right)
        S.right_at = S.clock;
    S.menu_open = right ? was || effect : S.clock - S.right_at > 1 && effect;
    if (right && !S.menu_open && S.clock - S.right_from > 1)
        status("seat menu", "D-pad right held for a second, but the menu's screen effect is not there");
    if (S.menu_open && !was) {
        S.menu_opened = true, S.menu_at = S.clock;
        status("seat menu", "open");
    }
}

static void sync_seat()
{
    S.part = "seat";
    const bool l2 = is_down(SEAT), pressed = l2 && !S.l2_down;
    S.l2_down = l2;
    if (S.broken["seat"]) {
        S.rows.erase(SEAT), S.seating.reset();
        return;
    }
    if (!S.on["seat"]) {
        remove_prompt();
        if (S.seating)
            end_seating("switched off");
        mend();
        return;
    }
    if (S.menu_opened) {
        const bool off = host::mission() || in_cutscene() || swapping() || !who(player_is());
        const Handle my_ped = player_ped(), partner = partner_now();
        const bool waiting = in_vehicle(partner) && seat_of(partner) != WHEEL;
        const bool unlocking = S.seating && S.seating->unlocking;
        std::string why;
        if (off)
            why = "not in missions and cutscenes";
        else if (!exists(my_ped) || partner == my_ped || !alive(partner))
            why = "your partner is not here";
        else if (in_vehicle(my_ped))
            why = "you are in a vehicle, the game has an order for that";
        else if (l2)
            why = "its button was already down";
        else if (!waiting && !unlocking && !exists(seat_vehicle(my_ped, partner)))
            why = "the vehicle you used last is gone or too far away, and there is none near you";
        if (why.empty())
            S.rows[SEAT] = unlocking ? "CANCEL UNLOCK" : waiting ? "GET OUT" : in_vehicle(partner) ? "MOVE OVER" : "PASSENGER SEAT";
        status("seat", why.empty() ? "offered" : "not offered: " + why);
    } else if (S.menu_open && S.made.count(SEAT) && !S.secure_page) { // that page borrows the button
        const Handle my_ped = player_ped(), partner = partner_now();
        if (pressed) {
            say("seat: ordered from the menu");
            remove_prompt();
            S.last_status.erase("seat");
            if (S.robbing)
                end_robbing("another order", false);
            if (S.securing)
                end_securing("another order", false);
            if (exists(my_ped) && exists(partner))
                order_seat(my_ped, partner);
        }
    } else if (!S.menu_open && (S.rows.count(SEAT) || S.drive_prompt != 0)) {
        remove_prompt();
        S.last_status.erase("seat");
    }
    const bool cross = host::pad_down("A"), chosen = S.menu_open && !S.crims && cross && !S.cross_down;
    S.cross_down = cross;
    back_to_wheel(chosen);
    offer_drive(player_ped());
    if (S.menu_open && S.drive_prompt > 0 && !S.crims)
        place_prompt();
    if (debugging() && S.menu_open && S.clock - S.menu_at > 0.6 && S.rows_at != S.menu_at) {
        S.rows_at = S.menu_at;
        note_rows(player_ped(), partner_now());
    }
    // Another order from the menu: the game sees to that one. If nothing comes of it, they follow you again.
    bool other = false;
    for (const char* button : {"A", "B", "X", "Y", "LB"})
        other = other || host::pad_down(button);
    if (S.menu_open && !S.crims && other && !S.other_down && S.seating && S.seating->other == NEVER) {
        S.seating->other = S.clock + (S.seating->sat != NEVER ? 3 : 0);
        say("seat: another button in the menu");
    }
    S.other_down = other;
    // Cancel an in-progress car unlock immediately if the player presses Triangle, starts entering the locked car, or walks away.
    // Also clear any queued enter-vehicle task on that car for 0.5 s so the main character never gets stuck in an enter-car loop.
    if (S.unlock_clear_until != NEVER) {
        const Handle my_ped = player_ped();
        if (S.clock > S.unlock_clear_until || !alive(my_ped) || !exists(S.unlock_clear_veh)) {
            S.unlock_clear_until = NEVER, S.unlock_clear_veh = Handle{};
        } else if (call("AITRANSPORT::IS_PED_ENTERING_TRANSPORT", "h,h,b->b", {my_ped, S.unlock_clear_veh, false}).yes()) {
            call("TASK::CLEAR_PED_TASKS", "h,b,b->", {my_ped, true, false});
            S.unlock_clear_until = NEVER, S.unlock_clear_veh = Handle{};
        }
    }
    if (S.seating && S.seating->unlocking && S.seating->enter_at == NEVER) {
        const Handle my_ped = player_ped();
        const bool tri = !S.menu_open && (host::pad_down("TRIANGLE") || game_sees("TRIANGLE") != nullptr);
        const bool tri_pressed = tri && !S.tri_unlock_down && S.clock - S.seating->from > 0.35;
        S.tri_unlock_down = tri;
        const bool entering = alive(my_ped) && exists(S.seating->vehicle)
            && call("AITRANSPORT::IS_PED_ENTERING_TRANSPORT", "h,h,b->b", {my_ped, S.seating->vehicle, false}).yes();
        const bool too_far = S.seating->car_ordered && alive(my_ped) && exists(S.seating->vehicle)
            && apart(my_ped, S.seating->vehicle) > 15.0;
        // Not when it is open already: a finished key clone has you get in at once, before follow_seating has looked at the prompt again.
        if ((tri_pressed || entering || too_far) && car_locked(S.seating->vehicle)) {
            const Handle veh = S.seating->vehicle;
            const bool near_veh = alive(my_ped) && exists(veh) && apart(my_ped, veh) < 6.0;
            end_seating(entering ? "you tried to enter the car" : tri_pressed ? "you pressed Triangle" : "you walked away", 0);
            if ((entering || (tri_pressed && near_veh)) && alive(my_ped)) {
                call("TASK::CLEAR_PED_TASKS", "h,b,b->", {my_ped, true, false});
                S.unlock_clear_until = S.clock + 0.5, S.unlock_clear_veh = veh;
            }
            show("Unlock cancelled");
        }
    } else {
        S.tri_unlock_down = false;
    }
    if (S.seating && S.clock >= S.next_seating) {
        S.next_seating = S.clock + 0.25;
        if (host::mission() || swapping())
            end_seating(host::mission() ? "a mission" : "you switch characters", 3);
        else
            follow_seating(player_ped(), partner_now());
    }
    answer();
    mend();
}

// rob the place ---------------------------------------------------------------------------------

// A store has a list of what can be robbed in it, by kind. The game has a task that empties one of them for characters it plays:
// the robbers of the mall mission get it for one display case after the other (DirtRacerMallRobbery). In free roam your partner only threatens people (story, PartnerRoam.Behaviours.Robbery), so this gives them that
// task, for the nearest thing with something in it, until there is none.
// What your partner says when they take up their place in a robbery you do (story f_34f4b0), here from you.
constexpr u32 WATCHING = 244818323;
constexpr int TILL = 2, CASE = 11;
constexpr int BIG_TILL = 2000; // those of banks and places that lend money have 7000 to 18000 each, any other at most 1300 (survey of 26 December): marked bills
constexpr u32 TILL_INFO = 0x4DA0B18B, CASE_INFO = 0x9B9CF860; // RobberyTillInfo, RobberyCabinetInfo
constexpr u32 STUFF = 0x69; // the script task
constexpr double SITE_NEAR = 25, ROB_AWAY = 60; // metres: from a store, between the two of you
constexpr double ROB_STARTS = 0.8, ROB_STUCK = 12; // seconds until a task has to run, and without getting anything
constexpr u32 SMASHED = 0xA7DAF862; // what a display case is told when its glass goes (0x2DDE400)
constexpr double GLASS_AFTER = 0.25; // seconds into a grab
constexpr double ROB_IDLE = 3; // seconds of standing there with nothing happening
constexpr int ROB_VISITS = 3;
constexpr double REACH = 2.2; // metres: from this close they are put on the place for a case
constexpr double TASK_REACH = 4.5, NEAR_CASE = 3.2; // metres: from where the game's task works, and how close they walk
using Thing = std::pair<int, int>;

static std::string thing_name(const Thing& t) { return fmt("%s %d", t.first == TILL ? "till" : "case", t.second); }

// How much is left in it, 0 when it is empty or can't be read. The game fills in a script object: a pointer to its type, then the
// values. Of the type it only reads the name (0x190FD20).
static int left_in(u32 site, const Thing& t, Buf<0x60>* all = nullptr)
{
    Buf<0x20> type;
    Buf<0x60> info;
    type.set(0x18, static_cast<int>(t.first == TILL ? TILL_INFO : CASE_INFO));
    const u64 at = reinterpret_cast<uintptr_t>(type.d);
    std::memcpy(info.d, &at, 8);
    if (!call("SCRIPT::_GET_FIXTURE_ROBBERY_INFO", "u32,i32,buf->b", {site, t.second, info}).yes())
        return 0;
    if (all)
        *all = info;
    return std::max(0, info.i(t.first == TILL ? 0xC : 0x10));
}

static std::vector<Thing> things_left(u32 site)
{
    std::vector<Thing> list;
    const bool cases = call("SCRIPT::_GET_ENTITY_FIXTURE_TYPE_COUNT", "u32,i32->i32", {site, CASE}).i() > 0;
    for (int kind : {CASE, TILL}) {
        const int many = std::min(call("SCRIPT::_GET_ENTITY_FIXTURE_TYPE_COUNT", "u32,i32->i32", {site, kind}).i(), 64);
        for (int i = 0; i < many; i++)
            if (const int left = left_in(site, {kind, i}); left > 0 && (kind == CASE || !cases || left >= BIG_TILL)) // where there are cases a small till is a waste of time
                list.push_back({kind, i});
    }
    return list;
}

static bool is_down(Handle someone);
static std::string who_is_it(Handle someone);

// Someone on their feet at a till.
static std::optional<Handle> at_the_till(Handle my_ped, Handle partner, u32 site, const Thing& t)
{
    Buf<0x60> spot;
    if (!call("SCRIPT::_GET_ENTITY_FIXTURE_TRANSFORM", "u32,i32,i32,h,buf->b", {site, t.first, t.second, Handle{}, spot}).yes())
        return std::nullopt;
    float at[3];
    std::memcpy(at, spot.d + 8, 12);
    for (const Handle& someone : things_near(partner, 40, 1)) {
        if (someone == my_ped || someone == partner || !alive(someone) || !call("PED::IS_PED_HUMAN", "h->b", {someone}).yes() || call("PED::IS_PED_INCAPACITATED", "h->b", {someone}).yes() || call("PED::IS_PED_FATALLY_INJURED", "h->b", {someone}).yes())
            continue;
        const Ret here = call("ENTITY::GET_ENTITY_COORDS", "h,b->v3", {someone, true});
        float a[4];
        std::memcpy(a, here.r, 16);
        if (std::hypot(double(a[0]) - at[0], double(a[1]) - at[1]) < 1.6 && std::abs(double(a[2]) - at[2]) < 2) {
            if (!is_down(someone))
                return someone;
            if (S.robbing && S.robbing->lain.insert(t.second).second)
                say(fmt("rob: %s: someone lies wounded at it, that is no reason to leave it", thing_name(t).c_str()) + who_is_it(someone));
        }
    }
    return std::nullopt;
}

static double way_to(Handle ped, u32 site, const Thing& t)
{
    Buf<0x60> spot;
    const Ret here = call("ENTITY::GET_ENTITY_COORDS", "h,b->v3", {ped, true});
    if (!here.ok || !call("SCRIPT::_GET_ENTITY_FIXTURE_TRANSFORM", "u32,i32,i32,h,buf->b", {site, t.first, t.second, Handle{}, spot}).yes())
        return 1000;
    float a[4], b[4];
    std::memcpy(a, here.r, 16);
    std::memcpy(b, spot.d + 8, 16);
    return std::sqrt(std::pow(double(a[0]) - b[0], 2) + std::pow(double(a[1]) - b[1], 2) + std::pow(double(a[2]) - b[2], 2));
}

static u32 store_here(Handle my_ped)
{
    const Ret here = call("ENTITY::GET_ENTITY_COORDS", "h,b->v3", {my_ped, true});
    return here.ok ? static_cast<u32>(call("SCRIPT::_GET_NEAREST_ROBBERY_SITE", "v3,f32,b,b->u32", {here.h(), SITE_NEAR, false, false}).i()) : 0;
}

static bool robs_now(Handle partner) { return under_way(call("TASK::GET_SCRIPT_TASK_STATUS", "h,u32,b->i32", {partner, STUFF, false})); }

// What is on their back, as the game has it: the bag they make themselves can't be read as the player's are.
static std::string on_them(Handle partner)
{
    const Handle entity = call("ENTITY::_GET_ENTITY_ATTACHED_AT_SLOT", "h,u32->h", {partner, DUFFLE_BACK}).h();
    if (!exists(entity))
        return " (nothing on their back)";
    Buf<16> inventory;
    Guid guid;
    call("ENTITY::_GET_INFO_FOR_ITEM_ON_ENTITY", "h,buf,buf->", {entity, inventory, guid});
    return fmt(" (back: kind %s, item %s in %d, own inventory %d, %s)", call("ENTITY::_GET_CARRIABLE_ENTITY_CARRY_TYPE", "h->i32", {entity}).text().c_str(), guid.empty() ? "none" : "known", inventory.i(0),
        call("INVENTORY::_INVENTORY_GET_INVENTORY_ID_FROM_OBJECT", "h->i32", {entity}).i(-1), call("INVENTORY::_INVENTORY_CAN_OBJECT_HAVE_INVENTORY", "h->b", {entity}).yes() ? "can have one" : "can't have one");
}

// A display case is a list of objects. When you grab, the game adds the others there to the one you aim at, takes the nearest of them
// up to a limit the grab has, and empties them all in one go (0x2FB9A60, for any character). For your partner it adds none, so they
// take one at a time. This adds them, with the game's own function: a third of what the case had, the nearest first.
constexpr u64 PED_OF = 0x526E340, PARTS_OF = 0x4DA10F0, TASK_OF = 0x4F3EA40, GRAB_OF = 0x1778ED0, AIM_OF = 0x134D000, THING_AT = 0x17AC740, LOOT_OF = 0x4DD11E0, ADD_LOOT = 0x2FAE020,
              KIND_OF = 0x4FA4E80, TAKE_LOOT = 0x2FB9A60, POOLS = 0xABBE7C0, WALKS_TO = 0x344A070, ITEM_OF = 0x312470, LOOT_NOTE = 0x50DA490, CASE_OF = 0x3446EA0;
constexpr struct { u64 at; const char* bytes; } LOOT_CODE[] = {
    {PED_OF, "564883ec20e8868f1cfb4885c0741e4889c6488b00ba"}, {PARTS_OF, "89c82500003e003d00000600753a81e1ffff01000faf"}, {TASK_OF, "448b41104183f8ff0f851200000031c0c3"},
    {GRAB_OF, "31c0f6c120754481faffff0100743c488b0dfa102308"}, {AIM_OF, "4883c130b201e9d575c503"}, {THING_AT, "41565657534883ec38c4c1796f014489c689d789cbc4"},
    {LOOT_OF, "89c82500003e003d00000800753a81e1ffff01000faf"}, {ADD_LOOT, "4157415641554154565755534883ec28448844242348"}, {KIND_OF, "b811050000488d1524a5c105c4e278f7c14c69c03802"},
    {WALKS_TO, "415741565657534883ec704c89c74889d64889cbe817"}, {ITEM_OF, "41574156565755534883ec384889ce4885d20f846101"},
    {LOOT_NOTE, "b811050000488d15144fae05c4e278f7c14c69c038"}, {CASE_OF, "4881c1a0010000e9f43a11fd"}, {0x40B93C0, "8b4114a840751a4883b95010000000740c8a816c10"},
};
constexpr u32 LOOTING = 0x16B, GRAB = 0xD; // tasks: emptying a thing, and somewhere below it one grab
constexpr int MOST_LOOT = 64;
constexpr u32 NEW_BAG = 0x20; // in the note of a piece of loot

// The bag the game gives a character it plays while they loot: a thing of its own on their back. With it they can't take one from you.
static std::optional<Handle> show_bag(Handle ped)
{
    const Handle entity = call("ENTITY::_GET_ENTITY_ATTACHED_AT_SLOT", "h,u32->h", {ped, DUFFLE_BACK}).h();
    if (!exists(entity) || call("ENTITY::_GET_CARRIABLE_ENTITY_CARRY_TYPE", "h->i32", {entity}).i() != STASH_BAG)
        return std::nullopt;
    Buf<16> inventory;
    Guid guid;
    const Ret asked = call("ENTITY::_GET_INFO_FOR_ITEM_ON_ENTITY", "h,buf,buf->", {entity, inventory, guid});
    return asked.ok && guid.empty() ? std::optional<Handle>(entity) : std::nullopt;
}

static void drop_side();
static void lower_limits()
{
    for (const auto& limit : S.limits)
        if (u32 now = 0; peek(limit.at, &now, limit.size) && now == limit.is)
            host::write(limit.at, &limit.was, limit.size);
    S.limits.clear();
}

static void raise_limit(u64 at, size_t size, u32 to)
{
    u32 was = 0;
    if (peek(at, &was, size) && was != 0 && was < to && host::write(at, &to, size))
        S.limits.push_back({at, was, to, size});
}

// The one down at a bench and the one straight ahead. Others the game picks by itself for a bench (C999D684) went past the glass 8 times
// of 9 where these hit it 10 of 11 (seen in game, with the player's gun out).
// Where they stand right at the glass, 0.4 m from it, or it is only a little higher than their hips, the third: 9 of 10.
constexpr u32 BENCH_SWING = 0x6247D819, WALL_SWING = 0xA7A3E407, CLOSE_SWING = 0xCB1EB521;

// A till has a list as well, an entry of 0x28 for each bundle: which object it is, and whether it is still in there (below 3, as the game
// counts them in 0x1857C80). Half of what was in it goes with one grab. The rest of them only comes along when the kind of grab has the mark
// for several (TAKE_LOOT asks for it), so it gets that for this grab. Puts what is taken in `takes`, and says how it went.
static std::string more_of_till(u64 grab, u64 aim, std::vector<u32>& takes)
{
    constexpr u64 SEVERAL_OF = 0x134D010, OBJECTS = 0xABBE2E8;
    constexpr u32 SEVERAL = 0x20;
    Robbing& r = *S.robbing;
    const auto run = [](u64 at, u64 a, u64 b = 0, u64 c = 0, u64 d = 0) { return host::run(S.image + at, a, b, c, d); };
    if (!host::starts(S.image + SEVERAL_OF, "564883ec204885c97417488b014889ceff502883f803"))
        return "one: other code";
    alignas(16) const Handle no_one{};
    const u64 store = run(THING_AT, r.site, TILL, static_cast<u64>(r.now->second), reinterpret_cast<uintptr_t>(&no_one));
    u32 many = 0, size = 0, mask = 0, type = 32;
    u64 pool = 0, first = 0, notes = 0;
    if (store == 0 || !peek(store + 0xE4, &many, 4) || many == 0 || many > MOST_LOOT)
        return fmt("one: %u in the list", many);
    if (!peek(S.image + OBJECTS, &pool, 8) || !peek(pool, &first, 8) || !peek(pool + 8, &size, 4) || !peek(pool + 0x28, &notes, 8) || !peek(pool + 0x30, &mask, 4))
        return "one: no objects";
    for (u32 t = 0; t < 32 && type == 32; t++)
        if (u64 one = 0; peek(S.image + POOLS + u64(t) * 8, &one, 8) && one == pool)
            type = t;
    if (type == 32)
        return "one: objects of no known kind";
    struct Piece { u32 handle, item; };
    std::vector<Piece> pieces;
    bool found = false;
    for (u32 i = 0; i < many; i++) {
        u32 h = 0, state = 0, note = 0, own = 0;
        if (!peek(store + 0xE8 + u64(i) * 0x28, &h, 4) || !peek(store + 0xF4 + u64(i) * 0x28, &state, 4) || state >= 3 || (h & 0x1FFFF) == 0x1FFFF)
            continue;
        const u32 index = h & 0x1FFFF, age = (h >> 17) & 0x3FF;
        const u64 object = first + u64(index) * size;
        if (!peek(notes + u64(index) * 4, &note, 4) || ((note >> 17) & 0x3FF) != age || (note & mask) != mask)
            continue; // no longer there
        if (object == aim) {
            found = true;
        } else if (peek(object + 0x9C, &own, 4) && run(LOOT_OF, own) != 0) {
            alignas(16) u32 item[4] = {};
            run(ITEM_OF, reinterpret_cast<uintptr_t>(item), object, 0, 1);
            pieces.push_back({index | type << 17 | age << 22, item[0]});
        }
    }
    if (!found)
        return fmt("one: it is not among the %u in the list", many);
    if (r.in_till == 0)
        r.in_till = static_cast<int>(pieces.size()) + 1;
    const u32 more = static_cast<u32>(std::min<size_t>(pieces.size(), static_cast<size_t>((r.in_till + 1) / 2 - 1)));
    if (more == 0)
        return fmt("one: half of %d", r.in_till);
    u32 had = 0, has = 0, limit = 0, own = 0, model = 0, mark = 0;
    u64 how = 0;
    if (!peek(grab + 0x230C, &had, 4) || !peek(grab + 0x2298, &how, 8))
        return "one: nothing known about the grab";
    if (how == 0) { // a new grab has nothing there yet (seen in game, every time): the game fills it in later (0x194AE00)
        r.unknown = S.clock;
        return "one so far: nothing known about the grab yet";
    }
    r.how = how;
    peek(how + 0x16C, &limit, 4);
    const u64 kind = run(SEVERAL_OF, how);
    if (kind == 0 || !peek(kind + 0x3B4, &mark, 1))
        return "one: a kind of grab without the mark";
    const u64 about = peek(aim + 0x9C, &model, 4) ? run(KIND_OF, model) : 0;
    if (about != 0)
        peek(about + 0x320, &own, 1);
    if (had < more) {
        alignas(16) u32 loot[2 + MOST_LOOT] = {MOST_LOOT, more};
        for (u32 i = 0; i < more; i++)
            loot[2 + i] = pieces[i].handle;
        if (static_cast<int>(limit) > 0)
            raise_limit(how + 0x16C, 4, more + 1);
        if (about != 0)
            raise_limit(about + 0x320, 1, more + 1);
        if (const u32 with = mark | SEVERAL; with != mark) {
            if (!host::write(kind + 0x3B4, &with, 1))
                return "one: no mark for several, and it can't be set";
            S.limits.push_back({kind + 0x3B4, mark, with, 1});
        }
        run(ADD_LOOT, grab, reinterpret_cast<uintptr_t>(loot), 0);
    }
    peek(grab + 0x230C, &has, 4);
    for (u32 i = 0; i < more; i++)
        takes.push_back(pieces[i].item);
    return fmt("%u of %d: it had %u more, now %u, limits %d and %u, the mark for several: %s", more + 1, r.in_till, had, has, static_cast<int>(limit), own, mark & SEVERAL ? "yes" : "set for this grab");
}

static void sweep(Handle partner)
{
    Robbing& r = *S.robbing;
    if (!r.now || image_base() == 0) {
        lower_limits();
        return;
    }
    const bool till = r.now->first == TILL;
    for (const auto& code : LOOT_CODE)
        if (!host::starts(S.image + code.at, code.bytes))
            return status("rob grab", fmt("one at a time: other code at %X", static_cast<u32>(code.at)));
    const auto run = [](u64 at, u64 a, u64 b = 0, u64 c = 0, u64 d = 0) { return host::run(S.image + at, a, b, c, d); };
    struct Lock {
        Lock() { host::run(S.image + ENTER_LOCK, S.image + LOCK); }
        ~Lock() { host::run(S.image + LEAVE_LOCK, S.image + LOCK); }
    } lock;
    // your partner > their tasks > what they are grabbing
    alignas(16) Handle handle = partner;
    const u64 ped = run(PED_OF, reinterpret_cast<uintptr_t>(&handle));
    u32 id = 0, which = 0;
    u64 tasks = 0, from = 0, kind = 0, trim = 0;
    if (ped == 0 || !peek(ped + 0x9C, &id, 4))
        return;
    const u64 parts = run(PARTS_OF, id);
    if (parts == 0 || !peek(parts + 0x650, &tasks, 8) || tasks == 0)
        return;
    const u64 looting = run(TASK_OF, tasks, LOOTING);
    std::vector<u64> below = {run(TASK_OF, tasks, GRAB), looting};
    // How far the game's task is, where it sends them, and the glass of the case.
    r.step = -1, r.spot.reset(), r.whole = r.intact = false;
    alignas(16) const Handle no_one{};
    const u64 case_at = till ? 0 : run(THING_AT, r.site, CASE, static_cast<u64>(r.now->second), reinterpret_cast<uintptr_t>(&no_one));
    if (u32 glass = 0, ways_in = 0; case_at != 0 && peek(case_at + 0xC0, &glass, 4) && peek(case_at + 0xCC, &ways_in, 4))
        r.whole = glass == 0 && ways_in != 0, r.intact = glass == 0; // as the task asks (0x2DDF0F0): without a way in it just reaches through the glass
    // Right after the order the task of the case before can still be there, until their hands are free.
    r.ours = looting != 0 && (case_at == 0 || run(CASE_OF, looting) == case_at || S.clock - r.since > 2);
    if (r.ours && r.got == NEVER)
        r.got = S.clock;
    if (u32 type = 0; r.ours && peek(looting + 0xD0, &type, 4)) {
        r.step = (type >> 18) & 0x7F;
        if (r.step >= 1 && r.step <= 5) {
            alignas(16) std::array<float, 4> to{}, look{};
            run(WALKS_TO, looting, reinterpret_cast<uintptr_t>(to.data()), reinterpret_cast<uintptr_t>(look.data()));
            if (to[0] != 0 || to[1] != 0)
                r.spot = to, r.stand = std::hypot(double(to[0]) - r.case_at[0], double(to[1]) - r.case_at[1]);
        }
    }
    r.swing = r.up < 0 ? BENCH_SWING : r.up > 0.6 && r.stand > 0.7 ? WALL_SWING : CLOSE_SWING;
    host::swings_for(ped, r.swing);
    // Each piece of loot near you carries a note on what grabbing it means, worked out from YOUR bag (shared f_6b616e): 1 is "fits",
    // 33 is "full, take out a new bag". Whoever grabs it does what it says (0x40B93C0). So with your bag full your partner changed
    // theirs at every such piece, however empty. For the case they are at, that part of the note goes.
    if (case_at != 0 && (r.loot_of != *r.now || S.clock >= r.next_loot)) { // finding them is slow, looking at them is not
        r.loot_of = *r.now, r.next_loot = S.clock + 1;
        r.loot.clear();
        u32 many = 0;
        u64 list = 0;
        if (peek(case_at + 0x11C, &many, 4) && many <= 256 && peek(case_at + 0x120, &list, 8))
            for (u32 i = 0; i < many; i++) {
                u64 piece = 0, pool = 0, first = 0;
                u32 size = 0, own = 0;
                Buf<0x20> p;
                if (!peek(list + u64(i) * 8, &piece, 8) || !peek(piece, p.d, 0x20) || (p.u(0x10) & 0x1FFFF) == 0x1FFFF)
                    continue;
                const u32 h = p.u(0x10);
                if (!peek(S.image + POOLS + u64((h >> 17) & 0x1F) * 8, &pool, 8) || !peek(pool, &first, 8) || !peek(pool + 8, &size, 4) || !peek(first + u64(h & 0x1FFFF) * size + 0x9C, &own, 4))
                    continue;
                if (const u64 loot = run(LOOT_NOTE, own); loot != 0) // also one without a note: that can still come
                    r.loot.push_back(loot);
            }
    }
    if (case_at != 0) { // every time: ten times a second was not enough, two got through
        int put_right = 0;
        for (u64 loot : r.loot) {
            u32 note = 0;
            if (!peek(loot + 0x106C, &note, 4) || ((note & NEW_BAG) != 0) == (r.swapping != NEVER))
                continue;
            note ^= NEW_BAG;
            put_right += host::write(loot + 0x106C, &note, 4) && r.swapping == NEVER ? 1 : 0;
        }
        if (put_right != 0 && r.noted.insert(*r.now).second)
            say(fmt("rob: %s: %d pieces said to take a new bag, because yours is full. Not for your partner", thing_name(*r.now).c_str(), put_right));
        r.notes += put_right;
    }
    std::string way;
    u64 task = 0;
    for (size_t i = 0; i < below.size() && below.size() < 32 && task == 0; i++) { // as the game goes through them (0x34498D0)
        u32 type = 0;
        int children = 0;
        if (below[i] == 0 || !peek(below[i] + 0xD0, &type, 4) || !peek(below[i] + 0x68, &children, 4))
            continue;
        way += fmt(" %X", type & 0x7FF);
        if ((type & 0x7FF) == GRAB)
            task = below[i];
        for (int c = 0; c < std::min(children, 4); c++)
            if (u64 child = 0; peek(below[i] + 0x20 + u64(c) * 8, &child, 8))
                below.push_back(child);
    }
    r.way = way;
    const u64 grab = task != 0 && peek(task + 0x158, &from, 8) && peek(task + 0x3A4, &which, 4) ? run(GRAB_OF, from, which) : 0;
    if (grab == 0 || !peek(grab, &kind, 8) || !peek(kind + 0x170, &trim, 8) || trim != S.image + TAKE_LOOT) { // only the kind that takes loot
        if (r.ways.insert(way + (grab ? "?" : "")).second && r.ways.size() < 12)
            say(fmt("rob: no grab there, tasks:%s%s", way.c_str(), grab ? fmt(", another kind: %llX", static_cast<unsigned long long>(trim - S.image)).c_str() : ""));
        return lower_limits();
    }
    const u64 aim = run(AIM_OF, grab);
    if (aim == 0)
        return;
    if (grab == r.grab && aim == r.aim) {
        u64 how = 0;
        if (!till || !peek(grab + 0x2298, &how, 8) || how == 0)
            return;
        if (r.unknown != NEVER) { // now the game has said what kind of grab it is: half of the till can go with it
            const double after = S.clock - std::exchange(r.unknown, NEVER);
            alignas(16) u32 item[4] = {};
            run(ITEM_OF, reinterpret_cast<uintptr_t>(item), aim, 0, 1);
            std::vector<u32> takes = {item[0]};
            const std::string many = more_of_till(grab, aim, takes);
            if (!r.grabbing.empty() && r.grabbing.back().size() == 1 && r.grabbing.back().front() == item[0])
                r.grabbing.back() = takes;
            say(fmt("rob: the grab at the till is known after %.2f s: %08X, %s", after, item[0], many.c_str()));
        } else if (r.how != 0 && r.how != how) {
            r.how = how;
            say("rob: the grab at the till became another kind");
        }
        return;
    }
    if (r.unknown != NEVER)
        say(fmt("rob: nothing was ever known about the last grab at the till, in %.2f s", S.clock - std::exchange(r.unknown, NEVER)));
    r.how = 0;
    lower_limits();
    if (till) { // one thing at a time, as the game does it, or half of it when your partner empties the tills
        alignas(16) u32 item[4] = {};
        run(ITEM_OF, reinterpret_cast<uintptr_t>(item), aim, 0, 1);
        r.grab = grab, r.aim = aim, r.grabs++;
        std::vector<u32> takes = {item[0]};
        const std::string many = r.own && !r.as_teller ? more_of_till(grab, aim, takes) : "one";
        r.grabbing.push_back(takes);
        if (r.grabbing.size() > 2)
            r.grabbing.pop_front();
        say(fmt("rob: a grab at the till: %08X, %d in it, %s, tasks:%s", item[0], r.left, many.c_str(), way.c_str()));
        return;
    }
    // the case and what is in it
    alignas(16) const Handle nobody{};
    const u64 store = run(THING_AT, r.site, CASE, static_cast<u64>(r.now->second), reinterpret_cast<uintptr_t>(&nobody));
    u32 many = 0;
    u64 list = 0;
    if (store == 0 || !peek(store + 0x11C, &many, 4) || !peek(store + 0x120, &list, 8) || many == 0 || many > 256)
        return;
    struct Piece { u32 handle; float at[3]; double way; u32 item; };
    const auto item_of = [&](u64 object) {
        alignas(16) u32 item[4] = {};
        run(ITEM_OF, reinterpret_cast<uintptr_t>(item), object, 0, 1);
        return item[0];
    };
    std::vector<Piece> pieces;
    std::optional<Piece> aimed;
    for (u32 i = 0; i < many; i++) {
        u64 piece = 0, pool = 0, first = 0;
        u32 size = 0, own = 0;
        Buf<0x20> p;
        if (!peek(list + u64(i) * 8, &piece, 8) || !peek(piece, p.d, 0x20) || (p.u(0x10) & 0x1FFFF) == 0x1FFFF)
            continue;
        const u32 h = p.u(0x10);
        if (!peek(S.image + POOLS + u64((h >> 17) & 0x1F) * 8, &pool, 8) || !peek(pool, &first, 8) || !peek(pool + 8, &size, 4))
            continue;
        const u64 object = first + u64(h & 0x1FFFF) * size;
        Piece one{h, {}, 0, 0};
        std::memcpy(one.at, p.d, 12);
        if (object == aim)
            aimed = one, aimed->item = item_of(object);
        else if ((p.d[0x18] & 1) == 0 && peek(object + 0x9C, &own, 4) && run(LOOT_OF, own) != 0)
            one.item = item_of(object), pieces.push_back(one);
    }
    if (!aimed) { // something else they are doing
        if (r.ways.insert("aim").second)
            say(fmt("rob: a grab at something that is not in the case, %u things there", many));
        return;
    }
    r.grab = grab, r.aim = aim, r.grabs++, r.grab_at = S.clock, r.reach = r.reach == NEVER ? S.clock : r.reach;
    for (Piece& p : pieces)
        p.way = std::pow(double(p.at[0]) - aimed->at[0], 2) + std::pow(double(p.at[1]) - aimed->at[1], 2) + std::pow(double(p.at[2]) - aimed->at[2], 2);
    std::sort(pieces.begin(), pieces.end(), [](const Piece& a, const Piece& b) { return a.way < b.way; });
    const u32 more = static_cast<u32>(std::min<size_t>({pieces.size(), static_cast<size_t>(std::max(0, (r.rush ? (r.full < 5 ? r.full : (r.full + 1) / 2) : (r.full + 2) / 3) - 1)), size_t(MOST_LOOT - 1)}));
    std::vector<u32> takes = {aimed->item};
    for (u32 i = 0; i < more; i++)
        takes.push_back(pieces[i].item);
    r.grabbing.push_back(takes);
    if (r.grabbing.size() > 2)
        r.grabbing.pop_front();
    u32 had = 0, limit = 0, own = 0, model = 0;
    u64 how = 0, state = 0;
    peek(grab + 0x230C, &had, 4), peek(grab + 0x18, &state, 8);
    if (peek(grab + 0x2298, &how, 8) && how != 0)
        peek(how + 0x16C, &limit, 4);
    const u64 about = peek(aim + 0x9C, &model, 4) ? run(KIND_OF, model) : 0;
    if (about != 0)
        peek(about + 0x320, &own, 1);
    if (had < more) {
        alignas(16) u32 loot[2 + MOST_LOOT] = {MOST_LOOT, more};
        for (u32 i = 0; i < more; i++)
            loot[2 + i] = pieces[i].handle;
        if (static_cast<int>(limit) > 0)
            raise_limit(how + 0x16C, 4, more + 1);
        if (about != 0)
            raise_limit(about + 0x320, 1, more + 1);
        run(ADD_LOOT, grab, reinterpret_cast<uintptr_t>(loot), 0);
    }
    u32 has = 0;
    peek(grab + 0x230C, &has, 4);
    say(fmt("rob: a grab for %u: it had %u more, now %u, limits %d and %u, %s", more + 1, had, has, static_cast<int>(limit), own, (state >> 47) & 1 ? "already under way" : "not yet under way"));
}

constexpr u32 LEFT_HAND = 0xC9843C43; // joaat("human_left_hand")

// A bag that was kept somewhere may go anywhere again. Not done for good: whoever has it next wears it.
static void let_go()
{
    if (S.robbing->held && exists(*S.robbing->held))
        call("ENTITY::_UNSET_CARRIABLE_ATTACH_POINT", "h,u32->", {*S.robbing->held, DUFFLE_BACK});
    S.robbing->held.reset();
}

static void stop_asking();
static void let_tellers_go();
static void end_robbing(const std::string& why, bool stop)
{
    let_tellers_go();
    say(fmt("rob: over after %.0f seconds, %d emptied, %d skipped: %s", S.clock - S.robbing->from, S.robbing->emptied, static_cast<int>(S.robbing->skipped.size()), why.c_str()));
    const Handle partner = partner_now();
    if (stop && alive(partner) && robs_now(partner))
        call("TASK::CLEAR_PED_TASKS", "h,b,b->", {partner, true, false});
    lower_limits();
    stop_asking();
    if (!S.robbing->through.empty() && exists(partner))
        call("ENTITY::_REMOVE_ALL_NO_COLLISION_ENTITIES", "h->", {partner});
    if (exists(partner) && S.robbing->deaf)
        call("PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS", "h,b->", {partner, false}), call("PED::SET_PED_CAN_RAGDOLL", "h,b->", {partner, true});
    if (exists(partner))
        call("PED::_CLEAR_PED_COMBAT_STANCE", "h->", {partner}), call("PED::_CLEAR_PED_MOVE_RATE_OVERRIDE", "h->", {partner}), call("PED::_CLEAR_PED_MAX_MOVE_BLEND_RATIO", "h->", {partner});
    drop_side();
    let_go();
    host::swings_for(0, 0);
    S.robbing.reset();
}

// 1 is a walk, which is what they do by themselves, 2 a jog, 3 a sprint.
static double pace() { return S.robbing->rush ? 3 : 2; }

// The game has one place to stand at each case, on the customers' side, and walks around the whole counter to get there. When your
// partner is behind the counter already, that place is turned to their side, for as long as they are at this case. It is a
// setting of the kind of case, so it goes back right after.
constexpr u64 APPROACH = 0x19482C0;

static void drop_side()
{
    if (!S.side)
        return;
    std::array<float, 2> now{};
    if (peek(S.side->at, now.data(), 8) && now == S.side->is)
        host::write(S.side->at, S.side->was.data(), 8);
    S.side.reset();
}

// Where they can stand at a case: the game's place and the one across from it. Not known for every kind of case.
struct Places { std::array<float, 4> front, back; u64 thing, about; std::array<float, 2> was; };
static std::optional<Places> places_at(u32 site, const Thing& t)
{
    if (t.first != CASE || S.side || image_base() == 0 || !host::starts(S.image + APPROACH, "5657534883ec60488b59184889d64889cf4885db"))
        return std::nullopt;
    Buf<0x60> spot;
    if (!call("SCRIPT::_GET_ENTITY_FIXTURE_TRANSFORM", "u32,i32,i32,h,buf->b", {site, t.first, t.second, Handle{}, spot}).yes())
        return std::nullopt;
    float c[4];
    std::memcpy(c, spot.d + 8, 16);
    alignas(16) std::array<float, 4> front{};
    alignas(16) const Handle no_one{};
    Places p{};
    u64 kind = 0, code = 0;
    struct Lock {
        Lock() { host::run(S.image + ENTER_LOCK, S.image + LOCK); }
        ~Lock() { host::run(S.image + LEAVE_LOCK, S.image + LOCK); }
    } lock;
    p.thing = host::run(S.image + THING_AT, site, CASE, static_cast<u64>(t.second), reinterpret_cast<uintptr_t>(&no_one));
    if (p.thing == 0 || !peek(p.thing, &kind, 8) || !peek(kind + 0x80, &code, 8) || code != S.image + APPROACH || !peek(p.thing + 0x18, &p.about, 8) || p.about == 0 || !peek(p.about + 0x30, p.was.data(), 8))
        return std::nullopt;
    host::run(code, p.thing, reinterpret_cast<uintptr_t>(front.data()));
    p.front = front;
    p.back = {2 * c[0] - front[0], 2 * c[1] - front[1], front[2], 0};
    return p;
}

constexpr double FAR = 1000;

// A case in the shop window has its front on the street, and that is where the game sends them (seen in game, 63881D62 cases 2 and 5).
// GET_INTERIOR_AT_COORDS still says "in the store" out there, so this asks what the floor belongs to.
static bool on_street(Handle partner, const Thing& t, const Places& p)
{
    Robbing& r = *S.robbing;
    if (r.street.count(t))
        return true;
    const Ret here = call("ENTITY::GET_ENTITY_COORDS", "h,b->v3", {partner, true});
    if (!here.ok || r.home == 0)
        return false;
    float a[4];
    std::memcpy(a, here.r, 16);
    const auto floor_of = [&](const std::array<float, 4>& at) {
        Handle there{};
        const float spot[4] = {at[0], at[1], a[2], 0};
        std::memcpy(static_cast<void*>(&there), spot, 16);
        return call("INTERIOR::GET_INTERIOR_FROM_COLLISION", "v3->i32", {there}).i(-1);
    };
    const int front = floor_of(p.front), back = floor_of(p.back);
    status("rob floor", fmt("%s: the front belongs to interior %d, the back to %d, the store is %d", thing_name(t).c_str(), front, back, r.home));
    if (front != 0 || back != r.home)
        return false;
    r.street.insert(t);
    say(fmt("rob: %s: the front is on the street, only from inside", thing_name(t).c_str()));
    return true;
}

static void choose_side(Handle partner)
{
    Robbing& r = *S.robbing;
    drop_side();
    if (!r.now || r.now->first != CASE || r.front.count(*r.now))
        return;
    const Ret here = call("ENTITY::GET_ENTITY_COORDS", "h,b->v3", {partner, true});
    if (!here.ok)
        return;
    const auto places = places_at(r.site, *r.now);
    if (!places)
        return status("rob side", thing_name(*r.now) + ": one place only");
    float a[4];
    std::memcpy(a, here.r, 16);
    const auto &front = places->front, &back = places->back;
    double to_front = std::hypot(double(front[0]) - a[0], double(front[1]) - a[1]), to_back = std::hypot(double(back[0]) - a[0], double(back[1]) - a[1]);
    // The way around the benches when that was measured, else straight there, if nothing is between.
    const auto leg = r.legs.find(*r.now);
    const bool measured = leg != r.legs.end() && leg->second.front >= 0 && leg->second.back >= 0;
    if (measured)
        to_front = leg->second.front, to_back = leg->second.back;
    const bool street = on_street(partner, *r.now, *places);
    std::string what = "the front";
    if (street || (to_back + 0.7 < to_front && to_back < 25 && (measured || to_front < 8))) {
        bool blocked = false;
        if (!street && !measured && to_back > 0.3) {
            Handle to{};
            const float there[4] = {back[0], back[1], a[2], 0};
            std::memcpy(static_cast<void*>(&to), there, 16);
            Buf<16> hit, end, side, thing_hit;
            const int probe = call("SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE", "v3,v3,i32,h,i32->i32", {here.h(), to, -1, partner, 7}).i();
            blocked = probe > 0 && call("SHAPETEST::GET_SHAPE_TEST_RESULT", "i32,buf,buf,buf,buf,b->i32", {probe, hit, end, side, thing_hit, false}).i() == 2 && hit.d[0] != 0;
        }
        what = "the back is blocked";
        if (!blocked) {
            const std::array<float, 2> is = {-places->was[0], -places->was[1]};
            struct Lock {
                Lock() { host::run(S.image + ENTER_LOCK, S.image + LOCK); }
                ~Lock() { host::run(S.image + LEAVE_LOCK, S.image + LOCK); }
            } lock;
            alignas(16) std::array<float, 4> turned{};
            what = "can't be turned";
            if (host::write(places->about + 0x30, is.data(), 8)) {
                S.side = State::Side{places->about + 0x30, places->was, is, *r.now};
                host::run(S.image + APPROACH, places->thing, reinterpret_cast<uintptr_t>(turned.data()));
                if (std::hypot(double(turned[0]) - back[0], double(turned[1]) - back[1]) < 0.4)
                    what = "from behind";
                else
                    drop_side();
            }
        }
    }
    status("rob side", fmt("%s: front %.1f m, back %.1f m%s: %s", thing_name(*r.now).c_str(), to_front, to_back, measured ? " to walk" : " away", what.c_str()));
}

static void stop_asking()
{
    Robbing& r = *S.robbing;
    if (r.asked != -1)
        call("PATH::_NAVMESH_CLEAR_REQUESTED_PATH", "i32->b", {r.asked});
    r.asked = -1;
}

static std::optional<std::array<float, 4>> struck(Handle ped, const std::array<float, 4>& a, const std::array<float, 4>& b, double up, std::array<float, 4>* faces = nullptr)
{
    Handle from{}, to{};
    const float start[4] = {a[0], a[1], static_cast<float>(a[2] + up), 0}, stop[4] = {b[0], b[1], static_cast<float>(a[2] + up), 0};
    std::memcpy(static_cast<void*>(&from), start, 16), std::memcpy(static_cast<void*>(&to), stop, 16);
    Buf<16> hit, end, side, thing;
    const int probe = call("SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE", "v3,v3,i32,h,i32->i32", {from, to, -1, ped, 7}).i();
    if (probe <= 0 || call("SHAPETEST::GET_SHAPE_TEST_RESULT", "i32,buf,buf,buf,buf,b->i32", {probe, hit, end, side, thing, false}).i() != 2 || hit.d[0] == 0)
        return std::nullopt;
    std::array<float, 4> at{};
    std::memcpy(at.data(), end.d, 12);
    if (faces) // which way that side of it looks
        std::memcpy(faces->data(), side.d, 12);
    return at;
}

// Something low between here and there, with nothing over it: that can be climbed. Heights are from the hips, a metre up.
static std::optional<std::array<float, 4>> low_wall(Handle ped, const std::array<float, 4>& a, const std::array<float, 4>& b, std::array<float, 4>* faces = nullptr)
{
    const double way = std::hypot(double(b[0]) - a[0], double(b[1]) - a[1]);
    if (way < 1 || way > 7 || std::abs(double(b[2]) - a[2]) > 1.5 || struck(ped, a, b, 0.6))
        return std::nullopt;
    return struck(ped, a, b, -0.35, faces);
}
constexpr double AROUND = 1.25, OVER = 1; // metres: what a climb has to save, and what it counts for

// While they are at a case, the game is asked for the real way from there to the nearest others, one path at a time and to both
// sides. Straight lines go through the benches, and a case 1.4 m away could take them 12 seconds (seen in game).
constexpr size_t SCOUTED = 6;
static void scout(Handle partner)
{
    Robbing& r = *S.robbing;
    if (r.asked != -1) {
        const int state = call("PATH::_NAVMESH_REQUESTED_PATH_QUERY_STATUS", "i32->u32", {r.asked}).i();
        if (state != 1 && S.clock - r.asked_at < 0.7)
            return;
        const auto [thing, behind_it] = r.to_ask.front();
        double metres = FAR;
        if (state == 1 && call("PATH::_NAVMESH_REQUESTED_PATH_WAYPOINTS_FOUND", "i32->b", {r.asked}).yes()) {
            const int many = std::min(call("PATH::_NAVMESH_REQUESTED_PATH_NUM_WAYPOINTS", "i32->i32", {r.asked}).i(), 60);
            std::array<float, 4> before{}, at{};
            double sum = 0;
            for (int i = 0; i < many; i++, before = at) {
                const Ret point = call("PATH::_NAVMESH_REQUESTED_PATH_WAYPOINT_BY_INDEX", "i32,i32->v3", {r.asked, i});
                std::memcpy(at.data(), point.r, 16);
                if (i > 0)
                    sum += std::hypot(double(at[0]) - before[0], double(at[1]) - before[1]);
            }
            if (many > 1 && std::hypot(double(at[0]) - r.asked_to[0], double(at[1]) - r.asked_to[1]) < 1) // else it ends somewhere before
                metres = sum;
        }
        bool over = false;
        const double around = metres;
        if (metres > 0 && !r.hopped.count(thing)) {
            const Ret now = call("ENTITY::GET_ENTITY_COORDS", "h,b->v3", {partner, true});
            std::array<float, 4> a{};
            std::memcpy(a.data(), now.r, 16);
            const double straight = std::hypot(double(r.asked_to[0]) - a[0], double(r.asked_to[1]) - a[1]);
            if (now.ok && metres > straight + AROUND && low_wall(partner, a, r.asked_to))
                over = true, metres = straight + OVER;
        }
        Robbing::Leg& leg = r.legs[thing];
        (behind_it ? leg.back : leg.front) = metres, (behind_it ? leg.over_back : leg.over_front) = over, (behind_it ? leg.around_back : leg.around_front) = around;
        stop_asking();
        r.to_ask.erase(r.to_ask.begin());
        if (r.to_ask.empty()) {
            std::string all;
            for (const auto& [t, leg] : r.legs)
                if (t != *r.now)
                    all += fmt(" %d: %s%s/%s%s", t.second, leg.front >= FAR ? "no way" : fmt("%.1f", leg.front).c_str(), leg.over_front ? " over" : "", leg.back >= FAR ? "no way" : fmt("%.1f", leg.back).c_str(), leg.over_back ? " over" : "");
            say("rob: planned, metres to the front and back of case" + all);
        }
        return;
    }
    if (!r.planned) { // as soon as they stand at this one
        if (r.there == NEVER)
            return;
        r.planned = true;
        std::vector<std::pair<double, Thing>> near;
        for (const Thing& t : things_left(r.site))
            if (t.first == CASE && t != *r.now && !r.skipped.count(t) && !r.visits.count(t))
                near.push_back({way_to(partner, r.site, t), t});
        std::sort(near.begin(), near.end());
        near.resize(std::min(near.size(), SCOUTED));
        for (const auto& [way, t] : near)
            r.to_ask.push_back({t, false}), r.to_ask.push_back({t, true});
    }
    if (r.to_ask.empty() || S.path != -1) // the debug view asks for one too
        return;
    const auto [thing, behind_it] = r.to_ask.front();
    // a turned place is turned for every case of that kind
    const auto was = S.side;
    if (was)
        drop_side();
    const auto places = places_at(r.site, thing);
    if (was && host::write(was->at, was->is.data(), 8))
        S.side = was;
    const Ret from = call("ENTITY::GET_ENTITY_COORDS", "h,b->v3", {partner, true});
    if (!places || !from.ok) {
        r.to_ask.erase(r.to_ask.begin());
        return;
    }
    if (!behind_it && on_street(partner, thing, *places)) { // a way out there is no way
        r.legs[thing].front = r.legs[thing].around_front = FAR;
        r.to_ask.erase(r.to_ask.begin());
        return;
    }
    r.asked_to = behind_it ? places->back : places->front;
    float here[4];
    std::memcpy(here, from.r, 16);
    if (r.asked_to[2] == 0)
        r.asked_to[2] = here[2];
    Handle to{};
    std::memcpy(static_cast<void*>(&to), r.asked_to.data(), 12);
    r.asked = call("PATH::NAVMESH_REQUEST_PATH", "h,v3,v3,i32->i32", {partner, from.h(), to, 7}).i(-1);
    r.asked_at = S.clock;
}

// How far it is to a case: the way that was measured, else straight there and something for what may be in between.
static double leg_to(Handle partner, const Thing& t)
{
    const Robbing& r = *S.robbing;
    double best = -1;
    if (const auto leg = r.legs.find(t); leg != r.legs.end())
        for (double way : {leg->second.front, r.front.count(t) ? -1 : leg->second.back})
            if (way >= 0 && (best < 0 || way < best))
                best = way;
    return best >= 0 ? best : 1.5 * way_to(partner, r.site, t) + (r.planned ? 2 : 0);
}

// The place the game picks can be in the store and still have no way there but through the street. Then they go straight for it.
static bool go_straight(Handle partner)
{
    Robbing& r = *S.robbing;
    if (!r.now || !r.last_spot || r.direct[*r.now] != 1 || (r.own && r.now->first == TILL)) // the last bit of that is no walk
        return false;
    r.direct[*r.now] = 2;
    r.target = r.last_spot, r.straight = S.clock, r.idle = NEVER;
    Buf<0x50> way; // what the scripts give it, all 80 bytes one after the other
    std::memcpy(way.d, r.target->data(), 12);
    const float speed = static_cast<float>(pace()), near = 0.25F, heading = 40000;
    const int time = -1; // none: when it is over, the game puts them there
    std::memcpy(way.d + 0x10, &speed, 4), std::memcpy(way.d + 0x14, &time, 4), std::memcpy(way.d + 0x1C, &near, 4), std::memcpy(way.d + 0x20, &heading, 4);
    say(fmt("rob: %s: straight to the place for it", thing_name(*r.now).c_str()));
    call("TASK::CLEAR_PED_TASKS", "h,b,b->", {partner, true, false});
    call("TASK::TASK_GO_STRAIGHT_TO_COORD", "h,u64,u64,u64,u64,u64,u64,u64,u64,u64,u64->", {partner, way.q(0), way.q(8), way.q(0x10), way.q(0x18), way.q(0x20), way.q(0x28), way.q(0x30), way.q(0x38), way.q(0x40), way.q(0x48)});
    return true;
}

// To right in front of what they climb over, with their face to it.
constexpr double BEFORE_IT = 0.55, LANDING = 0.6;
// So many metres past the near side of it, in a straight line: the game's own ways know nothing of the top of a bench.
static void straight_on(Handle partner, double metres, float up)
{
    const Robbing& r = *S.robbing;
    Buf<0x50> way;
    const float to[3] = {static_cast<float>(r.hop_at[0] + r.hop_way[0] * metres), static_cast<float>(r.hop_at[1] + r.hop_way[1] * metres), up};
    const float speed = 2, near = 0.1F, heading = static_cast<float>(std::atan2(-r.hop_way[0], r.hop_way[1]));
    const int time = 3000;
    std::memcpy(way.d, to, 12);
    std::memcpy(way.d + 0x10, &speed, 4), std::memcpy(way.d + 0x14, &time, 4), std::memcpy(way.d + 0x1C, &near, 4), std::memcpy(way.d + 0x20, &heading, 4);
    call("TASK::TASK_GO_STRAIGHT_TO_COORD", "h,u64,u64,u64,u64,u64,u64,u64,u64,u64,u64->", {partner, way.q(0), way.q(8), way.q(0x10), way.q(0x18), way.q(0x20), way.q(0x28), way.q(0x30), way.q(0x38), way.q(0x40), way.q(0x48)});
}
static void run_at_it(Handle partner)
{
    Robbing& r = *S.robbing;
    r.hop = 1, r.hop_from = S.clock, r.climbed = false;
    straight_on(partner, -BEFORE_IT, r.hop_at[2]);
}

// Over the bench instead of around it, when that is what the way was planned with. True while that is what they do.
static bool hop(Handle partner)
{
    Robbing& r = *S.robbing;
    const auto leg = r.legs.find(*r.now);
    if (leg == r.legs.end() || r.hopped.count(*r.now))
        return false;
    const bool back = leg->second.back >= 0 && leg->second.back + 0.7 < leg->second.front;
    if (!(back ? leg->second.over_back : leg->second.over_front))
        return false;
    const auto was = S.side && S.side->of == *r.now ? S.side : std::nullopt; // turned, front and back are the other way round
    drop_side();
    const auto places = places_at(r.site, *r.now);
    if (was && host::write(was->at, was->is.data(), 8))
        S.side = was;
    const Ret here = call("ENTITY::GET_ENTITY_COORDS", "h,b->v3", {partner, true});
    if (!places || !here.ok)
        return false;
    std::array<float, 4> a{}, b = back ? places->back : places->front;
    std::memcpy(a.data(), here.r, 16);
    b[2] = a[2];
    std::array<float, 4> faces{};
    const auto wall = low_wall(partner, a, b, &faces);
    if (!wall) { // looked at again on the way, for as long as going around is still longer
        status("rob climb", fmt("%s: not from here (%s)", thing_name(*r.now).c_str(), struck(partner, a, b, 0.6) ? "something high in the way" : "nothing low in the way"));
        return false;
    }
    drop_side(); // chosen again on the other side
    r.hopped.insert(*r.now);
    // Straight at it, not on a slant: a climb begun at an angle to the bench left them on this side of it (seen in game, twice).
    double x = -faces[0], y = -faces[1];
    if (const double long_ = std::hypot(x, y), ahead = std::hypot(double(b[0]) - a[0], double(b[1]) - a[1]); long_ > 0.5 && (x * (b[0] - a[0]) + y * (b[1] - a[1])) / long_ / ahead > 0.5)
        x /= long_, y /= long_;
    else
        x = (b[0] - a[0]) / ahead, y = (b[1] - a[1]) / ahead;
    r.hop_at = *wall, r.hop_way = {x, y}, r.climbs = 0, r.hop_floor = a[2], r.hop_deep = 0.8;
    // Its other side: looked for from behind it, back to here.
    const std::array<float, 4> beyond = {static_cast<float>(r.hop_at[0] + x * 2), static_cast<float>(r.hop_at[1] + y * 2), a[2], 0}, edge = {r.hop_at[0], r.hop_at[1], a[2], 0};
    if (const auto far_side = struck(partner, beyond, edge, -0.35))
        if (const double deep = ((*far_side)[0] - r.hop_at[0]) * x + ((*far_side)[1] - r.hop_at[1]) * y; deep > 0.2 && deep < 1.7)
            r.hop_deep = deep;
    say(fmt("rob: %s: over what is in the way, %.1f m ahead, %.1f m deep, %.0f degrees off straight", thing_name(*r.now).c_str(), std::hypot(double(r.hop_at[0]) - a[0], double(r.hop_at[1]) - a[1]), r.hop_deep,
        std::remainder(std::atan2(y, x) - std::atan2(double(b[1]) - a[1], double(b[0]) - a[0]), 6.283185307) * 57.29578));
    run_at_it(partner);
    return true;
}

// With a long gun picked, even on their back, the game has no smash for them; with empty hands it has (seen in game: none of 40 cases
// with a shotgun on the back, both with nothing). The gun stays where it is.
static void empty_hands(Handle partner)
{
    // When you draw a gun they take a stance to fight, and then there is no smash either: 0 of 13 cases while the player held one, 26 of
    // 26 without (seen in game). Keeping them out of action mode changed nothing. This is the other switch the game's scripts have for it.
    Robbing& r = *S.robbing;
    if (!r.calm) {
        r.calm = true;
        say(fmt("rob: no fighting stance while they rob (they had one: %s)", tf(call("PED::_DOES_PED_HAVE_COMBAT_STANCE", "h->b", {partner}).yes())));
        call("PED::_ENABLE_PED_COMBAT_STANCE", "h,b->", {partner, false});
    }
    constexpr u32 NOTHING = 0x5595784F; // weapon_unarmed of this game
    Buf<16> weapon;
    call("WEAPON::GET_CURRENT_PED_WEAPON", "h,buf,i32,b->b", {partner, weapon, 0, false});
    if (weapon.u(0) == 0 || weapon.u(0) == NOTHING)
        return status("rob hands", "empty");
    status("rob hands", fmt("%s was picked, now nothing, for the smash", name_of(weapon.u(0)).c_str()));
    call("WEAPON::SET_CURRENT_PED_WEAPON", "h,u32,b,i32,b,b,i32->", {partner, NOTHING, true, 0, false, false, 4});
}

// Right next to the case the game lets them start without turning to it, and then there is no smash: 4 cases, 120 to 170 degrees off
// (seen in game). True while they turn.
static double off_case(Handle partner)
{
    const Robbing& r = *S.robbing;
    Buf<0x60> spot;
    const Ret here = call("ENTITY::GET_ENTITY_COORDS", "h,b->v3", {partner, true});
    if (!here.ok || !call("SCRIPT::_GET_ENTITY_FIXTURE_TRANSFORM", "u32,i32,i32,h,buf->b", {r.site, r.now->first, r.now->second, Handle{}, spot}).yes())
        return 0;
    float a[4], c[4];
    std::memcpy(a, here.r, 16), std::memcpy(c, spot.d + 8, 16);
    if (const double way = std::hypot(double(c[0]) - a[0], double(c[1]) - a[1]); way > 1.9 || way < 0.05)
        return 0; // they walk to it, and turn on the way
    return std::abs(std::remainder(std::atan2(double(a[0]) - c[0], double(c[1]) - a[1]) - call("ENTITY::GET_ENTITY_HEADING", "h->f32", {partner}).f(), 6.283185307));
}
static bool turn_first(Handle partner)
{
    Robbing& r = *S.robbing;
    if (r.turned || r.now->first != CASE || off_case(partner) < 0.9)
        return false;
    Buf<0x60> spot;
    call("SCRIPT::_GET_ENTITY_FIXTURE_TRANSFORM", "u32,i32,i32,h,buf->b", {r.site, r.now->first, r.now->second, Handle{}, spot});
    Handle to{};
    std::memcpy(static_cast<void*>(&to), spot.d + 8, 12);
    call("TASK::TASK_TURN_PED_TO_FACE_COORD", "h,v3,i32->", {partner, to, 2500});
    r.turned = true, r.turning = S.clock;
    r.doing = "turning to the case";
    return true;
}

static bool walk_to_till(Handle partner, int till);
static void empty_till(Handle partner, int till);
static void rob_thing(Handle partner)
{
    empty_hands(partner);
    Robbing& r = *S.robbing;
    r.since = S.clock, r.walking = NEVER;
    if (hop(partner) || turn_first(partner))
        return;
    if (const double way = way_to(partner, r.site, *r.now); way > TASK_REACH) { // the game's task ends at once from there (seen in game)
        Buf<0x60> spot;
        if (call("SCRIPT::_GET_ENTITY_FIXTURE_TRANSFORM", "u32,i32,i32,h,buf->b", {r.site, r.now->first, r.now->second, Handle{}, spot}).yes()) {
            Handle to{};
            std::memcpy(static_cast<void*>(&to), spot.d + 8, 12);
            // To where they will stand. The case itself is no place to walk to: they didn't move at all (seen in game).
            if (const auto places = places_at(r.site, *r.now)) {
                const auto leg = r.legs.find(*r.now);
                std::array<float, 4> there = on_street(partner, *r.now, *places) || (leg != r.legs.end() && leg->second.back >= 0 && leg->second.back < leg->second.front) ? places->back : places->front;
                if (there[2] == 0)
                    std::memcpy(&there[2], spot.d + 16, 4);
                Handle stand{};
                std::memcpy(static_cast<void*>(&stand), there.data(), 12);
                if (call("INTERIOR::GET_INTERIOR_AT_COORDS", "v3->i32", {stand}).i() == r.home)
                    to = stand;
            }
            say(fmt("rob: %s is %.1f m away, walking closer first", thing_name(*r.now).c_str(), way));
            r.walking = S.clock;
            if (r.own && r.now->first == TILL && walk_to_till(partner, r.now->second))
                return;
            call("TASK::TASK_GO_TO_COORD_ANY_MEANS", "h,v3,f32,h,b,u32,f32->", {partner, to, pace(), Handle{}, false, 1065091u, -1.0});
            r.walking = S.clock;
            return;
        }
    }
    say(fmt("rob: %s, try %d, %d left in it, %.1f m away", thing_name(*r.now).c_str(), r.tries + 1, r.left, way_to(partner, r.site, *r.now)));
    if (r.own && r.now->first == TILL) {
        empty_till(partner, r.now->second);
        r.since = S.clock, r.tries++;
        return;
    }
    choose_side(partner);
    call("TASK::_STUFF_ROBBERY_ITEM_FOR_PED", "h,i32,u32,i32,i32,h,h,u32,f32,b->", {partner, 2, r.site, r.now->first, r.now->second, Handle{}, Handle{}, 0u, pace(), false});
    r.since = S.clock, r.tries++;
}

// At a till they empty themselves: all of it goes into the one bag. Handing it over in the middle of a grab threw the bundle in their hand
// on the floor, and what came after had no bag to go into (seen in game, 1.12.83 and 1.12.85).
static bool in_own_till(const Robbing& r) { return r.own && r.now && r.now->first == TILL; }

static bool money_lies(u32 site);
// Their bag is full: you get it, as they get yours. True while that is going on.
static bool pass_bag(Handle my_ped, Handle partner, const std::vector<Bag>& theirs)
{
    Robbing& r = *S.robbing;
    if (r.giving != NEVER) {
        for (const Bag& got : bags_of(my_ped, true))
            if (!r.had.count(got.id)) {
                say(fmt("rob: you have the bag, %s, %.1f%% full, after %.1f seconds", got.where, percent(got.fill), S.clock - r.giving));
                r.giving = r.full_from = NEVER, r.gives = 0, r.keeps = 0;
                return false;
            }
        const Ret state = task_state(partner);
        if (S.clock < r.giving + (under_way(state) ? ARRIVE : STARTED))
            return true;
        say("rob: that handover did not happen (state " + state.text() + ")");
        r.giving = NEVER;
    }
    if (in_own_till(r)) { // that till first
        r.full_from = NEVER;
        return false;
    }
    // Full is what the game calls full, and between two tills a little less. One in the hand goes first: that is also the one the game hands over.
    const int limit = r.after_till != NEVER && S.clock >= r.keeps && may_give(partner, my_ped) && !money_lies(r.site) ? NEARLY : FULL;
    const auto is_full = [limit](const Bag& b) { return b.fill >= limit; };
    const auto at_back = [](const Bag& b) { return std::strcmp(b.where, "back") == 0; };
    const auto full = std::find_if(theirs.begin(), theirs.end(), is_full);
    if (full == theirs.end()) {
        r.full_from = r.moving = r.swapping = NEVER, r.gives = r.moves = 0;
        return false;
    }
    const auto back = std::find_if(theirs.begin(), theirs.end(), at_back);
    const bool hand = std::any_of(theirs.begin(), theirs.end(), [&](const Bag& b) { return !at_back(b); });
    if (r.full_from == NEVER)
        r.full_from = S.clock, say(fmt("rob: their bag is full: %s", bag_list(theirs).c_str()));
    // You have no room, or it didn't work: they keep it in their hand and fill the next one on their back, as you can.
    if (S.clock >= r.keeps && (!may_give(partner, my_ped) || S.clock - r.full_from > WAIT || r.gives >= 3)) {
        status("rob full bag", fmt("they can't hand it to you (you have room: %s, now: %s, tried %d times), they keep it. They have: %s", tf(may_give(partner, my_ped)), tf(can_give_now(partner, my_ped)), r.gives, bag_list(theirs).c_str()));
        r.keeps = S.clock + (may_give(partner, my_ped) ? 45 : 3), r.gives = 0;
    }
    if (S.clock < r.keeps) {
        r.full_from = S.clock; // counts from when it can be handed over again
        if (back == theirs.end() || !is_full(*back)) { // in their hand already
            r.swapping = NEVER;
            if (r.moving != NEVER) {
                say(fmt("rob: the full bag is in their hand after %.1f seconds: %s", S.clock - r.moving, bag_list(theirs).c_str()));
                r.moving = NEVER;
                if (r.moves != 0)
                    r.moves = 0, r.tries = 0, r.idle = NEVER, r.since = -1000;
            }
            return false;
        }
        if (hand) {
            show("Your partner's bag is full, and you both have no room for another");
            end_robbing("their bag is full, their hand has one too, and you have no room");
            return true;
        }
        // The game's own way first, with its animation: the loot tells them to take a new bag, and at the next grab they do.
        if (r.swapping == NEVER)
            r.swapping = S.clock, say("rob: the next thing they take tells them to take a new bag");
        if (S.clock - r.swapping < 12 && (r.now ? r.now->first == CASE : r.after_till == NEVER)) {
            r.moving = S.clock;
            return false;
        }
        if (r.moves == 0)
            r.moving = NEVER;
        r.doing = "moving the full bag to their hand, for a new one on their back";
        if (robs_now(partner)) {
            // Not in the middle of a grab. Standing at a case without one counts as "can't be disturbed" too, and then this waited
            // for good: 144 seconds in game.
            const bool grabs = r.way.find(" D") != std::string::npos && r.grab_at != NEVER && S.clock - r.grab_at < 4;
            if (interruptible(partner) || !grabs)
                call("TASK::CLEAR_PED_TASKS", "h,b,b->", {partner, true, false});
            return true;
        }
        if (r.moving != NEVER && S.clock - r.moving < 4)
            return true;
        if (r.moves >= 2) {
            show("Your partner's bag is full");
            end_robbing("their bag is full and stays on their back");
            return true;
        }
        // As the game's scripts do it for anyone with a bag (6e7119d7 f_d0f9): ask for the other place, then keep it off the old one.
        if (r.moves == 0)
            let_go();
        call("TASK::_REQUEST_CARRIABLE_ENTITY_MOVE_TO_SOCKET", "h,h,u32,i32,b->", {partner, back->entity, LEFT_HAND, r.moves == 0 ? 0 : 2, false});
        if (!r.held) // once: each time takes one of three places
            call("ENTITY::_BLOCK_CARRIABLE_ATTACH_POINT", "h,u32->", {back->entity, DUFFLE_BACK});
        r.held = back->entity, r.moving = S.clock, r.moves++;
        say(fmt("rob: the full bag to their left hand, try %d", r.moves));
        return true;
    }
    r.doing = "their bag is full, handing it to you", r.moving = r.swapping = NEVER;
    if (robs_now(partner) && (!interruptible(partner) || (r.after_till != NEVER && S.clock - r.after_till < 1.5))) // until their hands are empty
        return true;
    if (!can_give_now(partner, my_ped)) {
        if (S.clock >= r.since) { // too far, most likely
            r.since = S.clock + 2;
            say(fmt("rob: can't hand it over from here, %.1f m, coming to you", apart(partner, my_ped)));
            call("TASK::TASK_GO_TO_ENTITY", "h,h,i32,f32,f32->", {partner, my_ped, 20000, 1.5, 2.0});
        }
        return true;
    }
    for (const Bag& b : bags_of(my_ped, true))
        r.had.insert(b.id);
    say(fmt("rob: handing you the bag, they have: %s, %.1f m from you", bag_list(theirs).c_str(), apart(partner, my_ped)));
    let_go();
    give(partner, my_ped);
    r.giving = S.clock, r.gives++;
    return true;
}

// The game doesn't note down what a character it plays takes: the thing is gone and their bag stays empty. So the bag gets it from
// here, as the scripts add something to an inventory (shared f_219db1, f_691d23): a script object with why, what, how many, into what.
constexpr double HANDS = 1.5; // seconds: a bundle on its way into the bag is still found
constexpr int FUMBLES = 20; // of a hundred grabs in a hurry
constexpr std::pair<u32, int> NOTES[] = {{0x0E75D177, 5000}, {0x4D394EFD, 2000}}; // what a bundle from a till is worth (seen in game)

static void took(int many)
{
    Robbing& r = *S.robbing;
    static std::mt19937 dice{std::random_device{}()};
    while (many > 0 && !r.grabbing.empty()) {
        const bool fumbled = r.rush && r.by_itself != 1 && std::uniform_int_distribution<int>(1, 100)(dice) <= FUMBLES;
        const int before = many;
        for (u32 item : r.grabbing.front())
            if (many-- > 0) {
                if (fumbled)
                    r.dropped++;
                else if (item != 0)
                    r.owed.push_back(item);
                else
                    say("rob: something without a name was taken");
            }
        if (fumbled)
            say(fmt("rob: in the hurry they lost %d pieces", before - std::max(many, 0)));
        r.grabbing.pop_front();
    }
}

// What came out of a till is money, not a number of things: as many of the bundles they grabbed as it was worth. What is left over counts
// for the next time, and once the till is empty they have all of it.
static void took_from_till(int worth, bool empty)
{
    if (worth <= 0)
        return;
    Robbing& r = *S.robbing;
    const int all = worth;
    int many = 0;
    worth += r.over;
    for (const bool rest : {false, true})
        for (auto& grab : r.grabbing)
            std::erase_if(grab, [&](u32 item) {
                const auto one = std::find_if(std::begin(NOTES), std::end(NOTES), [&](const auto& n) { return n.first == item; });
                const int its = one != std::end(NOTES) ? one->second : worth; // one we don't know: that was it
                if (worth <= 0 || (rest ? !empty : its > worth))
                    return false;
                worth = std::max(0, worth - its), many++;
                if (item != 0)
                    r.owed.push_back(item);
                else
                    say("rob: something without a name was taken");
                return true;
            });
    std::erase_if(r.grabbing, [](const auto& grab) { return grab.empty(); });
    r.over = worth;
    say(fmt("tills: %d bundles for %d%s", many, all, worth > 0 ? fmt(", %d without a bundle so far", worth).c_str() : ""));
}

static bool put_in(const Bag& bag, u32 item)
{
    Buf<16> inventory;
    Guid guid = bag.id;
    if (bag.own)
        inventory.set(0, call("INVENTORY::_INVENTORY_GET_INVENTORY_ID_FROM_OBJECT", "h->i32", {bag.entity}).i(-1));
    if (!bag.own || inventory.i(0) == -1 || inventory.i(0) == 0)
        return false; // only a bag that is a thing of its own: a real one is in the saved game
    constexpr u32 LOOTED = 0xC53CD33B; // joaat("looted")
    const u64 kind = 0xD21B3990DF027728; // what the call wants to be given (0x3EAE9EB)
    Buf<0x20> type;
    std::memcpy(type.d + 0x10, &kind, 8);
    Buf<0x60> add; // the object's data starts at 8
    const u64 at = reinterpret_cast<uintptr_t>(type.d);
    std::memcpy(add.d, &at, 8);
    add.set(8, static_cast<int>(LOOTED));
    add.set(8 + 0x1C, static_cast<int>(item));
    add.set(8 + 0x20, 1);
    std::memcpy(add.d + 8 + 0x24, guid.b.data(), 16);
    add.set(8 + 0x34, static_cast<int>(LOOT_SLOT));
    add.set(8 + 0x38, -1);
    const Ret done = call("INVENTORY::_INVENTORY_ADD_ITEM_BY_GUID", "i32,buf->i32", {inventory.i(0), add});
    say(fmt("rob: into their bag: %08X, %.1f%% of a bag (%s)", item, percent(size_of(item)), done.text().c_str()));
    return true;
}

static bool filling(const Bag& b) { return b.own && std::strcmp(b.where, "back") == 0; } // the one on their back

static void pay_in(const std::vector<Bag>& theirs)
{
    Robbing& r = *S.robbing;
    if (r.owed.empty())
        return;
    const auto own = std::find_if(theirs.begin(), theirs.end(), filling);
    if (own == theirs.end()) {
        status("rob bag", fmt("%d things wait for a bag to go into", static_cast<int>(r.owed.size())));
        return;
    }
    const int limit = in_own_till(r) ? 10 * HOLDS : FULL; // the game takes more than a full one (157.7% seen in game)
    if (own->fill >= limit) { // the next one gets it
        status("rob bag", fmt("%d things wait for the next bag", static_cast<int>(r.owed.size())));
        return;
    }
    int fill = own->fill;
    while (!r.owed.empty() && fill < limit) { // the rest is for the next bag
        put_in(*own, r.owed.front());
        fill += size_of(r.owed.front());
        r.owed.erase(r.owed.begin());
    }
}

// Is a place on the other side of a case, seen from them? Then the way there is around it, and that can be out in the street.
static bool behind(Handle ped, u32 site, const Thing& t, const std::array<float, 4>& to)
{
    Buf<0x60> spot;
    const Ret here = call("ENTITY::GET_ENTITY_COORDS", "h,b->v3", {ped, true});
    if (!here.ok || !call("SCRIPT::_GET_ENTITY_FIXTURE_TRANSFORM", "u32,i32,i32,h,buf->b", {site, t.first, t.second, Handle{}, spot}).yes())
        return false;
    float a[4], b[4];
    std::memcpy(a, here.r, 16);
    std::memcpy(b, spot.d + 8, 16);
    const double x = b[0] - a[0], y = b[1] - a[1], way = std::sqrt(x * x + y * y);
    return way > 0.3 && ((to[0] - b[0]) * x + (to[1] - b[1]) * y) / way > 0.4;
}

// Customers and staff stand in the way, and going around them takes for ever. While they rob, no one near them stops them.
static void walk_through(Handle my_ped, Handle partner)
{
    Robbing& r = *S.robbing;
    if (S.clock < r.next_people)
        return;
    r.next_people = S.clock + 0.3;
    constexpr int PEOPLE = 1; // as 2 is vehicles
    int more = 0;
    for (Handle someone : things_near(partner, 2.5, PEOPLE)) {
        if (someone == my_ped || someone == partner || !call("ENTITY::IS_ENTITY_A_PED", "h->b", {someone}).yes())
            continue;
        double& since = r.through.try_emplace(someone.lo ^ someone.hi, -100).first->second;
        if (S.clock - since < 5)
            continue;
        more += since < 0 ? 1 : 0;
        since = S.clock;
        call("ENTITY::SET_ENTITY_NO_COLLISION_ENTITY", "h,h,b->", {partner, someone, false});
        call("ENTITY::SET_ENTITY_NO_COLLISION_ENTITY", "h,h,b->", {someone, partner, false}); // nor they into your partner
    }
    if (more != 0)
        say(fmt("rob: %d people in the way, they can walk through them", more));
}

// What the choice of a smash may depend on: the weapon, how far from the place, the way they face. For the log.
static std::string stance(Handle partner)
{
    const Robbing& r = *S.robbing;
    Buf<16> weapon;
    call("WEAPON::GET_CURRENT_PED_WEAPON", "h,buf,i32,b->b", {partner, weapon, 0, false});
    const Ret here = call("ENTITY::GET_ENTITY_COORDS", "h,b->v3", {partner, true});
    float a[4];
    std::memcpy(a, here.r, 16);
    double way = -1, off = 0;
    Buf<0x60> spot;
    if (r.last_spot && call("SCRIPT::_GET_ENTITY_FIXTURE_TRANSFORM", "u32,i32,i32,h,buf->b", {r.site, r.now->first, r.now->second, Handle{}, spot}).yes()) {
        float c[4];
        std::memcpy(c, spot.d + 8, 16);
        way = std::hypot(double((*r.last_spot)[0]) - a[0], double((*r.last_spot)[1]) - a[1]);
        off = std::remainder(std::atan2(double(a[0]) - c[0], double(c[1]) - a[1]) - call("ENTITY::GET_ENTITY_HEADING", "h->f32", {partner}).f(), 6.283185307) * 57.29578;
        return fmt("%s%sweapon %08X, %.2f m from the place, %.2f m from the case, it is %.2f m up, facing %.0f degrees off", call("PED::_DOES_PED_HAVE_COMBAT_STANCE", "h->b", {partner}).yes() ? "fighting stance, " : "", call("WEAPON::IS_PED_ARMED", "h,i32->b", {player_ped(), 7}).yes() ? "you armed, " : "", weapon.u(0), way, std::hypot(double(c[0]) - a[0], double(c[1]) - a[1]), double(c[2]) - a[2], off);
    }
    return fmt("weapon %08X", weapon.u(0));
}

static void break_glass(Handle partner)
{
    Robbing& r = *S.robbing;
    call("SCRIPT::_TRIGGER_ROBBERY_ITEM_EVENT", "u32,i32,i32,h,u32->", {r.site, r.now->first, r.now->second, partner, SMASHED});
    r.told = r.since = S.clock, r.idle = NEVER;
}

// They walk as fast as they are told and brake late. Close to the place they slow down, so that they don't run past it.
static void mind_the_speed(Handle partner)
{
    Robbing& r = *S.robbing;
    double way = 100;
    if (const Ret here = call("ENTITY::GET_ENTITY_COORDS", "h,b->v3", {partner, true}); here.ok && r.spot) {
        float a[4];
        std::memcpy(a, here.r, 16);
        way = std::hypot(double((*r.spot)[0]) - a[0], double((*r.spot)[1]) - a[1]);
    }
    const bool walks = r.rush && r.now && r.step <= 1;
    const int cap = !walks ? 3 : way < 1.5 ? 1 : way < 3 ? 2 : 3;
    if (cap != r.capped) {
        r.capped = cap;
        if (cap == 3)
            call("PED::_CLEAR_PED_MAX_MOVE_BLEND_RATIO", "h->", {partner});
        else
            call("PED::SET_PED_MAX_MOVE_BLEND_RATIO", "h,f32->", {partner, cap == 1 ? 1.5 : 2.0});
    }
    call("PED::SET_PED_MOVE_RATE_OVERRIDE", "h,f32->", {partner, r.rush ? (cap == 1 ? 1.15 : 1.3) : 1.1});
}

static void wait_at_till(Handle partner);
static void send_off(Handle my_ped, Handle partner);
static void came_out(int till, int many);
static void open_till(Handle partner, int till);
static bool gave_up(Handle someone);
static bool money_lies(u32 site);
static void tell_tellers(Handle my_ped, Handle partner);
static bool being_emptied(u32 site);
static bool is_guard(Handle someone);
static bool is_police(Handle someone);
static bool collect_loose(Handle partner);
static void follow_robbing(Handle my_ped, Handle partner)
{
    Robbing& r = *S.robbing;
    if (!alive(my_ped) || !alive(partner) || my_ped == partner)
        return end_robbing("someone is dead or gone", false);
    if (in_vehicle(my_ped))
        return end_robbing("you got in a vehicle");
    if (apart(my_ped, partner) > ROB_AWAY)
        return end_robbing("you walked away");
    const std::vector<Bag> theirs = bags_of(partner, true);
    if (r.told_money && r.owed.empty()) { // what was put in counts by now
        const auto own = std::find_if(theirs.begin(), theirs.end(), filling);
        if (own != theirs.end())
            show(fmt("%s: %d bundles of money, the bag is %.0f%% full", player_is() == JASON ? "Lucia" : "Jason", r.bundles, percent(own->fill)));
        r.told_money = false;
    }
    if (const std::string now = bag_list(theirs) + on_them(partner); now != r.bags) {
        r.bags = now, say("rob: they have: " + now);
        const auto own = std::find_if(theirs.begin(), theirs.end(), filling);
        if (own != theirs.end()) {
            if (r.bag != own->id) {
                if (!r.bag.empty())
                    say(fmt("rob: another bag, the one before had %.1f%% in it%s", percent(r.in_bag), r.in_bag < FULL ? ": the game changed it" : ""));
                r.bag = own->id, r.in_bag = 0, r.bags_had++;
            }
            if (own->fill > r.in_bag)
                r.last = own->fill - r.in_bag, say(fmt("rob: %.1f%% more in their bag", percent(r.last)));
            r.in_bag = own->fill;
        }
    }
    r.doing = "";
    // Out of the store: back in, to you or to where you both were.
    const int inside = call("INTERIOR::GET_INTERIOR_FROM_ENTITY", "h->i32", {partner}).i();
    if (r.home == 0)
        r.home = inside;
    status("rob inside", fmt("they are in interior %d, the store is %d", inside, r.home));
    if (r.home != 0 && inside == 0 && r.giving == NEVER) { // not just another room
        r.doing = "out of the store, coming back";
        if (r.out_since == NEVER) {
            r.out_since = S.clock;
            say(fmt("rob: they are out of the store (%s), called back", r.now ? thing_name(*r.now).c_str() : "no case"));
            if (r.now) {
                // They went for the front of it and that took them out: the other side next time.
                const Ret out = call("ENTITY::GET_ENTITY_COORDS", "h,b->v3", {partner, true});
                float a[4];
                std::memcpy(a, out.r, 16);
                const auto places = out.ok && !r.street.count(*r.now) ? places_at(r.site, *r.now) : std::nullopt; // none while it is turned
                const auto to = [&](const std::array<float, 4>& at) { return std::hypot(double(at[0]) - a[0], double(at[1]) - a[1]); };
                if (places && to(places->front) < 3 && to(places->front) + 0.2 < to(places->back)) {
                    r.street.insert(*r.now), r.visits[*r.now]++;
                    say(fmt("rob: %s: its front took them out, from inside next time", thing_name(*r.now).c_str()));
                } else if (int& how = r.direct[*r.now]; how == 0)
                    how = 1, r.visits[*r.now]++;
                else
                    r.skipped.insert(*r.now);
                r.now.reset();
            }
            call("TASK::CLEAR_PED_TASKS", "h,b,b->", {partner, true, false});
            if (call("INTERIOR::GET_INTERIOR_FROM_ENTITY", "h->i32", {my_ped}).i() != 0)
                call("TASK::TASK_GO_TO_ENTITY", "h,h,i32,f32,f32->", {partner, my_ped, 20000, 1.5, 2.0});
            else
                return end_robbing("you are both out of the store", false);
        }
        if (S.clock - r.out_since < 20)
            return;
        return end_robbing("they didn't come back into the store");
    }
    r.out_since = NEVER;
    if (!r.deaf) { // nobody they bump into, who shouts or draws a gun takes them off it: that is yours to handle
        r.deaf = true;
        call("PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS", "h,b->", {partner, true});
        call("PED::SET_PED_CAN_RAGDOLL", "h,b->", {partner, false});
    }
    walk_through(my_ped, partner);
    if (S.side && (!r.now || S.side->of != *r.now))
        drop_side();
    mind_the_speed(partner);
    pay_in(theirs);
    if (pass_bag(my_ped, partner, theirs) || !S.robbing)
        return;
    r.own ? send_off(my_ped, partner) : tell_tellers(my_ped, partner);
    if (!r.own && r.now && r.now->first == TILL && (money_lies(r.site) || being_emptied(r.site))) { // what lies on a counter first, and nobody's till while others empty theirs
        say(fmt("rob: %s can wait, there is money on the counter or coming", thing_name(*r.now).c_str()));
        r.now.reset(), r.idle = r.walking = NEVER;
        call("TASK::CLEAR_PED_TASKS", "h,b,b->", {partner, true, false});
    }
    if (r.now) {
        const int left = left_in(r.site, *r.now);
        if (left != r.left && r.own && r.now->first == TILL)
            came_out(r.now->second, r.left - left);
        if (left != 0 && r.own && r.now->first == TILL)
            open_till(partner, r.now->second);
        if (r.own && !r.as_teller && r.now->first == TILL)
            r.hands = S.clock;
        if (left != r.left)
            r.own && !r.as_teller && r.now->first == TILL ? took_from_till(r.left - left, left == 0) : took(r.now->first == TILL ? 1 : r.left - left), pay_in(theirs), say(fmt("rob: %s, %d left, was %d", thing_name(*r.now).c_str(), left, r.left)), r.left = left, r.since = r.ended = S.clock, r.first = r.first == NEVER ? S.clock : r.first, r.tries = std::min(r.tries, 1);
        if (r.walking != NEVER && left != 0) {
            const double way = way_to(partner, r.site, *r.now);
            const bool still = call("ENTITY::GET_ENTITY_SPEED", "h->f32", {partner}).f() < 0.3;
            if (!still || r.idle == NEVER)
                r.idle = S.clock;
            r.doing = fmt("walking closer, %.1f m to go", way);
            if (way < NEAR_CASE || (S.clock - r.idle > 1.5 && way < TASK_REACH)) {
                r.idle = NEVER;
                return rob_thing(partner);
            }
            if (S.clock - r.idle < 2.5 && S.clock - r.walking < 25)
                return;
            say(fmt("rob: nothing comes of %s: they get no closer than %.1f m, %s", thing_name(*r.now).c_str(), way, r.visits[*r.now] + 1 >= ROB_VISITS ? "skipped" : "later"));
            if (++r.visits[*r.now] >= ROB_VISITS)
                r.skipped.insert(*r.now);
            r.now.reset(), r.idle = r.walking = NEVER;
            call("TASK::CLEAR_PED_TASKS", "h,b,b->", {partner, true, false});
            return;
        }
        r.walking = NEVER;
        if (r.turning != NEVER && left != 0) {
            const double off = off_case(partner), since = S.clock - r.turning;
            if (off > 0.8 && since < 2.5) // up to 53 degrees off there is a smash
                return;
            say(fmt("rob: %s: turned to it in %.1f seconds, %.0f degrees off", thing_name(*r.now).c_str(), since, off * 57.29578));
            r.turning = NEVER;
            return rob_thing(partner);
        }
        r.turning = NEVER;
        if (r.hop != 0 && left != 0) {
            const Ret at = call("ENTITY::GET_ENTITY_COORDS", "h,b->v3", {partner, true});
            float here[4];
            std::memcpy(here, at.r, 16);
            const double x = r.hop_at[0] - here[0], y = r.hop_at[1] - here[1], since = S.clock - r.hop_from;
            const double ahead = x * r.hop_way[0] + y * r.hop_way[1]; // metres to it, less than nothing once they are past it
            r.doing = r.hop == 1 ? fmt("running at what is in the way, %.1f m", ahead) : r.hop == 3 ? std::string("across the top and down") : fmt("climbing over it, try %d", r.climbs);
            const double off = std::remainder(std::atan2(-r.hop_way[0], r.hop_way[1]) - call("ENTITY::GET_ENTITY_HEADING", "h->f32", {partner}).f(), 6.283185307);
            const bool still = call("ENTITY::GET_ENTITY_SPEED", "h->f32", {partner}).f() < 0.3;
            if (r.hop == 1) {
                if (std::abs(off) < 0.3 && ahead < 0.75) { // from 1 m away it did nothing
                    call("TASK::TASK_CLIMB", "h,b->", {partner, true});
                    r.hop = 2, r.hop_from = S.clock, r.climbs++;
                    return;
                }
                if (since > 0.4 && still && ahead < 1.3 && !r.climbed) { // there, but not facing it
                    Handle to{};
                    const float at_it[3] = {static_cast<float>(here[0] + r.hop_way[0] * 3), static_cast<float>(here[1] + r.hop_way[1] * 3), here[2]};
                    std::memcpy(static_cast<void*>(&to), at_it, 12);
                    call("TASK::TASK_TURN_PED_TO_FACE_COORD", "h,v3,i32->", {partner, to, 1500});
                    r.climbed = true; // turned, for this step
                }
                if (since < 3)
                    return;
            } else if (since < 0.5 || (call("PED::IS_PED_CLIMBING", "h->b", {partner}).yes() && since < 4)) {
                return;
            }
            // On top of it: straight on and down the other side. With a way asked for from up there they went back down on this side
            // and all the way around (seen in game).
            const double up = here[2] - r.hop_floor;
            if (r.hop == 2 && (up > 0.35 || (ahead < 0 && -ahead < r.hop_deep + 0.2))) {
                r.hop = 3, r.hop_from = S.clock;
                say(fmt("rob: %s: on top, %.1f m up, %.1f m past the edge, straight on", thing_name(*r.now).c_str(), up, -ahead));
                straight_on(partner, r.hop_deep + LANDING, static_cast<float>(r.hop_floor));
                return;
            }
            const bool past = -ahead > r.hop_deep + 0.2 && up < 0.35;
            if (r.hop == 3 && !past && since < 3)
                return;
            const bool over = past || (r.hop == 3 && -ahead > r.hop_deep);
            say(fmt("rob: %s: %s after %.1f seconds, try %d, %.1f m before it, %.1f m up, %.0f degrees off", thing_name(*r.now).c_str(), over ? "they are over it" : r.hop != 1 ? "that climb didn't take them over" : "they never got to it", since, r.climbs, ahead, up, off * 57.29578));
            if (!over && r.climbs < 3) { // half a metre to one side, then to the other: a mirror can stand on that place
                const double aside = r.climbs == 1 ? 0.5 : -1;
                r.climbs += r.hop == 1 ? 1 : 0;
                r.hop_at[0] += static_cast<float>(-r.hop_way[1] * aside), r.hop_at[1] += static_cast<float>(r.hop_way[0] * aside);
                return run_at_it(partner);
            }
            r.hop = 0, r.idle = NEVER;
            if (const auto leg = r.legs.find(*r.now); over || leg == r.legs.end())
                r.legs.erase(*r.now); // from here it is another way
            else // on foot then, to the side that is really the shorter way
                leg->second = {leg->second.around_front, leg->second.around_back, false, false, leg->second.around_front, leg->second.around_back};
            return rob_thing(partner);
        }
        r.hop = 0;
        if (r.target && left != 0) {
            const Ret at = call("ENTITY::GET_ENTITY_COORDS", "h,b->v3", {partner, true});
            float here[4];
            std::memcpy(here, at.r, 16);
            const double way = std::hypot(double((*r.target)[0]) - here[0], double((*r.target)[1]) - here[1]);
            r.doing = fmt("going straight to the place, %.1f m to go", way);
            const bool stands = call("ENTITY::GET_ENTITY_SPEED", "h->f32", {partner}).f() < 0.2;
            if (!stands || r.idle == NEVER)
                r.idle = S.clock;
            if (way > 0.3 && S.clock - r.straight < 3 && S.clock - r.idle < 0.8)
                return;
            r.idle = NEVER;
            if (way > 0.3 && way < 0.6) { // close enough: the rest of the way is on us
                Handle to{};
                float there[4] = {(*r.target)[0], (*r.target)[1], here[2], 0};
                std::memcpy(static_cast<void*>(&to), there, 16);
                call("ENTITY::SET_ENTITY_COORDS_NO_OFFSET", "h,v3,b,b,b,f32->", {partner, to, false, true, true, -1.0});
            }
            say(fmt("rob: %s: %.1f m from the place after %.1f seconds", thing_name(*r.now).c_str(), way, S.clock - r.straight));
            r.target.reset(), r.tries = 0;
            return rob_thing(partner);
        }
        const bool busy = robs_now(partner) || !interruptible(partner);
        const bool still = call("ENTITY::GET_ENTITY_SPEED", "h->f32", {partner}).f() < 0.3;
        // They have the task but nothing below it: they stand there and don't get to it (seen in game).
        const bool waits = busy && still && (r.way.empty() || r.way == " 16B");
        if (left != 0 && waits && r.idle == NEVER)
            r.idle = S.clock;
        else if (left == 0 || !waits)
            r.idle = NEVER;
        static const char* STEPS[] = {"choosing what to take", "walking there", "smashing the glass", "smashing the glass", "at the till", "taking things", "done"};
        r.doing = left == 0 ? "done with it, putting it away" : std::string(r.step >= 0 && r.step < 7 ? STEPS[r.step] : "nothing") + (waits ? fmt(", but standing there for %.1f s", S.clock - r.idle) : "");
        // The place the game sends them to can be on the street side of the glass. Not out there.
        r.outside = r.beyond = false;
        if (left != 0 && r.ours && r.step <= 3)
            empty_hands(partner); // the game can pick the gun again on the way
        const double far = way_to(partner, r.site, *r.now);
        if (r.spot && left != 0) {
            Handle to{};
            std::memcpy(static_cast<void*>(&to), r.spot->data(), 12);
            const int here = call("INTERIOR::GET_INTERIOR_FROM_ENTITY", "h->i32", {partner}).i(), there = call("INTERIOR::GET_INTERIOR_AT_COORDS", "v3->i32", {to}).i();
            r.outside = here != 0 && there != here;
            r.beyond = behind(partner, r.site, *r.now, *r.spot);
            r.last_spot = r.spot;
            status("rob spot", fmt("%s: %s the case, interior %d, they are in %d", thing_name(*r.now).c_str(), r.beyond ? "behind" : "this side of", there, here));
        }
        if (left != 0 && r.step <= 1 && left == r.full && S.clock >= r.hop_look && S.clock - r.at < 6) { // over it, as soon as that can be done from where they are
            r.hop_look = S.clock + 0.3;
            if (hop(partner))
                return;
        }
        if (left != 0 && r.step == 1 && go_straight(partner)) // knows the place now, and was in the street for it before
            return;
        // Glass: when the game has no way for them to smash it, its task waits for good. Then the case gets what a blow gives it.
        // Never moved by hand here, and not asked twice for a smash: both made them jump or walk in circles (seen in game).
        if (left != 0 && r.ours && r.step == 1 && !r.outside && !r.beyond && r.tries < 2 && r.idle != NEVER && S.clock - r.idle > 1.2) { // the walk is over and nothing follows
            r.idle = NEVER;
            return rob_thing(partner);
        }
        if (r.way.find(" 89") != std::string::npos && r.step == 3 && r.ways.insert("smash" + thing_name(*r.now)).second)
            say(fmt("rob: %s: they smash it, swing %08X, the game's own choice %s, %s", thing_name(*r.now).c_str(), r.swing, host::swings().found != r.before.found ? fmt("%08X", host::swings().last).c_str() : "none", stance(partner).c_str()));
        if (r.step == 3 && r.way.find(" 89") != std::string::npos && r.swung == NEVER)
            r.swung = S.clock;
        if (const host::Swings now = host::swings(); r.swung != NEVER && r.told == NEVER && !r.broke) {
            if (!r.intact)
                say(fmt("rob: %s: the glass broke %.2f seconds into the swing%s", thing_name(*r.now).c_str(), S.clock - r.swung, now.given != r.before.given ? ", a swing from here" : "")), r.broke = true;
            else if (now.given != r.before.given && S.clock - r.swung > 0.95 && left != 0) { // it went past the glass
                say(fmt("rob: %s: a swing from here didn't hit the glass, it is broken for them", thing_name(*r.now).c_str()));
                break_glass(partner);
            }
        }
        const bool stuck = r.idle != NEVER && S.clock - r.idle > (r.step == 3 ? 0.4 : 1.2);
        if (r.ours && r.moved == NEVER && !still && r.step <= 1)
            r.moved = S.clock;
        if (r.ours && r.there == NEVER && r.step >= 2)
            r.there = S.clock;
        // Most cases have no smash of their own: the task reaches through the glass. It goes when their hand gets there.
        if (left != 0 && r.ours && r.intact && r.told == NEVER && r.grab_at != NEVER && S.clock - r.grab_at > GLASS_AFTER) {
            say(fmt("rob: %s: the glass goes with the first grab", thing_name(*r.now).c_str()));
            break_glass(partner);
        }
        if (left != 0 && r.whole && r.told == NEVER && ((stuck && r.step != 1) || r.outside || (r.beyond && !r.planned_way)) && far < 4) {
            say(fmt("rob: %s: the glass is broken for them (step %d, %s, %s)", thing_name(*r.now).c_str(), r.step, stance(partner).c_str(), r.outside ? "the game sends them outside" : r.beyond ? "the game sends them behind it" : "standing there"));
            const host::Swings now = host::swings();
            say(fmt("rob: %s: no swing: the game asked %u times, found %u, given %u", thing_name(*r.now).c_str(), now.asked - r.before.asked, now.found - r.before.found, now.given - r.before.given));
            break_glass(partner);
            return;
        }
        if (r.told != NEVER && S.clock - r.told > 0.5 && S.clock - r.told < 100) {
            say(fmt("rob: the glass is %s", r.intact ? "still whole" : "broken"));
            r.told = -1000; // once for each
        }
        if (left != 0 && r.outside && !r.whole && S.clock - r.at > 1) {
            say(fmt("rob: %s: the game sends them outside, later", thing_name(*r.now).c_str()));
            if (++r.visits[*r.now] >= ROB_VISITS)
                r.skipped.insert(*r.now);
            r.now.reset(), r.idle = NEVER;
            call("TASK::CLEAR_PED_TASKS", "h,b,b->", {partner, true, false});
        }
        if (!r.now)
            return;
        if (left == 0) {
            if (!interruptible(partner) && S.clock - r.since < (r.rush ? 1.5 : 5))
                return; // until their hands are free
            // The game now plays the grab to its end, a second in which nothing happens. Leave it: with that cut short by
            // CLEAR_PED_TASKS_IMMEDIATELY they shuffled about at the next case and never smashed its glass (seen in game).
            {
                const double got = std::min(r.got == NEVER ? r.at : r.got, r.first), there = std::min(r.there == NEVER ? r.first : r.there, r.first), moved = std::min(r.moved == NEVER ? there : r.moved, there);
                const double reach = std::min(std::max(r.reach == NEVER ? r.first : r.reach, there), r.first);
                say(fmt("rob: %s, %d things in %.1f seconds: %.1f until the last one let go, %.1f until they walk, %.1f walking, %.1f to reach out, %.1f to the first, %.1f taking, %.1f to finish%s", thing_name(*r.now).c_str(), r.full, S.clock - r.at,
                    got - r.at, moved - got, there - moved, reach - there, r.first - reach, r.ended - r.first, S.clock - r.ended, S.side ? ", from behind" : ""));
            }
            r.after_till = in_own_till(r) ? S.clock : NEVER;
            r.emptied++, r.now.reset();
        } else if (S.clock - r.since < (busy ? ROB_STUCK : r.told != NEVER ? 0.25 : ROB_STARTS) && !(r.idle != NEVER && S.clock - r.idle > ROB_IDLE)) {
            return;
        } else if ((r.tries >= 2 || r.idle != NEVER) && r.last_spot && r.direct[*r.now] == 0 && !(r.own && r.now->first == TILL)) { // help them to the place
            say(fmt("rob: %s: %s (in combat: %s, falling: %s, others can disturb them: %s)", thing_name(*r.now).c_str(), r.idle != NEVER ? "they stand there" : busy ? "it takes too long" : "the task ended",
                call("PED::IS_PED_IN_COMBAT", "h,h->b", {partner, Handle{}}).text().c_str(), call("PED::IS_PED_RAGDOLL", "h->b", {partner}).text().c_str(), call("PED::_GET_BLOCKING_OF_NON_TEMPORARY_EVENTS", "h->b", {partner}).yes() ? "no" : "yes"));
            r.direct[*r.now] = 1;
            go_straight(partner);
            return;
        } else if ((r.tries >= 3 || r.idle != NEVER) && S.side && !r.street.count(*r.now)) {
            say(fmt("rob: %s: nothing comes of it from behind, from the front then", thing_name(*r.now).c_str()));
            r.front.insert(*r.now), r.direct[*r.now] = 0, r.tries = 0, r.idle = NEVER, r.last_spot.reset();
            drop_side();
            return rob_thing(partner);
        } else if (r.tries >= 3 || r.idle != NEVER) { // the others first, then this one again
            const int times = ++r.visits[*r.now];
            say(fmt("rob: nothing comes of %s (%s, tasks:%s), %s", thing_name(*r.now).c_str(), r.idle != NEVER ? "standing there" : busy ? "takes too long" : "the task ended", r.way.c_str(), times >= ROB_VISITS ? "skipped" : "later"));
            if (times >= ROB_VISITS)
                r.skipped.insert(*r.now);
            r.now.reset(), r.idle = NEVER;
            call("TASK::CLEAR_PED_TASKS", "h,b,b->", {partner, true, false});
        } else {
            return rob_thing(partner);
        }
    }
    if (!r.now && r.after_till != NEVER && S.clock - r.after_till < 0.3) // the game counts what went into the bag 0.1 s later: is it full now?
        return;
    if (collect_loose(partner)) // money that is out already comes first
        return;
    const bool tills_wait = being_emptied(r.site) || S.clock - r.from < 1; // whoever is at a till is told first, and nobody's till while others empty theirs
    bool waits = false;
    std::tuple<int, int, double> best; // the big tills, then the cases, then small tills
    for (const Thing& t : things_left(r.site)) {
        if (r.skipped.count(t))
            continue;
        if (t.first == TILL && (tills_wait || (r.own && r.crowded.count(t.second) && S.clock - r.crowded[t.second] < 1.5))) {
            waits = true;
            continue;
        }
        const auto seen = r.visits.find(t);
        const std::tuple<int, int, double> way{t.first == TILL && r.guarded.count(t.second) ? 3 : t.first == CASE ? 1 : left_in(r.site, t) >= BIG_TILL && !r.own ? 0 : 2, seen == r.visits.end() ? 0 : seen->second, leg_to(partner, t)};
        if (!r.now || way < best)
            r.now = t, best = way;
    }
    if (!r.now && waits) {
        if (!r.own)
            return wait_at_till(partner);
        r.doing = "waiting for the people at the tills to leave";
        return;
    }
    if (r.now && r.now->first == TILL) // the game's task would have them grab whoever is there
        if (const auto who = at_the_till(my_ped, partner, r.site, *r.now)) {
            if (r.own && !is_police(*who) && (!is_guard(*who) || gave_up(*who))) { // sent off already, or in a moment
                r.crowded[r.now->second] = S.clock;
                r.now.reset();
                r.doing = "waiting for the people at the tills to leave";
                return;
            }
            if (r.own && r.guarded.insert(r.now->second).second) { // they may be gone by the time the others are empty
                say(fmt("rob: %s: a guard stands at it, the others first", thing_name(*r.now).c_str()) + who_is_it(*who));
                r.now.reset();
                return;
            }
            if (r.tellers.count(r.now->second) == 0) { // a guard on their feet, or the police
                say(fmt("rob: %s: a guard stands at it, left alone", thing_name(*r.now).c_str()) + who_is_it(*who));
                r.skipped.insert(*r.now), r.now.reset();
                return;
            }
            r.now.reset();
            return wait_at_till(partner);
        }
    if (!r.now) {
        if (S.clock - r.hands < HANDS + 1) { // money of others is noted again now, a till at a time
            r.doing = "a last look for money";
            return;
        }
        if (S.clock - r.till_done < 6 || std::any_of(S.tills.begin(), S.tills.end(), [](const auto& t) { return S.clock - t.second.fell < 6; })) { // it can still fall out of their hands
            r.doing = "looking for the money from the till";
            return;
        }
        if (const auto own = std::find_if(theirs.begin(), theirs.end(), filling); own != theirs.end()) { // was waiting for a new bag
            for (u32 item : r.owed)
                put_in(*own, item);
            r.owed.clear();
        }
        if (!r.owed.empty())
            say(fmt("rob: %d things had no bag to go into", static_cast<int>(r.owed.size())));
        show(r.emptied ? "Your partner has taken everything they can" : "Your partner couldn't take anything here");
        return end_robbing("nothing left");
    }
    if (r.own && r.now->first == TILL && r.by_itself == 0) { // his wish: always in a hurry at the tills
        r.by_itself = r.rush ? 2 : 1, r.rush = true;
        if (r.by_itself == 1)
            say("rob: at the tills they hurry by themselves");
    }
    if (r.planned)
        say(fmt("rob: %s is next, %.1f m to walk", thing_name(*r.now).c_str(), std::get<2>(best)));
    r.after_till = NEVER;
    r.got = r.moved = r.grab_at = r.reach = NEVER, r.ours = false, r.hop = 0, r.turned = false, r.turning = NEVER, r.swung = NEVER, r.broke = false, r.before = host::swings(), r.up = 0, r.stand = 1;
    if (Buf<0x60> spot; call("SCRIPT::_GET_ENTITY_FIXTURE_TRANSFORM", "u32,i32,i32,h,buf->b", {r.site, r.now->first, r.now->second, Handle{}, spot}).yes()) {
        float up = 0, own[4];
        const Ret here = call("ENTITY::GET_ENTITY_COORDS", "h,b->v3", {partner, true});
        std::memcpy(own, here.r, 16), std::memcpy(&up, spot.d + 16, 4);
        std::memcpy(r.case_at.data(), spot.d + 8, 8);
        r.up = here.ok ? double(up) - own[2] : 0; // 1 m below for a bench, 0.75 m above for one in the wall
    }
    r.planned_way = r.legs.count(*r.now) && std::min(r.legs[*r.now].front < 0 ? FAR : r.legs[*r.now].front, r.legs[*r.now].back < 0 ? FAR : r.legs[*r.now].back) < FAR;
    r.full = r.left = left_in(r.site, *r.now), r.tries = 0, r.at = S.clock, r.grab = r.aim = r.how = 0, r.unknown = NEVER, r.in_till = r.over = 0, r.idle = r.told = NEVER, r.target.reset(), r.last_spot.reset(), r.there = r.first = r.ended = NEVER, r.step = -1, r.spot.reset(), r.whole = r.outside = false, r.grabbing.clear();
    r.doing = "on to the next";
    rob_thing(partner);
    stop_asking(), r.to_ask.clear(), r.planned = false;
    const auto leg = r.legs.find(*r.now); // for the side, should they need another try; from there the others are another way
    std::map<Thing, Robbing::Leg> kept;
    if (leg != r.legs.end())
        kept.insert(*leg);
    r.legs = kept;
}

// Not one of the F keys: the launchers have those. F7 is their own first person, which then holds the camera there (seen in game).
constexpr const char* DEBUG_KEY = "END";

// What your partner is doing, for the screen: facts on the left, marks where things are, their way as the game would plan it.
static void look_at_securing(const std::string& name);
static std::string aim_name(const State::Aim& a);
static void look_at_route();
static void look_at_store_here(u32 site, Handle my_ped, Handle partner);
// For a later order on cars: what the game says of the nearest one, to be held against the tool its own prompt shows (slim jim or key cloner).
static void look_at_car(Handle my_ped)
{
    static double next = 0;
    static std::string text;
    if (S.clock >= next || next > S.clock + 2) {
        next = S.clock + 1, text.clear();
        for (const Handle& car : vehicles_near(my_ped, 5)) {
            text = fmt("Car next to you: %08X, lock %d, has keys %s, key locked %s", call("ENTITY::GET_ENTITY_MODEL", "h->u32", {car}).u(), call("VEHICLE::GET_VEHICLE_DOOR_LOCK_STATUS", "h->i32", {car}).i(),
                tf(call("VEHICLE::_SUPPORTS_VEHICLE_KEYS", "h->b", {car}).yes()), tf(call("VEHICLE::_VEHICLE_IS_KEY_LOCKED", "h->b", {car}).yes()));
            break;
        }
        if (!text.empty())
            status("car", text);
    }
    if (!text.empty())
        S.facts.push_back(text);
    if (S.seating && S.seating->unlocking)
        S.facts.push_back(fmt("Seat: locked car, %s (%s, state %u, verdict %u)",
            S.seating->car_ordered ? "waiting for unlock prompt" : "walking to passenger door",
            S.seating->car_key_cloner ? "key cloner" : "slim jim", S.seating->car_state, S.seating->car_verdict));
    if (S.quiet)
        S.facts.push_back(fmt("Your gun: kept quiet for the lock, %.1f s, trigger pulled %d times", S.clock - S.quiet_from, S.quiet_pulls));
    if (S.on["glow_things"])
        S.facts.push_back(!S.clock_why.empty() ? "Wave of the glow: slow in the partner menu, " + S.clock_why : fmt("Wave of the glow: %s, the game goes at %.2f, %.1f s ahead", S.clock_on ? "kept at normal speed" : "left alone", host::picture_clock_seen().scale, host::picture_clock_seen().ahead / 1000));
    S.facts.push_back(!S.on["glow_things"] ? std::string("Glow on the car: switched off") : S.broken["glow_things"] ? std::string("Glow on the car: stopped working") : !S.shine_car.it.valid() ? std::string("Glow on the car: on, no car now")
        : fmt("Glow on the car: %08X, %.1f m from you, %s, %s, %s", call("ENTITY::GET_ENTITY_MODEL", "h->u32", {S.shine_car.it}).u(), apart(my_ped, S.shine_car.it), S.shine_yours ? "yours" : "not yours", S.shine_car.painted ? "pink in focus mode" : "the usual glow", S.seating ? "your partner is on their way" : "the one the order would be about"));
    S.facts.push_back(!S.on["glow_things"] ? std::string("Glow on the door: switched off") : S.broken["glow_door"] ? std::string("Glow on the door: stopped working") : !S.shine_door.it.valid() ? std::string("Glow on the door: on, no door now")
        : fmt("Glow on the door: %08X, %.1f m from you, %s, %s", call("ENTITY::GET_ENTITY_MODEL", "h->u32", {S.shine_door.it}).u(), apart(my_ped, S.shine_door.it), S.shine_door.painted ? "pink in focus mode" : "the usual glow", S.door_why));
    S.facts.push_back(!S.on["glow_things"] ? std::string("Glow in the store: switched off") : S.broken["glow_loot"] ? std::string("Glow in the store: stopped working") : !S.lit_loot ? std::string("Glow in the store: on, your partner goes for nothing now")
        : "Glow in the store: " + aim_name(*S.lit_loot) + (!S.lit_loot->found ? ", its thing isn't found" : S.shine_loot.painted ? ", pink in focus mode" : ", the usual glow"));
}
static void look_at_robbing()
{
    const bool key = host::key_down(DEBUG_KEY), press = key && !S.debug_key;
    S.debug_key = key;
    if (press && debugging()) {
        menu_event("debug", !S.on["debug"]);
        S.next_facts = 0;
        show(S.on["debug"] ? "Debug view on" : "Debug view off");
    }
    if (!debugging() || !S.on["debug"] || !(S.on["rob"] || S.on["secure"] || S.on["together"])) {
        S.facts.clear(), S.marks.clear(), S.way_points.clear();
        if (S.path != -1)
            call("PATH::_NAVMESH_CLEAR_REQUESTED_PATH", "i32->b", {S.path}), S.path = -1;
        return;
    }
    if (S.clock < S.next_facts)
        return;
    S.next_facts = S.clock + 0.1;
    S.facts.clear(), S.marks.clear();
    const Handle my_ped = player_ped(), partner = partner_now();
    if (!alive(partner) || partner == my_ped)
        return;
    const auto place = [](u32 site, const Thing& t, float (&at)[3]) {
        Buf<0x60> spot;
        const bool yes = call("SCRIPT::_GET_ENTITY_FIXTURE_TRANSFORM", "u32,i32,i32,h,buf->b", {site, t.first, t.second, Handle{}, spot}).yes();
        std::memcpy(at, spot.d + 8, 12);
        return yes;
    };
    S.facts.push_back(std::string("BETTER CRIMS ") + VERSION + "   END hides this");
    {
        const std::string& pad = S.pads[CRIMS];
        const char* action = game_sees(pad);
        S.facts.push_back(fmt("Input: %s, controller %s, %s: launcher %s, game %s. Crims last opened by %s", S.on_keys == 1 ? "keyboard" : "buttons", host::pad_type().c_str(), pad_words(pad, S.button != "triangle").c_str(), host::pad_down(pad.c_str()) ? "DOWN" : "up", action ? action : "up", input_from(CRIMS).c_str()));
    }
    {
        const std::string bags = bag_list(bags_of(partner, true)), who = player_is() == JASON ? "Lucia" : "Jason";
        S.facts.push_back(who + "'s bag: " + (bags.empty() ? std::string("none") : bags) + (S.robbing && S.robbing->bundles ? fmt(". Taken here: %d bundles, %d", S.robbing->bundles, S.robbing->money_taken) : ""));
    }
    if (S.on["together"])
        S.facts.push_back("After a load: " + host::together());
    if (S.on["no_popups"])
        S.facts.push_back("Text popups: hidden. The last one: " + (S.hidden_text.empty() ? std::string("none yet") : S.hidden_text));
    if (S.on["map"])
        S.facts.push_back("Live map: " + S.map.words);
    if (S.on["layouts"])
        S.facts.push_back("Store layout: " + S.layout);
    look_at_car(my_ped);
    if (S.on["secure"])
        look_at_route();
    const u32 site = S.robbing ? S.robbing->site : store_here(my_ped);
    if (site != 0)
        look_at_store_here(site, my_ped, partner);
    if (site != 0 && site == S.till_site) {
        std::string tills;
        for (const auto& [n, t] : S.tills)
            tills += fmt("%s%d%s", tills.empty() ? "" : ", ", t.left, t.left >= BIG_TILL ? " (marked bills)" : "");
        if (!tills.empty())
            S.facts.push_back("In the tills: " + tills);
        if (S.on["own_tills"])
            S.facts.push_back("Empties the tills: " + (!S.robbing ? std::string("on, no order now") : !S.robbing->own ? std::string("on from the next order") : fmt("%d people sent off, %d of them cower. %d drawers opened.%s %s", static_cast<int>(S.robbing->sent_off.size()), static_cast<int>(std::count_if(S.robbing->sent_off.begin(), S.robbing->sent_off.end(), [](const auto& one) { return one.second.cowers; })), static_cast<int>(S.robbing->opened.size()), S.robbing->by_itself == 1 ? " In a hurry by themselves." : "", S.robbing->till_words.c_str())));
        for (const State::Loose& l : S.loose) {
            float at[4];
            const Ret where = call("ENTITY::GET_ENTITY_COORDS", "h,b->v3", {l.what, true});
            std::memcpy(at, where.r, 16);
            S.marks.push_back({{at[0], at[1], at[2]}, l.given_up ? "money, given up" : "money", l.given_up ? 3 : 4});
        }
    }
    if (site == 0) {
        S.facts.push_back("Order: none. No store here");
        return;
    }
    const std::string name = player_is() == JASON ? "Lucia" : "Jason";
    if (S.on["secure"])
        look_at_securing(name);
    if (S.securing || !S.on["rob"])
        return;
    const std::vector<Thing> things = things_left(site);
    for (const Thing& t : things) {
        State::Mark m{{}, std::to_string(left_in(site, t)), 0};
        if (S.robbing) {
            const Robbing& r = *S.robbing;
            m.look = r.skipped.count(t) ? 3 : r.now && *r.now == t ? 1 : r.visits.count(t) ? 2 : 0;
        }
        if (way_to(my_ped, site, t) < 25 && place(site, t, m.at))
            S.marks.push_back(m);
    }
    if (!S.robbing) {
        S.facts.push_back(fmt("No order. %d cases or tills here have something", static_cast<int>(things.size())));
    } else {
        const Robbing& r = *S.robbing;
        S.facts.push_back(name + (r.rush ? " RUSHES, " : " is ") + (r.doing.empty() ? std::string("choosing the next case") : r.doing) + (S.side ? " (from behind)" : ""));
        if (r.dropped != 0)
            S.facts.push_back(fmt("Lost in the hurry: %d pieces", r.dropped));
        if (r.now)
            S.facts.push_back(fmt("Case: %s, %d of %d left, glass %s", thing_name(*r.now).c_str(), r.left, r.full, r.intact ? "whole" : "broken"));
        if (r.spot) {
            const Ret from = call("ENTITY::GET_ENTITY_COORDS", "h,b->v3", {partner, true});
            float a[4];
            std::memcpy(a, from.r, 16);
            const auto& to = *r.spot;
            S.facts.push_back(fmt("Walks to: %.1f m away%s. %s", std::sqrt(std::pow(double(a[0]) - to[0], 2) + std::pow(double(a[1]) - to[1], 2)), r.outside ? ", OUTSIDE the store" : r.beyond ? ", BEHIND the case" : "", S.path_text.c_str()));
            S.marks.push_back({{to[0], to[1], to[2]}, "walks here", 4});
        }
        if (r.notes != 0)
            S.facts.push_back(fmt("Loot notes put right (your bag is full): %d", r.notes));
        S.facts.push_back(fmt("Cases: %d done, %d later, %d skipped, %d to go", r.emptied, static_cast<int>(r.visits.size() - r.skipped.size()), static_cast<int>(r.skipped.size()), static_cast<int>(things.size())));
    }
    const std::string mine = bag_list(bags_of(my_ped));
    S.facts.push_back("Your bag: " + (mine.empty() ? std::string("none") : mine));
    // their way: asked for once a second, and drawn until there is a newer one
    if (!S.robbing || !S.robbing->now) {
        S.way_points.clear();
        if (S.path == -1)
            return;
    }
    if (S.path != -1) {
        const int state = call("PATH::_NAVMESH_REQUESTED_PATH_QUERY_STATUS", "i32->u32", {S.path}).i();
        if (state == 1 || S.clock - S.path_from > 3) {
            S.way_points.clear();
            const bool found = state == 1 && call("PATH::_NAVMESH_REQUESTED_PATH_WAYPOINTS_FOUND", "i32->b", {S.path}).yes();
            const int many = found ? std::min(call("PATH::_NAVMESH_REQUESTED_PATH_NUM_WAYPOINTS", "i32->i32", {S.path}).i(), 40) : 0;
            for (int i = 0; i < many; i++) {
                const Ret at = call("PATH::_NAVMESH_REQUESTED_PATH_WAYPOINT_BY_INDEX", "i32,i32->v3", {S.path, i});
                if (at.ok) {
                    std::array<float, 4> point;
                    std::memcpy(point.data(), at.r, 16);
                    S.way_points.push_back(point);
                }
            }
            S.path_text = found ? fmt("Route: %d points", many) : state == 1 ? "Route: none found" : "Route: no answer";
            call("PATH::_NAVMESH_CLEAR_REQUESTED_PATH", "i32->b", {S.path});
            S.path = -1;
        }
    } else if (S.robbing && S.robbing->now && S.robbing->asked == -1 && S.robbing->to_ask.empty() && S.clock - S.path_from > 1) {
        Buf<16> to;
        const Ret from = call("ENTITY::GET_ENTITY_COORDS", "h,b->v3", {partner, true});
        float at[3];
        if (S.robbing->spot)
            std::memcpy(at, S.robbing->spot->data(), 12);
        if (from.ok && (S.robbing->spot || place(site, *S.robbing->now, at))) {
            std::memcpy(to.d, at, 12);
            S.path = call("PATH::NAVMESH_REQUEST_PATH", "h,v3,v3,i32->i32", {partner, from.h(), Handle{to.q(0), to.q(8)}, 7}).i(-1);
            S.path_from = S.clock;
        }
    }
}

static bool on_screen(const float* at, float& x, float& y) // parts of the screen's width and height
{
    Buf<16> world, sx, sy;
    std::memcpy(world.d, at, 12);
    if (!call("GRAPHICS::GET_SCREEN_COORD_FROM_WORLD_COORD", "v3,buf,buf->b", {Handle{world.q(0), world.q(8)}, sx, sy}).yes())
        return false;
    std::memcpy(&x, sx.d, 4);
    std::memcpy(&y, sy.d, 4);
    return x > 0 && x < 1 && y > 0 && y < 1;
}

// Where all that is on the screen now. Every tick, as the camera moves; nothing can be asked of the game while drawing.
static void look_where()
{
    S.spots.clear();
    if (!S.on["debug"] || S.facts.empty())
        return;
    State::Spot spot;
    // The trail: from their feet along the game's route to where they walk; straight there while there is no route.
    const Ret from = call("ENTITY::GET_ENTITY_COORDS", "h,b->v3", {partner_now(), true});
    std::optional<std::array<float, 4>> to = S.robbing ? S.robbing->spot : std::nullopt;
    if (S.securing && (S.securing->step == Securing::TO_DOOR || S.securing->step == Securing::THROUGH || S.securing->step == Securing::TO_THING || S.securing->trying >= 0))
        to = S.securing->goal;
    if (from.ok && to) {
        std::array<float, 4> a{};
        std::memcpy(a.data(), from.r, 16);
        const float floor = S.way_points.empty() ? a[2] - 0.9f : S.way_points.front()[2];
        a[2] = floor;
        std::vector<std::array<float, 4>> corners = {a};
        for (size_t i = 1; i < S.way_points.size(); i++) // the first is where they were when it was asked for
            corners.push_back(S.way_points[i]);
        std::array<float, 4> end = *to;
        end[2] = corners.back()[2];
        corners.push_back(end);
        int dots = 0;
        for (size_t i = 0; i + 1 < corners.size(); i++) {
            const auto &p = corners[i], &q = corners[i + 1];
            const double length = std::hypot(double(q[0]) - p[0], double(q[1]) - p[1]);
            for (double at = 0; at < length && dots < 70; at += 0.25, dots++) {
                const float t = static_cast<float>(at / length), dot[3] = {p[0] + (q[0] - p[0]) * t, p[1] + (q[1] - p[1]) * t, p[2] + (q[2] - p[2]) * t};
                if (on_screen(dot, spot.x, spot.y))
                    spot.look = S.way_points.empty() ? 5 : 4, spot.text.clear(), S.spots.push_back(spot);
            }
        }
    }
    for (const State::Mark& m : S.marks) {
        if (on_screen(m.at, spot.x, spot.y))
            spot.look = m.look == 4 ? 6 : m.look, spot.text = m.text, S.spots.push_back(spot);
    }
}

static void draw_debug()
{
    if (!S.on["debug"] || S.facts.empty())
        return;
    const auto dots = [](bool trail) {
        for (const State::Spot& spot : S.spots) {
            if ((spot.look == 4 || spot.look == 5) != trail)
                continue;
            const double x = spot.x * ui::width(), y = spot.y * 1080, r = spot.look == 6 ? 16 : spot.look >= 7 ? 12 : spot.look >= 4 ? 7 : spot.look == 1 ? 12 : 9;
            ui::shape("circle", x - r - 2, y - r - 2, r * 2 + 4, r * 2 + 4, INK);
            ui::shape("circle", x - r, y - r, r * 2, r * 2, spot.look == 5 || spot.look == 0 || spot.look == 8 ? WHITE : spot.look == 2 || spot.look == 3 ? Color{150, 150, 150, 1} : PINK);
        }
    };
    const auto tag = [](const std::string& text, double x, double y, double cap) {
        ui::rect(x - 6, y - 6, static_cast<double>(text.size()) * cap * 0.95 + 12, cap + 12, INK);
        ui::plain(text, x, y, ui::cap_size(cap), WHITE);
    };
    const double left = 40, top = 50, step = 30, cap = 15;
    const double high = 24 + step * static_cast<double>(S.facts.size()) + (S.notes.empty() ? 0 : 14 + 25 * static_cast<double>(S.notes.size()));
    ui::rect(left - 16, top - 12, 800, high, {0, 0, 0, 0.72});
    double y = top;
    for (const std::string& fact : S.facts)
        ui::plain(fact, left, y, ui::cap_size(cap), y == top ? PINK : WHITE), y += step;
    y += 12;
    for (const State::Note& note : S.notes)
        ui::plain(fmt("%.0fs  ", S.clock - note.at) + note.text, left, y, ui::cap_size(12), {200, 200, 200, 1}), y += 25;
    dots(false);
    for (const State::Spot& spot : S.spots) {
        const double x = spot.x * ui::width(), y = spot.y * 1080;
        if (spot.look == 6)
            tag("WALKS HERE", x + 24, y - 8, 15);
        else if (spot.look == 1)
            tag(spot.text + " left, next", x + 20, y - 8, 15);
        else if (spot.look >= 7)
            tag(spot.text, x + 18, y - 7, 14);
        else if (spot.look < 4)
            tag(spot.text + (spot.look == 2 ? " later" : spot.look == 3 ? " skipped" : ""), x + 14, y - 6, 12);
    }
    dots(true);
}

// What the order is called in this store: tills alone are hardly worth it, so that is said.
static bool loose_here(u32 site);
static std::string rob_words(u32 site)
{
    const std::vector<Thing> things = things_left(site);
    return std::any_of(things.begin(), things.end(), [](const Thing& t) { return t.first == CASE; }) ? "ROB THE PLACE" : things.empty() ? "COLLECT THE MONEY" : "EMPTY THE TILLS";
}

static void order_rob(Handle my_ped)
{
    if (S.robbing)
        return end_robbing("you told them to stop");
    const u32 site = store_here(my_ped);
    if (site == 0 || (things_left(site).empty() && !loose_here(site)))
        return show("Nothing left to rob here");
    if (S.securing)
        end_securing("the robbery first");
    say(fmt("rob: ordered, site %08X, you have: %s", site, bag_list(bags_of(my_ped)).c_str()));
    S.robbing = Robbing{site, S.clock};
    S.robbing->own = S.on["own_tills"];
    if (S.robbing->own)
        say("rob: whoever is at a till is sent off, your partner empties the tills");
    host::remove("swing_wall"), host::remove("swing_bench"); // kept by 1.9.24
    if (const std::string why = host::swings_start(); !why.empty())
        status("rob swing", "the game's own only: " + why);
    if (!speaks(my_ped) && !speaks(partner_now()))
        speak(my_ped, partner_now(), WATCHING, false);
}

// You look at your partner with empty hands while they rob: R2 makes them hurry, or stop hurrying. With or without L2, as the
// game's own row to hand over a bag.
static void hurry_secure(Handle partner);
static void sync_rush(Handle my_ped, Handle partner)
{
    const bool down = is_down(RUSH), pressed = down && !S.rush_down;
    S.rush_down = down;
    S.rush_hint.reset();
    const bool armed = call("WEAPON::IS_PED_ARMED", "h,i32->b", {my_ped, 7}).yes(), shoots = uses(RUSH, "RT") || (own_key(RUSH) && S.keys[RUSH] == "MOUSE1");
    bool* const rush = S.robbing ? &S.robbing->rush : S.securing ? &S.securing->rush : nullptr;
    const char* why = !rush ? "no robbery" : S.menu_open || S.clock - (S.robbing ? S.robbing->from : S.securing->from) < 0.25 ? "the menu" : in_vehicle(my_ped) ? "in a vehicle" : !alive(partner) || apart(my_ped, partner) > 15 ? "too far"
        : armed && shoots ? "you hold a weapon, and the button for it shoots" : !button_down("LT") && !host::key_down("MOUSE2") ? "you don't look at them with L2" : nullptr;
    if (rush)
        status("rush row", why ? std::string("not there: ") + why : "there when you look at them");
    if (why)
        return;
    const Ret at = call("ENTITY::GET_ENTITY_COORDS", "h,b->v3", {partner, true});
    float where[4], x = 0, y_at = 0;
    std::memcpy(where, at.r, 16);
    // Who the game has you look at. Not always known, and up close the middle of them is off the screen: either will do.
    Buf<16> target;
    const bool theirs = call("PLAYER::GET_PLAYER_INTERACTION_TARGET_ENTITY", "i32,buf,b,b->b", {call("PLAYER::GET_PLAYER_INDEX", "->i32").i(), target, false, false}).yes() && std::memcmp(target.d, static_cast<const void*>(&partner), 16) == 0;
    const bool seen = at.ok && on_screen(where, x, y_at) && std::abs(x - 0.5) < (armed ? 0.12 : 0.35);
    status("rush look", fmt("the game says it is them: %s, in the picture: %s", tf(theirs), tf(seen)));
    if (!theirs && !seen)
        return;
    shown_button();
    S.rush_hint = State::RushHint{*rush};
    static const u32 HITS[] = {host::joaat("INPUT_ATTACK"), host::joaat("INPUT_MELEE_ATTACK"), host::joaat("INPUT_MELEE_ATTACK_LIGHT"), host::joaat("INPUT_MELEE_ATTACK_HEAVY")}; // no blow for your partner
    if (shoots)
        for (u32 control : HITS)
            call("PAD::DISABLE_CONTROL_ACTION", "i32,u32,b->", {0, control, true});
    if (!pressed)
        return;
    *rush = !*rush;
    say(*rush ? "rob: told to hurry" : "rob: told to slow down");
    if (S.robbing)
        S.robbing->by_itself = 2, stop_asking(), S.robbing->to_ask.clear(), S.robbing->planned = false; // over things or around them: the ways are other ones now
    constexpr u32 HURRY = 0xEDCB840D; // what your partner says when they wait for you in a robbery (story, Behaviours.Robbery)
    if (*rush && !speaks(my_ped) && !speaks(partner))
        speak(my_ped, partner, HURRY, true);
    if (S.securing)
        return hurry_secure(partner);
    if (S.robbing->now && S.robbing->giving == NEVER && S.robbing->left == S.robbing->full && S.robbing->walking == NEVER && !S.robbing->target)
        rob_thing(partner); // on their way: again, at the new speed
}

static void sync_rob()
{
    S.part = "rob";
    const bool r2 = is_down(ROB), pressed = r2 && !S.r2_down;
    S.r2_down = r2;
    if (S.broken["rob"]) {
        S.rows.erase(ROB), S.robbing.reset();
        return;
    }
    if (!S.on["rob"]) {
        S.rows.erase(ROB);
        if (S.robbing)
            end_robbing("switched off");
        S.part = "rush"; // it goes with the security too
        S.rush_hint.reset();
        if (S.securing && !S.broken["rush"])
            sync_rush(player_ped(), partner_now());
        return;
    }
    const Handle my_ped = player_ped(), partner = partner_now();
    if (S.menu_opened) {
        std::string why;
        if (host::mission() || in_cutscene() || swapping() || !who(player_is()))
            why = "not in missions and cutscenes";
        else if (!exists(my_ped) || partner == my_ped || !alive(partner))
            why = "your partner is not here";
        else if (in_vehicle(my_ped) || in_vehicle(partner))
            why = "one of you is in a vehicle";
        else if (!S.robbing) {
            const u32 site = store_here(my_ped);
            const std::vector<Thing> things = site ? things_left(site) : std::vector<Thing>{};
            std::string counts;
            for (int kind : {1, TILL, 4, 5, 7, 8, CASE, 14})
                counts += fmt(" %d:%d", kind, site ? call("SCRIPT::_GET_ENTITY_FIXTURE_TYPE_COUNT", "u32,i32->i32", {site, kind}).i() : 0);
            status("rob site", fmt("%08X, things by kind%s, %d with something in it", site, counts.c_str(), static_cast<int>(things.size())));
            if (things.empty() && (site == 0 || !loose_here(site)))
                why = site ? "nothing left here" : "no store here";
        }
        if (why.empty())
            S.rows[ROB] = S.robbing ? "STOP ROBBING" : rob_words(store_here(my_ped));
        status("rob", why.empty() ? (S.robbing ? "offered: stop" : "offered") : "not offered: " + why);
    } else if (S.menu_open && S.made.count(ROB) && !S.secure_page) { // that page borrows the button
        if (pressed) {
            say("rob: ordered from the menu");
            S.rows.erase(ROB);
            S.last_status.erase("rob");
            order_rob(my_ped);
        }
    } else if (!S.menu_open && S.made.count(ROB)) {
        S.rows.erase(ROB);
        S.last_status.erase("rob");
    }
    S.part = "rush"; // a part of its own: when it fails, the robbery goes on
    if (!S.broken["rush"])
        sync_rush(my_ped, partner);
    else
        S.rush_hint.reset();
    S.part = "rob";
    if (!S.robbing) {
        if (S.clock >= S.next_watch && alive(partner) && partner != my_ped && !in_cutscene()) { // where their bags go when no one looks
            S.next_watch = S.clock + 0.5;
            const std::string bags = bag_list(bags_of(partner, true));
            status("partner bags", fmt("%s%s", bags.empty() ? "none" : bags.c_str(), in_vehicle(partner) ? ", in a vehicle" : ""));
        }
        return;
    }
    bool other = false;
    for (const char* button : {"A", "B", "X", "Y", "LB"})
        other = other || host::pad_down(button);
    if (S.menu_open && !S.crims && other)
        return end_robbing("another order", false);
    if (host::mission() || swapping())
        return end_robbing(host::mission() ? "a mission" : "you switch characters", false);
    if (!in_cutscene())
        sweep(partner);
    if (S.robbing->now && !in_cutscene())
        scout(partner); // every time: ten times a second it wasn't through before they left some cases
    if (S.clock >= S.robbing->next && !in_cutscene()) {
        S.robbing->next = S.clock + 0.1;
        follow_robbing(my_ped, partner);
    }
}

#include "security.hpp"
#include "tills.hpp"
#include "survey.hpp"
#include "live_map.hpp"
#include "layouts.hpp"
#include "crims_menu.hpp"

// main ------------------------------------------------------------------------------------------

static void reset()
{
    lower_limits();
    drop_side();
    S.rush_hint.reset();
    release_look();
    S.change.reset(), S.dressing.reset(), S.mine_before.reset(), S.mine_changed = false;
    S.handing.reset(), S.bags_seen.clear();
    S.stowing.reset(), S.boot_seen.reset();
    end_masking();
    S.mask_event.reset(), S.my_mask.reset(), S.items_seen = NEVER;
    S.fetch.reset(), S.my_guns.reset(), S.stowed.reset();
    S.my_slots.clear(), S.stow[1].reset(), S.stow[2].reset();
}

static bool busy()
{
    const bool mission = host::mission(), cutscene = in_cutscene(), swap = swapping();
    status("game", fmt("mission=%s cutscene=%s swap=%s", tf(mission), tf(cutscene), tf(swap)));
    if (mission || swap)
        reset(); // not for a cutscene: the trunk itself can raise that flag, also while you change there
    return mission || cutscene || swap;
}

static void run(const std::string& half)
{
    S.part = half;
    const bool asked = (half == "clothes" && (S.forced || S.change || S.dressing)) || (half == "loot" && (S.forced_bag || S.handing)) || (half == "boot" && (S.forced_stow || S.stowing));
    const bool on = S.on[half] || (half == "clothes" && S.on["always"]);
    if ((!on && !asked) || S.broken[half])
        return;
    const u32 me = player_is();
    if (me != S.played) {
        S.played = me;
        reset();
    }
    if (!who(me) || busy()) {
        if (half == "loot" && S.forced_bag) {
            S.forced_bag = false;
            show("Can't hand over a bag right now");
        } else if (half == "boot" && S.forced_stow) {
            S.forced_stow = false;
            show("Your partner can't stow bags right now");
        }
        return;
    }
    const Handle my_ped = player_ped();
    if (!exists(my_ped))
        return;
    const Handle ped = call("PLAYER::_GET_PARTNER_PED", "->h").h();
    const bool there = exists(ped) && ped != my_ped;
    const bool dead = there && call("ENTITY::IS_ENTITY_DEAD", "h->b", {ped}).yes();
    const bool close = there && near_to(my_ped, ped, NEAR_PARTNER);
    status("partner", fmt("there=%s dead=%s close=%s", tf(there), tf(dead), tf(close)));
    std::optional<Handle> partner_ped;
    if (there && close && !dead)
        partner_ped = ped;
    const u32 partner = me == JASON ? LUCIA : JASON;
    if (half == "clothes")
        sync_clothes(me, my_ped, partner, partner_ped);
    else if (half == "trunk")
        sync_trunk(me, my_ped, partner, partner_ped);
    else if (half == "loot")
        sync_loot(my_ped, partner_ped);
    else if (half == "boot")
        sync_boot(my_ped, partner_ped);
    else if (half == "masks")
        sync_masks(me, my_ped, partner, partner_ped);
}

// The game log warns about stutter but not what it was: this names the part of this mod that took long.
template <class F> static void timed(const char* what, F f)
{
    const double before = host::seconds();
    f();
    const double took = host::seconds() - before;
    S.speed_parts[what] += took;
    if (took > 0.004 && S.clock >= S.slow_after) {
        S.slow_after = S.clock + 20;
        say(fmt("slow: %s took %.1f ms", what, took * 1000));
    }
}

// For the log: how many frames a second there are and what this mod takes of them, in first and in third person. Once a minute, and when
// the view changes.
static void note_speed()
{
    const double now = host::seconds(), gone = now - S.speed_at;
    S.speed_at = now;
    if (S.menu_moved != S.speed_first || S.speed_time >= 60) {
        if (S.speed_time >= 5 && debugging()) {
            std::vector<std::pair<double, std::string>> parts;
            double all = 0;
            for (const auto& [what, took] : S.speed_parts)
                all += took, parts.emplace_back(took, what);
            std::sort(parts.rbegin(), parts.rend());
            std::string most;
            for (size_t i = 0; i < parts.size() && i < 4; i++)
                most += fmt("%s%s %.3f", i ? ", " : "", parts[i].second.c_str(), parts[i].first * 1000 / S.speed_frames);
            say(fmt("speed: %s, %.0f s, %.1f frames a second, this mod %.3f ms a frame: %s", S.speed_first ? "first person" : "third person", S.speed_time, S.speed_frames / S.speed_time, all * 1000 / S.speed_frames, most.c_str()));
        }
        S.speed_parts.clear(), S.speed_time = 0, S.speed_frames = 0, S.speed_first = S.menu_moved;
    }
    if (gone > 0 && gone < 0.5) // not the pause menu or a loading screen
        S.speed_time += gone, S.speed_frames++;
}

static void mod_start()
{
    S = State{};
    S.first_known = host::get("bottom_first");
    for (auto& [key, value] : S.on)
        value = key != "debug" && host::get(key); // that one is for testing: always off at the start
    if (host::get("seat_apart")) // the mod or the game stopped while your partner waited in a car
        S.mend_at = 5;
    read_binds();
    make_menu();
    show_binds();
    host::remove_all("way_"); // up to 1.12.12 the same way in was kept for every visit
    say(std::string("Better Crims ") + VERSION + " loaded");
}

// While they have an order they don't react to anything around them. When the mod is taken out or the game stops in the middle of it, that is
// put right the next time.
static void mend_partner()
{
    const bool busy = S.robbing || S.securing;
    if (S.order_noted == -1) {
        std::string was;
        S.mend_partner = !host::get("order_runs", was) || was == "yes";
    }
    if (S.order_noted != busy)
        S.order_noted = busy, host::set("order_runs", std::string(busy ? "yes" : "no"));
    if (!S.mend_partner || S.broken["mend"])
        return;
    S.part = "mend";
    const Handle partner = partner_now();
    if (busy)
        S.mend_partner = false;
    if (busy || !exists(partner) || partner == player_ped() || host::mission() || in_cutscene() || swapping())
        return;
    S.mend_partner = false;
    call("PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS", "h,b->", {partner, false});
    call("PED::SET_PED_CAN_RAGDOLL", "h,b->", {partner, true});
    call("PED::_CLEAR_PED_COMBAT_STANCE", "h->", {partner});
    call("ENTITY::_REMOVE_ALL_NO_COLLISION_ENTITIES", "h->", {partner});
    call("PED::SET_PED_CONFIG_FLAG", "h,i32,b->", {partner, NOT_AROUND_PEOPLE, false});
    allow_guns(partner, true);
    if (S.on["plant"])
        lost_bomb(partner);
    say("order: your partner reacts to things again, in case an order was cut off");
}

static void mod_tick(double dt)
{
    S.clock += dt;
    if (S.clock >= S.next_stats) {
        S.next_stats = S.clock + 300;
        std::string text;
        if (debugging() && host::slowest(text))
            say("slowest scripts: " + text);
    }
    for (int n = 0; n < 10 && !S.queue.empty(); n++) {
        host::log(S.queue.front());
        S.queue.pop_front();
    }
    host::menu_poll();
    if (!host::available())
        return;
    note_speed();
    S.part = "game";
    if (!in_cutscene())
        S.awake += dt;
    timed("wheel", sync_wheel);
    shown_button(), ask_key();
    sync_page();
    timed("first person", sync_first);
    timed("fov", sync_fov);
    timed("wall", sync_wall);
    timed("menu", sync_menu);
    timed("seat", sync_seat);
    timed("tills", sync_tills);
    timed("rob", sync_rob);
    timed("mend", mend_partner);
    timed("planted", sync_planted);
    timed("secure", sync_secure);
    timed("quiet gun", sync_quiet_gun);
    timed("glow", sync_glow);
    timed("glow_things", sync_shine);
    timed("glow_door", sync_shine_door);
    timed("glow_loot", sync_shine_loot);
    timed("glow_clock", sync_picture_clock);
    timed("shots", watch_shots);
    timed("scout", sync_scouting);
    timed("crims", sync_crims);
    timed("manners", sync_manners);
    timed("survey", sync_survey);
    timed("bomb_test", sync_bomb_test);
    timed("blow_test", sync_blow_test);
    timed("map", sync_map);
    timed("layouts", sync_layouts);
    timed("debug", [] { look_at_robbing(), look_where(); });
    // the first seconds let VISE fetch the game's font and buttons; after that it only runs while something is drawn
    if (S.notice && S.clock - S.notice->from > notice_time(S.notice->text))
        S.notice.reset();
    if (S.kit_ok && (S.view || S.notice || S.alert || !S.made.empty() || S.rush_hint || !S.facts.empty() || S.drawn || S.clock < 30)) {
        S.drawn = S.view.has_value() || S.notice || S.alert || !S.made.empty() || S.rush_hint || !S.facts.empty();
        timed("drawing", [&] { S.kit_ok = ui::tick(dt, draw_all); });
        if (!S.kit_ok)
            say("wheel: drawing failed, messages are used instead");
    }
    if (S.clock >= S.next_trunk) {
        S.next_trunk = S.clock + 0.3;
        timed("trunk", [] { run("trunk"); });
    }
    if (S.clock >= S.next_clothes) {
        S.next_clothes = S.clock + (S.dressing ? 0 : 0.5);
        timed("clothes", [] { run("clothes"); });
    }
    if (S.clock >= S.next_loot) {
        S.next_loot = S.clock + (S.handing ? 0.1 : 0.25);
        timed("loot", [] { run("loot"); });
    }
    if (S.clock >= S.next_boot) {
        S.next_boot = S.clock + (S.stowing ? 0.1 : 0.3);
        timed("boot", [] { run("boot"); });
        timed("masks", [] { run("masks"); });
    }
}

#ifdef BETTER_CRIMS_TEST
#include "../tests/test_host.hpp"
#else
#include "host_vise.hpp"
#endif
