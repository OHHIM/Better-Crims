// Every store of the game: where it is, what is in it and what guards it, for a list next to the settings (better_crims_stores.json).
// Where they are is in the game's table of places on the map, always there. What is in them is only known once the game has loaded one
// (0x2E01AF0), so a survey takes you past all of them by itself; a store you come to yourself is written down as well.
constexpr u64 PLACES_ON_MAP = 0x9E25070; // by id, 16 in a group of 0xD10 bytes, each 0xD0 (0x2F04FE0)
constexpr u32 HAS_SITE = 2051796047; // the attribute with the id of its robbery site, as the scripts read it
constexpr double SURVEY_AROUND = 250, SURVEY_WAIT = 14, SURVEY_NONE = 8, SURVEY_SETTLE = 4; // metres: looked at from here; seconds: for one store at most, when others around it did load, and once it is there
constexpr double FLOOR_TIME = 12; // seconds to look for a place on the floor
constexpr int SURVEY_KINDS = 17;

struct Store {
    u32 place = 0, site = 0, kind = 0, brand = 0;
    float at[3] = {};
    int many[SURVEY_KINDS] = {}, value[SURVEY_KINDS] = {}, guards = 0, armed = 0, people = 0; // armed: the gun was out
    bool loaded = false, tried = false, checked = false; // checked: its people were waited for
    int level() const { return level_of(many[CAMERA] || many[RECORDER], many[PANEL] > 0, guards); }
};
struct Survey {
    std::vector<Store> stores;
    bool listed = false, changed = false, running = false, for_guards = false;
    int people = 0; // at this stop
    double people_from = 0;
    u32 group = 0;
    int now = -1, done = 0;
    double next = 0, since = 0, seen_at = NEVER, save_at = 0;
    float home[3] = {}, heading = 0;
    std::set<u32> around;
    bool looked_back = false, inside = false, no_floor = false; // on the floor of the store; nowhere found
    int look_turn = 0, next_door = 0; // guards near that belong to another store
    float stand[3] = {};
};
static Survey V;
struct Warping { int store; const char* name; double from, next = 0; float home[3]; };
static std::optional<Warping> W;

static void save_survey()
{
    std::string s = fmt("{\n\"version\": \"%s\", \"stores\": [", VERSION);
    for (size_t i = 0; i < V.stores.size(); i++) {
        const Store& t = V.stores[i];
        s += fmt("%s\n{\"place\": \"%08X\", \"site\": \"%08X\", \"kind\": \"%08X\", \"brand\": \"%08X\", \"at\": [%.1f, %.1f, %.1f], \"loaded\": %s, \"tried\": %s, \"guards\": %d, \"armed\": %d, \"people\": %d, \"checked\": %s, \"level\": %d", i ? "," : "", t.place, t.site, t.kind, t.brand,
            t.at[0], t.at[1], t.at[2], tf(t.loaded), tf(t.tried), t.guards, t.armed, t.people, tf(t.checked), t.level());
        std::string many, value;
        for (int k = 0; k < SURVEY_KINDS; k++)
            many += fmt("%s%d", k ? ", " : "", t.many[k]), value += fmt("%s%d", k ? ", " : "", t.value[k]);
        s += ", \"fixtures\": [" + many + "], \"value\": [" + value + "]}";
    }
    host::save_file("better_crims_stores.json", s + "\n]}\n");
    V.changed = false;
}

// A few groups of the table a tick.
static void list_stores()
{
    u32 groups = 0;
    u64 table = 0;
    if (image_base() == 0 || !peek(S.image + PLACES_ON_MAP, &groups, 4) || !peek(S.image + PLACES_ON_MAP + 8, &table, 8) || groups == 0 || groups > 65536 || table == 0)
        return;
    for (int n = 0; n < 4 && V.group < groups; n++, V.group++) {
        u8 used[16];
        if (!peek(table + u64(V.group) * 0xD10, used, 16))
            continue;
        for (int i = 0; i < 16; i++) {
            u32 id = 0;
            if ((used[i] & 0x80) != 0 || !peek(table + u64(V.group) * 0xD10 + 0x10 + u64(i) * 0xD0, &id, 4) || id == 0)
                continue;
            const u32 site = static_cast<u32>(call("MISC::_GET_DISCOVERABLE_LOCATION_ATTRIBUTE_AS_INT", "u32,u32->i32", {id, HAS_SITE}).i());
            if (site == 0)
                continue;
            Store t;
            t.place = id, t.site = site;
            t.kind = static_cast<u32>(call("MISC::_GET_DISCOVERABLE_LOCATION_ATTRIBUTE_HASH", "u32,u32->u32", {id, host::joaat("subtype")}).i());
            t.brand = static_cast<u32>(call("MISC::_GET_DISCOVERABLE_LOCATION_ATTRIBUTE_HASH", "u32,u32->u32", {id, host::joaat("brand")}).i());
            const Ret at = call("MISC::_GET_DISCOVERABLE_LOCATION_ANCHOR_COORDS", "u32->v3", {id});
            std::memcpy(t.at, at.r, 12);
            V.stores.push_back(t);
        }
    }
    if (V.group >= groups) {
        V.listed = V.changed = true;
        std::string text;
        if (host::load_file("better_crims_stores.json", text)) // what an earlier survey found
            for (Store& t : V.stores) {
                const size_t at = text.find(fmt("\"site\": \"%08X\"", t.site)), end = at == std::string::npos ? at : text.find('}', at);
                if (end == std::string::npos)
                    continue;
                const std::string line = text.substr(at, end - at);
                const auto number = [&](const char* key) { const size_t p = line.find(key); return p == std::string::npos ? 0 : std::atoi(line.c_str() + p + std::strlen(key)); };
                t.loaded = line.find("\"loaded\": true") != std::string::npos, t.tried = line.find("\"tried\": true") != std::string::npos, t.checked = line.find("\"checked\": true") != std::string::npos;
                t.guards = number("\"guards\": "), t.armed = number("\"armed\": "), t.people = number("\"people\": ");
                const auto row = [&](const char* key, int (&to)[SURVEY_KINDS]) {
                    size_t p = line.find(key);
                    if (p == std::string::npos)
                        return;
                    p += std::strlen(key);
                    for (int k = 0; k < SURVEY_KINDS && p != std::string::npos; k++, p = line.find(", ", p), p = p == std::string::npos ? p : p + 2)
                        to[k] = std::atoi(line.c_str() + p);
                };
                row("\"fixtures\": [", t.many), row("\"value\": [", t.value);
            }
        say(fmt("survey: %d stores on the map, %d known already", static_cast<int>(V.stores.size()), static_cast<int>(std::count_if(V.stores.begin(), V.stores.end(), [](const Store& t) { return t.loaded; }))));
    }
}

