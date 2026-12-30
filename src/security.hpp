// Your partner sees to the security of a store: the locked doors on the way, the alarm panel and the tape of the cameras.
//
// A store has these as fixtures, by kind, next to its tills and display cases. Each is told what happens to it with an event (the
// handlers: door 0x2DE6DC0, alarm panel 0x2DDD900, recorder 0x2DF7380), and each keeps a state. The animations are the ones you get for
// the same thing: a snap gun at a door (0xC8A25754), a hand at the panel or the recorder, whose names the fixture has itself. Only a
// player can finish the game with the snap gun, so your partner stays at it until this ends it.
// Included by better_crims.cpp: it uses what is there for the robbery.

constexpr double GUARD_IN_STORE = 40, GUARD_SHOT = 14, GUARD_BREAK = 0.5; // metres: from you, and from how far your partner shoots; seconds
constexpr double FIRES_AFTER = 0.25, SHOT_TAKES = 0.35; // from the order to the shot, seen in game with the forced shot: 0.10 to 0.42, once 0.71
constexpr double WARN_FIRST = 1.5, WARN_NEXT = 0.9; // seconds from the sign to the shot: the first guard, and once it is loud anyway
constexpr int SAFE_DOOR = 5, PANEL = 7, RECORDER = 3, CAMERA = 0; // kinds of fixture
constexpr u32 DOOR_UNLOCK = 0x9C51E8D3, PANEL_OFF = 0xDB47C986, TAPE_OUT = 0x1D86007E; // doorunlock, turnoffalarmpanel, removetape
constexpr u32 SNAP_GUN = 0xC8A25754, SCREWDRIVER = 0x264B3697; // both in the game's group of things to do at a door
// Which tool a door takes, by the game's own rules (0xE7C7D0, asked for each of seven things you can do at a door). They go by the record of
// the door (0x686700, by its id), at +0x34: 1 locked, 0x100 can be blown open, 0x400 barred, 0x1000 has a lock that can be picked,
// 0x200000 broken; and by the sort of door (+0x50 of its component, byte +0xD). A lock to pick: with the snap gun at an ordinary door (sorts
// 1 and 9, 0xE7CFC0), with the screwdriver at one that rolls up (17 and 18, 0xE7CC00). To be blown open, without such a lock (0xE7D1B0):
// only with explosives, so not for your partner.
constexpr u64 DOOR_RECORD = 0x686700, DOORS_AROUND = 0xA951B7C, THING_OF = 0x7BA630, DOOR_PARTS = 0x4FBBE70;
constexpr u32 CAN_BE_PICKED = 0x1000, CAN_BE_BLOWN = 0x100, DOOR_BROKEN = 0x200000;
constexpr u64 PANEL_KIND = 0x637C050, RECORDER_KIND = 0x637E340; // what such a fixture starts with
constexpr double PICKING = 5, HASTY = 3, SECURE_NEAR = 0.9, GUARD_NEAR = 9, GUARD_FROM_THING = 8; // seconds; metres
constexpr u32 UNARMED = 0x5595784F;
constexpr double GARAGE = 1.8; // metres: a door this wide is one of a garage

using Spot3 = std::array<float, 4>;
static bool interacting(Handle partner);
static void drop_scouting();
static void scout_on(Handle partner);
static Handle point(double x, double y, double z)
{
    Handle h{};
    const float at[4] = {static_cast<float>(x), static_cast<float>(y), static_cast<float>(z), 0};
    std::memcpy(static_cast<void*>(&h), at, 16);
    return h;
}
static Handle point(const Spot3& p) { return point(p[0], p[1], p[2]); }
static Spot3 place_of(Handle entity)
{
    Spot3 at{};
    const Ret here = call("ENTITY::GET_ENTITY_COORDS", "h,b->v3", {entity, true});
    std::memcpy(at.data(), here.r, 12);
    return at;
}
static double flat(const Spot3& a, const Spot3& b) { return std::hypot(double(a[0]) - b[0], double(a[1]) - b[1]); }

static bool fixture_place(u32 site, const Thing& t, Spot3& at)
{
    Buf<0x60> spot;
    const bool yes = call("SCRIPT::_GET_ENTITY_FIXTURE_TRANSFORM", "u32,i32,i32,h,buf->b", {site, t.first, t.second, Handle{}, spot}).yes();
    std::memcpy(at.data(), spot.d + 8, 12);
    return yes;
}

// The state of a panel (0 armed, 1 off, 2 ringing, 3 destroyed) or a recorder (0 on, 1 off, 2 without its tape, 3 destroyed), and the
// name of the animation for what can be done with it now. -1: can't be read.
struct Fixture { int state = -1; u32 does = 0; };
static Fixture fixture(u32 site, const Thing& t)
{
    Fixture f;
    if (image_base() == 0 || !host::starts(S.image + THING_AT, "41565657534883ec38c4c1796f014489c689d789cbc4"))
        return f;
    struct Lock {
        Lock() { host::run(S.image + ENTER_LOCK, S.image + LOCK); }
        ~Lock() { host::run(S.image + LEAVE_LOCK, S.image + LOCK); }
    } lock;
    alignas(16) const Handle no_one{};
    const u64 at = host::run(S.image + THING_AT, site, static_cast<u64>(t.first), static_cast<u64>(t.second), reinterpret_cast<uintptr_t>(&no_one));
    u64 kind = 0, about = 0, table = 0, states = 0, now = 0, prompt = 0;
    if (at == 0 || !peek(at, &kind, 8) || kind != S.image + (t.first == PANEL ? PANEL_KIND : RECORDER_KIND) || !peek(at + (t.first == PANEL ? 0xD0 : 0xDC), &f.state, 4))
        return f;
    if (peek(at + 0x18, &about, 8) && peek(about, &table, 8) && peek(table + 0x18, &states, 8) && states > S.image) // as the game's own task does (0x34492AB)
        now = host::run(states, about, static_cast<u64>(f.state));
    if (now != 0 && peek(now, &prompt, 8) && prompt != 0)
        peek(prompt + 0x1C, &f.does, 4);
    return f;
}
static bool still_on(const Thing& t, int state) { return t.first == PANEL ? state == 0 || state == 2 : state == 0 || state == 1; }
static std::string secure_name(const Thing& t) { return t.first == PANEL ? "alarm panel" : t.first == RECORDER ? "camera recorder" : "door"; }

static std::vector<Thing> security_left(u32 site)
{
    std::vector<Thing> list;
    for (int kind : {PANEL, RECORDER}) {
        const int many = std::min(call("SCRIPT::_GET_ENTITY_FIXTURE_TYPE_COUNT", "u32,i32->i32", {site, kind}).i(), 16);
        for (int i = 0; i < many; i++)
            if (still_on({kind, i}, fixture(site, {kind, i}).state))
                list.push_back({kind, i});
    }
    return list;
}

static std::vector<Handle> props_near(const Spot3& at, double metres)
{
    std::vector<Handle> list;
    const Ret set = call("ITEMSETS::CREATE_ITEMSET", "b->i32", {true});
    if (!set.ok || !call("ITEMSETS::IS_ITEMSET_VALID", "i32->b", {set.i()}).yes())
        return list;
    constexpr int PROPS = 3; // as 1 is people and 2 is vehicles
    const int many = std::min(call("ENTITY::_GET_ENTITIES_NEAR_POINT", "v3,f32,i32,i32->i32", {point(at), metres, set.i(), PROPS}).i(), 1000);
    for (int i = 0; i < many; i++) {
        const Ret item = call("ITEMSETS::GET_INDEXED_ITEM_IN_ITEMSET", "i32,i32->i32", {i, set.i()});
        if (item.ok && call("MISC::_DOES_ITEM_HAVE_VALID_BASE", "i32->b", {item.i()}).yes())
            if (const Handle thing = call("MISC::_GET_ENTITY_FROM_ITEM", "i32->h", {item.i()}).h(); exists(thing))
                list.push_back(thing);
    }
    call("ITEMSETS::DESTROY_ITEMSET", "i32->", {set.i()});
    return list;
}

static void pick_thing(Securing& s, const Spot3& here);
static void let_them_back(Securing& s);
static bool on_screen(const float* at, float& x, float& y);
static bool is_locked(u64 door) { return call("OBJECT::_IS_LOCKED_DOOR", "u64->b", {door}).yes(); }

static u32 door_flags(u64 door) // 0: can't be read
{
    if (image_base() == 0 || door == 0 || !host::starts(S.image + DOOR_RECORD, "4157415641545657534883ec288b05"))
        return 0;
    struct Lock {
        Lock() { host::run(S.image + ENTER_LOCK, S.image + LOCK); }
        ~Lock() { host::run(S.image + LEAVE_LOCK, S.image + LOCK); }
    } lock;
    u32 flags = 0;
    const u64 record = host::run(S.image + DOOR_RECORD, door);
    return record != 0 && peek(record + 0x34, &flags, 4) ? flags : 0;
}
// What the game would offer you at the door at this place, all sides of it. -1: not in its list.
static int door_offers(const Spot3& at)
{
    u32 many = 0;
    u64 list = 0;
    if (image_base() == 0 || !peek(S.image + DOORS_AROUND, &many, 4) || !peek(S.image + DOORS_AROUND + 4, &list, 8) || list == 0 || many > 2048)
        return -1;
    int all = -1;
    for (u32 i = 0; i < many; i++) {
        u8 one[0x80];
        if (!peek(list + u64(i) * 0x80, one, 0x80))
            break;
        Spot3 there{};
        u64 door = 0;
        std::memcpy(there.data(), one + 0x30, 12), std::memcpy(&door, one + 0x28, 8);
        if (door != 0 && flat(there, at) < 0.9 && std::fabs(there[2] - at[2]) < 2.5)
            all = std::max(all, 0) | one[0x71];
    }
    return all;
}
static int door_sort(Handle prop) // -1: can't be read
{
    if (image_base() == 0 || !exists(prop) || !host::starts(S.image + THING_OF, "564883ec20e8") || !host::starts(S.image + DOOR_PARTS, "89c82500003e003d0000080075"))
        return -1;
    struct Lock {
        Lock() { host::run(S.image + ENTER_LOCK, S.image + LOCK); }
        ~Lock() { host::run(S.image + LEAVE_LOCK, S.image + LOCK); }
    } lock;
    alignas(16) Handle one = prop;
    u32 id = 0;
    u64 about = 0;
    u8 sort = 0;
    const u64 thing = host::run(S.image + THING_OF, reinterpret_cast<uintptr_t>(&one));
    if (thing == 0 || !peek(thing + 0x9C, &id, 4))
        return -1;
    const u64 parts = host::run(S.image + DOOR_PARTS, id);
    return parts != 0 && peek(parts + 0x50, &about, 8) && about != 0 && peek(about + 0xD, &sort, 1) ? sort : -1;
}
enum Tool { NO_TOOL, SNAPS, SCREWS };
static const char* tool_name(int tool) { return tool == SCREWS ? "screwdriver" : tool == SNAPS ? "snap gun" : "not for them"; }
static Handle door_prop(const Securing::Door& d);
static int tool_for(Securing::Door& d, bool tell)
{
    const u32 flags = door_flags(d.id);
    if (const int now = door_sort(door_prop(d)); now >= 0) // its thing can be a new one by the time they get there
        d.sort = now;
    const int sort = d.sort;
    const bool whole = (flags & DOOR_BROKEN) == 0, picks = whole && (flags & CAN_BE_PICKED) != 0;
    const int tool = picks ? (sort == 17 || sort == 18 ? SCREWS : SNAPS) : flags == 0 ? SNAPS : NO_TOOL; // 0: can't be read. A vault has no lock to pick, nor can it be blown open: 01000001
    if (tell)
        say(fmt("secure: the lock takes %s%s: door flags %08X, sort %d, the game offers %02X", tool == NO_TOOL ? "" : "the ", tool == NO_TOOL ? (flags & CAN_BE_BLOWN ? "only explosives" : "nothing they have") : tool_name(tool), flags, sort, door_offers(d.lock) & 0xFFFF));
    return tool;
}

static double open_by(u64 door) { return std::abs(call("OBJECT::_GET_DOOR_OPEN_RATIO", "u64->f32", {door}).f()); }

// The doors near the thing and near them, and those the store has as fixtures: where the lock is, and both sides. In small circles, as
// a wide one didn't give all of them (seen in game: seven at one time, two at another).
static void find_doors(Securing& s, const Spot3& at, const Spot3& here)
{
    s.doors.clear();
    std::vector<Handle> props = props_near(at, 9);
    const auto more = [&](const Spot3& where, double metres) { for (const Handle& p : props_near(where, metres)) props.push_back(p); };
    more(here, 5);
    const int many = std::min(call("SCRIPT::_GET_ENTITY_FIXTURE_TYPE_COUNT", "u32,i32->i32", {s.site, SAFE_DOOR}).i(), 16);
    for (int i = 0; i < many; i++)
        if (Spot3 there{}; fixture_place(s.site, {SAFE_DOOR, i}, there))
            more(there, 1.5);
    std::set<u64> had;
    for (const Handle& prop : props) {
        if (!had.insert(prop.lo ^ prop.hi).second || !call("OBJECT::_IS_PROP_A_DOOR", "h->b", {prop}).yes())
            continue;
        Securing::Door d;
        d.prop = prop, d.id = call("OBJECT::_GET_DOOR_FROM_ENTITY", "h->u64", {prop}).q();
        if (d.id == 0)
            continue;
        Buf<16> low, high;
        const u64 model = call("ENTITY::GET_ENTITY_MODEL", "h->u64", {prop}).q(); // all 64 bits: with half of them every door was 0 m wide
        call("MISC::GET_MODEL_DIMENSIONS", "u64,buf,buf->", {model, low, high});
        float a[3], b[3];
        std::memcpy(a, low.d, 12), std::memcpy(b, high.d, 12);
        d.wide = std::abs(b[0]) > std::abs(a[0]) ? b[0] : a[0]; // the hinges are at 0
        d.size = std::max(std::abs(double(b[0]) - a[0]), std::abs(double(b[1]) - a[1]));
        if (std::abs(d.wide) < 0.4 || std::abs(d.wide) > 2.5)
            d.wide = 1;
        const auto world = [&](double x, double y) {
            Spot3 out{};
            const Ret r = call("ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS", "h,v3->v3", {prop, point(x, y, 0)});
            std::memcpy(out.data(), r.r, 12);
            return out;
        };
        // A garage door has no side with a lock: they stand before its middle, wherever its zero is.
        const bool garage = d.size > GARAGE && std::abs(double(b[0]) - a[0]) > GARAGE;
        const double middle = garage ? (double(a[0]) + b[0]) / 2 : d.wide * 0.5, lock = garage ? middle : d.wide * 0.9, stand = garage ? middle : d.wide * 0.8;
        d.middle = world(middle, 0), d.lock = world(lock, 0);
        d.sides[0] = world(stand, 0.75), d.sides[1] = world(stand, -0.75);
        d.front[0] = world(middle, 1.1), d.front[1] = world(middle, -1.1);
        d.open = open_by(d.id), d.locked = is_locked(d.id), d.tool = d.locked ? tool_for(d, false) : NO_TOOL, d.failed = s.shut.count(d.id) != 0 || (d.locked && d.tool == NO_TOOL);
        s.doors.push_back(d);
    }
}

static void drop_secure_path()
{
    if (!S.securing)
        return;
    if (S.securing->path != -1)
        call("PATH::_NAVMESH_CLEAR_REQUESTED_PATH", "i32->b", {S.securing->path});
    S.securing->path = -1, S.securing->route_asked = false;
    S.securing->tries.clear(), S.securing->trying = -1;
}

// The scripts' own way to keep someone from taking a gun (231 calls). Putting it away alone isn't enough: seen in game, they took it
// out again each time, and that broke off what they were doing.
static void allow_guns(Handle partner, bool on)
{
    if (on) // at once, or a guard waits for it
        call("WEAPON::_ENABLE_WEAPON_SELECTION_FOR_PED", "h,b->", {partner, true});
    else
        call("WEAPON::_DISABLE_WEAPON_SELECTION_FOR_PED", "h,b,i32->", {partner, false, 0});
}

static void end_securing(const std::string& why, bool stop)
{
    Securing& s = *S.securing;
    say(fmt("secure: over after %.0f seconds, %d doors, %d panels, %d tapes: %s", S.clock - s.from, s.opened, s.panels, s.tapes, why.c_str()));
    drop_secure_path();
    let_them_back(s);
    if (s.guard && exists(*s.guard))
        call("ENTITY::SET_ENTITY_INVINCIBLE", "h,b->", {*s.guard, false});
    const Handle partner = partner_now();
    if (exists(partner)) {
        if (stop)
            call("TASK::CLEAR_PED_TASKS", "h,b,b->", {partner, true, false});
        if (!s.through.empty())
            call("ENTITY::_REMOVE_ALL_NO_COLLISION_ENTITIES", "h->", {partner});
        allow_guns(partner, true);
        call("PED::_CLEAR_PED_COMBAT_STANCE", "h->", {partner});
        call("PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS", "h,b->", {partner, false});
    }
    S.securing.reset();
}

