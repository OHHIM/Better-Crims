// Money from tills without a hand on anyone. Whoever stands at a till is told to empty it and does so themselves, the way the game's own
// scripts have cashiers do it (_STUFF_ROBBERY_ITEM_FOR_PED for the cashier, mode 1, e2da123d f_c871), and your partner collects what comes
// out. What others got out of a till, for you or by themselves, is collected too, after everything else.
constexpr double TILL_ROUND = 3, TELLER_TIME = 25, GRAB_FROM = 1.65, ONE_PILE = 0.7, BAG_WAIT = 1, BAG_TIME = 2.5; // metres, seconds
// The bundles the tellers of a bank put down: seen in game, of a till with 18000 two of 5000 and then four of 2000.
constexpr std::pair<u32, int> BUNDLES[] = {{0x171950A2, 5000}, {0x30122F21, 2000}};
constexpr u32 MARKED_BILLS[] = {0x38AA25DF, 0x0E75D177, 0x20B875FC, 0x4D394EFD, 0xFAEF2A6A}; // the first is what the game's scripts give when they give one
constexpr u32 EMPTIES[] = {141924578, 1406223089}; // how a cashier does it, in the game's scripts

static Spot3 till_place(u32 site, int till)
{
    Spot3 at{};
    fixture_place(site, {TILL, till}, at);
    return at;
}
static bool on_back(Handle partner) { return exists(call("ENTITY::_GET_ENTITY_ATTACHED_AT_SLOT", "h,u32->h", {partner, DUFFLE_BACK}).h()); }
static u64 who_is(const Handle& h) { return h.lo ^ h.hi; }

// The tills of the store you are at: what was in them, and which things lie around. When one gets emptier and it isn't your partner who
// does it, a thing that is new there is the money.
static bool loose_alive(const State::Loose& l)
{
    return !l.given_up && (exists(l.what) || (l.seen > 0 && S.clock - l.seen <= 2.5));
}
static State::Loose* find_loose(u32 site, Handle h, const Spot3& pos, int worth)
{
    for (State::Loose& l : S.loose)
        if (l.what == h)
            return &l;
    // Only reuse an entry whose ambient handle expired on an earlier tick (l.seen < S.clock), never merging stacked bundles.
    for (State::Loose& l : S.loose)
        if (l.site == site && !l.given_up && !exists(l.what) && l.seen < S.clock && l.worth == worth && flat(l.at, pos) < 0.01 && std::fabs(l.at[2] - pos[2]) < 0.005)
            return &l;
    return nullptr;
}
static void refresh_loose(State::Loose& l, Handle h, const Spot3& pos)
{
    if (S.robbing && S.robbing->collecting && *S.robbing->collecting == l.what)
        *S.robbing->collecting = h;
    l.what = h, l.at = pos, l.seen = S.clock;
}

static int nearest_till(u32 site, int many, const Spot3& pos, int fallback)
{
    int best = fallback;
    double least = 1e9;
    for (int i = 0; i < many; i++) {
        const double d = flat(till_place(site, i), pos);
        if (d < least)
            least = d, best = i;
    }
    return best;
}

