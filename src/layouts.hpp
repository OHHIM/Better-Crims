// The real stores, for the checks without the game: the floor, the walls, the doors and the things of a store you are in, written once to
// better_crims_layout_<site>.json next to the settings. And where everyone is at an order for the security, in crims.log, so that order can
// be played again in the same store. It only looks: nothing in the game is changed. Off until it is turned on. Included by better_crims.cpp.

constexpr double LAYOUT_STEP = 0.5, LAYOUT_NEAR = 12, LAYOUT_LEFT = 15, LAYOUT_AROUND = 7; // metres: between two places on the floor; from a thing, to begin; out of the store, to stop; around the things
constexpr int LAYOUT_RAYS = 24, LAYOUT_MOST = 9000, LAYOUT_LEAST = 30; // in a tick; places on the floor at most, and fewer than this is no store
constexpr double LAYOUT_TIME = 0.0007; // seconds of a tick at most

struct Layout {
    struct Cell { int x, y; float z; bool mesh; };
    struct Wall { Spot3 at, out; bool high, prop; };
    u32 site = 0;
    Spot3 zero{}; // the place of cell 0, 0
    double low[2]{}, high[2]{}; // how far it goes
    std::vector<std::pair<Thing, Spot3>> things;
    std::vector<Securing::Door> doors;
    std::vector<Cell> cells;
    std::map<std::pair<int, int>, std::vector<int>> at; // the cells of a place, one for each floor
    std::set<std::pair<int, int>> looked; // from this cell in this direction: the other side did it
    std::vector<Wall> walls;
    size_t next = 0;
    int way = 0;
    double from = 0;
};
static std::optional<Layout> Y;
static std::set<u32> g_layouts_had; // saved, or not to be tried again until the next start

static std::string layout_file(u32 site) { return fmt("better_crims_layout_%08X.json", site); }

static int layout_cell(const Layout& y, int x, int z_y, float z)
{
    if (const auto there = y.at.find({x, z_y}); there != y.at.end())
        for (const int i : there->second)
            if (std::abs(y.cells[static_cast<size_t>(i)].z - z) < 0.7)
                return i;
    return -1;
}
static Spot3 layout_place(const Layout& y, int x, int z_y, float z) { return {static_cast<float>(y.zero[0] + x * LAYOUT_STEP), static_cast<float>(y.zero[1] + z_y * LAYOUT_STEP), z, 0}; }

static int add_cell(Layout& y, int x, int z_y, float z)
{
    if (const int had = layout_cell(y, x, z_y, z); had >= 0)
        return had;
    const Spot3 p = layout_place(y, x, z_y, z);
    if (p[0] < y.low[0] || p[0] > y.high[0] || p[1] < y.low[1] || p[1] > y.high[1] || y.cells.size() >= static_cast<size_t>(LAYOUT_MOST))
        return -1;
    Spot3 mesh{}; // is there a floor to walk on for the game itself? A place without it can't be walked to
    const Ret r = call("PATH::_FIND_CLOSEST_NAVMESH_POINT", "v3,f32,i32->v3", {point(p), 0.6, 0});
    std::memcpy(mesh.data(), r.r, 12);
    y.cells.push_back({x, z_y, z, (mesh[0] != 0 || mesh[1] != 0) && flat(mesh, p) < 0.3 && std::abs(mesh[2] - z) < 0.7F});
    y.at[{x, z_y}].push_back(static_cast<int>(y.cells.size()) - 1);
    return static_cast<int>(y.cells.size()) - 1;
}

// A place to begin from: the nearest cell to it, if there is a floor.
static void layout_seed(Layout& y, Handle ped, const Spot3& p, float up)
{
    const int x = static_cast<int>(std::lround((p[0] - y.zero[0]) / LAYOUT_STEP)), z_y = static_cast<int>(std::lround((p[1] - y.zero[1]) / LAYOUT_STEP));
    const Spot3 c = layout_place(y, x, z_y, p[2]);
    if (const auto floor = floor_under(ped, c[0], c[1], p[2] + up, 3))
        add_cell(y, x, z_y, *floor);
}