// No gun in their hands while they do this, and no fight they pick by themselves.
static void hands_off(Handle partner)
{
    Securing& s = *S.securing;
    if (!s.calm) {
        s.calm = true;
        if (const u32 gun = static_cast<u32>(call("WEAPON::GET_BEST_PED_WEAPON", "h,b,b->u32", {partner, false, false}).i()); gun != 0 && gun != UNARMED)
            s.gun = gun; // asked before they are off
        allow_guns(partner, false);
        call("PED::_ENABLE_PED_COMBAT_STANCE", "h,b->", {partner, false});
        call("PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS", "h,b->", {partner, true});
    }
    Buf<16> weapon;
    call("WEAPON::GET_CURRENT_PED_WEAPON", "h,buf,i32,b->b", {partner, weapon, 0, false});
    if (weapon.u(0) == 0 || weapon.u(0) == UNARMED)
        return;
    if (interacting(partner) && !call("WEAPON::IS_PED_ARMED", "h,i32->b", {partner, 4}).yes())
        return; // what the game gave them for it, not a gun
    if (S.clock < s.next_away)
        return;
    s.next_away = S.clock + 1, s.put_away++;
    status("secure hands", fmt("%s put away", name_of(weapon.u(0)).c_str()));
    call("WEAPON::SET_CURRENT_PED_WEAPON", "h,u32,b,i32,b,b,i32->", {partner, UNARMED, true, 0, false, false, 4});
}

static void secure_step(Securing::Step step, const std::string& doing)
{
    Securing& s = *S.securing;
    drop_secure_path();
    s.round = 0, s.wait_till = NEVER, s.ordered = s.seen = s.fresh = s.own = false, s.ordered_at = s.done_at = s.left_at = NEVER, s.clip_from = NEVER, s.again = 0;
    s.step = step, s.since = S.clock, s.idle = NEVER, s.played = false, s.begun = NEVER, s.told = NEVER, s.doing = doing;
    say("secure: " + doing);
}

// The way the game's scripts send someone somewhere: its own route over stairs and through doors. The settings are those they start
// from (shared e8bbb61c f_1bf23), without a time: when that is over, the game puts them there.
static void follow_route(Handle partner, const Spot3& to)
{
    Object<0x78> how;
    const float pace = (S.securing && S.securing->rush) || (S.robbing && S.robbing->rush) ? 3.0F : 2.0F;
    how.put(0, to[0]), how.put(4, to[1]), how.put(8, to[2]);
    how.put(0x10, pace), how.put(0x18, -1), how.put(0x1C, 0.25F), how.put(0x24, 40000.0F), how.put(0x50, 40000.0F);
    call("TASK::TASK_FOLLOW_NAV_MESH_TO_COORD", "h,buf->", {partner, how});
}
static void go_there(Handle partner, const Spot3& to)
{
    Securing& s = *S.securing;
    s.goal = to, s.walk_try = 0, s.leg = 0, s.idle = NEVER;
    follow_route(partner, to);
}

// What is hit first on a straight line. People don't count: they walk on.
struct Hit { Spot3 at{}; bool prop = false; }; // a prop, or the building itself
static std::optional<Hit> ray(Handle ped, const Spot3& a, const Spot3& b)
{
    Buf<16> hit, end, side, thing;
    const int probe = call("SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE", "v3,v3,i32,h,i32->i32", {point(a), point(b), -1, ped, 7}).i();
    if (probe <= 0 || call("SHAPETEST::GET_SHAPE_TEST_RESULT", "i32,buf,buf,buf,buf,b->i32", {probe, hit, end, side, thing, false}).i() != 2 || hit.d[0] == 0)
        return std::nullopt;
    const Handle what{thing.q(0), thing.q(8)};
    Hit out;
    out.prop = exists(what);
    if (out.prop && call("ENTITY::IS_ENTITY_A_PED", "h->b", {what}).yes())
        return std::nullopt;
    std::memcpy(out.at.data(), end.d, 12);
    return out;
}
static std::optional<float> floor_under(Handle ped, float x, float y, float from, float down)
{
    const auto hit = ray(ped, {x, y, from, 0}, {x, y, from - down, 0});
    return hit ? std::optional<float>(hit->at[2]) : std::nullopt;
}

// Is there nothing between someone at this place and the thing? At its height or half a metre over it, all the way: the wall it hangs
// on is right behind it, and tells one side from the other. What is hit close to it can be the thing itself.
static bool sees(Handle ped, const Spot3& from, // on the floor
    const Spot3& at)
{
    const float high = std::max(at[2] + 0.1F, from[2] + 1.0F); // some have their place on the floor
    if (flat(from, at) < 0.3) // right below it: which side of the wall that is can't be told
        return false;
    for (const float up : {0.0F, 0.4F}) {
        const float z = high + up;
        const auto hit = ray(ped, {from[0], from[1], z, 0}, {at[0], at[1], z, 0});
        if (!hit || flat(hit->at, at) < (hit->prop ? 0.35 : 0.06))
            return true;
    }
    return false;
}

// Where to stand for a thing on a wall or a desk: on the floor around it, measured with rays, with the thing in sight. The game's own
// search for a place on the floor finds none inside a store (seen in game, up to 10 metres).
static void find_stands(Securing& s, Handle partner)
{
    struct Stand { Spot3 at; bool clear; double way; };
    std::vector<Stand> list;
    std::vector<Spot3> floors; // and how far out
    for (int i = 0; i < 17; i++) {
        const double out = i == 0 ? 0 : i < 9 ? 0.7 : 1.1, turn = i * 3.14159265 / 4;
        const float x = static_cast<float>(s.at[0] + std::cos(turn) * out), y = static_cast<float>(s.at[1] + std::sin(turn) * out);
        const auto floor = floor_under(partner, x, y, s.at[2] + 0.3F, 2.8F);
        if (floor)
            floors.push_back({x, y, *floor, static_cast<float>(out)});
    }
    // Close to its own height is the top of a desk for a recorder. A panel has its place on the floor, and a floor further down is that of
    // the stairs (seen in game).
    const auto low = [&](const Spot3& f) { return s.at[2] - f[2] >= 0.4; };
    const auto lows = std::count_if(floors.begin(), floors.end(), low);
    const bool lower = lows > 0 && !(s.now->first == PANEL && static_cast<long>(floors.size()) - lows >= 3);
    for (const Spot3& f : floors) {
        if (lower != low(f))
            continue;
        const Spot3 on = {f[0], f[1], f[2], 0};
        list.push_back({on, sees(partner, on, s.at), f[3]});
    }
    std::stable_sort(list.begin(), list.end(), [](const Stand& a, const Stand& b) { return a.clear != b.clear ? a.clear : a.way > 0 && b.way > 0 ? a.way < b.way : a.way > b.way; });
    const int clear = static_cast<int>(std::count_if(list.begin(), list.end(), [](const Stand& a) { return a.clear; }));
    s.stands.clear(), s.sighted = clear > 0;
    for (const Stand& one : list)
        if ((one.clear || !s.sighted) && s.stands.size() < 10)
            s.stands.push_back(one.at);
    status("secure places", fmt("%d places on the floor around it, %d with it in sight%s", static_cast<int>(list.size()), clear, list.empty() ? "" : fmt(", it hangs %.1f m over the floor", s.at[2] - list[0].at[2]).c_str()));
    if (s.stands.empty())
        for (const float below : {1.2F, 0.7F})
            s.stands.push_back({s.at[0], s.at[1], s.at[2] - below, 0});
}

// To a point in sight. Without a time: when that is over, the game puts them there (seen in game: through doors and walls).
static void walk_straight(Handle partner, const Spot3& to, bool fast)
{
    Buf<0x50> way;
    const float speed = fast ? 3.0F : 2.0F, near = 0.25F, heading = 40000;
    const int time = -1;
    std::memcpy(way.d, to.data(), 12);
    std::memcpy(way.d + 0x10, &speed, 4), std::memcpy(way.d + 0x14, &time, 4), std::memcpy(way.d + 0x1C, &near, 4), std::memcpy(way.d + 0x20, &heading, 4);
    call("TASK::TASK_GO_STRAIGHT_TO_COORD", "h,u64,u64,u64,u64,u64,u64,u64,u64,u64,u64->", {partner, way.q(0), way.q(8), way.q(0x10), way.q(0x18), way.q(0x20), way.q(0x28), way.q(0x30), way.q(0x38), way.q(0x40), way.q(0x48)});
}
static void walk_leg(Handle partner, const Spot3& to) { walk_straight(partner, to, S.securing->rush); }

// On the same floor? They are measured at the hips, a metre over it, and a point of the way on it.
static bool same_floor(const Spot3& hips, const Spot3& floor) { return std::abs(double(hips[2]) - 1 - floor[2]) < 1.3; }

// 1 there, 0 on the way, -1 they don't get there.
static int arrived(Handle partner, double near, double nearly)
{
    Securing& s = *S.securing;
    const Spot3 here = place_of(partner);
    const double way = flat(here, s.goal);
    const bool level = same_floor(here, s.goal);
    s.far = way;
    if (way < near && level)
        return 1;
    if (call("ENTITY::GET_ENTITY_SPEED", "h->f32", {partner}).f() > 0.3 || s.idle == NEVER)
        s.idle = S.clock;
    if (s.walk_try == 2 && s.leg < s.route.size() && flat(here, s.route[s.leg]) < 0.6) { // the next bit of the route
        if (++s.leg < s.route.size())
            walk_leg(partner, s.route[s.leg]);
        s.idle = S.clock;
    }
    if (s.walk_try == 0 && way > 2 && S.clock - s.idle > 0.8)
        if (const int answer = call("TASK::GET_NAVMESH_ROUTE_RESULT", "h->i32", {partner}).i(); answer == 0 || answer == 2) {
            say(fmt("secure: stopped %.1f m before it, the game has no way any more (%d)", way, answer));
            return -1;
        }
    const auto close_enough = [&] { return way < nearly && level && (s.step == Securing::TO_DOOR || !s.sighted || sees(partner, {here[0], here[1], here[2] - 1, 0}, s.at)); };
    if (S.clock - s.idle > 0.4 && close_enough()) // they stop a bit before it: no need to wait for more (seen in game: 2.5 seconds at each door)
        return 1;
    if (S.clock - s.idle < 2.5) // a gun goes away first, and they turn round
        return S.clock - s.since > 90 ? -1 : 0;
    s.idle = S.clock, s.walk_try++;
    if (s.walk_try == 1) {
        say(fmt("secure: they stand still %.1f m before it, asked again (the game's route: %d)", way, call("TASK::GET_NAVMESH_ROUTE_RESULT", "h->i32", {partner}).i()));
        follow_route(partner, s.goal);
        return 0;
    }
    if (s.walk_try == 2 && s.route.size() > 1) { // from the point of the route nearest to them, one after the other
        size_t best = 0;
        for (size_t i = 0; i < s.route.size(); i++)
            if (same_floor(here, s.route[i]) && flat(here, s.route[i]) <= flat(here, s.route[best]))
                best = i;
        s.leg = std::min(best + 1, s.route.size() - 1);
        say(fmt("secure: still there, now along the route, point %d of %d", static_cast<int>(s.leg), static_cast<int>(s.route.size())));
        walk_leg(partner, s.route[s.leg]);
        return 0;
    }
    return -1;
}

// The animation you get for the same thing. The target is the prop itself.
static bool interact(Handle partner, Handle prop, u32 what, u32 flags)
{
    if (!exists(prop) || what == 0)
        return false;
    // 0 flags, 4 what sort of interaction, 8 which, 0x10 the target: entity, place, bone, and 2 for an entity. The sort is 0 with a name in
    // 8, as in the scripts; 2 takes a thing up, and ended at once here (seen in game).
    Buf<0x60> order;
    const u32 kind = 2;
    std::memcpy(order.d, &flags, 4), std::memcpy(order.d + 8, &what, 4);
    std::memcpy(order.d + 0x10, static_cast<const void*>(&prop), 16), std::memcpy(order.d + 0x34, &kind, 4);
    return call("TASK::_TASK_ENTITY_INTERACTION", "h,buf->b", {partner, order}).yes();
}
static bool interacting(Handle partner) { return under_way(call("TASK::GET_SCRIPT_TASK_STATUS", "h,u32,b->i32", {partner, INTERACTION, false})); }

// The game's data names its animations by clip set, its functions by dictionary. The set's dictionaries are in a table of the game, read
// as its own code does (0x446CB90, 0x2450C0): groups of 16 with a byte each, then hash, count in bits 23 to 29, and one or two
// dictionaries, or the place of more in a list. A set can have another one to fall back on.
constexpr u64 CLIP_SETS = 0xAB73AE8, CLIP_SET_OF = 0x446CB90;
static const std::vector<u32>& dictionaries_of(u32 set)
{
    static std::map<u32, std::vector<u32>> known;
    if (const auto it = known.find(set); it != known.end())
        return it->second;
    std::vector<u32>& found = known[set];
    u64 table = 0, groups = 0, others = 0, more = 0;
    u32 many = 0, spare = 0;
    if (image_base() == 0 || !host::starts(S.image + CLIP_SET_OF, "564883ec2085c90f84b30000004c8b05") || !peek(S.image + CLIP_SETS, &table, 8) || !peek(table + 0x20, &many, 4) || !peek(table + 0x28, &groups, 8)
        || !peek(table + 0x30, &spare, 4) || !peek(table + 0x38, &others, 8) || !peek(table + 0x68, &more, 8) || many == 0 || many > 0x100000)
        return found;
    std::string all;
    u32 now = set;
    for (int depth = 0; depth < 4 && now != 0; depth++) {
        u32 entry[4]{};
        for (u32 i = 0; i < many && entry[0] == 0; i++) {
            u8 group[0x110];
            if (!peek(groups + static_cast<u64>(((now >> 7) + i) & (many - 1)) * 0x110, group, sizeof group))
                break;
            bool open = false;
            for (int k = 0; k < 16; k++) {
                u32 key;
                std::memcpy(&key, group + 0x10 + k * 16, 4);
                if (group[k] == (now & 0x7F) && key == now)
                    std::memcpy(entry, group + 0x10 + k * 16, 16);
                open = open || group[k] == 0x80;
            }
            if (open)
                break;
        }
        const u32 count = entry[1] >> 23 & 0x7F;
        all += fmt(" | %08X: %d", now, static_cast<int>(count));
        for (u32 i = 0; i < count && i < 16; i++) {
            u32 dictionary = count < 3 ? entry[2 + i] : 0;
            if (count >= 3 && !peek(more + (static_cast<u64>(entry[2]) + i) * 4, &dictionary, 4))
                break;
            const bool there = dictionary != 0 && call("STREAMING::DOES_ANIM_DICT_EXIST", "u32->b", {dictionary}).yes();
            all += fmt(" %08X%s", dictionary, there ? "" : " (not there)");
            if (there && std::find(found.begin(), found.end(), dictionary) == found.end())
                found.push_back(dictionary);
        }
        u32 next = 0; // bit 30: there is another set behind it
        if ((entry[1] >> 30 & 1) && spare != 0 && spare <= 0x100000)
            for (u32 i = 0; i < 64; i++) {
                u32 pair[2]{};
                if (!peek(others + static_cast<u64>((now + i) & (spare - 1)) * 8, pair, 8) || pair[0] == 0)
                    break;
                if (pair[0] == now) {
                    next = pair[1];
                    break;
                }
            }
        now = next;
    }
    say(fmt("clips: set %08X, %d dictionaries%s", set, static_cast<int>(found.size()), all.c_str()));
    return found;
}

struct Move { std::vector<u32> sets, clips; bool loop; int first; double at; }; // the first set and clip by itself, all of them are the game's; the way to begin with; when it is done, in seconds
static const Move AT_SCREWS = {{0x6B72405C, 0x60FFF939, 0xC575C92A, 0x4B375787}, {0x71C21326, 0x3A2C7FD0, 0xB7C6BC4E}, false, 0, 0};
static const Move AT_LOCK = {{0x4B45F1BC, 0x8371826A, 0x10B22DCF, 0xADE4E21C}, {0x8BC85AA7, 0x5F99594B}, true, 0, 0}, AT_PANEL = {{0x13B4F645, 0x463CF95E, 0x4A0C84C6}, {0x64878D8A}, false, 1, 2.2},
    AT_RECORDER = {{0x8BF626F7, 0x374D8BB9, 0xD1D15096, 0x92B4C2F2}, {0x4297EC12}, false, 0, 3.3};
// What is played when you have finished the prompt. Leaving it plays another one (728E4B44), and that opens nothing.
static const Move LOCK_DONE = {{0x520BD21E, 0x4B45F1BC}, {0x3A2C7FD0}, false, 0, 0}, SCREWS_DONE = {{0x4B375787, 0x520473AD}, {0x3A2C7FD0, 0xB7C6BC4E}, false, 0, 0};

static void play_clip(Handle partner, u32 dictionary, const Move& move)
{
    Object<0x98> how;
    how.put(0x0, dictionary), how.put(0x4, move.clips[0]), how.put(0xC, 1.0F), how.put(0x10, 1.0F), how.put(0x18, 0.25F), how.put(0x1C, 0.25F), how.put(0x20, -1), how.put(0x30, u64(move.loop ? 1 : 0)), how.put(0x38, 1), how.put(0x48, -1.0F);
    call("TASK::PLAY_ENTITY_SCRIPTED_ANIM", "h,buf->", {partner, how});
}
static bool shows(Handle partner, const Move& move)
{
    for (const u32 set : move.sets)
        for (const u32 dictionary : dictionaries_of(set))
            for (const u32 clip : move.clips)
                if (call("ENTITY::IS_ENTITY_PLAYING_ANIM", "h,u32,u32,i32->b", {partner, dictionary, clip, 1}).yes())
                    return true;
    return false;
}