// What a loaded store has. The most seen of everything counts: people walk in and out, and things get robbed.
static bool look_at_store(Store& t, Handle my_ped, bool with_people = true)
{
    int all = 0;
    int many[SURVEY_KINDS] = {};
    for (int k = 0; k < SURVEY_KINDS; k++)
        all += many[k] = call("SCRIPT::_GET_ENTITY_FIXTURE_TYPE_COUNT", "u32,i32->i32", {t.site, k}).i();
    if (all == 0)
        return false;
    bool more = !t.loaded;
    t.loaded = true;
    const auto most = [&](int& was, int is) { more = more || is > was, was = std::max(was, is); };
    for (int k = 0; k < SURVEY_KINDS; k++)
        most(t.many[k], many[k]);
    for (int k : {TILL, CASE}) {
        int value = 0;
        for (int i = 0; i < std::min(many[k], 64); i++)
            value += left_in(t.site, {k, i});
        most(t.value[k], value);
    }
    if (!with_people) {
        V.changed = V.changed || more;
        return true;
    }
    int guards = 0, armed = 0, people = 0, next_door = 0;
    for (const Handle& someone : things_near(my_ped, 45, 1)) {
        if (someone == my_ped || someone == partner_now() || !alive(someone))
            continue;
        const bool anyone = is_guard(someone), guard = anyone && in_store(t.site, someone);
        next_door += anyone && !guard ? 1 : 0;
        people++, guards += guard ? 1 : 0, armed += guard && call("WEAPON::IS_PED_ARMED", "h,i32->b", {someone, 4}).yes() ? 1 : 0;
    }
    if (V.running && people > V.people)
        V.people = people, V.people_from = S.clock;
    V.next_door = next_door;
    most(t.guards, guards), most(t.armed, armed), most(t.people, people);
    V.changed = V.changed || more;
    return true;
}

static void put_at(Handle ped, const float (&to)[3])
{
    call("ENTITY::SET_ENTITY_COORDS_NO_OFFSET", "h,v3,b,b,b,f32->", {ped, point({to[0], to[1], to[2], 0}), false, false, true, 0.0});
}

