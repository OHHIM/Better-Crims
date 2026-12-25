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
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <deque>
#include <initializer_list>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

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
namespace host {
bool available();
bool call(const char* name, const char* sig, const Arg* args, size_t n, Ret& out, std::string& why);
bool read(u64 at, void* to, size_t size, bool store);
bool starts(u64 at, const char* bytes); // is that code of the game still what it was?
u64 run(u64 at, u64 a, u64 b); // calls a function of the game
void log(const std::string& line);
double seconds();
void subtitle(const std::string& text);
bool mission();
bool get(const std::string& key, std::string& value);
bool get(const std::string& key);
void set(const std::string& key, const std::string& value);
void set(const std::string& key, bool value);
void remove(const std::string& key);
bool key_down(const char* name);
bool pad_down(const char* name);
double pad_axis(const char* name);
std::string pad_type();
std::string pad_about();
u32 joaat(const std::string& text);
bool slowest(std::string& text);
void menu_begin(const char* id, const char* title, const char* about);
void menu_toggle(const char* id, const char* label, const char* about, bool value);
void menu_action(const char* id, const char* label, const char* about);
void menu_end();
void menu_poll();
} // namespace host

// Drawing, in units of a screen that is 1080 high.
namespace ui {
bool ready();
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
void label(const std::string& text, double left, double top, double size); // like the words of a hint, from the left
} // namespace ui

constexpr const char* VERSION = "1.8.7";
constexpr u32 JASON = 0x072B3FF4, LUCIA = 0xD058819F;
constexpr u32 LONGARM = 0x92D62A42; // joaat("longarm"), what the game calls every long gun
constexpr int SLOT_1 = 9, SLOT_2 = 10; // where the two long guns are carried: the wheel's left tile, its bottom tile
constexpr u32 SAVED = 0xCBE62F7C; // marks an outfit the player saved
constexpr u32 RECOGNISED = 3; // the police know this person in these clothes; 1 = they don't
constexpr u64 STORE_RVA = 0x78ABA10, RECORD_SIZE = 0x948; // the game's outfit store
constexpr double NEAR_PARTNER = 15, NEAR_VEHICLE = 8; // metres
constexpr double NEVER = -100;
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
struct Change { u32 character; double by; bool forced; bool waiting; int same; double load_by = 0, again = 0; }; // same: outfits in a row that changed nothing; load_by, again: clothes of it are being loaded
struct Dressing { u32 character; Handle ped; Outfit outfit; std::optional<int> look; std::vector<u64> body; Change todo; double by; std::optional<Worn> before; std::optional<double> check_at; };
struct Bag { Guid id; Handle entity; const char* where; int fill; };
struct Handing { std::optional<Guid> id; bool forced; double by; std::optional<double> sent; std::set<Guid> theirs; std::string mine, why; };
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

struct Seating { Handle vehicle; bool shuffle; double from, by, next; bool apart = false; int asked = 1, back = 0; double sat = NEVER, other = NEVER; }; // apart: taken out of your group; other: when you ordered something else

struct State {
    std::map<std::string, bool> on{{"trunk", false}, {"clothes", false}, {"always", false}, {"loot", false}, {"boot", false}, {"masks", false}, {"first", false}, {"seat", false}}; // off until you turn them on
    bool r3_down = true; // R3 while aiming
    int look = THIRD;
    bool optic = false;
    double aimed = NEVER, leave_first = NEVER, click_till = NEVER;
    bool wall = false; // right in front of you in first person: you can't shoot
    double next_wall = 0;
    int no_wall = 0;
    double l3_at = NEVER, r3_at = NEVER, click_at = NEVER, tap_from = NEVER; // left stick with the right one is Focus, not a click for the view
    bool game_down = false, blocking = false;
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
    bool menu_open = false, l2_down = true, keep_l2 = false;
    double right_from = NEVER, right_at = NEVER; // D-pad right: held since, last seen down
    u32 prompt_kind = 0; // the definition it is made from
    size_t l2_try = 0; // which of L2 it gets
    uint16_t l2_state = 0;
    bool compared = false;
    int prompt = 0; // ours in your partner's menu, 0 when it isn't there
    std::string prompt_words;
    bool draw_prompt = false; // the game doesn't show it, so this draws it
    double prompt_from = NEVER;
    bool placed = false; // the game was told where ours goes
    Handle moved_over; // the vehicle your partner drives by the game's order, while L2 had them move over
    int drive_prompt = 0; // "You drive" for them, when the game doesn't have it in the menu then
    bool cross_down = false;
    double menu_at = 0; // when the menu opened
    double wheel_by = NEVER; // on their way back to the wheel
    u32 l2_number = 0; // of L2 among the game's controls
    Handle speaker, listener; // who answers whom, when the first line is over
    u32 answer = 0;
    double answer_from = 0;
    bool other_down = false;
    std::optional<Seating> seating;
    bool call_out = false, mend_group = true;
    double mend_at = NEVER; // when to see to it that your partner follows you again
    double next_seating = 0;
    // main
    double next_trunk = 0, next_clothes = 0, next_loot = 0, next_boot = 0, slow_after = 0, next_stats = 10;
    u32 played = 0;
    bool drawn = false;
};
static State S;

static void say(const std::string& text)
{
    if (S.queue.size() < 300)
        S.queue.push_back(("[BC] " + text).substr(0, 250));
}