static void turn_to(Handle partner, const Spot3& at) { call("TASK::TASK_TURN_PED_TO_FACE_COORD", "h,v3,i32->", {partner, point(at), 1500}); }

// What is in their hands: the tools the game's own interaction gives them, or a bag they had before.
static u64 held(Handle partner)
{
    const Handle right = call("ENTITY::_GET_ENTITY_ATTACHED_TO_PED_RIGHT_HAND", "h->h", {partner}).h(), left = call("ENTITY::_GET_ENTITY_ATTACHED_TO_PED_LEFT_HAND", "h->h", {partner}).h();
    return (exists(right) ? right.lo * 31 ^ right.hi : 0) + (exists(left) ? left.lo ^ left.hi : 0);
}

// They turn to it, then the game's own interaction, which brings its tools, and when nothing is seen of that, its clip alone. What worked
// is done first the next time. True from when it can be seen, or when there is no hope of it.
static bool move_hands(Handle partner, Handle prop, u32 what, const Move& move)
{
    Securing& s = *S.securing;
    const std::vector<u32>& list = dictionaries_of(move.sets[0]);
    bool ready = !list.empty();
    for (const u32 dictionary : list)
        if (!call("STREAMING::HAS_ANIM_DICT_LOADED", "u32->b", {dictionary}).yes())
            ready = false, call("STREAMING::REQUEST_ANIM_DICT", "u32->", {dictionary});
    int& way = S.best_way.try_emplace(move.clips[0], move.first).first->second; // 0 the interaction as it is, 1 with the flag the scripts use at doors, 2 the clip
    const double since = S.clock - s.since;
    if (s.begun != NEVER)
        return true;
    if (!s.ordered) {
        if (since < (s.rush ? 0.25 : 0.5))
            return false;
        s.ordered = true, s.ordered_at = S.clock, s.held = held(partner);
        if (way < 2)
            say(fmt("secure: animation %08X, way %d, prop %s: %s", what, way, exists(prop) ? "found" : "not found", interact(partner, prop, what, way == 1 ? 32 : 0) ? "the game took the order" : "refused"));
        return false;
    }
    const double after = S.clock - s.ordered_at;
    if (!s.played) {
        const bool clip = shows(partner, move), tools = way < 2 && held(partner) != s.held && held(partner) != 0;
        // It runs only as long as it plays: seen in game for all three, also where neither its clip nor a tool is known.
        if (way < 2 && (clip || tools || (after > 1 && interacting(partner)))) {
            s.begun = S.clock, s.seen = s.own = true;
            say(fmt("secure: the game's own animation after %.1f seconds, clip %s, something in their hands %s", after, tf(clip), tf(tools)));
            return true;
        }
        if (way < 2 && after < (interacting(partner) ? 3 : 0.5))
            return false;
        if (way < 2 && s.again > 0) { // the prompt was there before: that again, never without it
            s.ordered = false, s.since = S.clock;
            return false;
        }
        if (way < 2) {
            say(fmt("secure: nothing seen of way %d, its task is %s", way, interacting(partner) ? "still on" : "over"));
            way++, s.ordered = way == 2, s.ordered_at = S.clock;
            call("TASK::CLEAR_PED_TASKS", "h,b,b->", {partner, true, false});
            return false;
        }
        if (ready) {
            s.played = true, s.clip_from = S.clock, s.dictionary = 0;
            play_clip(partner, list[0], move);
        } else if (list.empty() || after > 4) {
            s.begun = S.clock;
            say(list.empty() ? "secure: no animation for it: no dictionary known" : "secure: no animation for it: the dictionary doesn't load");
            return true;
        }
        return false;
    }
    if (shows(partner, move)) {
        s.begun = S.clock, s.seen = true;
        say("secure: the clip alone can be seen");
        return true;
    }
    if (S.clock - s.clip_from < 0.7)
        return false;
    if (++s.dictionary < list.size()) { // it can be in the next one
        s.clip_from = S.clock;
        play_clip(partner, list[s.dictionary], move);
        return false;
    }
    s.begun = S.clock;
    say("secure: the clip doesn't show either");
    return true;
}

// The prop that is this fixture: the nearest one to its place.
static Handle prop_at(const Spot3& at)
{
    Handle best{};
    double nearest = 0.6;
    for (const Handle& prop : props_near(at, 1.5)) {
        const Spot3 p = place_of(prop);
        const double way = std::hypot(flat(p, at), double(p[2]) - at[2]);
        if (way < nearest)
            best = prop, nearest = way;
    }
    return best;
}

// Who a store's guard is, by the group and the role the game gives them (seen in the log of 26 December: rel_guard and 771B9F1D).
static bool is_guard(Handle someone)
{
    static const u32 GROUPS[] = {host::joaat("rel_guard"), host::joaat("SECURITY_GUARD")}, ROLES[] = {0x771B9F1D, host::joaat("guard")};
    const u32 group = static_cast<u32>(call("PED::GET_PED_RELATIONSHIP_GROUP_HASH", "h->u32", {someone}).i()), role = static_cast<u32>(call("PED::_GET_PED_ROLE", "h->u32", {someone}).i());
    return std::find(std::begin(GROUPS), std::end(GROUPS), group) != std::end(GROUPS) || std::find(std::begin(ROLES), std::end(ROLES), role) != std::end(ROLES);
}
static bool is_police(Handle someone)
{
    static const u32 COP = host::joaat("COP");
    return static_cast<u32>(call("PED::GET_PED_RELATIONSHIP_GROUP_HASH", "h->u32", {someone}).i()) == COP;
}
// They gave up, or run: nobody to shoot at. When they take up the fight again, they count again.
static bool gave_up(Handle someone) { return call("PED::_IS_PED_INTIMIDATED", "h->b", {someone}).yes() || call("PED::IS_PED_FLEEING", "h->b", {someone}).yes() || call("TASK::IS_PED_CUFFED", "h->b", {someone}).yes(); }
static bool is_down(Handle someone) { return call("PED::IS_PED_INCAPACITATED", "h->b", {someone}).yes() || call("PED::IS_PED_FATALLY_INJURED", "h->b", {someone}).yes(); }

// Whom you have marked: a list the game keeps with the player (0x450D2F0), of numbers every entity has at +0x9C.
static std::vector<u32> marked_ones(Handle my_ped)
{
    std::vector<u32> list;
    constexpr u64 PLAYER_PARTS = 0x4DA6540;
    if (image_base() == 0 || !host::starts(S.image + PLAYER_PARTS, "89c82500003e003d"))
        return list;
    alignas(16) Handle me = my_ped;
    const u64 ped = host::run(S.image + PED_OF, reinterpret_cast<uintptr_t>(&me));
    u32 id = 0;
    u64 parts = 0, marks = 0, first = 0;
    uint16_t many = 0;
    if (ped == 0 || !peek(ped + 0x9C, &id, 4) || (parts = host::run(S.image + PLAYER_PARTS, id)) == 0 || !peek(parts + 0x10E0, &marks, 8) || !peek(marks + 0x30, &first, 8) || !peek(marks + 0x38, &many, 2) || many == 0 || many > 64)
        return list;
    list.resize(many);
    if (!peek(first, list.data(), size_t(many) * 4))
        list.clear();
    return list;
}

// Is this one in the store itself? Shops share walls: 40 m around a deli are also the guards of the bank next to it (seen in the survey).
// The rooms of the store are those its own things are in; at the door outside counts as well.
static bool in_store(u32 site, Handle someone)
{
    static u32 of = 0;
    static double until = 0;
    static std::vector<Spot3> things;
    static std::set<int> rooms;
    if (site != of || S.clock >= until || until > S.clock + 6) {
        of = site, until = S.clock + 5, things.clear(), rooms.clear();
        for (const int kind : {TILL, 1, PANEL, RECORDER, CASE, CAMERA}) {
            const int many = std::min(call("SCRIPT::_GET_ENTITY_FIXTURE_TYPE_COUNT", "u32,i32->i32", {site, kind}).i(), 8);
            for (int i = 0; i < many; i++)
                if (Spot3 at{}; fixture_place(site, {kind, i}, at)) {
                    things.push_back(at);
                    if (const int room = call("INTERIOR::GET_INTERIOR_AT_COORDS", "v3->i32", {point({at[0], at[1], at[2] + 0.5F, 0})}).i(); room != 0 && (kind != CAMERA || rooms.empty())) // cameras come last: one can look at the street
                        rooms.insert(room);
                }
        }
    }
    const int room = call("INTERIOR::GET_INTERIOR_FROM_ENTITY", "h->i32", {someone}).i();
    if (room != 0 && !rooms.empty())
        return rooms.count(room) != 0;
    const Spot3 at = place_of(someone);
    return std::any_of(things.begin(), things.end(), [&](const Spot3& t) { return flat(at, t) < 12 && std::fabs(at[2] - t[2]) < 6; });
}

// Their gun is out: as much as can be seen of who is armed.
static bool gun_out(Handle someone) { return call("WEAPON::IS_PED_ARMED", "h,i32->b", {someone, 4}).yes(); }

// The same room: a store can have more than one. When the game knows no room for one of them, it counts as the same.
static bool one_room(Handle a, Handle b)
{
    const u32 here = call("INTERIOR::GET_ROOM_KEY_FROM_ENTITY", "h->u32", {a}).u(), there = call("INTERIOR::GET_ROOM_KEY_FROM_ENTITY", "h->u32", {b}).u();
    return here == 0 || there == 0 || here == there;
}

static bool is_marked(Handle someone, const std::vector<u32>& marks)
{
    if (marks.empty())
        return false;
    alignas(16) Handle one = someone;
    u32 id = 0;
    const u64 ped = host::run(S.image + PED_OF, reinterpret_cast<uintptr_t>(&one));
    return ped != 0 && peek(ped + 0x9C, &id, 4) && std::find(marks.begin(), marks.end(), id) != marks.end();
}

// For a store without a panel or recorder: the guards in the room you are in, and which of them your partner takes. The one you marked
// first, then those with a gun in their hands, then the nearest. Half of them, one more when they are odd: the others are yours, and stay
// yours when you give the order again.
struct Choice { std::vector<Handle> theirs, standing; int all = 0, yours = 0; };
static Choice choose_guards(u32 site, Handle my_ped, Handle partner)
{
    struct One { Handle who; double way; bool marked, armed; };
    std::vector<One> up;
    std::vector<u32> marks;
    int down = 0, done = 0;
    bool asked = false;
    for (const Handle& someone : things_near(my_ped, GUARD_IN_STORE, 1)) {
        if (someone == my_ped || someone == partner || !call("PED::IS_PED_HUMAN", "h->b", {someone}).yes() || !is_guard(someone) || !in_store(site, someone) || !one_room(my_ped, someone))
            continue;
        if (!alive(someone) || is_down(someone)) {
            down++, done += S.put_down.count(someone.lo ^ someone.hi) ? 1 : 0;
            continue;
        }
        if (gave_up(someone))
            continue;
        if (!asked)
            asked = true, marks = marked_ones(my_ped);
        up.push_back({someone, apart(partner, someone), is_marked(someone, marks), gun_out(someone)});
    }
    std::sort(up.begin(), up.end(), [](const One& a, const One& b) { return a.marked != b.marked ? a.marked : a.armed != b.armed ? a.armed : a.way < b.way; });
    Choice c;
    c.all = static_cast<int>(up.size()) + down;
    const int most = std::clamp((c.all + 1) / 2 - done, 0, static_cast<int>(up.size()));
    for (int i = 0; i < most; i++)
        c.theirs.push_back(up[i].who);
    c.yours = static_cast<int>(up.size()) - most;
    for (const One& one : up)
        c.standing.push_back(one.who);
    if (most > 0)
        status("secure guard", fmt("%.0f m from your partner, %s%s, %d marked in all; %d guards in this room, %d for your partner", up[0].way, up[0].marked ? "marked by you" : "the nearest", up[0].armed ? " with a gun in their hands" : "", static_cast<int>(marks.size()), c.all, most));
    return c;
}

// Of the guards they chose: the next one still on their feet.
static bool still_theirs(Handle guard) { return alive(guard) && !is_down(guard) && !gave_up(guard) && !S.securing->wounded.count(guard.lo ^ guard.hi); }
static std::optional<Handle> next_guard(Handle my_ped, Handle partner)
{
    std::optional<Handle> best;
    double least = 0;
    bool best_marked = false, best_armed = false;
    const std::vector<u32> marks = marked_ones(my_ped);
    for (const Handle& someone : S.securing->chosen) {
        if (!still_theirs(someone))
            continue;
        const double way = apart(partner, someone);
        const bool marked = is_marked(someone, marks), armed = gun_out(someone);
        if (!best || (marked != best_marked ? marked : armed != best_armed ? armed : way < least))
            best = someone, least = way, best_marked = marked, best_armed = armed;
    }
    return best;
}

// Someone else between your partner and a guard: nobody is shot through.
static bool in_the_line(Handle partner, Handle guard)
{
    const Spot3 from = place_of(partner), to = place_of(guard);
    const double way = flat(from, to);
    if (way < 0.5)
        return false;
    for (const Handle& someone : things_near(partner, way + 0.5, 1)) {
        if (someone == partner || someone == guard || !alive(someone) || is_down(someone))
            continue;
        const Spot3 at = place_of(someone);
        const double x = double(at[0]) - from[0], y = double(at[1]) - from[1], ax = (double(to[0]) - from[0]) / way, ay = (double(to[1]) - from[1]) / way;
        const double along = x * ax + y * ay, beside = std::fabs(x * ay - y * ax), height = from[2] + (double(to[2]) - from[2]) * along / way;
        if (along > 0.2 && along < way - 0.2 && beside < 0.45 && std::fabs(at[2] - height) < 1.2)
            return true;
    }
    return false;
}

// A guard in the back who would see it. Everyone near is in the log once: who counts was read from the game's data, not seen yet.
static std::optional<Handle> guard_here(Handle my_ped, Handle partner)
{
    Securing& s = *S.securing;
    const Spot3 from = place_of(partner);
    std::optional<Handle> other; // one without a gun out: only when there is none with
    for (const Handle& someone : things_near(partner, GUARD_NEAR, 1)) {
        if (someone == my_ped || someone == partner || !alive(someone) || !call("PED::IS_PED_HUMAN", "h->b", {someone}).yes())
            continue;
        const u32 group = static_cast<u32>(call("PED::GET_PED_RELATIONSHIP_GROUP_HASH", "h->u32", {someone}).i()), role = static_cast<u32>(call("PED::_GET_PED_ROLE", "h->u32", {someone}).i());
        const bool armed = gun_out(someone);
        const Spot3 at = place_of(someone);
        const bool guard = is_guard(someone); // nobody else, also not someone with a gun
        const bool down = is_down(someone);
        double to_thing = 100;
        for (const Thing& t : s.all)
            if (Spot3 p{}; fixture_place(s.site, t, p))
                to_thing = std::min(to_thing, flat(p, at));
        Spot3 before = at; // not into them: they'd be in the way themselves
        const double way = flat(from, at);
        for (int i = 0; i < 2; i++)
            before[i] = static_cast<float>(way < 1 ? from[i] : at[i] + (from[i] - at[i]) * 0.6 / way);
        const bool seen = way < 1 || !struck(partner, from, before, 0.6);
        const u64 who = someone.lo ^ someone.hi;
        if (s.people.insert(who).second)
            say(fmt("secure: someone %.1f m away: group %08X, role %08X, gun out %s, down %s, %.1f m from what they go to, in sight %s", flat(from, at), group, role, tf(armed), tf(down), to_thing, tf(seen)));
        if (guard && !down && seen && to_thing < GUARD_FROM_THING && !s.wounded.count(who) && !gave_up(someone)) {
            if (armed)
                return someone;
            if (!other)
                other = someone;
        }
    }
    return other;
}