// The place of a store on the map is that of its name, often up in the roof (9 m over the floor for a jeweller, seen in game). Up there you
// are in no room of the store, so nobody comes in. Once it is loaded, its own things say where the floor is: a free place near a till, in
// the same room, with it in sight. One of its things a turn.
static Thing survey_thing(const Store& t, int turn)
{
    int all = 0;
    for (const int kind : {TILL, CASE, RECORDER, PANEL, 1})
        all += std::min(t.many[kind], 4);
    if (all == 0)
        return {-1, 0};
    turn %= all;
    for (const int kind : {TILL, CASE, RECORDER, PANEL, 1}) {
        const int many = std::min(t.many[kind], 4);
        if (turn < many)
            return {kind, turn};
        turn -= many;
    }
    return {-1, 0};
}
static bool go_inside(const Store& t, Handle my_ped)
{
    const Thing thing = survey_thing(t, V.look_turn++);
    Spot3 at{};
    if (thing.first < 0 || !fixture_place(t.site, thing, at) || (at[0] == 0 && at[1] == 0))
        return false;
    Spot3 back{}; // where its staff is: you are put on the other side
    const bool staff = thing.first == TILL && ((t.many[1] > 0 && fixture_place(t.site, {1, 0}, back)) || (t.many[RECORDER] > 0 && fixture_place(t.site, {RECORDER, 0}, back)));
    const auto room = [](const Spot3& p) { return call("INTERIOR::GET_INTERIOR_AT_COORDS", "v3->i32", {point(p)}).i(); };
    const int in = room({at[0], at[1], at[2] + 0.5F, 0});
    std::vector<Spot3> floors; // and how far out
    for (int i = 0; i < 24; i++) {
        const double out = i < 8 ? 1.6 : i < 16 ? 2.4 : 3.2, turn = i * 3.14159265 / 4;
        const float x = static_cast<float>(at[0] + std::cos(turn) * out), y = static_cast<float>(at[1] + std::sin(turn) * out);
        if (const auto floor = floor_under(my_ped, x, y, at[2] + 0.6F, 2.8F))
            floors.push_back({x, y, *floor, static_cast<float>(out)});
    }
    // The lowest height that three of them share: higher up are counters and shelves.
    std::optional<float> low;
    for (const Spot3& f : floors)
        if ((!low || f[2] < *low) && std::count_if(floors.begin(), floors.end(), [&](const Spot3& o) { return std::fabs(o[2] - f[2]) < 0.12F; }) >= 3)
            low = f[2];
    std::optional<Spot3> best;
    double most = 0;
    for (const Spot3& f : floors) {
        if (!low || std::fabs(f[2] - *low) > 0.15F)
            continue;
        const Spot3 on = {f[0], f[1], f[2], 0};
        if (ray(my_ped, {f[0], f[1], f[2] + 0.2F, 0}, {f[0], f[1], f[2] + 1.9F, 0}) || !sees(my_ped, on, at) || room({f[0], f[1], f[2] + 1, 0}) != in)
            continue;
        const double good = staff ? flat(on, back) : f[3];
        if (!best || good > most)
            best = on, most = good;
    }
    if (!best)
        return false;
    V.stand[0] = (*best)[0], V.stand[1] = (*best)[1], V.stand[2] = (*best)[2] + 1;
    put_at(my_ped, V.stand);
    call("ENTITY::FREEZE_ENTITY_POSITION", "h,b->", {my_ped, false}); // the game only tells which room you are in when you can move
    call("PED::INSTANTLY_FILL_PED_POPULATION", "->", {});
    V.inside = true, V.since = V.people_from = S.clock, V.people = 0;
    say(fmt("survey: inside %08X at %.1f %.1f %.1f, the map had it %.1f m higher, next to its %s, interior %d", t.site, V.stand[0], V.stand[1], V.stand[2], t.at[2] + 1 - V.stand[2], thing.first == TILL ? "till" : thing.first == CASE ? "case" : secure_name(thing).c_str(), in));
    return true;
}
static void ignore_me(Handle my_ped, bool on) { call("PLAYER::SET_EVERYONE_IGNORE_PLAYER", "h,b->", {my_ped, on}); }
static int this_run() { return static_cast<int>(getpid()); } // the same after the mod was put in anew, another one after a new start of the game

static void end_survey(const char* why)
{
    const Handle my_ped = player_ped();
    V.running = false, V.now = -1;
    host::remove("survey_home");
    if (V.for_guards)
        call("PED::_CLEAR_POP_CLOCK_TIME_OVERRIDE", "->", {});
    if (exists(my_ped)) {
        ignore_me(my_ped, false);
        put_at(my_ped, V.home);
        call("ENTITY::SET_ENTITY_HEADING", "h,f32->", {my_ped, V.heading});
        call("ENTITY::FREEZE_ENTITY_POSITION", "h,b->", {my_ped, false});
        call("ENTITY::SET_ENTITY_INVINCIBLE", "h,b->", {my_ped, false});
    }
    save_survey();
    const int known = static_cast<int>(std::count_if(V.stores.begin(), V.stores.end(), [](const Store& t) { return V.for_guards ? t.checked : t.loaded; }));
    say(fmt("survey: over (%s), %d of %d stores known", why, known, static_cast<int>(V.stores.size())));
    show(fmt("Survey over: %d of %d stores written down", known, static_cast<int>(V.stores.size())));
}

// Where guards are to be expected, or were seen.
static bool worth_a_look(const Store& t)
{
    static const u32 KINDS[] = {host::joaat("bank"), 0xB8650D01, host::joaat("jewelry"), host::joaat("pawn"), host::joaat("pawnweapon"), host::joaat("ammunation")}; // the second: cash places, by what is in their tills
    return t.guards > 0 || t.armed > 0 || std::find(std::begin(KINDS), std::end(KINDS), t.kind) != std::end(KINDS);
}

