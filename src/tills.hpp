// Money from tills without a hand on anyone. Whoever stands at a till is told to empty it and does so themselves, the way the game's own
// scripts have cashiers do it (_STUFF_ROBBERY_ITEM_FOR_PED for the cashier, mode 1, e2da123d f_c871), and your partner collects what comes
// out. What others got out of a till, for you or by themselves, is collected too, after everything else.
constexpr double TILL_ROUND = 3, TELLER_TIME = 25, GRAB_FROM = 1.5, ONE_PILE = 0.7, BAG_WAIT = 1; // metres, seconds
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
    std::erase_if(S.loose, [](const State::Loose& l) { return !exists(l.what); });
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
    for (const Handle& h : around) { // the bundles are known by their model: whenever one lies there it counts, also long after
        const u32 model = static_cast<u32>(call("ENTITY::GET_ENTITY_MODEL", "h->u32", {h}).i());
        const auto bundle = std::find_if(std::begin(BUNDLES), std::end(BUNDLES), [&](const auto& one) { return one.first == model; });
        if (bundle == std::end(BUNDLES) || call("ENTITY::IS_ENTITY_ATTACHED", "h->b", {h}).yes() || std::any_of(S.loose.begin(), S.loose.end(), [&](const State::Loose& l) { return l.what == h; }))
            continue;
        const u32 item = static_cast<u32>(call("ENTITY::_GET_OBJECT_ITEM_HASH", "h->i32", {h}).i());
        S.loose.push_back({site, till, h, bundle->second, item != 0 && size_of(item) != 0 ? item : MARKED_BILLS[0], false});
        say(fmt("tills: a bundle of %d at till %d, item %08X", bundle->second, till, item));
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
        const bool money = bundle != std::end(BUNDLES) || marked || cash > 0 || size > 0;
        static std::set<u32> told; // each kind once
        if (told.insert(model).second && (money || told.size() < 60))
            say(fmt("tills: new at till %d, model %08X, item %08X of size %d, money %d, attached %s: %s", till, model, item, size, cash, tf(held), money ? "money" : "not money"));
        if (!money)
            continue;
        if (held) { // in someone's hands still: looked at again
            t.around.erase(who_is(h));
            continue;
        }
        if (std::any_of(S.loose.begin(), S.loose.end(), [&](const State::Loose& l) { return l.what == h; })) // next to two tills
            continue;
        if (size == 0)
            item = MARKED_BILLS[0];
        S.loose.push_back({site, till, h, bundle != std::end(BUNDLES) ? bundle->second : std::max(cash, 0), item, false});
    }
}