static std::string layout_text(const Layout& y, double took)
{
    std::string t = fmt("{\"format\":1,\"version\":\"%s\",\"site\":\"%08X\",\"step\":%.2f,\"zero\":[%.3f,%.3f],\"took\":%.1f,\n\"things\":[", VERSION, y.site, LAYOUT_STEP, y.zero[0], y.zero[1], took); // things: kind, which one, where
    for (size_t i = 0; i < y.things.size(); i++)
        t += fmt("%s[%d,%d,%.3f,%.3f,%.3f]", i ? "," : "", y.things[i].first.first, y.things[i].first.second, y.things[i].second[0], y.things[i].second[1], y.things[i].second[2]);
    t += "],\n\"doors\":["; // id, middle, before one side, before the other, lock, size, wide, locked, open, tool, for a bomb
    for (size_t i = 0; i < y.doors.size(); i++) {
        const auto& d = y.doors[i];
        t += fmt("%s[\"%llX\"", i ? "," : "", static_cast<unsigned long long>(d.id));
        for (const Spot3* p : {&d.middle, &d.front[0], &d.front[1], &d.lock})
            t += fmt(",%.3f,%.3f,%.3f", (*p)[0], (*p)[1], (*p)[2]);
        t += fmt(",%.2f,%.2f,%d,%.2f,%d,%d]", d.size, d.wide, d.locked ? 1 : 0, d.open, d.tool, d.locked && wants_bomb(d) ? 1 : 0);
    }
    t += "],\n\"cells\":["; // x, y, height, can the game walk there
    for (size_t i = 0; i < y.cells.size(); i++)
        t += fmt("%s[%d,%d,%.2f,%d]", i ? "," : "", y.cells[i].x, y.cells[i].y, y.cells[i].z, y.cells[i].mesh ? 1 : 0);
    t += "],\n\"walls\":["; // where a ray between two cells was stopped, which way that side looks, 1 at the chest or 0 at the knees, a prop
    for (size_t i = 0; i < y.walls.size(); i++) {
        const auto& w = y.walls[i];
        t += fmt("%s[%.2f,%.2f,%.2f,%.2f,%.2f,%d,%d]", i ? "," : "", w.at[0], w.at[1], w.at[2], w.out[0], w.out[1], w.high ? 1 : 0, w.prop ? 1 : 0);
    }
    return t + "]}\n";
}

static void begin_layout(u32 site, Handle my_ped, Handle partner)
{
    Layout y;
    y.site = site, y.from = S.clock;
    const Spot3 me = place_of(my_ped);
    double nearest = 1000;
    for (int kind = 0; kind < SURVEY_KINDS; kind++) {
        const int many = std::min(call("SCRIPT::_GET_ENTITY_FIXTURE_TYPE_COUNT", "u32,i32->i32", {site, kind}).i(), 64);
        for (int i = 0; i < many; i++)
            if (Spot3 at{}; fixture_place(site, {kind, i}, at)) {
                y.things.push_back({{kind, i}, at});
                if (kind != CAMERA && std::abs(double(at[2]) - me[2]) < 3)
                    nearest = std::min(nearest, flat(at, me));
            }
    }
    if (nearest > LAYOUT_NEAR) {
        S.layout = fmt("a store near, go in to save it (%.0f m)", nearest);
        return;
    }
    y.zero = y.things[0].second;
    for (int i = 0; i < 2; i++) {
        y.low[i] = y.high[i] = me[static_cast<size_t>(i)];
        for (const auto& [thing, at] : y.things)
            if (flat(at, me) < 60)
                y.low[i] = std::min(y.low[i], double(at[static_cast<size_t>(i)])), y.high[i] = std::max(y.high[i], double(at[static_cast<size_t>(i)]));
        y.low[i] -= LAYOUT_AROUND, y.high[i] += LAYOUT_AROUND;
    }
    std::set<u64> had;
    for (const auto& [thing, at] : y.things) { // the doors near each of them, as an order finds them
        if (thing.first == CAMERA || flat(at, me) > 60)
            continue;
        Securing s;
        s.site = site;
        find_doors(s, at, me);
        for (const auto& d : s.doors)
            if (had.insert(d.id).second)
                y.doors.push_back(d);
    }
    layout_seed(y, my_ped, me, 0.3F);
    if (exists(partner) && apart(my_ped, partner) < 40)
        layout_seed(y, my_ped, place_of(partner), 0.3F);
    for (const auto& d : y.doors) // a closed door stops the rays, so both sides of each
        for (const Spot3& side : d.front)
            layout_seed(y, my_ped, {side[0], side[1], d.middle[2], 0}, 0.8F);
    Y = std::move(y);
}