static void press_survey(bool guards)
{
    if (V.running)
        return end_survey("stopped from the menu");
    if (W)
        return;
    if (!debugging())
        return show("Turn on Debugging first");
    const Handle my_ped = player_ped();
    if (!V.listed)
        return show("The list of stores isn't there yet, try again in a moment");
    if (!alive(my_ped) || in_vehicle(my_ped) || host::mission() || in_cutscene() || swapping() || S.robbing || S.securing)
        return show("On foot, and not in a mission or with an order running");
    V.for_guards = guards;
    if (guards && std::none_of(V.stores.begin(), V.stores.end(), [](const Store& t) { return worth_a_look(t) && !t.checked; }))
        for (Store& t : V.stores)
            t.checked = false;
    if (!guards && std::all_of(V.stores.begin(), V.stores.end(), [](const Store& t) { return t.loaded; }))
        for (Store& t : V.stores) // everything is known: once more, all of it
            t.loaded = t.tried = false;
    if (!guards && std::all_of(V.stores.begin(), V.stores.end(), [](const Store& t) { return t.tried; }))
        for (Store& t : V.stores) // all were visited: once more to those that didn't load
            t.tried = t.loaded;
    const Ret here = call("ENTITY::GET_ENTITY_COORDS", "h,b->v3", {my_ped, true});
    std::memcpy(V.home, here.r, 12), V.heading = static_cast<float>(call("ENTITY::GET_ENTITY_HEADING", "h->f32", {my_ped}).f());
    call("ENTITY::FREEZE_ENTITY_POSITION", "h,b->", {my_ped, true});
    call("ENTITY::SET_ENTITY_INVINCIBLE", "h,b->", {my_ped, true});
    host::set("survey_home", fmt("%.2f %.2f %.2f %.1f %d %d", V.home[0], V.home[1], V.home[2], V.heading, guards ? 1 : 0, this_run()));
    ignore_me(my_ped, true); // you may stand behind a counter
    if (guards)
        call("PED::_SET_POP_CLOCK_TIME_OVERRIDE", "i32,i32,i32->", {12, 0, 0}); // the people of midday
    V.running = true, V.now = -1, V.done = 0;
    say(fmt("survey: started from %.1f %.1f %.1f", V.home[0], V.home[1], V.home[2]));
}

// For testing: to the nearest store of a kind, inside, with your partner. A store you are at already doesn't count.
struct WarpTo { const char *id, *name; std::vector<u32> kinds; };
static const std::vector<WarpTo>& warps()
{
    static const std::vector<WarpTo> list = {{"warp_bank", "bank", {host::joaat("bank")}}, {"warp_payday", "payday loan store", {0xB8650D01}}, {"warp_pawn", "pawn shop", {host::joaat("pawn"), host::joaat("pawnweapon")}}, {"warp_jewelry", "jewelry store", {host::joaat("jewelry")}}};
    return list;
}

static void end_warp(bool there)
{
    const Handle my_ped = player_ped(), partner = partner_now();
    if (exists(my_ped)) {
        if (!there)
            put_at(my_ped, W->home);
        call("ENTITY::FREEZE_ENTITY_POSITION", "h,b->", {my_ped, false});
        call("ENTITY::SET_ENTITY_INVINCIBLE", "h,b->", {my_ped, false});
    }
    if (there && exists(partner) && alive(partner) && partner != my_ped && !in_vehicle(partner)) { // next to you, where there is floor
        const Spot3 me = {V.stand[0], V.stand[1], V.stand[2] - 1, 0};
        for (int i = 0; i < 8; i++) {
            const float x = static_cast<float>(me[0] + std::cos(i * 0.7853982)), y = static_cast<float>(me[1] + std::sin(i * 0.7853982));
            const auto floor = floor_under(my_ped, x, y, me[2] + 0.9F, 1.5F);
            if (!floor || std::fabs(*floor - me[2]) > 0.2F || ray(my_ped, {me[0], me[1], me[2] + 1, 0}, {x, y, me[2] + 1, 0}))
                continue;
            const float to[3] = {x, y, *floor + 1};
            put_at(partner, to);
            break;
        }
    }
    show(fmt(there ? "You are at the nearest %s" : "The nearest %s didn't load, you are back", W->name));
    say(fmt("warp: %s", there ? "there" : "it didn't load, back"));
    W.reset();
}

static void press_warp(const WarpTo& to)
{
    const Handle my_ped = player_ped();
    if (!debugging())
        return show("Turn on Debugging first");
    if (!V.listed)
        return show("The list of stores isn't there yet, try again in a moment");
    if (W || V.running || !alive(my_ped) || in_vehicle(my_ped) || host::mission() || in_cutscene() || swapping() || S.robbing || S.securing)
        return show("On foot, and not in a mission or with an order or survey running");
    const Spot3 me = place_of(my_ped);
    int best = -1;
    double least = 0;
    for (size_t i = 0; i < V.stores.size(); i++) {
        const Store& t = V.stores[i];
        const double way = std::hypot(double(t.at[0]) - me[0], double(t.at[1]) - me[1]);
        if (way > 40 && std::find(to.kinds.begin(), to.kinds.end(), t.kind) != to.kinds.end() && (best < 0 || way < least))
            best = static_cast<int>(i), least = way;
    }
    if (best < 0)
        return show(fmt("No %s found", to.name));
    const Store& t = V.stores[static_cast<size_t>(best)];
    W = Warping{best, to.name, S.clock, S.clock + 0.5, {me[0], me[1], me[2]}};
    V.look_turn = 0;
    call("ENTITY::FREEZE_ENTITY_POSITION", "h,b->", {my_ped, true});
    call("ENTITY::SET_ENTITY_INVINCIBLE", "h,b->", {my_ped, true});
    const float up[3] = {t.at[0], t.at[1], t.at[2] + 1};
    put_at(my_ped, up);
    show(fmt("To the nearest %s, %.0f m away", to.name, least));
    say(fmt("warp: to the %s %08X, %.0f m away", to.name, t.site, least));
}

static bool warp_event(const std::string& id)
{
    for (const WarpTo& to : warps())
        if (id == to.id)
            return press_warp(to), true;
    return false;
}