static bool being_emptied(u32 site);
static void sync_tills()
{
    S.part = "tills";
    if (S.broken["tills"] || !S.on["rob"] || host::mission() || in_cutscene() || swapping())
        return;
    static double next = 0;
    if (S.clock < next && next < S.clock + 1)
        return;
    next = S.clock + (S.robbing ? 0.15 : 0.5); // one till at a time
    const Handle my_ped = player_ped();
    if (!alive(my_ped) || in_vehicle(my_ped))
        return;
    const u32 site = S.robbing ? S.robbing->site : store_here(my_ped);
    if (site != S.till_site)
        S.till_site = site, S.tills.clear(), S.till_turn = 0, S.loose.clear();
    std::erase_if(S.loose, [](const State::Loose& l) { return !exists(l.what) && (l.given_up || S.clock - l.seen > 2.5); });
    if (site == 0)
        return;
    const int many = std::min(call("SCRIPT::_GET_ENTITY_FIXTURE_TYPE_COUNT", "u32,i32->i32", {site, TILL}).i(), 16);
    if (many == 0)
        return;
    const int till = S.till_turn++ % many;
    State::Till& t = S.tills[till];
    const int left = left_in(site, {TILL, till});
    const bool ours = S.robbing && S.robbing->now && *S.robbing->now == Thing{TILL, till};
    std::vector<Handle> around = props_near(till_place(site, till), TILL_ROUND);
    std::erase_if(around, [](const Handle& h) { return !exists(h); }); // what was taken is still found for a moment, and was noted again each time (seen in game)
    if (t.left < 0)
        t.left = t.full = left;
    if (left < t.left && !ours)
        t.fell = S.clock, say(fmt("tills: till %d: %d left, was %d, somebody empties it", till, left, t.left));
    t.left = left;
    if (S.robbing && S.clock - S.robbing->hands < HANDS) // what lies there is what your partner is putting in their bag
        return;
    for (const Handle& h : around) { // the bundles are known by their model: whenever one lies there it counts, also long after
        const u32 model = static_cast<u32>(call("ENTITY::GET_ENTITY_MODEL", "h->u32", {h}).i());
        const auto bundle = std::find_if(std::begin(BUNDLES), std::end(BUNDLES), [&](const auto& one) { return one.first == model; });
        if (bundle == std::end(BUNDLES) || call("ENTITY::IS_ENTITY_ATTACHED", "h->b", {h}).yes())
            continue;
        const Spot3 pos = place_of(h);
        if (State::Loose* known = find_loose(site, h, pos, bundle->second)) {
            refresh_loose(*known, h, pos);
            continue;
        }
        const u32 item = static_cast<u32>(call("ENTITY::_GET_OBJECT_ITEM_HASH", "h->i32", {h}).i());
        const int owner = nearest_till(site, many, pos, till);
        S.loose.push_back({site, owner, h, bundle->second, item != 0 && size_of(item) != 0 ? item : MARKED_BILLS[0], false, pos, S.clock});
        say(fmt("tills: a bundle of %d at till %d, item %08X", bundle->second, owner, item));
    }
    if (S.clock - t.fell > 8 || ours) { // nothing going on: this is how it looks here
        t.around.clear();
        for (const Handle& h : around)
            t.around.insert(who_is(h));
        return;
    }
    for (const Handle& h : around) {
        if (!t.around.insert(who_is(h)).second)
            continue;
        const u32 model = static_cast<u32>(call("ENTITY::GET_ENTITY_MODEL", "h->u32", {h}).i());
        u32 item = static_cast<u32>(call("ENTITY::_GET_OBJECT_ITEM_HASH", "h->i32", {h}).i());
        const int cash = call("ENTITY::_GET_LEFTOVER_LOOT_CASH_AMOUNT", "h->i32", {h}).i();
        const bool held = call("ENTITY::IS_ENTITY_ATTACHED", "h->b", {h}).yes();
        const auto bundle = std::find_if(std::begin(BUNDLES), std::end(BUNDLES), [&](const auto& one) { return one.first == model; });
        const bool marked = std::find(std::begin(MARKED_BILLS), std::end(MARKED_BILLS), item) != std::end(MARKED_BILLS);
        const int size = item != 0 ? size_of(item) : 0;
        const bool money = bundle != std::end(BUNDLES) || marked || cash > 0; // not anything with a size: jewellery next to a till has one too (seen in game)
        static std::set<u32> told; // each kind once
        if (told.insert(model).second && (money || told.size() < 60))
            say(fmt("tills: new at till %d, model %08X, item %08X of size %d, money %d, attached %s: %s", till, model, item, size, cash, tf(held), money ? "money" : "not money"));
        if (!money)
            continue;
        if (held) { // in someone's hands still: looked at again
            t.around.erase(who_is(h));
            continue;
        }
        const Spot3 pos = place_of(h);
        const int worth = bundle != std::end(BUNDLES) ? bundle->second : std::max(cash, 0);
        if (State::Loose* known = find_loose(site, h, pos, worth)) { // next to two tills, or fresh handle for same bundle
            refresh_loose(*known, h, pos);
            continue;
        }
        if (size == 0)
            item = MARKED_BILLS[0];
        S.loose.push_back({site, nearest_till(site, many, pos, till), h, worth, item, false, pos, S.clock});
    }
}

static bool loose_here(u32 site)
{
    return std::any_of(S.loose.begin(), S.loose.end(), [&](const State::Loose& l) { return l.site == site && loose_alive(l); });
}

// How many more fit in the bag on their back, with what still has to go into it. Without a bag: as if it were an empty one.
static int room_for(Handle partner)
{
    const Robbing& r = *S.robbing;
    int fill = 0;
    for (const Bag& b : bags_of(partner, true))
        if (filling(b))
            fill = b.fill;
    for (const u32 item : r.owed)
        fill += size_of(item);
    const int one = std::max(size_of(MARKED_BILLS[1]), 1);
    return fill >= FULL ? 0 : (FULL - fill + one - 1) / one;
}

// Can they reach it from where they are? Over the counter, or straight at it. A wall or a shutter that came down is in between otherwise.
static bool in_the_open(Handle partner, const Spot3& at)
{
    const Spot3 from = place_of(partner);
    for (const auto& [up, to] : {std::pair{0.35F, from[2] + 0.35F}, std::pair{0.6F, at[2] + 0.15F}})
        if (const auto hit = ray(partner, {from[0], from[1], from[2] + up, 0}, {at[0], at[1], to, 0}); !hit || flat(hit->at, at) < 0.3)
            return true;
    return false;
}