// Where the shot goes: a knee, a foot, a hand or an elbow, the first that nothing stands before. An order to shoot at a person goes at the
// middle of them. The numbers are the game's own for its bones; when it gives no place for them, knee height.
static Spot3 weak_spot(Handle partner, Handle guard)
{
    static constexpr std::pair<int, const char*> PARTS[] = {{55120, "the left knee"}, {43312, "the right knee"}, {45454, "the left foot"}, {33646, "the right foot"},
        {34606, "the left hand"}, {22798, "the right hand"}, {53675, "the left elbow"}, {54187, "the right elbow"}};
    Securing& s = *S.securing;
    const Spot3 at = place_of(guard);
    Spot3 eye = place_of(partner), first{at[0], at[1], at[2] - 0.5F, 0};
    eye[2] += 0.5F;
    s.part = "knee height";
    bool any = false;
    for (const auto& [bone, name] : PARTS) {
        const Ret place = call("PED::GET_PED_BONE_COORDS", "h,i32,v3->v3", {guard, bone, Handle{}});
        Spot3 p{};
        std::memcpy(p.data(), place.r, 12);
        if (flat(p, at) > 1.5 || std::fabs(p[2] - at[2]) > 1.5) // not on them: another number in this game
            continue;
        if (const auto hit = ray(partner, eye, p); hit && std::hypot(flat(hit->at, p), double(hit->at[2]) - p[2]) > 0.3) {
            if (!any)
                any = true, first = p, s.part = name;
            continue;
        }
        s.part = name;
        return p;
    }
    return first;
}
// Aims at the guard, or fires one shot at that place. The guard can't be hurt by it: what it does is the game's own way of putting someone
// out of a fight, alive.
static void aim_at(Handle partner, Handle guard, bool shoot)
{
    Buf<0x70> how;
    const auto put = [&](size_t at, auto value) { std::memcpy(how.d + at, &value, sizeof value); };
    put(0, shoot ? 1 : 0), put(0x40, shoot ? 4000 : 5000), put(0x50, 1.0F), put(0x5C, 1);
    if (shoot) { // at a place, with how to fire, as the game's scripts give it (e8bbb61c f_2607f): without the second they only aim (seen in game)
        const Spot3 at = weak_spot(partner, guard);
        std::memcpy(how.d + 0x30, at.data(), 12);
        put(0x44, 0xC6EE6B4Cu);
    } else {
        std::memcpy(how.d + 4, static_cast<const void*>(&guard), 16);
    }
    call("TASK::TASK_SHOOT_WITH_WEAPON", "h,buf->", {partner, how});
}

// How far your partner's body is turned away from a place, in degrees.
static double turned_off(Handle partner, const Spot3& at)
{
    const Spot3 from = place_of(partner);
    return std::fabs(std::remainder(std::atan2(from[0] - double(at[0]), at[1] - double(from[1])) - call("ENTITY::GET_ENTITY_HEADING", "h->f32", {partner}).f(), 6.283185307)) * 57.29578;
}
// The game says they aim, also when it is not at this guard: 132 degrees off it, and the shot went off like that (seen in game).
constexpr double AIMS_WITHIN = 60;
static bool aims_at(Handle partner, Handle guard) { return call("PED::_IS_PED_AIMING", "h->b", {partner}).yes() && turned_off(partner, place_of(guard)) < AIMS_WITHIN; }

// They stay in their aim and pull the trigger; a new order to shoot would have them aim all over again (seen in game).
static void pull_trigger(Handle partner, Handle guard)
{
    const Spot3 at = weak_spot(partner, guard), from = place_of(partner);
    call("TASK::_TASK_FORCE_SHOOT_AT_COORD_WHILE_AIMING", "h,v3,i32,u32,b->", {partner, point(at), 1500, 0u, false});
    say(fmt("secure: the shot goes at %s, %.1f m away, they face %.0f degrees off it", S.securing->part, flat(at, from), turned_off(partner, at)));
}

// Where someone is, seen from the camera: how far round to the right, in degrees. The camera's own angle is in radians (0x1B4F1D0), like
// every other angle in this game: read as degrees the bar was only right while you looked north (seen in game).
static double turn_from_camera(const Spot3& at, Spot3* eye_at = nullptr)
{
    const Ret eye = call("CAMERA::GET_FINAL_RENDERED_CAM_COORD", "->v3"), turn = call("CAMERA::GET_FINAL_RENDERED_CAM_ROT", "i32->v3", {2});
    float from[4], angle[4];
    std::memcpy(from, eye.r, 16), std::memcpy(angle, turn.r, 16);
    if (eye_at)
        *eye_at = {from[0], from[1], from[2], 0};
    const double yaw = angle[2], x = double(at[0]) - from[0], y = double(at[1]) - from[1];
    return std::atan2(x * std::cos(yaw) + y * std::sin(yaw), y * std::cos(yaw) - x * std::sin(yaw)) * 57.29577951308232;
}
static std::string side_of_place(const Spot3& at)
{
    const double off = turn_from_camera(at);
    return std::fabs(off) < 35 ? "in front of you" : std::fabs(off) > 135 ? "behind you" : off < 0 ? "on your left" : "on your right";
}
static std::string side_of(Handle someone) { return side_of_place(place_of(someone)); }
// Where that guard is, for the bar on the screen.
static void point_out(const Spot3& at, double fill, double strength = 1) { S.alert = State::Alert{turn_from_camera(at), std::clamp(fill, 0.0, 1.0), strength}; }

static void go_through(Handle partner);
// After a guard: on through the door they were in, or else from where they are now.
static void back_to_it(Handle partner, const std::string& why)
{
    secure_step(Securing::PLAN, why);
    if (std::exchange(S.securing->in_door, false))
        go_through(partner);
}

static void face_guard(Handle partner, Handle guard)
{
    Securing& s = *S.securing;
    const bool open = s.step == Securing::PICK && s.told != NEVER && !is_locked(s.doors[s.door].id); // the lock is done, the door is next
    s.in_door = s.step == Securing::THROUGH || open, s.opened += open ? 1 : 0;
    drop_secure_path();
    s.guard = guard;
    const u32 gun = s.gun;
    call("TASK::CLEAR_PED_TASKS", "h,b,b->", {partner, true, false});
    if (gun == 0 || gun == UNARMED) {
        s.wounded.insert(guard.lo ^ guard.hi), s.guard.reset();
        return say("secure: a guard, but they have no gun");
    }
    call("ENTITY::SET_ENTITY_INVINCIBLE", "h,b->", {guard, true});
    allow_guns(partner, true), s.calm = false; // until it is over
    call("PED::_CLEAR_PED_COMBAT_STANCE", "h->", {partner});
    secure_step(Securing::GUARD, "about to shoot a guard, " + side_of(guard));
    s.shooting = Securing::WARN, s.shoot_from = S.clock, s.drawn = s.pressed_on = false, s.shot_at = s.aim_from = NEVER, s.filled = 0, s.aimed_twice = s.aims = s.around = s.been_around = false, s.line_from = s.bar_at = NEVER, s.sign_from = S.clock, s.full_at = S.clock + WARN_FIRST - FIRES_AFTER + SHOT_TAKES;
    if (s.wounded.empty())
        show(fmt("%s is about to shoot the guard %s", player_is() == JASON ? "Lucia" : "Jason", side_of(guard).c_str()));
    turn_to(partner, place_of(guard));
    if (!call("WEAPON::IS_PED_ARMED", "h,i32->b", {partner, 4}).yes()) // off their back, with the animation for it
        call("WEAPON::SET_CURRENT_PED_WEAPON", "h,u32,b,i32,b,b,i32->", {partner, gun, false, 0, false, false, 4});
}

// The bar, every frame: what they do is only looked at ten times a second, and with the bar drawn just then it was seen blinking (in game).
// It is full when the shot falls. Until that is seen it waits a little before the end, and longer before it while they don't aim yet.
static void draw_bar()
{
    Securing& s = *S.securing;
    if (s.step != Securing::GUARD || !s.guard || !exists(*s.guard)) {
        if (S.on["glow"] && s.hunt && s.hunted && exists(*s.hunted) && !S.alert) // on their way: it points at the guard they go to
            point_out(place_of(*s.hunted), 0);
        return;
    }
    if (s.aim_from == NEVER) { // empty until the gun is out and they start aiming
        s.bar_at = S.clock, s.filled = 0;
        return point_out(place_of(*s.guard), 0);
    }
    const double whole = std::max(s.full_at - s.sign_from, 0.1), gone = S.clock - s.sign_from, dt = s.bar_at == NEVER ? 0 : S.clock - s.bar_at;
    const double to = s.shot_at != NEVER ? 1 : std::min(gone / whole, s.aims ? 0.96 : 0.85);
    s.bar_at = S.clock, s.filled = std::max(s.filled, std::min(to, s.filled + dt * (s.shot_at != NEVER ? 8 : 2))); // never back, never a jump
    point_out(place_of(*s.guard), s.filled);
}

// The guard is as before, and not shot at.
static void let_off(Handle partner, Handle guard, bool for_good, const std::string& why)
{
    Securing& s = *S.securing;
    call("TASK::CLEAR_PED_TASKS", "h,b,b->", {partner, true, false});
    call("ENTITY::SET_ENTITY_INVINCIBLE", "h,b->", {guard, false});
    if (for_good)
        s.wounded.insert(guard.lo ^ guard.hi), s.unreached++;
    s.guard.reset();
    back_to_it(partner, why);
}

static void wound(Handle partner)
{
    Securing& s = *S.securing;
    const Handle guard = *s.guard;
    if (!exists(guard)) {
        s.guard.reset();
        return back_to_it(partner, "the guard is gone, on with it");
    }
    if (s.shot_at == NEVER && gave_up(guard)) {
        say("secure: that guard gave up, no shot");
        return let_off(partner, guard, false, "that guard gave up");
    }
    const double since = S.clock - s.shoot_from;
    const bool armed = call("WEAPON::IS_PED_ARMED", "h,i32->b", {partner, 4}).yes();
    if (s.shooting == Securing::WARN) { // the sign for you, and meanwhile the gun comes out and they aim
        const double wait = s.wounded.empty() ? WARN_FIRST : WARN_NEXT;
        const bool aims = s.aim_from != NEVER && aims_at(partner, guard);
        s.aims = aims, s.full_at = (s.aim_from == NEVER ? s.shoot_from + wait - FIRES_AFTER : std::max(s.shoot_from + wait - FIRES_AFTER, s.aim_from)) + SHOT_TAKES;
        s.doing = fmt("about to shoot a guard %s, the bar is %.0f%% full, aiming: %s", side_of(guard).c_str(), s.filled * 100, tf(aims));
        if (!armed && !s.drawn && since > std::min(1.0, wait)) { // it takes too long: straight into their hands
            s.drawn = true, say("secure: the gun doesn't come out, put in their hands");
            call("WEAPON::SET_CURRENT_PED_WEAPON", "h,u32,b,i32,b,b,i32->", {partner, s.gun, true, 0, false, false, 4});
        }
        if (armed && s.aim_from == NEVER) {
            s.aim_from = s.sign_from = S.clock, s.full_at = std::max(s.shoot_from + wait - FIRES_AFTER, S.clock) + SHOT_TAKES;
            say(fmt("secure: gun out after %.1f seconds, aiming", since));
            call("PED::REGISTER_TARGET", "h,h,b->", {partner, guard, true});
            aim_at(partner, guard, false);
        }
        if (!aims && !s.aimed_twice && s.aim_from != NEVER && S.clock - s.aim_from > 0.5) {
            s.aimed_twice = true, say(fmt("secure: they don't aim yet, told once more, %.0f degrees off that guard", turned_off(partner, place_of(guard))));
            call("TASK::CLEAR_PED_TASKS", "h,b,b->", {partner, true, false});
            aim_at(partner, guard, false);
        }
        if (s.aim_from == NEVER ? since < 3 : since < wait - FIRES_AFTER || (!aims && S.clock - s.aim_from < 1.8))
            return;
        if (s.aim_from == NEVER)
            return say("secure: no gun in their hands"), let_off(partner, guard, true, "that guard is left alone");
        if (in_the_line(partner, guard)) { // before anything that ends in a shot, the fight below too
            if (s.line_from == NEVER)
                s.line_from = S.clock, say("secure: someone stands in the line of the shot, waiting");
            s.doing = "someone stands in the line of the shot";
            if (S.clock - s.line_from > 4)
                say("secure: they stay in the line, no shot"), let_off(partner, guard, true, "that guard is left alone");
            return;
        }
        const bool clear = call("ENTITY::HAS_ENTITY_CLEAR_LOS_TO_ENTITY", "h,h,i32,i32->b", {partner, guard, 1, 0}).yes();
        if (!clear) {
            s.around = !std::exchange(s.been_around, true);
            if (s.around)
                s.line_from = NEVER; // it is free now: a next wait begins anew. Once for each guard, so it always ends
            s.shooting = Securing::FIGHT, s.shoot_from = S.clock, s.doing = "moving for a clear shot";
            say("secure: no clear line of sight, moving around to take the shot");
            call("TASK::CLEAR_PED_TASKS", "h,b,b->", {partner, true, false});
            call("TASK::TASK_COMBAT_PED", "h,h,u32,i32,i32,i32->", {partner, guard, 0u, 0, -1, 0});
            return;
        }
        s.shooting = Securing::FIRE, s.shoot_from = S.clock, s.doing = "shooting at the guard";
        say(fmt("secure: told to fire after %.2f seconds, aiming already: %s, bar %.0f%%", since, tf(aims), s.filled * 100));
        if (aims)
            pull_trigger(partner, guard);
        else
            aim_at(partner, guard, true);
        return;
    }
    // The first shot is the one: seen as it goes off, or by the time since then.
    if (s.shot_at == NEVER && (call("PED::IS_PED_SHOOTING", "h->b", {partner}).yes() || (since > 0.05 && call("PED::TIME_SINCE_PED_LAST_SHOT", "h->f32", {partner}).f() < since)))
        s.shot_at = S.clock, say(fmt("secure: a shot of their own after %.2f seconds%s, bar %.0f%%", since, s.shooting == Securing::FIGHT ? ", in a fight" : s.pressed_on ? ", told twice" : "", s.filled * 100));
    if (s.shot_at == NEVER) {
        // In a fight the game picks who they shoot at and where. It is only there to get them out from behind something.
        if (s.shooting == Securing::FIGHT && in_the_line(partner, guard)) {
            s.around = s.aimed_twice = s.pressed_on = false, s.shooting = Securing::WARN, s.shoot_from = s.aim_from = S.clock;
            if (s.line_from == NEVER)
                s.line_from = S.clock;
            say(fmt("secure: someone came into the line, out of the fight after %.1f seconds, aiming at that guard", since));
            call("TASK::CLEAR_PED_TASKS", "h,b,b->", {partner, true, false});
            aim_at(partner, guard, false);
            return;
        }
        if (s.around && s.shooting == Securing::FIGHT && call("ENTITY::HAS_ENTITY_CLEAR_LOS_TO_ENTITY", "h,h,i32,i32->b", {partner, guard, 1, 0}).yes()) {
            s.around = s.aimed_twice = false, s.shooting = Securing::WARN, s.shoot_from = s.aim_from = S.clock;
            say(fmt("secure: the line is clear now, after %.1f seconds, aiming at that guard", since));
            call("TASK::CLEAR_PED_TASKS", "h,b,b->", {partner, true, false});
            aim_at(partner, guard, false);
            return;
        }
        if (s.shooting == Securing::FIRE && since > 0.7 && in_the_line(partner, guard)) // not told again, and not as in a fight either
            return say("secure: someone came into the line, no shot"), let_off(partner, guard, true, "that guard is left alone");
        if (s.shooting == Securing::FIRE && !s.pressed_on && since > 0.7) { // the first took up to 0.83 seconds in game
            s.pressed_on = true;
            if (aims_at(partner, guard))
                pull_trigger(partner, guard);
            else
                aim_at(partner, guard, true);
        }
        if (s.shooting == Securing::FIRE && since > 2) { // the way anyone in the game fights: they can't be killed by it
            s.shooting = Securing::FIGHT, s.shoot_from = S.clock, s.doing = "taking on the guard";
            say("secure: no shot came, taking on the guard as in a fight");
            call("TASK::CLEAR_PED_TASKS", "h,b,b->", {partner, true, false});
            call("TASK::TASK_COMBAT_PED", "h,h,u32,i32,i32,i32->", {partner, guard, 0u, 0, -1, 0});
        } else if (s.shooting == Securing::FIGHT && since > 5) { // nobody falls down without a shot
            say(fmt("secure: no shot (gun out: %s), that guard is left alone", tf(armed)));
            let_off(partner, guard, true, "that guard is left alone");
        }
        return;
    }
    if (S.clock - s.shot_at < 0.08)
        return;
    { // whether it was heard and hit can't be told from the shot alone: not used for anything yet
        Buf<16> gun;
        call("WEAPON::GET_CURRENT_PED_WEAPON", "h,buf,i32,b->b", {partner, gun, 0, false});
        say(fmt("secure: that shot: gun %08X, the game says shooting: %s, seen to hit: %s, bar %.0f%%, pointing %.0f degrees round, they face %.0f degrees off", gun.u(0), tf(call("PED::IS_PED_SHOOTING", "h->b", {partner}).yes()), tf(call("ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY", "h,h,b,b->b", {guard, partner, true, true}).yes()), s.filled * 100, turn_from_camera(place_of(guard)), turned_off(partner, place_of(guard))));
    }
    say(fmt("secure: someone in the line of that shot: %s, their last shot %.2f seconds ago", tf(in_the_line(partner, guard)), call("PED::TIME_SINCE_PED_LAST_SHOT", "h->f32", {partner}).f()));
    call("TASK::CLEAR_PED_TASKS", "h,b,b->", {partner, true, false});
    call("ENTITY::SET_ENTITY_INVINCIBLE", "h,b->", {guard, false});
    call("PED::SET_PED_DIES_WHEN_INJURED", "h,b->", {guard, false});
    call("PED::SET_PED_CAN_BE_INCAPACITATED", "h,b->", {guard, true});
    call("PED::_FORCE_AI_INCAPACITATION", "h->b", {guard});
    call("PED::_SET_DOWNED_DURATION", "h,f32->", {guard, -1.0});
    call("PED::_SET_PED_BLEEDOUT_TIME", "h,f32->", {guard, 1000.0});
    s.wounded.insert(guard.lo ^ guard.hi), S.put_down.insert(guard.lo ^ guard.hi), s.breather = S.clock + GUARD_BREAK;
    say(fmt("secure: guard shot, dead: %s", tf(!alive(guard))));
    S.fading = State::Fading{place_of(guard), S.clock};
    s.guard.reset();
    back_to_it(partner, "the guard is down, back to the security");
}

