// Your partner sees to the security of a store: the locked doors on the way, the alarm panel and the tape of the cameras.
//
// A store has these as fixtures, by kind, next to its tills and display cases. Each is told what happens to it with an event (the
// handlers: door 0x2DE6DC0, alarm panel 0x2DDD900, recorder 0x2DF7380), and each keeps a state. The animations are the ones you get for
// the same thing: a snap gun at a door (0xC8A25754), a hand at the panel or the recorder, whose names the fixture has itself. Only a
// player can finish the game with the snap gun, so your partner stays at it until this ends it.
// Included by better_crims.cpp: it uses what is there for the robbery.

constexpr double GUARD_IN_STORE = 40, GUARD_SHOT = 14, GUARD_BREAK = 0.5, GUARD_ALIKE = 1, GUARD_CLOSE = 5, PASSING = 4; // metres: from you, and from how far your partner shoots; seconds; metres: groups of guards this alike count as equal; nearer than this they don't walk on for a better place; seconds: nor for longer than this
constexpr double FIRES_AFTER = 0.25, SHOT_TAKES = 0.35; // from the order to the shot, seen in game with the forced shot: 0.10 to 0.42, once 0.71
constexpr double HIT_WITHIN = 0.3; // seconds after a shot in which its bullet is seen to hit
constexpr int HITS = 10, AROUNDS = 3; // shots into one guard who stays on their feet, and steps for a clear line of sight, then the others first
constexpr double FALLS_WITHIN = 0.35; // seconds after a hit in which they go down, or else the next shot
constexpr int MISSES = 4; // shots at one guard without a hit, then the others first
constexpr double WARN_FIRST = 1.5, WARN_NEXT = 0.9; // seconds from the sign to the shot: the first guard, and once it is loud anyway
constexpr int SAFE_DOOR = 5, PANEL = 7, RECORDER = 3, CAMERA = 0; // kinds of fixture
constexpr u32 DOOR_UNLOCK = 0x9C51E8D3, PANEL_OFF = 0xDB47C986, TAPE_OUT = 0x1D86007E; // doorunlock, turnoffalarmpanel, removetape
constexpr u32 SNAP_GUN = 0xC8A25754, SCREWDRIVER = 0x264B3697; // both in the game's group of things to do at a door
// Which tool a door takes, by the game's own rules (0xE7C7D0, asked for each of seven things you can do at a door). They go by the record of
// the door (0x686700, by its id), at +0x34: 1 locked, 0x100 can be blown open, 0x400 barred, 0x1000 has a lock that can be picked,
// 0x200000 broken; and by the sort of door (+0x50 of its component, byte +0xD). A lock to pick: with the snap gun at an ordinary door (sorts
// 1 and 9, 0xE7CFC0), with the screwdriver at one that rolls up (17 and 18, 0xE7CC00). To be blown open, without such a lock (0xE7D1B0):
// only with explosives. During the order for the whole store those are left out; when you point at one, your partner can put a sticky bomb
// of yours on it (wants_bomb).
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
static void around_people(const std::optional<Handle>& who);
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
static Handle door_prop(const Securing::Door& d, double round = 2);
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

