// The live map: where you, your partner, the guards and everyone else are, and the walls and things around you both, written to
// better_crims_live.json next to the settings, five times a second. The page of tests/live.py draws it. It only looks: nothing in the
// game is changed. Off until it is turned on. Included by better_crims.cpp.

constexpr double MAP_FAR = 40, MAP_PARTNER = 60, MAP_RAY = 25; // metres
constexpr int MAP_PEOPLE = 60, MAP_WAYS = 64, MAP_RAYS = 8; // the nearest people; directions around someone; how many of those in a tick

static std::string in_quotes(const std::string& text)
{
    std::string out = "\"";
    for (const char c : text)
        if (static_cast<unsigned char>(c) >= 32)
            out += c == '"' || c == '\\' ? std::string("\\") + c : std::string(1, c);
    return out + "\"";
}

// How far it is to the next thing in 64 directions, from a metre and a half up and from half a metre up, a few in every tick. Each round
// starts a little further on, so the gaps fill up while you stand still. In tenths of a metre: below 0 is a thing, 0 is nothing, or a person.
// 10000 further below 0 is a vehicle: the page remembers walls and things for the next time, but never those.
static void measure_around(Handle my_ped, Handle partner)
{
    State::Map& m = S.map;
    for (int n = 0; n < MAP_RAYS; n++) {
        const int row = m.next_ray / MAP_WAYS % 4, way = m.next_ray % MAP_WAYS;
        const Handle who = row < 2 ? my_ped : partner;
        State::Map::Row& r = m.rows[row];
        if (way == 0) {
            if (!exists(who) || in_vehicle(who)) { // their own car is all that would be hit
                r.round = 0, m.next_ray = (row + 1) % 4 * MAP_WAYS;
                return;
            }
            m.from = place_of(who), m.turn = std::fmod(++m.rounds * 0.618034, 1.0), m.found.clear();
        }
        const double turn = (way + m.turn) * 2 * 3.14159265 / MAP_WAYS;
        const float up = row % 2 == 0 ? 0.6F : -0.35F;
        const auto hit = ray(who, {m.from[0], m.from[1], m.from[2] + up, 0}, {static_cast<float>(m.from[0] + std::cos(turn) * MAP_RAY), static_cast<float>(m.from[1] + std::sin(turn) * MAP_RAY), m.from[2] + up, 0});
        const int far = hit ? std::max(1, static_cast<int>(flat(m.from, hit->at) * 10 + 0.5)) : 0;
        m.found.push_back(!hit || !hit->prop ? far : call("ENTITY::IS_ENTITY_A_VEHICLE", "h->b", {hit->what}).yes() ? -10000 - far : -far);
        m.next_ray = (m.next_ray + 1) % (4 * MAP_WAYS);
        if (way == MAP_WAYS - 1)
            r.at = m.from, r.turn = m.turn, r.far = m.found, r.round = m.rounds;
    }
}

static void sync_map()
{
    S.part = "map";
    State::Map& m = S.map;
    const auto put = [&](const std::string& rest) {
        m.next = S.clock + 0.2;
        if (!host::save_file("better_crims_live.json", fmt("{\"version\":\"%s\",\"at\":%.2f,", VERSION, S.clock) + rest + "}\n"))
            m.words = "the file can't be written";
    };
    const bool on = debugging() && S.on["map"];
    const char* const wait = !on ? "off" : S.broken["map"] ? "it stopped working, see crims.log" : in_cutscene() ? "a cutscene" : swapping() ? "changing character" : host::mission() ? "a mission" : "";
    if (*wait) {
        if (m.running || (on && S.clock >= m.next))
            put(std::string("\"wait\":\"") + wait + "\""), m.next = S.clock + 1;
        m.running = false, m.words = wait;
        return;
    }
    const Handle my_ped = player_ped();
    Handle partner = partner_now();
    if (!exists(my_ped))
        return;
    if (partner == my_ped || !exists(partner) || apart(my_ped, partner) > MAP_PARTNER)
        partner = Handle{};
    m.running = true;
    measure_around(my_ped, partner);
    if (S.clock < m.next)
        return;
    const auto place = [](Handle who) {
        const Spot3 p = place_of(who);
        return fmt("%.2f,%.2f,%.2f", p[0], p[1], p[2]);
    };
    const auto faces = [](Handle who) { return fmt(",%.0f", call("ENTITY::GET_ENTITY_HEADING", "h->f32", {who}).f() * 57.29578); };
    const bool jason = player_is() == JASON;
    std::string text = std::string("\"you\":\"") + (jason ? "Jason" : "Lucia") + "\",\"partner\":\"" + (jason ? "Lucia" : "Jason") + "\",\"me\":[" + place(my_ped) + faces(my_ped) + "],\"p\":" + (partner.valid() ? "[" + place(partner) + faces(partner) + "]" : "null");
    text += ",\"gun\":" + std::string(tf(partner.valid() && gun_out(partner))) + ",\"doing\":" + in_quotes(S.securing ? S.securing->doing : S.robbing ? "robbing" : "");
    int guards = 0, others = 0;
    std::string people;
    for (const Handle& someone : things_near(my_ped, MAP_FAR, 1)) {
        if (someone == my_ped || someone == partner || !call("PED::IS_PED_HUMAN", "h->b", {someone}).yes())
            continue;
        const bool guard = is_guard(someone);
        if (!guard && others >= MAP_PEOPLE)
            continue;
        (guard ? guards : others)++;
        // 1 your partner's, 2 the one now, 4 down, 8 gave up as far as this mod can tell, 16 a gun out
        const int is = (chosen(someone) ? 1 : 0) | (the_one_now(someone) ? 2 : 0) | (!alive(someone) || is_down(someone) ? 4 : 0) | (guard && gave_up(someone) ? 8 : 0) | (guard && gun_out(someone) ? 16 : 0);
        people += fmt("%s[%d,%d,", people.empty() ? "" : ",", number_of(someone), guard ? 1 : 0) + place(someone) + fmt(",%d]", is);
    }
    text += ",\"people\":[" + people + "],\"around\":[";
    bool first = true;
    for (int i = 0; i < 4; i++) {
        const State::Map::Row& r = m.rows[i];
        if (r.round == 0)
            continue;
        text += fmt("%s{\"n\":%d,\"low\":%d,\"at\":[%.2f,%.2f,%.2f],\"turn\":%.4f,\"far\":[", first ? "" : ",", r.round, i % 2, r.at[0], r.at[1], r.at[2], r.turn), first = false;
        for (size_t k = 0; k < r.far.size(); k++)
            text += (k ? "," : "") + std::to_string(r.far[k]);
        text += "]}";
    }
    m.words = fmt("%d guards, %d others, your partner %s, %d times around", guards, others, partner.valid() ? "on it" : "not near", m.rounds);
    put(text + "]");
    if (!S.securing || !S.securing->hunt) // during an order they are in the log already
        note_guards(my_ped, partner, true);
}