static void give_up(const char* why)
{
    Securing& s = *S.securing;
    if (s.now)
        s.skipped.insert(*s.now), say(fmt("secure: %s left out: %s", secure_name(*s.now).c_str(), why));
    s.now.reset();
    secure_step(Securing::PLAN, "looking for what is left");
}

// The next place to send them to. No route yet: the game looks for one as soon as they have the task.
static void next_try(Handle partner)
{
    Securing& s = *S.securing;
    s.try_from = S.clock, s.fresh = false;
    if (++s.trying < static_cast<int>(s.tries.size()))
        go_there(partner, s.tries[s.trying].to);
}

// How far a thing is from someone. Another floor counts for more, as the stairs are a detour: places are measured at the hips, and those
// of the things are on the floor or on the wall, so the first metre and a half is the same floor.
static double how_near(const Spot3& at, const Spot3& here) { return flat(at, here) + std::max(0.0, std::abs(double(at[2]) - here[2]) - 1.5) * 3; }

// What is nearest to them comes first, an alarm or a recorder. A locked door is only done when it is in the way of that.
static void pick_thing(Securing& s, const Spot3& here)
{
    double nearest = 0;
    for (const Thing& t : security_left(s.site)) {
        Spot3 at{};
        if (s.skipped.count(t) || !fixture_place(s.site, t, at))
            continue;
        if (const double way = how_near(at, here); !s.now || way < nearest)
            nearest = way, s.now = t, s.at = at;
    }
}

// Behind a door something else can be nearer than what they came for. Each is put off only once, so they never go back and forth.
static void pick_again(Securing& s, const Spot3& here)
{
    s.look_again = false;
    Securing other;
    other.site = s.site, other.skipped = s.skipped;
    pick_thing(other, here);
    if (!other.now || other.now == s.now || s.put_off.count(*other.now) || how_near(other.at, here) + 0.5 > how_near(s.at, here))
        return;
    say(fmt("secure: the %s is nearer now, %.1f m, the %s comes later, %.1f m", secure_name(*other.now).c_str(), how_near(other.at, here), secure_name(*s.now).c_str(), how_near(s.at, here)));
    s.put_off.insert(*s.now), s.now.reset();
}

// Where to try, the likeliest first, as every place without a way costs up to a second. Which doors belong to the room of the thing is
// seen with rays: for those only the other side makes sense, and behind that the same again.
static void list_tries(Handle partner, const Spot3& here)
{
    Securing& s = *S.securing;
    s.tries.clear(), s.trying = -1, s.answers.clear();
    std::vector<Spot3> stands; // from different sides, not five of the same
    for (const Spot3& to : s.stands)
        if (stands.size() < 4 && std::none_of(stands.begin(), stands.end(), [&](const Spot3& o) { return flat(o, to) < 0.6; }))
            stands.push_back(to);
    int passed = 0;
    for (const auto& [id, times] : s.used)
        passed += times;
    struct Near { int door; Spot3 sides[2]; bool placed = false; };
    std::vector<Near> near;
    for (size_t k = 0; k < s.doors.size(); k++) {
        auto& d = s.doors[k];
        d.open = open_by(d.id), d.locked = is_locked(d.id);
        if (!d.failed && d.open < 0.5 && s.used[d.id] < 3 && flat(d.middle, s.at) < 14 && (s.round > 0 || std::abs(double(d.middle[2]) - s.at[2]) < 2.5) && passed < 8)
            near.push_back({static_cast<int>(k), {}});
    }
    std::sort(near.begin(), near.end(), [&](const Near& a, const Near& b) { // those they went through already come last
        const auto &x = s.doors[a.door], &y = s.doors[b.door];
        return s.used[x.id] != s.used[y.id] ? s.used[x.id] < s.used[y.id] : flat(x.middle, s.at) < flat(y.middle, s.at);
    });
    if (near.size() > 10)
        near.resize(10);
    for (Near& n : near)
        for (int side = 0; side < 2; side++) {
            const auto& d = s.doors[n.door];
            n.sides[side] = d.front[side];
            const auto floor = floor_under(partner, n.sides[side][0], n.sides[side][1], d.middle[2] + 0.8F, 3);
            n.sides[side][2] = floor ? *floor : d.middle[2];
        }
    const auto add = [&](const Near& n, int side, bool leads = false) {
        const auto& d = s.doors[n.door];
        if (s.bad_sides.count({d.id, side}))
            return;
        Spot3 to = d.locked ? d.sides[side] : d.front[side];
        to[2] = n.sides[side][2];
        s.tries.push_back({to, n.door, side, leads});
    };
    const auto same_room = [&](const Spot3& a, const Spot3& b) {
        return std::abs(double(a[2]) - b[2]) < 1 && flat(a, b) < 15 && !ray(partner, {a[0], a[1], a[2] + 1.2F, 0}, {b[0], b[1], b[2] + 1.2F, 0});
    };
    if (!s.short_way && !stands.empty())
        s.tries.push_back({stands[0], -1, 0, true});
    std::vector<Spot3> seen_from = stands; // the room of the thing, then the rooms around it
    for (int depth = 0; depth < 3 && !seen_from.empty(); depth++) {
        std::vector<Spot3> next;
        for (Near& n : near) {
            if (n.placed)
                continue;
            const auto in = [&](int side) { return std::any_of(seen_from.begin(), seen_from.end(), [&](const Spot3& p) { return same_room(p, n.sides[side]); }); };
            const bool first = in(0), second = in(1);
            if (first == second)
                continue; // both, or neither: it doesn't lead out of here
            n.placed = true, add(n, first ? 1 : 0, true), next.push_back(n.sides[first ? 1 : 0]);
        }
        seen_from = next;
    }
    if (s.inside) { // of the doors that lead there, one they can see from where they are: the shortest way by it
        const Spot3 feet = {here[0], here[1], here[2] - 1, 0};
        const auto by = [&](const Securing::Try& t) { return t.door >= 0 && t.leads && same_room(feet, s.doors[t.door].front[t.side]) ? flat(here, t.to) + flat(t.to, s.at) : 1000.0; };
        const auto first = std::find_if(s.tries.begin(), s.tries.end(), [](const auto& t) { return t.door >= 0; });
        std::stable_sort(first, s.tries.end(), [&](const auto& a, const auto& b) { return by(a) < by(b); });
    }
    for (const Near& n : near)
        if (!n.placed)
            add(n, flat(n.sides[0], here) < flat(n.sides[1], here) ? 0 : 1);
    if (!s.short_way)
        for (size_t i = 1; i < stands.size(); i++)
            s.tries.push_back({stands[i], -1, 0, true});
    if (s.round > 0)
        for (const Near& n : near)
            add(n, flat(n.sides[0], here) < flat(n.sides[1], here) ? 1 : 0);
}

// The shortest of the ways found on your way here, from where your partner is now: the walk to that place, and on to the thing.
static const Scouting::Way* shortest_way(const Scouting& k, const Spot3& here)
{
    const Scouting::Way* best = nullptr;
    double least = 0;
    for (const auto& w : k.ways) {
        const double walk = flat(here, w.from) < 4 ? w.walk : flat(here, w.to) * 1.3, all = walk + flat(w.to, k.with.at) + (w.leads ? 0 : 1000);
        if (!best || all < least)
            best = &w, least = all;
    }
    return best;
}

// From outside: the shortest way comes first, and the places without a way last.
static void use_known(Securing& s, const Spot3& here)
{
    std::string why = "nothing known yet";
    const auto knows = [&](const std::optional<Scouting>& k) { return k && k->site == s.site && k->with.now == s.now && !k->with.tries.empty(); };
    const Scouting* const known = knows(S.scouting) ? &*S.scouting : knows(S.scouted) ? &*S.scouted : nullptr;
    // Seen in game: past the first door they were sent off to two doors that could only be reached from outside.
    if (known && s.inside && (flat(known->asked_from, here) > 4 || std::abs(double(known->asked_from[2]) - here[2]) > 1.5))
        why = "what is known is from outside";
    else if (known) {
        const Scouting& k = *known;
        std::stable_partition(s.tries.begin(), s.tries.end(), [&](const auto& t) { return std::none_of(k.none.begin(), k.none.end(), [&](const Spot3& p) { return flat(p, t.to) < 0.3; }); });
        why = fmt("%d places without a way", static_cast<int>(k.none.size()));
        if (const auto* way = shortest_way(k, here)) {
            const auto best = std::min_element(s.tries.begin(), s.tries.end(), [&](const auto& a, const auto& b) { return flat(a.to, way->to) < flat(b.to, way->to); });
            if (best != s.tries.end() && flat(best->to, way->to) < 0.8)
                std::rotate(s.tries.begin(), best, best + 1);
            why += fmt(", the shortest of %d from here: %.0f m away", static_cast<int>(k.ways.size()), flat(here, way->to));
        }
    }
    say("secure: the way in: " + why);
}

// What to do next, and the way there: to a place next to the thing, or else to a closed door near it. The game's ways don't go through
// closed doors, also when they aren't locked (seen in game), so those are done one at a time.
static void plan(Handle my_ped, Handle partner)
{
    Securing& s = *S.securing;
    const Spot3 here = place_of(partner);
    if (s.wait_till != NEVER && S.clock < s.wait_till)
        return;
    s.wait_till = NEVER;
    drop_scouting(); // one question at a time
    if (s.now && s.look_again)
        pick_again(s, here);
    if (!s.now) {
        s.look_again = false;
        pick_thing(s, here);
        if (!s.now) {
            const bool cameras = call("SCRIPT::_GET_ENTITY_FIXTURE_TYPE_COUNT", "u32,i32->i32", {s.site, CAMERA}).i() > 0;
            const std::string done = s.panels && s.tapes ? "Alarm off and camera footage gone" : s.panels ? (cameras && s.skipped.empty() ? "Alarm off. The cameras here have no recorder" : "Alarm off") : s.tapes ? "Camera footage gone" : "They can't get to the security here";
            if (!s.panels && !s.tapes) // what went well is said when it happens
                show(done);
            return end_securing(done);
        }
        find_doors(s, s.at, here);
        find_stands(s, partner);
        s.misses = 0, s.from_outside = true, s.used.clear(), s.short_way = false, s.bad_sides.clear();
        std::string all;
        for (const auto& d : s.doors)
            all += fmt(" %.1f m from it%s (open %.2f)", flat(d.middle, s.at), d.locked ? " LOCKED" : "", d.open);
        say(fmt("secure: %s %d, %.1f m away. Doors:%s", secure_name(*s.now).c_str(), s.now->second, flat(s.at, here), all.empty() ? " none" : all.c_str()));
    }
    if (s.tries.empty()) {
        list_tries(partner, here);
        if (s.from_outside)
            use_known(s, here);
        return next_try(partner);
    }
    if (s.trying < static_cast<int>(s.tries.size())) {
        const auto t = s.tries[s.trying];
        s.doing = fmt("looking for a way to %s: %d of %d", t.door < 0 ? ("the " + secure_name(*s.now)).c_str() : s.doors[t.door].locked ? "a locked door" : "a closed door", s.trying + 1, static_cast<int>(s.tries.size()));
        const double since = S.clock - s.try_from;
        const int answer = call("TASK::GET_NAVMESH_ROUTE_RESULT", "h->i32", {partner}).i(); // 2 no way, 3 a way, as the scripts read it
        s.fresh = s.fresh || answer < 2; // before that it can still be of the one before
        if (!s.fresh && since < 0.3)
            return;
        const bool close = flat(here, t.to) < 0.6 && same_floor(here, t.to);
        if (answer != 3 && !close) {
            if (answer == 2 || since > 1) {
                s.answers += fmt(" %d:%.1f", answer, since);
                next_try(partner);
            }
            return;
        }
        if (t.door < 0) {
            say(fmt("secure: a way to it, place %d, after %.1f seconds (answers%s)", s.trying + 1, S.clock - s.since, s.answers.empty() ? " none" : s.answers.c_str()));
            return secure_step(Securing::TO_THING, "going to the " + secure_name(*s.now));
        }
        const auto& d = s.doors[t.door];
        s.door = t.door, s.side = t.side;
        say(fmt("secure: no way to it, but one to a %s door %.1f m from it (try %d of %d, %.1f seconds, answers%s)", d.locked ? "locked" : "closed", flat(d.middle, s.at), s.trying + 1, static_cast<int>(s.tries.size()), S.clock - s.since, s.answers.empty() ? " none" : s.answers.c_str()));
        return secure_step(Securing::TO_DOOR, d.locked ? "going to the locked door" : "going to the closed door");
    }
    say(fmt("secure: no way to any of %d places", static_cast<int>(s.tries.size())));
    drop_secure_path();
    if (std::any_of(s.doors.begin(), s.doors.end(), [&](const auto& d) { return d.locked && d.failed && flat(d.middle, s.at) < 12; }))
        return give_up("behind a door that stays locked");
    s.short_way = false;
    if (++s.round > 2)
        return give_up("the game knows no way to it, and none to a door near it");
    if (const Spot3 me = place_of(my_ped); flat(me, here) > 1.5) { // where they stand can be the trouble
        const double t = 1.2 / flat(me, here);
        say("secure: a step towards you, then once more");
        walk_leg(partner, {static_cast<float>(here[0] + (me[0] - here[0]) * t), static_cast<float>(here[1] + (me[1] - here[1]) * t), here[2] - 1, 0});
    }
    s.wait_till = S.clock + 1.2;
}

// The way they are on, for the debug view and for walking along it when they get stuck. The game takes one question a second.
static void fetch_route(Handle partner)
{
    Securing& s = *S.securing;
    if (s.path == -1) {
        if (s.route_asked)
            return;
        s.path = call("PATH::NAVMESH_REQUEST_PATH", "h,v3,v3,i32->i32", {partner, call("ENTITY::GET_ENTITY_COORDS", "h,b->v3", {partner, true}).h(), point(s.goal), 7}).i(-1);
        s.route_asked = s.path != -1;
        return;
    }
    if (call("PATH::_NAVMESH_REQUESTED_PATH_QUERY_STATUS", "i32->u32", {s.path}).i() != 1)
        return;
    s.route.clear();
    if (call("PATH::_NAVMESH_REQUESTED_PATH_WAYPOINTS_FOUND", "i32->b", {s.path}).yes()) {
        const int many = std::min(call("PATH::_NAVMESH_REQUESTED_PATH_NUM_WAYPOINTS", "i32->i32", {s.path}).i(), 60);
        for (int i = 0; i < many; i++) {
            Spot3 at{};
            const Ret r = call("PATH::_NAVMESH_REQUESTED_PATH_WAYPOINT_BY_INDEX", "i32,i32->v3", {s.path, i});
            std::memcpy(at.data(), r.r, 12);
            s.route.push_back(at);
        }
    }
    call("PATH::_NAVMESH_CLEAR_REQUESTED_PATH", "i32->b", {s.path});
    s.path = -1, S.way_points = s.route;
}

static void push_door(const Securing::Door& d, const Spot3& from) { call("OBJECT::_SET_DOOR_RATIO_AWAY_FROM_POSITION", "u64,f32,b,v3,i32->", {d.id, 1.0, false, point(from), 2}); }
static void unlock_door(const Securing::Door& d) { call("OBJECT::_REQUEST_SET_DOOR_FLAGS", "u64,b,i32,i32,i32->", {d.id, true, 1, 0, 0}); }

// Open it away from them and walk through, in a straight line: the game's ways end at it.
static void go_through(Handle partner)
{
    Securing& s = *S.securing;
    const auto& d = s.doors[s.door];
    const Spot3 here = place_of(partner);
    secure_step(Securing::THROUGH, "going through the door");
    if (open_by(d.id) < 0.7)
        push_door(d, here);
    s.next_push = S.clock + 0.5, s.sent_on = false;
    s.goal = d.front[1 - s.side], s.goal[2] = here[2] - 1;
    s.route.clear(), s.route_asked = true, S.way_points.clear();
    walk_leg(partner, s.goal);
}
static void walk_through(Handle partner)
{
    Securing& s = *S.securing;
    auto& d = s.doors[s.door];
    const Spot3 here = place_of(partner);
    const double to_there = flat(here, d.front[1 - s.side]), to_here = flat(here, d.front[s.side]);
    s.far = to_there;
    if (to_there > 0.5 && S.clock - s.since < 5) {
        const double open = open_by(d.id);
        if (open > 0.5) { // nothing in the way: when they stand still, sent on once more, and then looked at again from here
            if (call("ENTITY::GET_ENTITY_SPEED", "h->f32", {partner}).f() > 0.3 || s.idle == NEVER)
                s.idle = S.clock;
            if (S.clock - s.idle < 0.6)
                return;
            if (!s.sent_on) {
                s.sent_on = true, s.idle = S.clock;
                say(fmt("secure: they stand in the open door, %.1f m to go, sent on", to_there));
                return walk_leg(partner, s.goal);
            }
        } else {
            if (S.clock < s.next_push || (open > 0.1 && !is_locked(d.id)) || to_there + 0.3 < to_here)
                return;
            // Still shut: seen in game, a door that was locked again right after they had opened the lock. They stood before it for 5 seconds.
            s.next_push = S.clock + 0.5;
            const bool again = is_locked(d.id);
            say(fmt("secure: the door is still shut, open %.2f%s, once more", open_by(d.id), again ? ", and locked again" : ""));
            if (again)
                unlock_door(d);
            if (!is_locked(d.id))
                push_door(d, here), walk_leg(partner, s.goal);
            return;
        }
    }
    const bool past = to_there + 0.3 < to_here;
    s.used[d.id]++;
    if (past)
        s.short_way = false, s.look_again = s.inside = true, s.bad_sides.clear(); // seen from the other side
    say(fmt("secure: %s the door after %.1f seconds, open %.2f", past ? "through" : "not through", S.clock - s.since, open_by(d.id)));
    if (!past && open_by(d.id) < 0.5 && s.used[d.id] >= 2)
        d.failed = true, s.shut.insert(d.id);
    secure_step(Securing::PLAN, past ? "through the door, going on" : "not through the door, once more");
}