// One grab: the bundle they are at and those next to it, three of them, or now and then two. The game doesn't note down what a character it
// plays takes, so it is put in their bag here, as for the cases.
static void take_money(Handle partner, const Spot3& at)
{
    Robbing& r = *S.robbing;
    // Ambient cash bundle handles from props_near expire between frames; refresh live handles right before deleting.
    for (const Handle& h : props_near(at, ONE_PILE))
        if (exists(h) && !call("ENTITY::IS_ENTITY_ATTACHED", "h->b", {h}).yes()) {
            const u32 model = static_cast<u32>(call("ENTITY::GET_ENTITY_MODEL", "h->u32", {h}).i());
            const auto bundle = std::find_if(std::begin(BUNDLES), std::end(BUNDLES), [&](const auto& one) { return one.first == model; });
            const int worth = bundle != std::end(BUNDLES) ? bundle->second : std::max(call("ENTITY::_GET_LEFTOVER_LOOT_CASH_AMOUNT", "h->i32", {h}).i(), 0);
            if (State::Loose* known = find_loose(r.site, h, place_of(h), worth))
                refresh_loose(*known, h, place_of(h));
        }
    static std::mt19937 dice{std::random_device{}()};
    const int hand = std::uniform_int_distribution<int>(1, 4)(dice) == 1 ? 2 : 3, room = room_for(partner);
    std::vector<std::pair<double, State::Loose*>> near;
    for (State::Loose& l : S.loose) {
        if (l.site != r.site || l.given_up || !exists(l.what) || call("ENTITY::IS_ENTITY_ATTACHED", "h->b", {l.what}).yes())
            continue;
        const Spot3 there = place_of(l.what);
        if (const double off = flat(at, there); off < ONE_PILE && std::fabs(there[2] - at[2]) < 0.6)
            near.push_back({off, &l});
    }
    std::sort(near.begin(), near.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    int many = 0, worth = 0;
    for (const auto& [off, l] : near) {
        if (many >= std::min(hand, room))
            break;
        many++, worth += l->worth, r.owed.push_back(l->item);
        call("ENTITY::SET_ENTITY_AS_MISSION_ENTITY", "h,b,b->", {l->what, true, true});
        Buf<16> what;
        std::memcpy(what.d, static_cast<const void*>(&l->what), 16);
        call("ENTITY::DELETE_ENTITY", "buf->", {what});
        l->given_up = true;
    }
    r.bundles += many, r.told_money = r.told_money || many > 0;
    r.money_taken += worth, r.emptied += many > 0 ? 1 : 0;
    say(fmt("tills: %d of %d bundles taken in one grab, %d in all, waiting for a bag: %d, on them: %s", many, static_cast<int>(near.size()), worth, static_cast<int>(r.owed.size()), on_them(partner).c_str()));
}

// Where to stand for something on a counter: on the floor they are on, within reach, with nothing in between, nobody there, and as near to
// them as can be. The game's own task ended at once and left them standing, and its ways end at the wrong side of a counter (seen in game).
static std::optional<Spot3> stand_for(Handle partner, const Spot3& at)
{
    const Spot3 from = place_of(partner);
    const float floor_z = from[2] - 1;
    std::vector<Spot3> people;
    for (const Handle& someone : things_near(partner, std::min(flat(from, at) + 2, 25.0), 1))
        if (someone != partner)
            if (const Spot3 p = place_of(someone); flat(p, at) < 2)
                people.push_back(p);
    std::optional<Spot3> best;
    double least = 0;
    for (int i = 0; i < 36; i++) {
        const double out = 0.75 + (i % 3) * 0.40, turn = (i / 3) * 0.5235987756;
        const float x = static_cast<float>(at[0] + std::cos(turn) * out), y = static_cast<float>(at[1] + std::sin(turn) * out);
        const auto floor = floor_under(partner, x, y, floor_z + 0.5F, 1);
        if (!floor || std::fabs(*floor - floor_z) > 0.35F)
            continue;
        const float up = *floor + 1.35F;
        if (const auto hit = ray(partner, {x, y, up, 0}, {at[0], at[1], at[2] + 0.15F, 0}); hit && flat(hit->at, at) > 0.3)
            continue;
        const Spot3 to = {x, y, *floor, 0};
        if (std::any_of(people.begin(), people.end(), [&](const Spot3& p) { return flat(p, to) < 0.55; }))
            continue;
        // Waist-height ray catches counters that a chest-height ray passes over, so the front side wins when quickest.
        const bool blocked = ray(partner, {from[0], from[1], from[2] + 0.2F, 0}, {x, y, *floor + 1.2F, 0}) || ray(partner, {from[0], from[1], from[2] - 0.55F, 0}, {x, y, *floor + 0.45F, 0});
        const double way = flat(from, to) + (blocked ? 12 : 0);
        if (!best || way < least)
            best = to, least = way;
    }
    return best;
}
// Straight there when nothing solid is in the way: then nobody makes them go around. Else along the game's way.
static void walk_to(Handle partner, const Spot3& to)
{
    const Spot3 from = place_of(partner);
    const bool open = flat(from, to) < 12 && std::fabs(from[2] - 1 - to[2]) < 0.4 && !ray(partner, {from[0], from[1], from[2] + 0.4F, 0}, {to[0], to[1], to[2] + 1.4F, 0}) && !ray(partner, {from[0], from[1], from[2] - 0.55F, 0}, {to[0], to[1], to[2] + 0.45F, 0});
    if (open)
        walk_straight(partner, to, S.robbing->rush);
    else
        follow_route(partner, to);
}

// They walk to what lies there. The game's own task is only asked for the bag it takes out.
// True while that goes on.
static bool collect_loose(Handle partner)
{
    Robbing& r = *S.robbing;
    const auto done = [&] {
        r.collecting.reset(), r.grab_from = r.in_reach = r.walled = NEVER, r.next = 0;
        if (on_back(partner) || !robs_now(partner)) // or they are just taking a bag out
            call("TASK::CLEAR_PED_TASKS", "h,b,b->", {partner, true, false});
        return true;
    };
    // Asked for a bag, the game may walk them off, around the counter to the till. That goes on until the bag is out, but never past the end of
    // the counter: that is when it stands between them and where they were asked.
    const auto mind_asking = [&](const Spot3& from, double way, bool reach) {
        if (r.asked_bag <= 0 || !robs_now(partner))
            return;
        const bool bag = on_back(partner);
        const double asked = S.clock - r.asked_bag;
        const bool around = std::hypot(from[0] - r.asked_from[0], from[1] - r.asked_from[1]) > 0.3 && ray(partner, {r.asked_from[0], r.asked_from[1], r.asked_from[2] - 0.55F, 0}, {from[0], from[1], from[2] - 0.55F, 0}).has_value();
        if (!around && (reach || (!bag && asked < BAG_TIME)))
            return;
        say(fmt("tills: asking for the bag stopped after %.1f s, %.1f m from the money: %s", asked, way, bag ? "it is out" : around ? "they were going around the counter" : "it didn't come"));
        call("TASK::CLEAR_PED_TASKS", "h,b,b->", {partner, true, false});
        r.walk_money = 0;
    };
    if (r.collecting) {
        const auto one = std::find_if(S.loose.begin(), S.loose.end(), [&](const State::Loose& l) { return l.what == *r.collecting; });
        const double since = S.clock - r.collect_from;
        if (r.grab_from != NEVER) {
            r.doing = "taking the money";
            if (one != S.loose.end() && robs_now(partner)) {
                const Spot3 from = place_of(partner);
                if (const double way = flat(from, exists(one->what) ? place_of(one->what) : one->at); way > GRAB_FROM) { // walked off meanwhile: not from there
                    r.grab_from = r.in_reach = NEVER;
                    mind_asking(from, way, false);
                    return true;
                }
            }
            if (!r.grab_plays && S.clock - r.grab_from > 0.3) {
                r.grab_plays = true;
                if (!robs_now(partner)) // or the game has them reach for it already
                    for (const u32 dictionary : dictionaries_of(AT_RECORDER.sets[0]))
                        if (call("STREAMING::HAS_ANIM_DICT_LOADED", "u32->b", {dictionary}).yes()) {
                            play_clip(partner, dictionary, AT_RECORDER);
                            break;
                        }
            }
            if (S.clock - r.grab_from < (r.rush ? 0.8 : 1.1))
                return true;
            if (one != S.loose.end())
                take_money(partner, exists(one->what) ? place_of(one->what) : one->at);
            return done();
        }
        if (one == S.loose.end() || !loose_alive(*one)) {
            say(fmt("tills: that bundle is gone, you are %.1f m from your partner", apart(player_ped(), partner)));
            return done();
        }
        r.doing = fmt("going to the money at till %d, %d bundles lie there", one->till, static_cast<int>(std::count_if(S.loose.begin(), S.loose.end(), [&](const State::Loose& l) { return l.site == r.site && !l.given_up; })));
        const Spot3 from = place_of(partner), at = exists(one->what) ? place_of(one->what) : one->at;
        const double way = flat(from, at);
        const bool close = way < GRAB_FROM && std::fabs(at[2] - from[2]) < 1.6, reach = close && in_the_open(partner, at);
        r.walled = !close || reach ? NEVER : r.walled == NEVER ? S.clock : r.walled;
        if (r.walled != NEVER) { // around it, when there is a way
            r.doing = "the money is behind a wall";
            if (S.clock >= r.walk_money)
                r.walk_money = S.clock + 2.5, follow_route(partner, at);
            if (S.clock - r.walled < 6)
                return true;
            say(fmt("tills: the money at till %d is behind something and there is no way around, left there", one->till));
            for (State::Loose& l : S.loose)
                if (loose_alive(l) && flat(exists(l.what) ? place_of(l.what) : l.at, at) < 1.5)
                    l.given_up = true;
            return done();
        }
        r.in_reach = !reach ? NEVER : r.in_reach == NEVER ? S.clock : r.in_reach;
        // The game's task takes a bag out as well, 1.4 to 1.6 s after it was asked for (seen in game). The money doesn't wait for that, only
        // the last of it: without a bag it would be lost.
        const bool last = !being_emptied(r.site) && std::count_if(S.loose.begin(), S.loose.end(), [&](const State::Loose& l) { return l.site == r.site && !l.given_up; }) <= 3;
        const bool bag = on_back(partner);
        if (reach && !bag && !robs_now(partner) && r.bag_asks < (last ? 6 : 2) && S.clock - r.asked_bag > 1.5) {
            if (!exists(one->what))
                for (const Handle& h : props_near(at, ONE_PILE))
                    if (exists(h) && flat(place_of(h), at) < 0.02) {
                        refresh_loose(*one, h, place_of(h));
                        break;
                    }
            if (exists(one->what)) {
                r.bag_asks++, r.asked_bag = S.clock, r.asked_from = from;
                say(fmt("tills: no bag on their back, asked for one (%d)", r.bag_asks));
                call("TASK::_STUFF_ROBBERY_ITEM_FOR_PED", "h,i32,u32,i32,i32,h,h,u32,f32,b->", {partner, 2, r.site, TILL, one->till, one->what, Handle{}, 0u, pace(), false});
            }
        }
        mind_asking(from, way, reach);
        if (reach && (bag || S.clock - r.in_reach > (last && r.bag_asks < 6 ? 8 : BAG_WAIT))) {
            if (bag || !robs_now(partner)) // a bag that is just coming out isn't stopped
                call("TASK::CLEAR_PED_TASKS", "h,b,b->", {partner, true, false}), turn_to(partner, at);
            r.grab_from = S.clock, r.grab_plays = false;
            return true;
        }
        if (since > 22) {
            say(fmt("tills: no way to the money, %.1f m short", way));
            for (State::Loose& l : S.loose)
                if (loose_alive(l) && flat(exists(l.what) ? place_of(l.what) : l.at, at) < 1)
                    l.given_up = true;
            return done();
        }
        if (!reach && S.clock >= r.walk_money && (bag || !robs_now(partner) || (since > 2 && S.clock - r.asked_bag > BAG_TIME))) { // or a bag is just coming out
            const bool stands = call("ENTITY::GET_ENTITY_SPEED", "h->f32", {partner}).f() < 0.3;
            if (stands || r.walk_money == 0) {
                r.stand_at = stand_for(partner, at);
                if (r.stand_at)
                    walk_to(partner, *r.stand_at);
                else
                    follow_route(partner, at);
                say(fmt("tills: %s, %.1f m to walk", r.stand_at ? "a place to stand at the money" : "no place to stand found, the game's way there", flat(from, r.stand_at ? *r.stand_at : at)));
            }
            r.walk_money = S.clock + 1;
        }
        return true;
    }
    if (on_back(partner) && loose_here(r.site) && room_for(partner) == 0) { // no more fits: it is handed over first, and the rest goes into the next one
        r.doing = "no more fits in their bag, the rest of the money waits";
        return true;
    }
    const auto till_pouring = [&](int till) {
        if (left_in(r.site, {TILL, till}) <= 0 || r.skipped.count({TILL, till}))
            return false;
        const auto it = r.tellers.find(till);
        if (it == r.tellers.end() || !alive(it->second.who) || is_down(it->second.who))
            return false;
        const auto st = S.tills.find(till);
        const bool dropped = st != S.tills.end() && S.clock - st->second.fell < 3;
        return dropped || S.clock - it->second.since < 3;
    };
    const State::Loose* best = nullptr;
    int best_rank = 3; // 0: finish current pile, 1: completed full pile, 2: stalled/partial pile
    double best_dist = 0;
    const Spot3 p_at = place_of(partner);
    for (const State::Loose& l : S.loose) {
        if (l.site != r.site || !loose_alive(l) || (exists(l.what) && call("ENTITY::IS_ENTITY_ATTACHED", "h->b", {l.what}).yes()))
            continue;
        const bool same = l.till == r.last_till;
        const bool pouring = till_pouring(l.till);
        if (!same && pouring)
            continue; // wait for the teller to finish a full pile instead of grabbing 1 bundle and bouncing around
        const int rank = same ? 0 : left_in(r.site, {TILL, l.till}) <= 0 ? 1 : 2;
        const Spot3 pos = exists(l.what) ? place_of(l.what) : l.at;
        const double dist = flat(p_at, pos);
        if (!best || rank < best_rank || (rank == best_rank && dist < best_dist))
            best = &l, best_rank = rank, best_dist = dist;
    }
    if (!best) {
        r.last_till = -1;
        return false;
    }
    r.last_till = best->till;
    r.collecting = best->what, r.collect_from = S.clock, r.walk_money = 0, r.grab_from = r.in_reach = NEVER, r.bag_asks = 0;
    for (const u32 dictionary : dictionaries_of(AT_RECORDER.sets[0]))
        call("STREAMING::REQUEST_ANIM_DICT", "u32->", {dictionary});
    say(fmt("tills: to the money at till %d, %.1f m away, item %08X", best->till, best_dist, best->item));
    return true;
}

static bool money_lies(u32 site)
{
    return std::any_of(S.loose.begin(), S.loose.end(), [&](const State::Loose& l) { return l.site == site && loose_alive(l) && (!exists(l.what) || !call("ENTITY::IS_ENTITY_ATTACHED", "h->b", {l.what}).yes()); });
}

// Everyone at a till with something in it is told to empty it, all at once and as soon as the robbery begins, the way the game's scripts have
// cashiers do it. They need not be aimed at for it, and they go on while your partner collects. Also a guard who gave up, no other one.
static void tell_tellers(Handle my_ped, Handle partner)
{
    Robbing& r = *S.robbing;
    if (S.clock < r.next_tellers)
        return;
    r.next_tellers = S.clock + 0.1;
    std::vector<Thing> tills = things_left(r.site);
    std::erase_if(tills, [&](const Thing& one) { return one.first != TILL || r.skipped.count(one); });
    if (tills.empty())
        return;
    for (const Thing& till : {tills[static_cast<size_t>(r.till_turn++) % tills.size()]}) { // one a turn: looking for people is slow
        const auto existing = r.tellers.find(till.second);
        const Spot3 t_pos = till_place(r.site, till.second);
        // Keep the same teller while they are still alive at this till so a nearby ped doesn't reset and interrupt them mid-empty.
        std::optional<Handle> who;
        if (existing != r.tellers.end() && alive(existing->second.who) && !is_down(existing->second.who) && flat(place_of(existing->second.who), t_pos) < 3.5)
            who = existing->second.who;
        else
            who = at_the_till(my_ped, partner, r.site, till);
        if (!who || is_police(*who) || (is_guard(*who) && !gave_up(*who)))
            continue;
        const int left = left_in(r.site, till);
        auto& told = r.tellers.try_emplace(till.second, Robbing::Told{*who, 0, S.clock}).first->second;
        if (told.who != *who)
            told = Robbing::Told{*who, 0, S.clock};
        if (left != told.left)
            told.left = left, told.since = S.clock, told.next = std::max(told.next, S.clock + 8);
        if (told.orders == 0)
            told.next = 0;
        if (S.clock - told.since > TELLER_TIME) {
            say(fmt("tills: the one at till %d didn't empty it, %d left in it", till.second, left));
            r.skipped.insert(till);
            continue;
        }
        if (S.clock < told.next)
            continue;
        if (told.orders == 0) {
            call("PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS", "h,b->", {*who, true}); // or they run off
            if (r.tellers.size() == 1 && !speaks(my_ped) && !speaks(partner))
                speak(my_ped, partner, WATCHING, false);
        }
        call("TASK::_STUFF_ROBBERY_ITEM_FOR_PED", "h,i32,u32,i32,i32,h,h,u32,f32,b->", {*who, 1, r.site, TILL, till.second, Handle{}, Handle{}, EMPTIES[told.orders % static_cast<int>(std::size(EMPTIES))], 1.0, false});
        told.orders++, told.next = S.clock + 7;
        say(fmt("tills: the one at till %d is told to empty it, %d in it, time %d%s", till.second, left, told.orders, is_guard(*who) ? ", a guard who gave up" : ""));
    }
}
static double to_a_till(u32 site, const Spot3& at)
{
    double least = 1000;
    const int many = std::min(call("SCRIPT::_GET_ENTITY_FIXTURE_TYPE_COUNT", "u32,i32->i32", {site, TILL}).i(), 16);
    for (int i = 0; i < many; i++)
        least = std::min(least, flat(at, till_place(site, i)));
    return least;
}
// Where somebody who is sent off a till can cower: on the same floor in the same store, in sight of where they are, away from every till,
// from the two of you and from the others. Best with walls around it.
static std::optional<Spot3> place_to_cower(Handle who, Handle my_ped, Handle partner)
{
    const Robbing& r = *S.robbing;
    const Spot3 from = place_of(who), you = place_of(my_ped), them = place_of(partner);
    const float floor_z = from[2] - 1;
    const int inside = call("INTERIOR::GET_INTERIOR_AT_COORDS", "v3->i32", {point(from)}).i();
    std::optional<Spot3> best;
    double most = 0;
    for (int i = 0; i < 48; i++) {
        constexpr double OUT[] = {3, 4.5, 6.5, 9};
        const double out = OUT[i % 4], turn = (i / 4) * 0.5235987756;
        const float x = static_cast<float>(from[0] + std::cos(turn) * out), y = static_cast<float>(from[1] + std::sin(turn) * out);
        const Spot3 there = {x, y, floor_z, 0};
        const double till = to_a_till(r.site, there);
        if (till < 2.5 || flat(there, you) < 1.5 || flat(there, them) < 1.5)
            continue;
        if (std::any_of(r.sent_off.begin(), r.sent_off.end(), [&](const auto& one) { return std::any_of(one.second.places.begin(), one.second.places.end(), [&](const Spot3& p) { return flat(p, there) < 1.2; }); }))
            continue;
        const auto floor = floor_under(who, x, y, floor_z + 0.5F, 1);
        if (!floor || std::fabs(*floor - floor_z) > 0.35F)
            continue;
        if (call("INTERIOR::GET_INTERIOR_AT_COORDS", "v3->i32", {point({x, y, *floor + 1, 0})}).i() != inside)
            continue;
        if (ray(who, {from[0], from[1], from[2] + 0.4F, 0}, {x, y, *floor + 1.4F, 0})) // over a counter is fine, through a wall is not
            continue;
        int walls = 0;
        for (const auto& [a, b] : {std::pair{1.1F, 0.0F}, {0.0F, 1.1F}, {-1.1F, 0.0F}, {0.0F, -1.1F}})
            walls += ray(who, {x, y, *floor + 0.6F, 0}, {x + a, y + b, *floor + 0.6F, 0}) ? 1 : 0;
        const double good = std::min(walls, 2) * 5 + std::min(till, 6.0) - out * 0.3;
        if (!best || good > most)
            best = Spot3{x, y, *floor, 0}, most = good;
    }
    return best;
}
// Whoever got to their place cowers there until the order is over. Also whoever doesn't get there, if they are out of the way.
static void mind_the_sent(Handle partner)
{
    constexpr u32 COWER = 0x836941FB; // the way the game's scripts use most for it
    Robbing& r = *S.robbing;
    for (auto& [key, sent] : r.sent_off) {
        if (sent.places.empty() || !alive(sent.who) || is_down(sent.who))
            continue;
        const Spot3 at = place_of(sent.who);
        const double way = flat(at, sent.places.back());
        if (sent.cowers) {
            if (way > 4 && !sent.strays)
                sent.strays = true, say(fmt("tills: somebody who cowered is %.1f m from their place now", way));
            continue;
        }
        const bool there = way < 1;
        if (!there && (S.clock - sent.from < 8 || to_a_till(r.site, at) < 2))
            continue;
        call("TASK::TASK_COWER", "h,i32,h,u32->", {sent.who, -1, partner, COWER});
        sent.cowers = true;
        if (!there)
            sent.places.back() = at;
        say(fmt("tills: somebody sent off a till cowers now, %s, %.1f m from the nearest till, after %.1f seconds", there ? "at their place" : fmt("%.1f m short of their place", way).c_str(), to_a_till(r.site, at), S.clock - sent.from));
    }
}
// The other way, with a switch: whoever is at a till is sent off it, to cower somewhere in the store, and your partner empties it. No
// guard on their feet, that is another order. Only when there is no place for it they are sent away, with the scripts' usual call.
static void send_off(Handle my_ped, Handle partner)
{
    constexpr int TIMES = 4; // 3 seconds each
    Robbing& r = *S.robbing;
    if (S.clock < r.next_tellers)
        return;
    r.next_tellers = S.clock + 0.1;
    mind_the_sent(partner);
    std::vector<Thing> tills = things_left(r.site);
    std::erase_if(tills, [&](const Thing& one) { return one.first != TILL || r.skipped.count(one); });
    if (tills.empty())
        return;
    const Thing till = tills[static_cast<size_t>(r.till_turn++) % tills.size()]; // one a turn: looking for people is slow
    const auto who = at_the_till(my_ped, partner, r.site, till);
    if (!who || is_police(*who) || (is_guard(*who) && !gave_up(*who)))
        return;
    r.crowded[till.second] = S.clock;
    auto& sent = r.sent_off.try_emplace(who->lo ^ who->hi, Robbing::Sent{*who}).first->second;
    if (S.clock < sent.next)
        return;
    // On their way to their place they can come past the other tills. Told anew at each of them they never got there, and the last of those
    // tills was left alone for good with 21000 in it (seen in game).
    const Spot3 at = place_of(*who);
    const double moved = flat(at, sent.at);
    sent.at = at;
    if (sent.orders > 0 && moved > 0.5 && S.clock - sent.from < 10) {
        sent.next = S.clock + 1;
        say(fmt("tills: the one at till %d is on their way, %.1f m further, %.1f m to go", till.second, moved, sent.places.empty() ? -1.0 : flat(at, sent.places.back())));
        return;
    }
    int& told = sent.told[till.second];
    if (told >= TIMES) { // given up only when no other till is left to empty: they may be gone by then
        sent.next = S.clock + 1;
        if (r.now || std::any_of(tills.begin(), tills.end(), [&](const Thing& one) { return one != till && (!r.crowded.count(one.second) || S.clock - r.crowded[one.second] > 1.5); })) {
            if (told++ == TIMES)
                say(fmt("tills: the one at till %d is still there, told %d times: the others first", till.second, TIMES));
            return;
        }
        say(fmt("tills: the one at till %d won't leave, told %d times: that till is left alone", till.second, TIMES));
        r.skipped.insert(till);
        return;
    }
    told++;
    if (sent.orders == 0) {
        call("PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS", "h,b->", {*who, true}); // or something else takes them off it
        if (r.sent_off.size() == 1 && !speaks(my_ped) && !speaks(partner))
            speak(my_ped, partner, WATCHING, false);
    }
    const auto place = place_to_cower(*who, my_ped, partner);
    if (place)
        sent.places.push_back(*place), follow_route(*who, *place);
    else
        call("TASK::TASK_FLEE_PED", "h,h,i32,i32->", {*who, partner, 5, 0});
    sent.orders++, sent.next = S.clock + 3, sent.from = S.clock, sent.cowers = sent.strays = false;
    say(fmt("tills: the one at till %d is sent off, time %d, %s", till.second, sent.orders, place ? fmt("to cower %.1f m away, %.1f m from the nearest till", flat(place_of(*who), *place), to_a_till(r.site, *place)).c_str() : "no place to cower in the store: away from here") + (debugging() ? who_is_it(*who) : ""));
}
// To a place on the floor at the till: the till itself is no place to walk to.
static bool walk_to_till(Handle partner, int till)
{
    const auto stand = stand_for(partner, till_place(S.robbing->site, till));
    if (!stand)
        return false;
    say(fmt("tills: a place at till %d, %.1f m to walk", till, flat(place_of(partner), *stand)));
    walk_to(partner, *stand);
    return true;
}
// The order the AI robbers get for a display case, for a till: it takes the money out (seen in game), but leaves the drawer closed. Twice,
// then the one the cashiers get, which puts the bundles on the counter. What brought something is used from then on.
static void empty_till(Handle partner, int till)
{
    Robbing& r = *S.robbing;
    r.as_teller = r.own_way ? *r.own_way : r.tries >= 2 || r.visits[{TILL, till}] == 1;
    r.till_words = fmt("Till %d: asked %s, try %d", till, r.as_teller ? "as a cashier" : "as a robber", r.tries + 1);
    say(fmt("tills: your partner is told to empty till %d %s, %d in it", till, r.as_teller ? "as a cashier" : "as a robber", r.left));
    call("TASK::_STUFF_ROBBERY_ITEM_FOR_PED", "h,i32,u32,i32,i32,h,h,u32,f32,b->", {partner, r.as_teller ? 1 : 2, r.site, TILL, till, Handle{}, Handle{}, r.as_teller ? EMPTIES[0] : 0u, r.as_teller ? 1.0 : pace(), false});
}
// A closed till (0) is open (1) after this event, or empty (2) when nothing is left in it (0x1247DD0). The game's scripts send it for a till.
// Once they are at it, before the first bundle.
static void open_till(Handle partner, int till)
{
    constexpr u32 OPENS = 0x53D142F1;
    Robbing& r = *S.robbing;
    const double way = flat(place_of(partner), till_place(r.site, till));
    if (r.opened.count(till) || (r.grab == 0 && way > 1.1))
        return;
    r.opened.insert(till);
    call("SCRIPT::_TRIGGER_ROBBERY_ITEM_EVENT", "u32,i32,i32,h,u32->", {r.site, TILL, till, partner, OPENS});
    say(fmt("tills: the drawer of till %d is told to open, your partner is %.1f m from it, %s", till, way, r.grab ? "a grab has begun" : "before the first grab"));
}
static void came_out(int till, int many)
{
    Robbing& r = *S.robbing;
    r.own_way = r.as_teller;
    if (!r.as_teller) // or it looks as if somebody else empties it
        S.tills[till].left = r.left - many;
    const auto lies = std::count_if(S.loose.begin(), S.loose.end(), [&](const State::Loose& l) { return l.site == r.site && l.till == till; });
    const std::string hand = r.grabbing.empty() || r.grabbing.front().empty() ? std::string("nothing known") : fmt("%08X", r.grabbing.front().front());
    r.till_words = fmt("Till %d: %d came out %s, in their hand: %s", till, many, r.as_teller ? "as a cashier" : "as a robber", hand.c_str());
    say(fmt("tills: till %d: %d came out %s, in their hand: %s, bundles lying there: %d, their bag: %.1f%%, tasks:%s", till, many, r.as_teller ? "as a cashier" : "as a robber", hand.c_str(), static_cast<int>(lies), percent(r.in_bag), r.way.c_str()));
}
static bool being_emptied(u32 site) // somebody told to is still at it
{
    const Robbing& r = *S.robbing;
    return std::any_of(r.tellers.begin(), r.tellers.end(), [&](const auto& one) { return !r.skipped.count({TILL, one.first}) && alive(one.second.who) && !is_down(one.second.who) && left_in(site, {TILL, one.first}) > 0; });
}
static void let_tellers_go()
{
    for (const auto& [till, told] : S.robbing->tellers)
        if (exists(told.who))
            call("PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS", "h,b->", {told.who, false});
    for (const auto& [key, sent] : S.robbing->sent_off)
        if (exists(sent.who))
            call("PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS", "h,b->", {sent.who, false});
}

// Nothing lies there yet: close to the till that is being emptied, so that they are there when it does.
static void wait_at_till(Handle partner)
{
    Robbing& r = *S.robbing;
    r.doing = "waiting for the next money from the tills";
    if (S.clock < r.next_wait)
        return;
    r.next_wait = S.clock + 1.5;
    std::optional<Spot3> best;
    const Spot3 from = place_of(partner);
    for (const auto& [till, told] : r.tellers)
        if (left_in(r.site, {TILL, till}) > 0 && !r.skipped.count({TILL, till}))
            if (const Spot3 at = till_place(r.site, till); !best || flat(from, at) < flat(from, *best))
                best = at;
    if (best && call("ENTITY::GET_ENTITY_SPEED", "h->f32", {partner}).f() < 0.3) {
        if (flat(from, *best) > 2.2) {
            if (const auto stand = stand_for(partner, *best))
                walk_to(partner, *stand);
        } else {
            turn_to(partner, *best);
        }
    }
}