// The floor is walked over cell by cell, as far as no wall stops a ray at the knees or the chest. A few in every tick.
static void go_on_layout(Handle my_ped)
{
    Layout& y = *Y;
    static constexpr int WAYS[4][2] = {{1, 0}, {0, 1}, {-1, 0}, {0, -1}};
    const auto began = std::chrono::steady_clock::now();
    for (int rays = 0; rays < LAYOUT_RAYS && y.next < y.cells.size() && std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count() < LAYOUT_TIME;) {
        const int from = static_cast<int>(y.next), way = y.way;
        const Layout::Cell c = y.cells[y.next];
        if (++y.way == 4)
            y.way = 0, y.next++;
        if (y.looked.count({from, way}))
            continue;
        const int x = c.x + WAYS[way][0], z_y = c.y + WAYS[way][1];
        const Spot3 a = layout_place(y, c.x, c.y, c.z), b = layout_place(y, x, z_y, c.z);
        bool stopped = false;
        for (const float up : {1.2F, 0.35F}) {
            rays++;
            const auto hit = ray(my_ped, {a[0], a[1], a[2] + up, 0}, {b[0], b[1], b[2] + up, 0});
            if (!hit)
                continue;
            if (hit->prop && call("ENTITY::IS_ENTITY_A_VEHICLE", "h->b", {hit->what}).yes())
                continue;
            stopped = true;
            if (!hit->prop || !call("OBJECT::_IS_PROP_A_DOOR", "h->b", {hit->what}).yes()) // the doors are written down by themselves
                y.walls.push_back({hit->at, hit->out, up > 1, hit->prop});
        }
        if (stopped)
            continue;
        rays++;
        const auto floor = floor_under(my_ped, b[0], b[1], c.z + 0.9F, 1.7F);
        if (!floor || std::abs(*floor - c.z) > 0.7F)
            continue;
        if (const int there = add_cell(y, x, z_y, *floor); there >= 0)
            y.looked.insert({there, (way + 2) % 4});
    }
    S.layout = fmt("saving this store, stay near: %d places on the floor, %d still to look from", static_cast<int>(y.cells.size()), static_cast<int>(y.cells.size() - y.next));
}

// Where everyone is when an order for the security begins, and when a guard is picked: enough to play it again.
static void note_order(Handle my_ped, Handle partner, const char* when)
{
    const Securing& s = *S.securing;
    const auto room = [](Handle who) { return call("INTERIOR::GET_ROOM_KEY_FROM_ENTITY", "h->u32", {who}).u(); };
    const auto one = [&](Handle who) {
        const Spot3 p = place_of(who);
        return fmt("%.2f,%.2f,%.2f,%.2f,%08X", p[0], p[1], p[2], call("ENTITY::GET_ENTITY_HEADING", "h->f32", {who}).f(), room(who));
    };
    say(fmt("snap: %s, site %08X, for %d:%d, you %s, partner %s", when, s.site, s.now ? s.now->first : -1, s.now ? s.now->second : -1, one(my_ped).c_str(), one(partner).c_str()));
    std::string doors, people;
    for (const auto& d : s.doors)
        doors += fmt(" %llX:%d:%.2f", static_cast<unsigned long long>(d.id), is_locked(d.id) ? 1 : 0, open_by(d.id));
    int many = 0;
    for (const Handle& someone : things_near(partner, 25, 1)) {
        if (someone == my_ped || someone == partner || !call("PED::IS_PED_HUMAN", "h->b", {someone}).yes() || ++many > 24)
            continue;
        people += fmt(" %s%d%s%s%s:", is_guard(someone) ? "G" : "C", number_of(someone), s.guard && *s.guard == someone ? "*" : "", is_down(someone) ? "d" : "", gun_out(someone) ? "g" : "") + one(someone);
    }
    say("snap doors:" + doors);
    say("snap people:" + people);
    for (const auto* k : {&S.scouting, &S.scouted})
        if (*k && (*k)->site == s.site && (*k)->with.now == s.now) {
            std::string known;
            for (const auto& w : (*k)->ways)
                known += fmt(" yes:%.2f,%.2f,%.2f:%.0f", w.to[0], w.to[1], w.to[2], w.walk);
            for (const Spot3& p : (*k)->none)
                known += fmt(" no:%.2f,%.2f,%.2f", p[0], p[1], p[2]);
            say(fmt("snap ways, asked from %.2f,%.2f,%.2f:", (*k)->asked_from[0], (*k)->asked_from[1], (*k)->asked_from[2]) + known);
        }
}