// Your order to unlock one door: they go to it from your side, else from its other one, unlock it, and that is all. It stays shut, nobody is
// shot at and no alarm is touched.
static void to_the_door(Handle partner)
{
    Securing& s = *S.securing;
    const auto& d = s.doors[0];
    s.door = 0;
    Spot3 to = d.sides[s.side];
    const auto floor = floor_under(partner, to[0], to[1], d.middle[2] + 0.8F, 3);
    to[2] = floor ? *floor : d.middle[2] - 1;
    secure_step(Securing::TO_DOOR, "going to the door you want open");
    s.route.clear(), s.route_asked = false;
    go_there(partner, to);
}
static void door_again(Handle partner)
{
    Securing& s = *S.securing;
    if (!is_locked(s.doors[0].id)) {
        show("The door is unlocked");
        return end_securing("the door is unlocked");
    }
    if (s.other_side) {
        show(std::string(player_is() == JASON ? "Lucia" : "Jason") + " can't get to that door");
        return end_securing("they can't get to that door, or it stays locked");
    }
    s.other_side = true, s.side = 1 - s.side, s.bad_sides.clear();
    say("secure: from the other side of the door, then");
    to_the_door(partner);
}

// The locked door you mean: the one nearest to the middle of your view, or else the nearest one.
static std::optional<Securing::Door> door_you_mean(u32 site, Handle my_ped)
{
    constexpr double AS_FAR = 15, IN_VIEW = 25; // metres, degrees
    Securing look;
    look.site = site;
    const Spot3 me = place_of(my_ped);
    find_doors(look, me, me);
    std::optional<Securing::Door> best;
    double least = 0;
    for (const auto& d : look.doors) {
        const double way = flat(d.middle, me), off = std::fabs(turn_from_camera(d.middle));
        if (!d.locked || way > AS_FAR || std::fabs(double(d.middle[2]) - me[2]) > 3)
            continue;
        const double rank = off < IN_VIEW ? off : 1000 + way;
        if (!best || rank < least)
            best = d, least = rank;
    }
    return best;
}
static void order_unlock(Handle my_ped, Handle partner)
{
    const bool stop = S.securing && S.securing->single;
    if (S.securing)
        end_securing(stop ? "you told them to stop" : "a door first");
    if (stop)
        return;
    const u32 site = store_here(my_ped);
    const auto door = site ? door_you_mean(site, my_ped) : std::nullopt;
    if (!door)
        return show("No locked door near you");
    if (door->tool == NO_TOOL) {
        Securing::Door d = *door;
        tool_for(d, true);
        return show(door_flags(d.id) & CAN_BE_BLOWN ? "That door only opens with explosives" : "That door has no lock to pick");
    }
    if (S.robbing)
        end_robbing("a door first");
    S.securing.emplace();
    Securing& s = *S.securing;
    s.site = site, s.from = s.since = S.clock, s.single = true, s.doors = {*door}, s.at = door->middle;
    s.side = flat(door->sides[0], place_of(my_ped)) < flat(door->sides[1], place_of(my_ped)) ? 0 : 1;
    say(fmt("secure: one door ordered, site %08X, %.1f m from you, %s", site, flat(door->middle, place_of(my_ped)), side_of_place(door->middle).c_str()));
    if (!speaks(my_ped) && !speaks(partner))
        speak(my_ped, partner, WATCHING, false);
    to_the_door(partner);
}

// The door as a thing, now: the one from before can be gone, as the game makes doors anew (seen in game).
static Handle door_prop(const Securing::Door& d)
{
    if (exists(d.prop))
        return d.prop;
    for (const Handle& prop : props_near(d.middle, 2))
        if (call("OBJECT::_IS_PROP_A_DOOR", "h->b", {prop}).yes() && call("OBJECT::_GET_DOOR_FROM_ENTITY", "h->u64", {prop}).q() == d.id)
            return prop;
    return Handle{};
}

// Five seconds with the snap gun, then the lock is open.
static void pick(Handle partner)
{
    Securing& s = *S.securing;
    auto& d = s.doors[s.door];
    if (s.told != NEVER) { // unlocked: is it?
        if (is_locked(d.id) && S.clock - s.told < 0.3)
            return;
        if (is_locked(d.id) && !s.forced) {
            s.forced = true, s.told = S.clock;
            say("secure: the store's own lock event wasn't enough, the door itself is unlocked");
            unlock_door(d);
            return;
        }
        if (S.clock - s.told < (is_locked(d.id) ? 0.6 : 0.2))
            return;
        d.locked = d.failed = is_locked(d.id);
        if (d.failed)
            s.shut.insert(d.id);
        s.opened += d.locked ? 0 : 1, s.forced = false;
        say(d.locked ? "secure: that door stays locked" : "secure: the door is unlocked");
        if (d.locked)
            return secure_step(Securing::PLAN, "that door stays locked, another way");
        if (s.single)
            return door_again(partner);
        return go_through(partner);
    }
    const double picking = s.rush ? HASTY : PICKING;
    const bool screws = d.tool == SCREWS;
    const bool moves = move_hands(partner, door_prop(d), screws ? SCREWDRIVER : SNAP_GUN, screws ? AT_SCREWS : AT_LOCK);
    if (moves && s.own && s.done_at == NEVER) { // the prompt for it is on your screen: the lock opens when you have finished it, and never before
        const bool open = !is_locked(d.id);
        if (open || shows(partner, screws ? SCREWS_DONE : LOCK_DONE)) {
            s.done_at = S.clock;
            say(fmt("secure: you finished the prompt after %.1f seconds, the door %s", S.clock - s.begun, open ? "unlocked by the game" : "still locked, its last clip seen"));
        } else if (interacting(partner)) {
            s.left_at = NEVER;
        } else if (s.left_at == NEVER) {
            s.left_at = S.clock; // the game can still unlock it
        } else if (S.clock - s.left_at > 0.8) {
            say(fmt("secure: the prompt is gone after %.1f seconds and the door is still locked: once more", S.clock - s.begun));
            s.again++, s.ordered = s.seen = s.own = s.played = false, s.ordered_at = s.begun = s.clip_from = s.left_at = NEVER, s.since = S.clock;
            turn_to(partner, d.lock);
            return;
        }
    }
    s.doing = moves && s.own ? std::string("at the lock with the ") + tool_name(d.tool) + ": finish the prompt on your screen" : s.begun == NEVER ? std::string("at the door, taking the ") + tool_name(d.tool) : fmt("%s in the lock, %.0f of %.0f seconds", tool_name(d.tool), S.clock - s.begun, picking);
    // When the lock is open they finish what they are seen doing: broken off, the door was locked again (seen in game). With the snap gun
    // they stay at it by themselves, so that isn't waited for long.
    const auto finishing = [&] { return interacting(partner) && S.clock - s.done_at < (screws ? 3 : 1.2); };
    if (!moves || (s.own ? s.done_at == NEVER || S.clock - s.done_at < 0.4 || finishing() : S.clock - s.begun < picking))
        return;
    int which = -1;
    double nearest = 2;
    const int many = std::min(call("SCRIPT::_GET_ENTITY_FIXTURE_TYPE_COUNT", "u32,i32->i32", {s.site, SAFE_DOOR}).i(), 32);
    for (int i = 0; i < many; i++)
        if (Spot3 at{}; fixture_place(s.site, {SAFE_DOOR, i}, at) && std::min(flat(at, d.middle), flat(at, place_of(d.prop))) < nearest)
            nearest = std::min(flat(at, d.middle), flat(at, place_of(d.prop))), which = i;
    say(which < 0 ? std::string("secure: that door isn't one of the store's") : fmt("secure: it is door %d of the store", which));
    if (which >= 0 && is_locked(d.id)) // else the prompt did it
        call("SCRIPT::_TRIGGER_ROBBERY_ITEM_EVENT", "u32,i32,i32,h,u32->", {s.site, SAFE_DOOR, which, partner, DOOR_UNLOCK});
    call("TASK::CLEAR_PED_TASKS", "h,b,b->", {partner, true, false});
    s.told = S.clock;
}

static void switch_off(Handle partner)
{
    Securing& s = *S.securing;
    const Fixture f = fixture(s.site, *s.now);
    if (f.state >= 0 && !still_on(*s.now, f.state)) { // done, by them or by you
        const Move& move = s.now->first == PANEL ? AT_PANEL : AT_RECORDER;
        if (s.own ? interacting(partner) && S.clock - s.ordered_at < (s.rush ? 3.5 : 7) : s.seen && S.clock - s.begun < (s.rush ? 1.6 : 5) && shows(partner, move))
            return; // let them finish what they are seen doing
        (s.now->first == PANEL ? s.panels : s.tapes)++;
        say(fmt("secure: the %s is off, state %d", secure_name(*s.now).c_str(), f.state));
        const bool panel = s.now->first == PANEL;
        show(panel ? "Alarm off" : "Camera footage gone");
        s.now.reset();
        return secure_step(Securing::PLAN, panel ? "alarm off, what else is there" : "tape out, what else is there");
    }
    const Move& move = s.now->first == PANEL ? AT_PANEL : AT_RECORDER;
    if (!move_hands(partner, prop_at(s.at), f.does, move))
        return;
    if (s.own ? interacting(partner) && S.clock - s.ordered_at < (s.rush ? move.at - 1 : move.at) : S.clock - s.begun < (s.rush ? 0.6 : 1.2))
        return;
    if (s.told == NEVER || (S.clock - s.told > 0.5 && !s.forced)) {
        s.forced = s.told != NEVER, s.told = S.clock;
        call("SCRIPT::_TRIGGER_ROBBERY_ITEM_EVENT", "u32,i32,i32,h,u32->", {s.site, s.now->first, s.now->second, partner, s.now->first == PANEL ? PANEL_OFF : TAPE_OUT});
        if (f.state < 0) { // nothing to check it with
            (s.now->first == PANEL ? s.panels : s.tapes)++, s.skipped.insert(*s.now), s.now.reset();
            return secure_step(Securing::PLAN, "told it to go off, what else is there");
        }
        return;
    }
    if (S.clock - s.told > 1)
        give_up("it doesn't go off");
}

// No panel or recorder here: to the guard until they have a clear line, and one shot at the leg.
static void hunt_guard(Handle my_ped, Handle partner)
{
    Securing& s = *S.securing;
    if (!s.wounded.empty() && (s.gun == 0 || s.gun == UNARMED)) {
        show("Your partner has no gun");
        return end_securing("no gun");
    }
    if (!s.hunted || !alive(*s.hunted) || is_down(*s.hunted) || gave_up(*s.hunted)) { // one after the other, until none is left on their feet
        s.hunted = next_guard(my_ped, partner);
        s.hunt_from = S.clock;
        if (!s.hunted) {
            int down = static_cast<int>(s.wounded.size()) - s.unreached, quit = 0;
            for (const Handle& someone : s.chosen)
                quit += alive(someone) && !is_down(someone) && gave_up(someone) ? 1 : 0;
            const int yours = choose_guards(s.site, my_ped, partner).yours;
            call("WEAPON::SET_CURRENT_PED_WEAPON", "h,u32,b,i32,b,b,i32->", {partner, UNARMED, true, 0, false, false, 0});
            show((down == 0 ? std::string("No guard to take out here") : down == 1 ? std::string("One guard is down") : fmt("%d guards are down", down)) + (quit == 0 ? "" : quit == 1 ? ", one gave up" : fmt(", %d gave up", quit)) + (yours == 0 ? "" : fmt(". %d left for you", yours)));
            return end_securing(fmt("%d guards down, %d gave up, %d left for you", down, quit, yours));
        }
    }
    if (S.clock < s.breather) {
        s.doing = fmt("%d down, on to the next", static_cast<int>(s.wounded.size())), s.hunt_from = S.clock;
        return;
    }
    const Handle guard = *s.hunted;
    const Spot3 from = place_of(partner), at = place_of(guard);
    const double way = flat(from, at);
    Spot3 before = at; // not into them: they'd be in the way themselves
    for (int i = 0; i < 2; i++)
        before[i] = static_cast<float>(way < 1 ? from[i] : at[i] + (from[i] - at[i]) * 0.6 / way);
    if (way < GUARD_SHOT && (way < 1 || !struck(partner, from, before, 0.6))) {
        s.hunted.reset();
        return face_guard(partner, guard);
    }
    s.doing = fmt("going to a guard, %.0f m, %d down", way, static_cast<int>(s.wounded.size()));
    if (S.clock - s.hunt_from > 40) { // the next one, then
        say("secure: no clear line to that guard");
        s.wounded.insert(guard.lo ^ guard.hi), s.unreached++, s.hunted.reset();
        return;
    }
    if (S.clock >= s.next_walk)
        s.next_walk = S.clock + 1.5, follow_route(partner, before);
}

// Those who work there stand in the way, at the recorder above all, and bumping into someone breaks off what your partner is doing. So
// nobody near them can be bumped into. That alone isn't enough: the game still walks them around people and stops behind them (seen in
// game, in small rooms). So whoever stands near the thing is sent out, to where your partner was when you gave the order, or to you.
static void send_away(Handle my_ped, Handle someone)
{
    Securing& s = *S.securing;
    const Spot3 me = place_of(my_ped), at = place_of(someone);
    const auto far_off = [&](const Spot3& p) { return flat(p, s.at) > 3.5; };
    if (!far_off(s.start) && !far_off(me))
        return;
    const Spot3 to = far_off(s.start) ? s.start : me;
    auto& sent = s.sent.try_emplace(someone.lo ^ someone.hi, Securing::Sent{someone}).first->second;
    if (S.clock - sent.at < 3)
        return;
    sent.at = S.clock;
    if (sent.times++ == 0) {
        call("PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS", "h,b->", {someone, true}); // or they stay and stare
        call("TASK::CLEAR_PED_TASKS", "h,b,b->", {someone, true, false});
        say(fmt("secure: someone %.1f m from the %s is sent out of the way", flat(at, s.at), secure_name(*s.now).c_str()));
    } else if (sent.times > 2 && !call("ENTITY::IS_ENTITY_ON_SCREEN", "h->b", {someone}).yes()) { // no way out for them, and you don't see it
        call("ENTITY::SET_ENTITY_COORDS_NO_OFFSET", "h,v3,b,b,b,f32->", {someone, point(to), false, false, true, 0.0});
        return say("secure: they don't get out, put there while you don't look");
    }
    follow_route(someone, {to[0], to[1], to[2] - 1, 0});
}
static void clear_the_way(Handle my_ped, Handle partner)
{
    Securing& s = *S.securing;
    if (S.clock < s.next_people)
        return;
    s.next_people = S.clock + 0.3;
    if (s.start[0] == 0 && s.start[1] == 0)
        s.start = place_of(partner);
    int more = 0;
    const Spot3 here = place_of(partner);
    const double to_thing = s.now ? flat(here, s.at) : 100;
    s.near = 0;
    for (const Handle& someone : things_near(partner, to_thing < 7 ? to_thing + 2.5 : 3, 1)) {
        if (someone == my_ped || someone == partner)
            continue;
        const Spot3 at = place_of(someone);
        const double way = flat(at, here), off = s.now ? flat(at, s.at) : 100;
        if (to_thing < 7 && std::fabs(at[2] - here[2]) < 1.6 && (off < 2.5 || (way < 1.5 && off < 5)) && alive(someone) && !is_down(someone) && !is_guard(someone) && !is_police(someone))
            s.near++, send_away(my_ped, someone);
        if (way > 3)
            continue;
        double& since = s.through.try_emplace(someone.lo ^ someone.hi, -100.0).first->second;
        if (S.clock - since < 5)
            continue;
        more += since < 0 ? 1 : 0;
        since = S.clock;
        call("ENTITY::SET_ENTITY_NO_COLLISION_ENTITY", "h,h,b->", {partner, someone, false});
        call("ENTITY::SET_ENTITY_NO_COLLISION_ENTITY", "h,h,b->", {someone, partner, false}); // nor they into your partner
    }
    if (more != 0)
        say(fmt("secure: %d people in the way, they can walk through them", more));
}
static void let_them_back(Securing& s) // they react to things again
{
    for (const auto& [id, sent] : s.sent)
        if (exists(sent.who))
            call("PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS", "h,b->", {sent.who, false});
    s.sent.clear();
}