static bool warping() // true while that goes on
{
    if (!W)
        return false;
    const Handle my_ped = player_ped();
    if (!alive(my_ped) || host::mission() || in_cutscene() || swapping() || S.clock - W->from > 25)
        return end_warp(false), true;
    if (S.clock < W->next)
        return true;
    W->next = S.clock + 0.3;
    Store& t = V.stores[static_cast<size_t>(W->store)];
    if (look_at_store(t, my_ped, false) && go_inside(t, my_ped))
        end_warp(true);
    return true;
}

static void sync_survey()
{
    S.part = "survey";
    if (S.broken["survey"] || (!debugging() && !W && !V.running)) // one that is going on ends the way it should
        return;
    if (!V.listed) {
        if (S.clock > 15)
            list_stores();
        return;
    }
    if (warping())
        return;
    if (V.changed && S.clock >= V.save_at)
        V.save_at = S.clock + 5, save_survey();
    const Handle my_ped = player_ped();
    if (!V.looked_back && alive(my_ped)) { // the mod was put in anew in the middle of one: on with it. After a new start of the game there is nothing to go on with
        V.looked_back = true;
        if (std::string home; host::get("survey_home", home)) {
            int guards = 0, run = 0;
            if (std::sscanf(home.c_str(), "%f %f %f %f %d %d", &V.home[0], &V.home[1], &V.home[2], &V.heading, &guards, &run) == 6 && run == this_run()) {
                for (Store& t : V.stores)
                    t.tried = t.tried || t.loaded;
                V.running = true, V.now = -1, V.for_guards = guards != 0;
                say("survey: going on with it");
            } else {
                host::remove("survey_home");
            }
        }
    }
    if (!V.running) { // a store you came to yourself
        if (S.clock >= V.next && S.scouting && alive(my_ped)) {
            V.next = S.clock + 3;
            for (Store& t : V.stores)
                if (t.site == S.scouting->site)
                    look_at_store(t, my_ped);
        }
        return;
    }
    if (!alive(my_ped) || host::mission() || in_cutscene() || swapping())
        return end_survey("something came in between");
    if (S.clock < V.next)
        return;
    V.next = S.clock + 0.5;
    if (V.now >= 0) {
        Store& t = V.stores[static_cast<size_t>(V.now)];
        const bool there = look_at_store(t, my_ped);
        if (there && !V.inside && !V.no_floor) {
            if (V.seen_at == NEVER)
                V.seen_at = S.clock;
            if (!go_inside(t, my_ped)) {
                if (S.clock - V.seen_at < FLOOR_TIME)
                    return;
                V.no_floor = true;
                say(fmt("survey: no place on the floor found at %08X, looked at from the map's point", t.site));
            }
            V.seen_at = V.since = S.clock;
            return;
        }
        if (V.inside) { // out of the store, or through its floor: back in
            const Spot3 me = place_of(my_ped);
            if (std::hypot(double(me[0]) - V.stand[0], double(me[1]) - V.stand[1]) > 12 || me[2] < V.stand[2] - 2.5)
                put_at(my_ped, V.stand);
        }
        int around = 0; // the game loads a whole block: all of it is written down from here
        if (V.for_guards) { // until nobody new comes in for a while
            const bool settled = there && V.people > 0 && S.clock - V.people_from > 6 && S.clock - V.since > 12;
            if (!settled && S.clock - V.since < (there ? 45 : 25))
                return;
        } else if (S.clock - V.since > SURVEY_SETTLE - 0.6)
            for (Store& o : V.stores)
                if (&o != &t && !o.tried && std::hypot(double(o.at[0]) - t.at[0], double(o.at[1]) - t.at[1]) < SURVEY_AROUND && look_at_store(o, my_ped, false))
                    around++, V.around.insert(o.site);
        if (there && V.seen_at == NEVER)
            V.seen_at = S.clock;
        if (!V.for_guards && !(there && S.clock - V.seen_at >= SURVEY_SETTLE) && S.clock - V.since < (there || V.around.empty() ? SURVEY_WAIT : SURVEY_NONE))
            return;
        t.tried = true, V.done++, t.checked = t.checked || V.for_guards;
        V.changed = true;
        if (V.for_guards)
            say(fmt("survey: security level %d, %s: %d guards, %d with the gun out, %d people after %.0f seconds, %d guards next door", t.level(), V.inside ? "from inside" : "not from inside", t.guards, t.armed, V.people, S.clock - V.since, V.next_door));
        for (Store& o : V.stores)
            if (!o.tried && V.around.count(o.site))
                o.tried = true, V.done++;
        V.around.clear();
        say(fmt("survey: %08X kind %08X at %.0f %.0f %.0f: %s", t.site, t.kind, t.at[0], t.at[1], t.at[2], there ? fmt("safes %d, tills %d, cases %d, panels %d, recorders %d, cameras %d, bells %d, guards %d", t.many[1], t.many[TILL], t.many[CASE], t.many[PANEL], t.many[RECORDER], t.many[CAMERA], t.many[8], t.guards).c_str() : "did not load"));
    }
    const Ret here = call("ENTITY::GET_ENTITY_COORDS", "h,b->v3", {my_ped, true});
    float a[4];
    std::memcpy(a, here.r, 16);
    int best = -1, left = 0;
    double least = 0;
    for (size_t i = 0; i < V.stores.size(); i++) {
        const Store& t = V.stores[i];
        const double way = std::hypot(double(t.at[0]) - a[0], double(t.at[1]) - a[1]);
        if ((V.for_guards ? worth_a_look(t) && !t.checked : !t.tried) && ++left && (best < 0 || way < least))
            best = static_cast<int>(i), least = way;
    }
    if (best < 0)
        return end_survey("all done");
    if (Store& t = V.stores[static_cast<size_t>(best)]; V.for_guards) // counted anew
        t.guards = t.armed = t.people = 0;
    V.now = best, V.since = S.clock, V.seen_at = NEVER, V.people = 0, V.people_from = S.clock, V.inside = V.no_floor = false, V.look_turn = 0;
    call("ENTITY::FREEZE_ENTITY_POSITION", "h,b->", {my_ped, true});
    float to[3] = {V.stores[static_cast<size_t>(best)].at[0], V.stores[static_cast<size_t>(best)].at[1], V.stores[static_cast<size_t>(best)].at[2] + 1};
    put_at(my_ped, to);
    show(fmt("Survey: %d done, %d to go. The same row in the menu stops it", V.done, left));
}

