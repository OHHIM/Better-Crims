// partner_memory.hpp against a pretend game: menu, Meet Up, saves and loads. By kunaiss, from Partner Memory 1.1.2.
#define PM_TEST
#include "../src/partner_memory.hpp"
#include <functional>
#include <sys/mman.h>
#include <vector>
using namespace partner_memory;
struct World {
    bool partner = true, active = false, group = false, mission = false, cutscene = false, dead = false, faded = true, hidden = true, frozen = true, tcar = false, mycar = false, seat = true, ground = true, blocked = false, weak_group = false;
    float px = 0, tx = 9000, ty = 0, tz = 0, pcx = 9000, wall = 99; // a wall at x = px + wall: whoever is put behind it isn't seen
    int moved = 0, resets = 0, steal = 0, pc_updates = 0, pc_claims = 0; bool pc_frozen = false, pc_claimed = false; double load_t = 99; u32 who = 0x072B3FF4;
} W;
u8* img; std::vector<std::string> LOG; std::map<u64, std::string> names; vise_host_api_v1 H; bool want = true; int hooks;
bool logged(const char* t) { for (auto& l : LOG) if (l.find(t) != l.npos) return true; return false; }
template <class V> void put(u8* p, V v) { memcpy(p, &v, sizeof v); }
// the lists as the game has them: {blocks, count, address} per kind, 16 used-bytes and 16 names per block
u8 record[0x200], blocks[8][2][0x90]; int object_;
void list_up(int which, u32 script, u32 reason) { u8* b = blocks[which][1]; for (int i = 0; i < 16; i++) if (b[i] & 0x80) { b[i] = reason >> 25; put(b + 16 + i * 8, script); put(b + 20 + i * 8, reason); u32 c; memcpy(&c, record + 0x18 + which * 16 + 4, 4); put(record + 0x18 + which * 16 + 4, c + 1); return; } }
void hide_lists() { memset(blocks, 0x80, sizeof blocks); for (int w = 0; w < 8; w++) { put(record + 0x18 + w * 16, 2u); put(record + 0x18 + w * 16 + 4, 0u); put(record + 0x18 + w * 16 + 8, &blocks[w][0][0]); } for (int w : {0, 1, 2, 3, 6}) list_up(w, 0x55, 0x268DC584); }
u32 count(int w) { u32 c; memcpy(&c, record + 0x18 + w * 16 + 4, 4); return c; }
void* f_entity(Handle* h) { if (h->a != 2) exit(7); return &object_; }
u8* f_lists(void* o) { if (o != &object_) exit(8); return record; }
void f_strike(u8* lists, int w, u64 name) { if (lists != record + 0x10) exit(9); u8* b = blocks[w][1]; for (int i = 0; i < 16; i++) if (!(b[i] & 0x80) && !memcmp(b + 16 + i * 8, &name, 8)) { b[i] = 0x80; put(record + 0x18 + w * 16 + 4, count(w) - 1); } if (!count(w)) { if (w == 0) W.frozen = false; if (w == 3) W.hidden = false; } }
u8 library[0x2000], focus_row[0x900], menu_row[0x900], focus_prompt[0xC00], menu_prompt[0xC00]; u8* row_list[2] = {menu_row, focus_row};
void f_block(u8* l, u32 kind) { if (l != library) exit(10); u32 n; memcpy(&n, l + 0x1B04, 4); for (u32 i = 0; i < n; i++) if (!memcmp(l + 0x1B08 + i * 4, &kind, 4)) return; put(l + 0x1B08 + n * 4, kind); put(l + 0x1B04, n + 1); }
u32 blocked(u32 kind) { u32 n, c = 0; memcpy(&n, library + 0x1B04, 4); for (u32 i = 0; i < n; i++) c += !memcmp(library + 0x1B08 + i * 4, &kind, 4); return c; }
void offers() { put(img + kLibrary, library); put(library + 0xBF0, 2u); put(library + 0xBF4, 2u); put(library + 0xBF8, row_list); put(focus_row + 0x24, 0x777u); put(menu_row + 0x24, kMenuRow); put(focus_row + 0x1F0, focus_prompt); put(menu_row + 0x1F0, menu_prompt); put(focus_row + 0x864, 1u); for (u8* p : {focus_prompt, menu_prompt}) put(p + 0xB50, "Quedar ~BLIP_STYLE_PARTNER_TOGETHER~"); put(library + 0x1B04, 1u); put(library + 0x1B08, 0x42u); }
int locked; void f_lock(void*) { locked++; } void f_unlock(void*) { locked--; }
int triggered; void f_trigger(u8* row) { if (row != focus_row || locked != 0) exit(12); triggered++; }
void world(double dt)
{   // after a load: your partner appears after 1 s, a scene from 4 to 14 s, the screen comes on at 16 s
    double was = W.load_t; W.load_t += dt; auto at = [&](double t) { return was < t && W.load_t >= t; };
    W.partner = W.load_t > 1; W.cutscene = W.load_t > 4 && W.load_t < 14; W.faded = W.load_t > 16;
    if (at(14) && W.resets-- > 0) W.active = W.group = false;            // the game's own set-up
    if (at(20) && W.steal-- > 0) W.active = W.group = false, W.tx = W.px + 9000, W.hidden = W.frozen = true, hide_lists();
    if (W.group && !W.hidden && !W.frozen && !W.tcar && std::fabs(W.tx - W.px) > 3) W.tx += (W.px > W.tx ? 1 : -1) * float(dt) * 4;
}
vise_status_t VISE_CALL f_res(void*, vise_str_view_t n, u64* h) { std::string s(n.data, n.len); u64 k = std::hash<std::string>{}(s); names[k] = s; *h = k; return VISE_OK; }
vise_status_t VISE_CALL f_call(void*, u64 h, vise_native_ctx_v1* c)
{
    const std::string n = names[h].substr(names[h].find("::") + 2); auto& r = c->returns; r[0] = r[1] = 0;
    auto vec = [&](float x, float y, float z = 0) { Vec v{x + 100, y + 100, 5 + z, 0}; memcpy(r, &v, 16); }; const u64* a = c->args; const u32 n_a = c->arg_count;
    auto want = [&](u32 k) { if (n_a != k) printf("BAD ARGS %s %u\n", n.c_str(), n_a), exit(2); };
    if (n == "GET_PLAYER_PED") r[0] = 1; else if (n == "_GET_PARTNER_PED") r[0] = W.partner ? 2 : 0;
    else if (n == "_IS_SWITCH_PARTNER_ACTIVE") r[0] = W.active; else if (n == "_GET_PLAYER_CHARACTER_HASH") r[0] = W.who;
    else if (n == "_IS_CUTSCENE_PLAYING") r[0] = W.cutscene; else if (n == "_IS_MISSION_ACTIVE") r[0] = W.mission; else if (n == "IS_SCREEN_FADED_IN") r[0] = W.faded;
    else if (n == "DOES_ENTITY_EXIST") r[0] = 1; else if (n == "IS_ENTITY_DEAD") r[0] = a[0] == 2 && W.dead;
    else if (n == "GET_ENTITY_COORDS") a[0] == 1 ? vec(W.px, 0) : vec(W.tx, W.ty, W.tz);
    else if (n == "SET_ENTITY_COORDS_NO_OFFSET") { want(8); Vec v; memcpy(&v, a + 2, 16); if (a[0] != 2) exit(3); W.moved++; if (!W.blocked) W.tx = v.x - 100, W.ty = v.y - 100, W.tz = v.z - 5; W.tcar = false; }
    else if (n == "IS_PED_IN_ANY_VEHICLE") r[0] = a[0] == 2 ? W.tcar : W.mycar; else if (n == "_ARE_BOTH_PEDS_IN_SAME_BUDDY_GROUP") r[0] = W.group;
    else if (n == "_GET_PED_IS_FOLLOWING_PED") r[0] = W.group ? 1 : 0; else if (n == "HAS_COLLISION_LOADED_AROUND_ENTITY") r[0] = W.ground;
    else if (n == "HAS_ENTITY_CLEAR_LOS_TO_ENTITY") r[0] = W.tx < W.px + W.wall; else if (n == "IS_ENTITY_VISIBLE") r[0] = !W.hidden; else if (n == "_IS_ENTITY_FROZEN") r[0] = W.frozen;
    else if (n == "SET_ENTITY_VISIBLE") want(3); else if (n == "FREEZE_ENTITY_POSITION") want(3);
    else if (n == "GET_PED_GROUP_INDEX") r[0] = 7; else if (n == "SET_PED_AS_GROUP_MEMBER") { want(4); if (a[0] != 2 || a[2] != 7) exit(4); if (!W.weak_group) W.group = true; }
    else if (n == "_BUDDY_ADD_PED") { want(4); W.group = true; } else if (n == "_SET_IS_SWITCH_PARTNER_ACTIVE") W.active = a[0];
    else if (n == "GET_VEHICLE_PED_IS_USING") r[0] = 9; else if (n == "IS_VEHICLE_SEAT_FREE") r[0] = W.seat; else if (n == "SET_PED_INTO_VEHICLE") want(5), W.tcar = true, W.tx = W.px, W.ty = 0;
    else if (n == "_GET_PERSCHAR_INDEX_FROM_PED_INDEX") { want(2); r[0] = a[0] == 2 ? 12 : 0; }
    else if (n == "_SET_PERSCHAR_POSITION") { want(4); Vec v; memcpy(&v, a + 2, 16); if (a[0] != 12) exit(5); W.pcx = v.x - 100; }
    else if (n == "_UPDATE_PERSCHAR_FROM_PED") { want(2); if (a[0] != 12) exit(6); W.pc_updates++; }
    else if (n == "_PERSCHAR_FREEZE_SCHEDULE") { want(2); if (a[0] != 12) exit(6); W.pc_frozen = true; }
    else if (n == "_PERSCHAR_UNFREEZE_SCHEDULE") { want(2); if (a[0] != 12) exit(6); W.pc_frozen = false; }
    else if (n == "SCRIPT_THREAD_ITERATOR_RESET") { want(0); }
    else if (n == "SCRIPT_THREAD_ITERATOR_GET_NEXT_THREAD_ID") { want(0); r[0] = 42; }
    else if (n == "_TRY_TO_CLAIM_PERSCHAR_OWNERSHIP") { want(4); if (a[0] != 12 || a[2] != 42 || a[3] != 15) exit(6); W.pc_claimed = true; W.pc_claims++; r[0] = 1; }
    else if (n == "_RELEASE_PERSCHAR_OWNERSHIP") { want(6); if (a[0] != 12 || a[2] != 42 || a[3] != 15) exit(6); W.pc_claimed = false; r[0] = 1; }
    return VISE_OK;
}
void f_log(void*, vise_log_level_t, vise_str_view_t t) { LOG.emplace_back(t.data, t.len); if (getenv("V")) printf("   %.*s\n", int(t.len), t.data); }
int saves_game; void game_save(int s, int) { snprintf((char*)img + kFileName, 16, "SARC%04d", s < 0 ? 15 : s); put(img + kSaveState, 1u); }
int load_answer; int game_load(int, int, int) { return load_answer; }
vise_status_t VISE_CALL f_hook(void*, const vise_hook_desc_v1* d, vise_handle_t* h) { h->id = 1; *d->original = d->target_rva == kSaveStart ? (void*)game_save : (void*)game_load; hooks++; if (!d->expected || d->expected_len != 16) exit(11); return VISE_OK; }
vise_status_t VISE_CALL f_unhook(void*, vise_handle_t) { hooks--; return VISE_OK; }
vise_status_t VISE_CALL f_img(void*, vise_target_image_info_v1* i) { i->base_address = (u64)img; return VISE_OK; }
void run(double s, float walk = 0) { for (double t = 0; t < s; t += 1 / 30.0) { W.px += walk / 30; keep_up(&H, "C:/x/", want, true, 1 / 30.0); world(1 / 30.0); watch_saves(); } }
void save(int slot, bool ok = true) { on_save_start(slot, 1); run(0.1); put(img + kSaveResult, 1u); run(1); if (!ok) { put(img + kSaveResult, 2u); put(img + kSaveState, 0x13u); run(0.1); put(img + kSaveState, 0u); return; } put(img + kSaveResult, 0u); put(img + kSaveState, 0x13u); run(0.1); put(img + kSaveState, 0u); run(0.1); }
void load(int slot) { load_answer = 2; on_load_start(slot, 0, 0); load_answer = 0; on_load_start(slot, 0, 0); W.active = W.group = W.tcar = false; W.hidden = W.frozen = true, hide_lists(); W.tx = W.px + 9000; W.ty = 0; W.load_t = 0; W.partner = false; LOG.clear(); }
void together() { W.load_t = 99; W.active = W.group = true; W.hidden = W.frozen = false; W.ty = 1; W.tx = W.px + 3; run(1); }
void apart_() { W.active = W.group = false; W.tx = W.px + 9000; run(4); }
bool near() { return W.active && W.group && !W.hidden && !W.frozen && std::fabs(W.tx - W.px) < 6; }
int bad; void check(bool ok, const char* t) { printf("%s %s\n", ok ? "ok  " : "FAIL", t); bad += !ok; }
void jump(u32 rva, void* to) { u8 c[12] = {0x48, 0xB8}; memcpy(c + 2, &to, 8); c[10] = 0xFF; c[11] = 0xE0; memcpy(img + rva, c, 12); }
void again(bool other = false, void (*change)() = nullptr) { for (auto& c : kChecks) memcpy(img + c.rva, c.bytes, 16); if (other) img[kSaveStart] ^= 1; if (change) change(); want = true; keep_up(&H, "C:/x/", true, false, 0); jump(kEntity, (void*)f_entity); jump(kLists, (void*)f_lists); jump(kStrike, (void*)f_strike); jump(kBlockRow, (void*)f_block); jump(kTriggerRow, (void*)f_trigger); jump(kLock, (void*)f_lock); jump(kUnlock, (void*)f_unlock); } // the pretend game has code of its own there
int main()
{
    img = (u8*)mmap(nullptr, 0xB100000, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    for (auto& c : kChecks) memcpy(img + c.rva, c.bytes, 16);
    memcpy(img + kFileName, "SARC0015", 9); INI["saves/slot15"] = "together,072B3FF4";
    vise_host_api_v1 h{}; h.size = sizeof h; h.abi_major = 1; h.abi_minor = 10; h.log = f_log; h.unregister_hook = f_unhook; h.invoke_native = f_call; h.resolve_native_name = f_res; h.target_image = f_img; h.register_hook = f_hook;
    H = h; keep_up(&H, "C:/x/", true, false, 0); check(g_started && hooks == 2, "starts before the game's functions are there");
    jump(kEntity, (void*)f_entity); jump(kLists, (void*)f_lists); jump(kStrike, (void*)f_strike); jump(kBlockRow, (void*)f_block); jump(kTriggerRow, (void*)f_trigger); offers(); jump(kLock, (void*)f_lock); jump(kUnlock, (void*)f_unlock); hide_lists();
    W.load_t = 0; W.partner = W.faded = false; run(3);
    check(near() && !W.faded, "game started on a save made together: your partner is next to you before the screen comes on");
    run(35, 1); check(near() && logged("together (put 1, joined 1)") && W.pcx > 0 && !W.pc_frozen && !W.pc_claimed && W.pc_claims >= 1 && triggered == 1, "stays with you, put there once, perschar claimed/synced then released when Meet Up triggers");
    check(blocked(0x777) == 1 && !blocked(kMenuRow) && blocked(0x42), "Meet Up is not offered while you are together, the partner menu is left alone");
    W.active = W.group = false; run(1); check(!blocked(0x777) && blocked(0x42) && !W.pc_frozen, "after Split Up it is offered again and perschar schedule stays unfrozen");
    load(15); run(18, 1); W.active = W.group = false; run(2); check(!W.active && !W.pc_frozen, "Split Up right after Meet Up triggers exits cleanly without re-joining");
    load(15); run(40, 1); check(blocked(0x777) == 1, "and gone again the next time");
    W.hidden = true; list_up(3, 0x99, 0x1234); W.hidden = true; run(2); check(count(3) == 1, "someone hidden for another reason later on stays hidden"); f_strike(record + 0x10, 3, 0x123400000099ull);
    W.hidden = true; list_up(3, 0x55, 0x268DC584); run(1); check(near() && !count(3), "the game hides your partner again: shown again");
    save(3); check(INI["saves/slot03"] == "together,072B3FF4", "a save together is noted");
    apart_(); save(4); check(INI["saves/slot04"] == "alone,072B3FF4", "a save alone is noted");
    together(); save(4, false); check(INI["saves/slot04"] == "alone,072B3FF4", "a save that failed changes nothing");
    W.moved = 0; load(4); run(40, 1); check(!W.active && W.moved == 0, "a save made alone: left alone");
    load(3); run(1.5); save(-1); check(INI["saves/slot15"] == "together,072B3FF4", "an autosave right after the load still says together"); run(40);
    load(15); run(40, 1); check(near(), "an autosave made together works the same");
    load(3); W.resets = 1; run(40, 1); check(near() && logged("joining again"), "the game's own set-up undoes it: put right again");
    load(3); W.steal = 1; run(40); check(near() && logged("away again"), "the game takes your partner away once: back again");
    load(3); list_up(0, 0x1, 0xC26B1ED5); run(2); check(count(0) == 1 && !count(3), "what the engine holds for the ground is left alone at first"); run(8); check(near() && !count(0), "but not forever"); run(30);
    apart_(); W.hidden = W.frozen = true, hide_lists(); run(5); check(W.hidden && count(3) == 1, "after you split up the game may hide your partner again");
    load(3); W.wall = 0.1f; run(3); check(W.tx < W.px + 0.1f && !logged("none with"), "a wall on one side: put on the other"); run(30);
    W.wall = -99; load(3); run(40); check(near() && logged("none with a clear view"), "no clear view anywhere: still next to you"); W.wall = 99;
    load(3); run(3); W.tx = W.px, W.ty = 0, W.tz = 1.8f; run(1); check(logged("on top of you") && W.tz == 0 && std::hypot(W.tx - W.px, W.ty) > 0.9f, "on your head after the load: put next to you"); run(40);
    load(3); W.weak_group = true; run(40); check(near(), "joining the group isn't enough: the other way"); W.weak_group = false;
    load(3); W.blocked = true; run(130); check(logged("left as it is"), "your partner can't be moved: gives up"); W.blocked = false;
    load(3); W.mycar = true; run(40); check(W.tcar && W.active, "you start in a car: in the seat next to you"); W.mycar = false; W.tcar = false;
    load(3); W.mission = true; W.moved = 0; run(40, 1); check(!W.moved && logged("a mission decides"), "stays out of missions"); W.mission = false;
    load(3); W.who = 0xD058819F; W.moved = 0; run(40, 1); check(!W.moved && logged("left as it is"), "a save that was replaced by another character's: left alone");
    together(); save(5); load(5); run(40, 1.5); check(INI["saves/slot05"] == "together,D058819F" && near(), "works as Lucia with Jason too");
    W.moved = 0; load(9); run(40, 1); check(!W.moved && logged("nothing noted"), "a save from before the mod: left as it is");
    W.who = 0x072B3FF4; together(); on_save_start(1, 0); watch_saves(); put(img + kSaveResult, 1u); watch_saves(); put(img + kSaveResult, 0u); put(img + kSaveState, 0x14u); watch_saves(); put(img + kSaveState, 0u);
    check(INI["saves/slot01"] == "together,072B3FF4", "a save from the pause menu is noted without the game running on");
    apart_(); W.tx = W.px + 400; W.tcar = true; run(1); save(15); check(INI["saves/slot15"] == "together,072B3FF4", "an autosave while your partner drives to you counts as together"); W.tcar = false;
    want = false; W.moved = 0; load(3); run(20, 1); check(!W.moved && hooks == 0 && !blocked(0x777), "switched off: the game's code is as it was, Meet Up is back");
    INI["saves/slot03"] = "together,072B3FF4"; memcpy(img + kFileName, "SARC0003", 9); apart_(); LOG.clear(); again(); run(20, 1); check(!W.moved && hooks == 2 && logged("you play already"), "switched on or loaded anew while you are split up: nobody is moved");
    want = false; run(1); together(); W.moved = 0; again(); run(2); W.hidden = true; list_up(3, 0x55, 0x268DC584); run(1); check(!W.moved && !W.hidden && blocked(0x777) == 1, "and while you are together: they stay visible, not moved");
    want = false; run(1); again(); put(library + 0x1B04, 1u); f_block(library, 0x777); apart_(); check(!blocked(0x777) && blocked(0x42), "Meet Up that an earlier start had hidden comes back");
    load(3); run(40, 1); check(near(), "and the next load works");
    want = false; run(1); LOG.clear(); again(true); run(1); check(!g_started && hooks == 0 && logged("another version of the game"), "other code there: left alone");
    // CNF 2.0 puts a jump to a lock of its own over the first 5 bytes of the game's (read from cnf.exe ee424ca0e9 and VISE 1.3.0)
    want = false; run(1); LOG.clear(); again(false, [] { const u8 e9[] = {0xE9, 0x11, 0x22, 0x33, 0x04}; memcpy(img + kLock, e9, 5); }); run(1); check(g_started && hooks == 2 && !logged("does nothing"), "the launcher's own lock (CNF 2.0): works there too");
    want = false; run(1); LOG.clear(); again(false, [] { img[kLock] = 0xE9, img[kLock + 9] ^= 1; }); run(1); check(!g_started && hooks == 0, "a jump there and other code behind it: left alone");
    want = false; run(1); LOG.clear(); again(false, [] { img[kSaveStart] = 0xE9; }); run(1); check(!g_started && hooks == 0, "a jump anywhere else: left alone");
    check(!locked, "every lock is given back");
    printf("%d failed\n", bad); return bad != 0;
}
