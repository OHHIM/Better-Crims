// The page with this mod's orders in your partner's menu: "Crims..." is one row of the menu, and opens a page with the rest.
//
// The game does the same for "Hand over..." (story f_3545bb): it takes the rows of the menu away, waits a tenth of a second and makes
// those of the page (f_310430). The menu stays open for as long as you hold the button. When it closes, the game takes its rows away
// only if they are still there (f_30fb27), so they can be gone by then. The page uses the game's own rows for Triangle, Circle, Cross
// and Square, which are free then. Included by better_crims.cpp.

constexpr double PAGE_AFTER = 0.1;
constexpr u32 QUICKLY = 582975985; // the game says this of a row before it takes it away

// Rows there are now, made from one of these: which one, and its handle.
template <class List> static std::vector<std::pair<u32, int>> prompts_of(const List& kinds)
{
    std::vector<std::pair<u32, int>> list;
    u64 table = 0, object = 0;
    Buf<0x38> t;
    if (image_base() == 0 || !peek(S.image + PROMPTS, &table, 8) || !peek(table, t.d, 0x38))
        return list;
    Buf<256> use;
    for (u32 i = 0; i < 4096; i++) {
        if (i % 64 == 0 && !peek(t.q(0x28) + u64(i) * 4, use.d, 256))
            break;
        const u32 used = use.u(i % 64 * 4);
        u32 is = 0;
        if ((t.u(0x30) & ~used) != 0 || !peek(t.q(0) + u64(i) * t.u(8) + 0x18, &object, 8) || object == 0 || !peek(object + PROMPT_KIND, &is, 4))
            continue;
        if (is != 0x98E6E599 && std::find(std::begin(kinds), std::end(kinds), is) != std::end(kinds)) // never the one with your partner's name
            list.push_back({is, static_cast<int>(i << 8 | (used >> 24 & 0x7F))}); // as the game makes a handle, see prompt_object
    }
    return list;
}
static std::vector<std::pair<u32, int>> menu_prompts() { return prompts_of(MENU_ROWS); }

static bool prompt_there(int prompt) { return prompt > 0 && call("PLAYER::IS_PLAYER_CONTROL_ON", "i32->b", {prompt}).yes(); }
static void take_row(int prompt)
{
    if (!prompt_there(prompt))
        return;
    call("PLAYER::_REQUEST_INTERACTION_PRIORITY", "i32,u32->", {prompt, QUICKLY});
    call("PLAYER::_UNREGISTER_STANDALONE_INTERACTION", "i32->", {prompt});
}
static void take_ours()
{
    for (const auto& [act, row] : S.made)
        if (!row.drawn)
            take_row(row.prompt);
    S.made.clear();
}

static void make_row(int act, u32 kind, const std::string& words, Handle my_ped)
{
    State::Row row{kind, 0, S.clock, true, 0};
    if ((row.prompt = new_prompt(kind, my_ped)) > 0) {
        row.drawn = false;
        dress_prompt(row.prompt, with_key(words.c_str(), static_cast<Act>(act)).c_str());
    }
    S.made[act] = row;
}

static bool is_ours(int prompt)
{
    return prompt == S.drive_prompt || std::any_of(S.made.begin(), S.made.end(), [&](const auto& m) { return !m.second.drawn && m.second.prompt == prompt; });
}

// When a new version of this plugin takes the place of the old one while the menu is open, the rows of the old one stay: on the
// screen, and among the game's (seen in game). So their handles are kept with the program, and the next one takes them away. A row
// for R2 in this menu is always one of ours.
static void keep_rows()
{
    std::string all;
    for (const auto& [act, row] : S.made)
        if (!row.drawn)
            all += std::to_string(row.prompt) + " ";
    if (S.drive_prompt > 0)
        all += std::to_string(S.drive_prompt) + " ";
    if (all != S.kept)
        S.kept = all, host::keep(all);
}
static void sweep_rows()
{
    int many = 0;
    std::stringstream old(S.swept ? std::string() : host::kept());
    S.swept = true;
    for (int prompt; old >> prompt;)
        if (!is_ours(prompt) && prompt_there(prompt))
            take_row(prompt), many++;
    for (const auto& [kind, prompt] : prompts_of(std::array{R2_ROW}))
        if (!is_ours(prompt))
            take_row(prompt), many++;
    if (many != 0)
        say(fmt("crims: %d rows of an older version taken away", many));
}

// A moment after ours was made: does the game show it? If not it is made again, and after a few times drawn.
static void look_after(const char* what, State::Row& row, Handle my_ped, const std::string& words, int act)
{
    if (row.drawn || row.from == NEVER || S.clock - row.from < 0.25)
        return;
    row.from = NEVER;
    const bool shown = !call("PLAYER::_IS_INTERACTION_DISABLED", "i32->b", {row.prompt}).yes() && !call("PLAYER::_IS_INTERACTION_INACTIVE", "i32->b", {row.prompt}).yes();
    u32 reason = 0;
    if (const u64 object = prompt_object(row.prompt); object != 0)
        peek(object + 0x70, &reason, 4);
    const int tries = row.tries + 1;
    status(std::string("crims row ") + what, shown ? "shown by the game" : fmt("not shown, reason %u: %s", reason, tries < 4 ? "made again" : "drawn instead"));
    if (shown)
        return;
    take_row(row.prompt), row.drawn = true;
    if (tries < 4) {
        const u32 kind = row.kind;
        make_row(act, kind, words, my_ped);
        S.made[act].tries = tries;
    }
}