// For testing: a sticky bomb on the wall in front of you, made in two ways, and where each one goes, for the log. The first is the shot
// the order to plant one uses, and no bomb was seen after it. The second takes the bomb out of your hand and makes it a live one, as a
// mission does. Nothing is taken from you here but the one in your hand.
constexpr double BOMB_LOOKS = 3, BOMB_WATCHED = 60; // seconds: for each way, and for them to be blown
struct BombTest {
    double from = 0, next = 0;
    int way = 0; // the ways that were tried
    Spot3 wall[2] = {}, out{}; // where they go, left and right of the middle; from the wall towards you
    Handle bomb[2] = {};
    Spot3 last[2] = {};
    bool seen[2] = {}, stuck[2] = {}, gone[2] = {};
};
static std::optional<BombTest> B;

static void press_bomb_test()
{
    const Handle my_ped = player_ped();
    if (!debugging())
        return show("Turn on Debugging first");
    if (B && B->way < 3)
        return;
    if (W || V.running || !alive(my_ped) || in_vehicle(my_ped) || host::mission() || in_cutscene() || swapping() || S.robbing || S.securing)
        return show("On foot, and not in a mission or with an order or survey running");
    S.broken["bomb_test"] = false;
    B = BombTest{};
    B->from = S.clock;
}

static bool bomb_test_starts(Handle my_ped)
{
    const Spot3 me = place_of(my_ped);
    const double h = call("ENTITY::GET_ENTITY_HEADING", "h->f32", {my_ped}).f(), nx = -std::sin(h), ny = std::cos(h);
    for (int i = 0; i < 2; i++) {
        const double aside = i == 0 ? -0.35 : 0.35; // left, right
        const float x = static_cast<float>(me[0] + ny * aside), y = static_cast<float>(me[1] - nx * aside), z = me[2] + 0.2F;
        const auto hit = ray(my_ped, {static_cast<float>(x + nx * 0.6), static_cast<float>(y + ny * 0.6), z, 0}, {static_cast<float>(x + nx * 3.5), static_cast<float>(y + ny * 3.5), z, 0});
        if (!hit) {
            show("Stand 1 to 3 metres from a wall and face it");
            return false;
        }
        B->wall[i] = hit->at;
    }
    B->out = {static_cast<float>(-nx), static_cast<float>(-ny), 0, 0};
    say(fmt("bomb test: the wall is %.2f and %.2f m away, you have %d, one lies there already %s", flat(me, B->wall[0]), flat(me, B->wall[1]), your_bombs(my_ped), tf(bomb_near(B->wall[0], 10, false))));
    return true;
}
static Spot3 off_wall(int i, double metres)
{
    return {static_cast<float>(B->wall[i][0] + B->out[0] * metres), static_cast<float>(B->wall[i][1] + B->out[1] * metres), B->wall[i][2], 0};
}

// The one in your hand, and only if it is a sticky bomb: any other gun of yours stays where it is.
static void bomb_from_hand(Handle my_ped)
{
    Buf<16> weapon;
    call("WEAPON::GET_CURRENT_PED_WEAPON", "h,buf,i32,b->b", {my_ped, weapon, 0, false});
    const Handle held = call("WEAPON::GET_CURRENT_PED_WEAPON_ENTITY_INDEX", "h,i32->h", {my_ped, 0}).h();
    const u64 model = exists(held) ? call("ENTITY::GET_ENTITY_MODEL", "h->u64", {held}).q() : 0;
    say(fmt("bomb test: in your hand %08X, the thing %s, its model %016llX", weapon.u(0), tf(exists(held)), static_cast<unsigned long long>(model)));
    if (!exists(held) || (weapon.u(0) != STICKY_BOMB && model != BOMB_MODEL))
        return show("No sticky bomb in your hand: only the first way was tried");
    const int had = your_bombs(my_ped);
    const Handle bomb = call("WEAPON::GET_WEAPON_OBJECT_FROM_PED", "h->h", {my_ped}).h();
    say(fmt("bomb test: taken from your hand %s, you had %d and have %d", tf(exists(bomb)), had, your_bombs(my_ped)));
    if (!exists(bomb))
        return;
    B->bomb[1] = bomb;
    call("ENTITY::SET_ENTITY_COORDS_NO_OFFSET", "h,v3,b,b,b,f32->", {bomb, point(off_wall(1, 0.15)), false, false, true, 0.0});
    call("WEAPON::_SHIFT_WEAPON_OBJECT_TO_PROJECTILE", "h->", {bomb});
}