// Would the game let you put explosives on it (0xE7D1B0)? A vault: no.
static bool wants_bomb(const Securing::Door& d)
{
    const u32 flags = door_flags(d.id);
    const bool sort = d.sort == 1 || (d.sort >= 3 && d.sort <= 8) || d.sort == 12;
    return sort && (flags & (DOOR_BROKEN | CAN_BE_PICKED)) != CAN_BE_PICKED && (flags & (DOOR_BROKEN | CAN_BE_BLOWN)) == CAN_BE_BLOWN && (flags & (DOOR_BROKEN | 0x400)) != 0x400;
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

// The bomb is only a thing of the mod's, in their hand and on the door: no way to make a live one was found (1.12.89 to 1.12.91). It goes
// when the order ends before it is on the door, or when you blow it.
constexpr u64 YOUR_BOMB = 0xEA459C59D4C46F6CULL; // the one in your own hand, seen in game
constexpr u64 BOMB_MODEL = 0x126DED406FCE2C6BULL; // w_preset_explosive_01, the one of the gun shop, if yours doesn't load
static void delete_prop(const Handle& prop)
{
    Buf<16> it;
    std::memcpy(it.d, static_cast<const void*>(&prop), 16);
    call("OBJECT::DELETE_OBJECT", "buf->", {it});
}
static void drop_bomb(Securing& s)
{
    if (!s.bomb)
        return;
    if (s.bomb->request != 0)
        call("VISE::_CREATE_RELEASE", "u32->b", {s.bomb->request}), s.bomb->request = 0;
    if (s.bomb->prop.valid() && exists(s.bomb->prop))
        delete_prop(s.bomb->prop);
    s.bomb->prop = Handle{};
    if (s.bomb->asked != NEVER)
        call("STREAMING::SET_MODEL_AS_NO_LONGER_NEEDED", "u64->", {YOUR_BOMB}), s.bomb->asked = NEVER;
}
static void lost_bomb(Handle partner) // left in their hand when the mod was taken out in the middle of it
{
    for (const Handle& prop : props_near(place_of(partner), 2))
        if (const u64 model = call("ENTITY::GET_ENTITY_MODEL", "h->u64", {prop}).q(); (model == BOMB_MODEL || model == YOUR_BOMB) && call("ENTITY::IS_ENTITY_ATTACHED_TO_ENTITY", "h,h->b", {prop, partner}).yes() && !(prop == call("WEAPON::GET_CURRENT_PED_WEAPON_ENTITY_INDEX", "h,i32->h", {partner, 0}).h()))
            delete_prop(prop), say("plant: a bomb was left in their hand, taken away");
}

static void end_securing(const std::string& why, bool stop)
{
    Securing& s = *S.securing;
    say(fmt("secure: over after %.0f seconds, %d doors, %d panels, %d tapes: %s", S.clock - s.from, s.opened, s.panels, s.tapes, why.c_str()));
    drop_secure_path();
    drop_bomb(s);
    const Handle partner = partner_now();
    around_people(s.straight);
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
    s.round = 0, s.wait_till = NEVER, s.ordered = s.seen = s.fresh = s.own = false, s.ordered_at = s.done_at = s.left_at = NEVER, s.clip_from = NEVER;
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
struct Hit { Spot3 at{}; bool prop = false; Handle what{}; Spot3 out{}; }; // a prop, or the building itself; out: which way that side looks
static std::optional<Hit> ray(Handle ped, const Spot3& a, const Spot3& b)
{
    Buf<16> hit, end, side, thing;
    const int probe = call("SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE", "v3,v3,i32,h,i32->i32", {point(a), point(b), -1, ped, 7}).i();
    if (probe <= 0 || call("SHAPETEST::GET_SHAPE_TEST_RESULT", "i32,buf,buf,buf,buf,b->i32", {probe, hit, end, side, thing, false}).i() != 2 || hit.d[0] == 0)
        return std::nullopt;
    const Handle what{thing.q(0), thing.q(8)};
    Hit out;
    out.prop = exists(what), out.what = what;
    if (out.prop && call("ENTITY::IS_ENTITY_A_PED", "h->b", {what}).yes())
        return std::nullopt;
    std::memcpy(out.at.data(), end.d, 12), std::memcpy(out.out.data(), side.d, 12);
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
static void walk_straight(Handle partner, const Spot3& to, bool fast, float near = 0.25F)
{
    Buf<0x50> way;
    const float speed = fast ? 3.0F : 2.0F, heading = 40000;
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

static void turn_to(Handle partner, const Spot3& at, int ms = 1500) { call("TASK::TASK_TURN_PED_TO_FACE_COORD", "h,v3,i32->", {partner, point(at), ms}); }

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
// Hands up is a task of its own, number 0 (0x469AC00), and the game's people start it by themselves (0x2CDB690). _IS_PED_INTIMIDATED only
// knows number 0x16E: with that alone someone with their hands up was still shot at. Looked for among their tasks, and in the list
// _IS_PED_INTIMIDATED itself asks (+0x350, how many at +0x3B8). For the log: all the numbers in that list.
static bool hands_up(Handle someone, std::vector<u32>* all = nullptr)
{
    if (image_base() == 0 || !host::starts(S.image + PED_OF, "564883ec20e8868f1cfb4885c0741e4889c6488b00ba") || !host::starts(S.image + PARTS_OF, "89c82500003e003d00000600753a81e1ffff01000faf")
        || !host::starts(S.image + TASK_OF, "448b41104183f8ff0f851200000031c0c3") || !host::starts(S.image + 0x469ACE4, "81a6d000000000f8ffff"))
        return false;
    struct Lock {
        Lock() { host::run(S.image + ENTER_LOCK, S.image + LOCK); }
        ~Lock() { host::run(S.image + LEAVE_LOCK, S.image + LOCK); }
    } lock;
    alignas(16) Handle one = someone;
    const u64 ped = host::run(S.image + PED_OF, reinterpret_cast<uintptr_t>(&one));
    u32 id = 0, task = 0;
    int many = 0;
    u64 tasks = 0, parts = 0;
    if (ped == 0 || !peek(ped + 0x9C, &id, 4) || (parts = host::run(S.image + PARTS_OF, id)) == 0)
        return false;
    bool up = peek(parts + 0x650, &tasks, 8) && tasks != 0 && host::run(S.image + TASK_OF, tasks, 0) != 0;
    if (peek(parts + 0x3B8, &many, 4) && many <= 26)
        for (int i = 0; i < many && peek(parts + 0x350 + i * 4, &task, 4); i++) {
            up = up || task >> 16 == 0;
            if (all)
                all->push_back(task >> 16);
        }
    return up;
}
// IS_PED_INCAPACITATED goes back to no after a while for someone who still lies there wounded. Task 0x65 doesn't: in all the logs up to
// 31 December nobody who had it ever had a gun out or got up again.
static bool lies_wounded(Handle someone)
{
    std::vector<u32> tasks;
    hands_up(someone, &tasks);
    return std::find(tasks.begin(), tasks.end(), 0x65u) != tasks.end();
}
// They gave up, or run. For the tills, the live map and the log.
static bool gave_up(Handle someone) { return hands_up(someone) || call("PED::_IS_PED_INTIMIDATED", "h->b", {someone}).yes() || call("PED::IS_PED_FLEEING", "h->b", {someone}).yes() || call("TASK::IS_PED_CUFFED", "h->b", {someone}).yes(); }
// A guard who runs or is cuffed is let off. One who gives up is not: they are wounded like the others (his decision, 30 December).
static bool let_go(Handle guard) { return call("PED::IS_PED_FLEEING", "h->b", {guard}).yes() || call("TASK::IS_PED_CUFFED", "h->b", {guard}).yes(); }
// Anyone on the floor, for every order (his decision, 1 January): nobody aims at them or tells them to leave. 70 seconds after the shot the
// game said "not incapacitated" for a guard who still lay there, and your partner went for them again. Knocked out is another state of its.
static bool knocked_out(Handle someone) { return call("PED::WAS_PED_KNOCKED_OUT", "h->b", {someone}).yes(); }
static bool is_down(Handle someone)
{
    return call("PED::IS_PED_INCAPACITATED", "h->b", {someone}).yes() || call("PED::IS_PED_FATALLY_INJURED", "h->b", {someone}).yes() || knocked_out(someone) || lies_wounded(someone);
}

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

// For a store without a panel or recorder: the guards in the room you are in, and which of them your partner takes. Those who stand together
// (his decision: not two at both ends of the store), the ones around a guard you marked before all others. Half of them, one more when they
// are odd: the others are yours, and stay yours when you give the order again. The nearest is the first.
struct Choice { std::vector<Handle> theirs, standing; int all = 0, yours = 0; };
static Choice choose_guards(u32 site, Handle my_ped, Handle partner)
{
    struct One { Handle who; double way; bool marked, armed; double from_middle = 0; };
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
        if (let_go(someone))
            continue;
        if (!asked)
            asked = true, marks = marked_ones(my_ped);
        up.push_back({someone, apart(partner, someone), is_marked(someone, marks), gun_out(someone)});
    }
    Choice c;
    c.all = static_cast<int>(up.size()) + down;
    const int most = std::clamp((c.all + 1) / 2 - done, 0, static_cast<int>(up.size()));
    const auto nearer = [](const One& a, const One& b) { return a.marked != b.marked ? a.marked : a.way < b.way; };
    std::sort(up.begin(), up.end(), nearer);
    double spread = 0; // between the two of theirs who stand furthest from each other
    if (most > 0) { // around each guard the ones nearest to them, and of those groups the closest together. A fixed limit of 5 m missed two at 5.1 (seen in game)
        struct Group { std::vector<One> all; double spread = 0, way = 0; };
        std::vector<Group> groups;
        for (const One& middle : up) {
            Group g{up};
            for (One& one : g.all)
                one.from_middle = one.who == middle.who ? 0 : apart(middle.who, one.who);
            std::sort(g.all.begin(), g.all.end(), [](const One& a, const One& b) { return a.marked != b.marked ? a.marked : a.from_middle < b.from_middle; });
            std::sort(g.all.begin(), g.all.begin() + most, nearer);
            g.way = g.all[0].way;
            for (int i = 0; i < most; i++)
                for (int j = i + 1; j < most; j++)
                    g.spread = std::max(g.spread, apart(g.all[i].who, g.all[j].who));
            groups.push_back(std::move(g));
        }
        const double least = std::min_element(groups.begin(), groups.end(), [](const Group& a, const Group& b) { return a.spread < b.spread; })->spread;
        const Group* best = nullptr;
        for (const Group& g : groups) // about the same: the one nearer to your partner
            if (g.spread <= least + GUARD_ALIKE && (!best || g.way < best->way || (g.way == best->way && g.spread < best->spread)))
                best = &g;
        up = best->all, spread = best->spread;
    }
    for (int i = 0; i < most; i++)
        c.theirs.push_back(up[i].who);
    c.yours = static_cast<int>(up.size()) - most;
    for (const One& one : up)
        c.standing.push_back(one.who);
    if (most > 0)
        status("secure guard", fmt("%.0f m from your partner, %s%s; %d marked in all; %d guards in this room, %d for your partner, at most %.1f m from each other", up[0].way, up[0].marked ? "marked by you" : "the first", up[0].armed ? ", with a gun in their hands" : std::any_of(up.begin(), up.end(), [](const One& o) { return o.armed; }) ? "; a guard with a gun out stands further off" : "", static_cast<int>(marks.size()), c.all, most, spread));
    return c;
}

// Of the guards they chose: the next one still on their feet.
static bool still_theirs(Handle guard) { return alive(guard) && !is_down(guard) && !let_go(guard) && !S.securing->wounded.count(guard.lo ^ guard.hi); }
static std::optional<Handle> next_guard(Handle my_ped, Handle partner)
{
    std::optional<Handle> best;
    double least = 0;
    bool best_later = false, best_marked = false;
    const std::vector<u32> marks = marked_ones(my_ped);
    for (const Handle& someone : S.securing->chosen) {
        if (!still_theirs(someone))
            continue;
        const double way = apart(partner, someone);
        const bool later = S.securing->later.count(someone.lo ^ someone.hi) != 0, marked = is_marked(someone, marks);
        if (!best || (later != best_later ? best_later : marked != best_marked ? marked : way < least))
            best = someone, least = way, best_later = later, best_marked = marked;
    }
    return best;
}

// Everyone but those two who could be hit, and is someone of them between two places? Nobody is shot through.
static std::vector<Spot3> others_near(Handle partner, Handle guard, double metres)
{
    std::vector<Spot3> list;
    for (const Handle& someone : things_near(partner, metres, 1))
        if (someone != partner && someone != guard && alive(someone) && !is_down(someone))
            list.push_back(place_of(someone));
    return list;
}
static bool between(const std::vector<Spot3>& people, const Spot3& from, const Spot3& to, double room)
{
    const double way = flat(from, to);
    if (way < 0.5)
        return false;
    for (const Spot3& at : people) {
        const double x = double(at[0]) - from[0], y = double(at[1]) - from[1], ax = (double(to[0]) - from[0]) / way, ay = (double(to[1]) - from[1]) / way;
        const double along = x * ax + y * ay, beside = std::fabs(x * ay - y * ax), height = from[2] + (double(to[2]) - from[2]) * along / way;
        if (along > 0.2 && along < way - 0.2 && beside < room && std::fabs(at[2] - height) < 1.2)
            return true;
    }
    return false;
}
static bool in_the_line(Handle partner, Handle guard)
{
    const Spot3 from = place_of(partner), to = place_of(guard);
    return between(others_near(partner, guard, flat(from, to) + 0.5), from, to, 0.45);
}
// Can your partner see that guard? The game's own answer went no, yes, yes, no, yes on one spot, and three shots missed on a yes, while the mod's
// ray at head height was blocked halfway (seen in game). So both have to say so.
static bool sees(Handle partner, Handle guard, std::string* why = nullptr)
{
    const Spot3 from = place_of(partner), to = place_of(guard);
    const double way = flat(from, to);
    Spot3 before = to; // not into the guard
    for (int i = 0; i < 2; i++)
        before[i] = static_cast<float>(way < 1 ? from[i] : to[i] + (from[i] - to[i]) * 0.6 / way);
    const auto in_way = way < 1 ? std::nullopt : struck(partner, from, before, 0.6);
    const bool game = call("ENTITY::HAS_ENTITY_CLEAR_LOS_TO_ENTITY", "h,h,i32,i32->b", {partner, guard, 1, 0}).yes();
    if (why)
        *why = std::string("the game says clear: ") + tf(game) + (in_way ? fmt(", something in the way %.1f m from your partner", flat(from, *in_way)) : std::string(", the mod's own ray finds nothing in the way")) + fmt(", %.1f m to that guard", way);
    return game && !in_way;
}
// The nearest place from where that guard can be shot past everyone: a few steps away, nothing on the way there, a floor, nobody on it.
// For a clear line of sight: towards the guard first (0.4 m that way was enough, seen in game), and no place they tried before.
static std::optional<Spot3> free_line_from(Handle partner, Handle guard, bool for_sight = false)
{
    const Spot3 from = place_of(partner), to = place_of(guard);
    const std::vector<Spot3> people = others_near(partner, guard, GUARD_SHOT + 5);
    int looked = 0, reach = 0, line = 0, taken = 0, high = 0, low = 0, solid = 0;
    for (const double out : {1.0, 1.8, 2.6, 3.4, 4.5})
        for (int i = 0; i < 16; i++) {
            const double turn = for_sight ? std::atan2(double(to[1]) - from[1], double(to[0]) - from[0]) + (i % 2 ? 1 : -1) * ((i + 1) / 2) * 3.14159265 / 8 : i * 3.14159265 / 8;
            const Spot3 at = {static_cast<float>(from[0] + std::cos(turn) * out), static_cast<float>(from[1] + std::sin(turn) * out), from[2], 0};
            const double way = flat(at, to);
            looked++;
            if (way < 1.5 || way > GUARD_SHOT) {
                reach++;
                continue;
            }
            if (for_sight && std::any_of(S.securing->stood.begin(), S.securing->stood.end(), [&](const Spot3& p) { return flat(p, at) < 0.8; })) {
                solid++;
                continue;
            }
            if (between(people, at, to, 0.75)) {
                line++;
                continue;
            }
            if (std::any_of(people.begin(), people.end(), [&](const Spot3& p) { return flat(p, at) < 0.7 && std::fabs(p[2] - at[2]) < 1.2; })) {
                taken++;
                continue;
            }
            Spot3 before = to; // not into the guard
            for (int k = 0; k < 2; k++)
                before[k] = static_cast<float>(to[k] + (at[k] - to[k]) * 0.6 / way);
            int* const why = struck(partner, from, at, 0.6) ? &high : struck(partner, from, at, -0.35) ? &low : struck(partner, at, before, 0.6) ? &solid : nullptr;
            if (why) {
                ++*why;
                continue;
            }
            if (const auto floor = floor_under(partner, at[0], at[1], at[2], 1.6F); floor && same_floor(at, {at[0], at[1], *floor, 0}))
                return Spot3{at[0], at[1], *floor, 0};
        }
    say(fmt("secure: no place with a free line: %d looked at, %d too near or far, %d with one of %d people in the line, %d taken, way there blocked %d, by something low %d, line blocked %d, no floor %d", looked, reach, line, static_cast<int>(people.size()), taken, high, low, solid, looked - reach - line - taken - high - low - solid));
    return std::nullopt;
}

// The number someone has in the log and on the live map, whether your partner has chosen them, and whether they are the one now.
static int number_of(Handle someone) { return S.tracked.try_emplace(someone.lo ^ someone.hi, static_cast<int>(S.tracked.size()) + 1).first->second; }
static bool chosen(Handle someone) { return S.securing && std::find(S.securing->chosen.begin(), S.securing->chosen.end(), someone) != S.securing->chosen.end(); }
static bool the_one_now(Handle someone)
{
    if (!S.securing)
        return false;
    const std::optional<Handle>& one = S.securing->step == Securing::GUARD ? S.securing->guard : S.securing->hunted;
    return one && *one == someone;
}

// Who it is that is in the way. Only for the log.
static std::string who_is_it(Handle someone)
{
    std::vector<u32> tasks;
    hands_up(someone, &tasks);
    std::string text = fmt(": %s G%d, tasks", is_police(someone) ? "police" : is_guard(someone) ? "guard" : "someone", number_of(someone));
    for (const u32 task : tasks)
        text += fmt(" %X", task);
    return text + ", down: " + tf(is_down(someone)) + ", knocked out: " + tf(knocked_out(someone)) + ", lying: " + tf(call("PED::_IS_PED_LYING_DOWN", "h->b", {someone}).yes());
}

// What a guard does, when it changes, and what is in your partner's hands. Only in the log.
static void note_doing(Handle guard, int number, bool slowly)
{
    std::vector<u32> tasks;
    std::string text = std::string("hands up: ") + tf(hands_up(guard, &tasks));
    text += std::string(", gave up: ") + tf(gave_up(guard)) + ", tasks";
    for (const u32 task : tasks)
        text += fmt(" %X", task);
    text += std::string(", gun out: ") + tf(gun_out(guard)) + ", down: " + tf(!alive(guard) || is_down(guard));
    State::Does& was = S.does[number];
    if (was.text != text && (!slowly || S.clock >= was.next))
        was.text = text, was.next = S.clock + 1, say(fmt("secure: guard G%d%s, ", number, !S.securing ? "" : chosen(guard) ? " (your partner's)" : " (yours)") + text);
}
// Every guard of the place, also those on another floor, those left for you and those in a crowd. Without an order at most one line a second for each.
static void note_guards(Handle my_ped, Handle partner, bool slowly)
{
    for (const Handle& someone : things_near(my_ped, GUARD_IN_STORE, 1))
        if (someone != my_ped && someone != partner && call("PED::IS_PED_HUMAN", "h->b", {someone}).yes() && is_guard(someone))
            note_doing(someone, number_of(someone), slowly);
}
static void note_gun(Handle partner)
{
    Securing& s = *S.securing;
    const Handle gun = call("WEAPON::GET_CURRENT_PED_WEAPON_ENTITY_INDEX", "h,i32->h", {partner, 0}).h();
    const char* const now = !gun_out(partner) ? "no gun in their hands" : !exists(gun) ? "a gun, but nothing to see in their hands" : !call("ENTITY::IS_ENTITY_VISIBLE", "h->b", {gun}).yes() ? "a gun, but it can't be seen" : "a gun in their hands";
    if (s.holds != now)
        s.holds = now, say(std::string("secure: your partner has ") + now + ", while: " + s.doing);
}

// Where everyone is while your partner goes after the guards, five times a second, in metres from where they began: P your partner and the
// way they face, Y you, G guards (* chosen, ! the one now, d down), C the others. And how far it is to the next thing in 32 directions,
// from a metre and a half up and from half a metre up. Only in the log: to see afterwards what a test looked like.
static void note_places(Handle my_ped, Handle partner)
{
    Securing& s = *S.securing;
    if (S.clock < s.next_track)
        return;
    s.next_track = S.clock + 0.2;
    const Spot3 here = place_of(partner);
    const bool first = s.track_from == NEVER;
    if (first) {
        s.track_from = S.clock, s.track_zero = here;
        S.does.clear(); // all of it again for this order
        if (!S.on["map"])
            S.tracked.clear();
    }
    const auto at = [&](const Spot3& p) { return fmt("%.1f,%.1f", p[0] - s.track_zero[0] + 0.0, p[1] - s.track_zero[1] + 0.0); };
    const double faces = call("ENTITY::GET_ENTITY_HEADING", "h->f32", {partner}).f() * 57.29578;
    std::string guards, others;
    for (const Handle& someone : things_near(partner, 25, 1)) {
        const Spot3 there = place_of(someone);
        if (someone == partner || someone == my_ped || std::fabs(there[2] - here[2]) > 2.5 || !call("PED::IS_PED_HUMAN", "h->b", {someone}).yes())
            continue;
        const int number = number_of(someone);
        const bool guard = is_guard(someone);
        std::string& list = guard ? guards : others;
        if (guards.size() + others.size() > 180)
            break;
        list += fmt(" %c%d", guard ? 'G' : 'C', number);
        list += chosen(someone) ? "*" : "";
        list += the_one_now(someone) ? "!" : "";
        list += std::string(!alive(someone) || is_down(someone) ? "d:" : ":") + at(there);
    }
    say(fmt("track: %.1f P", S.clock - s.track_from) + at(here) + fmt(",%.0f Y", faces) + at(place_of(my_ped)) + guards + others);
    note_guards(my_ped, partner, false);
    if (first || (s.walls == 0 && flat(here, s.walls_at) > 3))
        s.walls = 1, s.walls_at = here;
    if (s.walls == 0)
        return;
    std::string list = (s.walls == 1 ? "track high: " : "track low: ") + at(s.walls_at);
    for (int i = 0; i < 32; i++) {
        const double turn = i * 3.14159265 / 16;
        const auto hit = struck(partner, s.walls_at, {static_cast<float>(s.walls_at[0] + std::cos(turn) * 15), static_cast<float>(s.walls_at[1] + std::sin(turn) * 15), s.walls_at[2], 0}, s.walls == 1 ? 0.6 : -0.35);
        list += hit ? fmt(" %.0f", flat(s.walls_at, *hit) * 10) : std::string(" -"); // in tenths of a metre
    }
    say(list), s.walls = s.walls == 1 ? 2 : 0;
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
        if (guard && !down && seen && to_thing < GUARD_FROM_THING && !s.wounded.count(who) && !let_go(someone)) {
            if (armed)
                return someone;
            if (!other)
                other = someone;
        }
    }
    return other;
}

// Where the shot goes: a knee, a hand, an elbow or a foot, in his order, the first that nothing stands before; after a miss the next one. An order to
// shoot at a person goes at the middle of them. The numbers are the game's own for its bones; when it gives no place for them, knee height.
static Spot3 weak_spot(Handle partner, Handle guard)
{
    static constexpr std::pair<int, const char*> PARTS[] = {{55120, "the left knee"}, {43312, "the right knee"}, {45454, "the left foot"}, {33646, "the right foot"},
        {34606, "the left hand"}, {22798, "the right hand"}, {53675, "the left elbow"}, {54187, "the right elbow"}}; // a bullet in a leg or foot does 1.75 times as much (Leg_Damage_Modifier in common.rpf), in an arm not
    Securing& s = *S.securing;
    const Spot3 at = place_of(guard);
    Spot3 eye = place_of(partner), first{at[0], at[1], at[2] - 0.5F, 0};
    eye[2] += 0.5F;
    s.part = "knee height", s.part_now = -1;
    bool any = false;
    std::optional<Spot3> again;
    int which = -1, again_as = -1;
    for (const auto& [bone, name] : PARTS) {
        which++;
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
        if (s.parts_missed & 1u << which / 2) { // in sight of their eyes, but the bullet hit something else
            if (!again)
                again = p, again_as = which;
            continue;
        }
        s.part = name, s.part_now = which;
        return s.spot = p;
    }
    if (again)
        s.part = PARTS[again_as].second, s.part_now = again_as;
    return s.spot = again ? *again : first;
}
static u64 body_of(Handle someone);
// Only for the log: where your partner's bullets of this frame landed, from the game's own list (read from its code, 0x253D4C0).
static void bullets_of(Handle partner, Handle guard)
{
    constexpr u64 COUNTS = 0x253D4C0, MANY = 0x7642430, WHERE = 0x7641430, FROM = 0x7643450, WHAT = 0x7644460;
    u32 many = 0;
    if (image_base() == 0 || !host::starts(S.image + COUNTS, "564883ec40") || !peek(S.image + MANY, &many, 4) || many == 0 || many > 256)
        return;
    const u64 ours = body_of(partner), theirs = body_of(guard);
    std::string text;
    int listed = 0;
    for (u32 i = 0; i < many && listed < 4; i++) {
        u64 from = 0, what = 0;
        Spot3 at{};
        if (!peek(S.image + FROM + i * 8, &from, 8) || from != ours || ours == 0 || !peek(S.image + WHAT + i * 8, &what, 8) || !peek(S.image + WHERE + i * 16, at.data(), 12))
            continue;
        listed++, text += fmt("; on %s, %.2f m from where they aim, %.1f m from your partner", what == 0 ? "nothing known" : what == theirs ? "that guard" : "something else", std::hypot(flat(at, S.securing->spot), double(at[2]) - S.securing->spot[2]), flat(at, place_of(partner)));
    }
    if (listed)
        say("secure: their bullet landed" + text);
}

// Aims at the guard, or fires at a place that isn't vital. They go down by it when they had enough, wounded.
static void aim_at(Handle partner, Handle guard)
{
    Buf<0x70> how;
    const auto put = [&](size_t at, auto value) { std::memcpy(how.d + at, &value, sizeof value); };
    put(0, 0), put(0x40, 5000), put(0x50, 1.0F), put(0x5C, 1); // 0: only aims. 1 shoots, wherever they look: never given (3.63 m off, seen in game)
    std::memcpy(how.d + 4, static_cast<const void*>(&guard), 16);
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

// Told to aim while they stand turned away, they mostly stay like that: 62 to 96 degrees off after a step aside, the same 4 seconds later,
// three times of three. And clearing their tasks to tell them once more stopped a turn halfway. The turn order does turn them, 62 degrees
// in 1.3 seconds (all seen in game). So turned away, they turn first, and aim when they face that guard or don't turn any further.
constexpr double FACES_WITHIN = 30, TURN_STUCK = 0.6, TURN_TAKES = 2.6; // degrees; seconds without turning, and in all: right round takes about 2.3 (seen in game)
constexpr int TURN_FOR = 3000; // milliseconds: the turn order has to outlast the turn
// The turn order often does nothing at all, 3.5 seconds long at 123 degrees (seen in game). An order to walk does turn them, 148 to 180
// degrees in 0.7 to 1.6 seconds, sometimes only after 1.5: so a step towards that guard. On the spot only when there is no room for it.
constexpr double STEP_ROUND = 1.2, STEP_BEGINS = 1.6; // metres; seconds
static void turn_round(Handle partner, Handle guard)
{
    Securing& s = *S.securing;
    const Spot3 from = place_of(partner), at = place_of(guard);
    const double way = flat(from, at), step = std::min(STEP_ROUND, way - 0.6); // not into them
    Spot3 to = from;
    for (int i = 0; i < 2 && way > 0; i++)
        to[i] = static_cast<float>(from[i] + (at[i] - from[i]) * step / way);
    const auto floor = turned_off(partner, at) >= AIMS_WITHIN && step >= 0.6 && !struck(partner, from, to, 0.6) ? floor_under(partner, to[0], to[1], to[2], 1.6F) : std::nullopt;
    s.stepping = floor && same_floor(to, {to[0], to[1], *floor, 0});
    if (!s.stepping)
        return turn_to(partner, at, TURN_FOR);
    to[2] = *floor;
    say(fmt("secure: %.0f degrees off that guard, a step of %.1f m towards them to turn", turned_off(partner, at), step));
    follow_route(partner, to);
}
static void aim_turned(Handle partner, Handle guard)
{
    if (std::exchange(S.securing->stepping, false))
        call("TASK::CLEAR_PED_TASKS", "h,b,b->", {partner, true, false});
    aim_at(partner, guard);
}
static void turn_then_aim(Handle partner, Handle guard)
{
    Securing& s = *S.securing;
    const double off = turned_off(partner, place_of(guard));
    if (off < AIMS_WITHIN) {
        s.turn_from = NEVER;
        return aim_turned(partner, guard);
    }
    s.turn_from = s.turn_seen = S.clock, s.turn_off = off;
    say(fmt("secure: %.0f degrees off that guard, turning first", off));
    turn_round(partner, guard);
}
static bool still_turning(Handle partner, Handle guard)
{
    Securing& s = *S.securing;
    if (s.turn_from == NEVER)
        return false;
    const double off = turned_off(partner, place_of(guard));
    if (off < s.turn_off - 3)
        s.turn_off = off, s.turn_seen = S.clock;
    const double waits = s.stepping && s.turn_seen == s.turn_from ? STEP_BEGINS : TURN_STUCK; // not turned at all yet, or stopped
    if (off > FACES_WITHIN && S.clock - s.turn_seen < waits && S.clock - s.turn_from < TURN_TAKES)
        return true;
    say(fmt("secure: turned for %.1f seconds, %.0f degrees off that guard now, aiming", S.clock - s.turn_from, off));
    s.turn_from = NEVER, s.aim_from = S.clock;
    aim_turned(partner, guard);
    return true;
}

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
    allow_guns(partner, true), s.calm = false; // until it is over
    call("PED::_CLEAR_PED_COMBAT_STANCE", "h->", {partner});
    secure_step(Securing::GUARD, "about to shoot a guard, " + side_of(guard));
    s.shooting = Securing::WARN, s.shoot_from = S.clock, s.drawn = s.pressed_on = false, s.shot_at = s.aim_from = s.turn_from = NEVER, s.filled = 0, s.aimed_twice = s.aims = false, s.unaimed = 0, s.hit = false, s.missed = s.hits = s.arounds = 0, s.stood.clear(), s.next_facing = 0, s.parts_missed = 0, s.asides = 0, s.next_aside = 0, s.line_from = s.bar_at = NEVER, s.sign_from = S.clock, s.full_at = S.clock + WARN_FIRST - FIRES_AFTER + SHOT_TAKES;
    if (s.wounded.empty())
        show(fmt("%s is about to shoot the guard %s", player_is() == JASON ? "Lucia" : "Jason", side_of(guard).c_str()));
    turn_round(partner, guard);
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
    if (for_good)
        s.wounded.insert(guard.lo ^ guard.hi), s.unreached++;
    s.guard.reset();
    back_to_it(partner, why);
}
// It didn't work with this guard: tried again after the others, and only the second time left alone. One try was seen to cost them a guard
// who could be shot a moment later. On the way to a panel or recorder there is no list to come back to.
static void not_now(Handle partner, Handle guard)
{
    if (S.securing->hunt && S.securing->later.insert(guard.lo ^ guard.hi).second)
        return let_off(partner, guard, false, "that guard again later");
    let_off(partner, guard, true, "that guard is left alone");
}

// Did a bullet of your partner reach that guard? The game keeps a list of the bullets that hit something, and empties it every frame: so it is
// asked for in every tick. Yours don't count.
static void watch_hit()
{
    if (!S.securing || S.broken["secure"])
        return;
    Securing& s = *S.securing;
    const Handle partner = partner_now();
    if (s.step != Securing::GUARD || !s.guard || s.shooting != Securing::FIRE || !exists(*s.guard) || !exists(partner))
        return;
    const Handle guard = *s.guard;
    if (const double ago = call("PED::TIME_SINCE_PED_LAST_SHOT", "h->f32", {partner}).f(); ago > HIT_WITHIN || ago > S.clock - s.shoot_from)
        return;
    bullets_of(partner, guard);
    if (s.hit)
        return;
    const auto bullets = [&](bool yours) { return call("MISC::_GET_NUMBER_OF_BULLETS_IMPACTED_ENTITY", "h,b,b->i32", {guard, yours, true}).i(); };
    if (const int all = bullets(false); all > 0 && all > bullets(true))
        s.hit = true, say(fmt("secure: a bullet of theirs hit that guard, %d in this moment", all));
}

// How the guard is, for the log: does a shot in the knee hurt them, and was it really the knee?
static std::string state_of(Handle guard)
{
    Buf<16> bone;
    const bool known = call("PED::GET_PED_LAST_DAMAGE_BONE", "h,buf->b", {guard, bone}).yes();
    return fmt("health %d, last hit in part %d, down: %s, dead: %s", call("ENTITY::GET_ENTITY_HEALTH", "h->i32", {guard}).i(), known ? static_cast<int>(bone.u(0)) : -1, tf(is_down(guard)), tf(!alive(guard)));
}

constexpr int AIM_TRIES = 2;
// Aims at that guard from the start, with everything looked at anew before the next shot.
static void aim_anew(Handle partner, Handle guard)
{
    Securing& s = *S.securing;
    s.aimed_twice = s.pressed_on = s.aims = s.hit = false, s.shooting = Securing::WARN, s.shoot_from = s.aim_from = S.clock, s.shot_at = NEVER;
    call("TASK::CLEAR_PED_TASKS", "h,b,b->", {partner, true, false});
    turn_then_aim(partner, guard);
}

// They went down by your partner's bullets: they stay down, wounded.
static void leave_down(Handle partner, Handle guard)
{
    Securing& s = *S.securing;
    call("TASK::CLEAR_PED_TASKS", "h,b,b->", {partner, true, false});
    if (alive(guard)) {
        call("PED::_SET_DOWNED_DURATION", "h,f32->", {guard, -1.0});
        call("PED::_SET_PED_BLEEDOUT_TIME", "h,f32->", {guard, 1000.0});
    }
    s.wounded.insert(guard.lo ^ guard.hi), S.put_down.insert(guard.lo ^ guard.hi), s.breather = S.clock + GUARD_BREAK;
    say(fmt("secure: guard shot, dead: %s, after %d hits", tf(!alive(guard)), s.hits));
    S.fading = State::Fading{place_of(guard), S.clock};
    s.guard.reset();
    back_to_it(partner, "the guard is down, back to the security");
}

static void wound(Handle partner)
{
    Securing& s = *S.securing;
    const Handle guard = *s.guard;
    if (!exists(guard)) {
        s.guard.reset();
        return back_to_it(partner, "the guard is gone, on with it");
    }
    const bool out = !alive(guard) || is_down(guard);
    if (out && !s.hit && s.hits > 0)
        return leave_down(partner, guard);
    if (out && !s.hit) { // by you, mostly: they can be hurt by you all the time
        say(fmt("secure: that guard went down before your partner put them down, dead: %s, hit by a bullet of theirs: %s", tf(!alive(guard)), tf(s.hit)));
        return let_off(partner, guard, false, "that guard is down already");
    }
    if (s.shot_at == NEVER && let_go(guard)) {
        say("secure: that guard runs or is cuffed, no shot");
        return let_off(partner, guard, false, "that guard runs or is cuffed");
    }
    const double since = S.clock - s.shoot_from;
    const bool armed = call("WEAPON::IS_PED_ARMED", "h,i32->b", {partner, 4}).yes();
    if (s.aim_from != NEVER && s.turn_from == NEVER && s.shot_at == NEVER && (s.shooting == Securing::WARN || s.shooting == Securing::FIRE) && S.clock - s.aim_from > 1 && S.clock >= s.next_unturned && !aims_at(partner, guard)) {
        std::vector<u32> tasks; // seen in game: 4 seconds with their side to the guard, after a step aside. Why isn't known
        hands_up(partner, &tasks), s.next_unturned = S.clock + 1;
        std::string text;
        for (const u32 task : tasks)
            text += fmt(" %X", task);
        say(fmt("secure: still not aimed at that guard after %.1f seconds, %.0f degrees off, the game says aiming: %s, their tasks", S.clock - s.aim_from, turned_off(partner, place_of(guard)), tf(call("PED::_IS_PED_AIMING", "h->b", {partner}).yes())) + text);
    }
    if (s.shooting == Securing::WARN) { // the sign for you, and meanwhile the gun comes out and they aim
        const double wait = s.hits > 0 ? FIRES_AFTER : s.wounded.empty() && s.missed == 0 ? WARN_FIRST : WARN_NEXT; // hit already: the next shot at once
        const bool aims = s.aim_from != NEVER && aims_at(partner, guard);
        s.aims = aims, s.full_at = (s.aim_from == NEVER ? s.shoot_from + wait - FIRES_AFTER : std::max(s.shoot_from + wait - FIRES_AFTER, s.aim_from)) + SHOT_TAKES;
        s.doing = fmt("about to shoot a guard %s, the bar is %.0f%% full, aiming: %s", side_of(guard).c_str(), s.filled * 100, tf(aims));
        if (since > 1.5 && (s.aim_from == NEVER || S.clock - s.aim_from < 0.6) && S.clock >= s.next_facing) { // the turn order lasts that long
            std::vector<u32> tasks; // seen in game: then they turned away from the guard. Is it to follow you?
            hands_up(partner, &tasks), s.next_facing = S.clock + 0.2;
            std::string text;
            for (const u32 task : tasks)
                text += fmt(" %X", task);
            say(fmt("secure: %.1f seconds since the turn order, %.0f degrees off that guard, %.0f off you, gun out: %s, told to aim: %s, their tasks", since, turned_off(partner, place_of(guard)), turned_off(partner, place_of(player_ped())), tf(armed), tf(s.aim_from != NEVER)) + text);
        }
        if (!armed && !s.drawn && since > std::min(1.0, wait)) { // it takes too long: straight into their hands
            s.drawn = true, say("secure: the gun doesn't come out, put in their hands");
            call("WEAPON::SET_CURRENT_PED_WEAPON", "h,u32,b,i32,b,b,i32->", {partner, s.gun, true, 0, false, false, 4});
        }
        if (armed && s.aim_from == NEVER) {
            s.aim_from = s.sign_from = S.clock, s.full_at = std::max(s.shoot_from + wait - FIRES_AFTER, S.clock) + SHOT_TAKES;
            const double off = turned_off(partner, place_of(guard));
            call("PED::REGISTER_TARGET", "h,h,b->", {partner, guard, true});
            if (off < AIMS_WITHIN)
                say(fmt("secure: gun out after %.1f seconds, aiming", since)), aim_turned(partner, guard);
            else // the turn from face_guard still runs. An aim order now stops it for good: 9 seconds with their side to the guard (seen in game)
                say(fmt("secure: gun out after %.1f seconds, %.0f degrees off that guard, the turn goes on first", since, off)), s.turn_from = s.turn_seen = S.clock, s.turn_off = off;
        }
        if (still_turning(partner, guard)) {
            s.doing = fmt("turning to the guard %s, %.0f degrees to go", side_of(guard).c_str(), turned_off(partner, place_of(guard)));
            return;
        }
        if (!aims && !s.aimed_twice && s.aim_from != NEVER && S.clock - s.aim_from > 0.5) {
            s.aimed_twice = true, say(fmt("secure: they don't aim yet, told once more, %.0f degrees off that guard", turned_off(partner, place_of(guard))));
            if (turned_off(partner, place_of(guard)) < AIMS_WITHIN) // clearing would stop a turn
                call("TASK::CLEAR_PED_TASKS", "h,b,b->", {partner, true, false});
            turn_then_aim(partner, guard);
            if (s.turn_from != NEVER)
                return;
        }
        if (s.aim_from == NEVER ? since < 3 : since < wait - FIRES_AFTER || (!aims && S.clock - s.aim_from < 1.8))
            return;
        if (s.aim_from == NEVER)
            return say("secure: no gun in their hands"), not_now(partner, guard);
        if (in_the_line(partner, guard)) { // before anything that ends in a shot, the fight below too
            if (s.line_from == NEVER)
                s.line_from = S.clock, say("secure: someone stands in the line of the shot, waiting");
            s.doing = "someone stands in the line of the shot";
            if (S.clock - s.line_from > 0.5 && s.asides < 2 && S.clock >= s.next_aside) { // most just walk by
                s.next_aside = S.clock + 0.5;
                if (const auto at = free_line_from(partner, guard)) {
                    s.asides++, s.free_at = *at, s.shooting = Securing::ASIDE, s.shoot_from = S.clock;
                    say(fmt("secure: steps to a place with a free line, %.1f m away", flat(place_of(partner), *at)));
                    call("TASK::CLEAR_PED_TASKS", "h,b,b->", {partner, true, false});
                    return follow_route(partner, *at);
                }
            }
            if (S.clock - s.line_from > 4)
                say("secure: they stay in the line, no shot"), not_now(partner, guard);
            return;
        }
        std::string why;
        if (!sees(partner, guard, &why)) {
            say("secure: no clear line of sight, " + why);
            const auto place = s.arounds < AROUNDS ? free_line_from(partner, guard, true) : std::nullopt;
            if (!place) // never as in a fight and never straight at that guard: both had them run right up to them (the first seen in game)
                return say("secure: still no clear line of sight"), not_now(partner, guard);
            s.arounds++, s.free_at = *place, s.stood.push_back(s.free_at), s.line_from = NEVER; // it is free now: a next wait begins anew
            s.shooting = Securing::ASIDE, s.shoot_from = S.clock, s.doing = "moving for a clear shot";
            say(fmt("secure: steps to a place with a clear line of sight, %.1f m away", flat(place_of(partner), *place)));
            call("TASK::CLEAR_PED_TASKS", "h,b,b->", {partner, true, false});
            return follow_route(partner, s.free_at);
        }
        if (!aims) { // told to fire all the same, the bullet landed 3.63 m from that guard (seen in game)
            s.unaimed++;
            say(fmt("secure: no aim after %.1f seconds, %.0f degrees off that guard, no shot: %s", S.clock - s.aim_from, turned_off(partner, place_of(guard)), s.unaimed < AIM_TRIES ? "aiming anew" : "enough for now"));
            return s.unaimed < AIM_TRIES ? aim_anew(partner, guard) : not_now(partner, guard);
        }
        s.unaimed = 0;
        s.shooting = Securing::FIRE, s.shoot_from = S.clock, s.doing = fmt("shooting at the guard, %d hits so far", s.hits);
        call("PED::SET_PED_DIES_WHEN_INJURED", "h,b->", {guard, false}); // so they go down wounded when they had enough
        call("PED::SET_PED_CAN_BE_INCAPACITATED", "h,b->", {guard, true});
        say(fmt("secure: told to fire after %.2f seconds, aiming already: %s, bar %.0f%%", since, tf(aims), s.filled * 100));
        return pull_trigger(partner, guard);
    }
    if (s.shooting == Securing::ASIDE) { // until the line is free, they are there, or it takes too long; then they aim again
        s.doing = "stepping aside for a free line";
        std::string why;
        const bool seen = sees(partner, guard, &why), taken = in_the_line(partner, guard), open = since > 0.3 && !taken && seen;
        const double left = flat(place_of(partner), s.free_at);
        if (!open && left > 0.4 && since < 4)
            return;
        s.aimed_twice = false, s.shooting = Securing::WARN, s.shoot_from = s.aim_from = S.clock, s.line_from = NEVER;
        say(fmt("secure: line free: %s, %.1f m before that place, after %.1f seconds, aiming at that guard; someone in the line: %s, ", tf(open), left, since, tf(taken)) + why);
        call("TASK::CLEAR_PED_TASKS", "h,b,b->", {partner, true, false});
        return turn_then_aim(partner, guard);
    }
    // The first shot is the one: seen as it goes off, or by the time since then.
    if (s.shot_at == NEVER && (call("PED::IS_PED_SHOOTING", "h->b", {partner}).yes() || (since > 0.05 && call("PED::TIME_SINCE_PED_LAST_SHOT", "h->f32", {partner}).f() < since)))
        s.shot_at = S.clock, say(fmt("secure: a shot of their own after %.2f seconds%s, bar %.0f%%", since, s.pressed_on ? ", told twice" : "", s.filled * 100));
    if (s.shot_at == NEVER) {
        if (s.shooting == Securing::FIRE && since > 0.7 && in_the_line(partner, guard)) // not told again
            return say("secure: someone came into the line, no shot"), not_now(partner, guard);
        if (s.shooting == Securing::FIRE && !s.pressed_on && since > 0.7) { // the first took up to 0.83 seconds in game
            s.pressed_on = true;
            if (aims_at(partner, guard)) // or the first order goes on, and that one only shoots while they aim
                pull_trigger(partner, guard);
        }
        if (s.shooting == Securing::FIRE && since > 2) { // never as in a fight: there the game picks where they shoot, and it could be the head
            s.missed += 2;
            say(fmt("secure: no shot came (gun out: %s), %s", tf(armed), s.missed < MISSES ? "aiming again" : "enough for now"));
            s.missed < MISSES ? aim_anew(partner, guard) : not_now(partner, guard);
        }
        return;
    }
    if (S.clock - s.shot_at < (!s.hit ? HIT_WITHIN : out ? 0.08 : FALLS_WITHIN))
        return;
    {
        Buf<16> gun;
        call("WEAPON::GET_CURRENT_PED_WEAPON", "h,buf,i32,b->b", {partner, gun, 0, false});
        say(fmt("secure: that shot: gun %08X, the game says shooting: %s, seen to hit: %s, bar %.0f%%, pointing %.0f degrees round, they face %.0f degrees off", gun.u(0), tf(call("PED::IS_PED_SHOOTING", "h->b", {partner}).yes()), tf(s.hit), s.filled * 100, turn_from_camera(place_of(guard)), turned_off(partner, place_of(guard))));
    }
    say(fmt("secure: someone in the line of that shot: %s, their last shot %.2f seconds ago", tf(in_the_line(partner, guard)), call("PED::TIME_SINCE_PED_LAST_SHOT", "h->f32", {partner}).f()));
    if (!s.hit) { // nobody goes down from a shot at a table (seen in game). Aimed again, with everything looked at anew
        if (s.shooting == Securing::FIRE && s.part_now >= 0)
            s.parts_missed |= 1u << s.part_now / 2; // both knees: what stands before one mostly does before the other
        s.missed++;
        say(fmt("secure: shot %d missed that guard, %s", s.missed, s.missed < MISSES ? "aiming again" : "enough for now"));
        if (s.missed >= MISSES)
            return not_now(partner, guard);
        if (s.hits == 0)
            s.sign_from = S.clock, s.bar_at = NEVER, s.filled = 0, s.full_at = S.clock + WARN_NEXT - FIRES_AFTER + SHOT_TAKES;
        s.line_from = NEVER;
        return aim_anew(partner, guard);
    }
    s.hits++, s.missed = 0;
    say(fmt("secure: hit %d in that guard, at %s: ", s.hits, s.part) + state_of(guard));
    if (out)
        return leave_down(partner, guard);
    if (s.hits >= HITS)
        return say(fmt("secure: still on their feet after %d hits", s.hits)), not_now(partner, guard);
    s.hit = s.pressed_on = s.aimed_twice = false, s.shot_at = s.line_from = NEVER; // they keep aiming, and the next one follows at once
    s.shooting = Securing::WARN, s.shoot_from = s.aim_from = S.clock;
}

static void give_up(const char* why)
{
    Securing& s = *S.securing;
    if (s.now)
        s.skipped.insert(*s.now), say(fmt("secure: %s left out: %s", secure_name(*s.now).c_str(), why));
    s.now.reset();
    secure_step(Securing::PLAN, "looking for what is left");
}

// Two places on the floor with nothing between them at the height of the chest.
static bool one_room(Handle partner, const Spot3& a, const Spot3& b)
{
    return std::abs(double(a[2]) - b[2]) < 1 && flat(a, b) < 15 && !ray(partner, {a[0], a[1], a[2] + 1.2F, 0}, {b[0], b[1], b[2] + 1.2F, 0});
}

// The locked door that shuts the thing in, the nearest one: from the places at it through every door that isn't locked, only locked ones
// are met. None when they are in there themselves, or when a door that is only closed leads out, as they can open that.
static std::optional<int> shut_in_by(Handle partner)
{
    Securing& s = *S.securing;
    s.way_out = "no door leads out";
    const Spot3 here = place_of(partner), feet = {here[0], here[1], here[2] - 1, 0};
    // The window of a counter is in the list of doors as well, open, with a wall below it: seen in game, they were sent round the building
    // because the tape could be seen through it. Its place is over the floor, and a ray at the knees meets the building. From both sides: a
    // ray ends at the first person, and the clerk stands right in front of it (seen in game).
    std::vector<bool> window;
    for (const auto& d : s.doors) {
        const auto one = floor_under(partner, d.front[0][0], d.front[0][1], d.middle[2] + 0.8F, 3), two = floor_under(partner, d.front[1][0], d.front[1][1], d.middle[2] + 0.8F, 3);
        const float floor = std::min(one ? *one : d.middle[2], two ? *two : d.middle[2]);
        bool yes = d.middle[2] - floor > 0.5F;
        if (yes) {
            const Spot3 a = {d.front[0][0], d.front[0][1], floor + 0.35F, 0}, b = {d.front[1][0], d.front[1][1], floor + 0.35F, 0};
            const auto there = ray(partner, a, b), back = ray(partner, b, a);
            yes = (there && !there->prop) || (back && !back->prop);
            status("secure window", fmt("%.1f m from it, %.1f m over the floor: %s", flat(d.middle, s.at), d.middle[2] - floor, yes ? "a wall below it, no way through" : "nothing below it, a door"));
        }
        window.push_back(yes);
    }
    // A door that isn't open is a wall, also when it stands ajar and a ray goes through the gap. Seen in game: locked, and open by 0.12.
    const auto through_a_door = [&](const Spot3& a, const Spot3& b) {
        return std::any_of(s.doors.begin(), s.doors.end(), [&](const auto& d) {
            const double ox = (double(d.front[0][0]) - d.front[1][0]) / 2.2, oy = (double(d.front[0][1]) - d.front[1][1]) / 2.2; // out of the door, 1 m
            const double from = (a[0] - d.middle[0]) * ox + (a[1] - d.middle[1]) * oy, to = (b[0] - d.middle[0]) * ox + (b[1] - d.middle[1]) * oy;
            if ((from > 0) == (to > 0) || std::abs(double(d.middle[2]) - a[2]) > 2.5 || (open_by(d.id) >= 0.5 && !window[static_cast<size_t>(&d - s.doors.data())]))
                return false;
            const double k = from / (from - to), x = a[0] + (b[0] - a[0]) * k - d.middle[0], y = a[1] + (b[1] - a[1]) * k - d.middle[1];
            return std::abs(y * ox - x * oy) < std::max(std::abs(d.wide), d.size) / 2 + 0.1;
        });
    };
    const auto together = [&](const Spot3& a, const Spot3& b) { return !through_a_door(a, b) && one_room(partner, a, b); };
    std::vector<Spot3> seen_from = s.stands;
    std::set<size_t> done;
    std::optional<int> lock;
    bool picks = false; // one they have a tool for is named before a nearer one that has to be blown open
    while (!seen_from.empty()) {
        if (const auto p = std::find_if(seen_from.begin(), seen_from.end(), [&](const Spot3& one) { return together(one, feet); }); p != seen_from.end()) {
            s.way_out = fmt("nothing between them and %.2f,%.2f", (*p)[0], (*p)[1]);
            return std::nullopt;
        }
        std::vector<Spot3> next;
        for (size_t k = 0; k < s.doors.size(); k++) {
            const auto& d = s.doors[k];
            if (done.count(k) || window[k] || flat(d.middle, s.at) > 14 || std::abs(double(d.middle[2]) - s.at[2]) > 2.5)
                continue;
            Spot3 sides[2] = {d.front[0], d.front[1]};
            bool in[2]{};
            for (int side = 0; side < 2; side++) {
                const auto floor = floor_under(partner, sides[side][0], sides[side][1], d.middle[2] + 0.8F, 3);
                sides[side][2] = floor ? *floor : d.middle[2];
                in[side] = std::any_of(seen_from.begin(), seen_from.end(), [&](const Spot3& p) { return together(p, sides[side]); });
            }
            const bool open = open_by(d.id) >= 0.5;
            if (open ? !in[0] && !in[1] : in[0] == in[1])
                continue; // closed, and both or neither: it doesn't lead out of here
            done.insert(k);
            if (open)
                next.push_back(sides[0]), next.push_back(sides[1]);
            else if (!is_locked(d.id)) {
                if (!d.failed) {
                    s.way_out = fmt("by a closed door %.1f m from it", flat(d.middle, s.at));
                    return std::nullopt;
                }
            } else {
                auto copy = d;
                const bool tool = tool_for(copy, false) != NO_TOOL;
                if (!lock || (tool != picks ? tool : flat(d.middle, s.at) < flat(s.doors[*lock].middle, s.at)))
                    lock = static_cast<int>(k), picks = tool;
            }
        }
        seen_from = next;
    }
    return lock;
}

static void drop_at_lock(int lock, bool seen, const std::string& how)
{
    Securing& s = *S.securing;
    auto& d = s.doors[lock];
    const int tool = tool_for(d, false);
    const std::string what = !s.behind.empty() ? "The security" : s.now->first == PANEL ? "The alarm" : "The tape"; // the second one: both
    s.behind = what + (tool != NO_TOOL ? " is behind a locked door. Have it unlocked first" : wants_bomb(d) ? " is behind a door for explosives. Open that one first" : " is behind a door that can't be opened");
    S.lock_last = s.behind;
    say(fmt("secure: dropped, a locked door %.1f m from it%s, %s, after %.1f seconds (%s): %s", flat(d.middle, s.at), seen ? " shuts it in" : ", and no way at all", tool != NO_TOOL ? tool_name(tool) : wants_bomb(d) ? "explosives" : "nothing opens it", S.clock - s.since, how.c_str(), s.behind.c_str()));
    give_up("behind a locked door");
}

// His rule: behind a locked door, with a lock to pick or only for explosives, the order is dropped until he has had that door opened. Asked
// when the places at the thing gave no way and a door would be next. True when it is dropped.
static bool stopped_by_lock(Handle partner)
{
    Securing& s = *S.securing;
    const bool all = s.trying >= static_cast<int>(s.tries.size());
    if (!S.on["locked_stops"] || (!all && s.tries[s.trying].door < 0))
        return false;
    auto lock = shut_in_by(partner);
    const bool seen = lock.has_value();
    if (!seen && all) // nothing worked: then the nearest locked door it is
        for (size_t k = 0; k < s.doors.size(); k++)
            if (const auto& d = s.doors[k]; is_locked(d.id) && flat(d.middle, s.at) < 12 && (!lock || flat(d.middle, s.at) < flat(s.doors[*lock].middle, s.at)))
                lock = static_cast<int>(k);
    if (!lock)
        return false;
    const auto rest = s.tries.begin() + std::min(s.trying, static_cast<int>(s.tries.size()));
    if (const auto other = std::find_if(rest, s.tries.end(), [](const auto& t) { return t.door < 0; }); other != s.tries.end()) { // every place at it first
        std::rotate(rest, other, other + 1);
        return false;
    }
    drop_at_lock(*lock, seen, "answers" + (s.answers.empty() ? " none" : s.answers));
    return true;
}

// The next place to send them to. No route yet: the game looks for one as soon as they have the task.
static void next_try(Handle partner)
{
    Securing& s = *S.securing;
    s.try_from = S.clock, s.fresh = false;
    s.trying++;
    if (stopped_by_lock(partner))
        return;
    if (s.trying < static_cast<int>(s.tries.size()))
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
    s.tries.clear(), s.trying = -1, s.unanswered = 0, s.answers.clear();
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
        if (d.locked && S.on["locked_stops"])
            continue; // he has those opened himself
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
    const auto same_room = [&](const Spot3& a, const Spot3& b) { return one_room(partner, a, b); };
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

// Was a door opened, closed or unlocked since the ways were asked for? Then they say nothing any more. Seen in game: he unlocked the door
// to the alarm, "no way" to it was still believed, and they walked round the building.
static bool doors_changed(const Securing& then)
{
    return std::any_of(then.doors.begin(), then.doors.end(), [](const auto& d) { return is_locked(d.id) != d.locked || (open_by(d.id) < 0.5) != (d.open < 0.5); });
}

// Are they in the room of the thing already? Then no door is needed, and a no about one place at it says nothing about the others. Seen in
// game (1.12.112): the alarm 1.9 m away, a no about the first place, and off they went to a door outside.
static void places_first(Securing& s, Handle partner, const Spot3& here)
{
    const Spot3 feet = {here[0], here[1], here[2] - 1, 0};
    if (std::any_of(s.stands.begin(), s.stands.end(), [&](const Spot3& p) { return one_room(partner, feet, p); }))
        std::stable_partition(s.tries.begin(), s.tries.end(), [](const auto& t) { return t.door < 0; });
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
    else if (known && doors_changed(known->with))
        why = "a door changed since, what was known doesn't count";
    else if (known) {
        const Scouting& k = *known;
        std::stable_partition(s.tries.begin(), s.tries.end(), [&](const auto& t) { return std::none_of(k.none.begin(), k.none.end(), [&](const Spot3& p) { return flat(p, t.to) < 0.3; }); });
        const auto unknown = [&](const auto& t) { return t.door < 0 && std::none_of(k.none.begin(), k.none.end(), [&](const Spot3& p) { return flat(p, t.to) < 0.3; }); };
        if (std::any_of(s.tries.begin(), s.tries.end(), [&](const auto& t) { return t.door < 0 && !unknown(t); })) // a no about one: the others at it before any door
            std::stable_partition(s.tries.begin(), s.tries.end(), unknown);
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

// Before they take a step: is it behind a locked door? He doesn't want them to walk up to a door to find out, nor a guard shot on the way
// to it. The rays say so, and the game is asked once more about two places at it, with a question instead of a walk, as it may know a way
// round that they don't see. What was asked on your way there counts too. True while nothing is to be done yet, or when it was dropped.
static bool find_out_first(Handle partner)
{
    Securing& s = *S.securing;
    if (!S.on["locked_stops"] || s.shut_in == Securing::ASKED)
        return false;
    if (s.shut_in == Securing::NOT_ASKED) {
        s.shut_in = Securing::ASKED;
        const auto lock = shut_in_by(partner);
        if (!lock) {
            say("secure: not shut in by a locked door, as far as seen: " + S.securing->way_out);
            return false;
        }
        const auto knows = [&](const std::optional<Scouting>& k) { return k && k->site == s.site && k->with.now == s.now && !k->with.tries.empty(); };
        const Scouting* const known = knows(S.scouting) ? &*S.scouting : knows(S.scouted) ? &*S.scouted : nullptr;
        if (known && !doors_changed(known->with)) {
            int at_it = 0, no = 0;
            for (const auto& t : known->with.tries)
                if (t.door < 0)
                    at_it++, no += std::any_of(known->none.begin(), known->none.end(), [&](const Spot3& p) { return flat(p, t.to) < 0.3; }) ? 1 : 0;
            if (at_it > 0 && no == at_it)
                return drop_at_lock(*lock, true, "known already"), true;
        }
        s.ask.clear();
        for (const Spot3& to : s.stands)
            if (s.ask.size() < 2 && (s.ask.empty() || flat(s.ask[0], to) >= 0.6))
                s.ask.push_back(to);
        s.shut_in = Securing::ASKING, s.shut_by = *lock, s.ask_from = S.clock;
        s.doing = "is there a way round that locked door?";
    }
    if (s.ask.empty())
        return drop_at_lock(s.shut_by, true, "asked while they stood still"), true;
    if (s.path == -1) {
        s.path = call("PATH::NAVMESH_REQUEST_PATH", "h,v3,v3,i32->i32", {partner, call("ENTITY::GET_ENTITY_COORDS", "h,b->v3", {partner, true}).h(), point(s.ask[0]), 7}).i(-1);
        if (s.path == -1 && S.clock - s.ask_from < 3)
            return true; // it takes one question a second
    }
    if (s.path != -1 && call("PATH::_NAVMESH_REQUESTED_PATH_QUERY_STATUS", "i32->u32", {s.path}).i() != 1 && S.clock - s.ask_from < 3)
        return true;
    double off = 1000;
    if (s.path != -1) {
        if (call("PATH::_NAVMESH_REQUESTED_PATH_WAYPOINTS_FOUND", "i32->b", {s.path}).yes())
            if (const int many = call("PATH::_NAVMESH_REQUESTED_PATH_NUM_WAYPOINTS", "i32->i32", {s.path}).i(); many > 0) {
                Spot3 end{};
                const Ret r = call("PATH::_NAVMESH_REQUESTED_PATH_WAYPOINT_BY_INDEX", "i32,i32->v3", {s.path, many - 1});
                std::memcpy(end.data(), r.r, 12);
                off = flat(end, s.ask[0]) + std::max(0.0, std::abs(double(s.ask[0][2]) - end[2]) - 0.6) * 3;
            }
        call("PATH::_NAVMESH_CLEAR_REQUESTED_PATH", "i32->b", {s.path});
        s.path = -1;
    }
    if (off < 1.3) {
        say(fmt("secure: a locked door %.1f m from it, but the game knows a way round", flat(s.doors[s.shut_by].middle, s.at)));
        s.shut_in = Securing::ASKED;
        return false;
    }
    s.ask.erase(s.ask.begin()), s.ask_from = S.clock;
    return true;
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
            const std::string done = s.panels && s.tapes ? "Alarm off and camera footage gone" : s.panels ? (cameras && s.skipped.empty() ? "Alarm off. The cameras here have no recorder" : "Alarm off") : s.tapes ? "Camera footage gone" : !s.behind.empty() ? s.behind : "They can't get to the security here";
            if (!s.panels && !s.tapes) // what went well is said when it happens
                show(done);
            else if (!s.behind.empty())
                show(s.behind);
            return end_securing(done);
        }
        find_doors(s, s.at, here);
        find_stands(s, partner);
        s.shut_in = Securing::NOT_ASKED;
        s.misses = 0, s.from_outside = true, s.used.clear(), s.short_way = false, s.bad_sides.clear();
        std::string all;
        for (const auto& d : s.doors)
            all += fmt(" %.1f m from it%s (open %.2f)", flat(d.middle, s.at), d.locked ? " LOCKED" : "", d.open);
        say(fmt("secure: %s %d, %.1f m away. Doors:%s", secure_name(*s.now).c_str(), s.now->second, flat(s.at, here), all.empty() ? " none" : all.c_str()));
    }
    if (s.tries.empty()) {
        if (find_out_first(partner))
            return;
        list_tries(partner, here);
        places_first(s, partner, here);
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
                s.answers += fmt(" %s:%.1f", answer == 2 ? "no" : "no answer yet", since);
                s.unanswered += answer != 2 && t.door < 0;
                // Not a no, so the other places at it come before any door. Seen in game: they went to a locked one, with the alarm 4 m away.
                const auto rest = s.tries.begin() + s.trying + 1;
                if (const auto other = std::find_if(rest, s.tries.end(), [](const auto& o) { return o.door < 0; }); s.unanswered && t.door < 0 && other != s.tries.end())
                    std::rotate(rest, other, other + 1);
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
        const std::string why = s.unanswered ? fmt("secure: no answer yet about %d places at it", s.unanswered) : "secure: no way to it";
        say(why + fmt(", but one to a %s door %.1f m from it (try %d of %d, %.1f seconds, answers%s)", d.locked ? "locked" : "closed", flat(d.middle, s.at), s.trying + 1, static_cast<int>(s.tries.size()), S.clock - s.since, s.answers.empty() ? " none" : s.answers.c_str()));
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
        s.short_way = false, s.look_again = s.inside = true, s.bad_sides.clear(), s.shut_in = Securing::NOT_ASKED; // seen from the other side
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

// The locked door you mean: the nearest one your partner can open, with a tool or with a bomb of yours. Where you look doesn't count. Is
// there none, then the nearest locked one, to say why not.
static std::optional<Securing::Door> door_you_mean(u32 site, Handle my_ped)
{
    constexpr double AS_FAR = 15; // metres
    Securing look;
    look.site = site;
    const Spot3 me = place_of(my_ped);
    find_doors(look, me, me);
    std::optional<Securing::Door> best;
    double least = 0;
    for (const auto& d : look.doors) {
        const double way = flat(d.middle, me);
        if (!d.locked || way > AS_FAR || std::fabs(double(d.middle[2]) - me[2]) > 3)
            continue;
        const double rank = (d.tool != NO_TOOL || (S.on["plant"] && wants_bomb(d)) ? 0 : 1000) + way;
        if (!best || rank < least)
            best = d, least = rank;
    }
    return best;
}
// A sticky bomb of yours on a door. It is a thing the mod fixes there, and the mod makes the explosion, as yours, when you choose the row
// (that opens such a door, seen in game: 1.12.91). The moves are the game's own for a bomb on a wall at the height of the hips: taking it
// out (0.43 s), then pressing it on with the right hand, which is at the wall after 0.27 s, 0.6 m in front of them.
constexpr u32 STICKY_BOMB = 0x25EAE03C, STICKY_AMMO = 0xF84B15C2; // weaponspec_thrown_bomb_default, ammo_thrown_bomb
constexpr u32 AMMO_TAKEN = 0x8C646009, AMMO_GIVEN = 0x4EB1D11A; // the reasons the scripts give when they take from you, and for a new number
constexpr u32 BOMB_DICT = 0x3A3F365D; // gameplay@interaction_prop@inventory@sticky_bomb@wall@front@stand@default
static const Move BOMB_OUT = {{}, {0x686179DD}, false, 0, 0}, BOMB_ON = {{}, {0x2B8B613A}, false, 0, 0}; // fwd_mid_enter, fwd_mid_base
constexpr double BOMB_OUT_TAKES = 0.4, BOMB_TOUCHES = 0.27, BOMB_ON_TAKES = 1.4;
static int your_bombs(Handle my_ped) { return call("WEAPON::GET_PED_AMMO_BY_TYPE", "h,u32->i32", {my_ped, STICKY_AMMO}).i(); }
static bool bomb_near(const Spot3& at, double metres, bool yours) { return call("MISC::IS_PROJECTILE_TYPE_WITHIN_DISTANCE", "v3,u32,f32,b->b", {point(at), STICKY_BOMB, metres, yours}).yes(); }

static int right_hand(Handle ped)
{
    const int bone = call("ENTITY::GET_ENTITY_BONE_INDEX_BY_NAME", "h,u32->i32", {ped, PH_R_HAND}).i(-1);
    return bone >= 0 ? bone : call("PED::GET_PED_BONE_INDEX", "h,i32->i32", {ped, 57005}).i();
}
// For the log: the hand and what it holds, in the world. Yours next to theirs tells how the bomb has to sit in their hand.
static void note_hand(const char* whose, Handle ped, Handle thing)
{
    if (!debugging() || !exists(thing))
        return;
    const int bone = right_hand(ped);
    const auto three = [](const Ret& r) {
        Spot3 v{};
        std::memcpy(v.data(), &r.r[0], 12);
        return v;
    };
    const Spot3 at = three(call("ENTITY::GET_WORLD_POSITION_OF_ENTITY_BONE", "h,i32->v3", {ped, bone})), turn = three(call("ENTITY::_GET_WORLD_ROTATION_OF_ENTITY_BONE", "h,i32,b,i32->v3", {ped, bone, false, 2}));
    const Spot3 its = three(call("ENTITY::GET_ENTITY_ROTATION", "h,i32->v3", {thing, 2})), there = place_of(thing);
    say(fmt("hand: %s, bone %d at %.4f %.4f %.4f turned %.4f %.4f %.4f; the bomb %016llX at %.4f %.4f %.4f turned %.4f %.4f %.4f", whose, bone, at[0], at[1], at[2], turn[0], turn[1], turn[2],
        static_cast<unsigned long long>(call("ENTITY::GET_ENTITY_MODEL", "h->u64", {thing}).q()), there[0], there[1], there[2], its[0], its[1], its[2]));
}

// The model of the bomb you carry. It didn't come within 2 seconds at the door (1.12.92), so it is asked for from the order on.
static bool yours_loaded()
{
    auto& b = *S.securing->bomb;
    if (b.asked == NEVER) {
        b.asked = S.clock, b.known = call("STREAMING::IS_MODEL_VALID", "u64->b", {YOUR_BOMB}).yes();
        say(fmt("plant: the model of your bomb is asked for, the game knows it %s", tf(b.known)));
    }
    if (b.loaded != NEVER || !b.known)
        return b.known;
    call("STREAMING::REQUEST_MODEL", "u64->", {YOUR_BOMB});
    if (!call("STREAMING::HAS_MODEL_LOADED", "u64->b", {YOUR_BOMB}).yes())
        return false;
    b.loaded = S.clock;
    say(fmt("plant: the model of your bomb is there after %.1f seconds", b.loaded - b.asked));
    return true;
}

static void bomb_in_hand(Handle partner)
{
    auto& b = *S.securing->bomb;
    if (b.prop.valid())
        return;
    if (b.request == 0) {
        if (yours_loaded())
            b.model = YOUR_BOMB;
        else if (b.known && S.clock - S.securing->since < 3)
            return;
        else
            b.model = BOMB_MODEL;
        call("STREAMING::REQUEST_MODEL", "u64->", {b.model});
        if (call("STREAMING::HAS_MODEL_LOADED", "u64->b", {b.model}).yes())
            b.request = call("VISE::_CREATE_OBJECT_TRACKED", "u64,v3,b->u32", {b.model, point(place_of(partner)), false}).u();
        return;
    }
    const Ret made = call("VISE::_CREATE_RESULT", "u32->i32,h", {b.request});
    if (made.i() == 1) // still being made
        return;
    if (made.i() == 2)
        std::memcpy(static_cast<void*>(&b.prop), &made.r[1], 16);
    call("VISE::_CREATE_RELEASE", "u32->b", {b.request});
    b.request = 0;
    if (!b.prop.valid())
        return;
    call("STREAMING::SET_MODEL_AS_NO_LONGER_NEEDED", "u64->", {b.model});
    if (b.model == YOUR_BOMB)
        b.asked = NEVER;
    const int bone = right_hand(partner);
    // Its flat back to the door when the hand gets there, worked out from the move itself. In that move the hand bone lies 7 cm before the
    // palm, where the middle of the thing goes. Both bombs lie on their back as on a table: the back is below (-z), the wires on top (+z).
    call("ENTITY::ATTACH_ENTITY_TO_ENTITY", "h,h,i32,v3,v3,b,b,b,b,i32->", {b.prop, partner, bone, b.model == YOUR_BOMB ? point(-0.008, 0.028, -0.008) : point(-0.014, 0.051, -0.014), point(0.1961, -1.3025, 1.7779), false, false, false, false, 2});
    say(fmt("plant: the bomb is in their hand after %.1f seconds, %s", S.clock - S.securing->since, b.model == YOUR_BOMB ? "the same as yours" : fmt("the one of the gun shop: yours is known %s, there %s", tf(b.known), tf(b.loaded != NEVER)).c_str()));
}

// Where they reach the door from where they stand, no further to a side than the door goes.
static void aim_bomb(Handle partner)
{
    Securing& s = *S.securing;
    const auto& d = s.doors[s.door];
    auto& b = *s.bomb;
    const Spot3 here = place_of(partner), &from = d.sides[s.side], &to = d.sides[1 - s.side];
    const double long_ = std::max(0.01, flat(from, to)), nx = (to[0] - from[0]) / long_, ny = (to[1] - from[1]) / long_;
    const double aside = std::clamp((here[0] - d.middle[0]) * -ny + (here[1] - d.middle[1]) * nx, -0.4 * d.size, 0.4 * d.size);
    const double x = d.middle[0] - ny * aside, y = d.middle[1] + nx * aside, off = (x - here[0]) * nx + (y - here[1]) * ny, z = here[2] - 0.05;
    // the front of the door itself, as a door is a few centimetres thick
    double before = 0.025;
    const auto hit = ray(partner, {static_cast<float>(x - nx * off), static_cast<float>(y - ny * off), static_cast<float>(z), 0}, {static_cast<float>(x + nx * 0.3), static_cast<float>(y + ny * 0.3), static_cast<float>(z), 0});
    if (hit && !(hit->what == b.prop))
        if (const double way = (x - hit->at[0]) * nx + (y - hit->at[1]) * ny; std::fabs(way) < 0.2)
            before = way;
    b.at = {static_cast<float>(x - nx * before), static_cast<float>(y - ny * before), static_cast<float>(z), 0};
    b.out = {static_cast<float>(-nx), static_cast<float>(-ny), 0, 0};
    say(fmt("plant: %.2f m from the door, the bomb goes %.2f m beside its middle, %.3f m before it, seen %s", off, aside, before, tf(hit.has_value())));
}

// They stop up to 0.45 m short, where the lock would be, and a hand only reaches 0.6 m (seen in game: 0.94 m away and 0.4 m to the side).
// So a last step to the middle of the door, then square to it the way they face a car door: the turn order, and what is left of it set.
constexpr double BOMB_REACH = 0.6, BOMB_STEP_TAKES = 1.5, BOMB_TURN_TAKES = 1.5, SQUARE = 6; // metres; seconds; degrees
static bool faces_door(Handle partner)
{
    Securing& s = *S.securing;
    const auto& d = s.doors[s.door];
    auto& b = *s.bomb;
    if (b.faces)
        return true;
    const Spot3 here = place_of(partner), &front = d.front[s.side];
    const double out = std::max(0.01, flat(front, d.middle)), nx = (d.middle[0] - front[0]) / out, ny = (d.middle[1] - front[1]) / out;
    const Spot3 spot = {static_cast<float>(d.middle[0] - nx * BOMB_REACH), static_cast<float>(d.middle[1] - ny * BOMB_REACH), here[2], 0};
    const Spot3 ahead = {static_cast<float>(here[0] + nx), static_cast<float>(here[1] + ny), here[2], 0};
    if (b.turning == NEVER) {
        const double way = flat(here, spot);
        if (b.stepped == NEVER) {
            b.stepped = S.clock;
            say(fmt("plant: %.2f m from their place at the door, %.0f degrees off it", way, turned_off(partner, ahead)));
            if (way > 0.12)
                walk_straight(partner, spot, false, 0.05F);
        }
        if (way > 0.12 && S.clock - b.stepped < BOMB_STEP_TAKES)
            return false;
        b.turning = S.clock;
        // the order the guards are turned to as well: 67 to 5 degrees in 1.3 s, where TASK_ACHIEVE_HEADING left them as they were (both seen in game)
        turn_to(partner, {static_cast<float>(here[0] + nx * 5), static_cast<float>(here[1] + ny * 5), here[2], 0});
        say(fmt("plant: %.2f m from it after %.1f seconds, %.0f degrees off, turning", way, S.clock - b.stepped, turned_off(partner, ahead)));
        return false;
    }
    const double off = turned_off(partner, ahead);
    if (off > SQUARE && S.clock - b.turning < BOMB_TURN_TAKES)
        return false;
    if (off > SQUARE)
        call("ENTITY::SET_ENTITY_HEADING", "h,f32->", {partner, std::atan2(-nx, ny)});
    b.faces = true;
    say(fmt("plant: facing the door after %.1f seconds, %.0f degrees off%s", S.clock - b.turning, off, off > SQUARE ? ", the rest was set" : ""));
    return true;
}

// Out of their hand and onto the door, with its flat back to it: where the hand is, if that is on the door.
static void fix_bomb(const Securing::Door& d)
{
    auto& b = *S.securing->bomb;
    const bool there = b.prop.valid() && exists(b.prop);
    Spot3 at = b.at;
    if (there) {
        const Spot3 hand = place_of(b.prop);
        const double way = (hand[0] - at[0]) * b.out[0] + (hand[1] - at[1]) * b.out[1], x = hand[0] - b.out[0] * way, y = hand[1] - b.out[1] * way;
        const bool fits = std::fabs(way) < 0.4 && std::fabs(double(hand[2]) - at[2]) < 0.5 && std::hypot(x - d.middle[0], y - d.middle[1]) < 0.4 * d.size;
        say(fmt("plant: their hand is %.2f m before the door, %.2f m beside the place, %.2f m higher: %s", way, std::hypot(x - at[0], y - at[1]), hand[2] - at[2], fits ? "there, then" : "not there"));
        if (fits)
            at = {static_cast<float>(x), static_cast<float>(y), hand[2], 0};
        const double back = b.model == YOUR_BOMB ? 0.0143 : 0.0; // from its zero to its back
        call("ENTITY::DETACH_ENTITY", "h,b,b->", {b.prop, false, false});
        call("ENTITY::FREEZE_ENTITY_POSITION", "h,b->", {b.prop, true});
        call("ENTITY::SET_ENTITY_COLLISION", "h,b,b,b->", {b.prop, false, false, false});
        call("ENTITY::SET_ENTITY_COORDS_NO_OFFSET", "h,v3,b,b,b,f32->", {b.prop, point(at[0] + b.out[0] * back, at[1] + b.out[1] * back, at[2]), false, false, true, 0.0});
        call("ENTITY::SET_ENTITY_ROTATION", "h,v3,i32,b->", {b.prop, point(-1.5708, 0, std::atan2(-double(b.out[0]), double(b.out[1]))), 2, false}); // its top away from the door
    }
    S.planted.emplace();
    S.planted->door = d.id, S.planted->prop = there ? b.prop : Handle{}, S.planted->at = at, S.planted->out = b.out, S.planted->whose = player_is(), S.planted->since = S.clock;
    b.prop = Handle{}; // the door has it now: it stays when the order ends
}

// Off the door again, and back to you.
static void take_bomb_off(const char* why)
{
    State::Planted& p = *S.planted;
    if (p.prop.valid() && exists(p.prop))
        delete_prop(p.prop);
    const Handle my_ped = player_ped();
    const bool yours = p.blown == NEVER && alive(my_ped) && player_is() == p.whose;
    if (yours)
        call("WEAPON::SET_PED_AMMO_BY_TYPE", "h,u32,i32,u32->", {my_ped, STICKY_AMMO, your_bombs(my_ped) + 1, AMMO_GIVEN});
    say(fmt("plant: the bomb comes off the door, %s; back to you: %s", why, tf(yours)));
    S.planted.reset();
}

static bool can_blow() { return S.planted && S.planted->blown == NEVER && !(S.securing && S.securing->single) && !host::mission() && !in_cutscene() && !swapping(); }
// How strong, and how much it shakes. At 1.0 a door opened, but it also hit you 8 m away (both seen in game). So weak first, and stronger only
// when the door is still shut after that. The game's scripts mostly use 0.5.
struct Blast { double much, shake; };
static const Blast BLASTS[] = {{0.2, 0.3}, {0.5, 0.5}, {1.0, 1.0}};
constexpr double BLAST_TAKES = 0.8;
static void blast(Handle my_ped)
{
    State::Planted& p = *S.planted;
    const Blast& b = BLASTS[p.tries++];
    p.blown = S.clock;
    say(fmt("plant: explosion %d, strength %.1f, you are %.1f m away", p.tries, b.much, flat(place_of(my_ped), p.at)));
    // kind 1, a sticky bomb, 0.1 m before the door
    call("FIRE::ADD_OWNED_EXPLOSION", "h,v3,i32,f32,b,b,f32->", {my_ped, point(p.at[0] + p.out[0] * 0.1, p.at[1] + p.out[1] * 0.1, p.at[2]), 1, b.much, true, false, b.shake});
}
static void blow_bomb(Handle my_ped, Handle partner)
{
    State::Planted& p = *S.planted;
    const double you = flat(place_of(my_ped), p.at), they = exists(partner) ? flat(place_of(partner), p.at) : 1000;
    say(fmt("plant: you blow it, %.1f m from you, %.1f m from your partner, door flags %08X, still a thing there %s", you, they, door_flags(p.door), tf(p.prop.valid() && exists(p.prop))));
    if (p.prop.valid() && exists(p.prop))
        delete_prop(p.prop);
    p.prop = Handle{};
    blast(my_ped);
}

// Your own detonate button for it: a short press of right on the D-pad, as holding it opens the partner menu, or the game's key for it.
constexpr double TAP = 0.35;
static bool with_keys() { return S.on_keys == 1 || S.button == "key"; }
static const char* no_detonator(Handle my_ped) // why it does nothing now, or nullptr
{
    if (!can_blow())
        return "not now";
    if (S.menu_open)
        return "the partner menu is open";
    if (host::menu_is_open())
        return "the mod menu is open";
    if (any_wheel())
        return "the weapon wheel is open";
    if (in_vehicle(my_ped))
        return "you are in a vehicle";
    return call("MOBILE::_IS_PED_MOBILE_PHONE_ACTIVE", "h->b", {my_ped}).yes() ? "your phone is out" : nullptr;
}
static bool detonates(Handle my_ped)
{
    State::Planted& p = *S.planted;
    const bool keys = with_keys(), key = keys && call("PAD::IS_CONTROL_PRESSED", "i32,u32->b", {0, host::joaat("INPUT_DETONATE")}).yes(), pressed = key && !p.key_down;
    p.key_down = key;
    const char* off = nullptr;
    bool now = false;
    if (keys) {
        p.tap_from = NEVER;
        if (!pressed)
            return false;
        off = no_detonator(my_ped), now = true;
    } else if (S.right_from != NEVER) { // down: looked at the whole time, as a menu can close with the same press
        if (p.tap_from == NEVER)
            p.tap_from = S.right_from, p.tap_off = S.right_from <= p.since;
        if (!p.tap_off)
            if (off = no_detonator(my_ped); off)
                p.tap_off = true;
    } else if (p.tap_from != NEVER) {
        const double held = S.clock - p.tap_from;
        p.tap_from = NEVER;
        off = no_detonator(my_ped), now = !p.tap_off && held < TAP;
    }
    if (off)
        say(std::string("plant: your detonate button does nothing: ") + off);
    if (!now || off)
        return false;
    say(std::string("plant: your detonate button, ") + (keys ? "the game's key" : "right on the D-pad"));
    return true;
}

// The bomb on the door: it never goes off by itself.
static void sync_planted()
{
    S.part = "planted";
    if (!S.planted || S.broken["planted"] || in_cutscene() || swapping())
        return;
    State::Planted& p = *S.planted;
    if (p.blown != NEVER) {
        p.seen = p.seen || call("FIRE::IS_EXPLOSION_IN_SPHERE", "i32,v3,f32->b", {1, point(p.at), 3.0}).yes();
        if (S.clock - p.blown > BLAST_TAKES && p.tries < static_cast<int>(std::size(BLASTS)) && door_flags(p.door) != 0 && is_locked(p.door)) {
            say(fmt("plant: still shut after explosion %d, seen %s, door flags %08X", p.tries, tf(p.seen), door_flags(p.door)));
            return blast(player_ped());
        }
        if (S.clock - p.blown < 2)
            return;
        const bool open = door_flags(p.door) == 0 || !is_locked(p.door);
        say(fmt("plant: 2 seconds after explosion %d: seen %s, door flags %08X, open %s by %.2f", p.tries, tf(p.seen), door_flags(p.door), tf(open), open_by(p.door)));
        show(open ? "The door is open" : "The door stayed shut");
        return S.planted.reset();
    }
    const Handle my_ped = player_ped();
    if (host::mission())
        return take_bomb_off("a mission");
    if (!S.on["plant"] || !S.on["secure"])
        return take_bomb_off("switched off");
    if (!alive(my_ped))
        return;
    const double way = flat(place_of(my_ped), p.at);
    if (way > 100)
        return take_bomb_off("you are far away");
    if (way < 30 && p.prop.valid() && !exists(p.prop)) { // a new handle, or really gone, as after a load
        p.prop = Handle{};
        for (const Handle& prop : props_near(p.at, 0.3))
            if (const u64 model = call("ENTITY::GET_ENTITY_MODEL", "h->u64", {prop}).q(); model == YOUR_BOMB || model == BOMB_MODEL)
                p.prop = prop;
        say(fmt("plant: the thing on the door has a new handle: %s", tf(p.prop.valid())));
        if (!p.prop.valid())
            return take_bomb_off("it is gone");
    }
    if (detonates(my_ped))
        return blow_bomb(my_ped, partner_now());
    if (way > 30 || door_flags(p.door) == 0 || is_locked(p.door)) // further away the door itself can be gone
        return void(p.open_since = NEVER);
    if (p.open_since == NEVER)
        p.open_since = S.clock;
    if (S.clock - p.open_since > 1) {
        show("The door is open already, you get your bomb back");
        take_bomb_off("the door is open already");
    }
}

static void plant(Handle my_ped, Handle partner)
{
    Securing& s = *S.securing;
    auto& d = s.doors[s.door];
    auto& b = *s.bomb;
    if (b.laid == NEVER && !is_locked(d.id)) {
        show("The door is unlocked");
        return end_securing("the door is unlocked, no bomb needed");
    }
    if (s.begun == NEVER) {
        const bool moves = call("STREAMING::HAS_ANIM_DICT_LOADED", "u32->b", {BOMB_DICT}).yes();
        if (!moves)
            call("STREAMING::REQUEST_ANIM_DICT", "u32->", {BOMB_DICT});
        bomb_in_hand(partner);
        const double since = S.clock - s.since;
        if (!faces_door(partner) || since < 0.8 || (since < 5 && !(moves && b.prop.valid())))
            return;
        if (your_bombs(my_ped) <= 0) {
            show("You have no sticky bomb left");
            return end_securing("you have no sticky bomb left");
        }
        say(fmt("plant: the bomb is taken out: the moves %s, in their hand %s", tf(moves), tf(b.prop.valid())));
        aim_bomb(partner);
        s.begun = S.clock, s.played = moves, s.doing = "taking the bomb out";
        if (moves)
            play_clip(partner, BOMB_DICT, BOMB_OUT);
        return;
    }
    if (b.pressed == NEVER) {
        if (S.clock - s.begun < BOMB_OUT_TAKES)
            return;
        b.pressed = S.clock, s.doing = "pressing the bomb on the door";
        if (s.played)
            play_clip(partner, BOMB_DICT, BOMB_ON);
        return;
    }
    if (b.laid == NEVER) {
        if (S.clock - b.pressed < BOMB_TOUCHES)
            return;
        const int had = your_bombs(my_ped);
        if (had <= 0) {
            show("You have no sticky bomb left");
            return end_securing("you have no sticky bomb left");
        }
        b.laid = S.clock, s.doing = "the bomb is on the door";
        note_hand("theirs", partner, b.prop);
        fix_bomb(d);
        call("WEAPON::SET_PED_AMMO_BY_TYPE", "h,u32,i32,u32->", {my_ped, STICKY_AMMO, had - 1, AMMO_TAKEN});
        say(fmt("plant: one of your %d sticky bombs is taken, %d left", had, your_bombs(my_ped)));
        show(with_keys() ? "The bomb is on the door. Get back, then press your detonate key" : "The bomb is on the door. Get back, then press right on the D-pad");
        return;
    }
    if (S.clock - b.pressed >= BOMB_ON_TAKES) // their hand is back
        end_securing("the bomb is yours to blow");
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
    const bool plants = S.on["plant"] && wants_bomb(*door);
    if (plants && your_bombs(my_ped) <= 0)
        return show("You have no sticky bomb for that door");
    if (plants && bomb_near(door->middle, 1.2, false))
        return show("There is a bomb on that door already");
    if (door->tool == NO_TOOL && !plants) {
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
    if (plants) {
        s.bomb.emplace(), s.doors[0].failed = false;
        say(fmt("plant: ordered, door flags %08X, sort %d, you carry %d", door_flags(door->id), door->sort, your_bombs(my_ped)));
    }
    say(fmt("secure: one door ordered, site %08X, %.1f m from you, %s", site, flat(door->middle, place_of(my_ped)), side_of_place(door->middle).c_str()));
    if (!speaks(my_ped) && !speaks(partner))
        speak(my_ped, partner, WATCHING, false);
    to_the_door(partner);
}

// The door as a thing, now: the one from before can be gone, as the game makes doors anew (seen in game).
static Handle door_prop(const Securing::Door& d, double round)
{
    if (exists(d.prop))
        return d.prop;
    for (const Handle& prop : props_near(d.middle, round))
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
            say(fmt("secure: the prompt is gone after %.1f seconds and the door is still locked", S.clock - s.begun));
            show("You left the lock, your partner stops");
            return end_securing("you left the lock"); // backing out of it stops them, he asked for that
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
    if (!s.hunted || !alive(*s.hunted) || is_down(*s.hunted) || let_go(*s.hunted)) { // one after the other, until none is left on their feet
        s.hunted = next_guard(my_ped, partner);
        s.hunt_from = S.clock, s.passing = 0;
        if (!s.hunted) {
            int down = static_cast<int>(s.wounded.size()) - s.unreached, quit = 0, lying = 0; // lying: also those you took down yourself
            for (const Handle& someone : s.chosen)
                quit += alive(someone) && !is_down(someone) && let_go(someone) ? 1 : 0, lying += exists(someone) && (!alive(someone) || is_down(someone)) ? 1 : 0;
            down = std::max(down, lying);
            const int yours = choose_guards(s.site, my_ped, partner).yours;
            call("WEAPON::SET_CURRENT_PED_WEAPON", "h,u32,b,i32,b,b,i32->", {partner, UNARMED, true, 0, false, false, 0});
            show((down == 0 ? std::string("No guard to take out here") : down == 1 ? std::string("One guard is down") : fmt("%d guards are down", down)) + (quit == 0 ? "" : quit == 1 ? ", one got away" : fmt(", %d got away", quit)) + (yours == 0 ? "" : fmt(". %d left for you", yours)));
            return end_securing(fmt("%d guards down, %d got away, %d left for you", down, quit, yours));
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
    const auto in_way = way < GUARD_SHOT && way >= 1 ? struck(partner, from, before, 0.6) : std::nullopt;
    if (in_way && S.clock >= s.next_blocked) { // seen in game: up to half a metre before them, being shot at. Why isn't known
        s.next_blocked = S.clock + 1;
        double near = 99;
        for (const Spot3& one : others_near(partner, guard, way + 1))
            near = std::min(near, flat(one, *in_way));
        say(fmt("secure: walks on, %.1f m to that guard: something in the way %.1f m from your partner, %.1f m before the guard, the nearest person %.1f m from it", way, flat(from, *in_way), flat(*in_way, at), near));
    }
    // They run on about 0.7 seconds' worth after this, 2 to 2.6 m (seen in game). So it is looked at from there too, and people count like
    // walls: they stopped with someone standing right in the line, waited, and had to move again (seen in game). Not for longer than
    // PASSING, or they'd stand there for good when they can't get any nearer.
    bool walk_on = false;
    if (way < GUARD_SHOT && !in_way && way > GUARD_CLOSE && (s.passing == 0 || S.clock - s.passing < PASSING)) {
        const double heading = call("ENTITY::GET_ENTITY_HEADING", "h->f32", {partner}).f(), on = std::min(call("ENTITY::GET_ENTITY_SPEED", "h->f32", {partner}).f() * 0.7, way - 1.5);
        const Spot3 there = {static_cast<float>(from[0] - std::sin(heading) * on), static_cast<float>(from[1] + std::cos(heading) * on), from[2], 0};
        const std::vector<Spot3> people = others_near(partner, guard, way + 3);
        const bool now = between(people, from, at, 0.45), then = on > 0.3 && between(people, there, at, 0.45), wall = on > 0.3 && struck(partner, there, before, 0.6).has_value();
        walk_on = now || then || wall;
        if (walk_on && s.passing == 0)
            s.passing = S.clock;
        if (walk_on && S.clock >= s.next_blocked)
            s.next_blocked = S.clock + 1, say(fmt("secure: walks on, %.1f m to that guard: someone in the line from here: %s, from where they would stop, %.1f m on: %s, something in the way there: %s", way, tf(now), on, tf(then), tf(wall)));
    }
    if (way < GUARD_SHOT && !in_way && !walk_on) {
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
// nobody near them can be bumped into. The game's walk still goes around people and stops behind them (seen in game, in small rooms),
// unless it is told not to. Nobody is sent away: people leave only for the order to empty the tills.
static void through_people(Handle partner)
{
    Securing& s = *S.securing;
    if (s.asked_straight)
        return;
    s.asked_straight = true;
    if (call("PED::GET_PED_CONFIG_FLAG", "h,i32->b", {partner, NOT_AROUND_PEOPLE}).yes()) // the game's own: left as it is
        return say("secure: your partner walks through people already");
    s.straight = partner;
    call("PED::SET_PED_CONFIG_FLAG", "h,i32,b->", {partner, NOT_AROUND_PEOPLE, true});
    say("secure: your partner walks through people now, not around them");
}
static void around_people(const std::optional<Handle>& who) // as before. Whoever it was set for: you can have swapped since
{
    if (who && exists(*who))
        call("PED::SET_PED_CONFIG_FLAG", "h,i32,b->", {*who, NOT_AROUND_PEOPLE, false});
}
static void clear_the_way(Handle my_ped, Handle partner)
{
    Securing& s = *S.securing;
    if (S.clock < s.next_people)
        return;
    s.next_people = S.clock + 0.3;
    through_people(partner);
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
            s.near++;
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
    if (s.hunt && debugging())
        note_places(my_ped, partner), note_gun(partner);
    if (s.bomb && s.step != Securing::PLANT)
        yours_loaded(); // while they walk there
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
    // With the switch for locked doors, no guard is looked at before they know there is a way: he doesn't want one shot for nothing.
    if (!s.single && S.clock >= s.next_guard && !(S.on["locked_stops"] && s.step == Securing::PLAN)) {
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
        if (door && !s.single && S.on["locked_stops"]) // locked while they were on their way
            return secure_step(Securing::PLAN, "that door is locked now, looking again");
        if (door) {
            Securing::Door& d = s.doors[s.door];
            d.tool = tool_for(d, true);
            if (s.bomb) {
                return secure_step(Securing::PLANT, "at the door, with your sticky bomb");
            }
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
    if (s.step == Securing::PLANT)
        return plant(my_ped, partner);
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
    std::string choices;
    for (const auto& c : S.secure_choices)
        choices += (choices.empty() ? "" : ", ") + std::string(c.words);
    S.facts.push_back("Security page: " + (!S.on["secure_page"] ? std::string("switched off") : (S.secure_page ? "open, " : "closed, ") + (choices.empty() ? std::string("one order or none at the last look") : choices) + ". Last chosen: " + S.chosen_last));
    S.facts.push_back("At a locked door: " + (S.on["locked_stops"] ? "they stop. The last time: " + S.lock_last : std::string("they open it on their way")));
}

// "DISABLE SECURITY..." opens a page of its own, when its switch is on and there is something to choose. Its rows have the buttons of the
// orders of the Crims page, which are gone by then. None for the alarm and the tape together: he doesn't want that one.
enum { ONLY_ALARM = 1, ONLY_TAPE = 2, ONLY_GUARDS = 4 };
static void take_ours(); // crims_menu.hpp
static void find_choices(const std::vector<Thing>& left, bool guards)
{
    const auto has = [&](int kind) { return std::any_of(left.begin(), left.end(), [&](const Thing& t) { return t.first == kind; }); };
    const bool alarm = has(PANEL), tape = has(RECORDER);
    S.secure_choices.clear();
    if (!S.on["secure_page"] || alarm + tape + guards < 2)
        return;
    if (alarm)
        S.secure_choices.push_back({ROB, "DISABLE THE ALARM", ONLY_ALARM});
    if (tape)
        S.secure_choices.push_back({SEAT, "TAKE THE TAPE", ONLY_TAPE});
    if (guards)
        S.secure_choices.push_back({UNLOCK, "TAKE OUT THE GUARDS", ONLY_GUARDS});
}

// what: the parts you chose on the page, 0 for the order without one.
static void order_secure(Handle my_ped, int what = 0)
{
    if (S.securing) {
        const bool single = S.securing->single;
        end_securing(single ? "the security instead" : "you told them to stop");
        if (!single)
            return;
    }
    const u32 site = store_here(my_ped);
    const std::vector<Thing> there = site ? security_left(site) : std::vector<Thing>{};
    std::vector<Thing> left = there;
    if (what != 0)
        std::erase_if(left, [&](const Thing& t) { return (what & (t.first == PANEL ? ONLY_ALARM : ONLY_TAPE)) == 0; });
    const Choice guards = site && left.empty() && (what == 0 || what == ONLY_GUARDS) ? choose_guards(site, my_ped, partner_now()) : Choice{};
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
    for (const Thing& t : there)
        if (std::find(left.begin(), left.end(), t) == left.end())
            S.securing->skipped.insert(t); // not what you chose
    S.securing->doing = "looking for the way";
    if (!guards.theirs.empty()) {
        S.securing->hunt = true, S.securing->chosen = guards.theirs, S.securing->hunted = guards.theirs.front(), S.securing->hunt_from = S.clock, S.watched = guards.standing;
        say(fmt("secure: %s: %d in this room, %d for your partner, %d for you", what == ONLY_GUARDS ? "only the guards, as you chose" : "no panel or recorder, so the guards", guards.all, static_cast<int>(guards.theirs.size()), guards.yours));
    }
    if (!speaks(my_ped) && !speaks(partner_now()))
        speak(my_ped, partner_now(), WATCHING, false);
}

static void close_choices() { S.secure_page = false, S.rows.clear(); }
static void open_choices()
{
    S.secure_page = true, S.choice_down.fill(true);
    S.rows.clear(), take_ours(); // the Crims page makes the new ones, a moment after this
    S.crims_from = S.clock;
    std::string all;
    for (const auto& c : S.secure_choices)
        S.rows[c.act] = c.words, all += (all.empty() ? "" : ", ") + std::string(c.words) + " on " + S.pads[c.act];
    say("secure: its page opened: " + all);
}
static void follow_choices(Handle my_ped)
{
    for (const auto& c : S.secure_choices) // each time: an order that is switched off takes the row of its button away
        S.rows[c.act] = c.words;
    std::optional<State::Choice> given;
    for (const auto& c : S.secure_choices) {
        const bool down = is_down(static_cast<Act>(c.act));
        if (down && !S.choice_down[c.act] && S.made.count(c.act) && !given)
            given = c;
        S.choice_down[c.act] = down;
    }
    if (!given)
        return;
    close_choices();
    S.last_status.erase("secure");
    S.chosen_last = given->words;
    say(fmt("secure: you chose %s, by %s", given->words, input_from(static_cast<Act>(given->act)).c_str()));
    order_secure(my_ped, given->what);
}

static void sync_secure()
{
    S.part = "secure";
    watch_hit();
    const bool down = is_down(SECURE), pressed = down && !S.secure_down;
    S.secure_down = down;
    const bool door_down = is_down(UNLOCK), door_pressed = door_down && !S.unlock_down;
    S.unlock_down = door_down;
    S.alert.reset();
    if (S.fading && (S.clock - S.fading->from > 0.4 || S.clock < S.fading->from))
        S.fading.reset();
    if (S.fading)
        point_out(S.fading->at, 1, 1 - (S.clock - S.fading->from) / 0.4);
    if (S.secure_page && (!S.menu_open || S.broken["secure"] || !S.on["secure"]))
        close_choices();
    if (S.broken["secure"]) {
        S.rows.erase(SECURE), S.rows.erase(UNLOCK);
        if (S.securing) { // never leave them or a guard as they are now
            const auto straight = S.securing->straight;
            drop_bomb(*S.securing);
            drop_secure_path();
            S.securing.reset();
            around_people(straight);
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
    if (S.secure_page) {
        follow_choices(my_ped);
    } else if (S.menu_opened) {
        S.secure_choices.clear();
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
            if (why.empty() && S.on["secure_page"])
                find_choices(security_left(site), !choose_guards(site, my_ped, partner).theirs.empty());
        }
        if (why.empty())
            S.rows[SECURE] = S.securing && !S.securing->single ? (S.securing->hunt ? "LEAVE THE GUARDS" : "LEAVE THE SECURITY") : !S.secure_choices.empty() ? "DISABLE SECURITY..." : secure_words(security_left(store_here(my_ped)));
        status("secure", why.empty() ? "offered" : "not offered: " + why);
        if (both && S.securing && S.securing->single)
            S.rows[UNLOCK] = "LEAVE THE DOOR";
        else if (can_blow())
            S.rows[UNLOCK] = "BLOW THE BOMB";
        else if (const u32 site = both ? store_here(my_ped) : 0; site != 0)
            if (const auto door = door_you_mean(site, my_ped)) {
                S.rows[UNLOCK] = S.on["plant"] && wants_bomb(*door) ? "PLANT A STICKY BOMB" : "UNLOCK THE DOOR";
                S.meant = door, S.meant_from = place_of(my_ped); // for the glow
            }
        status("unlock", S.rows.count(UNLOCK) ? "offered" : "not offered");
    } else if (S.menu_open && door_pressed && S.made.count(UNLOCK)) {
        S.rows.erase(UNLOCK);
        if (can_blow())
            blow_bomb(my_ped, partner);
        else
            order_unlock(my_ped, partner);
    } else if (S.menu_open && S.made.count(SECURE)) {
        if (pressed && !S.secure_choices.empty()) {
            open_choices();
        } else if (pressed) {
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
// Focus mode colours people itself, in blue, over that one. The game has a list of who it leaves alone (0x78B0060). Its own scripts put
// someone on it with the first function here (the name is a guess of the list of names, nothing else reads it) and take off the colour
// they have now with the second, always as a pair. Flag 844 only took off the fade through walls (seen in game: still blue).
constexpr u64 LEFT_ALONE = 0x2800D50; // is this one on that list?
static u64 body_of(Handle someone)
{
    alignas(16) Handle one = someone;
    return image_base() != 0 && host::starts(S.image + PED_OF, "564883ec20e8868f1cfb4885c0741e4889c6488b00ba") ? host::run(S.image + PED_OF, reinterpret_cast<uintptr_t>(&one)) : 0;
}
// The same for a person or anything else, such as a car: the lookup the colour functions use themselves.
constexpr u64 ANYTHING_OF = 0xC51680;
static u64 thing_of(Handle something)
{
    if (const u64 body = body_of(something))
        return body;
    alignas(16) Handle one = something;
    return image_base() != 0 && host::starts(S.image + ANYTHING_OF, "564883ec20e8465c7eff4885c0741e4889c6488b00badbcd23") ? host::run(S.image + ANYTHING_OF, reinterpret_cast<uintptr_t>(&one)) : 0;
}
static bool left_alone(Handle guard)
{
    const u64 body = thing_of(guard);
    if (body == 0 || !host::starts(S.image + LEFT_ALONE, "4885c90f84ea000000440fb6"))
        return false;
    host::run(S.image + ENTER_LOCK, S.image + LOCK);
    const bool is = (host::run(S.image + LEFT_ALONE, body) & 0xFF) != 0;
    host::run(S.image + LEAVE_LOCK, S.image + LOCK);
    return is;
}
// The colour focus mode has given somebody: four parts and two more, each 0 to 255, 0 is none. Nothing when it can't be read.
static std::optional<u64> focus_colour(Handle guard)
{
    const u64 body = thing_of(guard);
    u64 look = 0, list = 0, part = 0;
    u32 many = 0, kind = 0, four = 0, two = 0;
    if (body == 0 || !peek(body + 0x28, &look, 8) || !peek(look + 0x1C, &many, 4) || !peek(look + 0x20, &list, 8))
        return {};
    for (u32 i = 0; i < many && i < 32; i++)
        if (peek(list + i * 8, &part, 8) && peek(part + 0x10, &kind, 4) && kind == 9)
            return peek(part + 0x30, &four, 4) && peek(part + 0x20, &two, 4) ? std::optional<u64>(u64(two & 0xFFFF) << 32 | four) : std::nullopt;
    return {};
}
static std::string colour_text(const std::optional<u64>& c) { return c ? fmt("%04X %08X", static_cast<unsigned>(*c >> 32), static_cast<unsigned>(*c)) : std::string("can't be read"); }
// Focus mode doesn't show our own glow (seen in game), so there it paints the chosen guards pink itself. It has six channels to colour
// with, and each takes its colour from the slot with its number and two more; the game empties the slots every frame. The blue uses
// channels 0 and 1 (seen in the log), 5 was free on everybody.
constexpr u64 SET_SLOT = 0x25D40F0, SLOTS = 0x9AAE570;
constexpr u32 OUR_CHANNEL = 5, OUR_SLOT = OUR_CHANNEL + 2;
constexpr u64 OUR_PART = u64(0xFF00) << 32; // where focus_colour has channel 5
static u64 colour_slots()
{
    u64 at = 0;
    return image_base() != 0 && host::starts(S.image + SET_SLOT, "56574883ec2883fa09777789d04869c0a00800004863") && peek(S.image + SLOTS, &at, 8) ? at : 0;
}
static bool paint_pink(const std::vector<Handle>& who, double much, bool fill = true) // fill: the slot has no pink yet this frame
{
    alignas(16) const float pink[4] = {1, 0, 0.5f, 1}; // pure, like the game's own (0, 0, 1 and 1, 0.08, 0): with some green in it, it was peachy (seen in game)
    const u64 slots = colour_slots();
    if (slots == 0)
        return false;
    if (fill)
        host::run_colour(S.image + SET_SLOT, slots, OUR_SLOT, pink, 10, 1); // 10 and 1: what the game gives for its own
    for (const Handle& one : who)
        call("GRAPHICS::_ADD_ENTITY_TO_ENTITY_MASK_WITH_INTENSITY", "h,i32,f32->", {one, static_cast<int>(OUR_CHANNEL), 0.15 + 0.75 * much}); // 0.45 to 0.9, the blue is 0.75. 0.18 to 0.45 was hard to see
    return true;
}
static void paint_off(Handle guard)
{
    const auto it = std::find(S.painted.begin(), S.painted.end(), guard);
    if (it == S.painted.end())
        return;
    S.painted.erase(it);
    if (exists(guard))
        call("GRAPHICS::_REMOVE_ENTITY_FROM_ENTITY_MASK", "h->", {guard});
}
static std::string slots_text() // how many colours each slot has this frame, for channels 0 to 5
{
    const u64 slots = colour_slots();
    std::string text;
    for (u32 i = 2, many = 0; i < 8; i++)
        text += slots != 0 && peek(slots + i * 0x8A0 + 0x13A4, &many, 4) ? fmt(" %u", many) : std::string(" ?");
    return text;
}
// Who was on the list already stays on it afterwards.
static void take_blue(Handle guard, bool off)
{
    const auto ours = std::find(S.no_blue.begin(), S.no_blue.end(), guard);
    const bool had = ours != S.no_blue.end();
    if (!off) {
        if (had) {
            S.no_blue.erase(ours);
            call("ENTITY::_PREVENT_ENTITY_INTERACTION", "h,b->", {guard, false});
        }
        return;
    }
    const auto now = focus_colour(guard);
    if (!had) {
        if (left_alone(guard))
            return;
        call("ENTITY::_PREVENT_ENTITY_INTERACTION", "h,b->", {guard, true});
        S.no_blue.push_back(guard);
        say("glow: focus mode leaves this guard alone from now on: " + std::string(tf(left_alone(guard))) + ", their colour was " + colour_text(now));
    } else if ((now.value_or(0) & ~OUR_PART) == 0) {
        return;
    } else if (S.clock - S.blue_said > 1) {
        S.blue_said = S.clock;
        say("glow: a guard on the list was coloured again, " + colour_text(now) + ", taken off");
    }
    call("GRAPHICS::_REMOVE_ENTITY_FROM_ENTITY_MASK", "h->", {guard});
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
            light_up(one, false, 1), paint_off(one), take_blue(one, false);
    const double much = 0.7 - 0.3 * std::cos(S.clock * 4);
    for (const Handle& one : who)
        light_up(one, true, much), take_blue(one, true);
    const bool focus = !who.empty() && call("PLAYER::IS_SPECIAL_ABILITY_ACTIVE", "h,i32->b", {player_ped(), 1}).yes(); // 1 is focus mode, seen in the log
    if (focus && paint_pink(who, much))
        S.painted = who;
    else
        while (!S.painted.empty())
            paint_off(Handle(S.painted.back()));
    if (who.size() != S.glowing.size())
        say(who.empty() ? std::string("glow: off") : fmt("glow: on %d guards, %d without the blue of focus mode, the game's strength for people: ", static_cast<int>(who.size()), static_cast<int>(S.no_blue.size())) + glow_strength());
    S.glowing = who;
    if (who.empty())
        return S.no_blue.clear();
    status("focus", fmt("%s, painted pink: %d", tf(focus), static_cast<int>(S.painted.size())));
    // For the log: what focus mode does to the ones we chose, next to a guard we left to it.
    if (debugging() && focus && S.clock - S.colours_said > 1) {
        S.colours_said = S.clock;
        std::string line = "glow: colours in focus mode, chosen:";
        for (const Handle& one : who)
            line += " [" + colour_text(focus_colour(one)) + "]";
        for (const Handle& one : S.watched)
            if (exists(one) && std::find(who.begin(), who.end(), one) == who.end())
                line += " other: [" + colour_text(focus_colour(one)) + "]";
        say(line + ", colours per channel:" + slots_text());
    }
}
// Any other thing, lit up the same way. Another one than before: the old one off, the new one on focus mode's list, as with the guards, see
// take_blue. Focus mode gives your own cars a white, like your partner: that goes too, until the glow ends. The answer: the new one's colour.
static void keep_blue_off(State::Shine& s)
{
    if (left_alone(s.it))
        return;
    call("ENTITY::_PREVENT_ENTITY_INTERACTION", "h,b->", {s.it, true});
    call("GRAPHICS::_REMOVE_ENTITY_FROM_ENTITY_MASK", "h->", {s.it});
    s.kept = true;
}
static std::string shine_on(State::Shine& s, Handle now)
{
    const State::Shine before = s;
    s = {};
    s.it = now, s.said = before.said;
    if (before.it.valid() && exists(before.it)) {
        light_up(before.it, false, 1);
        if (before.painted)
            call("GRAPHICS::_REMOVE_ENTITY_FROM_ENTITY_MASK", "h->", {before.it});
        if (before.kept)
            call("ENTITY::_PREVENT_ENTITY_INTERACTION", "h,b->", {before.it, false});
    }
    if (!now.valid())
        return {};
    const std::string was = colour_text(focus_colour(now));
    keep_blue_off(s);
    return was;
}
static void keep_shining(State::Shine& s, const char* what, bool fill) // fill: see paint_pink
{
    const double much = 0.7 - 0.3 * std::cos(S.clock * 4);
    light_up(s.it, true, much);
    const bool focus = call("PLAYER::IS_SPECIAL_ABILITY_ACTIVE", "h,i32->b", {player_ped(), 1}).yes(); // 1 is focus mode
    if (debugging() && focus && S.clock - s.said > 1) {
        s.said = S.clock;
        say(fmt("glow: the %s in focus mode, its colour: ", what) + colour_text(focus_colour(s.it)));
    }
    if (s.kept && (focus_colour(s.it).value_or(0) & ~OUR_PART) != 0)
        call("GRAPHICS::_REMOVE_ENTITY_FROM_ENTITY_MASK", "h->", {s.it});
    if (focus && paint_pink({s.it}, much, fill)) {
        s.painted = true;
    } else if (s.painted) {
        s.painted = false;
        call("GRAPHICS::_REMOVE_ENTITY_FROM_ENTITY_MASK", "h->", {s.it});
    }
}
// The car your partner gets in, lit up the same way: while the menu is open the one the order would be about, then the one they go to,
// until they sit. The game's function has one strength for people and one for everything else (0xD0F070).
static void sync_shine()
{
    S.part = "glow_things";
    Handle car{};
    const bool on = S.on["glow_things"] && !S.broken["glow_things"] && S.on["seat"] && !S.broken["seat"] && !in_cutscene() && !swapping() && !host::mission();
    const auto row = S.rows.find(SEAT);
    if (on && S.seating) {
        if (S.seating->sat == NEVER)
            car = S.seating->vehicle;
    } else if (on && S.menu_open && !S.secure_page && row != S.rows.end() && row->second != "GET OUT") {
        if (S.clock >= S.next_pick) { // as the order itself does it, see order_seat
            S.next_pick = S.clock + 0.2;
            const Handle partner = partner_now(), one = seat_vehicle(player_ped(), partner);
            S.picked = can_order(player_ped(), partner, one) ? one : Handle{};
            std::string near; // which he could have meant, and why not those
            for (const Handle& vehicle : vehicles_near(player_ped(), 10)) {
                const char* why = no_place(vehicle, partner);
                near += fmt("%s%08X %s%s%s", near.empty() ? "" : ", ", call("ENTITY::GET_ENTITY_MODEL", "h->u32", {vehicle}).u(), vehicle == one ? "taken" : why ? why : "free", vehicle == one && why ? ", " : "", vehicle == one && why ? why : "");
            }
            status("cars", "within 10 m of you: " + (near.empty() ? std::string("none") : near));
        }
        car = S.picked;
    } else {
        S.next_pick = 0, S.picked = Handle{};
    }
    if (car.valid() && !exists(car))
        car = Handle{};
    if (!(car == S.shine_car.it)) {
        const std::string was = shine_on(S.shine_car, car);
        S.shine_yours = car.valid() && call("MAP::GET_BLIP_FROM_ENTITY", "h,u32->i32", {car, OWN_CAR}).i() != 0;
        say(!car.valid() ? std::string("glow: off the car") : fmt("glow: on car %08X, %.1f m from you, %s, %s, its colour was %s, %s", call("ENTITY::GET_ENTITY_MODEL", "h->u32", {car}).u(), apart(player_ped(), car), S.shine_yours ? "yours" : "not yours", S.shine_car.kept ? "focus mode leaves it alone" : "was left alone already", was.c_str(), S.seating ? "your partner goes there" : "the order would be about this one"));
    }
    if (car.valid())
        keep_shining(S.shine_car, S.shine_yours ? "car, yours," : "car, not yours,", S.painted.empty() || S.broken["glow"]);
}
// The locked door your partner opens, a garage door or one for a sticky bomb as well: while the menu is open the one the row is about, if
// they can open it, then the one they go to, until it isn't locked any more. With a bomb on it: until you have blown it open.
static void sync_shine_door()
{
    S.part = "glow_door";
    const bool on = S.on["glow_things"] && !S.broken["glow_door"] && S.on["secure"] && !S.broken["secure"] && !in_cutscene() && !swapping() && !host::mission();
    const auto is_now = [&](const Securing::Door& d, const char* why) {
        if (!S.meant || S.meant->id != d.id)
            S.meant = d;
        S.door_why = why;
    };
    const Securing* s = S.securing ? &*S.securing : nullptr;
    const bool going = s && s->door >= 0 && s->door < static_cast<int>(s->doors.size()) && (s->single || s->step == Securing::TO_DOOR || s->step == Securing::PICK);
    bool can = true;
    if (on && going) {
        is_now(s->doors[s->door], "your partner is on it");
    } else if (on && S.planted) {
        Securing::Door d;
        d.id = S.planted->door, d.middle = S.planted->at;
        is_now(d, "the bomb is on it");
    } else if (on && S.menu_open && !S.secure_page && S.rows.count(UNLOCK) && S.meant) {
        const Handle my_ped = player_ped();
        if (flat(place_of(my_ped), S.meant_from) > 0.5) { // you walked on: the order looks again as well
            S.meant_from = place_of(my_ped);
            if (const auto door = door_you_mean(store_here(my_ped), my_ped))
                is_now(*door, "");
        }
        S.door_why = "the order would be about this one";
        can = S.meant->tool != NO_TOOL || (S.on["plant"] && wants_bomb(*S.meant));
    } else {
        S.meant.reset();
    }
    // The handle of a door is dead one frame later (seen in game, 1.12.98: the glow stayed on, and the pink came one frame in six). So the
    // door is known by its id, and its thing is looked up in every frame, also to switch the glow off.
    Handle door{};
    if (S.meant && can && is_locked(S.meant->id))
        door = S.meant->prop = door_prop(*S.meant);
    if (door.valid() && S.lit_door && S.lit_door->id == S.meant->id) {
        S.shine_door.it = door;
        keep_blue_off(S.shine_door); // the game can have made it anew
    } else if (door.valid() || S.lit_door) {
        if (S.lit_door)
            S.shine_door.it = door_prop(*S.lit_door, 6); // it can have swung or gone up a bit
        const bool lost = S.lit_door && !S.shine_door.it.valid();
        const std::string was = shine_on(S.shine_door, door);
        S.lit_door = door.valid() ? S.meant : std::nullopt;
        if (lost)
            say("glow: the door that was lit is gone, nothing to switch off");
        say(!door.valid() ? std::string("glow: off the door") : fmt("glow: on door %08X, %.1f m from you, door flags %08X, sort %d, %s, its colour was %s, %s", call("ENTITY::GET_ENTITY_MODEL", "h->u32", {door}).u(), apart(player_ped(), door), door_flags(S.meant->id), door_sort(door), S.shine_door.kept ? "focus mode leaves it alone" : "was left alone already", was.c_str(), S.door_why));
    }
    if (door.valid()) // the pink is put in its slot once a frame, by whoever needs it first
        keep_shining(S.shine_door, "door", (S.painted.empty() || S.broken["glow"]) && !(S.shine_car.painted && !S.broken["glow_things"]));
}

// The till, the display case or the money your partner goes for, and the alarm panel or the recorder when they disable the security, lit up
// the same way, one at a time and until they are done with it. It only
// looks at what the order has chosen. Which prop a till or a case is: the game's own lookup says what a prop belongs to, and asks the prop
// before the numbers (0x55A9A0). Their handles are as short-lived as a door's, so the place is remembered and the prop looked up again.
static u64 belongs_to(u32 site, const Thing& t, const Handle& prop)
{
    if (image_base() == 0 || !host::starts(S.image + THING_AT, "41565657534883ec38c4c1796f014489c689d789cbc4"))
        return 0;
    struct Lock {
        Lock() { host::run(S.image + ENTER_LOCK, S.image + LOCK); }
        ~Lock() { host::run(S.image + LEAVE_LOCK, S.image + LOCK); }
    } lock;
    alignas(16) const Handle one = prop;
    return host::run(S.image + THING_AT, site, static_cast<u64>(t.first), static_cast<u64>(t.second), reinterpret_cast<uintptr_t>(&one));
}
static double off_by(const Spot3& a, const Spot3& b) { return std::hypot(flat(a, b), double(a[2]) - b[2]); }
static std::string aim_name(const State::Aim& a) { return a.kind == 0 ? fmt("the money at till %d", a.number) : a.kind == PANEL || a.kind == RECORDER ? secure_name({a.kind, a.number}) : thing_name({a.kind, a.number}); }
static Handle aim_prop(State::Aim& a, double round) // the nearest one that is it
{
    const bool security = a.kind == PANEL || a.kind == RECORDER;
    const u64 thing = a.kind == 0 ? 0 : belongs_to(a.site, {a.kind, a.number}, Handle{});
    Handle best{}, close{};
    if (a.kind != 0 && thing == 0 && !security)
        return best;
    double nearest = a.kind == 0 ? 0.02 : round, closest = std::min(round, 0.6);
    Spot3 at = a.at, close_at = a.at;
    for (const Handle& prop : props_near(a.at, round)) {
        const Spot3 p = place_of(prop);
        const double way = off_by(p, a.at);
        if (way < nearest && (a.kind == 0 || (thing != 0 && belongs_to(0, {0, 0}, prop) == thing)))
            best = prop, nearest = way, at = p;
        if (way < closest)
            close = prop, closest = way, close_at = p;
    }
    a.linked = best.valid();
    if (!best.valid() && security) // the one the order uses there, see prop_at: the game takes that one (seen in game)
        best = close, at = close_at;
    a.at = at;
    return best;
}
static void sync_shine_loot()
{
    S.part = "glow_loot";
    constexpr double FIRST = 1.5, AGAIN = 0.15; // metres around it: to find it, and to find it again
    const bool may = S.on["glow_things"] && !S.broken["glow_loot"] && !in_cutscene() && !swapping() && !host::mission(), on = may && S.on["rob"] && !S.broken["rob"];
    std::optional<State::Aim> aim;
    if (may && S.securing && S.securing->now && S.on["secure"] && !S.broken["secure"]) {
        const Securing& going = *S.securing;
        const Thing& t = *going.now;
        // Not while a door of theirs glows or they are after a guard. While they look again only what glows already: it can be dropped.
        const bool lit = S.lit_loot && S.lit_loot->site == going.site && S.lit_loot->kind == t.first && S.lit_loot->number == t.second;
        if (going.step == Securing::TO_THING || going.step == Securing::OFF || going.step == Securing::THROUGH || (going.step == Securing::PLAN && lit))
            aim = State::Aim{going.site, t.first, t.second};
    } else if (on && S.robbing && S.robbing->collecting) {
        for (const State::Loose& l : S.loose)
            if (l.what == *S.robbing->collecting && !l.given_up)
                aim = State::Aim{S.robbing->site, 0, l.till, exists(l.what) ? place_of(l.what) : l.at};
    } else if (on && S.robbing && S.robbing->now) {
        aim = State::Aim{S.robbing->site, S.robbing->now->first, S.robbing->now->second};
    }
    State::Shine& s = S.shine_loot;
    const bool same = aim && S.lit_loot && aim->site == S.lit_loot->site && aim->kind == S.lit_loot->kind && aim->number == S.lit_loot->number && (aim->kind != 0 || off_by(aim->at, S.lit_loot->at) < 0.005); // bundles lie in stacks
    if (!same) {
        if (S.lit_loot && S.lit_loot->found) {
            if (!exists(s.it))
                s.it = aim_prop(*S.lit_loot, 0.5);
            say("glow: off " + aim_name(*S.lit_loot) + (exists(s.it) ? "" : S.lit_loot->kind == 0 ? ", it is taken" : ", it is gone, nothing to switch off"));
        }
        shine_on(s, Handle{});
        S.lit_loot = aim;
    }
    if (!S.lit_loot)
        return;
    State::Aim& a = *S.lit_loot;
    if (!exists(s.it)) {
        s.it = a.found || a.kind == 0 ? aim_prop(a, AGAIN) : Handle{};
        if (!s.it.valid() && S.clock >= a.next) { // not found yet, or it was moved: not in every frame, a case can have hundreds of things in it
            a.next = S.clock + 1;
            if (a.kind != 0 && fixture_place(a.site, {a.kind, a.number}, a.at))
                s.it = aim_prop(a, FIRST);
            if (!s.it.valid() && !a.told && debugging()) {
                a.told = true;
                std::vector<std::pair<double, u32>> near; // the nearest first
                for (const Handle& prop : props_near(a.at, FIRST))
                    near.emplace_back(off_by(place_of(prop), a.at), call("ENTITY::GET_ENTITY_MODEL", "h->u32", {prop}).u());
                std::sort(near.begin(), near.end());
                std::string text;
                for (size_t i = 0; i < near.size() && i < 8; i++)
                    text += fmt(", %08X %.2f m", near[i].second, near[i].first);
                say("glow: no thing found for " + aim_name(a) + fmt(", %d near it", static_cast<int>(near.size())) + text);
            }
        }
        if (!s.it.valid())
            return;
    }
    const std::string was = a.found ? std::string() : colour_text(focus_colour(s.it));
    keep_blue_off(s); // in every frame: the game can have made it anew
    if (!a.found) {
        a.found = true;
        say("glow: on " + aim_name(a) + fmt(", %08X, %.1f m from you, %s, its colour was ", call("ENTITY::GET_ENTITY_MODEL", "h->u32", {s.it}).u(), apart(player_ped(), s.it), s.kept ? "focus mode leaves it alone" : "was left alone already") + was + (a.linked || (a.kind != PANEL && a.kind != RECORDER) ? "" : ", not linked to it: the nearest thing there"));
    }
    const bool filled = (!S.painted.empty() && !S.broken["glow"]) || (S.shine_car.painted && !S.broken["glow_things"]) || (S.shine_door.painted && !S.broken["glow_door"]);
    keep_shining(s, a.kind == TILL ? "till" : a.kind == 0 ? "money" : a.kind == PANEL ? "alarm" : a.kind == RECORDER ? "recorder" : "case", !filled);
}

// While you do the prompt for a lock, of a door or a car, your own character doesn't shoot or hit: the trigger is the prompt's. The game's
// function takes away just "attack" and "attack from a vehicle" for this frame, nothing else on the same button (read from code: 0x451A430).
static void sync_quiet_gun()
{
    S.part = "quiet_gun";
    const bool door = S.securing && S.securing->step == Securing::PICK && S.securing->ordered && !S.securing->played && S.securing->done_at == NEVER && S.securing->told == NEVER;
    const bool prompt = !in_cutscene() && !host::mission() && (door || (S.seating && S.seating->unlocking && S.seating->car_action != NO_ACTION));
    if (!prompt && !S.quiet)
        return;
    const bool pulled = button_down("RT") || host::key_down("MOUSE1");
    if (prompt) {
        if (!S.quiet)
            S.quiet = true, S.quiet_held = false, S.quiet_from = S.clock, S.quiet_pulls = 0;
        S.quiet_till = S.clock + 1; // a trigger still held at the end isn't a shot, but not for longer than this
        S.quiet_pulls += pulled && !S.quiet_held;
        S.quiet_held = pulled;
    } else if (!pulled || S.clock >= S.quiet_till || S.clock < S.quiet_from) {
        S.quiet = false;
        return say(fmt("lock: your gun was kept quiet for %.1f s, you pulled the trigger %d times", S.clock - S.quiet_from, S.quiet_pulls));
    }
    call("PLAYER::DISABLE_PLAYER_FIRING", "u64,b->", {u64(0), true}); // it reads neither of the two
    static const u32 HITS[] = {host::joaat("INPUT_MELEE_ATTACK"), host::joaat("INPUT_MELEE_ATTACK_LIGHT"), host::joaat("INPUT_MELEE_ATTACK_HEAVY")};
    for (const u32 control : HITS)
        call("PAD::DISABLE_CONTROL_ACTION", "i32,u32,b->", {0, control, false}); // false: only this one, not what shares its button
}

// The wave over a thing that glows is drawn by the game and goes by the picture's clock, so it crept while the partner menu slows the game
// (seen in game). With the menu open and something of ours lit that clock goes at normal speed; water and grass with it, he agreed.
static void sync_picture_clock()
{
    S.part = "glow_clock";
    if (!S.clock_tried && S.on["glow_things"]) { // once and early: placing it stops the game for a moment
        S.clock_why = host::picture_clock_start();
        S.clock_tried = S.clock_why != "the game is not there yet";
        if (S.clock_tried)
            status("glow clock", S.clock_why.empty() ? std::string("ready") : "not possible: " + S.clock_why);
    }
    const bool on = S.clock_tried && S.clock_why.empty() && S.on["glow_things"] && S.menu_open && (S.shine_car.it.valid() || S.lit_door || (S.lit_loot && S.lit_loot->found));
    host::picture_clock(on);
    if (on == S.clock_on)
        return;
    S.clock_on = on;
    const host::PictureClock seen = host::picture_clock_seen();
    if (on)
        S.clock_from = S.clock, S.clock_frames = seen.frames;
    else
        say(fmt("glow: the picture's clock went at normal speed for %.1f s, the game at %.2f, it is %.1f s ahead, written in %u frames", S.clock - S.clock_from, seen.scale, seen.ahead / 1000, seen.frames - S.clock_frames));
}

// Only for the log: every shot of your partner during an order and half a minute after it, and who took each guard of that room down.
static void watch_shots()
{
    S.part = "shots";
    if (S.broken["shots"] || !debugging())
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
        say(fmt("shots: your partner fired, by an order: %s", tf(order)));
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
    if (!S.on["plant"])
        S.facts.push_back("Sticky bomb on a door: switched off");
    else
        S.facts.push_back(fmt("Sticky bomb on a door: on, you carry %d, ", your_bombs(my_ped)) + (S.securing && S.securing->bomb ? S.securing->doing : S.planted ? fmt("one is on a door, %.0f m from you, %s: ", flat(place_of(my_ped), S.planted->at), with_keys() ? "your detonate key" : "right on the D-pad") + (no_detonator(my_ped) ? no_detonator(my_ped) : "ready") : std::string("none being planted")));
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
    S.facts.push_back(!S.on["glow"] ? std::string("Glow: switched off") : S.glowing.empty() ? std::string("Glow: on, no guard now") : fmt("Glow: on %d guards, %d without the blue of focus mode, %d painted by it, strength ", static_cast<int>(S.glowing.size()), static_cast<int>(S.no_blue.size()), static_cast<int>(S.painted.size())) + glow_strength());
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
        S.facts.push_back(fmt("People at the %s: %d, %s", s.now ? secure_name(*s.now).c_str() : "security", s.near, s.asked_straight ? "your partner walks through them" : "your partner walks around them"));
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
        if (doors_changed(k.with)) {
            say("scout: a door changed, looking again");
            return S.scouting.reset();
        }
        if (flat(here, k.asked_from) < 6)
            return;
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
    std::erase_if(k.none, [&](const Spot3& p) { return flat(p, to) < 0.3; }); // "no way" was from where they were then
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