// While their hands are at one thing, the way to the next is looked for, from where they stand. So they go there at once.
static void look_ahead(Handle partner)
{
    Securing& s = *S.securing;
    if (S.broken["scout"] || !s.now)
        return;
    if (!S.scouting || S.scouting->besides != s.now) {
        Securing next;
        next.site = s.site, next.skipped = s.skipped, next.skipped.insert(*s.now);
        pick_thing(next, place_of(partner));
        if (!next.now)
            return;
        drop_scouting();
        S.scouting.emplace();
        S.scouting->site = s.site, S.scouting->besides = s.now, S.scouting->from = S.clock;
    }
    scout_on(partner);
}

static void follow_securing(Handle my_ped, Handle partner)
{
    Securing& s = *S.securing;
    if (!alive(my_ped) || !alive(partner) || my_ped == partner)
        return end_securing("someone is dead or gone", false);
    if (in_vehicle(my_ped))
        return end_securing("you got in a vehicle");
    if (apart(my_ped, partner) > ROB_AWAY)
        return end_securing("you walked away");
    if (S.clock - s.from > 600) // the locks wait for you
        return end_securing("it takes too long");
    clear_the_way(my_ped, partner);
    if (s.rush)
        call("PED::SET_PED_MOVE_RATE_OVERRIDE", "h,f32->", {partner, 1.25});
    if (s.step == Securing::GUARD)
        return wound(partner);
    if (s.hunt) {
        if (s.gun == 0) { // which gun they have: it isn't put away first
            const u32 gun = static_cast<u32>(call("WEAPON::GET_BEST_PED_WEAPON", "h,b,b->u32", {partner, false, true}).i());
            s.gun = gun == 0 ? UNARMED : gun;
            call("PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS", "h,b->", {partner, true});
            say("secure: their gun is the " + name_of(s.gun));
        }
        return hunt_guard(my_ped, partner);
    }
    hands_off(partner);
    if (s.single && s.step == Securing::PLAN)
        return door_again(partner);
    if (!s.single && S.clock >= s.next_guard) {
        s.next_guard = S.clock + 0.4;
        if (const auto guard = guard_here(my_ped, partner))
            return face_guard(partner, *guard);
    }
    if (s.step == Securing::PLAN)
        return plan(my_ped, partner);
    if (s.step == Securing::TO_DOOR || s.step == Securing::TO_THING) {
        const bool door = s.step == Securing::TO_DOOR;
        if (door)
            s.doors[s.door].locked = is_locked(s.doors[s.door].id); // you did it, or someone came out
        fetch_route(partner);
        if (!s.route.empty() && s.route_asked && s.path == -1 && s.walk_try == 0) { // "a way" can also be one that ends before a closed door
            const Spot3 end = s.route.back();
            const double off = flat(end, s.goal) + std::max(0.0, std::abs(double(s.goal[2]) - end[2]) - 0.6) * 3;
            if (off > 1.3) {
                if (door)
                    s.bad_sides.insert({s.doors[s.door].id, s.side});
                else
                    s.short_way = true;
                if (++s.misses > 8)
                    return give_up("all ways to it end before it");
                return secure_step(Securing::PLAN, fmt("the way there ends %.1f m before it, a door first", off));
            }
        }
        const int there = arrived(partner, door ? 0.45 : 0.35, door ? 1.3 : SECURE_NEAR + 0.6);
        if (there == 0)
            return;
        if (there < 0) {
            if (door) {
                auto& d = s.doors[s.door];
                if (++s.used[d.id] >= 2)
                    d.failed = true;
                return secure_step(Securing::PLAN, "they didn't get to that door, looking again");
            }
            // The door they were to go through can be closed by now: everything is looked at again from here.
            const Spot3 goal = s.goal;
            if (flat(place_of(partner), goal) < 2.5 && s.stands.size() > 1) // so close and still not there: not that place again
                s.stands.erase(std::remove_if(s.stands.begin(), s.stands.end(), [&](const Spot3& p) { return flat(p, goal) < 0.3; }), s.stands.end());
            s.short_way = flat(place_of(partner), goal) > 1.5;
            if (++s.misses < 6)
                return secure_step(Securing::PLAN, "stopped on the way, looking again from here");
            return give_up("they can't get to any place next to it");
        }
        s.from_outside = false;
        if (door && !s.doors[s.door].locked) {
            if (s.single)
                return door_again(partner);
            return go_through(partner);
        }
        call("TASK::CLEAR_PED_TASKS", "h,b,b->", {partner, true, false});
        if (door) {
            Securing::Door& d = s.doors[s.door];
            d.tool = tool_for(d, true);
            if (d.tool == NO_TOOL) { // that isn't for them
                d.failed = true, s.shut.insert(d.id), s.other_side = true;
                return secure_step(Securing::PLAN, "that door isn't for them, another way");
            }
            secure_step(Securing::PICK, std::string("at the door, taking the ") + tool_name(d.tool));
            turn_to(partner, s.doors[s.door].lock);
            return;
        }
        secure_step(Securing::OFF, s.now->first == PANEL ? "switching the alarm off" : "taking the tape out of the recorder");
        s.forced = false;
        turn_to(partner, s.at);
        return;
    }
    if (s.step == Securing::PICK)
        return pick(partner);
    if (s.step == Securing::THROUGH)
        return walk_through(partner);
    if (s.step == Securing::OFF) {
        look_ahead(partner);
        return switch_off(partner);
    }
}

// Told to hurry, or not to any more: on their way at once at the new speed.
static void hurry_secure(Handle partner)
{
    Securing& s = *S.securing;
    if (s.step == Securing::TO_DOOR || s.step == Securing::TO_THING)
        go_there(partner, s.goal);
    else if (s.step == Securing::THROUGH)
        walk_leg(partner, s.goal);
    else if (s.step == Securing::PLAN && s.trying >= 0 && s.trying < static_cast<int>(s.tries.size())) // the one they are being sent to now
        s.trying--, next_try(partner);
}

// How well a store is guarded, 0 to 4, from what is there and who.
struct Guarded { int level = 0, guards = 0, armed = 0; };
// Every guard has a gun; IS_PED_ARMED only tells whether it is out. So only how many there are counts.
static int level_of(bool eyes, bool panel, int guards) { return guards >= 4 ? 4 : guards >= 2 ? 3 : guards == 1 || panel ? 2 : eyes ? 1 : 0; }
static Guarded guarded(u32 site, Handle my_ped)
{
    const auto has = [&](int kind) { return call("SCRIPT::_GET_ENTITY_FIXTURE_TYPE_COUNT", "u32,i32->i32", {site, kind}).i() > 0; };
    Guarded g;
    for (const Handle& someone : things_near(my_ped, GUARD_IN_STORE, 1))
        if (someone != my_ped && someone != partner_now() && alive(someone) && is_guard(someone) && !is_down(someone) && in_store(site, someone))
            g.guards++, g.armed += call("WEAPON::IS_PED_ARMED", "h,i32->b", {someone, 4}).yes() ? 1 : 0;
    g.level = level_of(has(CAMERA) || has(RECORDER), has(PANEL), g.guards);
    return g;
}

// What the order is called here, by what this store has.
static std::string secure_words(const std::vector<Thing>& left)
{
    const auto has = [&](int kind) { return std::any_of(left.begin(), left.end(), [&](const Thing& t) { return t.first == kind; }); };
    return has(PANEL) && has(RECORDER) ? "DISABLE SECURITY" : has(PANEL) ? "DISABLE THE ALARM" : has(RECORDER) ? "TAKE THE TAPE" : "TAKE OUT THE GUARDS";
}

// For the debug view: what this store has, and which orders that makes.
static void look_at_store_here(u32 site, Handle my_ped, Handle partner)
{
    const auto many = [&](int kind) { return call("SCRIPT::_GET_ENTITY_FIXTURE_TYPE_COUNT", "u32,i32->i32", {site, kind}).i(); };
    S.facts.push_back(fmt("This store: %d cases, %d tills, %d safes, %d panels, %d recorders", many(CASE), many(TILL), many(1), many(PANEL), many(RECORDER)));
    std::string orders;
    if (S.on["rob"])
        orders = things_left(site).empty() ? "nothing to rob" : rob_words(site);
    if (S.on["secure"]) {
        static double next = 0; // looking for people is slow
        static bool guard = false;
        const std::vector<Thing> left = security_left(site);
        if (left.empty() && (S.clock >= next || next > S.clock + 2))
            next = S.clock + 1, guard = !choose_guards(site, my_ped, partner).theirs.empty();
        static double next_level = 0;
        static Guarded level;
        if (S.clock >= next_level || next_level > S.clock + 3)
            next_level = S.clock + 2, level = guarded(site, my_ped);
        S.facts.push_back(fmt("Security level %d of 4: %d guards, %d with the gun out", level.level, level.guards, level.armed));
        orders += (orders.empty() ? "" : ", ") + (left.empty() && !guard ? std::string("no security") : secure_words(left));
    }
    S.facts.push_back("Orders here: " + orders);
}

static void order_secure(Handle my_ped)
{
    if (S.securing) {
        const bool single = S.securing->single;
        end_securing(single ? "the security instead" : "you told them to stop");
        if (!single)
            return;
    }
    const u32 site = store_here(my_ped);
    const std::vector<Thing> left = site ? security_left(site) : std::vector<Thing>{};
    const Choice guards = site && left.empty() ? choose_guards(site, my_ped, partner_now()) : Choice{};
    if (left.empty() && guards.theirs.empty())
        return show(guards.yours > 0 ? "The other guards are yours" : "No alarm, recorder or guard here");
    if (S.robbing)
        end_robbing("the security first");
    std::string counts;
    for (int kind = 0; kind <= 16; kind++)
        if (const int many = call("SCRIPT::_GET_ENTITY_FIXTURE_TYPE_COUNT", "u32,i32->i32", {site, kind}).i(); many != 0)
            counts += fmt(" %d:%d", kind, many);
    say(fmt("secure: ordered, site %08X, by kind%s", site, counts.c_str()));
    S.securing.emplace();
    S.securing->site = site, S.securing->from = S.securing->since = S.clock, S.securing->all = left;
    S.securing->doing = "looking for the way";
    if (!guards.theirs.empty()) {
        S.securing->hunt = true, S.securing->chosen = guards.theirs, S.securing->hunted = guards.theirs.front(), S.watched = guards.standing;
        say(fmt("secure: no panel or recorder, so the guards: %d in this room, %d for your partner, %d for you", guards.all, static_cast<int>(guards.theirs.size()), guards.yours));
    }
    if (!speaks(my_ped) && !speaks(partner_now()))
        speak(my_ped, partner_now(), WATCHING, false);
}

static void sync_secure()
{
    S.part = "secure";
    const bool down = is_down(SECURE), pressed = down && !S.secure_down;
    S.secure_down = down;
    const bool door_down = is_down(UNLOCK), door_pressed = door_down && !S.unlock_down;
    S.unlock_down = door_down;
    S.alert.reset();
    if (S.fading && (S.clock - S.fading->from > 0.4 || S.clock < S.fading->from))
        S.fading.reset();
    if (S.fading)
        point_out(S.fading->at, 1, 1 - (S.clock - S.fading->from) / 0.4);
    if (S.broken["secure"]) {
        S.rows.erase(SECURE), S.rows.erase(UNLOCK);
        if (S.securing) { // never leave them or a guard as they are now
            if (S.securing->guard && exists(*S.securing->guard))
                call("ENTITY::SET_ENTITY_INVINCIBLE", "h,b->", {*S.securing->guard, false});
            let_them_back(*S.securing);
            drop_secure_path();
            S.securing.reset();
            if (const Handle partner = partner_now(); exists(partner))
                allow_guns(partner, true), call("PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS", "h,b->", {partner, false});
        }
        return;
    }
    if (!S.on["secure"]) {
        S.rows.erase(SECURE), S.rows.erase(UNLOCK);
        if (S.securing)
            end_securing("switched off");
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
        const bool both = why.empty();
        if (both && (!S.securing || S.securing->single)) {
            const u32 site = store_here(my_ped);
            if (site == 0)
                why = "no store here";
            else if (security_left(site).empty())
                if (const Choice guards = choose_guards(site, my_ped, partner); guards.theirs.empty())
                    why = guards.yours > 0 ? "the guards left in this room are yours" : "no alarm, recorder or guard here";
        }
        if (why.empty())
            S.rows[SECURE] = S.securing && !S.securing->single ? (S.securing->hunt ? "LEAVE THE GUARDS" : "LEAVE THE SECURITY") : secure_words(security_left(store_here(my_ped)));
        status("secure", why.empty() ? "offered" : "not offered: " + why);
        if (both && S.securing && S.securing->single)
            S.rows[UNLOCK] = "LEAVE THE DOOR";
        else if (const u32 site = both ? store_here(my_ped) : 0; site != 0 && door_you_mean(site, my_ped))
            S.rows[UNLOCK] = "UNLOCK THE DOOR";
        status("unlock", S.rows.count(UNLOCK) ? "offered" : "not offered");
    } else if (S.menu_open && door_pressed && S.made.count(UNLOCK)) {
        S.rows.erase(UNLOCK);
        order_unlock(my_ped, partner);
    } else if (S.menu_open && S.made.count(SECURE)) {
        if (pressed) {
            S.rows.erase(SECURE);
            S.last_status.erase("secure");
            order_secure(my_ped);
        }
    } else if (!S.menu_open && (S.rows.count(SECURE) || S.rows.count(UNLOCK))) {
        S.rows.erase(SECURE), S.rows.erase(UNLOCK);
        S.last_status.erase("secure");
    }
    if (!S.securing)
        return;
    bool other = S.robbing.has_value();
    for (const char* button : {"A", "B", "X", "Y", "LB"})
        other = other || (S.menu_open && !S.crims && host::pad_down(button));
    if (other)
        return end_securing("another order", false);
    if (host::mission() || swapping())
        return end_securing(host::mission() ? "a mission" : "you switch characters", false);
    if (S.clock >= S.securing->next && !in_cutscene()) {
        S.securing->next = S.clock + 0.1;
        follow_securing(my_ped, partner);
    }
    if (S.securing && !in_cutscene())
        draw_bar();
}

// The guards they take out, lit up pink by the game's own light for things you can use, breathing. How strong it is on people is a
// number of the game's, only looked at for the log.
static std::string glow_strength()
{
    float much = 0;
    if (image_base() == 0 || !host::starts(S.image + 0xD0F0AA, "c5fa100d22cd0208") || !peek(S.image + 0x8D3BDD4, &much, 4))
        return "not known";
    return fmt("%.2f", much);
}
static void light_up(Handle guard, bool on, double much)
{
    call("GRAPHICS::_SET_HIGHLIGHT_FOR_ENTITY", "h,b,v3->", {guard, on, point(12.9 * much, 1.5 * much, 4.9 * much)}); // the game's own green goes up to 12.9
}
// Focus mode colours people itself, in blue, over that one. Flag 844 keeps a person out of it, the game's scripts use it for that.
// Who had it already keeps it afterwards.
constexpr int NO_FOCUS_COLOUR = 844;
static void take_blue(Handle guard, bool off)
{
    const auto ours = std::find(S.no_blue.begin(), S.no_blue.end(), guard);
    if (off && ours == S.no_blue.end() && !call("PED::GET_PED_CONFIG_FLAG", "h,i32->b", {guard, NO_FOCUS_COLOUR}).yes()) {
        call("PED::SET_PED_CONFIG_FLAG", "h,i32,b->", {guard, NO_FOCUS_COLOUR, true});
        S.no_blue.push_back(guard);
    } else if (!off && ours != S.no_blue.end()) {
        S.no_blue.erase(ours);
        call("PED::SET_PED_CONFIG_FLAG", "h,i32,b->", {guard, NO_FOCUS_COLOUR, false});
    }
}
static void sync_glow()
{
    S.part = "glow";
    std::vector<Handle> who;
    if (S.on["glow"] && !S.broken["glow"] && S.securing && !in_cutscene()) {
        if (S.securing->guard && exists(*S.securing->guard))
            who.push_back(*S.securing->guard);
        for (const Handle& one : S.securing->chosen)
            if (still_theirs(one) && std::find(who.begin(), who.end(), one) == who.end())
                who.push_back(one);
    }
    for (const Handle& one : S.glowing)
        if (exists(one) && std::find(who.begin(), who.end(), one) == who.end())
            light_up(one, false, 1), take_blue(one, false);
    for (const Handle& one : who)
        light_up(one, true, 0.7 - 0.3 * std::cos(S.clock * 4)), take_blue(one, true);
    if (who.size() != S.glowing.size())
        say(who.empty() ? std::string("glow: off") : fmt("glow: on %d guards, %d without the blue of focus mode, the game's strength for people: ", static_cast<int>(who.size()), static_cast<int>(S.no_blue.size())) + glow_strength());
    S.glowing = who;
    if (who.empty())
        return S.no_blue.clear();
    const Handle my_ped = player_ped();
    status("focus", fmt("%s, %s", tf(call("PLAYER::IS_SPECIAL_ABILITY_ACTIVE", "h,i32->b", {my_ped, 0}).yes()), tf(call("PLAYER::IS_SPECIAL_ABILITY_ACTIVE", "h,i32->b", {my_ped, 1}).yes())));
}