// The controls of the page's rows, switched on for this frame: the game refuses a row whose control is off.
static void page_controls()
{
    static const u32 NAMES[] = {host::joaat("INPUT_SCRIPT_RUP"), host::joaat("INPUT_SCRIPT_RRIGHT"), host::joaat("INPUT_SCRIPT_RDOWN"), host::joaat("INPUT_SCRIPT_RLEFT")};
    for (u32 name : NAMES)
        call("PAD::ENABLE_CONTROL_ACTION", "i32,u32,b->", {0, name, true});
}

static u32 row_for(const std::string& pad) { return pad == "TRIANGLE" ? 0xC11A5A52 : pad == "CIRCLE" ? 0x8EF9F631 : pad == "CROSS" ? 0x0E235304 : 0x2FE1502C; }

static void sync_crims()
{
    S.part = "crims";
    const bool down = is_down(CRIMS), pressed = down && !S.crims_down;
    S.crims_down = down;
    if (S.broken["crims"]) {
        take_ours(), S.crims = false;
        return;
    }
    if (S.menu_opened || !S.swept)
        sweep_rows();
    place_menu();
    if (S.menu_opened)
        take_ours(), S.crims = S.crims_done = false, S.theirs.clear(), S.like = 0, S.like_floats = true, S.next_theirs = 0, S.crims_number = 0;
    if (!S.menu_open) {
        if (!S.made.empty() || S.crims || S.like != 0)
            take_ours(), S.crims = S.crims_done = false, S.like = 0;
    } else if (!S.crims_done && S.clock - S.menu_at >= 0.05) {
        const Handle my_ped = player_ped();
        if (!S.crims && !S.made.count(CRIMS) && !S.rows.empty()) {
            for (const auto& [kind, prompt] : menu_prompts())
                if (prompt != S.drive_prompt)
                    S.theirs.push_back(prompt), S.like = S.like ? S.like : kind;
            place_prompt({R2_ROW});
            place_menu(); // the record can be new, and empty: see below
            make_row(CRIMS, R2_ROW, "CRIMS...", my_ped);
            status("crims", fmt("%d rows of the game's, and Crims", static_cast<int>(S.theirs.size())));
        } else if (S.made.count(CRIMS)) {
            State::Row& row = S.made[CRIMS];
            if (pressed) {
                say("crims: opened, by " + input_from(CRIMS));
                take_ours();
                for (const auto& [kind, prompt] : menu_prompts())
                    take_row(prompt);
                S.drive_prompt = S.drive_prompt > 0 ? 0 : S.drive_prompt;
                S.crims = true, S.crims_from = S.clock;
            } else if (S.clock >= S.next_theirs) {
                S.next_theirs = S.clock + 0.1;
                if (!S.theirs.empty() && std::none_of(S.theirs.begin(), S.theirs.end(), prompt_there)) { // "Hand over...", or an order
                    say("crims: the game opened a page of its own, or you gave an order");
                    take_ours(), S.crims_done = true;
                }
            }
            if (S.made.count(CRIMS) && !row.drawn) {
                give_act(row.prompt, R2_ROW, CRIMS, S.crims_number, R2_NAMES, "crims button");
                place_prompt();
                look_after("Crims", row, my_ped, "CRIMS...", CRIMS);
            }
        } else if (S.crims && S.made.empty()) {
            if (S.clock - S.crims_from >= PAGE_AFTER) {
                std::vector<u32> kinds;
                for (const auto& [act, words] : S.rows)
                    kinds.push_back(row_for(S.pads[act]));
                place_prompt(kinds);
                // The game drops the record of a kind with its own row of that kind, so these can be new, without a place. What the rows
                // hang on is made with the first of them: without a place that is your head, for as long as the page is open.
                place_menu();
                for (const auto& [act, words] : S.rows)
                    make_row(act, row_for(S.pads[act]), words, my_ped);
            }
            if (S.rows.empty())
                S.crims_done = true;
        } else if (S.crims) {
            if (std::any_of(S.made.begin(), S.made.end(), [](const auto& m) { return S.rows.count(m.first) == 0; })) { // given
                take_ours(), S.crims_done = true;
            } else {
                if (S.clock >= S.next_theirs) { // the game can put rows of its own back, or take ours
                    S.next_theirs = S.clock + 0.1;
                    for (const auto& [kind, prompt] : menu_prompts())
                        if (!is_ours(prompt))
                            take_row(prompt), say(fmt("crims: a row of the game's came back, %08X", kind));
                    for (const auto& [act, words] : S.rows)
                        if (!S.made.count(act) || (!S.made[act].drawn && !prompt_there(S.made[act].prompt)))
                            say("crims: " + words + " was gone, made again"), make_row(act, row_for(S.pads[act]), words, my_ped);
                }
                page_controls();
                place_prompt();
                for (const auto& [act, words] : S.rows)
                    if (S.made.count(act))
                        look_after(BINDS[act].name, S.made[act], my_ped, words, act);
            }
        }
    }
    keep_rows();
    // Its button is for the menu now, not for shooting, aiming or looking behind.
    S.keep_crims = S.made.count(CRIMS) != 0 || (S.keep_crims && down);
    if (S.keep_crims) {
        static const u32 HUSH[] = {host::joaat("INPUT_ATTACK"), host::joaat("INPUT_AIM"), host::joaat("INPUT_INTERACT_LOCKON"), host::joaat("INPUT_LOOK_BEHIND")};
        for (int i = 0; i < 4; i++)
            if (uses(CRIMS, i == 0 ? "RT" : i == 3 ? "R3" : "LT"))
                call("PAD::DISABLE_CONTROL_ACTION", "i32,u32,b->", {0, HUSH[i], true});
    }
}