static void watch_bombs(Handle my_ped)
{
    if (!B->bomb[0].valid()) // the game only tells in the frame it goes off
        if (const Handle flew = call("WEAPON::_GET_PROJECTILE_LAUNCHED_BY_PED", "h->h", {my_ped}).h(); exists(flew) && !(flew == B->bomb[1]))
            B->bomb[0] = flew, say(fmt("bomb test: way 1: the bomb is there after %.2f seconds", S.clock - B->from));
    if (S.clock < B->next)
        return;
    B->next = S.clock + 0.1;
    for (int i = 0; i < 2; i++) {
        if (!B->bomb[i].valid() || B->gone[i])
            continue;
        if (!exists(B->bomb[i])) {
            B->gone[i] = true, B->stuck[i] = false;
            say(fmt("bomb test: way %d: gone after %.1f seconds", i + 1, S.clock - B->from));
            continue;
        }
        const Spot3 at = place_of(B->bomb[i]);
        const double moved = std::hypot(flat(at, B->last[i]), at[2] - B->last[i][2]);
        B->stuck[i] = std::hypot(flat(at, B->wall[i]), at[2] - B->wall[i][2]) < 0.35;
        if (!B->seen[i] || moved > 0.05)
            say(fmt("bomb test: way %d at %.1f seconds: %.2f m from its place on the wall, %.2f m higher", i + 1, S.clock - B->from, flat(at, B->wall[i]), at[2] - B->wall[i][2]));
        B->seen[i] = true, B->last[i] = at;
    }
}
static void bombs_so_far(Handle my_ped, int way)
{
    const Spot3& wall = B->wall[way - 1];
    Buf<16> found;
    const bool any = call("MISC::GET_COORDS_OF_PROJECTILE_TYPE_WITHIN_DISTANCE", "h,u32,f32,buf,b,b->b", {my_ped, STICKY_BOMB, 50.0, found, false, false}).yes();
    Spot3 at{};
    std::memcpy(at.data(), found.d, 12);
    say(fmt("bomb test: way %d: on the wall %s; the game's own search: there %s, yours %s, %s", way, tf(B->stuck[way - 1]), tf(bomb_near(wall, 0.6, false)), tf(bomb_near(wall, 0.6, true)),
        any ? fmt("the nearest %.2f m from there, %.2f m higher", flat(at, wall), at[2] - wall[2]).c_str() : "none within 50 m"));
}

static void sync_bomb_test()
{
    S.part = "bomb_test";
    if (!B || S.broken["bomb_test"])
        return;
    const Handle my_ped = player_ped();
    if (!debugging() || !alive(my_ped) || host::mission() || in_cutscene() || swapping())
        return B.reset();
    const double since = S.clock - B->from;
    if (B->way == 0) {
        if (!bomb_test_starts(my_ped))
            return B.reset();
        B->way = 1;
        call("MISC::SHOOT_SINGLE_BULLET_BETWEEN_COORDS_IGNORE_ENTITY", "v3,v3,i32,b,u32,h,b,f32,b,h,h->", {point(off_wall(0, 0.3)), point(off_wall(0, -0.3)), 1, true, STICKY_BOMB, my_ped, true, -1.0, false, my_ped, my_ped});
        show("Bomb test: the first one, on the left");
        return;
    }
    if (B->way == 2 && B->bomb[1].valid() && since < BOMB_LOOKS + 0.15 && exists(B->bomb[1])) // on to the wall
        call("ENTITY::SET_ENTITY_VELOCITY", "h,v3->", {B->bomb[1], point(B->out[0] * -3, B->out[1] * -3, 0)});
    watch_bombs(my_ped);
    if (B->way == 1 && since >= BOMB_LOOKS) {
        bombs_so_far(my_ped, 1);
        B->way = 2;
        show("Bomb test: the second one, on the right");
        bomb_from_hand(my_ped);
    } else if (B->way == 2 && since >= BOMB_LOOKS * 2) {
        bombs_so_far(my_ped, 2);
        B->way = 3;
        const auto word = [](int i) { return B->stuck[i] ? "on the wall" : B->bomb[i].valid() && !B->gone[i] ? "not on the wall" : "no bomb"; };
        show(fmt("Left: %s. Right: %s. Get back and blow them", word(0), word(1)));
    } else if (B->way == 3 && since > BOMB_LOOKS * 2 + BOMB_WATCHED) {
        say(fmt("bomb test: over, still there: way 1 %s, way 2 %s", tf(B->bomb[0].valid() && !B->gone[0]), tf(B->bomb[1].valid() && !B->gone[1])));
        B.reset();
    }
}