// Only for the log: every shot of your partner during an order and half a minute after it, and who took each guard of that room down.
static void watch_shots()
{
    S.part = "shots";
    if (S.broken["shots"])
        return;
    if (S.securing)
        S.order_over = S.clock;
    const Handle partner = partner_now();
    if (S.order_over == NEVER || S.clock - S.order_over > 30 || S.clock < S.order_over || in_cutscene() || !exists(partner))
        return S.watched.clear(), void(S.last_shot_ago = 0);
    const double ago = call("PED::TIME_SINCE_PED_LAST_SHOT", "h->f32", {partner}).f();
    if (ago < S.last_shot_ago && (S.shot_said == NEVER || S.clock - S.shot_said > 0.5 || S.clock < S.shot_said)) {
        const bool order = S.securing && S.securing->guard;
        S.shot_said = S.clock;
        say(fmt("shots: your partner fired, by an order: %s%s", tf(order), order && S.securing->shooting == Securing::FIGHT ? ", in a fight" : ""));
    }
    S.last_shot_ago = ago;
    for (size_t i = 0; i < S.watched.size();) {
        const Handle one = S.watched[i];
        if (exists(one) && alive(one) && !is_down(one)) {
            i++;
            continue;
        }
        if (exists(one))
            say(fmt("shots: a guard of that room went down, dead: %s, hit by your partner: %s, by you: %s", tf(!alive(one)), tf(call("ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY", "h,h,b,b->b", {one, partner, true, true}).yes()), tf(call("ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY", "h,h,b,b->b", {one, player_ped(), true, true}).yes())));
        S.watched.erase(S.watched.begin() + static_cast<long>(i));
    }
}

// For the debug view: what they are doing, what is left, the doors and where they walk.
static void look_at_securing(const std::string& name)
{
    const Handle my_ped = player_ped();
    const u32 site = S.securing ? S.securing->site : store_here(my_ped);
    if (site == 0)
        return S.facts.push_back("Security: no store here");
    std::string left;
    for (int kind : {PANEL, RECORDER}) {
        static const char* const PANELS[] = {"armed", "off", "RINGING", "destroyed"}, *const TAPES[] = {"on", "off", "tape gone", "destroyed"};
        const int many = std::min(call("SCRIPT::_GET_ENTITY_FIXTURE_TYPE_COUNT", "u32,i32->i32", {site, kind}).i(), 8);
        for (int i = 0; i < many; i++) {
            const int state = fixture(site, {kind, i}).state;
            left += fmt("%s%s %s", left.empty() ? "" : ", ", secure_name({kind, i}).c_str(), state < 0 || state > 3 ? "?" : (kind == PANEL ? PANELS : TAPES)[state]);
            if (Spot3 at{}; fixture_place(site, {kind, i}, at) && flat(at, place_of(my_ped)) < 30)
                S.marks.push_back({{at[0], at[1], at[2]}, secure_name({kind, i}), S.securing && S.securing->now == Thing{kind, i} ? 7 : 8});
        }
    }
    S.facts.push_back("Security here: " + (left.empty() ? std::string("no panel, no recorder") : left) + fmt(", %d cameras", call("SCRIPT::_GET_ENTITY_FIXTURE_TYPE_COUNT", "u32,i32->i32", {site, CAMERA}).i()));
    if (!S.securing)
        return;
    const Securing& s = *S.securing;
    S.facts.push_back(!S.on["glow"] ? std::string("Glow: switched off") : S.glowing.empty() ? std::string("Glow: on, no guard now") : fmt("Glow: on %d guards, %d without the blue of focus mode, strength ", static_cast<int>(S.glowing.size()), static_cast<int>(S.no_blue.size())) + glow_strength());
    if (s.hunt)
        S.facts.push_back(fmt("Guards your partner chose: %d", static_cast<int>(s.chosen.size())));
    S.facts.push_back(name + (s.rush ? " RUSHES the security: " : " and the security: ") + s.doing);
    for (const auto& t : s.tries)
        S.marks.push_back({{t.to[0], t.to[1], t.to[2]}, t.door < 0 ? "place" : "door side", &t - s.tries.data() == s.trying ? 7 : 8});
    if (s.step == Securing::TO_DOOR || s.step == Securing::THROUGH || s.step == Securing::TO_THING)
        S.facts.push_back(fmt("Walks: %.1f m to go%s, route of %d points", s.far, s.walk_try == 0 ? "" : s.walk_try == 1 ? ", asked again" : fmt(", at point %d", static_cast<int>(s.leg)).c_str(), static_cast<int>(s.route.size())));
    int locked = 0;
    for (const auto& d : s.doors) {
        locked += d.locked ? 1 : 0;
        if (d.locked || d.open < 0.5)
            S.marks.push_back({{d.lock[0], d.lock[1], d.lock[2]}, std::string(d.locked ? "locked, " : "closed") + (d.locked ? tool_name(d.tool) : "") + (d.failed ? ", given up" : ""), s.door >= 0 && s.doors[s.door].id == d.id ? 7 : 8});
    }
    if (!s.hunt)
        S.facts.push_back(fmt("People at the %s: %d, sent away: %d", s.now ? secure_name(*s.now).c_str() : "security", s.near, static_cast<int>(s.sent.size())));
    S.facts.push_back(fmt("Doors: %d around, %d locked, %d opened. People looked at: %d, guards down: %d. Guns put away: %d", static_cast<int>(s.doors.size()), locked, s.opened, static_cast<int>(s.people.size()), static_cast<int>(s.wounded.size()), s.put_away));
}

// The way in, looked for while you walk up to a store, so that your partner can go at once. Nobody has to walk it: the game is asked for
// one way a second, from where your partner is, until there is one.
constexpr double SCOUT_NEAR = 40;
static void drop_scouting()
{
    if (S.scouting && S.scouting->path != -1)
        call("PATH::_NAVMESH_CLEAR_REQUESTED_PATH", "i32->b", {S.scouting->path}), S.scouting->path = -1;
}
// The words for the menu: which store, and what is known of its way in.
static void sync_route_words()
{
    if (S.clock < S.next_route_words)
        return;
    S.next_route_words = S.clock + 0.5;
    S.route_words = S.scouting ? fmt("store %08X, %s", S.scouting->site, S.scouting->words.c_str()) : "no store near";
    host::menu_label("route_info", "Route: " + S.route_words);
}

static void clear_routes()
{
    show(S.scouting ? "Routes cleared, looking again" : "No store near");
    say("scout: cleared from the menu");
    drop_scouting();
    S.scouting.reset(), S.scouted.reset(); // found again within a second, when you are still there
    S.next_route_words = 0;
}

static void look_at_route()
{
    S.facts.push_back("Route to the security: " + S.route_words);
    if (S.securing || !S.scouting)
        return;
    const Scouting& k = *S.scouting;
    const auto* best = shortest_way(k, place_of(partner_now()));
    const auto near = [](const Spot3& a, const Spot3& b) { return flat(a, b) < 0.3; };
    for (size_t i = 0; i < k.with.tries.size(); i++) {
        const auto& t = k.with.tries[i];
        const auto way = std::find_if(k.ways.begin(), k.ways.end(), [&](const auto& w) { return near(w.to, t.to); });
        const bool first = best && near(best->to, t.to);
        S.marks.push_back({{t.to[0], t.to[1], t.to[2]}, std::string(t.door < 0 ? "place" : "door side") + (!k.over && i == k.at ? ": asked now" : way != k.ways.end() ? fmt(": %.0f m", way->walk) + (first ? ", FIRST" : "")
            : std::any_of(k.none.begin(), k.none.end(), [&](const Spot3& p) { return near(p, t.to); }) ? ": no way" : ""), first ? 7 : 8});
    }
}

static void sync_scouting()
{
    S.part = "scout";
    sync_route_words();
    if (S.securing && S.securing->step == Securing::OFF && S.scouting && S.scouting->besides == S.securing->now)
        return; // that one looks ahead
    if (S.broken["scout"] || !S.on["secure"] || S.broken["secure"] || S.securing || S.robbing || host::mission() || in_cutscene() || swapping()) {
        drop_scouting();
        return;
    }
    if (S.scouting && S.scouting->besides)
        drop_scouting(), S.scouting.reset();
    static double next = 0; // looking for a store
    const Handle my_ped = player_ped(), partner = partner_now();
    if (!alive(my_ped) || !alive(partner) || partner == my_ped)
        return drop_scouting();
    if (S.clock >= next || next > S.clock + 2) {
        next = S.clock + 1;
        const Ret here = call("ENTITY::GET_ENTITY_COORDS", "h,b->v3", {my_ped, true});
        const u32 site = static_cast<u32>(call("SCRIPT::_GET_NEAREST_ROBBERY_SITE", "v3,f32,b,b->u32", {here.h(), SCOUT_NEAR, false, false}).i());
        if (site != 0 && (!S.scouting || S.scouting->site != site)) {
            drop_scouting();
            S.scouting.emplace();
            if (S.scouted && S.scouted->site != site)
                S.scouted.reset();
            S.scouting->site = S.scouting->with.site = site, S.scouting->from = S.clock;
        }
    }
    if (S.scouting && !in_vehicle(partner))
        scout_on(partner);
}

static void scout_on(Handle partner)
{
    if (S.clock < S.scouting->next)
        return;
    Scouting& k = *S.scouting;
    const Spot3 here = place_of(partner);
    if (k.over && k.besides)
        return;
    if (k.over) { // your partner walked on, or what was looked for is off: once more
        if (k.with.tries.empty() || S.clock < k.look_again)
            return;
        k.look_again = S.clock + 4;
        Securing now;
        now.site = k.site;
        pick_thing(now, here);
        if (now.now != k.with.now) { // something else is the nearest now. What is known of this one is kept: it can turn again
            std::swap(S.scouting, S.scouted);
            if (S.scouting && (S.scouting->site != S.scouted->site || S.scouting->with.now != now.now))
                S.scouting.reset();
            return;
        }
        if (flat(here, k.asked_from) < 6)
            return;
        if (k.ways.empty())
            k.none.clear(); // it can have been the place they were at
        k.over = false, k.at = 0, k.asked_from = here;
    }
    if (k.with.tries.empty()) { // what is there; a store far away isn't loaded yet
        k.next = S.clock + 2;
        if (++k.tries > 60) {
            k.words = "the store did not load";
            k.over = true;
            return;
        }
        k.with = Securing{};
        k.with.site = k.site;
        if (k.besides) {
            k.with.skipped = S.securing->skipped, k.with.shut = S.securing->shut, k.with.inside = true;
            k.with.skipped.insert(*k.besides);
        }
        pick_thing(k.with, here);
        if (!k.with.now) {
            k.over = true, k.words = "no alarm or recorder here";
            return say(fmt("scout: site %08X: no security here", k.site));
        }
        if (flat(k.with.at, here) > 60)
            return;
        std::optional<Securing> order = std::exchange(S.securing, std::move(k.with)); // these work on the order there is
        find_doors(*S.securing, S.securing->at, here);
        find_stands(*S.securing, partner);
        const bool loaded = S.securing->sighted && !S.securing->doors.empty();
        if (loaded)
            list_tries(partner, here);
        k.with = std::move(*S.securing);
        S.securing = std::move(order);
        if (!loaded)
            k.with.tries.clear();
        else {
            k.asked_from = here;
            say(fmt("scout: site %08X, the %s, %d places to ask for", k.site, secure_name(*k.with.now).c_str(), static_cast<int>(k.with.tries.size())));
        }
        return;
    }
    while (k.at < k.with.tries.size() && std::any_of(k.none.begin(), k.none.end(), [&](const Spot3& p) { return flat(p, k.with.tries[k.at].to) < 0.3; }))
        k.at++;
    if (k.at >= k.with.tries.size()) {
        k.over = true, k.look_again = S.clock + 4;
        const auto* best = shortest_way(k, here);
        const std::string words = best ? fmt("%d ways known, the shortest %.0f m", static_cast<int>(k.ways.size()), best->walk) : fmt("no way from here, %d places", static_cast<int>(k.none.size()));
        if (words != k.words)
            say("scout: " + words);
        k.words = words;
        return;
    }
    const Spot3 to = k.with.tries[k.at].to;
    if (k.ways.empty())
        k.words = fmt("looking, place %d of %d", static_cast<int>(k.at) + 1, static_cast<int>(k.with.tries.size()));
    if (k.path == -1) {
        k.path = call("PATH::NAVMESH_REQUEST_PATH", "h,v3,v3,i32->i32", {partner, point(here), point(to), 7}).i(-1);
        k.next = S.clock + (k.path == -1 ? 0.2 : 0.1);
        return;
    }
    if (call("PATH::_NAVMESH_REQUESTED_PATH_QUERY_STATUS", "i32->u32", {k.path}).i() != 1)
        return;
    double off = 1000, walk = 0;
    int many = 0;
    if (call("PATH::_NAVMESH_REQUESTED_PATH_WAYPOINTS_FOUND", "i32->b", {k.path}).yes()) {
        many = call("PATH::_NAVMESH_REQUESTED_PATH_NUM_WAYPOINTS", "i32->i32", {k.path}).i();
        if (many > 0) {
            Spot3 end = here;
            for (int i = 0; i < many; i++) {
                Spot3 to_next{};
                const Ret point_at = call("PATH::_NAVMESH_REQUESTED_PATH_WAYPOINT_BY_INDEX", "i32,i32->v3", {k.path, i});
                std::memcpy(to_next.data(), point_at.r, 12);
                walk += flat(end, to_next), end = to_next;
            }
            off = flat(end, to) + std::max(0.0, std::abs(double(to[2]) - end[2]) - 0.6) * 3;
        }
    }
    drop_scouting();
    k.next = S.clock + 0.3; // others may want to ask too
    const bool leads = k.with.tries[k.at++].leads;
    std::erase_if(k.ways, [&](const auto& w) { return flat(w.to, to) < 0.3; });
    if (off >= 1.3)
        return k.none.push_back(to);
    k.ways.push_back({to, here, walk, leads});
    if (k.ways.size() == 1)
        say(fmt("scout: a way in found, place %d of %d, %.0f m, %.0f seconds after you came near", static_cast<int>(k.at), static_cast<int>(k.with.tries.size()), walk, S.clock - k.from));
    k.words = fmt("%d ways known, looking on", static_cast<int>(k.ways.size()));
}

// In a store your partner grabs nobody who does them nothing (seen in game at a bank: they strangled a teller). When it happens anyway,
// they are told to let go, and their fists are off for as long as you are there. Someone in a fight with one of you is another matter.
static void sync_manners()
{
    S.part = "manners";
    static double next = 0;
    static bool off = false;
    if (S.broken["manners"] || (S.clock < next && next < S.clock + 1) || !(S.on["rob"] || S.on["secure"]))
        return;
    next = S.clock + 0.2;
    const Handle my_ped = player_ped(), partner = partner_now();
    if (!alive(my_ped) || !alive(partner) || my_ped == partner)
        return;
    const auto fists = [&](bool on) {
        off = !on;
        for (int flag = 0; flag < 64; flag++)
            call(on ? "PED::_CLEAR_PED_MELEE_ACTION_DISABLE_FLAG" : "PED::_SET_PED_MELEE_ACTION_DISABLE_FLAG", "h,i32->", {partner, flag});
    };
    const bool quiet = host::mission() || in_cutscene() || swapping();
    const bool fighting = call("PED::GET_PED_GRAPPLE_STATE", "h->i32", {partner}).i() != 0 || call("PED::IS_PED_IN_MELEE_COMBAT", "h->b", {partner}).yes();
    if (off && (quiet || store_here(my_ped) == 0))
        fists(true);
    if (quiet || !fighting || store_here(my_ped) == 0)
        return;
    std::optional<Handle> victim;
    for (const Handle& someone : things_near(partner, 3, 1))
        if (someone != my_ped && someone != partner && call("PED::_GET_PED_GRAPPLER", "h->h", {someone}).h() == partner)
            victim = someone;
    if (const Handle target = victim ? *victim : call("PED::GET_MELEE_TARGET_FOR_PED", "h->h", {partner}).h(); !victim && exists(target) && target != my_ped && call("ENTITY::IS_ENTITY_A_PED", "h->b", {target}).yes())
        victim = target;
    if (!victim)
        return;
    const auto fights = [&](Handle who) { return call("PED::IS_PED_IN_COMBAT", "h,h->b", {*victim, who}).yes(); };
    if (is_guard(*victim) || call("WEAPON::IS_PED_ARMED", "h,i32->b", {*victim, 4}).yes() || fights(partner) || fights(my_ped)) {
        if (off)
            fists(true);
        return;
    }
    say(fmt("manners: your partner had hold of someone: group %08X, role %08X, action %08X, order: %s. Told to let go", static_cast<u32>(call("PED::GET_PED_RELATIONSHIP_GROUP_HASH", "h->u32", {*victim}).i()),
        static_cast<u32>(call("PED::_GET_PED_ROLE", "h->u32", {*victim}).i()), static_cast<u32>(call("PED::_GET_PED_GRAPPLE_ACTION", "h->u32", {partner}).i()), S.robbing ? "rob" : S.securing ? "security" : "none"));
    call("TASK::CLEAR_PED_TASKS", "h,b,b->", {partner, true, false});
    if (!off && !(S.robbing && S.robbing->now && S.robbing->now->first == CASE)) // breaking a case is a swing too
        fists(false);
}