static bool loose_here(u32 site)
{
    return std::any_of(S.loose.begin(), S.loose.end(), [&](const State::Loose& l) { return l.site == site && !l.given_up && exists(l.what); });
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
    for (int i = 0; i < 24; i++) {
        const double out = i % 2 ? 1.05 : 0.75, turn = i / 2 * 0.5235987756;
        const float x = static_cast<float>(at[0] + std::cos(turn) * out), y = static_cast<float>(at[1] + std::sin(turn) * out);
        const auto floor = floor_under(partner, x, y, floor_z + 0.5F, 1);
        if (!floor || std::fabs(*floor - floor_z) > 0.35F)
            continue;
        const float up = *floor + 1.35F;
        if (const auto hit = ray(partner, {x, y, up, 0}, {at[0], at[1], up, 0}); hit && flat(hit->at, at) > 0.3)
            continue;
        const Spot3 to = {x, y, *floor, 0};
        if (std::any_of(people.begin(), people.end(), [&](const Spot3& p) { return flat(p, to) < 0.55; }))
            continue;
        const double way = flat(from, to) + (ray(partner, {from[0], from[1], from[2] + 0.2F, 0}, {x, y, *floor + 1.2F, 0}) ? 8 : 0);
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
    if (r.collecting) {
        const auto one = std::find_if(S.loose.begin(), S.loose.end(), [&](const State::Loose& l) { return l.what == *r.collecting; });
        const double since = S.clock - r.collect_from;
        if (r.grab_from != NEVER) {
            r.doing = "taking the money";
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
            if (exists(*r.collecting))
                take_money(partner, place_of(*r.collecting));
            return done();
        }
        if (one == S.loose.end() || !exists(one->what)) {
            say(fmt("tills: that bundle is gone, you are %.1f m from your partner", apart(player_ped(), partner)));
            return done();
        }
        r.doing = fmt("going to the money at till %d, %d bundles lie there", one->till, static_cast<int>(std::count_if(S.loose.begin(), S.loose.end(), [&](const State::Loose& l) { return l.site == r.site && !l.given_up; })));
        const Spot3 from = place_of(partner), at = place_of(one->what);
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
                if (exists(l.what) && flat(place_of(l.what), at) < 1.5)
                    l.given_up = true;
            return done();
        }
        r.in_reach = !reach ? NEVER : r.in_reach == NEVER ? S.clock : r.in_reach;
        // The game's task takes a bag out as well. The money doesn't wait for that, only the last of it: without a bag it would be lost.
        const bool last = !being_emptied(r.site) && std::count_if(S.loose.begin(), S.loose.end(), [&](const State::Loose& l) { return l.site == r.site && !l.given_up; }) <= 3;
        const bool bag = on_back(partner);
        if (reach && !bag && !robs_now(partner) && r.bag_asks < 6 && S.clock - r.asked_bag > 1.5) {
            r.bag_asks++, r.asked_bag = S.clock;
            say(fmt("tills: no bag on their back, asked for one (%d)", r.bag_asks));
            call("TASK::_STUFF_ROBBERY_ITEM_FOR_PED", "h,i32,u32,i32,i32,h,h,u32,f32,b->", {partner, 2, r.site, TILL, one->till, one->what, Handle{}, 0u, pace(), false});
        }
        if (reach && (bag || S.clock - r.in_reach > (last ? 8 : BAG_WAIT))) {
            if (!robs_now(partner))
                call("TASK::CLEAR_PED_TASKS", "h,b,b->", {partner, true, false}), turn_to(partner, at);
            r.grab_from = S.clock, r.grab_plays = false;
            return true;
        }
        if (since > 22) {
            say(fmt("tills: no way to the money, %.1f m short", way));
            for (State::Loose& l : S.loose)
                if (exists(l.what) && flat(place_of(l.what), at) < 1)
                    l.given_up = true;
            return done();
        }
        if (!reach && S.clock >= r.walk_money && (bag || !robs_now(partner) || since > 2)) { // or a bag is just coming out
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
    const State::Loose* best = nullptr;
    for (const State::Loose& l : S.loose)
        if (l.site == r.site && !l.given_up && exists(l.what) && !call("ENTITY::IS_ENTITY_ATTACHED", "h->b", {l.what}).yes() && (!best || apart(partner, l.what) < apart(partner, best->what)))
            best = &l;
    if (!best)
        return false;
    r.collecting = best->what, r.collect_from = S.clock, r.walk_money = 0, r.grab_from = r.in_reach = NEVER, r.bag_asks = 0;
    for (const u32 dictionary : dictionaries_of(AT_RECORDER.sets[0]))
        call("STREAMING::REQUEST_ANIM_DICT", "u32->", {dictionary});
    say(fmt("tills: to the money at till %d, %.1f m away, item %08X", best->till, apart(partner, best->what), best->item));
    return true;
}

static bool money_lies(u32 site)
{
    return std::any_of(S.loose.begin(), S.loose.end(), [&](const State::Loose& l) { return l.site == site && !l.given_up && exists(l.what) && !call("ENTITY::IS_ENTITY_ATTACHED", "h->b", {l.what}).yes(); });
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
        const auto who = at_the_till(my_ped, partner, r.site, till);
        if (!who || is_police(*who) || (is_guard(*who) && !gave_up(*who)))
            continue;
        const int left = left_in(r.site, till);
        auto& told = r.tellers.try_emplace(till.second, Robbing::Told{*who, 0, S.clock}).first->second;
        if (told.who != *who)
            told = Robbing::Told{*who, 0, S.clock};
        if (left != told.left)
            told.left = left, told.since = S.clock, told.next = std::max(told.next, S.clock + 6);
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
    if (best && flat(from, *best) > 2 && call("ENTITY::GET_ENTITY_SPEED", "h->f32", {partner}).f() < 0.3)
        if (const auto stand = stand_for(partner, *best))
            walk_to(partner, *stand);
}
