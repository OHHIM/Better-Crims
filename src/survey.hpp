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
    if (S.broken["survey"])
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