// For testing: does an explosion the mod makes open a door that only opens with explosives? First how you hold a bomb of yours, then,
// once you and your partner are far enough away, the explosion of a sticky bomb, and that of a breaching charge if the door is still shut.
constexpr double BLOW_FAR = 10, BLOW_WAITS = 60, BLOW_LOOKS = 2; // metres; seconds: for you to get back, and before the door is looked at
constexpr int BLOWS[2] = {1, 58}; // eExplosionTag: STICKYBOMB, BREACHING_CHARGE
struct BlowTest {
    double from = 0, next = 0, blew = NEVER;
    int held = 0, tried = 0; // times your hand was looked at; explosions made
    bool ready = false, told = false, seen = false;
    Securing::Door door;
    Spot3 at{};
};
static std::optional<BlowTest> K;

static void press_blow_test()
{
    const Handle my_ped = player_ped();
    if (!debugging())
        return show("Turn on Debugging first");
    if (K)
        return K.reset(), show("Stopped, nothing goes off");
    if (B || W || V.running || !alive(my_ped) || in_vehicle(my_ped) || host::mission() || in_cutscene() || swapping() || S.robbing || S.securing)
        return show("On foot, and not in a mission or with an order or survey running");
    const u32 site = store_here(my_ped);
    const auto door = site ? door_you_mean(site, my_ped) : std::nullopt;
    if (!door || !wants_bomb(*door))
        return show("The nearest locked door has to be one that only opens with explosives");
    S.broken["blow_test"] = false;
    K = BlowTest{};
    K->from = S.clock, K->door = *door;
    // on the door, on your side of it, as high as your hips
    const Spot3 me = place_of(my_ped), &mid = door->middle, &side = door->front[flat(door->sides[0], me) < flat(door->sides[1], me) ? 0 : 1];
    const double out = std::max(0.01, flat(side, mid));
    K->at = {static_cast<float>(mid[0] + (side[0] - mid[0]) / out * 0.1), static_cast<float>(mid[1] + (side[1] - mid[1]) / out * 0.1), me[2], 0};
    say(fmt("blow test: door %016llX, flags %08X, %.1f m from you", static_cast<unsigned long long>(door->id), door_flags(door->id), flat(mid, me)));
}

static void sync_blow_test()
{
    S.part = "blow_test";
    if (!K || S.broken["blow_test"])
        return;
    const Handle my_ped = player_ped(), partner = partner_now();
    if (!debugging() || !alive(my_ped) || host::mission() || in_cutscene() || swapping() || S.robbing || S.securing)
        return say("blow test: stopped"), K.reset();
    const u64 id = K->door.id;
    if (K->blew != NEVER) {
        K->seen = K->seen || call("FIRE::IS_EXPLOSION_IN_SPHERE", "i32,v3,f32->b", {BLOWS[K->tried - 1], point(K->at), 3.0}).yes();
        if (S.clock - K->blew < BLOW_LOOKS)
            return;
        const u32 flags = door_flags(id);
        const bool locked = is_locked(id), open = flags != 0 && (!locked || (flags & (DOOR_BROKEN | 0x80000)) != 0); // 0x80000: broken, for _IS_BROKEN_DOOR
        say(fmt("blow test: kind %d: the explosion was seen %s; the door: flags %08X, locked %s, open by %.2f, its thing is there %s", BLOWS[K->tried - 1], tf(K->seen), flags, tf(locked), open_by(id), tf(exists(K->door.prop))));
        K->blew = NEVER, K->seen = false;
        if (open || K->tried == 2) {
            show(open ? "The explosion opened the door" : "The door stayed shut, both times");
            return K.reset();
        }
        show("Still shut. Stay back, one more");
    }
    if (!K->ready) { // your hand, three times
        if (S.clock < K->next)
            return;
        K->next = S.clock + 0.2;
        Buf<16> weapon;
        call("WEAPON::GET_CURRENT_PED_WEAPON", "h,buf,i32,b->b", {my_ped, weapon, 0, false});
        const bool holds = weapon.u(0) == STICKY_BOMB;
        if (holds)
            note_hand("yours", my_ped, call("WEAPON::GET_CURRENT_PED_WEAPON_ENTITY_INDEX", "h,i32->h", {my_ped, 0}).h());
        else
            say("blow test: no sticky bomb in your hand, how you hold it isn't known");
        if (holds && ++K->held < 3)
            return;
        K->ready = true;
        show(fmt("Get %.0f metres back from the door, then it goes off", BLOW_FAR));
    }
    if (S.clock - K->from > BLOW_WAITS) {
        show("Nothing went off: you stayed too near");
        return K.reset();
    }
    if (flat(place_of(my_ped), K->at) < BLOW_FAR)
        return;
    if (alive(partner) && flat(place_of(partner), K->at) < BLOW_FAR) {
        if (!K->told)
            K->told = true, show("Your partner is still too near the door");
        return;
    }
    const int kind = BLOWS[K->tried++];
    say(fmt("blow test: kind %d goes off, the door: flags %08X", kind, door_flags(id)));
    K->blew = S.clock;
    call("FIRE::ADD_OWNED_EXPLOSION", "h,v3,i32,f32,b,b,f32->", {my_ped, point(K->at), kind, 1.0, true, false, 1.0});
}