// Why the mod is or isn't acting, logged when it changes.
static void status(const std::string& key, const std::string& text)
{
    if (S.last_status[key] != text) {
        S.last_status[key] = text;
        say(key + ": " + text);
    }
}

static void show(const std::string& text) { host::subtitle(text); }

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
            show("Better Crims: " + S.part + " turned off, see vise.log");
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
constexpr const char *BUTTON = "TRIANGLE", *KEY = "F", *EQUIP_BUTTON = "DPAD_LEFT", *EQUIP_KEY = "LEFT";
static const char* const KEYS[] = {"LEFT", "W", "A", "S", "D", "F", "Q", "E", "TAB", "SPACE", "SHIFT", "MOUSE1", "MOUSE2"};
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
    if (std::any_of(std::begin(KEYS), std::end(KEYS), host::key_down))
        S.on_keys = 1, S.last_key = S.clock;
    else if (S.clock - S.last_key > 0.3 && (std::any_of(std::begin(PAD), std::end(PAD), host::pad_down) || std::abs(host::pad_axis("LX")) > 0.3 || std::abs(host::pad_axis("LY")) > 0.3))
        S.on_keys = 0;
    const std::string pad = host::pad_type();
    // "generic" is what it says for a DualSense here: an Xbox pad is known to XInput, a DualSense isn't
    S.button = S.on_keys == 1 || pad == "none" ? "key" : pad == "xbox" || pad == "nintendo" ? "y" : "triangle";
    status("button", S.button + " (pad " + pad + ", " + host::pad_about() + ")");
    return S.button;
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
    const bool set = host::pad_down(BUTTON) || host::key_down(KEY);
    const bool equip = host::pad_down(EQUIP_BUTTON) || host::key_down(EQUIP_KEY);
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
static double draw_hint(const char* text, double right, const std::string& picture, bool lit)
{
    const double left = ui::hint(picture.c_str(), text, !lit, right, ROW_TOP);
    const double x = right - 15, y = ROW_TOP + 9;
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
    } else if (picture == "key" || picture == "left_key") {
        ui::round_rect(x - 14, y - 14, 28, 28, 6, INK);
        ui::round_rect(x - 12, y - 12, 24, 24, 4, color);
        if (picture == "key") {
            ui::text(KEY, x, y - 7, ui::cap_size(14), INK);
        } else {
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
    const char* dpad = v.button == "key" ? "left_key" : v.button == "y" ? "btn_dpad_left" : "ps_left";
    const double left = draw_hint(words, ui::width() - ROW_LEFT, dpad, v.equip == "ready");
    draw_hint(v.preferred ? "CLEAR PREFERRED" : "SET AS PREFERRED", left, v.button == "y" ? "btn_y" : v.button, v.longgun);
    if (v.slot != 0 && v.preferred) {
        const std::string text = "PREFERRED FOR SLOT " + std::to_string(v.slot);
        const double size = ui::cap_size(15), middle = ui::width() / 2;
        const double edges[5][2] = {{-1.5, -1.5}, {1.5, -1.5}, {-1.5, 1.5}, {1.5, 1.5}, {0, 0}}; // a dark edge, then the words
        for (const auto& d : edges)
            ui::text(text, middle + d[0], 578 + d[1], size, d[0] == 0 ? PINK : EDGE);
    }
}

// The row of the passenger seat in your partner's menu, in the look of the others: button, words.
static void draw_all()
{
    draw_wheel();
    if (!S.draw_prompt || S.prompt == 0)
        return;
    const double x = ui::width() - 249, y = 935; // over the two faces, in line with the R1 beside them
    ui::round_rect(x - 17, y - 14, 34, 28, 7, INK);
    ui::round_rect(x - 15, y - 12, 30, 24, 5, WHITE);
    ui::text(S.button == "triangle" ? "L2" : "LT", x, y - 7, ui::cap_size(14), INK);
    ui::label(S.prompt_words, x + 24, y - 8.5, ui::cap_size(17));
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
using Record = Buf<256>;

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
            show(std::string(who(partner)) + "'s " + name_of(last.weapon) + " got lost: load your last save");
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

// The next saved outfit after the one they wear, wrapping round, that the law doesn't recognise.
static std::optional<Outfit> next_outfit(u32 character, Handle ped, std::string& why)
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
        if (o.saved && o.handle != 0 && (o.handle & 0xFFFF) != 0xFFFF) {
            saved.push_back(o);
            if (o.hash == now)
                at = o.number;
        }
    }
    std::stable_sort(saved.begin(), saved.end(), [&](const Outfit& a, const Outfit& b) {
        return (a.number > at) != (b.number > at) ? a.number > at : a.number < b.number;
    });
    for (const Outfit& o : saved)
        if (o.hash != now && !recognised(ped, static_cast<int>(o.handle)))
            return o;
    why = saved.empty() ? "no saved outfits" : "the police recognise every saved outfit";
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
constexpr double LOAD_WAIT = 20;
static std::optional<int> put_together(u32 character, Handle ped, const Outfit& outfit, std::vector<u64>& body, std::string& why)
{
    const Ret made = call("MISC::_REQUEST_OUTFIT_COLLECTION", "->i32");
    if (!made.ok) {
        why = "no room for it";
        return std::nullopt;
    }
    const int look = made.i();
    if (call("MISC::_COPY_APPEARANCE_OF_PED_TO_OUTFIT_COLLECTION", "h,i32->b", {ped, look}).yes())
        body = items_in(look);
    if (body.size() < BODY_MIN) { // not there on the ped: take the one the game keeps
        const Ret kept = call("PERSCHAR::_GET_HANDLE_OF_PERSCHAR_OUTFIT", "u32,u32->i32", {character, BODY});
        const std::vector<u64> list = kept.ok && (kept.u() & 0xFFFF) != 0xFFFF ? items_in(kept.i()) : std::vector<u64>{};
        if (list.size() >= BODY_MIN) {
            for (const u64 item : list)
                call("MISC::_INSERT_OUTFIT_COLLECTION_ITEM", "i32,u64->b", {look, item});
            body = items_in(look);
        }
    }
    const std::vector<u64> clothes = items_in(static_cast<int>(outfit.handle));
    if (body.size() < BODY_MIN) {
        why = "their body could not be read";
    } else if (clothes.empty()) {
        why = "the outfit is empty";
    } else {
        for (const u64 item : clothes)
            call("MISC::_INSERT_OUTFIT_COLLECTION_ITEM", "i32,u64->b", {look, item});
        const std::vector<u64> list = items_in(look);
        const std::set<u64> have(list.begin(), list.end());
        int missing = 0;
        for (const std::vector<u64>* part : {&std::as_const(body), &clothes})
            for (const u64 item : *part)
                missing += have.count(item) ? 0 : 1;
        if (missing > 0)
            why = std::to_string(missing) + NOT_LOADED;
    }
    say(fmt("clothes: %s's body has %d items, outfit %u has %d", who(character), static_cast<int>(body.size()), outfit.number, static_cast<int>(clothes.size())) + (why.empty() ? "" : ": " + why));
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
        if (S.clock < *d.check_at)
            return;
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
            show("Something went wrong with " + name + "'s look: load your last save. Clothes turned off.");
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
                show(name + "'s clothes did not change: clothes turned off, see vise.log");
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
    release_look();
    d.check_at = S.clock + 3;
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
    const auto outfit = next_outfit(todo.character, ped, why);
    if (!outfit) {
        say("clothes: " + name + ": " + why);
        show(name + " can't change: " + why);
        return true;
    }
    std::vector<u64> body;
    const auto look = put_together(todo.character, ped, *outfit, body, why);
    if (!look && why.find(NOT_LOADED) != std::string::npos && (todo.load_by == 0 || S.clock < todo.load_by)) {
        if (todo.load_by == 0)
            todo.load_by = S.clock + LOAD_WAIT, todo.by = std::max(todo.by, todo.load_by + 1);
        call("VISE::_LOAD_OUTFIT_COLLECTION", "i32->b", {static_cast<int>(outfit->handle)}); // only loads; it is the game's, so it is never released
        todo.again = S.clock + 1;
        return false;
    }
    if (!look) {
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
    if (S.mine_changed) {
        S.mine_changed = false;
        const auto now = worn_by(my_ped, true);
        if (now && now->hot)
            say("clothes: the police recognise your new clothes, so your partner stays as they are");
        else
            S.change = Change{partner, S.clock + 60, false, false, 0};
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

static std::optional<Bag> read_bag(Handle entity, const char* where)
{
    if (!exists(entity))
        return std::nullopt;
    const Ret kind = call("ENTITY::_GET_CARRIABLE_ENTITY_CARRY_TYPE", "h->i32", {entity});
    if (!kind.ok || kind.i() != STASH_BAG)
        return std::nullopt;
    Buf<16> inventory;
    Guid guid;
    call("ENTITY::_GET_INFO_FOR_ITEM_ON_ENTITY", "h,buf,buf->", {entity, inventory, guid});
    if (guid.empty())
        return std::nullopt;
    const int inv = inventory.i(0);
    const Ret kinds = call("INVENTORY::INVENTORY_GET_CHILDREN_IN_SLOT_COUNT", "i32,buf,u32->i32", {inv, guid, LOOT_SLOT});
    if (!kinds.ok)
        return std::nullopt;
    int fill = 0;
    for (int i = 0; i < std::min(kinds.i(), 64); i++) {
        Buf<64> item;
        if (call("INVENTORY::_INVENTORY_GET_CHILDREN_IN_SLOT_ITEM", "i32,buf,u32,i32,buf->b", {inv, guid, LOOT_SLOT, i, item}).yes())
            fill += size_of(item.u(0x10)) * item.i(0x30);
    }
    Buf<64> record;
    if (call("INVENTORY::INVENTORY_GET_INVENTORY_ITEM", "i32,buf,buf,b->b", {inv, guid, record, false}).yes())
        S.bag_items.insert(record.u(0x10));
    return Bag{guid, entity, where, fill};
}

static std::vector<Bag> bags_of(std::optional<Handle> ped)
{
    std::vector<Bag> list;
    if (!ped)
        return list;
    const std::optional<Bag> all[] = {
        read_bag(call("ENTITY::_GET_ENTITY_ATTACHED_TO_PED_LEFT_HAND", "h->h", {*ped}).h(), "left hand"),
        read_bag(call("ENTITY::_GET_ENTITY_ATTACHED_TO_PED_RIGHT_HAND", "h->h", {*ped}).h(), "right hand"),
        read_bag(call("ENTITY::_GET_ENTITY_ATTACHED_AT_SLOT", "h,u32->h", {*ped, DUFFLE_BACK}).h(), "back"),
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
    else if (!partner_ped)
        why = "your partner is not with you";
    else if (!may_give(my_ped, *partner_ped))
        why = "your partner can't take another bag";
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
    h.sent = S.clock;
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
static std::vector<Handle> vehicles_near(Handle my_ped, double metres)
{
    constexpr int VEHICLES = 2;
    std::vector<Handle> list;
    const Ret here = call("ENTITY::GET_ENTITY_COORDS", "h,b->v3", {my_ped, true});
    if (!here.ok)
        return list;
    const Ret set = call("ITEMSETS::CREATE_ITEMSET", "b->i32", {true});
    if (!set.ok || !call("ITEMSETS::IS_ITEMSET_VALID", "i32->b", {set.i()}).yes())
        return list;
    std::vector<std::pair<double, Handle>> found;
    const int many = std::min(call("ENTITY::_GET_ENTITIES_NEAR_POINT", "v3,f32,i32,i32->i32", {here.h(), metres, set.i(), VEHICLES}).i(), 32);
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

static void menu_event(const std::string& id, bool value)
{
    if (id == "dress") {
        S.forced = true, S.broken["clothes"] = false;
    } else if (id == "bag") {
        S.forced_bag = true, S.broken["loot"] = false;
    } else if (id == "stowbag") {
        S.forced_stow = true, S.broken["boot"] = false;
    } else if (S.on.count(id)) {
        S.on[id] = value;
        S.broken[id == "always" ? "clothes" : id] = false;
        host::set(id, value);
        say(id + (value ? " on" : " off"));
    }
}

static void make_menu()
{
    host::menu_begin("better_crims", "Better Crims", "Your partner's guns and clothes follow yours.");
    host::menu_toggle("trunk", "Take long guns from the trunk", "They take out the gun you set for that slot: play as them and press Triangle (Y, F) in the trunk wheel. D-pad left takes out your own.", S.on["trunk"]);
    host::menu_toggle("clothes", "Change out of known clothes", "When you change at your vehicle into clothes the police don't recognise, and they know your partner's, your partner puts on a saved outfit they don't.", S.on["clothes"]);
    host::menu_toggle("always", "Always change with you", "Every time you change at your vehicle into clothes the police don't recognise, your partner puts on a saved outfit they don't, also when their own clothes are fine. Works with or without the switch above.", S.on["always"]);
    host::menu_action("dress", "Change partner's outfit now", "Your partner puts on their next saved outfit the police don't recognise. Stand next to them.");
    host::menu_toggle("masks", "Hat and glasses with a gaiter", "You put on a full mask, your partner a gaiter or bandana: they also put on the hat and glasses they wore last. You take your mask off: all of theirs comes off.", S.on["masks"]);
    host::menu_toggle("loot", "Hand over full bags", "The moment you fill your stash bag, you hand it to your partner. Not in missions.", S.on["loot"]);
    host::menu_action("bag", "Hand over your bag now", "Gives a stash bag, from your hand or your back, to your partner. Stand next to them.");
    host::menu_toggle("boot", "Partner stows bags too", "When you put a stash bag in the boot, your partner puts theirs in as well.", S.on["boot"]);
    host::menu_action("stowbag", "Partner stows their bags now", "Your partner puts their stash bags in the boot of the vehicle nearest to you.");
    host::menu_toggle("first", "First person with R3", "Click R3 to go to first person and back. While you aim it goes round: third person, down the sights or scope, first person. Hold R3 to look behind.", S.on["first"]);
    host::menu_toggle("seat", "Send partner to the passenger seat", "Hold D-pad right for your partner's menu and press L2: they get into the passenger seat of the last car you used and wait for you. L2 again: they get out. Not in missions.", S.on["seat"]);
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
static void show_first(bool on) { call("CAMERA::_SET_VIEW_MODE_FIRST_PERSON", "b->", {on}); }

static void go_to(int view, const char* why)
{
    static const char* const NAMES[] = {"third person", "down the sights", "first person"};
    S.look = view;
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
    const bool down = host::pad_down("R3"), pressed = down && !S.r3_down;
    S.r3_down = down;
    if (down)
        S.r3_at = S.clock;
    if (host::pad_down("L3"))
        S.l3_at = S.clock;
    const bool left = S.clock - S.l3_at < 0.2;
    if (S.broken["first"])
        return;
    if (!S.on["first"]) {
        if (S.look != THIRD) {
            S.look = THIRD;
            show_first(false);
        }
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
    const bool aiming = S.clock - S.aimed < 0.35; // it flickers while you reload
    static const u32 RAISE = host::joaat("INPUT_ACCURATE_AIM");
    const bool game = aiming && call("PAD::IS_CONTROL_PRESSED", "i32,u32->b", {0, RAISE}).yes(), seen = game && !S.game_down;
    S.game_down = game;

    if (aiming) {
        S.tap_from = NEVER;
    } else if (S.tap_from != NEVER) {
        const bool free = !in_vehicle(ped) && !in_cutscene() && !swapping() && !any_wheel();
        if (!free || S.clock - S.tap_from > 0.3) {
            S.tap_from = NEVER; // held: look behind
            say(free ? "first: R3 held, that is look behind" : "first: R3 not used here");
        } else if (!down) { // never block INPUT_LOOK_BEHIND meanwhile: the game only starts it on a fresh press
            S.tap_from = NEVER;
            go_to(S.look == FIRST ? THIRD : FIRST, ", not aiming");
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

// Your partner's menu (hold D-pad right) is a row of prompts, each on a button of its own (story f_8eb15). L2 is free there, so
// this adds one more. While the menu is open the game only shows the prompts of one list (interaction_slots, 0x215AE687). The
// definitions for L2 are not on it, but one is that the menu has as a spare: like its Square one, and used by no script at all.
// Every prompt has its own copy of its button, so ours is made from the spare and then given L2, with the function the game has
// for that. The number of a button is its place in the game's list of controls, so L2 is looked up there.
//
// The order is the game's own for "get in as a passenger" (story f_2bc098, f_2bc15a), but for the front seat instead of any: the
// same time, speeds and flags, asked again when it got lost. Someone who follows you gets out again when you are not in a vehicle
// yourself. So, as "You Drive" does (story f_1e093f, f_162181, f_1e07f1), your partner is taken out of your group, sits still,
// and is put back into it when you get in or want something else.
constexpr u32 SPARE_PROMPT = 0x61B352B4; // INPUT_SCRIPT_RLEFT
// Which definitions to make ours from: a row the menu has itself but doesn't use at the moment, else the spare.
constexpr u32 PROMPT_KINDS[] = {0x2FE1502C, 0x4556828D, SPARE_PROMPT};
// Controls that are L2, best first, by the name in the game's list and the one scripts use: INPUT_CONTEXT_LT, INPUT_SCRIPT_LT,
// INPUT_FRONTEND_LT. A row whose control is switched off is refused (0x36D9460, reason 20), and the menu leaves these off.
constexpr u32 L2[][2] = {{0x9E904270, 0xC13A6564}, {0xE18A79DA, 0x2B314A1E}, {0x373DADF5, 0x51104035}};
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
constexpr u32 PROMPT_KIND = 0x24, PROMPT_STATE = 0x78, PROMPT_BUTTON = 0x2E8; // in a prompt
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

static void end_seating(const std::string& why, double wait = 0)
{
    say("seat: over, " + why);
    if (S.seating->apart || S.seating->sat != NEVER)
        S.mend_at = S.clock + wait, S.mend_group = S.seating->apart;
    S.seating.reset();
}

// the vehicle

// Can your partner sit next to the wheel of this one?
static bool has_place(Handle vehicle, Handle partner)
{
    if (!exists(vehicle) || !call("VEHICLE::IS_VEHICLE_DRIVEABLE", "h,b,b->b", {vehicle, false, false}).yes())
        return false;
    if (call("VEHICLE::GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS", "h->i32", {vehicle}).i() < 1 || !call("VEHICLE::IS_VEHICLE_SEAT_FREE", "h,i32->b", {vehicle, FRONT}).yes())
        return false;
    const Handle driver = call("VEHICLE::GET_DRIVER_OF_VEHICLE", "h->h", {vehicle}).h();
    return !driver.valid() || driver == partner; // not next to a stranger
}

// Which vehicle L2 is about: the one your partner drives, else always the one you used last, wherever it is.
static Handle seat_vehicle(Handle my_ped, Handle partner)
{
    if (in_vehicle(partner))
        return seat_of(partner) == WHEEL ? call("PED::GET_VEHICLE_PED_IS_USING", "h,b->h", {partner, false}).h() : Handle{};
    const Handle last = call("PED::_GET_LAST_VEHICLE_PED_WAS_USING", "h->h", {my_ped}).h();
    return exists(last) ? last : call("PLAYER::GET_PLAYERS_LAST_VEHICLE", "->h").h();
}

// the prompt

static void remove_prompt()
{
    if (S.prompt > 0 && call("PLAYER::IS_PLAYER_CONTROL_ON", "i32->b", {S.prompt}).yes()) // it really asks whether a prompt exists
        call("PLAYER::_UNREGISTER_STANDALONE_INTERACTION", "i32->", {S.prompt});
    S.prompt = 0, S.draw_prompt = false;
    if (S.drive_prompt > 0 && call("PLAYER::IS_PLAYER_CONTROL_ON", "i32->b", {S.drive_prompt}).yes())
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

// Gives our prompt L2. Only if everything there is as it should be.
static bool give_l2(int prompt)
{
    const u64 object = prompt_object(prompt);
    u32 kind = 0, now = 0, name = 0, l2 = 0;
    u64 list = 0;
    const auto name_of = [&](u32 number) { return peek(list + u64(number) * CONTROL_SIZE + CONTROL_NAME, &name, 4) ? name : 0; };
    if (object == 0 || !peek(object + PROMPT_KIND, &kind, 4) || !peek(object + PROMPT_BUTTON, &now, 4) || kind != S.prompt_kind) {
        status("seat button", fmt("not given: prompt %s, kind %08X", object ? "found" : "not found", kind));
        return false;
    }
    for (const auto& code : GAME_CODE)
        if (!host::starts(S.image + code.at, code.bytes)) {
            status("seat button", fmt("not given: other code at %X", static_cast<u32>(code.at)));
            return false;
        }
    const u64 controls = host::run(S.image + GET_CONTROLS, 0, 0);
    const u32 square = now & 0xFFFF;
    if (controls == 0 || !peek(controls + 0x308, &list, 8) || name_of(square) == 0) {
        status("seat button", fmt("not given: controls %s, number %u is %08X", controls ? "found" : "not found", square, name));
        return false;
    }
    const auto is_l2 = [&](u32 number) { return name_of(number) == L2[S.l2_try][0] || name == L2[S.l2_try][1]; };
    if (S.l2_number == 0 || !is_l2(S.l2_number)) {
        S.l2_number = 0;
        for (u32 i = 1; i < MOST_CONTROLS && S.l2_number == 0; i++)
            if (is_l2(i))
                S.l2_number = i;
    }
    l2 = S.l2_number;
    if (l2 == 0) {
        status("seat button", fmt("not given: L2 control %d is not among the controls", static_cast<int>(S.l2_try)));
        return false;
    }
    name_of(l2);
    call("PAD::ENABLE_CONTROL_ACTION", "i32,u32,b->", {0, name, true}); // for this frame
    peek(list + u64(l2) * CONTROL_SIZE + 0x115, &S.l2_state, 2); // on, and why it is off
    const u32 wanted = (now & 0x00FF0000) | l2; // the same pad
    if ((now & 0x00FFFFFF) != wanted) {
        host::run(S.image + ENTER_LOCK, S.image + LOCK, 0);
        host::run(S.image + SET_BUTTON, object, reinterpret_cast<uintptr_t>(&wanted));
        host::run(S.image + LEAVE_LOCK, S.image + LOCK, 0);
    }
    const bool done = peek(object + PROMPT_BUTTON, &now, 4) && (now & 0xFFFF) == l2;
    status("seat button", done ? fmt("L2, number %u, name %08X, state %04X", l2, name, S.l2_state) : std::string("not given: it stayed as it was"));
    return done;
}

// Keeps ours where the others are. The menu floats next to someone: the game says where, a few times a second, and draws the
// prompts of one place as one list. So ours gets the place of one of them.
static void place_prompt()
{
    u64 places = 0, list = 0, place = 0;
    u32 count = 0;
    const char* how = "no place of its own, like the others";
    if (image_base() != 0 && peek(S.image + PLACES, &places, 8) && peek(places + 0x7CB4, &count, 4) && peek(places + 0x7CB8, &list, 8))
        for (u32 i = 0; i < std::min(count, 200u); i++) {
            Buf<0xA0> one;
            if (!peek(list + u64(i) * 8, &place, 8) || !peek(place, one.d, 0xA0) || (one.u(0x50) & 4) == 0)
                continue;
            if (std::find(std::begin(MENU_ROWS), std::end(MENU_ROWS), one.u(0x9C)) == std::end(MENU_ROWS))
                continue;
            for (u32 kind : {S.prompt_kind, S.drive_prompt > 0 ? CROSS_PROMPT : 0u}) {
                if (kind == 0)
                    continue;
                call("PLAYER::_ALTER_PLAYER_ACTION_SET_COORDS", "u64,u64,u64,u64,u64,u64,v3->", {u64(kind), u64(0), u64(0), u64(0), u64(0), u64(0), Handle{one.q(0x40), one.u(0x48)}});
                if (!S.placed)
                    call("PLAYER::_ALTER_PLAYER_ACTION_SET_FLAG", "u64,u64,u64,u64,u64,u64,i32,b->", {u64(kind), u64(0), u64(0), u64(0), u64(0), u64(0), 4, false});
            }
            S.placed = true, how = "at the place of the others";
            break;
        }
    status("seat place", how);
}

// A prompt of this kind the game has right now, except ours. 0 for none.
static u64 find_prompt(u32 kind, u64 except = 0)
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
        if (object != except && peek(object + PROMPT_KIND, &is, 4) && is == kind)
            return object;
    }
    return 0;
}

// Makes a prompt one of your partner's menu, as the menu does with its own.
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

// Makes ours, with the L2 control that is next. The game must not have a prompt from the same definition: it would be the same row.
static void next_prompt(Handle my_ped)
{
    for (; S.l2_try < std::size(L2); S.l2_try++) {
        S.prompt_kind = 0;
        for (u32 kind : PROMPT_KINDS)
            if (S.prompt_kind == 0 && find_prompt(kind) == 0)
                S.prompt_kind = kind;
        if (S.prompt_kind == 0)
            break;
        S.l2_number = 0, S.placed = false, S.prompt = new_prompt(S.prompt_kind, my_ped), S.prompt_from = S.clock;
        if (S.prompt != 0 && give_l2(S.prompt)) { // never one with another button
            dress_prompt(S.prompt, S.prompt_words.c_str());
            return;
        }
        remove_prompt();
    }
    S.prompt = -1, S.prompt_from = NEVER, S.draw_prompt = true;
}

static void add_prompt(Handle my_ped, const char* words)
{
    S.prompt_words = words, S.draw_prompt = false;
    if (S.l2_try >= std::size(L2))
        S.l2_try = 0; // what worked is kept
    next_prompt(my_ped);
}

// The first word on a prompt is at 0x70: 1, or the game's reason not to have it. Then more of them, and flags.
static std::string looks(u64 object)
{
    Buf<0x100> o;
    if (object == 0 || !peek(object, o.d, 0x100))
        return "gone";
    return fmt("%08X: %d %d %d %d %d %d, flags %08X %08X %08X %08X %08X, button %d", o.u(0x24), o.i(0x70), o.i(0x74), o.i(0x78), o.i(0x7C), o.i(0x80), o.i(0x84), o.u(0x88), o.u(0x8C),
        o.u(0xD0), o.u(0xD4), o.u(0xD8), [&] { u32 b = 0; peek(object + PROMPT_BUTTON, &b, 4); return static_cast<int>(b & 0xFFFF); }());
}

// Once: how ours differs from a row the game shows.
static void compare(u64 mine, u64 theirs)
{
    constexpr u32 SIZE = 0xC00;
    Buf<SIZE> a, b;
    if (S.compared || mine == 0 || theirs == 0 || !peek(mine, a.d, SIZE) || !peek(theirs, b.d, SIZE))
        return;
    S.compared = true;
    std::string line;
    int lines = 0;
    for (u32 at = 0x20; at < SIZE && lines < 40; at += 4) {
        if (a.u(at) != b.u(at))
            line += fmt(" %X:%X/%X", at, a.u(at), b.u(at));
        if (line.size() > 150 || (at + 4 >= SIZE && !line.empty())) {
            say("seat differs:" + line);
            line.clear(), lines++;
        }
    }
}

// A moment after ours was made: does the game show it? If not, the next definition is tried, and after the last one it is drawn
// in the corner.
static void check_prompt(Handle my_ped)
{
    const bool shown = !call("PLAYER::_IS_INTERACTION_DISABLED", "i32->b", {S.prompt}).yes() && !call("PLAYER::_IS_INTERACTION_INACTIVE", "i32->b", {S.prompt}).yes();
    const u64 object = prompt_object(S.prompt);
    status("seat prompt", fmt("%s, made from %08X", shown ? "shown by the game" : "not shown", S.prompt_kind) + fmt(", L2 control %d", static_cast<int>(S.l2_try)));
    if (shown)
        return;
    say("seat ours  " + looks(object));
    for (u32 kind : MENU_ROWS)
        if (const u64 other = find_prompt(kind, object); other != 0) {
            say("seat theirs " + looks(other));
            compare(object, other);
        }
    remove_prompt();
    S.l2_try++;
    next_prompt(my_ped);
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
    say(fmt("seat: line %08X %s", line, call("AUDIO::PLAY_PED_AMBIENT_SPEECH_NATIVE", "h,buf->b", {ped, p}).yes() ? "said" : "not said"));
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

static void send_in(Handle my_ped, Handle partner, Handle vehicle)
{
    const double speed = chased(my_ped) ? 3.0 : apart(partner, vehicle) > 30 ? 2.0 : apart(partner, vehicle) > 7.5 ? 1.5 : 1.0; // run, jog, walk
    call("TASK::TASK_ENTER_VEHICLE", "h,h,i32,i32,f32,i32->", {partner, vehicle, get_in_time(partner, vehicle), FRONT, speed, GET_IN_FLAGS});
}

static void order_seat(Handle my_ped, Handle partner)
{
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
    if (!has_place(vehicle, partner)) {
        show("No free passenger seat in your last vehicle");
        return;
    }
    const bool shuffle = sits_in(partner, vehicle), following = follows(my_ped, partner);
    const bool was_apart = S.mend_at != NEVER || (S.seating && S.seating->apart); // by an order before this one
    say(fmt("seat: ordered, %s, %s, your partner is %.1f m from the vehicle", shuffle ? "from the wheel" : "on foot", following ? "follows you" : "doesn't follow you", apart(partner, vehicle)));
    if (following)
        leave_group(my_ped, partner);
    S.mend_at = NEVER;
    if (shuffle)
        call("TASK::TASK_SHUFFLE_TO_NEXT_VEHICLE_SEAT", "h,h,i32->", {partner, vehicle, FRONT});
    else
        send_in(my_ped, partner, vehicle);
    talk(my_ped, partner, COME, COME_CHASED);
    S.seating = Seating{vehicle, shuffle, S.clock, S.clock + get_in_time(partner, vehicle) / 1000.0, S.clock + ASK_AGAIN, following || was_apart};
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
    if (!S.menu_open || S.prompt == 0 || !S.moved_over.valid() || S.drive_prompt != 0 || S.clock - S.menu_at < 0.25)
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
    S.placed = false;
}

static void sync_seat()
{
    S.part = "seat";
    const bool right = host::pad_down("DPAD_RIGHT"), l2 = host::pad_down("LT"), pressed = l2 && !S.l2_down;
    S.l2_down = l2;
    if (!right)
        S.right_from = NEVER;
    else if (S.right_from == NEVER)
        S.right_from = S.clock;
    if (S.broken["seat"]) {
        S.prompt = 0, S.menu_open = S.keep_l2 = S.draw_prompt = false, S.seating.reset();
        return;
    }
    if (!S.on["seat"]) {
        remove_prompt();
        S.menu_open = S.keep_l2 = false;
        if (S.seating)
            end_seating("switched off");
        mend();
        return;
    }
    const bool effect = call("GRAPHICS::_IS_ANIMPOSTFX_STACKHASH_PLAYING", "u32->b", {MENU_OPEN[0]}).yes() || call("GRAPHICS::_IS_ANIMPOSTFX_STACKHASH_PLAYING", "u32->b", {MENU_OPEN[1]}).yes();
    // On a controller it is open for as long as you hold the button: the effect may end before that, or fade after it.
    const bool was = S.menu_open;
    if (right)
        S.right_at = S.clock;
    S.menu_open = right ? was || effect : S.on_keys == 1 && S.clock - S.right_at > 1 && effect;
    if (right && !S.menu_open && S.clock - S.right_from > 1)
        status("seat menu", "D-pad right held for a second, but the menu's screen effect is not there");

    if (S.menu_open && !was) {
        status("seat menu", "open");
        S.menu_at = S.clock;
        const bool off = host::mission() || in_cutscene() || swapping() || !who(player_is());
        const Handle my_ped = player_ped(), partner = partner_now();
        const bool waiting = in_vehicle(partner) && seat_of(partner) != WHEEL;
        std::string why;
        if (off)
            why = "not in missions and cutscenes";
        else if (!exists(my_ped) || partner == my_ped || !alive(partner))
            why = "your partner is not here";
        else if (in_vehicle(my_ped))
            why = "you are in a vehicle, the game has an order for that";
        else if (l2)
            why = "L2 was already down";
        else if (!waiting && !exists(seat_vehicle(my_ped, partner)))
            why = "the vehicle you used last is gone";
        if (why.empty())
            add_prompt(my_ped, waiting ? "GET OUT" : in_vehicle(partner) ? "MOVE OVER" : "PASSENGER SEAT");
        status("seat", why.empty() ? "L2 offered" : "no L2: " + why);
    } else if (S.menu_open && S.prompt != 0) {
        const bool done = S.prompt > 0 && call("PLAYER::_GET_HAS_INTERACTION_BEEN_COMPLETED", "i32->b", {S.prompt}).yes();
        const Handle my_ped = player_ped(), partner = partner_now();
        if (pressed || done) {
            say(fmt("seat: L2 (the button %s, the prompt %s)", tf(pressed), tf(done)));
            remove_prompt();
            S.keep_l2 = l2;
            S.last_status.erase("seat");
            if (exists(my_ped) && exists(partner))
                order_seat(my_ped, partner);
        } else if (S.prompt > 0) {
            place_prompt();
            if (!give_l2(S.prompt)) // the game may choose a button again, and Square is another order
                remove_prompt(), S.l2_try++, next_prompt(my_ped);
            if (S.prompt_from != NEVER && S.clock - S.prompt_from > 0.25) {
                S.prompt_from = NEVER;
                check_prompt(my_ped);
            }
        }
    } else if (!S.menu_open && S.prompt != 0) {
        remove_prompt();
        S.last_status.erase("seat");
        S.keep_l2 = l2;
    }
    const bool cross = host::pad_down("A"), chosen = S.menu_open && cross && !S.cross_down;
    S.cross_down = cross;
    back_to_wheel(chosen);
    offer_drive(player_ped());
    // Another order from the menu: the game sees to that one. If nothing comes of it, they follow you again.
    bool other = false;
    for (const char* button : {"A", "B", "X", "Y", "LB"})
        other = other || host::pad_down(button);
    if (S.menu_open && other && !S.other_down && S.seating && S.seating->other == NEVER) {
        S.seating->other = S.clock + (S.seating->sat != NEVER ? 3 : 0);
        say("seat: another button in the menu");
    }
    S.other_down = other;
    if (!l2)
        S.keep_l2 = false;
    if (S.prompt != 0 || S.keep_l2) { // L2 is for the menu now, not for aiming
        static const u32 AIM[] = {host::joaat("INPUT_AIM"), host::joaat("INPUT_INTERACT_LOCKON")};
        for (u32 aim : AIM)
            call("PAD::DISABLE_CONTROL_ACTION", "i32,u32,b->", {0, aim, true});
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

// main ------------------------------------------------------------------------------------------

static void reset()
{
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
    if (took > 0.004 && S.clock >= S.slow_after) {
        S.slow_after = S.clock + 20;
        say(fmt("slow: %s took %.1f ms", what, took * 1000));
    }
}

static void mod_start()
{
    S = State{};
    S.first_known = host::get("bottom_first");
    for (auto& [key, value] : S.on)
        value = host::get(key);
    if (host::get("seat_apart")) // the mod or the game stopped while your partner waited in a car
        S.mend_at = 5;
    make_menu();
    say(std::string("Better Crims ") + VERSION + " loaded");
}

static void mod_tick(double dt)
{
    S.clock += dt;
    if (S.clock >= S.next_stats) {
        S.next_stats = S.clock + 300;
        std::string text;
        if (host::slowest(text))
            say("slowest scripts: " + text);
    }
    for (int n = 0; n < 10 && !S.queue.empty(); n++) {
        host::log(S.queue.front());
        S.queue.pop_front();
    }
    host::menu_poll();
    if (!host::available())
        return;
    S.part = "game";
    if (!in_cutscene())
        S.awake += dt;
    timed("wheel", sync_wheel);
    timed("first person", sync_first);
    timed("wall", sync_wall);
    timed("seat", sync_seat);
    // the first seconds let VISE fetch the game's font and buttons; after that it only runs while something is drawn
    if (S.kit_ok && (S.view || S.draw_prompt || S.drawn || S.clock < 30)) {
        S.drawn = S.view.has_value() || S.draw_prompt;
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