static void sync_layouts()
{
    S.part = "layouts";
    static double next = 0, order = 0;
    static bool at_guard = false;
    if (!debugging() || !S.on["layouts"] || S.broken["layouts"] || host::mission() || in_cutscene() || swapping()) {
        Y.reset(), g_layouts_had.clear(), S.layout = "waiting";
        return;
    }
    const Handle my_ped = player_ped(), partner = partner_now();
    if (!alive(my_ped))
        return;
    const bool guard = S.securing && S.securing->step == Securing::GUARD;
    if (S.securing && alive(partner) && partner != my_ped && S.securing->now && (S.securing->from != order || (guard && !at_guard)))
        note_order(my_ped, partner, S.securing->from != order ? "an order" : "a guard was picked"), order = S.securing->from;
    at_guard = guard;
    if (Y) {
        const Spot3 me = place_of(my_ped);
        if (in_vehicle(my_ped) || me[0] < Y->low[0] - LAYOUT_LEFT || me[0] > Y->high[0] + LAYOUT_LEFT || me[1] < Y->low[1] - LAYOUT_LEFT || me[1] > Y->high[1] + LAYOUT_LEFT) {
            say(fmt("layout: %08X not finished, you left", Y->site)), S.layout = "not finished, you left";
            return Y.reset();
        }
        go_on_layout(my_ped);
        if (Y->next < Y->cells.size())
            return;
        g_layouts_had.insert(Y->site);
        const int cells = static_cast<int>(Y->cells.size()), mesh = static_cast<int>(std::count_if(Y->cells.begin(), Y->cells.end(), [](const auto& c) { return c.mesh; }));
        const bool good = cells >= LAYOUT_LEAST && host::save_file(layout_file(Y->site).c_str(), layout_text(*Y, S.clock - Y->from));
        S.layout = good ? "this store is saved" : cells < LAYOUT_LEAST ? "no floor found here" : "the file can't be written";
        say(fmt("layout: %08X %s: %d places on the floor, the game can walk to %d, %d doors, %d walls, %d things, after %.0f seconds", Y->site, good ? "saved" : "NOT saved", cells, mesh, static_cast<int>(Y->doors.size()), static_cast<int>(Y->walls.size()), static_cast<int>(Y->things.size()), S.clock - Y->from));
        return Y.reset();
    }
    if (S.clock < next && next < S.clock + 3)
        return;
    next = S.clock + 2;
    if (in_vehicle(my_ped))
        return;
    const Ret here = call("ENTITY::GET_ENTITY_COORDS", "h,b->v3", {my_ped, true});
    const u32 site = static_cast<u32>(call("SCRIPT::_GET_NEAREST_ROBBERY_SITE", "v3,f32,b,b->u32", {here.h(), SCOUT_NEAR, false, false}).i());
    if (site == 0) {
        S.layout = "no store near";
        return;
    }
    if (std::string text; !g_layouts_had.count(site) && host::load_file(layout_file(site).c_str(), text) && text.find("\"format\":1,") != std::string::npos)
        g_layouts_had.insert(site);
    if (g_layouts_had.count(site)) {
        if (S.layout.rfind("no floor", 0) != 0 && S.layout.rfind("the file", 0) != 0)
            S.layout = "this store is saved";
        return;
    }
    begin_layout(site, my_ped, partner);
}
