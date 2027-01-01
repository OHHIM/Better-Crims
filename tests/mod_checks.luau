-- Checks for BetterCrims.luau. The gun and outfit values are the ones from the first in-game test.
local J, L = 0x072B3FF4, 0xD058819F
local LONG, SIDE, SAVED = 0x92D62A42, 0xFE6618C2, 0xCBE62F7C
local S1, S2 = 9, 10 -- slot 1 is the left tile, slot 2 the bottom tile
local function id(n) return string.rep("\0", 15) .. string.char(n) end
local ME, PA, CAR, VAN = id(1), id(2), id(3), id(13) -- the van has no boot
local store, log, subs, sent
function REMOVE_ALL(start) local gone = {}; for k in store do if string.sub(k, 1, #start) == start then table.insert(gone, k) end end; for _, k in gone do store[k] = nil end; return #gone end
local P -- both characters' guns: a, b = long guns, p = pistol; hand = what they hold
local W
local function fresh(t)
  log, subs, sent = {}, 0, {}
  if t == "first run" then store = {} elseif t ~= "keep settings" then store = { trunk = true, guns = true, clothes = true } end; if t ~= "keep settings" then store.order_runs = "no" end; if t ~= "keep settings" then store.debugging = true end -- the checks read the log
  W = { me = J, wear = { [J] = 0xE251A9C6, [L] = 0xFD375F91 }, chase = true, aware = false, mission = false, cut = false, swap = false,
        dist = 3, car = 2, dead = false, known = {}, incar = {}, owned = { 31, 32, 33, 34, 35 }, partner = true, broken = nil, cmd = nil, extra = 0, flag = {}, bags = {}, pad = "dualsense", keys = {}, buttons = {}, mine = { 21 }, lastcar = true, item = 0, open = 0, page = 4, focus = 10, tab = 1, objects = true, tri = false, nokit = t == "no kit" }
  DRAWN = {}
  P = { [ME] = { a = 21, b = 22, p = 23 }, [PA] = { a = 31, b = 32, p = 33 } }
end
local function outfits(c)
  local o = { { 0x9D26590D, 500, 0, 0 }, { 0xFD375F91, 501, SAVED, c == L and 0 or 1 }, { 0x9C0B9D3B, 502, SAVED, 3 },
    { 0xE251A9C6, 503, SAVED, c == L and 2 or 0 }, { 0xFEFD631D, 504, SAVED, 1 }, { 0x1116FCCB, 0xFFFF, 0, 0 } }
  for i = 1, W.extra do table.insert(o, { 0x5AFE0000 + i, 600 + i, SAVED, 9 + i }) end
  return o
end
local function at(h, slot) local g = P[h]; local n = if slot == S1 then g.a elseif slot == S2 then g.b else nil; return if n == g.hand then nil else n end
local function put(b, n) buffer.fill(b, 0, 0); if n then buffer.writeu8(b, 0, n) end; return n ~= nil end
-- clothes: a collection is a list of items; 1000 and up are the mod's own, below that the game's
local COLL, NEXT, LOADS = {}, 1000, {}
local function items_of(o) return { o .. "a", o .. "b", o .. "c" } end
local function other() return if W.me == J then L else J end
-- a body is 40 items; W.flesh is what is on the ped, W.kept what the game keeps (its handle: 900)
local function flesh(c) W.flesh = W.flesh or {}; if W.flesh[c] == nil then local l = {}; for i = 1, 40 do l[i] = "body" .. c .. "-" .. i end; W.flesh[c] = l end; return W.flesh[c] end
local function is_flesh(item) return string.sub(item, 1, 4) == "body" end
local function join(a, b) local l = table.clone(a); for _, x in b do table.insert(l, x) end; return l end
function body(c) W.body = W.body or {}; if W.body[c] == nil then W.body[c] = items_of(if c == L then 501 else 503) end; return W.body[c] end
function what_is(o) for _, x in COLL[o] or {} do if not is_flesh(x) then return tonumber(string.sub(x, 1, -2)) end end; return nil end
function inside(c) if COLL[c] then return COLL[c] elseif c == 900 then return W.kept or {} elseif W.custom_outfit and W.custom_outfit[c] then return W.custom_outfit[c] elseif W.empty_outfit and W.empty_outfit[c] then return {} else return items_of(c) end end
-- loot bags: W.bags[number] = { on = who, at = "left" | "right" | "back", loot = { { item, how many } } }
LOOT_TAG = { [0xB001] = 0x3F31C960, [0xB002] = 0xE8B60903, [0xB003] = 0xC656D24C, [0xB004] = 0x58229D71, [0xB005] = 0x341B1FCC } -- 1900, 8000, 100000, 100
function bag_on(h, at) for n, g in W.bags or {} do if g.on == h and g.at == at then return id(n) end end; return id(0) end
function leaks() local n = 0; for _ in COLL do n += 1 end; return n end
function in_boot() local n = 0; for _, g in W.bags do if g.on == CAR then n += 1 end end; return n end
function rec(b, g, item, parent, slot, kids) buffer.fill(b, 0, 0); buffer.writeu8(b, 0, g); buffer.writeu32(b, 0x10, item); buffer.writeu8(b, 0x14, parent); buffer.writeu32(b, 0x24, slot); buffer.writeu32(b, 0x38, kids) end
WORN = {}
function piece(k, state) local x = "0x" .. (state or "44E21C90") .. string.format("%08X", k); WORN[k] = x; return x end
local N = {
  ["MISC::_REQUEST_OUTFIT_COLLECTION"] = { "->i32", function() NEXT += 1; COLL[NEXT] = {}; return NEXT end },
  ["MISC::_COPY_PED_OUTFIT_TO_COLLECTION"] = { "h,i32->b", function(h, c) assert(COLL[c]); local who = if h == ME then W.me else other(); COLL[c] = join(flesh(who), body(who)); return true end },
  ["MISC::_COPY_APPEARANCE_OF_PED_TO_OUTFIT_COLLECTION"] = { "h,i32->b", function(h, c) assert(h == PA and COLL[c]); COLL[c] = table.clone(flesh(other())); return true end },
  ["PERSCHAR::_GET_HANDLE_OF_PERSCHAR_OUTFIT"] = { "u32,u32->i32", function(c, o) assert(c == other()); if W.ext_handle and W.ext_handle[o] then return W.ext_handle[o] end; if o == W.wear[c] then return 777 end; if o == 0x3DB5F65A then return if W.kept then 900 else 0xFFFF end; for _, s in outfits(c) do if s[1] == o then return s[2] end end; return 0xFFFF end },
  ["MISC::_INSERT_OUTFIT_COLLECTION_ITEM"] = { "i32,u64->b", function(c, x) assert(COLL[c], "only into its own"); if type(x) == "number" then x = WORN[x]; assert(x, "a known hat or glasses") end; if W.picky == x and (W.picky_till == nil or NOW_TICK() < W.picky_till) or table.find(COLL[c], x) then return false end; if W.displace and W.displace[x] then local i = table.find(COLL[c], W.displace[x]); if i then table.remove(COLL[c], i) end end; table.insert(COLL[c], x); return true end },
  ["VISE::_GET_OUTFIT_COLLECTION_ITEM"] = { "i32,i32->u64", function(c, i) return inside(c)[i + 1] or "0x0000000000000000" end },
  ["MISC::_RELEASE_OUTFIT_COLLECTION"] = { "i32->", function(c) assert(c >= 1000 and COLL[c], "only its own collections, once"); COLL[c] = nil end },
  ["VISE::_LOAD_OUTFIT_COLLECTION"] = { "i32->b", function(c) if W.picky and not COLL[c] then table.insert(sent, "fetch"); return true end; assert(COLL[c], "the outfit alone has no body"); table.insert(sent, "load:" .. what_is(c)); LOADS[c] = NOW_TICK() + 3; return W.refuse ~= true end },
  ["MISC::_GET_APPEARANCE_OF_OUTFIT_COLLECTION"] = { "i32->h", function(c) return "look" .. c end },
  ["MISC::_HAS_OUTFIT_REQUEST_LOADED"] = { "h->b", function(q) return not W.never and NOW_TICK() >= LOADS[tonumber(string.sub(q, 5))] end },
  ["INVENTORY::_APPLY_INVENTORY_ITEM_TO_PED"] = { "h,h,b->b", function(h, q, f) assert(h == PA and f == false, "only the partner's clothes"); table.insert(sent, "on"); body(other()); local c = COLL[tonumber(string.sub(q, 5))]; assert(c, "still held while it is put on")
    if not W.dud then W.flesh[other()], W.body[other()] = {}, {}; for _, x in c do if is_flesh(x) then if not W.eats then table.insert(W.flesh[other()], x) end else table.insert(W.body[other()], x) end end end; return true end },
  -- on the head: 0xC1.. masks, 0xC2.. gaiters, 0xC3.. hats, 0xC4.. glasses, 0xC5 another kind of head piece
  ["MISC::_GET_KIT_CATEGORY"] = { "u32->u32", function(k) return ({ [0xC1] = 0x7505EF42, [0xC2] = 0xBF718B3A, [0xC3] = 0x9925C067, [0xC4] = 0xD49A5421, [0xC5] = 0x119F1244 })[k // 0x1000000] or 0 end },
  ["PED::_IS_PED_WEARING_ITEM_WITH_TAG"] = { "h,u32,u32->b", function(h) for _, x in body(if h == ME then W.me else other()) do local k = tonumber(string.sub(x, 11, 12), 16); if string.sub(x, 1, 2) == "0x" and (k == 0xC1 or k == 0xC2) and string.sub(x, 3, 10) ~= "DDDDDDDD" then return true end end; return false end },
  ["MISC::_GET_GARMENT_CATEGORY_AND_CONFLICTS"] = { "u64,buf,buf->b", function(item, c, l) local k = item // 0x1000000; local t = if k == 0xC1 then (if item == 0xC1000009 then {} else { 0x9925C067, 0xD49A5421 }) elseif item == 0xC4000009 then { 0x9925C067 } else {}; buffer.writeu32(l, 0, #t); for i, v in t do buffer.writeu32(l, i * 4, v) end; return true end },
  ["MISC::_REMOVE_OUTFIT_COLLECTION_ITEM"] = { "i32,u32->b", function(c, k) assert(COLL[c], "only from its own"); for i, x in COLL[c] do if string.sub(x, 11) == string.format("%08X", k) then table.remove(COLL[c], i); table.insert(sent, "off" .. string.format("%08X", k)); return true end end; error("not worn") end },
  ["PLAYER::_GET_PLAYER_CHARACTER_HASH"] = { "i32->u32", function() return W.me end },
  ["VEHICLE::_VEHICLE_IS_KEY_LOCKED"] = { "h->b", function() return W.car_key_locked == true end }, ["VEHICLE::_SUPPORTS_VEHICLE_KEYS"] = { "h->b", function() return W.car_has_keys ~= false end }, ["VEHICLE::GET_VEHICLE_DOOR_LOCK_STATUS"] = { "h->i32", function() return W.car_lock or 1 end },
  ["VEHICLE::SET_VEHICLE_DOORS_LOCKED"] = { "h,i32->", function(_, st) W.car_lock = st end }, ["VEHICLE::_SET_VEHICLE_NEEDS_KEYS"] = { "h,b->", function(_, b) W.car_key_locked = b end },
  ["PAD::IS_CONTROL_PRESSED"] = { "i32,u32->b", function(_, h) return (W.actions or {})[h] == true end },
  ["PLAYER::_GET_PLAYER_CHARACTER_SWAP_ACTIVE"] = { "->b", function() return W.swap end },
  ["ANIMSCENE::_IS_CUTSCENE_PLAYING"] = { "->b", function() return W.cut end },
  ["PLAYER::GET_PLAYER_PED"] = { "i32->h", function() return ME end },
  ["PLAYER::_GET_PARTNER_PED"] = { "->h", function() return if W.partner then PA else id(0) end },
  ["PLAYER::GET_PLAYERS_LAST_VEHICLE"] = { "->h", function() return if W.last then W.last elseif W.lastcar then CAR else id(0) end },
  ["PED::_GET_LAST_VEHICLE_PED_WAS_USING"] = { "h->h", function(h) assert(h == ME or h == PA); return if (W.used or {})[h] then CAR else id(0) end },
  ["ENTITY::DOES_ENTITY_EXIST"] = { "h->b", function() return true end },
  ["ENTITY::GET_ENTITY_MODEL"] = { "h->u32", function() return 0xC4A00001 end },
  ["ENTITY::GET_ENTITY_HEADING"] = { "h->f32", function() return 0 end },
  ["ENTITY::SET_ENTITY_HEADING"] = { "h,f32->", function(_, h) W.set_heading = h end },
  ["TASK::TASK_ACHIEVE_HEADING"] = { "h,f32,i32->", function(_, h) W.achieve_heading = h end },
  ["STREAMING::REQUEST_MODEL"] = { "u64->", function(m) W.req_model = m end },
  ["STREAMING::HAS_MODEL_LOADED"] = { "u64->b", function(m) return W.req_model == m end },
  ["STREAMING::SET_MODEL_AS_NO_LONGER_NEEDED"] = { "u64->", function() end },
  ["VISE::_CREATE_OBJECT_TRACKED"] = { "u64,v3,b->u32", function(m) W.spawned_model = m; return 77 end },
  ["VISE::_CREATE_RESULT"] = { "u32->i32,h", function(req) if req == 77 then return 2, id(0x55) end; return 0, "" end },
  ["VISE::_CREATE_RELEASE"] = { "u32->b", function() return true end },
  ["ENTITY::GET_ENTITY_BONE_INDEX_BY_NAME"] = { "h,u32->i32", function(_, b) W.prop_bone_hash = b; return 42 end },
  ["PED::GET_PED_BONE_INDEX"] = { "h,i32->i32", function() return 42 end },
  ["ENTITY::ATTACH_ENTITY_TO_ENTITY"] = { "h,h,i32,v3,v3,b,b,b,b,i32->", function(o, p, bone, _, rot) W.prop_attached = { o = o, p = p, bone = bone, rot = rot } end },
  ["OBJECT::DELETE_OBJECT"] = { "buf->", function() W.prop_deleted = true end },
  ["VEHICLE::_GET_ENTRY_POINT_POSITION"] = { "h,h,i32->v3", function() return 0, 0, 0 end },
  ["STREAMING::REQUEST_ANIM_DICT"] = { "u32->", function() end },
  ["STREAMING::HAS_ANIM_DICT_LOADED"] = { "u32->b", function() return true end },
  ["TASK::PLAY_ENTITY_SCRIPTED_ANIM"] = { "h,buf->", function(_, b) W.played_anim = (W.played_anim or 0) + 1; W.played_anim_dict = buffer.readu32(b, 8) end },
  ["PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS"] = { "h,b->", function(_, b) W.blocked_events = b end },
  ["TASK::TASK_GO_TO_COORD_ANY_MEANS"] = { "h,v3,f32,h,b,u32,f32->", function(_, _, sp) W.last_walk_speed = sp end },
  ["TASK::TASK_TURN_PED_TO_FACE_COORD"] = { "h,v3,i32->", function() end },
  ["MOBILE::_IS_PED_MOBILE_PHONE_ACTIVE"] = { "h->b", function() return W.partner_phone == true end },
  ["MOBILE::_DESTROY_MOBILE_PHONE_FOR_PED"] = { "h,b,b->", function() W.partner_phone = false; W.phone_cleared = true end },
  ["TASK::CLEAR_PED_SECONDARY_TASK"] = { "h->", function() W.secondary_cleared = true end },
  ["ENTITY::IS_ENTITY_DEAD"] = { "h->b", function() return W.dead end },
  ["ENTITY::GET_ENTITY_COORDS"] = { "h,b->v3", function(h) return if h == PA then W.dist + (if W.walk and W.task_till and NOW_TICK() < W.task_from + 90 then W.walk * (1 - (NOW_TICK() - W.task_from) / 90) else 0) elseif h == CAR then W.car elseif h == VAN then W.van or 1 else 0, 0, 0 end },
  ["PED::IS_PED_IN_ANY_VEHICLE"] = { "h,b,b,b->b", function(h) return W.incar[h] == true end },
  ["WEAPON::_GET_CURRENT_PED_WEAPON_GUID"] = { "h,buf->b", function(h, b) return put(b, P[h].hand) end },
  ["WEAPON::GET_PED_WEAPON_GUID_AT_ATTACH_POINT"] = { "h,buf,i32,b->b", function(h, b, s) return put(b, at(h, s)) end },
  ["WEAPON::_GET_WEAPONTYPE_OF_PED_WEAPON_GUID"] = { "h,buf->u32", function(_, b) return if buffer.readu8(b, 0) % 10 == 3 then SIDE else LONG end },
  ["WEAPON::SET_CURRENT_PED_WEAPON_BY_GUID"] = { "h,buf,b,i32,b,b,i32->", function(h, b) table.insert(sent, "draw"); P[h].hand = buffer.readu8(b, 0) end },
  ["PERSCHAR::_GET_ACTIVE_PERSCHAR_OUTFIT_HASH"] = { "u32,b->u32", function(c) return W.wear[c] end },
  ["PERSCHAR::_SET_ACTIVE_PERSCHAR_OUTFIT_HASH"] = { "u32,u32,b->", function(c, h, stored) assert(c ~= W.me, "only the partner's clothes may be changed"); table.insert(sent, if stored then "stored" else "now"); if not stored then W.wear[c] = h end end },
  ["LAW::IS_LAW_INCIDENT_ACTIVE"] = { "h,i32,b->b", function() return W.chase end },
  ["LAW::_ARE_ANY_LAW_PEDS_AWARE_OF_PED"] = { "h->b", function() return W.aware end },
  ["LAW::_GET_RECOGNITION_BY_LAW_OF_PED_WITH_OUTFIT"] = { "h,i32,u32,b,b,b,b->u32", function(_, o, f, i, a, b, c) assert(o ~= 0xFFFF and f == 0 and not a and b and not c, "asked as the game's trunk does"); return if W.known[o] or W.known[what_is(o)] then 3 else 1 end },
  ["ENTITY::_GET_ENTITY_ATTACHED_TO_PED_LEFT_HAND"] = { "h->h", function(h) return bag_on(h, "left") end },
  ["ENTITY::_GET_ENTITY_ATTACHED_TO_PED_RIGHT_HAND"] = { "h->h", function(h) return bag_on(h, "right") end },
  ["ENTITY::_GET_ENTITY_ATTACHED_AT_SLOT"] = { "h,u32->h", function(h, s) assert(s == 0x831E3BE5); return bag_on(h, "back") end },
  ["TASK::_REQUEST_CARRIABLE_ENTITY_MOVE_TO_SOCKET"] = { "h,h,u32,i32,b->", function(p, e, s, m, x) assert(p == PA and s == 0xC9843C43 and (m == 0 or m == 2) and not x); table.insert(sent, "hand" .. m); local g = W.bags[string.byte(e, 16)]; assert(not (g.shut or {})[s], "the hand is open for it"); if not W.stiff then W.bags[string.byte(e, 16)].at = "left" end end },
  ["ENTITY::_BLOCK_CARRIABLE_ATTACH_POINT"] = { "h,u32->", function(e, s) local g = W.bags[string.byte(e, 16)]; g.shut = g.shut or {}; assert(not g.shut[s] and (s == 0x831E3BE5 or s == 0xC9843C43 or s == 0xE4B1CF68), "each place once"); g.shut[s] = true; W.blocked = (W.blocked or 0) + 1 end },
  ["ENTITY::_UNSET_CARRIABLE_ATTACH_POINT"] = { "h,u32->", function(e, s) local g = W.bags[string.byte(e, 16)]; if not g then return end; assert(g.shut[s], "only what was closed"); g.shut[s] = nil; W.blocked = W.blocked - 1 end },
  ["ENTITY::_GET_CARRIABLE_ENTITY_CARRY_TYPE"] = { "h->i32", function(e) return W.bags[string.byte(e, 16)].kind or 1 end },
  ["ENTITY::_GET_INFO_FOR_ITEM_ON_ENTITY"] = { "h,buf,buf->", function(e, i, g) buffer.writei32(i, 0, if e == CAR or e == VAN then 777 else 4242); put(g, if W.bags[string.byte(e, 16)] and W.bags[string.byte(e, 16)].show then nil else string.byte(e, 16)) end },
  ["INVENTORY::INVENTORY_GET_CHILDREN_IN_SLOT_COUNT"] = { "i32,buf,u32->i32", function(i, g, s) if buffer.readu8(g, 0) == 4 then assert(i == 777); return if s - 9000 <= in_boot() then 1 else 0 end; assert((i == 4242 or i > 5000) and s == 0xE2F17C38); return #W.bags[buffer.readu8(g, 0)].loot end },
  ["INVENTORY::_INVENTORY_GET_CHILDREN_IN_SLOT_ITEM"] = { "i32,buf,u32,i32,buf->b", function(i, g, s, n, b) if s == 0x23C538BE then assert(i == 777 and n == 0); if buffer.readu8(g, 0) == 13 then return false end; assert(buffer.readu8(g, 0) == 3); if W.noboot then return false end; rec(b, 4, 0x53511513, 3, s, in_boot()); return true end; assert(buffer.len(b) == 64); local l = W.bags[buffer.readu8(g, 0)].loot[n + 1]; buffer.writeu32(b, 0x10, l[1]); buffer.writei32(b, 0x30, l[2]); return true end },
  -- loot: item 0xB000 + n is tagged as the n-th tag of the list
  ["ITEMDATABASE::_ITEMDATABASE_DOES_ITEM_HAVE_TAG"] = { "u32,u32,b->b", function(i, t, z) assert(z == false); return LOOT_TAG[i] == t end },
  ["TASK::_IS_HANDOVER_POSSIBLE"] = { "h,h->b", function(a, b) assert((a == ME and b == PA) or (a == PA and b == ME), "a handover is between you and your partner"); return not W.nogive end },
  ["TASK::_HAS_SOCIAL_INTERACTION_OPTION"] = { "h,h,i32->b", function(a, b, m) assert(((a == ME and b == PA) or (a == PA and b == ME)) and m == 3, "only a bag handover between you and your partner"); return not W.refuses end },
  ["TASK::_IS_LOOT_TASK_INTERRUPTIBLE"] = { "h,b->b", function(a, b) assert((a == ME or a == PA) and b == true); if a == PA then return not W.pbusy end; return not W.busyloot end },
  ["TASK::GET_SCRIPT_TASK_STATUS"] = { "h,u32,b->i32", function(a, t, u) assert((a == ME or a == PA) and t == 0x31 and u == false); if a == ME then return W.mestate or W.state or 7 end; return W.pastate or (if W.task_till and NOW_TICK() < W.task_till then 1 else W.state or 7) end },
  ["TASK::_TASK_VEHICLE_STORAGE_INTERACTION"] = { "h,buf->b", function(a, d) assert(a == PA, "only your partner stows, never you"); assert(buffer.len(d) == 96 and buffer.readi32(d, 4) == 3 and buffer.readstring(d, 0x10, 16) == CAR and buffer.readi32(d, 0x34) == 2 and buffer.readi32(d, 0) == 0)
    local n = string.byte(buffer.readstring(d, 0x44, 16), 16); assert(W.bags[n].on == PA, "only their own bag"); table.insert(sent, "stow" .. n); W.door = 0.9; if not W.stiff then W.task_from, W.task_till = NOW_TICK(), NOW_TICK() + 4.6 * 30 end; return true end },
  -- moves a bag with its loot from its owner into a free place of the boot (item 4 of inventory 777)
  ["INVENTORY::_INVENTORY_TRANSFER_ITEM"] = { "i32,i32,buf,i32,buf,u32,buf->b", function(from, to, g, many, into, place, out)
    local n = buffer.readu8(g, 0); assert(from == 4242 and to == 777 and many == 1 and buffer.readu8(into, 0) == 4 and place == 9001 + in_boot() and buffer.len(out) == 16); assert(W.bags[n].on == PA, "only your partner's bag"); assert(string.find(table.concat(sent, " "), "stow" .. n), "after they were asked to stow it")
    table.insert(sent, "move" .. n); if W.task_from then W.moved_after = (NOW_TICK() - W.task_from) / 30 end; if W.refused then return false end; if W.lazy then return true end
    local bag = W.bags[n]; W.bags[n + 20] = { on = if W.lost then "gone" else CAR, loot = bag.loot }; bag.loot = {}; bag.ghost = true; if W.lost then W.bags[n] = nil end; return true end },
  ["TASK::GET_IS_CARRIABLE_ENTITY"] = { "h->b", function(e) assert(W.bags[string.byte(e, 16)]); return true end },
  ["ENTITY::SET_ENTITY_AS_MISSION_ENTITY"] = { "h,b,b->", function(e, a, b) assert(a and b and W.bags[string.byte(e, 16)].ghost, "only what is left of a moved bag"); W.claimed = e end },
  ["ENTITY::SET_ENTITY_VISIBLE"] = { "h,b->", function(e, v) assert(e == W.claimed and v == false) end },
  ["ENTITY::_DELETE_CARRIABLE"] = { "buf->", function(b) assert(buffer.len(b) == 16); local e = buffer.readstring(b, 0, 16); assert(e == W.claimed); local n = string.byte(e, 16); assert(W.bags[n].ghost and W.bags[n].on == PA); table.insert(sent, "away" .. n); if not W.sticky then W.bags[n] = nil end end },
  -- looking around: W.around is what is near you
  ["ITEMSETS::CREATE_ITEMSET"] = { "b->i32", function(b) assert(b == true); W.sets = (W.sets or 0) + 1; assert(W.sets == 1, "one set at a time"); return 61 end },
  ["ITEMSETS::IS_ITEMSET_VALID"] = { "i32->b", function(s) return s == 61 end },
  ["ITEMSETS::DESTROY_ITEMSET"] = { "i32->", function(s) assert(s == 61 and W.sets == 1); W.sets = 0 end },
  ["ENTITY::_GET_ENTITIES_NEAR_POINT"] = { "v3,f32,i32,i32->i32", function(...) local a = { ... }; assert(a[#a] >= 1 and a[#a] <= 3 and a[#a - 1] == 61); if a[#a] ~= 2 then return 0 end; W.looked = (W.looked or 0) + 1; return #(W.around or {}) end },
  ["ITEMSETS::GET_INDEXED_ITEM_IN_ITEMSET"] = { "i32,i32->i32", function(i, s) assert(s == 61 and W.around[i + 1]); return 300 + i end },
  ["MISC::_DOES_ITEM_HAVE_VALID_BASE"] = { "i32->b", function(i) return i >= 300 end },
  ["MISC::_GET_ENTITY_FROM_ITEM"] = { "i32->h", function(i) return W.around[i - 299] end },
  -- the boot has W.places (4) places for bags, 9001.., and one that fits none
  ["ITEMDATABASE::ITEMDATABASE_FILLOUT_ITEM_INFO"] = { "u32,buf,u32->b", function(i, b) buffer.writeu32(b, 4, if i == 0x0F8B3AA4 then 71 elseif i == 0x53511513 then 72 else 0); return true end },
  ["ITEMDATABASE::_ITEMDATABASE_GET_FITS_SLOT_COUNT"] = { "u32,u32->i32", function(k) assert(k == 71); return 9 end },
  ["ITEMDATABASE::_ITEMDATABASE_GET_FITS_SLOT_INFO"] = { "u32,i32,buf,u32->b", function(k, i, b) buffer.writeu32(b, 0, 9001 + i); return true end },
  ["ITEMDATABASE::_ITEMDATABASE_GET_HAS_SLOT_COUNT"] = { "u32,u32->i32", function(k) assert(k == 72); return (W.places or 4) + 1 end },
  ["ITEMDATABASE::_ITEMDATABASE_GET_HAS_SLOT_INFO"] = { "u32,i32,buf,u32->b", function(k, i, b) buffer.writeu32(b, 0, 9000 + i); return true end },
  ["VEHICLE::GET_VEHICLE_DOOR_ANGLE_RATIO"] = { "h,i32->f32", function(v, d) assert(v == CAR and d == 5); return W.door or 0 end },
  ["TASK::_TASK_VEHICLE_DOOR_INTERACT"] = { "h,buf,i32,b->b", function(a, d, n, o) assert(a == PA and n == 5 and o == false and buffer.readi32(d, 4) == 0 and buffer.readstring(d, 0x10, 16) == CAR, "the one who stowed closes the boot"); table.insert(sent, "close"); W.door = 0; return true end },
  ["TASK::_HANDOVER_ITEM_TO_PED"] = { "h,h,i32->", function(a, b, m) assert(m == 3 and ((a == ME and b == PA) or (a == PA and b == ME)), "only a bag handover between you and your partner"); table.insert(sent, "give"); if W.looting then W.drops = (W.drops or 0) + 1 end; if W.fumble or W.looting then return end; local from = if a == ME then ME else PA; local to = if a == ME then PA else ME; local pick = nil; for _, g in W.bags do if g.on == from and (pick == nil or pick.at == "back") then pick = g end end; assert(pick, "the one who gives has a bag"); for _, x in pick.shut or {} do error("a bag that is handed over is not kept anywhere") end; for _, g in W.bags do if g.on == to and g.at == "left" then g.at = "back" end end; pick.on, pick.at = to, "left"; if W.newid then for n, g in W.bags do if g == pick then W.bags[n] = nil; W.bags[n + 20] = g; break end end end end },
  ["VISE::_GAME_IMAGE_BASE"] = { "->u64", function() return "0x00007FFFF4F80000" end },
}
-- the inventory: top > a node for each character > their guns. A gun's id is its number, its weapon 0xA000 + number.
local INV = 777
local function rec_old(b, g, item, parent, slot, kids) buffer.fill(b, 0, 0); buffer.writeu8(b, 0, g); buffer.writeu32(b, 0x10, item); buffer.writeu8(b, 0x14, parent); buffer.writeu32(b, 0x24, slot); buffer.writeu32(b, 0x38, kids) end
local function tree(g)
  local guns = W.owned
  if g == 200 then return { 200, 0x48C58E62, 0, 0, 3 }, { 210, 201, 202 }
  elseif g == 210 then return { 210, 1, 200, 5, 0 }, {}
  elseif g == 201 then return { 201, 0x4F31C2D3, 200, 0xD07C7F8D, 2 }, { 211, 221 }
  elseif g == 202 then return { 202, 0x4F31C2D3, 200, 0xDEA71BFA, 2 }, { 212, 222 }
  elseif g == 211 or g == 212 then return { g, 0x350BCC77, g - 10, 0x3DABBFA7, 0 }, {}
  elseif g == 221 then return { 221, 0x7A2BBA25, 201, 0x5FF915FB, #W.mine }, W.mine
  elseif g == 222 then return { 222, 0x7A2BBA25, 202, 0x5FF915FB, #guns }, guns end
  return { g, 0xA000 + g, if g < 30 then 221 else 222, 0x7A78C04D, 0 }, {}
end
N["INVENTORY::_INVENTORY_GET_INVENTORY_ID_FROM_PED"] = { "h->i32", function() return INV end }
N["INVENTORY::INVENTORY_GET_GUID_FROM_ITEMID"] = { "i32,buf,u32,u32,buf->b", function(i, _, item, slot, out) assert(i == INV and item == 0x350BCC77 and slot == 0x3DABBFA7); return put(out, 211) end }
N["INVENTORY::INVENTORY_GET_INVENTORY_ITEM"] = { "i32,buf,buf,b->b", function(_, g, out) local bag = W.bags[buffer.readu8(g, 0)]; if bag and bag.ghost then return false end; if bag then rec(out, buffer.readu8(g, 0), W.bagitem or 0x0F8B3AA4, 1, 0, 0); return true end; local r = tree(buffer.readu8(g, 0)); rec(out, unpack(r)); return true end }
N["INVENTORY::_INVENTORY_GET_INVENTORY_ITEM_CHILD"] = { "i32,buf,i32,buf->b", function(_, g, i, out) if buffer.readu8(g, 0) == 4 then local k = 0; for n, b in W.bags do if b.on == CAR then if k == i then rec(out, n, W.bagitem or 0x0F8B3AA4, 4, 0x334BDC73, 2); return true end; k += 1 end end; return false end; local _, kids = tree(buffer.readu8(g, 0)); if not kids[i + 1] then return false end; local r = tree(kids[i + 1]); rec(out, unpack(r)); return true end }
N["WEAPON::_IS_WEAPON_A_LONGARM"] = { "u32->b", function(w) return w > 0xA000 and w < 0xA100 and (w - 0xA000) % 10 ~= 3 or w == 0x01B42DD9 or w == 0x218CBD7D end }
N["WEAPON::GET_CURRENT_PED_WEAPON"] = { "h,buf,i32,b->b", function(h, b, p) local g = if p == 0 then P[h].hand else at(h, p); buffer.fill(b, 0, 0); if g then buffer.writeu32(b, 0, 0xA000 + g) end; return g ~= nil end }
N["INVENTORY::_REMOVE_INVENTORY_GUID_FOR_MOVE"] = { "i32,buf->i32", function(i, g)
  assert(i == INV, "only the partner's inventory may be used"); local n = buffer.readu8(g, 0); assert(n > 20 and n < 40); table.insert(sent, "take:" .. n)
  if not W.lost then local h = if n < 30 then P[ME] else P[PA]; if not h.a then h.a = n elseif not h.b then h.b = n end end; return 5 end }
-- an id the game doesn't find makes it act on every gun they carry, so that must never be asked
N["INVENTORY::_REMOVE_INVENTORY_ITEMS_BY_GUID"] = { "i32,buf->i32", function(i, g)
  assert(i == INV); local n = buffer.readu8(g, 0); assert(table.find(W.owned, n), "only a gun they own"); table.insert(sent, "stow:" .. n)
  local h = P[PA]; if h.a == n then h.a = nil elseif h.b == n then h.b = nil else error("not carried") end; if h.hand == n then h.hand = nil end
  if W.eaten then W.owned = { 33 } end; return 6 end }
N["PED::GET_PED_CONFIG_FLAG"] = { "h,i32->b", function(_, f) return W.flag[f] == true end }
N["PED::SET_PED_CONFIG_FLAG"] = { "h,i32,b->", function(h, f, v) assert(h == PA); W.flag[f] = v end }
HAND_OF = function(h, v) if v then P[h].hand = v end; return P[h].hand end
N["WEAPON::SET_CURRENT_PED_WEAPON"] = { "h,u32,b,i32,b,b,i32->", function(h) table.insert(sent, "away"); P[h].hand = nil end }
local function ptr(b, o, s) buffer.writeu32(b, o + 4, tonumber(string.sub(s, 3, 10), 16)); buffer.writeu32(b, o, tonumber(string.sub(s, 11), 16)) end
N["PED::_GET_PED_BLACKBOARD_SCRIPT_HASH"] = { "h,i32->u32", function(h, k) assert(h == ME and k == -2040681761); return W.item end }

-- the wheel's script objects, laid out as in the game: table > name > handle > pool > object. Fields start 8 bytes in.
local BASE, HEAP, FIRST, POOL = 0x7FFFF4F80000, 0x510000000, 0x520000000, 0x530000000
local function u64(b, at, v) buffer.writeu32(b, at, v % 0x100000000); buffer.writeu32(b, at + 4, v // 0x100000000) end
local function regions()
  local map, heap, pool, blocks, entries = buffer.create(16), buffer.create(8), buffer.create(0x20), buffer.create(0x320), buffer.create(0x200)
  buffer.writeu32(map, 0, 2); buffer.writeu32(map, 4, 2); u64(map, 8, FIRST); u64(heap, 0, HEAP); u64(pool, 8, POOL); buffer.writeu32(pool, 0x14, 0x20)
  for i = 0, 1 do buffer.fill(blocks, i * 0x190, 0x80, 16) end
  local list = { { BASE + 0x9E24948, map }, { BASE + 0xABC3C30, heap }, { HEAP + 0x1608, pool }, { FIRST, blocks }, { POOL, entries } }
  local function object(name, block, k, index, at, fields)
    at += W.moved or 0; if name == 0xAAE9639C then index += W.handles or 0 end
    local o = block * 0x190
    buffer.writeu8(blocks, o + k, 0x11); buffer.writeu32(blocks, o + 0x10 + k * 0x18, name); u64(blocks, o + 0x18 + k * 0x18, at + 0x10000)
    local handle = buffer.create(4); buffer.writeu32(handle, 0, index * 16 + 3); table.insert(list, { at + 0x10000 + 0x4C0, handle })
    u64(entries, index * 0x20, at); buffer.writeu8(entries, index * 0x20 + 7, 0xAB); table.insert(list, { at + 8, fields })
  end
  local app, root = buffer.create(0x20), buffer.create(0x1B0)
  buffer.writeu8(app, 0x10, W.open); buffer.writei32(app, 0x14, W.page)
  buffer.writei32(root, 0xF4, W.focus); buffer.writeu8(root, 0x100, W.tab); buffer.writeu8(root, 0x103, W.itab or 0)
  if W.objects then object((-804434849) % 0x100000000, 1, 3, 5, 0x540000000, app); object(0xAAE9639C, 0, 7, 9, 0x550000000, root) end
  return list
end
local function read_number(a, size)
  for i, r in regions() do
    if a >= r[1] and a + size <= r[1] + buffer.len(r[2]) then READS[i] = (READS[i] or 0) + 1; local b = buffer.create(size); buffer.copy(b, 0, r[2], a - r[1], size); return b end
  end
  return nil
end

-- a pretend ui_kit: keeps what was drawn in the last tick. Natives are refused while it draws, as in the game.
local drawing = false
NOW, READS = 0, {}
function KIT()
  if W.nokit then error("no kit here") end
  local huds, ui = {}, { wide = 1920 }
  local function put_down(kind) return function(...) table.insert(DRAWN, { kind, ... }); return true end end
  ui.draw = { rect = put_down("rect"), round_rect = put_down("round"), icon = put_down("icon"), shape = put_down("shape"), line = put_down("line"),
    cap_size = function(cap) return cap / 0.7 end, measure = function(text, size) return #text * size * 0.5 end }
  function ui.width() return W.wide or 1920 end
  function ui.hud(f) table.insert(huds, f); return {} end
  function ui.text(text, x, y, o) table.insert(DRAWN, { "text", text, x, y, o }); return 0, 0 end
  function ui.hints(list, right, top) for _, h in list do table.insert(DRAWN, { "hint", h[2], right, top, h[1], h.disabled == true }) end; return right - 250 end
  function ui.tick(dt) DRAWN = {}; drawing = true; for _, f in huds do f(dt) end; drawing = false end
  return ui
end
local tick
local ticks = 0
function NOW_TICK() return ticks end
vise = {
  input = { pad_is_down = function(b) return b == "TRIANGLE" and W.tri or W.buttons[b] == true end, is_down = function(k) return W.keys[k] == true end,
    pad_axis = function() return 0 end, pad_type = function() return W.pad end, pad_backend = function() return "sdl3" end },
  joaat = function(s) return s end,
  log = function(s) assert(#s <= 256); table.insert(log, s); local drawn = string.match(s, "text: (.*)$"); if drawn and not string.find(s, "as a subtitle", 1, true) then subs += 1; SHOWN = drawn end end, on_tick = function(f) tick = f end, on_unload = function(f) UNLOAD = f end,
  perf = { stats = function() return { scripts = { { name = "other", avg_ms = 1, max_ms = 25 }, { name = "quick", avg_ms = 2, max_ms = 3 } } } end },
  time = { clock = function() return NOW end },
  subtitle = { show = function(text) subs += 1; SHOWN = text; return 1 end },
  story = { is_mission_active = function() return W.mission end },
  storage = { get = function(k) return store[k] end, set = function(k, v) store[k] = v; return true end, remove = function(k) local h = store[k] ~= nil; store[k] = nil; return h end },
  menu = { sync = function(j) assert(#j < 16384, "menu too big: " .. #j); MENU = j; return true end, poll_cmd = function() local c = W.cmd; W.cmd = nil; return c end },
  native = { available = function() return true end, handle_valid = function(h) return type(h) == "string" and #h == 16 and h ~= id(0) end,
    call = function(n, sig, ...)
      assert(not drawing, "natives do not work while drawing")
      local e = N[n]; assert(e, "unknown native " .. n); assert(e[1] == sig or (n == "ENTITY::GET_ENTITY_MODEL" and sig == "h->u64"), "wrong signature for " .. n) -- half of a model's name is enough to compare it, but not to ask for its size
      local want = 0; for _ in string.gmatch(string.split(sig, "->")[1], "[^,]+") do want += 1 end
      assert(select("#", ...) == want, "wrong argument count for " .. n)
      if W.broken == n then error("boom") end
      if W.slow == n then NOW += 0.01 end
      if HANDLES then return HANDLES(e[2], ...) end
      return e[2](...) end },
  memory = { read = function(a, size)
    if type(a) == "number" then local mine = PROMPT_MEMORY and PROMPT_MEMORY(a, size); if mine then return mine end; return read_number(a, size) end
    local b = buffer.create(size)
    if a == "0x00007FFFFC82BA10" then ptr(b, 0, "0x0000000200000000"); buffer.writeu16(b, 8, 2); return b end
    for i, c in { J, L } do
      if a == string.format("0x00000002%08X", (i - 1) * 0x948) then buffer.writeu32(b, 0, c); ptr(b, 16, "0x0000000" .. (2 + i) .. "00000000"); buffer.writeu16(b, 24, #outfits(c)); return b end
      if a == "0x0000000" .. (2 + i) .. "00000000" then for k, o in outfits(c) do for q = 1, 4 do buffer.writeu32(b, (k - 1) * 16 + (q - 1) * 4, o[q]) end end; return b end
    end
    return nil end,
    write = function(at, v, size) if at >= 0x663000000 and at < 0x663010000 then assert(size == 12 and at % 0x100 == 0x40); PLACED = (PLACED or 0) + 1; SPOTS = SPOTS or {}; SPOTS[at] = v; local which = ROWS[(at - 0x663000000) // 0x100 + 1]; assert(which == nil or which.kind ~= 0x98E6E599, "D-pad right stays in the corner"); return end; assert(GRAB_WRITE, "nothing else writes"); GRAB_WRITE(at, v, size) end,
    run = function(at, a, b, list, c) if GRAB_RUN then local x = GRAB_RUN(at - 0x7FFFF4F80000, a, b, list, c); if x then return x end end; if at == 0x7FFFF4F80000 + 0xA335F0 then return if W.nopad then 0 else 0x640000000 end
      if at == 0x7FFFF4F80000 + 0x686700 then assert(W.lock == 1, 'the door is read under the lock'); return if DOOR_FLAGS then 0x660000000 else 0 end; if at == 0x7FFFF4F80000 + 0x7BA630 then return if DOOR_SORT then 0x661000000 else 0 end; if at == 0x7FFFF4F80000 + 0x4FBBE70 then return if DOOR_SORT then 0x662000000 else 0 end
      if at == 0x7FFFF4F80000 + 0x4B40 then W.lock = (W.lock or 0) + 1; return 0 end
      if at == 0x7FFFF4F80000 + 0x4D9DAB0 then W.lock -= 1; return 0 end
      local rva = at - 0x7FFFF4F80000
      if rva == 0xD35050 or rva == 0x526E340 then return if CAR_UNLOCK then 0x670000000 else 0 end
      if rva == 0x5071840 or rva == 0x46B5A90 or rva == 0x36E89E0 or rva == 0xD229D0 or rva == 0x384F830 or rva == 0xD92EB0 or rva == 0x53C60B0 or rva == 0x46B5A40 or rva == 0x1A57870 or rva == 0x50572A0 or rva == 0x5883EB0 or rva == 0x57F6890 then
        if CAR_UNLOCK and rva == 0x46B5A40 then CAR_UNLOCK.item_stopped = true end
        if CAR_UNLOCK and rva == 0x1A57870 then CAR_UNLOCK.full_unlocked = true end
        return 0
      end
      if rva == 0xD93A80 then if CAR_UNLOCK then CAR_UNLOCK.item_started = true; return 0x674000000 end; return 0 end
      if rva == 0xD22BB0 then if CAR_UNLOCK then CAR_UNLOCK.def = b end; return 0 end
      if rva == 0x417E10 then return 0x670000100 end
      if rva == 0xA9B3F48 or rva == 0x4303BC0 or rva == 0x36F5EE0 then if CAR_UNLOCK then CAR_UNLOCK.created = rva end; return 0x671000000 end
      if rva == 0x54BA4B0 then if CAR_UNLOCK then CAR_UNLOCK.added = true end; return 0 end
      if rva == 0x36F58F0 or rva == 0x36F47E0 then if CAR_UNLOCK then CAR_UNLOCK.aborted = rva end; return 0 end
      if rva == 0x12E5B40 then if CAR_UNLOCK then CAR_UNLOCK.deleted = true end; return 0 end
      if a >= 0x800000000 then assert(W.lock == 1); SET_BUTTON(a, b); return 1 end; assert(W.lock == 1 and at == 0x7FFFF4F80000 + 0x570FFE0 and a == 0x630000000 and b >= 0x10000 + 77 and b <= 0x10000 + 79 and W.prompt and W.prompt.button == 51, "only its own prompt's button"); W.prompt.button = b - 0x10000; return 1 end },
}
local function start(t) PRM = {}; fresh(t); MOD(BRIDGE) end
local up = 0
local function run(s) for _ = 1, math.ceil(s * 30) do ticks += 1; tick(1 / 30); up = if W.nones and W.open == 1 then up + 1 else 0; if up > 0 and up % 15 == 0 then P[ME].a, P[ME].b = nil, nil end end end
local function has(t) for _, l in log do if string.find(l, t, 1, true) then return true end end; return false end
local function check(ok, what) if not ok then print(table.concat(log, "\n")); error("FAILED: " .. what) end; print("ok  " .. what) end

-- drawing is left to the game: whatever you hold, the mod never makes the partner draw, put away or keep a gun
local function hands_off() return #sent == 0 and next(W.flag) == nil end
for _, theirs in { 0, 31, 32, 33 } do
  start(); P[PA].hand = if theirs > 0 then theirs else nil
  for _, mine in { 21, 22, 23, 0, 22, 0 } do P[ME].hand = if mine > 0 then mine else nil; run(3) end
  check(hands_off() and (P[PA].hand or 0) == theirs, "you draw, switch and put away, they hold " .. theirs .. ": the game decides, the mod does nothing")
end
start(); P[ME].hand = 21; run(3); P[PA].hand = 32; run(15); check(hands_off() and P[PA].hand == 32, "the game makes them draw the other gun: left alone")
do -- the full release: a new player has everything off, and no text calls a finished thing a test
  start("first run"); store.debugging = nil; start("keep settings"); run(3) -- the checks turn Debugging on themselves
  check(PAGE_ON == "fov_launcher ", "a new player: every switch on the page is off, only the launcher's field of view is used: " .. tostring(PAGE_ON))
  check(#PAGE_TEXTS > 2000 and not string.find(PAGE_TEXTS, "still being tested", 1, true), "no text on the page says that something is still being tested")
  check(#MENU > 2000 and not string.find(MENU, "still being tested", 1, true), "nor does one in VISE's menu")
end
start(); P[ME].hand = 22; run(3); check(hands_off() and not string.find(MENU, "Match my long gun", 1, true), "the old switch is gone, also for someone who had it on")

-- clothes: Lucia wears FD375F91 (501); her saved outfits in menu order: 501, 504, 503, 502. Jason (you) starts in 503.
local function wears(c) return tonumber(string.sub(body(c)[1], 1, -2)) end
local function you(o) W.body[W.me] = items_of(o) end
local function dress(known, set) start(); W.known = known; for k, v in set or {} do W[k] = v end; body(J); body(L); run(3); you(777); run(if W.dud then 20 else 8) end
local function untouched() for _, x in sent do if x == "on" then return false end end; return wears(L) == 501 end
dress({ [501] = true }); check(wears(L) == 504 and W.wear[L] == 0xFEFD631D, "you change at your car, police know her clothes: she wears the next outfit")
check(table.concat(sent, " ") == "load:504 stored on now", "loaded first, then the stored number, the clothes, the active number, once"); check(#W.flesh[L] == 40 and has("body has 40 items"), "and she still has her body"); check(has("3 seconds later Lucia wears 43 items") and has("0 of the body lost") and leaks() == 0, "the log says what she wears after, nothing is left behind")
dress({ [501] = true, [504] = true }); check(wears(L) == 503, "skips outfits the police know")
dress({}); check(untouched(), "police don't know her clothes: no change")
dress({ [501] = true, [777] = true }); check(untouched() and has("your partner stays as they are"), "police know your new clothes: she stays as she is")
dress({ [501] = true, [502] = true, [503] = true, [504] = true }); check(untouched() and subs == 1, "all known: no change, one message")
dress({ [501] = true }, { car = 60 }); check(untouched(), "changing at home, away from the car, does nothing")
dress({ [501] = true }, { car = 60, incar = { [ME] = true } }); check(wears(L) == 504, "changing from the driver's seat works")
dress({ [501] = true }, { lastcar = false, open = 1, page = 5 }); check(untouched(), "while the trunk wheel is still open, partner waits so scrolling doesn't reset"); W.open = 0; run(6); check(wears(L) == 504, "no last vehicle after a load, but the trunk wheel was open: works once closed")
start(); W.known = { [501] = true }; body(J); body(L); run(3); W.cut = true; run(1); you(777); run(3); check(untouched(), "during a cutscene nothing happens"); W.cut = false; run(8); check(wears(L) == 504, "but a change made while the trunk raised that flag still counts")
start(); W.known = { [501] = true }; body(J); body(L); run(3); W.body[J] = { "503a", "503b", "hat" }; run(6); check(untouched(), "a hat or mask is not an outfit")
start(); W.known = { [501] = true, [504] = true }; body(J); body(L); W.body[L], W.wear[L] = items_of(503), 0xE251A9C6; W.known[503] = true; run(3); you(777); run(8); check(wears(L) == 502, "starts after the outfit she wears")
start(); W.known = { [502] = true }; body(J); body(L); W.body[L], W.wear[L] = items_of(502), 0x9C0B9D3B; run(3); you(777); run(8); check(wears(L) == 501, "and goes round to the first")
dress({ [501] = true }, { aware = true }); check(untouched(), "waits while police can see her"); W.aware = false; run(5); check(wears(L) == 504, "changes once they can't")
dress({ [501] = true }, { aware = true }); run(70); W.aware = false; run(5); check(untouched(), "gives up after a minute")
dress({ [501] = true }, { incar = { [PA] = true } }); check(untouched(), "she sits in a vehicle: waits"); W.incar = {}; run(5); check(wears(L) == 504, "and changes once she is out")
start(); W.known = { [501] = true, [503] = true }; body(J); body(L); run(3); W.me = L; run(6); check(#sent == 0, "swapping character is not a clothes change")
dress({ [501] = true }, { mission = true }); check(untouched(), "nothing in a mission")
dress({ [501] = true }, { never = true }); run(4); check(untouched() and has("did not load in 5 seconds") and subs == 1 and leaks() == 0, "an outfit that never loads: given up after 5 seconds, one message")
dress({ [501] = true }, { refuse = true }); check(untouched() and subs == 1, "the game refuses to load it: one message")
dress({ [501] = true }, { dud = true }); check(has("clothes turned off") and subs == 1, "three outfits accepted but nothing changed: turned off, one message"); sent = {}; you(888); run(8); check(#sent == 0, "and not tried again")
dress({ [501] = true }, { flesh = { [L] = {} } }); check(untouched() and #sent == 0 and has("their body could not be read") and leaks() == 0, "her body can't be read: nothing is put on")
local kept = {}; for i = 1, 40 do kept[i] = "bodykept-" .. i end
dress({ [501] = true }, { flesh = { [L] = {} }, kept = kept }); check(wears(L) == 504 and #W.flesh[L] == 40 and W.flesh[L][1] == "bodykept-1" and has("(clean)"), "no body on her, but the game keeps one: she gets it back with the clothes")
dress({ [501] = true }, { kept = kept }); check(wears(L) == 504 and #W.flesh[L] == 40 and W.flesh[L][1] == "bodykept-1" and has("(clean)"), "prefers the clean stored body (0x3DB5F65A) over ped appearance so old outfit items cannot merge")
local full = { "504a", "504b", "504c" }; for i = 1, 40 do table.insert(full, "bodyfull-" .. i) end
dress({ [501] = true }, { kept = kept, custom_outfit = { [504] = full } }); check(wears(L) == 504 and #W.flesh[L] == 40 and W.flesh[L][1] == "bodyfull-1" and has("(full)"), "a full saved outfit (>= 20 items) skips BODY so extra BODY items never merge into it")
dress({ [501] = true, [502] = true, [503] = true }, { picky = "504b" }); check(untouched() and subs == 0 and leaks() == 0, "clothes that are not loaded (only candidate): nothing is put on, no message yet"); run(20); check(untouched() and has("1 items are not loaded") and subs == 1 and leaks() == 0, "still not there after 20 seconds: it says so and stops"); local n = #sent; run(30); check(#sent == n and n < 25, "and does not go on")
dress({ [501] = true }, { picky = "504b" }); run(5); check(wears(L) == 503 and has("skipping outfit 2") and subs == 0 and leaks() == 0, "unloaded slot is skipped after 4 seconds when another saved outfit is available, no error")
dress({ [501] = true, [502] = true, [503] = true }, { picky = "504b", picky_till = NOW_TICK() + 8 * 30 }); run(8); check(wears(L) == 504 and subs == 0 and leaks() == 0 and #W.flesh[L] == 40, "loaded a few seconds later: put on then, no message")
local real_items = items_of; items_of = function(o) return real_items(if o == 504 then 501 else o) end
dress({ [501] = true }, {}); run(6); check(not has("clothes turned off") and has("already wears, on to the next") and wears(L) ~= 501 and wears(L) ~= 504 and subs == 0 and leaks() == 0, "the next outfit is the same clothes: goes on to the one after it, no error")
items_of = real_items
-- empty saved outfit slot is skipped instead of looping forever; ExtendedShops live handle via _GET_HANDLE_OF_PERSCHAR_OUTFIT is used
dress({ [501] = true }, { empty_outfit = { [504] = true } }); check(wears(L) == 503 and has("saved slots:") and subs == 0 and leaks() == 0, "empty saved outfit slot is skipped, picks next non-empty saved outfit")
dress({ [501] = true }, { empty_outfit = { [504] = true }, ext_handle = { [0xFEFD631D] = 555 } }); check(wears(L) == 555 and subs == 0 and leaks() == 0, "ExtendedShops live handle from _GET_HANDLE_OF_PERSCHAR_OUTFIT is used")
dress({ [501] = true }, { displace = { ["504b"] = "504a" } }); check(wears(L) == 504 and has("replaced by another item in the same outfit") and subs == 0 and leaks() == 0, "item accepted then displaced by another item in the same outfit is not treated as unloaded")
dress({ [501] = true }, { eats = true }); check(has("the body did not stay on") and string.find(SHOWN, "load your last save", 1, true) ~= nil, "the body is lost all the same: turned off, and told to load the save"); sent = {}; you(888); run(8); check(#sent == 0, "and not tried again")
start(); W.known = { [501] = true }; body(J); body(L); run(3); W.never = true; you(777); run(3); check(leaks() == 1, "while loading it holds one"); UNLOAD("reload"); check(leaks() == 0, "a reload of the mod lets it go")
start(); W.known = { [501] = true }; body(J); body(L); run(3); W.never = true; you(777); run(3); W.swap = true; run(1); check(leaks() == 0, "so does a character swap"); W.swap = false
start(); W.extra = 200; W.known = { [501] = true, [502] = true, [503] = true, [504] = true }; body(J); body(L); run(3); you(777); run(8); check(W.wear[L] == 0x5AFE0001, "finds outfits added by More Saved Outfits, with 200 of them")
start(); check(string.find(MENU, "Change partner's outfit now", 1, true) ~= nil and not string.find(MENU, "Saved outfit 1", 1, true), "the menu has the button, and no outfit lists any more")

-- the trunk wheel. Tiles: focus 6 = left = slot 1, focus 4 = bottom = slot 2.
local HIND, VERRO, EMPTY = 0x01B42DD9, 0x218CBD7D, 0xB46B86D2
local function wheel(focus, item, page) W.open, W.page, W.focus, W.item = 1, page or 5, focus, item; run(0.4) end
local function shut() W.open, W.page, W.focus, W.item = 0, 0, 10, 0; run(0.4) end
local function tap() W.tri = true; tick(1 / 30); W.tri = false; run(0.4) end
local function live(text) for _, d in DRAWN do if d[1] == "hint" and not d[6] and (text == nil or string.find(d[2], text, 1, true)) then return d end end; return nil end
local function drawn(kind, text) for _, d in DRAWN do if d[1] == kind and (text == nil or string.find(string.upper(tostring(d[2])), text, 1, true)) then return d end end; return nil end
local function chose(who, one, two) return store["slot1_" .. who] == one and store["slot2_" .. who] == two end

for _, c in { { J, "Jason", "Lucia" }, { L, "Lucia", "Jason" } } do
  local who, other = c[2], c[3]
  start(); W.me = c[1]; run(1); wheel(6, HIND); tap(); check(chose(who, "01B42DD9", nil), who .. ": Triangle on the left tile sets slot 1")
  wheel(4, VERRO); tap(); check(chose(who, "01B42DD9", "218CBD7D"), who .. ": Triangle on the bottom tile sets slot 2 and leaves slot 1")
  check(chose(other, nil, nil), who .. ": the other character's guns are not touched")
  wheel(6, 0xA015); tap(); check(chose(who, "0000A015", "218CBD7D"), who .. ": another gun replaces that slot's choice")
  wheel(6, VERRO); tap(); check(chose(who, "218CBD7D", nil), who .. ": the other slot's choice moves here and leaves that slot empty")
  tap(); check(chose(who, nil, nil), who .. ": Triangle on the choice clears it")
end
start(); run(1); wheel(6, HIND); W.tri = true; tick(1 / 30); W.tri = false; run(3); check(chose("Jason", "01B42DD9", nil), "one press counts once")
start(); run(1); wheel(6, HIND); W.focus, W.item, W.tri = 4, VERRO, true; tick(1 / 30); W.tri = false; W.focus, W.item = 6, HIND; tick(1 / 30); check(chose("Jason", nil, "218CBD7D"), "a press uses what is highlighted now, not a moment ago")
for _, c in { { "empty slot", 6, EMPTY }, { "nothing highlighted", 6, 0 }, { "pistol", 0, 0xA017 }, { "a long gun in another tile", 2, HIND } } do
  start(); run(1); wheel(c[2], c[3]); tap(); check(chose("Jason", nil, nil) and not live(), "Triangle does nothing: " .. c[1]) end
for _, incar in { false, true } do
  start(); W.incar[ME] = incar; run(1); wheel(6, HIND, 4); tap(); check(chose("Jason", nil, nil) and #DRAWN == 0, "normal wheel" .. (if incar then " in a car" else "") .. ": Triangle changes nothing and nothing is drawn") end
start(); run(1); wheel(6, HIND); shut(); W.item = HIND; tap(); check(chose("Jason", nil, nil) and #DRAWN == 0, "wheel closed, its last gun still set: nothing")
start(); W.objects = false; run(1); wheel(6, HIND); tap(); check(chose("Jason", nil, nil) and #DRAWN == 0, "wheel data not found: nothing")
start(); run(1); W.swap = true; wheel(6, HIND); tap(); check(chose("Jason", nil, nil), "nothing during a character swap")
start(); W.cut = true; run(1); wheel(6, HIND); tap(); check(chose("Jason", "01B42DD9", nil), "a cutscene flag at the trunk does not block the button")
start("first run"); run(1); wheel(6, HIND); tap(); check(chose("Jason", nil, nil) and #DRAWN == 0, "the trunk switch off: no button, nothing drawn")
start(); store.pick1_Lucia, store.pick2_Lucia, store.long_Lucia = "0000A022", "0000A020", "0000A022 0000A020"; W.me = L; run(1); wheel(6, HIND); check(drawn("hint", "SET AS PREFERRED") ~= nil and not live("QUICK EQUIP"), "choices saved by 0.4 are ignored")

-- reading the wheel's data must not make the game stutter: milliseconds a read, measured in the game
local COST = { [3] = 10, [4] = 2.4, [5] = 0.9 } -- pool, names, entries. A handle is 1.5, an object 0.12
local function cost(s) READS = {}; run(s); local ms = 0; for i, n in READS do ms += n * (COST[i] or (if i < 3 then 0.05 elseif i % 2 == 0 then 1.5 else 0.12)) end; return ms / s end
start(); run(3); local idle = cost(20); check(idle < 8, string.format("wheel closed: %.1f ms of reading a second", idle))
local worst = 0; for _ = 1, 30 * 30 do worst = math.max(worst, cost(1 / 30) / 30) end; check(worst < 3, string.format("wheel closed: never more than %.1f ms at once", worst))
W.open, W.page, W.focus, W.item = 1, 5, 6, HIND; worst = 0; for _ = 1, 30 do worst = math.max(worst, cost(1 / 30) / 30) end; check(worst < 8, string.format("opening the wheel: never more than %.1f ms at once", worst))
local busy = cost(4); check(busy < 40, string.format("wheel open: %.1f ms of reading a second", busy))
start(); W.objects = false; run(3); idle = cost(20); check(idle < 8, string.format("wheel not there yet: %.1f ms of reading a second", idle))
W.objects = true; W.open, W.page, W.focus, W.item = 1, 5, 6, HIND; run(1); tap(); check(chose("Jason", "01B42DD9", nil), "and it is found once it is there")
shut(); run(1); W.moved = 0x1000000; wheel(4, VERRO); tap(); check(chose("Jason", "01B42DD9", "218CBD7D"), "found again when the game moved it")
shut(); run(1); W.handles = 4; wheel(6, 0xA015); tap(); check(chose("Jason", "0000A015", "218CBD7D"), "and when the wheel was made anew"); 

-- what is drawn
local function stars() local on = ""; for _, x in DRAWN do if x[1] == "icon" and x[2] == "star" then on ..= if x[3] < (W.wide or 1920) / 2 - 200 then "L" else "B" end end; return on end
local function star() return if #stars() == 1 then drawn("icon", "STAR") else nil end
start(); run(1); wheel(2, 0x5595784F); check(not star() and drawn("hint", "SET AS PREFERRED") and drawn("hint", "QUICK EQUIP") and not live(), "no choices: no star, both buttons are grey")
wheel(6, HIND); check(live("SET AS PREFERRED") and not live("QUICK EQUIP") and not drawn("text", "PREFERRED FOR") and not star(), "a long gun highlighted: the hint offers to set it, no star")
tap(); check(live("CLEAR PREFERRED") and live("QUICK EQUIP") and drawn("text", "PREFERRED FOR SLOT 1"), "after the press: middle text and hint change")
local left = star(); check(left and left[3] > 574 and left[3] + 18 < 612 and left[4] > 466 and left[4] + 18 < 500, "and a star in the corner of the left tile")
check(not drawn("text", "KOZLOV HIND") and not drawn("text", "NO PREFERRED"), "no bar with a name any more")
wheel(4, HIND); check(drawn("hint", "SET AS PREFERRED") and not drawn("text", "PREFERRED FOR") and stars() == "L", "slot 1's gun highlighted in slot 2: it can be set here, the only star is on the left tile")
wheel(4, VERRO); tap(); local bottom; for _, x in DRAWN do if x[1] == "icon" and x[3] > 800 then bottom = x end end
check(drawn("text", "PREFERRED FOR SLOT 2") and stars() == "LB" and bottom[3] > 865 and bottom[3] + 18 < 903 and bottom[4] > 738 and bottom[4] + 18 < 772, "slot 2 says slot 2, both tiles have their star")
wheel(2, 0x5595784F); check(stars() == "LB", "highlighting another part of the wheel: both stars stay")
wheel(6, 0xA015); check(stars() == "B", "another gun in the left tile: its star goes"); wheel(2, 0x5595784F); check(stars() == "B", "and stays away when you move on"); wheel(6, HIND); check(stars() == "LB", "scrolled back: it returns")
wheel(6, EMPTY); check(stars() == "B" and not live("SET AS") and not live("CLEAR") and live("QUICK EQUIP"), "an empty slot highlighted: no star there, only quick equip is lit")
local set, equip = drawn("hint", "SET AS"), drawn("hint", "QUICK EQUIP"); check(set[4] == 1029 and equip[4] == 1029 and equip[3] == 1035 and set[3] == 785, "both buttons are in the game's bottom row, left of its own, side by side")
wheel(6, HIND); wheel(4, EMPTY); wheel(6, HIND); W.wide = 2560; run(0.4); check(drawn("hint", "QUICK EQUIP")[3] == 1675, "the row follows the right edge of a wider screen"); check(star()[3] == left[3] + 320, "the star follows the middle of a wider screen"); W.wide = nil
W.tab = 0; run(0.4); check(#DRAWN == 0, "nothing on the items tab"); W.tab = 1
shut(); check(#DRAWN == 0, "nothing drawn once the wheel is closed")
start(); W.mine = { 21, 22, 24 }; P[ME].a, P[ME].b = 21, 22; store.slot1_Jason, store.slot2_Jason = "0000A015", "0000A016"; run(4); wheel(2, 0x5595784F); check(stars() == "LB", "opened while you carry both: both stars at once, nothing needs to be highlighted")
P[ME].a, P[ME].b = nil, nil; run(1); check(stars() == "", "both stowed: no stars"); shut(); P[ME].a = 24; run(4); wheel(2, 0x5595784F); check(stars() == "", "carrying another gun: no star")
shut(); P[ME].a, P[ME].b = 22, 21; run(4); wheel(2, 0x5595784F); check(stars() == "LB", "on the body the other way round, in the right tiles: both stars, without hovering")
shut(); run(1); wheel(2, 0x5595784F); check(stars() == "LB", "closed and opened again: the same")
shut(); store.slot1_Jason, store.slot2_Jason = "0000A016", "0000A015"; P[ME].a, P[ME].b = nil, nil; run(6); W.open, W.page = 1, 4; run(0.5); shut(); P[ME].a, P[ME].b = 21, 22; run(2); wheel(2, 0x5595784F); check(stars() == "LB", "a pair against the list's order, with the plugin: both stars, without hovering")
shut(); store.slot1_Jason, store.slot2_Jason = "0000A015", "0000A016"; run(1); wheel(2, 0x5595784F); check(stars() == "", "choices swapped, guns still in the old tiles: no stars, neither is right")
wheel(6, 0xA015); wheel(4, 0xA016); check(stars() == "LB", "put right by hand: both"); shut(); run(1); wheel(2, 0x5595784F); check(stars() == "LB", "and still after closing")
wheel(4, EMPTY); W.focus, W.item = 6, 0xA016; run(0.4); W.focus = 4; tick(1 / 30); check(stars() == "", "moving to a tile while the game still notes the last one's gun: no false star")
start("no kit"); run(1); wheel(6, HIND); tap(); check(chose("Jason", "01B42DD9", nil) and subs == 1, "without the kit the button still works and says so")

-- the button's picture
-- Which way the game turns a tilted piece is not known: the first triangle came out wrong in game. So nothing may depend on it:
-- half a turn is the same both ways, and so is a square on its corner.
local function pointing_up() local n = 0; for _, d in DRAWN do if d[1] == "shape" and d[2] == "tri_down" and d[8] == 180 then n += 1 end end; return n == 2 end
local function safe_turns()
  for _, d in DRAWN do
    if d[1] == "line" and d[2] ~= d[4] and d[3] ~= d[5] then return false end
    if d[1] == "shape" and not (d[8] == nil or d[8] == 0 or d[8] == 180) then return false end
    if d[1] == "rect" and d[7] and not (d[7] == 45 and d[4] == d[5]) then return false end
  end
  return true
end
local function button(o) start(); for k, v in o do W[k] = v end; run(1); wheel(6, HIND); run(0.3); local h = drawn("hint", "SET AS PREFERRED"); return h and h[5], h and h[5] == "triangle" and pointing_up() end
local function triangle() local h = drawn("hint", "PREFERRED"); return h ~= nil and h[5] == "triangle" end
for _, pad in { "dualsense", "dualshock", "generic" } do local name, up = button({ pad = pad }); check(name ~= "btn_y" and up, pad .. ": a triangle that points up"); check(safe_turns(), pad .. ": nothing depends on which way the game turns it") end
for _, pad in { "xbox", "nintendo" } do local name, lines = button({ pad = pad }); check(name == "btn_y" and not lines, pad .. ": the game's Y") end
local function keycap() for _, d in DRAWN do if d[1] == "text" and d[2] == "F" then return true end end; return false end
local name, lines = button({ pad = "none" }); check(name ~= "btn_y" and not lines and keycap(), "no controller: the F key"); check(safe_turns() and drawn("shape", "CHEVRON_LEFT") ~= nil, "and the left arrow points left, whichever way the game turns things")
button({}); W.keys.W = true; run(0.3); W.keys.W = nil; run(0.5); check(keycap() and not triangle(), "controller plugged in but keys used: the F key")
W.buttons.DPAD_LEFT = true; run(0.3); W.buttons.DPAD_LEFT = nil; run(0.3); check(triangle() and pointing_up() and not keycap() and drawn("hint", "QUICK EQUIP")[5] == "ps_left", "back to the controller: the triangle again")
button({ pad = "xbox" }); W.keys.W = true; W.buttons.DPAD_LEFT = true; run(0.5); check(keycap(), "a key that also presses a controller button is a key")
start(); W.pad = "none"; run(1); wheel(6, HIND); W.keys.F = true; tick(1 / 30); W.keys.F = nil; run(0.4); check(chose("Jason", "01B42DD9", nil), "F sets it too")
local function arrow() local n = 0; for _, d in DRAWN do if d[1] == "round" then n += 1 end end; return n == 4 end
check(arrow(), "two key pictures: F and the left arrow")

-- D-pad left, quick equip: your own preferred guns come out of the trunk
local function quick() W.buttons.DPAD_LEFT = true; tick(1 / 30); W.buttons.DPAD_LEFT = nil; run(0.4) end
local function equip() quick(); shut(); run(1) end
local function mine(one, two) start(); W.mine = { 21, 22, 24 }; P[ME].a, P[ME].b = nil, nil; P[PA].a, P[PA].b = nil, nil; store.slot1_Jason, store.slot2_Jason = one, two; run(4) end
mine("0000A015", "0000A016"); W.nones = true; wheel(6, 0); quick(); run(3); check(#sent == 0, "the wheel is open: the game would put the guns back, so nothing yet")
shut(); run(3); check(P[ME].a == 21 and P[ME].b == 22 and #sent == 2, "one press: both your preferred guns come out when you close it, once, and stay")
check(chose("Jason", "0000A015", "0000A016"), "and it changes no choice")
mine("0000A015", "0000A016"); store.slot1_Lucia, store.slot2_Lucia = "0000A022", "0000A020"; wheel(6, 0); quick(); shut(); run(5); check(P[PA].a == 34 and P[PA].b == 32, "your partner then takes theirs; no gun needs to be highlighted")
mine("0000A015", "0000A016"); P[ME].a = 24; run(4); sent = {}; wheel(6, 0); equip(); check(P[ME].a == 24 and P[ME].b == 22 and sent[1] == "take:22", "a slot in use is left alone, the empty one is filled")
mine("0000A015", "0000A016"); P[ME].a, P[ME].b = 21, 22; run(4); sent = {}; wheel(6, 0); check(drawn("hint", "EQUIPPED") and not live("EQUIP"), "already carrying them: the button says so and is grey"); equip(); check(#sent == 0, "and does nothing")
mine("0000A015", "0000A016"); wheel(6, 0); check(live("QUICK EQUIP"), "guns to take: the button is lit"); quick(); check(drawn("hint", "EQUIPS WHEN YOU CLOSE") and not live("QUICK"), "after the press the button says when")
quick(); quick(); shut(); run(1); check(#sent == 2, "pressing again meanwhile doesn't ask twice"); wheel(6, 0); check(drawn("hint", "EQUIPPED") ~= nil, "opened again: they are on you"); shut(); run(1); check(#sent == 2, "closing it again asks for nothing")
mine("0000A015", "0000A016"); wheel(6, 0); quick(); W.swap = true; shut(); run(1); W.swap = false; run(2); check(#sent == 0, "swapped character meanwhile: forgotten")
mine("0000A015", "0000A016"); wheel(6, 0); quick(); W.page = 4; run(1); check(#sent == 0, "another page of the wheel: still waits"); shut(); run(1); check(#sent == 2, "and comes when it closes")
mine("0000A01A", nil); wheel(6, 0); equip(); check(#sent == 0 and subs == 1, "a gun you don't own: a message")
mine(nil, nil); wheel(6, HIND); check(not live("QUICK EQUIP"), "no choices: quick equip is grey"); equip(); check(#sent == 0 and chose("Jason", nil, nil), "no choices: it does nothing")
mine("0000A015", nil); wheel(6, HIND); W.tri = true; run(2); W.tri = false; run(0.4); shut(); run(1); check(#sent == 0 and chose("Jason", "01B42DD9", nil), "holding Triangle takes nothing any more, it only sets the gun")
mine("0000A015", "0000A016"); wheel(6, HIND); W.buttons.DPAD_LEFT = true; run(4); W.buttons.DPAD_LEFT = nil; shut(); run(1); check(#sent == 2, "D-pad left held down still counts once")
mine("0000A015", "0000A016"); W.pad = "none"; wheel(6, HIND); W.keys.LEFT = true; tick(1 / 30); W.keys.LEFT = nil; run(0.4); shut(); run(1); check(#sent == 2, "the left arrow key does it too")
mine("0000A015", nil); W.actions = { INPUT_HUD_QUICK_SELECT_TRAY_LEFT = true }; wheel(6, HIND); quick(); check(has("the game also sees INPUT_HUD_QUICK_SELECT_TRAY_LEFT"), "the log says what the game does with that press")
mine("0000A015", nil); W.tri, W.buttons.DPAD_LEFT = true, true; run(0.3); wheel(6, HIND); run(1); W.tri, W.buttons.DPAD_LEFT = false, nil; run(0.4); shut(); run(1); check(#sent == 0 and chose("Jason", "0000A015", nil), "a press from before the wheel opened does not count")
mine("0000A015", nil); wheel(6, HIND, 4); equip(); check(#sent == 0, "nothing in the normal wheel")

-- The wheel's tiles, by the game's rule: when a wheel opens, tiles of guns that are gone are cleared, then new guns go in the first
-- free tile in the order of the gun list. Left before bottom, or with the plugin bottom before left while "bottom_first" is set.
local tiles, was = {}, 0
local function play(s) for _ = 1, math.ceil(s * 30) do tick(1 / 30)
  if W.open == 1 and was == 0 then local a, b = P[ME].a, P[ME].b; local x, y = 1, 2; if store.bottom_first then x, y = 2, 1 end
    for t = 1, 2 do if tiles[t] ~= a and tiles[t] ~= b then tiles[t] = nil end end
    for _, g in W.mine do if (g == a or g == b) and tiles[1] ~= g and tiles[2] ~= g then if tiles[x] == nil then tiles[x] = g else tiles[y] = g end end end end
  was = W.open end end
local function look() W.open, W.page, W.focus = 1, 5, 0; play(0.4); W.open = 0; play(0.4) end
local function tile_test(one, two, wait) mine(one, two); tiles, was = {}, 1; wheel(6, 0); quick(); W.open = 0; play(wait or 3); look() end
tile_test("0000A015", "0000A016"); check(tiles[1] == 21 and tiles[2] == 22 and store.bottom_first == nil, "choices in the order of the gun list: each in its own tile, the plugin is not asked for")
tile_test("0000A016", "0000A015"); check(tiles[1] == 22 and tiles[2] == 21 and #sent == 2, "choices against the order of the gun list: each in its own tile")
tile_test("0000A016", "0000A015", 0.7); check(tiles[1] == 22 and tiles[2] == 21, "also when the wheel is opened again at once")
play(8); tiles = {}; look(); check(store.bottom_first == true and tiles[1] == 22 and tiles[2] == 21, "and when the game builds the tiles again, as after a load")
P[ME].a, P[ME].b = 24, nil; play(1); check(store.bottom_first == false, "other guns on you: the game's own order again")
P[ME].a, P[ME].b = 21, 22; play(1); check(store.bottom_first == true, "the two you chose, taken by hand: asked for again"); W.me = L; play(1); check(store.bottom_first == false, "playing the other character: not asked for")
W.me = J; play(1); check(store.bottom_first == true, "and back"); store.slot1_Jason, store.slot2_Jason = "0000A015", "0000A016"; play(1); check(store.bottom_first == false, "choices swapped: not needed any more")

-- trunk: a, b = long guns on the body, slot 1 and 2. Everything she owns is 31, 32 (long), 33 (pistol), 34, 35 (long).
local function trunk(o) start(); store.slot1_Lucia, store.slot2_Lucia = "0000A022", "0000A020"; P[PA].a, P[PA].b = nil, nil; P[ME].a, P[ME].b = nil, nil; for k, v in o or {} do W[k] = v end; run(4) end
local function none(o) trunk(o); store.slot1_Lucia, store.slot2_Lucia = nil, nil end
trunk(); P[ME].a = 21; run(4); check(#sent == 1 and sent[1] == "take:34" and has("Lucia took out 1"), "you take one into slot 1: she takes her slot 1 choice")
trunk(); P[ME].b = 22; run(4); check(#sent == 1 and sent[1] == "take:32", "you take one into slot 2: she takes her slot 2 choice")
trunk(); P[ME].a, P[ME].b = 21, 22; run(4); check(#sent == 2 and sent[1] == "take:34" and sent[2] == "take:32", "you take two: she takes both choices")
trunk(); P[PA].a, P[PA].b = 32, 34; run(1); P[ME].a, P[ME].b = 21, 22; run(3); check(#sent == 0, "she carries them the other way round: nothing taken")
trunk(); P[ME].a = 21; run(0.6); P[ME].b = 22; run(4); check(#sent == 2 and sent[1] == "take:34" and sent[2] == "take:32", "taking two one after the other still asks once")
trunk(); P[PA].a = 31; run(1); P[ME].a = 21; run(4); check(#sent == 1 and sent[1] == "take:34", "she carries another gun: she still takes her choice")
trunk(); P[PA].a, P[PA].b = 31, 35; run(1); P[ME].a = 21; run(4); check(#sent == 0 and subs == 0, "she has no room: nothing happens")
trunk({ owned = { 31, 33 } }); store.last1_Lucia = "0000A01F"; P[ME].a = 21; run(4); check(#sent == 1 and sent[1] == "take:31", "a choice she no longer has is skipped for the gun carried last")
none(); P[PA].a, P[PA].b = 35, 31; run(1); P[PA].b = nil; run(1); P[PA].a = nil; run(1); P[ME].a, P[ME].b = 21, 22; run(4); check(#sent == 2 and sent[1] == "take:35" and sent[2] == "take:31", "no choices: the guns she carried last, by slot")
none(); store.last2_Lucia = "0000A01F"; P[ME].a = 21; run(4); check(#sent == 0, "a gun carried last in slot 2 is not used for slot 1")
none(); P[ME].a = 21; run(4); check(#sent == 0 and subs == 1 and SHOWN == "Choose Lucia's guns: play as Lucia and press Triangle in the trunk", "nothing chosen: she takes nothing, you are told how to choose")
start(); P[PA].a, P[PA].b = nil, nil; run(4); P[ME].hand = 21; run(3); P[ME].hand = nil; run(5); P[ME].hand = 22; run(3); check(not has("you took out"), "drawing guns you already carry is not taking one out")
trunk({ mission = true }); P[ME].a = 21; run(4); check(#sent == 0, "trunk: nothing during a mission")
trunk({ dist = 40 }); P[ME].a = 21; run(4); check(#sent == 0, "trunk: nothing when she is far away"); W.dist = 3; run(4); check(#sent == 1, "but she takes it when she catches up")
trunk({ lost = true }); P[ME].a = 21; run(12); check(#sent == 1 and subs == 1 and has("no more long guns"), "accepted but nothing came: asked once, one message")

-- you stow one gun: they stow the one of the same slot
local function stow(o) start(); for k, v in o or {} do W[k] = v end; run(4); wheel(6, 0xA015) end
stow(); P[ME].a = nil; run(1); shut(); run(4); check(#sent == 1 and sent[1] == "stow:31" and P[PA].b == 32 and has("still owned"), "you stow slot 1: they stow slot 1 and keep slot 2")
stow(); P[ME].b = nil; run(1); shut(); run(4); check(#sent == 1 and sent[1] == "stow:32" and P[PA].a == 31, "you stow slot 2: they stow slot 2 and keep slot 1")
stow(); P[ME].a = nil; P[ME].b = nil; run(1); P[PA].a, P[PA].b = nil, nil; shut(); run(6); check(#sent == 0, "you stow both: the game has them do it")
stow(); P[ME].a = nil; P[ME].b = nil; shut(); run(8); check(#sent == 2, "and if it does not, they do")
stow(); P[PA].a = nil; P[ME].a = nil; run(1); shut(); run(4); check(#sent == 0, "their slot is empty: nothing")
start(); store.slot1_Lucia = "0000A020"; run(4); wheel(6, 0xA015); P[ME].a = nil; run(1); shut(); run(4); check(#sent == 1 and sent[1] == "stow:32", "their choice for that slot goes, wherever they carry it")
stow(); P[ME].a = 24; run(1); shut(); run(5); check(P[PA].a == 31, "swapping a gun is not stowing one")
stow(); P[ME].a = nil; run(1.2); P[ME].a = 21; run(5); check(P[PA].a == 31, "stowed and taken back at once: they keep theirs")
start(); run(4); P[ME].a = nil; run(6); check(#sent == 0, "dropping a gun away from the trunk is not stowing it")
start(); run(4); wheel(6, 0xA015, 4); P[ME].a = nil; shut(); run(6); check(#sent == 0, "nor in the normal wheel")
start(); run(4); P[ME].hand, P[PA].hand = 21, 31; run(3); wheel(6, 0xA015); P[ME].hand = nil; P[ME].a = nil; run(1); shut(); run(5); check(#sent == 1 and sent[1] == "stow:31" and P[PA].hand == nil, "also when both of you were holding them")
stow({ dist = 40 }); P[ME].a = nil; run(1); shut(); run(4); check(#sent == 0, "nothing while they are far away"); W.dist = 3; run(3); check(#sent == 1, "but once they are back")
stow({ owned = { 32, 33 } }); P[ME].a = nil; run(1); shut(); run(5); check(#sent == 0, "a gun that is not in their list is never asked for")
stow({ eaten = true }); P[ME].a = nil; run(1); shut(); run(4); check(subs == 1 and has("GONE"), "a gun that got lost is reported"); sent = {}; wheel(6, 0xA016); P[ME].b = nil; run(1); shut(); run(5); check(#sent == 0, "and it is not tried again")
stow(); W.swap = true; P[ME].a = nil; run(1); W.swap = false; shut(); run(5); check(#sent == 0, "a character swap forgets it")

-- noticing the trunk
trunk({ lastcar = false }); wheel(6, 0xA015); shut(); run(0.5); P[ME].a = 21; run(4); check(#sent == 1, "no last vehicle (just loaded a save): the trunk wheel is enough")
trunk({ lastcar = false }); wheel(6, 0xA015); P[ME].a = 21; run(4); check(#sent == 1, "also when the gun appears before the wheel closes")
trunk({ lastcar = false }); P[ME].a = 21; run(4); check(#sent == 0 and has("not counted"), "a gun from the ground does not count, and the log says why")
trunk({ car = 60 }); P[ME].a = 21; run(4); check(#sent == 0 and has("not counted"), "nor away from your car")
trunk({ lastcar = false }); wheel(6, 0xA015); shut(); run(8); P[ME].a = 21; run(4); check(#sent == 0, "nor long after the wheel closed")
trunk({ lastcar = false }); wheel(6, 0xA015, 4); shut(); P[ME].a = 21; run(4); check(#sent == 0, "the normal wheel is not the trunk")
trunk({ lastcar = false }); wheel(6, 0xA015); shut(); W.cut = true; run(1); P[ME].a = 21; run(0.5); W.cut = false; run(4); check(#sent == 1, "a cutscene flag just before the gun appears does not hide it")
trunk({ lastcar = false }); wheel(6, 0xA015); shut(); W.cut = true; run(9); P[ME].a = 21; W.cut = false; run(4); check(#sent == 1, "even a long one")
trunk(); P[ME].a = 21; run(4); sent = {}; W.cut = true; run(9); W.cut = false; P[PA].a = nil; run(4); check(#sent == 0, "guns you already had are not new after a cutscene")
trunk(); W.swap = true; run(1); W.me = L; W.swap = false; P[ME].a = 21; run(4); check(#sent == 0, "a character swap starts afresh")
trunk(); W.me = L; P[ME].a = 21; run(4); check(#sent == 0, "even when the swap itself was not seen")
start(); run(1); check(not string.find(MENU, "better_crims_guns", 1, true) and not string.find(MENU, "better_crims_lucia", 1, true), "the gun pages and the outfit pages are gone")
start(); W.broken = "PED::_GET_PED_BLACKBOARD_SCRIPT_HASH"; P[PA].a, P[PA].b, P[ME].a = nil, nil, nil; store.slot1_Lucia = "0000A022"; run(1); wheel(6, HIND); shut(); P[ME].a = 21; run(4); check(has("wheel turned off") and sent[1] == "take:34", "a failing wheel leaves the trunk part working")

-- menu
start("first run"); W.known = { [501] = true }; P[PA].a, P[PA].b, P[ME].a = nil, nil, nil; body(J); body(L); run(4); P[ME].a = 21; you(777); run(8); check(#sent == 0, "does nothing on first install until you turn it on")
start(); store.slot1_Lucia = "0000A022"; P[PA].a, P[PA].b, P[ME].a = nil, nil, nil; run(4); W.cmd = '{"session":"a","seq":1,"menu_id":"better_crims","item_id":"trunk","type":"toggle","value":false}'; run(0.2)
P[ME].a = 21; run(4); check(#sent == 0 and store.trunk == false, "the trunk switch turns the trunk part off")
W.known = { [501] = true }; body(J); body(L); run(3); you(777); run(8); check(wears(L) == 504, "clothes still work with the trunk part off")
start("keep settings"); P[ME].a = nil; run(4); P[ME].a = 21; run(4); check(#sent == 0, "the switch is remembered after a restart")
local function press() W.cmd = '{"session":"b","seq":1,"menu_id":"better_crims","item_id":"dress","type":"action"}'; run(6) end
start(); store.clothes = false; body(L); press(); check(wears(L) == 504 and W.wear[L] == 0xFEFD631D, "the menu button: she puts on her next outfit, also when the police don't know her clothes")
W.cmd = '{"session":"b","seq":2,"menu_id":"better_crims","item_id":"dress","type":"action"}'; run(6); check(wears(L) == 503, "pressed again: the one after that")
start(); body(L); W.partner = false; press(); check(untouched() and subs == 1, "the button without a partner: a message")
start(); body(L); W.dud = true; press(); run(12); check(has("clothes turned off"), "the button, nothing changes: turned off"); W.dud = false; W.cmd = '{"session":"b","seq":2,"menu_id":"better_crims","item_id":"dress","type":"action"}'; run(6); check(wears(L) ~= 501, "and pressing it again tries again")

-- loot bags
local function bags(list, set) start(); store.loot = true; start("keep settings"); store.loot = true; for k, v in set or {} do W[k] = v end; W.bags = list; run(2) end
local function gave() local n = 0; for _, x in sent do if x == "give" then n += 1 end end; return n end
local function fill(n, item, many) W.bags[n].loot = { { item, many } } end
bags({ [50] = { on = ME, at = "left", loot = {} } }); check(has("bag, left hand: 0.0% full"), "an empty bag is seen")
fill(50, 0xB001, 51); run(6); check(gave() == 0 and has("96.9% full"), "nearly full: nothing")
fill(50, 0xB001, 52); run(3); check(gave() == 1 and W.bags[50].on == PA and has("your partner has the bag, left hand, 98.8% full"), "52 x 1900 = 98800, the game's own limit: handed over, once")
run(20); check(gave() == 1, "and nothing more after that")
bags({ [50] = { on = ME, at = "left", loot = { { 0xB003, 1 } } } }); run(20); check(gave() == 0 and has("100.0% full") and has("first seen"), "a bag that is already full when you get it: nothing")
W.bags[50].at = "back"; run(3); W.bags[50].at = "right"; run(10); check(gave() == 0, "also when it goes to your back and to your hand again")
W.bags = {}; run(20); W.bags = { [50] = { on = ME, at = "left", loot = { { 0xB003, 1 } } } }; run(10); check(gave() == 0, "dropped and picked up again, full: nothing")
W.bags[51] = { on = PA, at = "left", loot = {} }; run(3); fill(51, 0xB003, 1); run(10); check(gave() == 0, "your partner fills theirs: nothing")
bags({ [50] = { on = ME, at = "left", loot = {} }, [51] = { on = ME, at = "back", loot = { { 0xB003, 1 } } } }); run(5); fill(50, 0xB003, 1); run(3); check(gave() == 1 and W.bags[50].on == PA and W.bags[51].on == ME, "a full one on your back stays there; the one you just filled goes")
bags({ [50] = { on = ME, at = "left", loot = { { 0xB002, 12 } } } }); W.bags[50].loot = { { 0xB002, 12 }, { 0xB004, 28 } }; run(3); check(gave() == 1, "different kinds of loot are added up")
bags({ [50] = { on = ME, at = "left", loot = { { 0xB005, 5 }, { 0xB001, 40 } } } }); W.bags[50].loot = { { 0xB005, 5 }, { 0xB001, 19 }, { 0xB001, 26 } }; run(3); check(gave() == 1 and has("100.5% full"), "the owner's own jewellery bag, as read in his game, is full")
bags({ [50] = { on = ME, at = "left", loot = {} }, [51] = { on = PA, at = "left", loot = {} } }, { newid = true }); fill(50, 0xB003, 1); run(20); check(gave() == 1 and has("your partner has the bag") and not has("did not get"), "the bag gets a new id with your partner, who already had one: still counted as handed over")
bags({ [50] = { on = ME, at = "left", kind = 3, loot = {} } }); fill(50, 0xB003, 1); run(5); check(gave() == 0 and not has("loot: bag"), "something else you carry is not a stash bag")
bags({ [50] = { on = ME, at = "left", loot = {} } }, { nogive = true }); fill(50, 0xB003, 1); run(5); check(gave() == 0, "not a good moment: waits"); W.nogive = false; run(3); check(gave() == 1, "and hands it over when it is")
bags({ [50] = { on = ME, at = "left", loot = {} } }, { refuses = true }); fill(50, 0xB003, 1); run(35); W.refuses = false; run(10); check(gave() == 0 and has("your partner can't take another bag") and subs == 0, "your partner can't take it for 30 seconds: the game goes on as usual, no message")
bags({ [50] = { on = ME, at = "left", loot = {} } }, { dist = 40 }); fill(50, 0xB003, 1); run(20); check(gave() == 0, "your partner is far away: nothing")
bags({ [50] = { on = ME, at = "left", loot = {} } }, { nogive = true }); fill(50, 0xB003, 1); run(2); W.bags[50].at = "back"; run(1); W.nogive = false; run(10); check(gave() == 1, "you put it on your back meanwhile: handed over from there")
bags({ [50] = { on = ME, at = "left", loot = {} } }, { nogive = true }); fill(50, 0xB003, 1); run(2); W.bags[50].at = "back"; W.bags[51] = { on = ME, at = "left", loot = {} }; W.nogive = false; run(20); check(gave() == 0 and has("another bag"), "but not when you already have a new one in your hand: the game could give that one")
bags({ [50] = { on = ME, at = "left", loot = {} } }, { mission = true }); fill(50, 0xB003, 1); run(5); W.mission = false; run(10); check(gave() == 0, "filled in a mission: nothing, also not afterwards")
bags({ [50] = { on = ME, at = "back", loot = {} } }, { busyloot = true }); fill(50, 0xB003, 1); run(6); check(gave() == 0 and has("you are busy looting"), "in the middle of smashing a case: waits"); W.busyloot = false; run(1); check(gave() == 1 and W.bags[50].on == PA, "and hands it over as soon as the game says you can be interrupted")
bags({ [50] = { on = ME, at = "back", loot = {} } }, { looting = true }); fill(50, 0xB003, 1); run(4); check(W.drops >= 2 and W.bags[50].on == ME, "the game drops it: asked again"); W.looting = false; run(3); check(W.bags[50].on == PA and has("your partner has the bag"), "until it works"); local n = gave(); run(40); check(gave() == n, "then it stops")
bags({ [50] = { on = ME, at = "left", loot = {} } }, { fumble = true }); fill(50, 0xB003, 1); run(60); n = gave(); check(n > 5 and n < 32 and has("no handover: it did not happen") and subs == 0, "it never works: 30 seconds at most"); run(60); check(gave() == n, "not again after that"); W.fumble = false; fill(50, 0xB001, 1); run(1); fill(50, 0xB003, 1); run(3); check(gave() == n + 1 and W.bags[50].on == PA, "the next bag you fill is tried again")
bags({ [50] = { on = ME, at = "left", loot = {} } }, { fumble = true, state = 1 }); fill(50, 0xB003, 1); run(5); check(gave() == 1, "it is under way: not asked twice")
bags({ [50] = { on = ME, at = "back", loot = {} } }, { busyloot = true }); fill(50, 0xB003, 1); run(2); W.bags[50].at = "left"; W.bags[51] = { on = ME, at = "back", loot = {} }; W.busyloot = false; run(2); check(gave() == 1 and W.bags[50].on == PA and W.bags[51].on == ME, "as in his robbery: the full one goes to your hand, a new one to your back: the full one is given")
bags({ [50] = { on = ME, at = "left", loot = { { 0xB003, 1 } } }, [51] = { on = ME, at = "back", loot = {} } }); fill(51, 0xB003, 1); run(2); check(gave() == 1 and W.bags[50].on == PA, "the older one in your hand is full too: that one goes, not stuck")
local function bag_button(seq) W.cmd = '{"session":"b","seq":' .. seq .. ',"menu_id":"better_crims","item_id":"bag","type":"action"}'; run(4) end
start(); W.bags = { [50] = { on = ME, at = "right", loot = { { 0xB001, 3 } } } }; run(5); check(#sent == 0 and not has("loot:"), "switched off: it doesn't look at bags"); fill(50, 0xB003, 1); run(5); check(gave() == 0, "and hands nothing over")
bag_button(1); check(gave() == 1 and W.bags[50].on == PA and has("partner at 3.0 m"), "the button works also when it is off, for any bag you carry")
bag_button(2); check(gave() == 1 and string.find(SHOWN, "you have no stash bag", 1, true) ~= nil, "the button without a bag: says so")
start(); W.bags = { [50] = { on = ME, at = "back", loot = {} } }; bag_button(1); check(gave() == 1 and W.bags[50].on == PA, "the button works for the bag on your back")
W.bags[51] = { on = ME, at = "left", loot = {} }; bag_button(2); check(gave() == 2 and W.bags[51].on == PA, "and for a second bag")
start(); W.bags = { [50] = { on = ME, at = "right", loot = {} } }; W.mission = true; bag_button(1); W.mission = false; run(5); check(gave() == 0 and string.find(SHOWN, "right now", 1, true) ~= nil, "the button in a mission: says so, nothing later")

-- bags in the boot
local function boot(list, set) bags(list, set); store.loot = false; store.boot = true; start("keep settings"); for k, v in set or {} do W[k] = v end; W.bags = list; run(2) end
local function count(what) local n = 0; for _, x in sent do if string.sub(x, 1, 4) == what then n += 1 end end; return n end
local function stows() return count("stow") end
local function moves() return count("move") end
local function mine_in(n) W.bags[n].on, W.bags[n].at = CAR, nil end
local B = function() return { [50] = { on = ME, at = "left", loot = {} }, [51] = { on = PA, at = "back", loot = {} }, [52] = { on = PA, at = "left", loot = {} } } end
boot(B()); run(5); check(stows() == 0, "you do nothing: your partner keeps their bags"); mine_in(50); run(20); check(stows() == 2 and moves() == 2 and in_boot() == 3 and has("the boot has 3"), "you put a bag in the boot: your partner puts both of theirs in"); check(count("give") == 0, "nothing goes through your hands"); check(table.find(sent, "close") ~= nil and W.door == 0, "and closes the boot"); check(W.moved_after > 1 and W.moved_after < 1.5, "the bag leaves their hand while they are at the boot"); run(60); check(stows() == 2 and moves() == 2, "then nothing more")
boot(B()); W.bags[51].loot = { { 0xB003, 1 } }; mine_in(50); run(20); check(in_boot() == 3 and W.bags[71].on == CAR and W.bags[71].loot[1][1] == 0xB003, "the game gives a moved bag a new id: still counted, loot and all")
boot(B()); mine_in(50); run(20); check(count("away") == 2 and #sent > 0 and not W.bags[51] and not W.bags[52], "what you saw of the bags is taken off your partner")
boot(B(), { sticky = true }); mine_in(50); run(60); check(stows() == 2 and moves() == 2 and in_boot() == 3 and table.find(sent, "close") ~= nil, "it can't be taken off: still both in, once each, and done")
boot({ [50] = { on = ME, at = "left", loot = {} }, [51] = { on = PA, at = "back", loot = {}, ghost = true }, [52] = { on = PA, at = "left", loot = {} } }); mine_in(50); run(20); check(stows() == 1 and count("away") == 2 and not W.bags[51] and in_boot() == 2, "a leftover from the last version is taken off, the real bag goes in")
boot(B(), { walk = 6 }); mine_in(50); run(2); check(moves() == 0, "still walking: not yet"); run(30); check(moves() == 2, "and at the boot it goes in")
boot(B()); W.bags[50].on = "ground"; run(20); check(stows() == 0, "you drop your bag next to the car: nothing")
boot(B()); W.bags[51].on = "ground"; W.bags[50].on, W.bags[50].at = PA, "back"; run(20); check(stows() == 0, "you give your bag to your partner: nothing")
boot({ [50] = { on = CAR, loot = {} }, [51] = { on = PA, at = "back", loot = {} } }); W.bags[50].on, W.bags[50].at = ME, "left"; run(20); check(stows() == 0, "you take one out of the boot: nothing")
boot(B(), { car = 30 }); mine_in(50); run(20); check(stows() == 0, "far from the car: nothing")
boot({ [50] = { on = ME, at = "left", loot = {} } }); mine_in(50); run(20); check(stows() == 0 and subs == 0, "your partner has no bag: nothing, no message")
boot(B(), { open = 1, page = 5 }); mine_in(50); run(6); check(stows() == 0 and has("you are still at the boot"), "waits while you have the trunk wheel open"); W.open = 0; run(20); check(stows() == 2, "and goes when you are done")
boot(B(), { pbusy = true }); mine_in(50); run(6); check(stows() == 0, "waits while your partner is busy"); W.pbusy = false; run(20); check(stows() == 2, "and goes after that")
boot(B(), { refused = true }); mine_in(50); run(90); check(stows() == 1 and moves() == 1 and in_boot() == 1 and W.bags[52].on == PA and has("refused"), "the game refuses the move: tried once, the bag stays with your partner")
boot(B(), { lazy = true }); mine_in(50); run(90); check(stows() == 1 and moves() == 1 and in_boot() == 1 and has("does not have one more (1, was 1); your partner still has"), "the game says yes and nothing moves: tried once, it stops")
boot(B(), { lost = true }); mine_in(50); run(90); check(stows() == 1 and moves() == 1 and W.bags[51].on == PA and has("no longer has"), "a bag that leaves and does not arrive: it stops, the other bag is not touched")
boot(B(), { stiff = true }); mine_in(50); run(20); check(moves() == 2 and in_boot() == 3 and has("did not start"), "the animation does not start: the bags go in all the same")
boot(B(), { places = 2 }); mine_in(50); run(20); check(stows() == 1 and in_boot() == 2, "room for one more: your partner puts one in and keeps the other"); check(table.find(sent, "close") ~= nil, "and closes the boot")
boot(B(), { places = 1 }); mine_in(50); run(20); check(stows() == 0 and has("the boot is full") and subs == 0, "no room left after yours: your partner keeps both")
boot(B(), { noboot = true }); mine_in(50); run(20); check(stows() == 0, "a vehicle without a boot: nothing")
boot(B(), { mission = true }); mine_in(50); run(5); W.mission = false; run(20); check(stows() == 0, "in a mission: nothing, also not afterwards")
boot(B(), { incar = { [PA] = true } }); mine_in(50); run(80); check(stows() == 0 and has("your partner is in a vehicle"), "your partner sits in a car: nothing")
boot(B(), { dist = 12 }); mine_in(50); run(20); check(moves() == 0 and W.bags[52].on == PA and has("did not get to the boot"), "your partner does not get to the boot: nothing is moved")
boot(B(), { bagitem = 0xABCDEF01 }); mine_in(50); run(20); check(stows() == 2, "another kind of stash bag counts too")
boot({ [50] = { on = ME, at = "left", loot = {} }, [53] = { on = ME, at = "back", loot = {} }, [51] = { on = PA, at = "back", loot = {} } }); mine_in(50); run(20); check(stows() == 1 and in_boot() == 2 and W.bags[53].on == ME, "your own other bag stays with you")
boot(B(), { pastate = 1 }); mine_in(50); run(6); check(moves() == 1 and stows() == 1 and has("the bag is in"), "the bag is in but their animation still runs: the next one waits"); W.pastate = 7; run(20); check(stows() == 2, "and goes when it has ended")
local function stow_button(seq) W.cmd = '{"session":"b","seq":' .. seq .. ',"menu_id":"better_crims","item_id":"stowbag","type":"action"}'; run(20) end
start(); W.bags = B(); run(3); mine_in(50); run(10); check(stows() == 0, "switched off: nothing"); check(W.looked == nil, "and it does not look for vehicles"); stow_button(1); check(stows() == 2 and in_boot() == 3, "the button works also when it is off")
stow_button(2); check(stows() == 2 and string.find(SHOWN, "no stash bag", 1, true) ~= nil, "the button without bags: says so"); W.car = 40; stow_button(3); check(string.find(SHOWN, "not close enough", 1, true) ~= nil, "the button far from the car: says so")

-- the car you stand at
start(); W.bags = B(); W.lastcar = false; W.around = { VAN, CAR }; run(3); stow_button(1); check(stows() == 2 and in_boot() == 2 and has("boot vehicle: nearest"), "a car nobody sat in: found, also with a nearer one without a boot")
boot(B(), { lastcar = false, around = { CAR } }); mine_in(50); run(20); check(stows() == 2 and in_boot() == 3, "putting your bag in a car nobody sat in starts it by itself"); check(W.looked < 30, "it looks once a second at most")
start(); W.bags = B(); W.lastcar = false; W.around = { CAR }; W.car = 40; run(3); stow_button(1); check(stows() == 0 and string.find(SHOWN, "not close enough", 1, true) ~= nil, "a car the game says is near but is not: no")
start(); W.bags = B(); W.lastcar = false; W.used = { [ME] = true }; run(3); mine_in(50); stow_button(1); check(stows() == 2, "none found: the car you used last")
start(); W.bags = B(); W.lastcar = false; W.used = { [PA] = true }; run(3); mine_in(50); stow_button(1); check(stows() == 2, "or the one your partner used last")
start(); W.bags = B(); W.lastcar = false; run(3); stow_button(1); check(stows() == 0 and string.find(SHOWN, "not close enough", 1, true) ~= nil, "no vehicle at all: says so")

-- always change with you
local function always(known, set) start(); store.clothes = false; store.always = true; start("keep settings"); store.always = true; W.known = known; for k, v in set or {} do W[k] = v end; body(J); body(L); run(3); you(777); run(8) end
always({}); check(wears(L) == 504, "always: she changes with you, also when the police don't know her clothes")
always({ [504] = true }); check(wears(L) == 503, "always: still skips outfits the police know")
always({ [501] = true, [777] = true }); check(untouched() and has("your partner stays as they are"), "always: the police know your new clothes: she stays as she is")
always({ [502] = true, [503] = true, [504] = true }); check(untouched() and subs == 1, "always: no clean outfit left: no change, one message")
always({}, { aware = true }); check(untouched(), "always: waits while police can see her"); W.aware = false; run(8); check(wears(L) == 504 and leaks() == 0, "always: changes once they can't")
always({}, { car = 60 }); check(untouched(), "always: changing away from the car does nothing")
always({}, { mission = true }); check(untouched(), "always: nothing in a mission")
start(); W.cmd = '{"session":"b","seq":1,"menu_id":"better_crims","item_id":"always","type":"toggle","value":true}'; run(3); check(store.always == true and string.find(MENU, "Always change with you", 1, true) ~= nil, "always: the switch is in the menu and is remembered")

-- masks: the game copies one kind of head piece at a time to the partner; the mod adds hat and glasses, and takes all off
local FULL, DUST, GAITER, HAT, SHADES = 0xC1000001, 0xC1000009, 0xC2000001, 0xC3000001, 0xC4000001
local function head(c, ...) local l = {}; for _, x in body(c) do if string.sub(x, 1, 2) ~= "0x" then table.insert(l, x) end end; for _, k in { ... } do table.insert(l, piece(k)) end; W.body[c] = l end
local function has_on(c, k) for _, x in body(c) do if string.sub(x, 11) == string.format("%08X", k) then return true end end; return false end
local function masks(set) start(); store.trunk, store.guns, store.clothes = nil, nil, nil; store.masks = true; start("keep settings"); store.masks = true; for k, v in set or {} do W[k] = v end; W.objects = true; W.wear[L] = 0xFD375F91; head(J); head(L, HAT, SHADES); run(5); head(L); run(4) end
local function items_tab(f) W.open, W.page, W.itab, W.tab = 1, 4, 1, 0; run(1); W.open = 0; run(0.5); f(); end
local function on(mine, theirs) items_tab(function() head(J, mine); run(1); if theirs then head(L, theirs) end; run(12) end) end
local function off(left) items_tab(function() head(J); run(1); if not left then local l = {}; for _, x in body(L) do local k = tonumber(string.sub(x, 11, 12), 16); if not (k == 0xC1 or k == 0xC2) or string.sub(x, 1, 2) ~= "0x" then table.insert(l, x) end end; W.body[L] = l end; run(12) end) end
local function bare() return not (has_on(L, GAITER) or has_on(L, HAT) or has_on(L, SHADES)) end
masks(); check(store.hat_Lucia ~= nil and store.glasses_Lucia ~= nil, "masks: remembers the hat and glasses they wore"); check(#sent == 0, "masks: and does nothing by itself")
on(FULL, GAITER); check(has_on(L, GAITER) and has_on(L, HAT) and has_on(L, SHADES), "masks: your full mask, their gaiter: hat and glasses on too"); check(#W.flesh[L] == 40 and wears(L) == 501 and leaks() == 0, "masks: body and clothes stay, nothing left behind")
off(); check(bare(), "masks: your mask off: gaiter, hat and glasses all off"); check(#W.flesh[L] == 40 and wears(L) == 501 and leaks() == 0, "masks: body and clothes stay then too")
on(FULL, GAITER); check(has_on(L, HAT) and has_on(L, SHADES), "masks: and again"); off(true); check(bare(), "masks: the game leaves their gaiter on: it comes off all the same")
masks(); on(FULL, FULL); check(not has_on(L, HAT) and not has_on(L, SHADES) and #sent == 0, "masks: their mask is a full one: only the mask")
masks(); on(GAITER, GAITER); check(#sent == 0, "masks: you wear a gaiter yourself: left to the game"); off(); check(#sent == 0, "masks: also when it comes off")
masks(); on(DUST, GAITER); check(#sent == 0, "masks: a mask that leaves room is not a full one")
masks(); on(FULL, DUST); check(has_on(L, HAT) and has_on(L, SHADES), "masks: their mask leaves room: hat and glasses")
masks(); head(J, FULL); run(1); head(L, GAITER); run(12); check(#sent == 0, "masks: a mask that did not come from the wheel: nothing")
masks({ mission = true }); on(FULL, GAITER); check(#sent == 0, "masks: in a mission: nothing")
masks(); items_tab(function() W.body[J] = items_of(777); table.insert(W.body[J], piece(FULL)); run(1); head(L, GAITER); run(12) end); check(#sent == 0 and has("3 other clothes") == false and has("other clothes changed"), "masks: a whole outfit with a mask: nothing")
masks(); on(FULL); check(#sent == 0 and has("put no mask on"), "masks: your partner puts no mask on: nothing")
masks(); store.hat_Lucia, store.glasses_Lucia = nil, nil; on(FULL, GAITER); check(not has_on(L, HAT) and has_on(L, GAITER), "masks: no hat or glasses known: only the gaiter"); off(); check(bare(), "masks: fine too when it comes off")
masks(); head(L, HAT, 0xC4000009); run(5); head(L); run(4); on(FULL, GAITER); check(has_on(L, HAT) and not has_on(L, 0xC4000009), "masks: glasses that don't go with the hat stay off")
masks({ refuse = true }); on(FULL, GAITER); check(has("refused to load") and leaks() == 0 and has_on(L, GAITER), "masks: the game refuses: it stops, nothing left behind")
masks({ never = true }); on(FULL, GAITER); check(has("did not load") and leaks() == 0, "masks: it never loads: it stops")
masks({ dud = true }); on(FULL, GAITER); run(20); local n = 0; for _, x in sent do if x == "on" then n += 1 end end; check(n == 2 and leaks() == 0, "masks: put on but nothing changes: twice at most")
masks({ partner = false }); on(FULL); check(#sent == 0, "masks: no partner: nothing")
store.masks = nil; start("keep settings"); store.masks = nil; W.objects = true; head(J); head(L, GAITER); run(4); on(FULL, GAITER); check(#sent == 0, "masks: switched off: nothing")

-- taking off a hat and glasses is no change of clothes
start(); W.known = { [501] = true }; head(J, HAT, SHADES); body(L); run(3); head(J); run(8); check(untouched() and not has("you changed"), "hat and glasses off together: not a change of clothes")
start(); W.known = { [501] = true }; head(J, HAT); body(L); run(3); W.body[J] = items_of(777); run(8); check(wears(L) == 504, "clothes and a hat together still are")

-- the stars in the normal wheel
local function normal(focus, item) wheel(focus, item, 4) end
local function pair() start(); W.mine = { 21, 22, 24 }; P[ME].a, P[ME].b = 21, 22; store.slot1_Jason, store.slot2_Jason = "0000A015", "0000A016"; run(4) end
pair(); normal(2, 0x5595784F); check(stars() == "LB", "normal wheel: both tiles have their star")
normal(6, 0xA015); check(stars() == "LB" and not drawn("text") and not drawn("hint"), "normal wheel: no words in the middle, no buttons")
tap(); check(chose("Jason", "0000A015", "0000A016"), "normal wheel: Triangle still changes no choice")
W.buttons.DPAD_LEFT = true; tick(1 / 30); W.buttons.DPAD_LEFT = nil; run(2); check(#sent == 0, "normal wheel: D-pad left takes no guns")
normal(6, 0xA018); check(stars() == "B", "normal wheel: another gun in the left tile: its star goes")
W.tab = 0; run(0.4); check(#DRAWN == 0, "normal wheel: nothing on the other tabs"); W.tab = 1
shut(); check(#DRAWN == 0, "normal wheel closed: nothing drawn")
wheel(6, 0xA015); check(drawn("text", "PREFERRED FOR SLOT 1") ~= nil and drawn("hint", "EQUIPPED") ~= nil, "the trunk wheel after it is as before")
shut(); store.trunk = false; start("keep settings"); store.trunk = false; start("keep settings"); run(1); normal(6, 0xA015); check(#DRAWN == 0, "the gun switch off: no stars in the normal wheel either")

-- faults
start(); run(12); check(has("slowest scripts: other 25.0 ms (average 1.00), quick 3.0 ms"), "the log names the slowest scripts")
start(); run(5); check(not has("slow:"), "no word about speed while all is quick"); W.slow = "PLAYER::GET_PLAYERS_LAST_VEHICLE"; body(J); run(3); you(777); run(10); local s = 0; for _, l in log do if string.find(l, "slow: clothes", 1, true) then s += 1 end end; check(s == 1, "a slow part is named in the log, once in a while")
start(); store.debugging = false; start("keep settings"); W.broken = "WEAPON::GET_PED_WEAPON_GUID_AT_ATTACH_POINT"; run(5); check(has(" loaded") and has("trunk turned off:") and #log == 2, "Debugging off: only the version and what stopped working is in the log: " .. table.concat(log, " / "))
start(); W.broken = "WEAPON::GET_PED_WEAPON_GUID_AT_ATTACH_POINT"; run(5); local f = 0; for _, l in log do if string.find(l, "trunk turned off:", 1, true) then f += 1 end end
check(f == 1, "a failing gun call turns the trunk part off once"); W.known = { [501] = true }; body(J); body(L); run(3); you(777); run(8); check(wears(L) == 504, "and leaves clothes working")

-- first person: R3 while aiming. W.up: the game's own raised sights, which every click it sees turns round
local RAISE = "INPUT_ACCURATE_AIM"
N["WEAPON::IS_PED_ARMED"] = { "h,i32->b", function(h, f) assert(h == ME and f == 7); return W.armed == true end }
N["PLAYER::IS_PLAYER_FREE_AIMING"] = { "i32->b", function() return W.aim == true and not W.letgo end }
N["CAMERA::_IS_IN_FULL_FIRST_PERSON_MODE"] = { "->b", function() return W.fp == true or (W.up == true and W.glass == true) end }
N["CAMERA::_SET_VIEW_MODE_FIRST_PERSON"] = { "b->", function(v) table.insert(sent, if v then "first" else "third"); W.fp = v end }
N["CAMERA::_RESET_GAMEPLAY_CAM_HEADING_AND_PITCH"] = { "->", function() W.cam_resets = (W.cam_resets or 0) + 1 end }
N["PLAYER::DISABLE_PLAYER_FIRING"] = { "u64,b->", function(who, on) assert(tonumber(who) == 0 and on == true); QUIET = NOW_TICK() end } -- for this frame
N["PAD::DISABLE_CONTROL_ACTION"] = { "i32,u32,b->", function(g, h, x) assert(g == 0 and (h == RAISE or h == "INPUT_ATTACK" or h == "INPUT_AIM" or h == "INPUT_INTERACT_LOCKON" or h == "INPUT_MELEE_ATTACK" or h == "INPUT_MELEE_ATTACK_LIGHT" or h == "INPUT_MELEE_ATTACK_HEAVY") and (x == true or string.find(h, "MELEE")), "only the sights, the trigger and aiming are blocked"); if h == "INPUT_AIM" then W.noaiming = NOW_TICK() elseif h == "INPUT_INTERACT_LOCKON" or string.find(h, "MELEE") then return elseif h == RAISE then W.block = true else W.safe = (W.safe or 0) + 1 end end }
-- a wall is a plane at y = W.wall (you look along +y from the middle of the world)
N["ENTITY::_IS_ENTITY_FROZEN"] = { "h->b", function() return false end }
N["PED::GET_PED_GRAPPLE_STATE"] = { "h->i32", function(h) assert(h == PA); return if W.grabs then 2 else 0 end }
N["PED::IS_PED_IN_MELEE_COMBAT"] = { "h->b", function(h) assert(h == PA); return W.grabs ~= nil end }
N["PED::_GET_PED_GRAPPLER"] = { "h->h", function(h) return if h == W.grabs then PA else id(0) end }
N["PED::GET_MELEE_TARGET_FOR_PED"] = { "h->h", function() return id(0) end }
N["PED::_GET_PED_GRAPPLE_ACTION"] = { "h->u32", function() return 7 end }
N["PED::_SET_PED_MELEE_ACTION_DISABLE_FLAG"] = { "h,i32->", function(h, f) assert(h == PA and f >= 0 and f < 64); FISTS = (FISTS or 0) + 1 end }
N["PED::_CLEAR_PED_MELEE_ACTION_DISABLE_FLAG"] = { "h,i32->", function(h, f) assert(h == PA and f >= 0 and f < 64); FISTS = (FISTS or 0) - 1 end }
function ON_SCREEN(x, y, z) -- of the camera the tests have, 90 degrees across
  x, y, z = x - (W.lean or 0.1), y - (W.head or 0.2), z - 1.6; local yaw, pitch = math.rad(W.yaw or 0), math.rad(W.pitch or 0)
  local side, on = x * math.cos(yaw) + y * math.sin(yaw), -x * math.sin(yaw) + y * math.cos(yaw)
  local far, up = on * math.cos(pitch) + z * math.sin(pitch), -on * math.sin(pitch) + z * math.cos(pitch)
  return 0.5 + side / far / 2, 0.5 - up / far / 2 * 16 / 9, far
end
N["GRAPHICS::GET_SCREEN_COORD_FROM_WORLD_COORD"] = { "v3,buf,buf->b", function(p, a, b) if W.fp then local x, y, far = ON_SCREEN(string.unpack("<fff", p)); if far <= 0 then return false end; buffer.writef32(a, 0, x); buffer.writef32(b, 0, y); return true end; buffer.writef32(a, 0, 0.5); buffer.writef32(b, 0, 0.25); return true end }
N["CAMERA::GET_FINAL_RENDERED_CAM_COORD"] = { "->v3", function() return W.lean or 0.1, W.head or 0.2, 1.6 end }
N["CAMERA::GET_FINAL_RENDERED_CAM_ROT"] = { "i32->v3", function(o) assert(o == 2); local u = W.radians and math.rad(1) or 1; return (W.pitch or 0) * u, 0, (W.yaw or 0) * u end } -- the game gives radians (0x3CE1A50); only the check of the gun at a wall still has degrees, as wall_ahead() has the same mistake: both in a build of their own
N["PAD::SET_CONTROL_VALUE_NEXT_FRAME"] = { "i32,u32,f32->b", function(g, h, v) assert(g == 0 and h == RAISE and v == 1); W.sim = true; W.pulses = (W.pulses or 0) + 1; return true end }
N["SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE"] = { "v3,v3,i32,h,i32->i32", function(a, b, flags, ped, options)
    if ped == PA then local z, x1, x2 = string.unpack("<f", a, 9), string.unpack("<f", a), string.unpack("<f", b); PROBE = W.bench ~= nil and z < 0.2 and (x1 - W.bench) * (x2 - W.bench) < 0 and W.bench or nil; if W.high and z >= 0.2 and W.high > 0 and SEEN_NEXT() then W.high -= 1; PROBE = W.bench end; return 88 end
    assert(flags == -1 and ped == ME and options == 7); W.probes = (W.probes or 0) + 1
    local f = function(v, i) return string.unpack("<f", v, i * 4 + 1) end
    local x, y, y2 = f(a, 0), f(a, 1), f(b, 1); W.from = x
    W.struck = W.wall ~= nil and y <= W.wall and y2 >= W.wall and (W.corner == nil or x < W.corner); return 77 end }
N["SHAPETEST::GET_SHAPE_TEST_RESULT"] = { "i32,buf,buf,buf,buf,b->i32", function(id, hit, at, _, what)
    if id == 88 then buffer.writeu8(hit, 0, if PROBE then 1 else 0); if PROBE then buffer.writef32(at, 0, PROBE) end; return 2 end
    assert(id == 77); buffer.writeu8(hit, 0, if W.struck then 1 else 0); if W.struck and W.thing then buffer.writeu32(what, 0, W.thing) end; return 2 end }
local old_item, old_child = N["INVENTORY::INVENTORY_GET_INVENTORY_ITEM"], N["INVENTORY::_INVENTORY_GET_INVENTORY_ITEM_CHILD"]
-- a frame: the game reads the pad `late` frames after the mod does; a block counts for the next look of the game
local function frames(n, late) for _ = 1, n do
    local held = W.buttons.R3 == true and not (W.chord and W.buttons.L3 == true); W.trail = W.trail or {}; table.insert(W.trail, 1, held); W.trail[8] = nil
    W.letgo = W.noaim; W.noaim = nil
    local pad = (W.trail[(late or 0) + 1] == true or W.sim == true) and not W.block; W.block = nil; W.sim = nil
    local sees = W.aim == true and not W.letgo and pad
    if sees and not W.saw then W.want = not W.want end; W.saw = pad; W.actions = { [RAISE] = sees }
    if not W.aim or W.letgo then W.want = false end; W.up = W.want
    tick(1 / 60) end end
local function r3(late, long) W.buttons.R3 = true; frames(long or 6, late); W.buttons.R3 = nil; frames(50, late) end
local function view() return (if W.fp or (W.up and W.glass) then "first" else "third") .. (if W.up then " sights" else "") end
local function camera(set) start(); store.trunk, store.guns, store.clothes = nil, nil, nil; store.first = true; start("keep settings"); store.first = true; W.aim = true; P[ME].hand = 21; W.fit = 0x5BAF210B; for k, v in set or {} do W[k] = v end
  W.glass = W.fit ~= 0x5BAF210B and not W.loose
  N["INVENTORY::INVENTORY_GET_INVENTORY_ITEM"] = { old_item[1], function(_, _, b) rec(b, 21, 1, 0, 0, 1); return true end }
  -- the gun holds its base part, the base part holds one more
  N["INVENTORY::_INVENTORY_GET_INVENTORY_ITEM_CHILD"] = { old_child[1], function(_, g, i, b) local n = buffer.readu8(g, 0); rec(b, n + 60, if n == 21 then 2 else W.fit, n, 0, if n == 21 then 1 else 0); buffer.writeu8(b, 0x28, if n ~= 21 and W.loose then 0 else 1); return true end }; frames(30) end
for what, fit in { ["iron sights"] = 0x5BAF210B, ["a holo"] = 0x06F68DE5, ["a 2x scope"] = 0x9D4BE927 } do for late = 0, 3 do for _, long in { 3, 6, 25 } do
  camera({ fit = fit }); local seen = {}; for _ = 1, 7 do r3(late, long); table.insert(seen, view()) end
  check(table.concat(seen, ", ") == "first sights, first, third, first sights, first, third, first sights", string.format("R3 with %s: sights, first person, third person, and round again (%d frames late, held %d)", what, late, long)) end end end
for _, fit in { 0x5BAF210B, 0x06F68DE5 } do camera({ fit = fit }); r3(); W.aim = false; frames(60); check(view() == "third", "R3: you stop aiming with the sights up: third person"); W.aim = true; frames(30); r3(); r3(); check(view() == "first", "R3: and the round starts at the start")
  W.aim = false; frames(120); check(view() == "first", "R3: first person stays when you stop aiming"); W.aim = true; frames(60); check(view() == "first", "R3: and when you aim again"); r3(); check(view() == "third", "R3: until the next click"); r3(); r3(); W.aim = false; frames(60); r3(); check(view() == "third", "R3: which also works without aiming") end
camera(); W.aim = false; frames(30); r3(); check(view() == "first" and (W.cam_resets or 0) == 0, "a click while walking: first person"); r3(); check(view() == "third" and (W.cam_resets or 0) >= 1, "and back, resetting third-person camera heading")
r3(0, 60); check(view() == "third", "held: look behind, as the game has it"); r3(); r3(0, 60); check(view() == "first", "held in first person: the view stays"); W.aim = true; frames(30); check(view() == "first", "then you aim: gun lower"); r3(); check(view() == "third", "a click: third person"); r3(); check(view() == "first sights", "and the round goes on")
for _, first in { "L3", "R3" } do for _, from in { 0, 1 } do camera(); W.aim = false; frames(30); if from == 1 then r3() end; local v = view(); W.buttons[first] = true; frames(3); W.buttons.L3 = true; W.buttons.R3 = true; frames(5); W.buttons.L3 = nil; W.buttons.R3 = nil; frames(40); check(view() == v, "Focus while walking keeps the view (" .. first .. ", " .. v .. ")") end end
camera(); W.aim = false; frames(30); r3(0, 16); check(view() == "first", "a slow click counts too"); camera(); r3(); r3(); W.fp = false; frames(5); check(W.fp, "R3: first person comes back when the game takes it away")
camera({ fit = 0x9D4BE927, loose = true }); r3(); check(view() == "first sights", "R3: a scope that is owned but not fitted does not count")
camera({ cut = true }); r3(); check(#sent == 0, "R3: not in a cutscene"); W.aim = false; frames(30); r3(); check(#sent == 0, "nor while walking there"); camera(); W.incar[ME] = true; r3(); check(#sent == 0, "R3 while you aim out of a vehicle is left alone"); W.aim = false; frames(30); r3(); check(view() == "first", "not aiming: first person"); r3(); check(view() == "third", "and back"); r3(nil, 40); check(view() == "third", "held it is look behind"); W.fp = true; r3(); check(view() == "third", "first person from the game itself: out of it too"); W.incar[ME] = nil
camera(); r3(); r3(); W.cmd = '{"session":"c","seq":1,"menu_id":"better_crims","item_id":"first","type":"toggle","value":false}'; frames(40); check(view() == "third", "R3: switched off: back to third person"); r3(); check(not W.fp, "R3: and then it does nothing")
camera({ aim = false }); SHOWN = nil; r3(); r3(); frames(150); check(view() == "third" and SHOWN == nil, "R3 twice: third person, no word about it: " .. tostring(view()) .. " " .. tostring(SHOWN)); r3(); r3(); W.fp = true; frames(60); W.fp = true; frames(150); check(SHOWN ~= nil and string.find(SHOWN, "F7", 1, true) ~= nil, "held in first person by the launcher: it says so: " .. tostring(SHOWN))
-- after a change of view the game says for a moment that you don't aim, with L2 still held (Darner)
local function gap(n) W.aim = false; frames(n); W.buttons.R3 = true; frames(6); W.buttons.R3 = nil; frames(10); W.aim = true; frames(50) end
for _, n in { 25, 45 } do camera(); W.buttons.LT = true; W.armed = true; frames(5); r3(); r3(); r3(); check(view() == "third", "round to third person"); gap(n); check(view() == "first sights", "a click in that moment: the sights, as always: " .. view()); r3(); check(view() == "first", "then first person"); r3(); check(view() == "third", "then third person") end
camera(); W.buttons.LT = true; W.armed = true; r3(); r3(); r3(); W.aim = false; frames(150); r3(); check(view() == "first", "not aiming for longer: the other round"); W.buttons.LT = nil; W.armed = nil
-- first person where you can't shoot
local function safe() W.safe = 0; frames(12); return W.safe > 0 end
camera(); W.wall = 0.6; check(not safe() and W.probes == nil, "walls are only looked for in first person"); r3(); check(safe(), "down the sights at a wall: gun lowered, no shot")
check(view() == "first sights", "and the sights stay up"); r3(); check(view() == "first" and safe(), "first person at a wall: no shot"); W.probes = 0; frames(60); check(W.probes >= 8 and W.probes <= 11, "one line ten times a second")
W.wall = 1.25; W.head = 0.6; frames(24); check(safe(), "eyes that move forward change nothing"); W.head = nil; frames(12); check(safe(), "a little further away: still lowered, no flicker"); W.wall = 1.4; frames(24); check(not safe(), "far enough: gun up"); W.wall = 1.25; W.head = 0.6; frames(24); W.head = nil; check(not safe(), "and it stays up")
W.wall = 0.15; frames(12); check(safe(), "your head in a thin wall still counts"); W.wall = 0.5; W.yaw = 180; frames(24); check(not safe(), "a wall behind you doesn't"); W.yaw = nil; W.pitch = 82; frames(24); check(not safe(), "nor when you look up along it"); W.pitch = nil
W.lean = 0.7; W.corner = 0.5; frames(24); check(not safe(), "leaning out past a corner"); W.lean = nil; W.corner = nil; frames(12); check(safe(), "back behind it")
W.aim = false; frames(40); check(not safe(), "not aiming: nothing is stopped"); W.aim = true; frames(12); check(safe(), "aiming again at the wall"); W.wall = nil
local old_exists = N["ENTITY::DOES_ENTITY_EXIST"]; local THING = string.pack("<I4I4I8", 1234, 0, 0); W.thing = 1234; W.wall = 0.5
N["ENTITY::DOES_ENTITY_EXIST"] = { "h->b", function(h) return h == THING or old_exists[2](h) end }
for _, what in { "ped", "vehicle", "attached", "door" } do
    N["ENTITY::IS_ENTITY_A_PED"] = { "h->b", function(h) return h == THING and what == "ped" end }; N["ENTITY::IS_ENTITY_A_VEHICLE"] = { "h->b", function(h) return h == THING and what == "vehicle" end }
    N["ENTITY::IS_ENTITY_ATTACHED"] = { "h->b", function(h) return h == THING and what == "attached" end }; frames(24); check(safe() == (what == "door"), "right in front of you: " .. what .. (if what == "door" then ", gun lowered" else ", you can shoot")) end
W.thing = nil; W.wall = nil; N["ENTITY::DOES_ENTITY_EXIST"] = old_exists
-- sights that were up when you turn to a place where you can't shoot
-- both sticks are Focus; whatever the game makes of the right one, the view and the sights stay in step
for _, chord in { false, true } do for _, first in { "L3", "R3" } do for _, gap in { 0, 1, 4, 9 } do for from = 0, 2 do
    camera({ chord = chord }); for _ = 1, from do r3() end
    W.buttons[first] = true; if gap > 0 then frames(gap) end; W.buttons.L3 = true; W.buttons.R3 = true; frames(8); W.buttons.L3 = nil; W.buttons.R3 = nil; frames(60)
    local v, how = view(), string.format("Focus from view %d (%s first, %d frames, %s)", from + 1, first, gap, if chord then "the game drops R3" else "the game sees R3")
    if from == 2 then check(v == "first", how .. ": first person stays") else check(v == "third" or v == "first sights" or v == "first", how .. ": in step") end
    local round = { third = "first sights", ["first sights"] = "first", first = "third" }; for _ = 1, 4 do r3(); v = round[v]; check(view() == v, how .. ", then " .. v) end
end end end end
-- quick clicks
for _, long in { 3, 5 } do camera(); local v = "third"; local round = { third = "first sights", ["first sights"] = "first", first = "third" }
    for i = 1, 9 do W.buttons.R3 = true; frames(long, 2); W.buttons.R3 = nil; frames(8, 2); v = round[v] end; frames(60, 2); check(view() == v, "nine quick clicks end where they should: " .. v .. " (" .. long .. ")") end
camera(); r3(); r3()
W.incar[ME] = true; W.wall = 0.5; frames(30); check(not safe(), "in a car it is the game's"); W.incar[ME] = nil; W.wall = nil
N["INVENTORY::INVENTORY_GET_INVENTORY_ITEM"], N["INVENTORY::_INVENTORY_GET_INVENTORY_ITEM_CHILD"] = old_item, old_child

-- passenger seat: W.sits[who] = { vehicle, seat }; the menu is open while W.fx, which the game plays for D-pad right
local SEATED = function(h) return (W.sits or {})[h] end
local function by_seat(v, seat) for h, s in W.sits or {} do if s[1] == v and s[2] == seat then return h end end; return nil end
N["GRAPHICS::_IS_ANIMPOSTFX_STACKHASH_PLAYING"] = { "u32->b", function(h) assert(h == 0x9BF22E99 or h == 0x7C3F462F); return h == 0x9BF22E99 and W.fx == true end }
local function P(i) return if i == 768 then W.cross else W.prompt end
N["PLAYER::_REGISTER_STANDALONE_INTERACTION"] = { "i32,v3,h,v3,b,b,i32,b->i32", function(slot, ...) local a = { ... }; if slot == 0x0E235304 then assert(ON_MENU("YOU DRIVE") == nil); W.cross = { id = 768 }; return 768 end; assert((slot == 0x2FE1502C or slot == 0x4556828D or slot == 0x61B352B4) and a[#a] == false and a[#a - 1] == 0 and a[#a - 2] == false and a[#a - 3] == true)
  assert(W.prompt == nil, "one prompt at a time"); W.tries = (W.tries or 0) + 1; W.prompt = { id = 512, flags = 0, kind = slot, button = W.odd or 51 }; return 512 end }
-- the game's table of prompts, and ours in it
ROWS = {}
-- the record of a kind goes (the game does that with its own rows when they go): the next one made for it is empty, 0 0 0
function FORGET(kind) for n, x in ROWS do if x.kind == kind then x.kind = 0xF0000000 + n; if SPOTS then SPOTS[0x663000040 + (n - 1) * 0x100] = nil end end end end
function POINT_OF(kind) for n, x in ROWS do if x.kind == kind then local v = SPOTS and SPOTS[0x663000040 + (n - 1) * 0x100]; if v then return string.unpack("<fff", v) end end end; return 0, 0, 0 end
function row(kind) kind %= 0x100000000; for _, x in ROWS do if x.kind == kind then return x end end; local x = { kind = kind, flags = 0 }; table.insert(ROWS, x); return x end
PROMPT_MEMORY = function(a, size) local b = buffer.create(size)
  if a == 0x7FFFF4F80000 + 0x98F84A0 then ptr(b, 0, "0x0000000600000000"); return b
  elseif a == 0x600000000 then ptr(b, 0, "0x0000000610000000"); buffer.writeu32(b, 8, 0x20); ptr(b, 0x28, "0x0000000620000000"); buffer.writeu32(b, 0x30, 0x80000000); return b
  elseif a == 0x620000008 then buffer.writeu32(b, 0, if W.prompt then 0x80000000 else 0); return b
  elseif a == 0x610000058 then ptr(b, 0, "0x0000000630000000"); return b
  elseif a == 0x630000070 then buffer.writeu32(b, 0, W.reason or 0x229); return b
  elseif W.prompt and a == 0x630000024 then buffer.writeu32(b, 0, W.prompt.kind); return b
  elseif a == 0x620000000 and size == 256 then buffer.writeu32(b, 8, if W.prompt then 0x80000000 else 0); if W.taken then buffer.writeu32(b, 16, 0x80000000) end; return b
  elseif a == 0x610000098 then ptr(b, 0, "0x0000000690000000"); return b
  elseif a == 0x690000024 then buffer.writeu32(b, 0, W.taken); return b
  elseif (a == 0x630000000 or a == 0x690000000) and size >= 256 then buffer.writeu32(b, 0x24, if a == 0x630000000 then W.prompt.kind else W.taken); buffer.writeu32(b, 0x70, if a == 0x630000000 then W.reason or 0x229 else 1); return b
  elseif W.prompt and a == 0x6300002E8 then buffer.writeu32(b, 0, 0x010000 + W.prompt.button); return b
  elseif a == 0x640000308 then ptr(b, 0, "0x0000000650000000"); return b
  elseif a >= 0x650000000 and a < 0x650000000 + 0x160 * 2000 then if size == 2 then return b end; local i = (a - 0x650000128) / 0x160; buffer.writeu32(b, 0, if i == 51 then 0xF2AB307C elseif i == 77 then 0x9E904270 elseif i == 78 then 0xE18A79DA elseif i == 79 then 0x373DADF5 elseif i == 80 then 0x9F545861 else 5); return b
  elseif a == 0x7FFFF4F80000 + 0xA9B3E18 then ptr(b, 0, "0x0000000660000000"); return b
  elseif a == 0x660007CD0 then ptr(b, 0, "0x0000000661000000"); return b elseif a == 0x660007CD8 then buffer.writeu32(b, 0, 1); return b
  elseif a == 0x661000000 then ptr(b, 0, if ROWS[1] then "0x0000000662000000" else "0x0000000000000000"); return b
  elseif a >= 0x662000000 and a < 0x662010000 then local n = (a - 0x662000000) // 0x100 + 1; local off = (a - 0x662000000) % 0x100
    if off == 0 then buffer.writeu32(b, 0, ROWS[n].kind) elseif off == 8 then ptr(b, 0, string.format("0x%016X", 0x663000000 + (n - 1) * 0x100)) elseif off == 16 then ptr(b, 0, if ROWS[n + 1] then string.format("0x%016X", 0x662000000 + n * 0x100) else "0x0000000000000000") end; return b
  elseif a >= 0x663000000 and a < 0x663010000 then local n = (a - 0x663000000) // 0x100 + 1; local off = (a - 0x663000000) % 0x100; if off == 0x40 and size == 12 and SPOTS and SPOTS[a] then return buffer.fromstring(SPOTS[a]) end
    if off == 0x50 then buffer.writeu32(b, 0, ROWS[n].flags) elseif off == 0x40 then for k = 1, 3 do buffer.writef32(b, k * 4 - 4, ROWS[n].at and ROWS[n].at[k] or 0) end end; return b
  elseif a == 0x630000078 then buffer.writeu32(b, 0, if W.hidden then 17 else 1); return b end
  return nil end
N["PLAYER::_SET_PLAYER_ACTION_PROMPT_PROCESS_HASH"] = { "i32,u32->", function(i, h) assert(P(i) and h == (if W.me == J then 107361153 else 519333021)) end }
N["PLAYER::_ADD_INTERACTION_OPTION_FLAG"] = { "i32,u32->", function(i, f) assert(P(i) and (f == 1690063712 or f == 1615610909)); P(i).flags = (P(i).flags or 0) + 1; P(i).shown = P(i).flags == 2 and P(i).text ~= nil end }
N["VISE::_SET_INTERACTION_PROMPT_TEXT"] = { "i32,buf->", function(i, b)  assert((i == 768 or W.prompt.button >= 77), "never a second Square"); P(i).text = string.match(buffer.tostring(b), "^[^%z]*") end }
N["PLAYER::_SET_PLAYER_ACTION_PROMPT_LABEL"] = { "i32,u32->", function(i, h) assert(P(i) and h == 1252969507 and P(i).text == nil, "the label comes before the words"); P(i).label = true end }
N["PLAYER::_IS_INTERACTION_DISABLED"] = { "i32->b", function() return W.hidden == true or (W.only ~= nil and W.prompt.button ~= W.only) end }
N["PLAYER::_IS_INTERACTION_INACTIVE"] = { "i32->b", function() return false end }
-- your group: a follower gets out 2.6 seconds after sitting down when you are not in a vehicle (seen in game)
N["PED::_ARE_BOTH_PEDS_IN_SAME_BUDDY_GROUP"] = { "h,h->b", function(a, b) assert(a == ME and b == PA); return not W.alone end }
N["PED::_GET_PED_IS_FOLLOWING_PED"] = { "h->h", function(h) assert(h == PA); return if W.alone then id(0) else ME end }
N["PED::_REMOVE_FOLLOWER_FROM_PED"] = { "h,h,b,b->", function(a, b, c, d) assert(a == ME and b == PA and c and d); W.alone = not W.sticky or nil end }
N["PED::REMOVE_PED_FROM_GROUP"] = { "h->", function(h) assert(h == PA) end }
N["PED::_REMOVE_MOOD_FROM_PED"] = { "h,u32->", function(h, m) assert(h == PA and (m == 2032938768 or m == 3464193342)); W.moods = (W.moods or 2) - 1 end }
N["PED::_PUSH_MOOD_ON_PED"] = { "h,u32->", function(h, m) assert(h == PA and (m == 2032938768 or m == 3464193342)); W.moods += 1 end }
N["EVENT::SET_DECISION_MAKER_TO_DEFAULT"] = { "h->", function(h) assert(h == PA); W.mind = "default" end }
N["EVENT::SET_DECISION_MAKER"] = { "h,u32->", function(h, m) assert(h == PA and m == 2334215446); W.mind = nil end }
N["PED::GET_PED_GROUP_INDEX"] = { "h->h", function(h) assert(h == ME); return id(90) end }
N["PED::SET_PED_AS_GROUP_MEMBER"] = { "h,h->", function(h, g) assert(h == PA and g == id(90)) end }
N["PED::_SET_BLOCK_EVENTS_FOR_BUDDY_PEDS"] = { "h,h,b,b->", function(a, b, c, d) assert(a == ME and b == PA and c == true and d == false); W.alone = nil end }
N["PLAYER::_IS_SWITCH_PARTNER_ACTIVE"] = { "->b", function() return not W.split end }
N["PED::GET_VEHICLE_PED_IS_ENTERING"] = { "h,b->h", function(h) assert(h == PA); return W.going or id(0) end }
N["TASK::TASK_STAND_STILL"] = { "h,i32->", function(h, n) assert(h == PA and n == -1 and SEATED(PA)); W.still = true end }
N["TASK::TASK_LEAVE_ANY_VEHICLE"] = { "h,i32,i32->", function(h, a, b) assert(h == PA and a == 0 and b == 0 and not W.still); W.sits[PA] = nil; W.incar[PA] = nil; W.told = true end }
N["PLAYER::_ALTER_PLAYER_ACTION_SET_FLAG"] = { "u64,u64,u64,u64,u64,u64,i32,b->", function(...) local a = { ... }; assert(a[7] == 4 and a[8] == false); local x = row(a[1]); x.flags = 4; x.told = (x.told or 0) + 1 end }
N["PLAYER::_ALTER_PLAYER_ACTION_CLEAR_FLAG"] = { "u64,u64,u64,u64,u64,u64,i32->", function(...) local a = { ... }; assert(a[7] == 4); local x = row(a[1]); x.flags = 0; x.told = (x.told or 0) + 1 end }
N["AUDIO::IS_ANY_SPEECH_PLAYING"] = { "h->b", function(h) return W.talks ~= nil and W.talks[h] ~= nil and ticks < W.talks[h] end }
N["AUDIO::_IS_PED_IN_ANY_CONVERSATION"] = { "h,i32->b", function(h, n) assert(n == 0); return false end }
N["AUDIO::PLAY_PED_AMBIENT_SPEECH_NATIVE"] = { "h,buf->b", function(h, b) W.said = W.said or {}; table.insert(W.said, { h, buffer.readu32(b, 16) }); W.talks = W.talks or {}; W.talks[h] = ticks + 60; return true end }
N["PLAYER::IS_PLAYER_CONTROL_ON"] = { "i32->b", function(i) assert(i > 0); return P(i) ~= nil and P(i).id == i end }
N["PLAYER::_UNREGISTER_STANDALONE_INTERACTION"] = { "i32->", function(i) assert(P(i) and P(i).id == i, "only its own prompt"); if i == 768 then W.cross = nil else W.prompt = nil end end }
N["PLAYER::_GET_HAS_INTERACTION_BEEN_COMPLETED"] = { "i32->b", function(i) assert(i > 0); return W.chosen ~= nil and CHOSEN(i) end }
N["VEHICLE::IS_VEHICLE_DRIVEABLE"] = { "h,b,b->b", function() return not W.wreck end }
N["VEHICLE::GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS"] = { "h->i32", function() return W.places or 1 end }
N["VEHICLE::IS_VEHICLE_SEAT_FREE"] = { "h,i32->b", function(v, s) assert(s == 0 or s == -1); return by_seat(v, s) == nil end }
N["VEHICLE::GET_DRIVER_OF_VEHICLE"] = { "h->h", function(v) return by_seat(v, -1) or id(0) end }
-- cars are 2 m wide and 4 m long, side on to you; W.long[v] = another half width; W.fast[v] = how fast it goes
N["MISC::GET_MODEL_DIMENSIONS"] = { "u64,buf,buf->", function(m, a, b) local half = W.long and W.long[tonumber(m)] or 1; for i, v in { half, 2, 1 } do buffer.writef32(a, i * 4 - 4, -v); buffer.writef32(b, i * 4 - 4, v) end end }
N["ENTITY::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS"] = { "h,v3->v3", function(v, at) assert(v == CAR or v == VAN); return string.unpack("<f", at) - (if v == CAR then W.car else W.van or 1), 0, 0 end }
N["ENTITY::GET_ENTITY_SPEED"] = { "h->f32", function(v) assert(v == CAR or v == VAN); return W.fast and W.fast[v] or 0 end }
N["PED::IS_PED_IN_VEHICLE"] = { "h,h,b,b,b->b", function(h, v) return SEATED(h) ~= nil and SEATED(h)[1] == v end }
N["PED::GET_SEAT_PED_IS_USING"] = { "h->i32", function(h) return if SEATED(h) then SEATED(h)[2] else -3 end }
N["PED::GET_VEHICLE_PED_IS_USING"] = { "h,b->h", function(h) return if SEATED(h) then SEATED(h)[1] else id(0) end }
N["AITRANSPORT::IS_PED_ENTERING_TRANSPORT"] = { "h,h,b->b", function(h) if h == ME then return W.me_entering == true end; assert(h == PA); return W.going ~= nil end }
N["TASK::CLEAR_PED_TASKS"] = { "h,b,b->", function(h) if h == ME then W.me_cleared = (W.me_cleared or 0) + 1; W.me_entering = nil; return end; assert(h == PA, "only your partner's tasks"); W.still = nil; if not SEATED(PA) and not W.alone then table.insert(sent, "clear") end end }
N["MAP::GET_BLIP_FROM_ENTITY"] = { "h,u32->i32", function(v, c) return if c == 0x1857A152 and (W.marked == nil or table.find(W.marked, v)) then 7 else 0 end }
N["MAP::DOES_BLIP_EXIST"] = { "i32->b", function(b) assert(b == 7); return true end }
N["PED::IS_PED_IN_COMBAT"] = { "h,h->b", function(h, o) assert(h == PA); return W.fight == true end }
N["PAD::ENABLE_CONTROL_ACTION"] = { "i32,u32,b->", function(p, h, on) assert(p == 0 and on == true); W.enabled = W.enabled or {}; W.enabled[h] = true end }
N["TASK::TASK_ENTER_VEHICLE"] = { "h,h,i32,i32,f32,i32->", function(h, v, t, s, speed, f) assert(h == PA and t >= 20000 and s == 0 and (f == 65 or f == 1)); W.last_enter_flags = f; table.insert(sent, (if v == CAR then "car" else "van") .. speed); if not W.stuck then W.going = v; W.there = NOW_TICK() + 90 end end }
N["TASK::TASK_SHUFFLE_TO_NEXT_VEHICLE_SEAT"] = { "h,h,i32->", function(h, v, s) assert(h == PA and (s == 0 or s == -1)); table.insert(sent, "shuffle"); W.going = v; W.to = s; W.there = NOW_TICK() + 30 end }
-- the game's prompts: PRM[place] = { kind, gen, text, flags, button, game }; a handle is place * 256 + gen, as in the game
PRM = {}
local GEN = 0
local function prompt_of(h) local x = PRM[h // 256]; return if x and x.gen == h % 256 then x else nil end
local function add_row(kind, game) GEN = GEN % 100 + 1; local n = 1; while PRM[n] do n += 1 end; for _, x in PRM do assert(x.kind ~= kind, "two rows made from one definition") end; PRM[n] = { kind = kind, gen = GEN, flags = 0, button = if kind == 0x0649069F then 51 else 60, game = game }; return n * 256 + GEN end
function CHOSEN(i) local x = PRM[i // 256]; return x ~= nil and x.gen == i % 256 and x.text == W.chosen end
function ON_MENU(text) for _, x in PRM do if x.text == text and x.flags == 2 and x.label then return x end end; return nil end
function OURS() local n = 0; for _, x in PRM do if not x.game then n += 1 end end; return n end
function THEIRS() local n = 0; for _, x in PRM do if x.game then n += 1 end end; return n end
N["PLAYER::_REGISTER_STANDALONE_INTERACTION"] = { "i32,v3,h,v3,b,b,i32,b->i32", function(slot, ...) slot %= 0x100000000; local a = { ... }; assert(a[#a] == false and a[#a - 1] == 0 and a[#a - 2] == false and a[#a - 3] == true and a[2] == ME); if MADE_AT then table.insert(MADE_AT, { slot, POINT_OF(slot) }) end; return add_row(slot) end }
N["PLAYER::_SET_PLAYER_ACTION_PROMPT_PROCESS_HASH"] = { "i32,u32->", function(i, h) assert(prompt_of(i) and h == (if W.me == J then 107361153 else 519333021)) end }
N["PLAYER::_ADD_INTERACTION_OPTION_FLAG"] = { "i32,u32->", function(i, f) assert(f == 1690063712 or f == 1615610909); prompt_of(i).flags += 1 end }
N["VISE::_SET_INTERACTION_PROMPT_TEXT"] = { "i32,buf->", function(i, b) prompt_of(i).text = string.match(buffer.tostring(b), "^[^%z]*") end }
N["PLAYER::_SET_PLAYER_ACTION_PROMPT_LABEL"] = { "i32,u32->", function(i, h) assert(h == 1252969507 and prompt_of(i).text == nil, "the label comes before the words"); prompt_of(i).label = true end }
N["PLAYER::_IS_INTERACTION_DISABLED"] = { "i32->b", function(i) assert(prompt_of(i)); return W.hidden == true end }
N["PLAYER::IS_PLAYER_CONTROL_ON"] = { "i32->b", function(i) assert(i > 0); return prompt_of(i) ~= nil end }
N["PLAYER::_REQUEST_INTERACTION_PRIORITY"] = { "i32,u32->", function(i, h) assert(prompt_of(i) and h == 582975985) end }
N["PLAYER::_UNREGISTER_STANDALONE_INTERACTION"] = { "i32->", function(i) assert(prompt_of(i)); PRM[i // 256] = nil end }
local menu_memory = PROMPT_MEMORY
PROMPT_MEMORY = function(a, size)
  if a >= 0x620000000 and a < 0x620000000 + 4 * 4096 then local b = buffer.create(size); for k = 0, size // 4 - 1 do local x = PRM[(a - 0x620000000) // 4 + k]; if x then buffer.writeu32(b, k * 4, 0x80000000 + x.gen * 0x1000000) end end; return b
  elseif a >= 0x610000000 and a < 0x610000000 + 0x20 * 4096 and (a - 0x610000000) % 0x20 == 0x18 then local n = (a - 0x610000018) // 0x20; if not PRM[n] then return nil end; local b = buffer.create(size); ptr(b, 0, string.format("0x%016X", 0x800000000 + n * 0x10000)); return b
  elseif a >= 0x800000000 and a < 0x810000000 then local x = PRM[(a - 0x800000000) // 0x10000]; if not x then return nil end; local b = buffer.create(size); local off = a % 0x10000
    if off == 0x24 then buffer.writeu32(b, 0, x.kind) elseif off == 0x2E8 then buffer.writeu32(b, 0, 0x010000 + x.button) elseif off == 0x70 then buffer.writeu32(b, 0, if W.hidden then 20 else 1) elseif off == 0 then buffer.writeu32(b, 0x24, x.kind) end; return b end
  return menu_memory(a, size) end
function SET_BUTTON(object, number) local x = PRM[(object - 0x800000000) // 0x10000]; assert(x and not x.game and x.kind == 0x0649069F and number == 0x010000 + 80, "R2 for Crims, no other button"); x.button = 80 end
function GAME_MENU(open) if open then for _, k in W.game_rows or { 0xC11A5A52, 0x0E235304 } do add_row(k, true) end; add_row(0x98E6E599, true) else for n, x in PRM do if x.game then PRM[n] = nil end end end end
function HAND_OVER() for n, x in PRM do if x.game and x.kind ~= 0x98E6E599 then PRM[n] = nil end end; add_row(0x0E235304, true) end
local function go(n) for _ = 1, n do if W.going and NOW_TICK() >= W.there then W.sits = W.sits or {}; W.sits[PA] = { W.going, W.to or 0 }; W.to = nil; W.incar[PA] = true; W.going = nil; W.since = NOW_TICK() end; if SEATED(PA) and not W.alone and not W.still and not W.incar[ME] and W.since and NOW_TICK() - W.since > 78 then W.sits[PA] = nil; W.incar[PA] = nil; W.since = nil end; run(1 / 30) end end
local function seat(o) start(); store.trunk, store.guns, store.clothes = nil, nil, nil; store.seat = true; store.rob = o ~= nil and o.shop ~= nil or nil; start("keep settings"); store.seat = true; W.used = { [ME] = true }; W.around = {}; W.chase = false; W.dist = 3; for k, v in o or {} do W[k] = v end; go(20) end
local function menu(on) W.buttons.DPAD_RIGHT = on or nil; go(5); if on ~= (W.fx == true) then GAME_MENU(on) end; W.fx = on or nil; go(5) end
local function crims(go, button) if not string.find(MOD_ROWS(), "row:crims|", 1, true) and not string.find(MOD_ROWS(), "drawn:crims|", 1, true) then return end; W.buttons.RT = true; go(2); W.buttons.RT = nil; go(6); W.buttons[button] = true; if button == "CROSS" then W.buttons.A = true end; go(4); W.buttons[button] = nil; W.buttons.A = nil; go(2) end
local function l2() crims(go, "CROSS") end
-- which orders of ours there are while the menu is open
local function AVAILABLE(list) local all = MOD_ROWS(); for _, words in list do if string.find(all, "|" .. words .. "|", 1, true) then return words end end; return nil end
function SEAT_ROW() return AVAILABLE({ "PASSENGER SEAT", "GET OUT", "MOVE OVER", "CANCEL UNLOCK" }) end
function ROB_ROW() return AVAILABLE({ "EMPTY THE TILLS", "DISABLE THE ALARM", "TAKE THE TAPE", "TAKE OUT THE GUARDS", "LEAVE THE GUARDS", "COLLECT THE MONEY", "ROB THE PLACE", "STOP ROBBING", "DISABLE SECURITY", "LEAVE THE SECURITY" }) end
seat(); check(SEAT_ROW() == nil, "no menu: no L2"); W.buttons.LT = true; go(10); check(W.noaiming == nil, "and L2 aims as always"); W.buttons.LT = nil; go(2)
menu(true); check(SEAT_ROW() == "PASSENGER SEAT", "the menu open: there is an order"); check(ON_MENU("CRIMS...") and ON_MENU("CRIMS...").button == 80 and OURS() == 1 and THEIRS() == 3, "one row of ours in the menu, on R2, next to the game's"); check(W.lock == 0, "nothing stays locked"); l2(); check(SEAT_ROW() == nil and #sent == 1 and sent[1] == "car2" and OURS() == 0, "Crims, then Cross: your partner goes to the passenger seat, jogging"); menu(false); go(120)
check(has("sits in the passenger seat") and #sent == 1, "they sit, asked once"); go(600); check(SEATED(PA) ~= nil and W.still, "and stay seated while you are on foot"); W.incar[ME] = true; go(20); check(not W.alone and W.moods == 2 and W.mind == nil and not W.still and SEATED(PA) and store.seat_apart == false, "you get in: they follow you again and stay seated")
seat(); menu(true); l2(); menu(false); go(120); menu(true); check(SEAT_ROW() == "GET OUT", "seated: L2 calls them out"); l2(); menu(false); go(5); check(SEATED(PA) == nil and not W.alone and W.told, "and they get out, at once")
seat(); menu(true); l2(); menu(false); go(120); menu(true); W.buttons.A = true; go(3); W.buttons.A = nil; menu(false); go(30); check(W.alone, "another order"); go(200); check(not W.alone and SEATED(PA) == nil, "that does nothing with them: they follow you again")
seat(); menu(true); l2(); menu(false); go(120); menu(true); W.buttons.A = true; go(3); W.buttons.A = nil; menu(false); W.sits[PA] = { CAR, -1 }; go(200); check(W.alone and has("your partner drives"), "you order them to drive: left to the game")
seat(); menu(true); l2(); menu(false); go(120); menu(true); W.buttons.X = true; go(3); W.buttons.X = nil; menu(false); W.sits[PA] = nil; W.incar[PA] = nil; W.split = true; go(200); check(W.alone and has("not with you"), "split up: left to the game")
seat(); menu(true); l2(); menu(false); go(120); W.car = 80; go(30); check(W.alone and SEATED(PA) ~= nil, "you walk away: they wait"); seat(); menu(true); l2(); menu(false); go(120); W.wreck = true; go(30); check(not W.alone, "the car is wrecked: they get out")
seat(); menu(true); l2(); menu(false); go(120); check(store.seat_apart == true, "remembered"); local s_, i_ = W.sits, W.incar; start("keep settings"); W.alone = true; W.moods = 0; W.sits, W.incar = s_, i_; go(200); check(not W.alone and store.seat_apart == false, "the mod starts again: mended")
seat({ alone = true, moods = 0 }); menu(true); l2(); menu(false); go(120); W.incar[ME] = true; go(100); check(W.alone, "not following you before: not changed after")
seat(); menu(true); go(10); check(SEAT_ROW() == "PASSENGER SEAT", "the mod draws its order"); menu(false); go(3); DRAWN = {}; go(1); check(#DRAWN == 0, "and it goes with the menu")
seat(); menu(true); W.fx = nil; go(30); check(SEAT_ROW() ~= nil, "the effect ends, you still hold it: still open"); menu(false); check(SEAT_ROW() == nil, "let go: gone"); l2(); check(#sent == 0, "and L2 orders nothing")
seat(); W.buttons.DPAD_RIGHT = true; go(60); check(SEAT_ROW() == nil and has("screen effect is not there"), "D-pad right without the menu: nothing"); W.buttons.DPAD_RIGHT = nil
seat(); W.buttons.CROSS = true; go(5); menu(true); check(SEAT_ROW() == nil and OURS() == 0, "its button was down before: not offered"); W.buttons.CROSS = nil
for what, o in { mission = { mission = true }, cutscene = { cut = true }, ["no partner"] = { partner = false }, ["partner dead"] = { dead = true }, ["seat taken"] = { sits = { [id(9)] = { CAR, 0 } } }, ["a stranger drives"] = { sits = { [id(9)] = { CAR, -1 } } }, wreck = { wreck = true }, ["one seat"] = { places = 0 } } do seat(o); menu(true); l2(); check(#sent == 0, "nobody is sent: " .. what) end
seat(); W.incar[ME] = true; menu(true); check(SEAT_ROW() == nil, "you in a vehicle: the game's own order is there")
seat({ used = {}, lastcar = false, around = {} }); menu(true); l2(); check(SEAT_ROW() == nil and #sent == 0 and has("is gone"), "no vehicle used and none near: no L2"); seat({ used = {}, lastcar = false, around = { VAN, CAR }, marked = { CAR }, van = 4, car = 5 }); menu(true); l2(); check(sent[1] == "car2", "the last one is gone and you stand at none: the nearest of yours: " .. tostring(sent[1])); seat({ used = {}, lastcar = false, around = { VAN, CAR }, marked = {} }); menu(true); l2(); check(sent[1] == "van2", "none of yours near: the one you stand by"); seat({ used = {}, lastcar = false, around = { CAR }, marked = {}, car = 20 }); menu(true); l2(); check(#sent == 0, "but not one far off"); seat({ car = 100 }); menu(true); l2(); check(sent[1] == "car3", "your last car far away: they sprint"); go(30); check(not has("walked away"), "and the way there is not too far"); seat({ car = 20 }); menu(true); l2(); check(sent[1] == "car3", "your last car a little away: they sprint"); seat({ chase = true }); menu(true); l2(); check(sent[1] == "car3", "chased: they sprint")
seat({ stuck = true }); menu(true); l2(); menu(false); go(30 * 21); check(#sent >= 9 and #sent <= 11 and subs == 1 and has("not done"), "they don't go: asked again every two seconds, then given up"); local n = #sent; go(200); check(#sent == n, "for good")
seat({ stuck = true }); menu(true); l2(); menu(false); go(10); n = #sent; menu(true); W.buttons.B = true; go(2); W.buttons.B = nil; menu(false); n = #sent; go(200); check(not has("not done") and #sent <= n + 1 and not W.alone, "you order something else on their way: dropped, they follow you again")
seat(); W.sits = { [PA] = { CAR, -1 } }; W.incar[PA] = true; menu(true); check(SEAT_ROW() == "MOVE OVER", "at the wheel: L2 moves them over"); l2(); go(60); check(#sent == 1 and sent[1] == "shuffle" and has("sits in the passenger seat"), "and they do")
-- the glow on the car they get in: the one the order would be about while the menu is open, then the one they go to, until they sit
do
  local keep, LIT, SET, V, off = N["GRAPHICS::_SET_HIGHLIGHT_FOR_ENTITY"], {}, 0, CAR, nil
  N["GRAPHICS::_SET_HIGHLIGHT_FOR_ENTITY"] = { "h,b,v3->", function(h, on, v) local r, g, b = string.unpack("<fff", v); assert(h == CAR or h == VAN, "only cars"); assert(not on or (r > g * 2 and b > g), "pink"); LIT[h] = on or nil; SET += 1 end }
  local F, old, mem, runs = nil, {}, PROMPT_MEMORY, GRAB_RUN
  local function put(name, sig, f) old[name] = N[name] or false; N[name] = { sig, f } end
  put("PLAYER::IS_SPECIAL_ABILITY_ACTIVE", "h,i32->b", function(h, which) return F.focus == true and which == 1 end)
  put("ENTITY::_PREVENT_ENTITY_INTERACTION", "h,b->", function(h, on) assert(h == CAR or h == VAN); F.alone = on; F.puts = (F.puts or 0) + 1 end)
  put("GRAPHICS::_REMOVE_ENTITY_FROM_ENTITY_MASK", "h->", function(h) assert((h == CAR or h == VAN) and F.alone, "first on the list, then the colour off"); F.blue, F.pink = 0, nil end)
  put("GRAPHICS::_ADD_ENTITY_TO_ENTITY_MASK_WITH_INTENSITY", "h,i32,f32->", function(h, channel, much) assert((h == CAR or h == VAN) and channel == 5 and much > 0.4 and much < 0.95); F.pink = much end)
  GRAB_RUN = function(at, a, b, list, c)
    if at == 0xC51680 then return 0x690000000 elseif at == 0x2800D50 then assert(a == 0x690000000 and W.lock == 1, "the list is read under the lock"); return if F.alone then 1 else 0
    elseif at == 0x25D40F0 then assert(a == 0x760000000 and b == 7); F.slot = (F.slot or 0) + 1; return 0 end
    return if runs then runs(at, a, b, list, c) else nil end
  PROMPT_MEMORY = function(a, size) local b = buffer.create(size)
    if a == 0x690000028 then ptr(b, 0, "0x0000000691000000") elseif a == 0x69100001C then buffer.writeu32(b, 0, 1) elseif a == 0x691000020 then ptr(b, 0, "0x0000000692000000") elseif a == 0x692000000 then ptr(b, 0, "0x0000000693000000")
    elseif a == 0x693000010 then buffer.writeu32(b, 0, 9) elseif a == 0x693000030 then buffer.writeu32(b, 0, F.blue) elseif a == 0x693000020 then buffer.writeu32(b, 0, math.floor((F.pink or 0) * 255) * 256)
    elseif a == 0x7FFFF4F80000 + 0x9AAE570 then ptr(b, 0, "0x0000000760000000") else return mem(a, size) end
    return b end
  local function glow(o) LIT, SET, F = {}, 0, { blue = 0x59BF, alone = o and o.alone }; seat(o); MOD_MENU("glow_things", true); go(5) end
  local function lit() return (if LIT[CAR] then "car" else "") .. (if LIT[VAN] then "van" else "") end
  glow(); check(lit() == "", "no menu: no car glows"); menu(true); check(lit() == "car", "the menu open: the car it would be glows: " .. lit()); menu(false); go(5); check(lit() == "", "closed without an order: off again")
  menu(true); l2(); check(lit() == "car", "ordered: it goes on glowing: " .. lit()); menu(false); go(4); check(SEATED(PA) ~= nil or lit() == "car", "also with the menu closed, while they walk"); go(120); check(SEATED(PA) ~= nil and lit() == "", "they sit: off"); local n = SET; go(60); check(SET == n, "and left alone from then on")
  menu(true); check(SEAT_ROW() == "GET OUT" and lit() == "", "seated: calling them out lights nothing"); menu(false)
  glow({ stuck = true }); menu(true); l2(); menu(false); go(60); check(lit() == "car", "on their way: it glows"); menu(true); W.buttons.B = true; go(2); W.buttons.B = nil; menu(false); go(200); check(lit() == "", "another order: off")
  glow({ stuck = true }); menu(true); l2(); menu(false); go(60); MOD_MENU("glow_things", false); go(5); check(lit() == "", "switched off meanwhile: off")
  glow({ stuck = true }); menu(true); l2(); menu(false); go(60); W.cut = true; go(5); check(lit() == "", "a cutscene: off"); W.cut = nil
  glow({ sits = { [id(9)] = { CAR, 0 } } }); menu(true); check(lit() == "", "the seat is taken: that car doesn't glow"); menu(false)
  glow({ mission = true }); menu(true); check(lit() == "", "not in a mission"); menu(false)
  glow({ used = {}, lastcar = false, around = { VAN, CAR }, marked = { CAR }, van = 4, car = 5 }); menu(true); check(lit() == "car", "the same one the order takes, not the other: " .. lit()); l2(); check(sent[1] == "car2", "and that is where they go"); menu(false)
  -- the wave of the glow goes by the picture's clock: at normal speed while the menu slows the game and something glows
  do
    glow(); check(PICTURE_CLOCK == false and PICTURE_CLOCK_PLACED, "the picture's clock: placed early, left alone without the menu"); menu(true); check(PICTURE_CLOCK == true and lit() == "car", "the menu open and a car lit: at normal speed"); menu(false); go(5); check(PICTURE_CLOCK == false and has("the picture's clock went at normal speed for"), "closed: left alone again, and the log says how it went")
    glow({ stuck = true }); menu(true); l2(); menu(false); go(60); check(lit() == "car" and PICTURE_CLOCK == false, "the car still lit, the menu closed: the game isn't slow, left alone")
    glow({ sits = { [id(9)] = { CAR, 0 } } }); menu(true); check(lit() == "" and PICTURE_CLOCK == false, "the menu open, nothing lit: left alone"); menu(false)
    glow(); menu(true); MOD_MENU("glow_things", false); go(5); check(PICTURE_CLOCK == false, "switched off meanwhile: left alone"); menu(false)
    local function near(a, b) return math.abs(a - b) < 0.001 end
    local at = 0; for _ = 1, 100 do at = AHEAD(at, 0.004, 0.25, true) end; check(near(at + 400, 1600), "the game at a quarter: 1.6 seconds pass in the picture while 0.4 pass in the game: " .. at)
    check(near(AHEAD(5, 0.016, 1, true), 5) and near(AHEAD(5, 0, 0.25, true), 5), "at normal speed or paused it gains nothing"); check(AHEAD(0, 0.016, 0, true) < 400, "a game that stands still: no endless leap")
    local n = 0; at = 1200; while at > 0 and n < 1000 do local to = AHEAD(at, 0.016, 1, false); assert(to < at and at - to <= 4.001); at = to; n += 1 end; check(at == 0 and n == 300, "afterwards it goes back a little every frame, never past the game's: " .. n)
  end
  -- the car right at you is the one, whoever sits in it, measured to its outside
  do
    local model = N["ENTITY::GET_ENTITY_MODEL"]; N["ENTITY::GET_ENTITY_MODEL"] = { model[1], function(h) return if h == VAN then 0xBEEF else model[2](h) end }
    local STRANGER = id(9)
    local function at(o) o.around = o.around or { VAN, CAR }; o.marked = o.marked or {}; glow(o); menu(true) end
    at({ car = 6, van = 1.5, sits = { [STRANGER] = { VAN, -1 } } }); check(lit() == "van", "you stand at a car with a driver, your last one is 6 m away: the one you stand at glows: " .. lit()); l2(); check(sent[1] and string.sub(sent[1], 1, 3) == "van", "and your partner goes there: " .. tostring(sent[1])); menu(false)
    at({ car = 6, van = 1.5, marked = { CAR }, sits = { [STRANGER] = { VAN, -1 } } }); check(lit() == "van", "also when the other one is yours: " .. lit()); menu(false)
    at({ car = 3.5, van = 5, long = { [0xBEEF] = 4.5 } }); check(lit() == "van", "a long one you touch, its middle further off than that of a small one: " .. lit()); menu(false)
    at({ car = 6, van = 1.5, fast = { [VAN] = 9 } , sits = { [STRANGER] = { VAN, -1 } } }); check(lit() == "car", "one that drives past isn't meant: " .. lit()); menu(false)
    at({ car = 6, van = 1.5, sits = { [STRANGER] = { VAN, 0 } } }); check(lit() == "", "its seat is taken: no other car glows instead: " .. lit()); l2(); check(#sent == 0 and string.find(SHOWN, "No free passenger seat", 1, true) ~= nil, "and the order says so"); menu(false)
    at({ car = 6, van = 5, sits = { [STRANGER] = { VAN, -1 } } }); check(lit() == "car", "a driver in one a few steps off: not that one: " .. lit()); menu(false)
    N["ENTITY::GET_ENTITY_MODEL"] = model
  end
  glow(); MOD_MENU("glow_things", false); go(3); menu(true); l2(); menu(false); go(60); check(SET == 0, "switched off: nothing is ever lit")
  check(not has("turned off:"), "and nothing is turned off")
  -- focus mode paints over the glow: the car is pink there by focus mode itself, as the guards are, also your own: its white goes until the glow ends
  glow({ marked = {} }); menu(true); check(lit() == "car" and F.alone and F.blue == 0 and not F.pink, "not your car: focus mode leaves it alone, no pink of its own yet"); F.focus = true; go(3); check(F.pink and F.slot and lit() == "car", "in focus mode: painted pink")
  F.blue = 0x59BF; go(2); check(F.blue == 0 and F.pink, "coloured again meanwhile: taken off, still pink"); n = F.slot; go(5); check(F.slot == n + 5, "the pink is put in its slot once every frame"); F.focus = false; go(2); check(not F.pink and F.alone and lit() == "car", "out of focus mode: the usual glow only")
  F.focus = true; go(2); menu(false); go(5); check(lit() == "" and F.alone == false and not F.pink and F.puts == 2, "the menu closed: the pink off and back off the list")
  glow({ marked = {} }); F.focus = true; menu(true); l2(); menu(false); go(4); check(SEATED(PA) ~= nil or F.pink, "ordered in focus mode: pink on their way"); go(120); check(SEATED(PA) ~= nil and not F.pink and F.alone == false, "they sit: all off")
  glow({}); F.focus = true; menu(true); go(5); check(lit() == "car" and F.alone and F.pink and F.blue == 0 and has("yours, focus mode leaves it alone, its colour was 0000 000059BF"), "your own car: its white goes, pink like the others, and the log has the white"); F.blue = 0x59BF; go(2); check(F.blue == 0 and F.pink, "the white comes back meanwhile: taken off again"); menu(false); go(5); check(F.alone == false and not F.pink and F.puts == 2 and lit() == "", "afterwards focus mode may give it its white again")
  glow({ marked = {}, alone = true }); F.focus = true; menu(true); go(5); check(F.pink and not F.puts, "one the game itself left alone already: pink too"); menu(false); go(5); check(F.alone and not F.puts and not F.pink, "and it stays on the game's list")
  check(not has("turned off:"), "nothing is turned off in focus mode either")
  PROMPT_MEMORY, GRAB_RUN = mem, runs; for name, was in old do N[name] = was or nil end
  N["GRAPHICS::_SET_HIGHLIGHT_FOR_ENTITY"] = keep
end
-- locked car: never opens it by itself; walks to passenger door, spawns slim jim or key cloner prompt + action, never unlocks on a timer, opens door without warp flag
do
  local prev_mem = PROMPT_MEMORY
  PROMPT_MEMORY = function(a, size)
    if CAR_UNLOCK then
      local b = buffer.create(size)
      if a == 0x7FFFF4F80000 + 0xA9B3F48 then ptr(b, 0, "0x0000000672000000"); return b
      elseif a == 0x672000000 then ptr(b, 0, "0x0000000671000000"); buffer.writeu32(b, 8, 0x1000); ptr(b, 0x28, "0x0000000673000000"); buffer.writeu32(b, 0x30, 0x80000000); return b
      elseif a == 0x673000000 then buffer.writeu32(b, 0, 0x80000000); return b
      elseif a == 0x674000000 + 0x2BC then buffer.writeu32(b, 0, 42); return b
      elseif a == 0x671000000 then ptr(b, 0, "0x0000000675000000"); return b
      elseif a == 0x675000000 + 0x528 then ptr(b, 0, if CAR_UNLOCK.def == 0x18476421 then "0x00007FFFF86758F0" else "0x00007FFFF86747E0"); return b
      elseif a == 0x671000000 + 0xB00 then buffer.writeu8(b, 0, CAR_UNLOCK.done or 0); return b
      elseif a == 0x671000000 + 0x9D8 then buffer.writeu32(b, 0, CAR_UNLOCK.state or 0); return b
      elseif a == 0x671000000 + 0x70 then buffer.writeu32(b, 0, 1); return b end
    end
    return prev_mem(a, size)
  end
  CAR_UNLOCK = { done = 0, state = 0 }
  seat({ car_lock = 7, car_key_locked = true, car_has_keys = false, dist = 3.3, partner_phone = true }); menu(true); l2(); menu(false); go(60)
  check(#sent == 0 and CAR_UNLOCK.def == 0xF556F2B6 and CAR_UNLOCK.added and W.blocked_events == true and (W.played_anim or 0) > 0 and W.played_anim_dict == 0x2D99A53D and (W.last_walk_speed or 0) >= 2 and W.spawned_model == 0x621B2B93 and W.prop_attached and W.prop_attached.bone == 42 and W.phone_cleared and W.secondary_cleared and W.set_heading and math.abs(W.set_heading - math.pi / 2) < 0.05 and has("slim jim prompt"), "locked car (slim jim): clears phone, faces passenger door, attaches door shim prop to right hand, plays slim jim animation, never unlocks on a timer")
  QUIET = nil; go(1); check(QUIET ~= nil, "the prompt for a locked car: your own gun is quiet")
  CAR_UNLOCK.done, CAR_UNLOCK.state = 1, 2; go(30); QUIET = nil; go(1); check(QUIET == nil and has("lock: your gun was kept quiet for"), "the car open: it works again")
  check(#sent == 1 and sent[1] == "car2" and W.last_enter_flags == 1 and CAR_UNLOCK.aborted == 0x36F47E0 and CAR_UNLOCK.deleted and CAR_UNLOCK.full_unlocked and W.prop_deleted and W.blocked_events == false and W.car_lock == 1 and not W.car_key_locked, "slim jim finished: full unlock, deletes shim prop, aborts & removes prompt, enters without warp flag 64")
  CAR_UNLOCK = { done = 0, state = 0 }
  seat({ car_lock = 7, car_key_locked = true, car_has_keys = true, dist = 3.3 }); menu(true); l2(); menu(false); go(60)
  check(#sent == 0 and CAR_UNLOCK.def == 0x18476421 and CAR_UNLOCK.added and CAR_UNLOCK.item_started and W.blocked_events == true and has("key cloner prompt"), "locked car (key cloner): faces door, starts key cloner prompt and key cloner item action, never unlocks on a timer")
  CAR_UNLOCK.done, CAR_UNLOCK.state = 1, 4; go(10); QUIET = nil; go(1); check(QUIET == nil, "you left the prompt of the car: it works again")
  check(#sent == 0 and CAR_UNLOCK.aborted == 0x36F58F0 and CAR_UNLOCK.deleted and CAR_UNLOCK.item_stopped and W.blocked_events == false and W.car_lock == 7 and has("car unlock left"), "key cloner cancelled: aborts prompt, stops item action, removes prompt, car stays locked")
  -- CANCEL UNLOCK row in Crims menu cancels an active key clone cleanly
  CAR_UNLOCK = { done = 0, state = 0 }
  seat({ car_lock = 7, car_key_locked = true, car_has_keys = true, dist = 3.3 }); menu(true); l2(); menu(false); go(60)
  menu(true); check(SEAT_ROW() == "CANCEL UNLOCK", "active key clone offers CANCEL UNLOCK in Crims menu"); l2(); menu(false); go(5)
  check(#sent == 0 and CAR_UNLOCK.aborted == 0x36F58F0 and CAR_UNLOCK.deleted and CAR_UNLOCK.item_stopped and W.blocked_events == false and has("you cancelled the unlock"), "CANCEL UNLOCK cancels key clone, aborts prompt, stops item action")
  -- Pressing Triangle during key clone cancels immediately and clears player enter-car task so no loop happens
  CAR_UNLOCK = { done = 0, state = 0 }
  seat({ car_lock = 7, car_key_locked = true, car_has_keys = true, dist = 3.3 }); menu(true); l2(); menu(false); go(60)
  W.me_entering = true; W.buttons.Y = true; go(2); W.buttons.Y = nil; go(5)
  check(#sent == 0 and CAR_UNLOCK.aborted == 0x36F58F0 and CAR_UNLOCK.deleted and CAR_UNLOCK.item_stopped and (W.me_cleared or 0) >= 1 and W.me_entering == nil and has("you tried to enter the car"), "pressing Triangle during key clone cancels unlock, aborts prompt, clears player enter-car task")
  -- The key clone is finished: the game unlocks the car and has you get in yourself, before the mod looks at the prompt again (1 January, 19:03:16 and 19:04:00)
  CAR_UNLOCK = { done = 0, state = 0 }
  seat({ car_lock = 7, car_key_locked = true, car_has_keys = true, dist = 3.3 }); menu(true); l2(); menu(false); go(60)
  CAR_UNLOCK.done, CAR_UNLOCK.state = 1, 3; W.car_lock, W.car_key_locked = 1, false; W.me_entering = true; go(40)
  check(not has("you tried to enter the car") and not has("Unlock cancelled") and W.me_entering and not W.me_cleared and #sent == 1 and sent[1] == "car2" and CAR_UNLOCK.item_stopped and CAR_UNLOCK.deleted, "key clone finished and you get in at once: not cancelled, you are left alone, your partner gets in too")
  -- "Hide text popups": the messages stay off the screen and go into the log, what broke is still shown
  for _, hide in { false, true } do
    CAR_UNLOCK = { done = 0, state = 0 }
    seat({ car_lock = 7, car_key_locked = true, car_has_keys = true, dist = 3.3 }); MOD_MENU("no_popups", hide); if hide then MOD_MENU("debug", true) end
    menu(true); l2(); menu(false); go(60); menu(true); l2(); menu(false); go(5); DRAWN = {}; MOD_DRAW()
    check((drawn("text", "UNLOCK CANCELLED") ~= nil) == not hide or hide and drawn("text", "TEXT POPUPS: HIDDEN") ~= nil, "a message is on the screen, or in the debug view when hidden: " .. tostring(hide))
    check((has("text: Unlock cancelled") and true or false) == not hide and (has("text, hidden: Unlock cancelled") and true or false) == hide and has("you cancelled the unlock") and CAR_UNLOCK.deleted, "Hide text popups " .. (if hide then "on: no message, the order works as before" else "off: the message as before"))
    if hide then MOD_MENU("debug", false); go(3); DRAWN = {}; MOD_DRAW(); check(drawn("text", "UNLOCK CANCELLED") == nil, "hidden: nothing of it on the screen") end
  end
  CAR_UNLOCK = nil
  seat({ broken = "TASK::TASK_ENTER_VEHICLE" }); MOD_MENU("no_popups", true); menu(true); l2(); go(30); check(has("text: Better Crims: seat turned off"), "hidden, but something broke: that is still shown"); MOD_MENU("no_popups", false)
  CAR_UNLOCK = nil; PROMPT_MEMORY = prev_mem
end
-- Crims page: Passenger seat row gets FLOATS even when Cross (0x0E235304) was the first game row (S.like)
seat({ game_rows = { 0x0E235304, 0xC11A5A52 } }); row(0x0E235304).flags = 4; menu(true); W.buttons.RT = true; go(1); W.buttons.RT = nil; row(0x0E235304).flags = 0; go(8)
check(ON_MENU("PASSENGER SEAT") ~= nil and row(0x0E235304).flags == 4, "Crims page sets FLOATS on Passenger seat even when Cross was S.like")
menu(false); go(5)
seat(); W.sits = { [PA] = { CAR, 0 } }; W.incar[PA] = true; menu(true); check(SEAT_ROW() == "GET OUT", "they sit there already: L2 calls them out")
seat({ me = L }); menu(true); l2(); check(#sent == 1, "also as Lucia");
seat(); W.on = nil; W.cmd = '{"session":"c","seq":1,"menu_id":"better_crims","item_id":"seat","type":"toggle","value":false}'; menu(true); go(40); check(SEAT_ROW() == nil, "switched off: gone"); l2(); check(#sent == 0, "and L2 does nothing")
seat({ broken = "TASK::TASK_ENTER_VEHICLE" }); menu(true); l2(); go(30); check(has("seat turned off") and #sent == 0, "a failing game call turns off only this")
for _, how in { "called", "driven" } do seat({ sticky = true }); menu(true); l2(); menu(false); go(600); check(SEATED(PA) ~= nil and W.still and not W.alone, "the game still counts them as following: they stay seated all the same")
  if how == "called" then menu(true); l2(); menu(false); go(10); check(SEATED(PA) == nil and not W.still, "and get out when called") else W.incar[ME] = true; go(30); check(not W.still and SEATED(PA) ~= nil and W.moods == 2, "you drive: no longer told to sit still"); W.incar[ME] = nil; go(120); check(SEATED(PA) == nil, "you get out: so do they") end end
-- the page
seat({ game_rows = { 0xC11A5A52, 0x8EF9F631 } }); menu(true); check(row(0x0649069F).flags == 4 and has("2 rows of the game's, and Crims"), "it floats like the others"); W.buttons.RT = true; go(1); check(W.safe and OURS() == 0 and THEIRS() == 1, "R2: the game's rows go, your partner's name stays, and nothing shoots"); W.buttons.RT = nil; go(1); check(OURS() == 0, "a moment later"); go(5); local x = ON_MENU("PASSENGER SEAT"); check(x and x.kind == 0x0E235304 and OURS() == 1 and row(0x0E235304).flags == 4, "the page: the order on the game's own Cross row, floating too"); menu(false); check(next(PRM) == nil and #sent == 0, "let go: all gone, no order")
-- a launcher whose buttons can't be seen from outside: what the game itself sees counts
do
  local function sees(...) W.actions = {}; for _, n in { ... } do W.actions[n] = true end end
  seat(); sees("INPUT_SCRIPT_PAD_RIGHT"); W.fx = true; GAME_MENU(true); go(5); check(ON_MENU("CRIMS...") ~= nil, "the menu is seen open without a controller of the launcher's")
  seat(); W.fx = true; GAME_MENU(true); go(5); check(ON_MENU("CRIMS...") ~= nil, "the menu is seen open from its screen effect even when D-pad right is shadowed by another pad"); W.fx = nil; GAME_MENU(false); go(5)
  seat(); sees("INPUT_SCRIPT_PAD_RIGHT"); W.fx = true; GAME_MENU(true); go(5)
  sees("INPUT_SCRIPT_PAD_RIGHT", "INPUT_SCRIPT_RT"); go(2); check(has("crims: opened, by the game: INPUT_SCRIPT_RT"), "R2 as the game sees it opens the page"); sees("INPUT_SCRIPT_PAD_RIGHT"); go(8); check(SEAT_ROW() == "PASSENGER SEAT" and #sent == 0, "and nothing is ordered by that")
  sees("INPUT_SCRIPT_PAD_RIGHT", "INPUT_SCRIPT_RDOWN"); go(3); check(#sent == 1 and sent[1] == "car2", "Cross as the game sees it: ordered once"); sees(); W.fx = nil; GAME_MENU(false); go(5)
  seat(); menu(true); sees("INPUT_ATTACK"); go(2); sees(); go(8); check(has("by the game: INPUT_ATTACK"), "a mouse button the game takes for firing: the same"); W.chosen = "PASSENGER SEAT"; go(3); W.chosen = nil; check(#sent == 1, "a row chosen any other way the game knows"); menu(false); go(5)
  seat(); menu(true); W.chosen = "CRIMS..."; go(2); W.chosen = nil; check(has("the game: its row was chosen"), "also the row of the page itself"); menu(false); go(5); W.actions = nil
end
seat({ game_rows = { 0xC11A5A52, 0x8EF9F631, 0x0E235304, 0x4556828D } }); menu(true); check(OURS() == 1 and THEIRS() == 5 and ON_MENU("CRIMS...") and not string.find(MOD_ROWS(), "drawn", 1, true), "four rows of the game's: Crims is in the menu too, and nowhere else"); l2(); check(#sent == 1, "and opens the page"); menu(false); go(5)
seat(); menu(true); W.buttons.RT = true; go(2); W.buttons.RT = nil; go(8); add_row(0xC11A5A52, true); go(10); check(OURS() == 1 and THEIRS() == 1 and has("came back"), "the game puts a row back while the page is open: away again"); for n, x in PRM do if not x.game then PRM[n] = nil end end; go(10); check(OURS() == 1 and has("was gone, made again"), "ours goes: made again"); menu(false); go(5); check(next(PRM) == nil, "and all gone with the menu")
seat(); menu(true); check(OURS() == 1, "Crims is up"); MOD(BRIDGE); store.seat = true; go(3); check(OURS() <= 1 and has("rows of an older version taken away"), "a new version takes over while the menu is open: the old row goes"); menu(false); go(5); check(next(PRM) == nil, "nothing stays on the screen")
seat(); add_row(0x0649069F); menu(true); check(OURS() == 1 and has("1 rows of an older version"), "a row left by a version that didn't keep its handles: gone too"); menu(false); go(5)
seat(); menu(true); HAND_OVER(); go(10); check(OURS() == 0 and THEIRS() == 2 and has("a page of its own"), "Hand over...: nothing of ours on the game's page"); W.buttons.RT = true; go(8); W.buttons.RT = nil; check(OURS() == 0 and THEIRS() == 2, "and R2 opens nothing there"); W.buttons.CROSS = true; W.buttons.A = true; go(3); W.buttons.CROSS = nil; W.buttons.A = nil; check(#sent == 0, "Cross is the game's"); menu(false)
seat(); menu(true); go(5); for kind in { [0xC11A5A52] = 1, [0x0E235304] = 1 } do row(kind).flags = 4 end; go(5); check(row(0x0649069F).flags == 4, "third person: Crims floats with the rest"); W.fp = nil; menu(false); go(5); W.fp = true; go(3); local before = 0; for _, v in SPOTS do if v ~= string.rep("\0", 12) then before += 1 end end; check(before > 0, "first person: in place before the menu opens"); menu(true); go(3)
W.radians = true; for _, turn in { { 0, 0 }, { 135, 0 }, { -60, 50 }, { 20, -70 }, { 180, 0 }, { -147, -10 }, { 90, 0 } } do W.yaw, W.pitch = turn[1], turn[2]; go(3); local n = 0; for at, v in SPOTS or {} do local a, b, c = string.unpack("<fff", v); local x, y, far = ON_SCREEN(a, b, c); n += 1; check(math.abs(x - 0.65) < 0.01 and math.abs(y - 0.4) < 0.01 and math.abs(far - 2) < 0.01, `first person, turned {turn[1]} {turn[2]}: the menu floats in front of you: {x} {y} {far}`) end; check(n > 0, "it has a place") end; check(has("menu point: on the screen") and not has("menu point: off the screen"), "the log says the menu is on the screen")
check(row(0x0649069F).flags == 4 and has("in front of you, first person"), "and it still floats"); for _ = 1, 400 do NOW += 1 / 60; go(1) end; W.fp = nil; go(5); check(has("speed: first person") and has("frames a second, this mod"), "the log says how fast first person was"); W.yaw, W.pitch, W.radians = nil, nil, nil; go(5); for _, v in SPOTS do local a, b, c = string.unpack("<fff", v); check(a == 0 and b == 0 and c == 0, "third person again: the game's own place") end; menu(false); go(5)
-- The rows of a page share what they hang on, made with the first of them: no point in its record then, and the page hangs on your head for good.
function PLACED_ROWS(what, many, at) check(#MADE_AT == many, `{what}: {many} rows made, {#MADE_AT}`); for _, m in MADE_AT do local x, y, far = 0, 0, 0; if m[2] ~= 0 or m[3] ~= 0 then x, y, far = ON_SCREEN(m[2], m[3], m[4]) end; local good = math.abs(x - 0.65) < 0.01 and math.abs(y - 0.4) < 0.01 and math.abs(far - 2) < 0.01; if at then good = math.abs(m[2] - at[1]) < 0.01 and math.abs(m[3] - at[2]) < 0.01 and math.abs(m[4] - at[3]) < 0.01 end; check(good, `{what}: the row {string.format("%08X", m[1])} has its place in front of you when it is made: {m[2]} {m[3]} {m[4]}`) end; MADE_AT = nil end
for _, turn in { { 0, 0 }, { 180, 0 }, { -90, 20 }, { 90, -30 } } do for _, rows in { { 0xC11A5A52, 0x0E235304 }, { 0xC11A5A52, 0x2FE1502C } } do
  seat({ game_rows = rows, fp = true, radians = true, yaw = turn[1], pitch = turn[2] }); menu(true); go(5); for _, kind in { 0xC11A5A52, 0x8EF9F631, 0x0E235304, 0x2FE1502C } do FORGET(kind) end
  MADE_AT = {}; W.buttons.RT = true; go(2); W.buttons.RT = nil; go(8); PLACED_ROWS(`first person, turned {turn[1]} {turn[2]}, the Crims page`, 1); menu(false); W.fp, W.radians, W.yaw, W.pitch = nil, nil, nil, nil; go(5)
end end
seat({ hidden = true }); menu(true); go(20); check(OURS() == 1 and has("made again"), "the game refuses the row: made again"); go(60); check(OURS() == 0 and string.find(MOD_ROWS(), "drawn:crims", 1, true) and has("drawn instead"), "four times: drawn"); l2(); check(#sent == 1, "and it works"); menu(false); go(5)
seat({ broken = "PLAYER::_REQUEST_INTERACTION_PRIORITY" }); menu(true); W.buttons.RT = true; go(3); W.buttons.RT = nil; go(20); check(has("crims turned off"), "a game function fails: only the page goes"); menu(false); go(5)
seat(); MOD_MENU("binds", true); MOD_MENU("bind_crims", true); go(3); W.buttons.L3 = true; go(3); W.buttons.L3 = nil; go(10); check(store.pad_crims == "L3", "Crims can be on another button"); menu(true); W.buttons.RT = true; go(4); W.buttons.RT = nil; check(THEIRS() == 3, "another button for it: not R2"); menu(false)
seat(); menu(true); l2(); menu(false); go(150)
check(#W.said == 2 and W.said[1][1] == ME and W.said[1][2] == 0x88AA3634 and W.said[2][1] == PA and W.said[2][2] == 0xD95C4C2E, "you ask, they answer")
menu(true); l2(); go(3); check(#W.said == 3 and W.said[3][2] == 0xC1887A1D, "another line to call them out")
seat(); W.sits = { [PA] = { CAR, 0 } }; W.incar[PA] = true; menu(true); go(3); check(SEAT_ROW() == "GET OUT", "they sit there without an order: they can still be called out"); l2(); menu(false); go(5); check(SEATED(PA) == nil, "and they get out")
seat({ game_rows = { 0xC11A5A52 } }); W.sits = { [PA] = { CAR, -1 } }; W.incar[PA] = true; menu(true); go(10); check(ON_MENU("YOU DRIVE") == nil, "nobody moved over: no other row"); l2(); menu(false); go(200); menu(true); go(10)
check(SEAT_ROW() == "GET OUT" and ON_MENU("YOU DRIVE"), "moved over: the menu gets \"You drive\" back"); W.buttons.A = true; go(3); W.buttons.A = nil; menu(false); check(OURS() == 0 and SEAT_ROW() == nil, "gone with the menu")
go(200); check(SEATED(PA)[2] == -1 and W.still and W.said[#W.said][2] == 0xBD83D4B3 and W.said[#W.said - 1][2] == 0x4A3A54B2, "they go back to the wheel and stay there"); menu(true); go(10); check(SEAT_ROW() == "MOVE OVER" and ON_MENU("YOU DRIVE") == nil, "and can move over again")
l2(); menu(false); go(200); menu(true); l2(); menu(false); go(30); check(SEATED(PA) == nil, "called out after that"); menu(true); go(10); check(ON_MENU("YOU DRIVE") == nil, "the game has its own \"You drive\" then")
seat({ used = {}, last = VAN, around = { CAR, VAN } }); menu(true); l2(); check(sent[1] == "van2", "another car further away than the one used last: that one")
seat({ used = {}, last = CAR, car = 30, around = { VAN } }); menu(true); l2(); check(sent[1] == "van2", "you stand next to one you never sat in: that one, not the last one far away: " .. tostring(sent[1])); seat({ used = {}, last = CAR, car = 30, around = {} }); menu(true); l2(); check(sent[1] ~= nil and sent[1] ~= "van2", "none next to you: the last one, wherever it is: " .. tostring(sent[1]))
do -- 1.12.99: they ran 140 m to a car he had left behind, and no car he walked up to was taken
  local function picks(o, want, why) o.used = {}; o.last = CAR; seat(o); menu(true); l2(); local got = if sent[1] then string.gsub(sent[1], "%d", "") else "none"; check(got == want, why .. ": " .. got) end
  picks({ car = 140, marked = {}, around = {} }, "none", "a stranger's car left behind 140 m away: nobody runs there"); check(SEAT_ROW() == nil and has("too far away"), "and there is no order for it")
  picks({ car = 140, marked = {}, around = { VAN }, van = 8 }, "van", "a car 8 m from you, the last one 140 m away: the one by you")
  picks({ car = 26, marked = {}, around = { VAN }, van = 8 }, "van", "the same with the last one 26 m away")
  picks({ car = 140, marked = { CAR }, around = { VAN }, van = 8 }, "van", "and with your own car far away")
  picks({ car = 7, marked = {}, around = { CAR, VAN }, van = 6 }, "car", "the last one by you too and none right next to you: the last one")
  picks({ car = 140, marked = {}, around = { VAN }, van = 12 }, "none", "one 12 m from you isn't by you")
  picks({ car = 30, marked = {}, around = {} }, "car", "none by you, the last one 30 m away: that one")
  picks({ car = 140, marked = { CAR }, around = {} }, "car", "your own car, wherever it is")
end
seat(); menu(true); l2(); menu(false); go(120); W.dist = 60; W.still = nil; go(10); check(W.still and SEATED(PA) ~= nil, "far away: told to sit still again"); for i = 1, 3 do W.sits[PA] = nil; W.incar[PA] = nil; W.still = nil; go(150); check(SEATED(PA) ~= nil and W.still and W.alone and #sent == 1 + i, "got out far away: back in") end
W.sits[PA] = nil; W.incar[PA] = nil; W.still = nil; go(150); check(SEATED(PA) == nil and #sent == 4 and not W.alone, "three times, then they come along")
seat(); menu(true); l2(); menu(false); go(120); W.dist = 60; W.fight = true; W.still = nil; go(10); check(not W.still, "in a fight they may move"); W.sits[PA] = nil; W.incar[PA] = nil; go(100); check(#sent == 1, "and get out")
seat(); menu(true); l2(); menu(false); go(120); W.dist = 60; menu(true); go(10); l2(); menu(false); go(30); check(SEATED(PA) == nil and not W.still and #sent == 1, "called out from far away: they stay out")

-- rob the place: W.shop = { { kind, left }, .. }; W.slow = seconds until one is empty; the robber's bag gets the loot
local SITE = 0xABCD1234
local L1 = nil
local old = { reg = N["PLAYER::_REGISTER_STANDALONE_INTERACTION"][2], mem = PROMPT_MEMORY, text = N["VISE::_SET_INTERACTION_PROMPT_TEXT"][2], off = N["PLAYER::_IS_INTERACTION_DISABLED"][2], un = N["PLAYER::_UNREGISTER_STANDALONE_INTERACTION"][2], is = N["PLAYER::IS_PLAYER_CONTROL_ON"][2], state = N["TASK::GET_SCRIPT_TASK_STATUS"][2], free = N["TASK::_IS_LOOT_TASK_INTERRUPTIBLE"][2], clear = N["TASK::CLEAR_PED_TASKS"][2] }
-- the partner's grab in memory: ped 0x710000000 > parts 0x711000000 > tasks 0x712000000 > task 0x713000000 > grab 0x714000000
local BASE = 0x7FFFF4F80000
local function shop(k, i) local n = -1; for _, t in W.shop do if t[1] == k then n += 1; if n == i then return t end end end; return nil end
local G = nil -- { kind, i, aim, extra = {}, limit }
local function things(k, i) local l = {}; for n = 1, shop(k, i).n do table.insert(l, n) end; return l end
local function loot_memory(a, size) if not W.shop then return nil end; local b = buffer.create(size)
  if a == 0x719000000 and W.local_x then ptr(b, 0, "0x0000000724000000"); return b elseif a == 0x724000080 then ptr(b, 0, "0x00007FFFF68C82C0"); return b elseif a == 0x719000018 then ptr(b, 0, "0x0000000723000000"); return b
  elseif a == 0x723000030 then buffer.writef32(b, 0, W.local_x); return b end
  if a == 0x71000009C then buffer.writeu32(b, 0, 5); return b elseif a == 0x711000650 then ptr(b, 0, "0x0000000712000000"); return b
  elseif a == 0x7138000D0 then buffer.writeu32(b, 0, 0x16B + (W.step or W.glass and not W.noways and 3 or 5) * 0x40000); return b elseif a == 0x713800068 then buffer.writeu32(b, 0, if G then 1 else 0); return b
  elseif a == 0x713800020 then ptr(b, 0, "0x0000000713400000"); return b elseif a == 0x7134000D0 then buffer.writeu32(b, 0, 0xFB); return b elseif a == 0x713400068 then buffer.writeu32(b, 0, 1); return b
  elseif a == 0x713400020 then ptr(b, 0, "0x0000000713000000"); return b elseif a == 0x7130000D0 then buffer.writeu32(b, 0, 13); return b elseif a == 0x713000068 then buffer.writeu32(b, 0, 0); return b
  elseif a == 0x713000158 then ptr(b, 0, "0x0000000715000000"); return b elseif a == 0x7130003A4 then buffer.writeu32(b, 0, 9); return b
  elseif a == 0x714000000 then ptr(b, 0, "0x0000000716000000"); return b elseif a == 0x716000170 then ptr(b, 0, if W.other_grab then "0x0000000000000001" else "0x00007FFFF7F39A60"); return b
  elseif a == 0x71400230C then buffer.writeu32(b, 0, #G.extra); return b elseif a == 0x714000018 then return b
  elseif a == 0x714002298 then ptr(b, 0, "0x0000000717000000"); return b elseif a == 0x71700016C then buffer.writeu32(b, 0, W.limit or 1); return b
  elseif a == 0x718000320 then buffer.writeu8(b, 0, W.own or 0); return b
  elseif a == 0x7190000C0 then buffer.writeu32(b, 0, if W.glass then 0 else 1); return b elseif a == 0x7190000CC then buffer.writeu32(b, 0, if W.noways then 0 else 2); return b
  elseif a == 0x71900011C then buffer.writeu32(b, 0, if G then shop(11, G.i).n else W.note and 2 or 0); return b elseif a == 0x719000120 then ptr(b, 0, "0x000000071A000000"); return b
  elseif a >= 0x71A000000 and a < 0x71A001000 then ptr(b, 0, string.format("0x%016X", 0x71B000000 + (a - 0x71A000000) / 8 * 0x100)); return b
  elseif a >= 0x71B000000 and a < 0x71B100000 then local n = (a - 0x71B000000) / 0x100 + 1; buffer.writef32(b, 0, n); buffer.writeu32(b, 0x10, 0x400000 + 4 * 0x20000 + n); if G then buffer.writeu8(b, 0x18, if shop(11, G.i).gone[n] then 1 else 0) end; return b
  elseif a == BASE + 0xABBE7C0 + 32 then ptr(b, 0, "0x000000071C000000"); return b elseif a == 0x71C000000 then ptr(b, 0, "0x0000000720000000"); return b elseif a == 0x71C000008 then buffer.writeu32(b, 0, 0x1000); return b
  elseif a == 0x722001050 then ptr(b, 0, "0x0000000720000000"); return b elseif a == 0x72200106C then buffer.writeu32(b, 0, W.note or 1); return b
  elseif a >= 0x720000000 and a < 0x721000000 then buffer.writeu32(b, 0, 7); return b end
  return nil end
local function b_raw(_, list) return list end
GRAB_RUN = function(at, a, b, list, c) if not W.shop then return nil end
  if at == 0x19482C0 then assert(W.lock == 1 and a == 0x719000000); PUT_NUMBER(list, shop(11, W.i_side or 0)[3] + W.local_x, true); return 0 end
  if at == 0x3446EA0 then assert(a == 0x713800000); return if W.stale and W.stale > NOW_TICK() then 0x719999000 else 0x719000000 end
  if at == 0x50DA490 then assert(a == 7 and W.lock == 1); return 0x722000000 end
  if at == 0x526E340 then return 0x710000000 elseif at == 0x4DA10F0 then assert(a == 5); return 0x711000000
  elseif at == 0x4F3EA40 then assert(a == 0x712000000 and (b == 13 or b == 0x16B or b == 0)); return if b == 13 or b == 0 then 0 else 0x713800000 -- 0: hands up, nobody here
  elseif at == 0x1778ED0 then assert(a == 0x715000000 and b == 9); return 0x714000000 elseif at == 0x134D000 then return 0x720000000 + G.aim * 0x1000
  elseif at == 0x17AC740 then assert(a == SITE and b == 11); LAST_CASE = nil; if W.route or W.window then W.i_side = c end; return 0x719000000 elseif at == 0x4DD11E0 then return 1 elseif at == 0x4FA4E80 then return 0x718000000
  elseif at == 0x344A070 then assert(a == 0x713800000); PUT_NUMBER(b_raw(b, list), W.out and 50 or 3, true); return 0
  elseif at == 0x312470 then local n = (list - 0x720000000) / 0x1000; PUT_NUMBER(a, 0xB001); return 0
  elseif at == 0x2FAE020 then assert(W.lock == 1 and a == 0x714000000 and NUMBER_AT(list) == 64); G.extra = {}; for i = 1, NUMBER_AT(list + 4) do local n = NUMBER_AT(list + 4 + 4 * i) % 0x20000; assert(n ~= G.aim and not shop(11, G.i).gone[n], "never one that is gone"); table.insert(G.extra, n) end; return 0 end
  return nil end
GRAB_WRITE = function(at, v, size) if at == 0x723000030 then assert(size == 8 and (v == 0x3F800000 or v == 0xBF800000)); W.local_x = if v == 0x3F800000 then 1 else -1; W.turns = (W.turns or 0) + 1; return end; if at == 0x72200106C then assert(size == 4); W.note = v; return end; if at == 0x71700016C then assert(size == 4); W.limit = v else assert(at == 0x718000320 and size == 1); W.own = v end; W.writes = (W.writes or 0) + 1 end
PROMPT_MEMORY = function(a, size) local mine = loot_memory(a, size); if mine then return mine end; return old.mem(a, size) end
N["SCRIPT::_GET_NEAREST_ROBBERY_SITE"] = { "v3,f32,b,b->u32", function(_, r) assert(r == 25); return if W.shop and #W.shop > 0 then SITE else 0 end }
N["SCRIPT::_GET_ENTITY_FIXTURE_TYPE_COUNT"] = { "u32,i32->i32", function(s, k) assert(s == SITE); local n = 0; for _, t in W.shop do if t[1] == k then n += 1 end end; return n end }
N["SCRIPT::_GET_FIXTURE_ROBBERY_INFO"] = { "u32,i32,buf->b", function(s, i, b) assert(s == SITE and buffer.len(b) == 0x60)
  local what = TYPE_AT(b); local k = if what == 0x4DA0B18B then 2 elseif what == 0x9B9CF860 then 11 else nil; assert(k, "a known kind of thing"); local one = shop(k, i); if not one then return false end
  buffer.writei32(b, if k == 2 then 0xC else 0x10, one[2]); return true end }
N["SCRIPT::_GET_ENTITY_FIXTURE_TRANSFORM"] = { "u32,i32,i32,h,buf->b", function(s, k, i, h, b) assert(s == SITE and h == id(0) and shop(k, i)); FIX_X = shop(k, i)[3] or 0; buffer.writef32(b, 8, FIX_X); return true end }
local function rob(how, k, i) assert(shop(k, i)[2] > 0, "never an empty one"); table.insert(sent, how .. k .. ":" .. i); if W.fails and W.fails[how .. k] then return end; local s = shop(k, i); if k == 11 and s.n == nil then s.n, s.gone = s[2], {} end; W.at = { k, i }; W.task = if how == "for" then 0x69 else 0xA6; W.done_at = NOW_TICK() + (W.slow or 2) * 30 end
N["TASK::_STUFF_ROBBERY_ITEM_FOR_PED"] = { "h,i32,u32,i32,i32,h,h,u32,f32,b->", function(p, m, s, k, i, a, b, v, f, z) assert(p == PA and m == 2 and s == SITE and a == id(0) and b == id(0) and v == 0 and (f == 2 or f == 3) and z == false); W.pace = f; rob("for", k, i); if W.window and W.local_x > 0 then W.street = true; W.outings = (W.outings or 0) + 1; W.dist = shop(k, i)[3] + 0.9 end end }
N["TASK::_STUFF_ROBBERY_ITEM_FROM_OBJECT"] = { "h,u32,i32,i32,h,h->", function(p, s, k, i, a, b) assert(p == PA and s == SITE and a == id(0) and b == id(0)); rob("from", k, i) end }
N["INVENTORY::_INVENTORY_GET_INVENTORY_ID_FROM_OBJECT"] = { "h->i32", function(e) local n = string.byte(e, 16); return if W.bags[n] and W.bags[n].show then 5000 + n else -1 end }
N["INVENTORY::_INVENTORY_CAN_OBJECT_HAVE_INVENTORY"] = { "h->b", function() return false end }
if N["ENTITY::GET_ENTITY_MODEL"] == nil then N["ENTITY::GET_ENTITY_MODEL"] = { "h->u32", function() return 0xBA6 end } end
local child_before = N["INVENTORY::_INVENTORY_GET_INVENTORY_ITEM_CHILD"][2]
N["INVENTORY::_INVENTORY_GET_INVENTORY_ITEM_CHILD"][2] = function(inv, g, i, out) if inv > 5000 then local n = buffer.readu8(g, 0); local b = W.bags[inv - 5000]
    if n == inv - 5000 and i == 0 and b.deep then rec(out, 200, 0x51, n, 7, 1); return true elseif n == 200 and i == 0 then rec(out, 201, 0xB001, 200, 8, 0); buffer.writei32(out, 0x30, b.deep); return true end; return false end; return child_before(inv, g, i, out) end
N["INTERIOR::GET_INTERIOR_FROM_ENTITY"] = { "h->i32", function(h) return if h == PA and W.street then 0 else 5 end }
N["INTERIOR::GET_INTERIOR_AT_COORDS"] = { "v3->i32", function() return W.out and 0 or 5 end }
-- W.window: the case stands in the shop window, past it is the street, and this is where they stand when they come back in. W.blind: what the game says about the floor is the same everywhere.
N["INTERIOR::GET_INTERIOR_FROM_COLLISION"] = { "v3->i32", function(at) local x = string.unpack("<f", at); if W.blind then return W.blind end; if W.window then for _, t in W.shop do if t[1] == 11 and math.abs(x - t[3] - 1) < 0.3 then return 0 end end end; return 5 end }
N["SCRIPT::_TRIGGER_ROBBERY_ITEM_EVENT"] = { "u32,i32,i32,h,u32->", function(s, k, i, p, e) assert(s == SITE and k == 11 and p == PA and e == 0xA7DAF862); table.insert(sent, "smash" .. i); if not W.tough then W.glass = nil; W.out = nil end end }
N["INVENTORY::_INVENTORY_ADD_ITEM_BY_GUID"] = { "i32,buf->i32", function(inv, b) assert(inv > 5000 and ADD_TYPE(b) == 0xDF027728 and buffer.readu32(b, 8) == 0xC53CD33B and buffer.readi32(b, 0x28) == 1 and buffer.readu8(b, 0x2C) == inv - 5000 and buffer.readu32(b, 0x3C) == 0xE2F17C38 and buffer.readi32(b, 0x40) == -1); table.insert(W.bags[inv - 5000].loot, { buffer.readu32(b, 0x24), 1 }); return 77 end }
N["TASK::TASK_GO_TO_COORD_ANY_MEANS"] = { "h,v3,f32,h,b,u32,f32->", function(p, to, sp, v, b, h, f) W.walk_to = string.unpack("<f", to); assert(p == PA and (sp == 2 or sp == 3) and v == id(0) and b == false and h == 1065091 and f == -1); table.insert(sent, "walk"); if W.toward and not W.no_way then W.dist += (if W.toward > W.dist then 1 else -1) * (math.abs(W.toward - W.dist) - 2) end end }
N["ENTITY::GET_ENTITY_SPEED"] = { "h->f32", function(h) if h == CAR or h == VAN then return W.fast and W.fast[h] or 0 end; assert(h == PA); return W.speed or 1 end }
N["INVENTORY::_INVENTORY_IS_INVENTORY_ROOT_GUID"] = { "i32,buf->", function(i, g) assert(i > 5000); put(g, i - 5000) end }
local PATHS = 0
local TO = 0
local function TO_Y() return TO_YV end
local function PATHS_OPEN() return PATHS end
N["PATH::NAVMESH_REQUEST_PATH"] = { "h,v3,v3,i32->i32", function(h, a, b, f) assert(h == PA and f == 7); PATHS += 1; assert(PATHS == 1, "one path at a time, and let go of"); W.paths = (W.paths or 0) + 1; TO, TO_YV = string.unpack("<ff", b); return 33 end }
N["PATH::_NAVMESH_REQUESTED_PATH_QUERY_STATUS"] = { "i32->u32", function(i) assert(i == 33); return if W.nopath then 0 else 1 end }
N["PATH::_NAVMESH_REQUESTED_PATH_WAYPOINTS_FOUND"] = { "i32->b", function() return true end }
N["PATH::_NAVMESH_REQUESTED_PATH_NUM_WAYPOINTS"] = { "i32->i32", function() return 3 end }
N["PATH::_NAVMESH_REQUESTED_PATH_WAYPOINT_BY_INDEX"] = { "i32,i32->v3", function(i, n) assert(n >= 0 and n < 3); if W.route then local l = W.route[math.floor(TO + 0.5)] or 50; return TO - l * (2 - n) / 2, TO_Y(), 0 end; return n, n, 0 end }
N["PATH::_NAVMESH_CLEAR_REQUESTED_PATH"] = { "i32->b", function(i) assert(i == 33); PATHS -= 1; return true end }
N["ENTITY::SET_ENTITY_COORDS_NO_OFFSET"] = { "h,v3,b,b,b,f32->", function(p) assert(p == PA); table.insert(sent, "put") end }
N["PED::IS_PED_IN_COMBAT"] = { "h,h->b", function() return false end }
N["WEAPON::IS_PED_ARMED"] = { "h,i32->b", function(h, f) assert(h == ME and f == 7); return W.armed == true end }
N["PED::SET_PED_MOVE_RATE_OVERRIDE"] = { "h,f32->", function(h, v) assert(h == PA); W.rate = v end }
N["PED::SET_PED_MAX_MOVE_BLEND_RATIO"] = { "h,f32->", function(h, v) assert(h == PA); W.cap = v end }
N["PED::_CLEAR_PED_MAX_MOVE_BLEND_RATIO"] = { "h->", function(h) assert(h == PA); W.cap = nil end }
N["PED::_CLEAR_PED_MOVE_RATE_OVERRIDE"] = { "h->", function(h) assert(h == PA); W.rate = nil end }
N["ENTITY::GET_ENTITY_HEADING"] = { "h->f32", function(h) assert(h == PA); return W.faces or math.atan2((W.dist or 3) - (FIX_X or 0), 0) end }
N["ENTITY::SET_ENTITY_HEADING"] = { "h,f32->", function(h, v) assert(h == PA); W.faces = v end }
N["PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS"] = { "h,b->", function(h, on) assert(h == PA); W.deaf = on end }
N["PED::SET_PED_CAN_RAGDOLL"] = { "h,b->", function(h, on) assert(h == PA); W.sturdy = not on end }
N["PED::_DOES_PED_HAVE_COMBAT_STANCE"] = { "h->b", function(h) return h == PA and W.fighting == true end }
N["PED::_ENABLE_PED_COMBAT_STANCE"] = { "h,b->", function(h, on) assert(h == PA and on == false); W.fighting = nil; W.calmed = true end }
N["PED::_CLEAR_PED_COMBAT_STANCE"] = { "h->", function(h) assert(h == PA); W.cleared = true end }
N["PLAYER::GET_PLAYER_INTERACTION_TARGET_ENTITY"] = { "i32,buf,b,b->b", function() return false end }
N["PLAYER::GET_PLAYER_INDEX"] = { "->i32", function() return 0 end }
N["TASK::TASK_TURN_PED_TO_FACE_COORD"] = { "h,v3,i32->", function(h) assert(h == PA); table.insert(sent, "turn"); if not W.stiff and not W.bench then W.faces = math.atan2(W.dist - FIX_X, 0) end end }
N["TASK::TASK_CLIMB"] = { "h,b->", function(h, f) assert(h == PA and f == true); W.step = nil; table.insert(sent, "climb"); if (W.slips or 0) > 0 then W.slips -= 1 else W.dist = if W.top then W.bench + 0.2 else 13 end; W.climbs = NOW_TICK() + 30 end }
N["PED::IS_PED_CLIMBING"] = { "h->b", function(h) assert(h == PA); return W.climbs ~= nil and NOW_TICK() < W.climbs end }
N["TASK::CLEAR_PED_TASKS_IMMEDIATELY"] = { "h,b,b->", function(h, a, b) assert(h == PA and a == false and b == true); W.cuts = (W.cuts or 0) + 1 end }
N["PED::IS_PED_RAGDOLL"] = { "h->b", function() return false end }
N["PED::WAS_PED_KNOCKED_OUT"] = { "h->b", function(h) return OUT_COLD ~= nil and OUT_COLD[h] == true end } -- OUT_COLD[who]: knocked out on the floor
N["PED::_IS_PED_LYING_DOWN"] = { "h->b", function(h) return OUT_COLD ~= nil and OUT_COLD[h] == true end }
N["PED::_GET_BLOCKING_OF_NON_TEMPORARY_EVENTS"] = { "h->b", function() return true end }
N["TASK::TASK_GO_STRAIGHT_TO_COORD"] = { "h,u64,u64,u64,u64,u64,u64,u64,u64,u64,u64->", function(p) assert(p == PA); table.insert(sent, "straight"); if W.bench then if W.top and W.dist > W.bench then W.dist = 13 else W.dist = W.bench - 0.5 end end end }
N["TASK::TASK_GO_TO_ENTITY"] = { "h,h,i32,f32,f32->", function(p, m) assert(p == PA and m == ME); table.insert(sent, "come"); W.nogive = nil; if W.window then W.street = false; W.dist = W.window end end }
N["TASK::GET_SCRIPT_TASK_STATUS"][2] = function(a, t, u) if t == 0x69 or t == 0xA6 then assert(a == PA); return if W.at and W.task == t then 1 else 7 end; return old.state(a, t, u) end
N["TASK::_IS_LOOT_TASK_INTERRUPTIBLE"][2] = function(a, b) if a == PA and W.at then return false end; return old.free(a, b) end
N["TASK::CLEAR_PED_TASKS"][2] = function(h, ...) if W.at then assert(h == PA); W.at = nil; table.insert(sent, "stop"); return end; old.clear(h, ...) end

local function bag_of(h) for n, g in W.bags do if g.on == h then return n, g end end; return nil end
local function rgo(n) for _ = 1, n do
  if W.at and W.at[1] == 11 and W.pieces then local t = shop(11, W.at[2])
    if G == nil then for n = 1, t.n do if not t.gone[n] then G = { i = W.at[2], aim = n, extra = {}, done = NOW_TICK() + 15 }; break end end
    elseif NOW_TICK() >= G.done then t.gone[G.aim] = true; t[2] -= 1; W.grabs = (W.grabs or 0) + 1
      for i = 1, math.min(#G.extra, if W.limit and W.limit > 0 then W.limit - 1 else 64) do t.gone[G.extra[i]] = true; t[2] -= 1 end; G = nil; if t[2] == 0 then W.at = nil; W.got = (W.got or 0) + 1 end end
  elseif W.at and NOW_TICK() >= W.done_at then local t = shop(W.at[1], W.at[2]); t[2] = 0; W.at = nil; W.got = (W.got or 0) + 1; local _, g = bag_of(PA); if g and W.full_after and W.got >= W.full_after then g.loot = { { 0xB003, 1 } } end end
  run(1 / 30) end end
local function shopping(list, o) L1, G, R2_ROW = nil, nil, nil; seat({ shop = list, newid = true, bags = { [50] = { on = PA, at = "back", loot = {} } } }); for k, v in o or {} do W[k] = v end; rgo(10) end
local function l1() crims(rgo, "TRIANGLE") end
local function hold(on) W.buttons.DPAD_RIGHT = on or nil; rgo(5); if on ~= (W.fx == true) then GAME_MENU(on) end; W.fx = on or nil; rgo(5) end
local function list() return table.concat(sent, " ") end
local function said(line, who) for _, s in W.said or {} do if s[1] == who and s[2] == line then return true end end; return false end
local function goods() return { { 11, 3, 7 }, { 11, 0, 4 }, { 11, 2, 5 }, { 2, 100, 20 } } end

shopping(goods()); check(ROB_ROW() == nil, "no menu: no L1 row"); hold(true); check(ROB_ROW() == "ROB THE PLACE", "in a store: L1 is offered in the menu, where the others are")
W.buttons.RT = true; rgo(2); W.buttons.RT = nil; rgo(6); check(ON_MENU("PASSENGER SEAT") and ON_MENU("ROB THE PLACE") and ON_MENU("ROB THE PLACE").kind == 0xC11A5A52 and OURS() == 2, "on one page with the seat's, on Triangle"); W.buttons.TRIANGLE = true; rgo(4); W.buttons.TRIANGLE = nil; rgo(2)
check(ROB_ROW() == nil and list() == "for11:2", "L1: they start with the nearest that has something in it"); hold(false); rgo(400)
check(list() == "for11:2 for11:0" and has("2 emptied, 0 skipped: nothing left"), "then the next, until there is nothing left, but never the till there: " .. list()); check(said(0x0E97A193, ME) and not said(0x7CAC8D29, PA), "you say that you watch them")
hold(true); check(ROB_ROW() == nil and has("nothing left here"), "an empty store: no L1 row"); hold(false)
shopping({}); hold(true); check(ROB_ROW() == nil and has("no store here"), "no store: no L1 row"); hold(false)
shopping(goods(), { bags = {}, own_bag = true }); hold(true); l1(); hold(false); rgo(400); check(has("2 emptied") and has("nothing on their back"), "no bag that counts as one: they rob all the same, and what they have is in the log")
shopping(goods(), { slow = 10 }); hold(true); l1(); hold(false); rgo(60); hold(true); check(ROB_ROW() == "STOP ROBBING", "while they rob, L1 is to stop"); l1(); hold(false); rgo(300); check(list() == "for11:2 stop" and has("you told them to stop"), "and they do: " .. list()); shopping(goods(), { slow = 10, armed = true }); W.noaiming = nil; hold(true); W.buttons.RT = true; rgo(3); check(has("crims: opened"), "R2 opens the page"); hold(false); W.safe = nil; rgo(3); check(W.safe ~= nil, "still held after the menu: no shooting"); W.buttons.RT = nil; rgo(3); W.safe = nil; W.buttons.RT = true; rgo(3); check(W.safe == nil, "the next press shoots"); W.buttons.RT = nil
shopping(goods(), { slow = 10 }); hold(true); l1(); hold(false); rgo(30); hold(true); W.buttons.X = true; rgo(3); W.buttons.X = nil; hold(false); rgo(300); check(#sent == 1 and has("another order"), "another order from the menu ends it")
shopping(goods(), { slow = 10 }); hold(true); l1(); hold(false); W.buttons.X = true; rgo(3); W.buttons.X = nil; rgo(1100); check(has("2 emptied"), "a button without the menu doesn't")
shopping({ { 2, 100, 3 } }); hold(true); l1(); hold(false); rgo(300); check(list() == "for2:0" and has("1 emptied"), "a store with a till only: that: " .. list())
shopping(goods(), { fails = { for11 = true } }); hold(true); l1(); hold(false); rgo(900); check(has("0 emptied, 2 skipped") and #sent <= 45 and string.find(list(), "for11:2 for11:2 clear straight for11:2", 1, true) == 1, "nothing comes of it: the others first, three visits each, no endless loop: " .. list())
shopping(goods(), { full_after = 1 }); W.bags[51] = { on = PA, at = "left", loot = {} }; hold(true); l1(); hold(false); rgo(900)
check(gave() >= 1 and has("rob: you have the bag"), "their bag is full: you get it"); check(not has("loot: you filled your bag"), "and it doesn't come back to them")
shopping(goods(), { full_after = 1 }); hold(true); l1(); hold(false); rgo(400); check(gave() == 1 and has("2 emptied"), "it was their only bag: they go on with one of their own: " .. list())
shopping(goods(), { full_after = 1, nogive = true }); hold(true); l1(); hold(false); rgo(400); check(string.sub(list(), 1, 17) == "for11:2 come give", "too far to hand it over: they come to you: " .. list())
shopping({ { 11, 3, 3 }, { 11, 3, 4 }, { 11, 3, 5 }, { 11, 3, 6 }, { 11, 3, 2 }, { 11, 3, 1 } }, { full_after = 1, refuses = true, slow = 5 }); hold(true); l1(); hold(false); rgo(1500); check(gave() == 0 and string.find(list(), "hand0", 1, true) ~= nil and has("tells them to take a new bag") and has("the full bag is in their hand") and has("6 emptied"), "you can't take another: it goes to their hand and they go on: " .. list()); check(W.blocked == 0, "and afterwards it may go on a back again")
shopping(goods(), { full_after = 1, fumble = true }); hold(true); l1(); hold(false); rgo(3000); check(gave() >= 2 and gave() <= 5 and has("rob: over"), "a handover that never works: a few tries, then over")
shopping(goods(), { slow = 10 }); hold(true); l1(); hold(false); rgo(30); W.dist = 70; rgo(30); check(has("you walked away") and list() == "for11:2 stop", "you leave: they stop")
shopping(goods(), { slow = 10 }); hold(true); l1(); hold(false); rgo(30); MOD_MENU("rob", false); rgo(10); check(has("switched off") and list() == "for11:2 stop", "switched off: they stop"); hold(true); check(ROB_ROW() == nil, "and no L1 row"); hold(false)
hold(false)

shopping({ { 11, 20, 3 } }, { pieces = true, limit = 1 }); hold(true); l1(); hold(false); rgo(400); check(W.grabs == 3 and has("20 things in"), "a case of 20 in three grabs, not 20: " .. tostring(W.grabs)); check(W.limit == 1 and W.lock == 0, "the grab's limit is as it was")
shopping({ { 11, 9, 3 } }, { pieces = true, limit = 2, own = 1 }); hold(true); l1(); hold(false); rgo(400); check(W.grabs == 3 and W.limit == 2 and W.own == 1, "so is the thing's own")
shopping({ { 11, 4, 3 } }, { pieces = true, limit = 0 }); hold(true); l1(); hold(false); rgo(400); check(W.grabs == 2 and W.writes == nil, "no limit: none is written")
shopping({ { 11, 20, 3 } }, { pieces = true, other_grab = true }); hold(true); l1(); hold(false); rgo(400); check(W.grabs == 20 and W.writes == nil, "something else in its place: left alone, one at a time")
shopping({ { 11, 20, 3 } }, { pieces = true }); hold(true); l1(); hold(false); rgo(6); hold(true); l1(); hold(false); rgo(30); check((W.limit or 1) == 1, "stopped in the middle of a grab: the limit goes back")

shopping({ { 11, 1, 3 }, { 11, 1, 4 }, { 11, 1, 5 }, { 11, 1, 6 }, { 11, 1, 7 } }, { refuses = true, bags = { [60] = { on = PA, at = "back", loot = {}, show = true } } }); hold(true); l1(); hold(false); rgo(20); W.bags[60].loot = { { 0xB001, 20 } }; rgo(10); check(has("38.0% more in their bag") and has("back 38.0%"), "a bag of their own: what is in it is read"); W.bags[60].loot = { { 0xB001, 40 } }; rgo(30); check(not has("their bag is full") and #sent > 0, "76% is not full: they go on, nothing is handed over"); W.bags[60] = nil; W.bags[61] = { on = PA, at = "back", loot = {}, show = true }; rgo(10); check(has("another bag, the one before had 76.0%"), "a new bag is noted"); rgo(500); check(has("5 emptied") and string.find(list(), "away") == nil and W.bags[61].on == PA, "their bag is never taken away: " .. list())
shopping(goods(), { bags = { [60] = { on = PA, at = "back", loot = { { 0xB001, 34 } }, show = true } } }); hold(true); l1(); hold(false); rgo(300); check(gave() == 0 and has("2 emptied"), "a bag with 64.6% in it from before: not handed over")
shopping({ { 11, 3, 3 }, { 11, 3, 4 }, { 11, 3, 5 }, { 11, 3, 6 }, { 11, 3, 2 }, { 11, 3, 1 } }, { slow = 5, refuses = true, stiff = true, bags = { [60] = { on = PA, at = "back", loot = { { 0xB003, 1 } }, show = true } } }); hold(true); l1(); hold(false); rgo(900); check(string.find(list(), "hand0 hand2", 1, true) ~= nil and has("stays on their back") and W.blocked == 0, "it won't go to their hand: two tries, then over: " .. list())
shopping(goods(), { refuses = true, bags = { [60] = { on = PA, at = "back", loot = { { 0xB003, 1 } }, show = true }, [61] = { on = PA, at = "left", loot = { { 0xB003, 1 } }, show = true } } }); hold(true); l1(); hold(false); rgo(100); check(list() == "" and has("you have no room"), "both of theirs full and no room with you: they stop: " .. list())
shopping(goods(), { slow = 10, refuses = true, bags = { [60] = { on = PA, at = "back", loot = { { 0xB003, 1 } }, show = true } } }); hold(true); l1(); hold(false); rgo(60); check(string.find(list(), "hand", 1, true) == nil, "the game gets the time to do it its own way first"); W.bags[60].at = "left"; rgo(6); check(gave() == 0 and has("in their hand after"), "the game put the full one in their hand"); W.bags[61] = { on = PA, at = "back", loot = {}, show = true }; W.refuses = false; rgo(600); check(gave() == 1 and W.bags[61].on == PA, "room again: you get the full one, not the new one")
shopping({ { 11, 20, 3 } }, { pieces = true, note = 1, refuses = true, bags = { [60] = { on = PA, at = "back", loot = { { 0xB001, 50 } }, show = true } } }); hold(true); l1(); hold(false); for _ = 1, 460 do rgo(1); if W.note == 33 then SWAPS = true; W.bags[60].at = "left" end; if W.bags[60].at == "left" and not W.bags[61] then W.bags[61] = { on = PA, at = "back", loot = {}, show = true } end end; check(SWAPS and W.note == 1 and string.find(list(), "hand", 1, true) == nil, "its loot told them to take a new bag, and stopped telling them after that"); check(#W.bags[60].loot + #W.bags[61].loot == 21 and #W.bags[60].loot <= 9 and #W.bags[61].loot > 0, "the first one is full: the rest goes into the second: " .. #W.bags[60].loot .. " " .. #W.bags[61].loot)
shopping({ { 11, 1, 3 }, { 11, 1, 4 } }, { bags = { [60] = { on = PA, at = "back", loot = { { 0xB003, 1 } }, show = true } } }); hold(true); l1(); hold(false); rgo(300); check(gave() == 1 and has("rob: you have the bag"), "a full bag of their own that they can hand over: you get it"); check(has("2 emptied"), "and they go on by themselves")
shopping(goods(), { slow = 60, speed = 0 }); hold(true); l1(); hold(false); rgo(300); check(has("nothing comes of case 2 (standing there") and string.find(list(), "for11:2 stop straight for11:2 stop for11:0", 1, true) == 1, "standing there with the task: help to the place once, then another one: " .. list())
shopping(goods(), { slow = 10 }); MOD_MENU("debug", true); DRAWN = {}; hold(true); l1(); hold(false); rgo(100); MOD_DRAW(); check(W.paths >= 2, "the debug view: their way is asked for again and again"); MOD_MENU("debug", false); rgo(20); check(W.lock == 0, "off again")
bags({ [50] = { on = ME, at = "back", loot = {} }, [60] = { on = PA, at = "back", loot = {}, show = true } }); fill(50, 0xB003, 1); run(6); check(gave() == 0 and has("a bag of their own on their back"), "a partner with a bag of their own gets none: it would fall"); W.bags[60] = nil; run(3); check(gave() == 1, "without it they do")
bags({ [50] = { on = ME, at = "back", loot = {} } }, { dist = 9 }); fill(50, 0xB003, 1); run(6); check(gave() == 0 and has("too far away"), "nor one who is too far"); W.dist = 3; run(3); check(gave() == 1, "closer: they do")
bags({ [50] = { on = ME, at = "back", loot = {} } }, { fumble = true }); fill(50, 0xB003, 1); run(1.5); check(gave() == 1, "thrown once"); W.bags[50].on = nil; run(20); check(gave() == 1 and has("it fell. Not tried again"), "it fell to the floor: no more throwing")


bags({ [50] = { on = ME, at = "back", loot = {} } }, { fumble = true }); fill(50, 0xB003, 1); run(1.5); W.bags[50].loot = {}; run(2.5); check(gave() == 1, "in the air it reads as empty: not thrown twice")

shopping({ { 11, 1, 3 }, { 11, 1, 4 } }, { bags = { [60] = { on = PA, at = "back", loot = {}, show = true, deep = 10 } } }); hold(true); l1(); hold(false); rgo(20); check(has("back 19.0%") and has("bag inside: 19.0% 0:00000051"), "loot deeper in their bag is found, and where is in the log")
shopping(goods(), { slow = 10 }); hold(true); l1(); hold(false); run(35); DRAWN = {}; W.keys.END = true; rgo(3); W.keys.END = nil; rgo(3); check(store.debug == true, "F7 turns the debug view on"); W.keys.END = true; rgo(3); W.keys.END = nil; rgo(3); check(store.debug == false, "and off")
MOD_MENU("debugging", false); rgo(3); W.keys.END = true; rgo(3); W.keys.END = nil; rgo(3); check(store.debug == false, "Debugging off: that key does nothing"); MOD_MENU("debug", true); rgo(120); DRAWN = {}; MOD_DRAW(); local left = {}; for _, d in DRAWN do table.insert(left, tostring(type(d) == "table" and (d.text or d[1]) or d)) end; check(#DRAWN == 0, "and no debug view, also when it was on, once the message before it is gone: " .. table.concat(left, " | ")); MOD_MENU("debug", false)

shopping({ { 11, 20, 3 } }, { pieces = true, bags = { [60] = { on = PA, at = "back", loot = {}, show = true } } }); hold(true); l1(); hold(false); rgo(400); check(#W.bags[60].loot == 20 and has("% more in their bag"), "what they take goes into their bag, piece by piece: " .. #W.bags[60].loot);
shopping({ { 11, 6, 3 } }, { pieces = true, bags = { [60] = { on = PA, at = "left", loot = {} } } }); hold(true); l1(); hold(false); rgo(300); check(#W.bags[60].loot == 0 and has("wait for a bag"), "never into a bag of the saved game")
shopping({ { 11, 6, 3 } }, { slow = 3, local_x = -1, dist = 3.9 }); hold(true); l1(); hold(false); rgo(20); check(W.local_x == 1 and has("from behind"), "behind the counter already: the place is turned to their side"); rgo(200); check(W.local_x == -1 and W.turns == 2 and has(", from behind"), "and back as it was after that case")
shopping({ { 11, 6, 3 } }, { slow = 3, local_x = -1, dist = 1 }); hold(true); l1(); hold(false); rgo(200); check(W.turns == nil and has("the front"), "on the customers' side: left alone")
shopping({ { 11, 6, 3 } }, { slow = 60, local_x = -1, dist = 3.9 }); hold(true); l1(); hold(false); rgo(20); hold(true); l1(); hold(false); check(W.local_x == -1, "told to stop: also back as it was")
shopping({ { 11, 40, 3 } }, { pieces = true, dist = 3 }); hold(true); l1(); hold(false); rgo(8); check(W.pace == 2 and W.rate ~= nil, "a jog"); W.talks = nil; W.buttons.LT = true; W.buttons.RT = true; rgo(2); W.buttons.RT = nil; W.buttons.LT = nil; check(has("told to hurry") and said(0xEDCB840D, ME), "R2 while you aim at them: they hurry"); rgo(600); check(W.rate == nil and W.grabs <= 3, "no more than three grabs: " .. tostring(W.grabs))
shopping({ { 11, 3, 10 }, { 11, 3, 13 }, { 11, 3, 14 } }, { slow = 3, local_x = 1, dist = 10, route = { [15] = 2 } }); hold(true); l1(); hold(false); rgo(400); check(list() == "for11:0 for11:2 for11:1", "the next one is the one with the shortest way there, not the nearest in a straight line: " .. list()); check(has("planned, metres to the front and back of case 1: ") and has("case 2 is next, 2.0 m to walk"), "and it was known before"); check(PATHS_OPEN() == 0 and W.lock == 0, "no path is left open")
shopping({ { 11, 30, 10 }, { 11, 3, 13 } }, { pieces = true, local_x = 1, dist = 10, faces = -1.5708, bench = 11.5, route = { [14] = 20, [12] = 20 } }); hold(true); l1(); hold(false); rgo(8); W.buttons.LT = true; W.buttons.RT = true; rgo(2); W.buttons.RT = nil; W.buttons.LT = nil; check(has("told to hurry"), "in a hurry"); rgo(700); check(string.find(list(), "straight climb for11:1", 1, true) ~= nil and has("over/") and has("2 emptied"), "a long way around something low: over it: " .. list())
shopping({ { 11, 30, 10 }, { 11, 3, 13 } }, { pieces = true, local_x = 1, dist = 10, faces = -1.5708, bench = 11.5, route = { [14] = 20, [12] = 20 } }); hold(true); l1(); hold(false); rgo(700); check(string.find(list(), "straight climb for11:1", 1, true) ~= nil and has("2 emptied"), "not in a hurry: also over it: " .. list()); check(W.cuts == nil, "the end of a grab is left alone")
shopping({ { 11, 30, 10 }, { 11, 3, 13 } }, { pieces = true, local_x = 1, dist = 10, faces = -1.5708, bench = 11.5, top = true, route = { [14] = 20, [12] = 20 } }); hold(true); l1(); hold(false); rgo(700); check(string.find(list(), "straight climb straight for11:1", 1, true) ~= nil and has("on top") and has("they are over it") and has("2 emptied"), "a climb ends on top of it: straight on and down the other side, then the case: " .. list())
shopping({ { 11, 30, 10 }, { 11, 3, 13 } }, { pieces = true, local_x = 1, dist = 10, faces = -1.5708, bench = 11.5, slips = 1, route = { [14] = 20, [12] = 20 } }); hold(true); l1(); hold(false); rgo(700); check(string.find(list(), "climb straight climb", 1, true) ~= nil and has("didn't take them over") and has("they are over it") and has("2 emptied"), "a climb that leaves them on this side: again: " .. list())
shopping({ { 11, 30, 10 }, { 11, 3, 13 } }, { pieces = true, local_x = 1, dist = 10, faces = -1.5708, bench = 11.5, slips = 9, route = { [14] = 20, [12] = 20 } }); hold(true); l1(); hold(false); rgo(900); check(has("try 3") and not has("try 4") and has("2 emptied"), "three times at most, then around: " .. list())
shopping(goods(), { slow = 10 }); hold(true); l1(); hold(false); W.buttons.RT = true; rgo(3); check(not has("told to hurry") and has("you don't look at them with L2"), "without L2: no row and no order"); W.buttons.RT = nil; rgo(2); W.buttons.LT = true; rgo(2); W.buttons.RT = true; rgo(2); check(has("told to hurry"), "with it: both")
shopping(goods(), { slow = 10, armed = true }); store.pad_rush = "RB"; MOD_MENU("binds", true); MOD_MENU("bind_rush", true); rgo(2); W.buttons.RB = true; rgo(2); W.buttons.RB = nil; rgo(2); hold(true); l1(); hold(false); W.buttons.LT = true; rgo(2); W.buttons.RB = true; rgo(2); check(has("told to hurry"), "a button that doesn't shoot: also with a gun in your hand"); W.buttons.RB = nil; W.buttons.LT = nil; MOD_MENU("binds_reset", true); rgo(1)
shopping({ { 11, 30, 10 }, { 11, 3, 13 } }, { pieces = true, local_x = 1, dist = 10, faces = -1.5708, bench = 11.5, high = 2, route = { [14] = 20, [12] = 20 } }); ASKED = 0; SEEN_NEXT = function() ASKED += 1; if ASKED == 3 then W.step = 1 end; return ASKED > 2 end; hold(true); l1(); hold(false); rgo(700); check(has("something high in the way") and string.find(list(), "climb", 1, true) ~= nil and has("2 emptied"), "not possible at first: over it as soon as it is: " .. list())
shopping({ { 11, 3, 3 }, { 11, 3, 4 } }, { slow = 900, refuses = true, nofree = true, bags = { [60] = { on = PA, at = "back", loot = { { 0xB003, 1 } }, show = true } } }); hold(true); l1(); hold(false); rgo(520); check(string.find(list(), "hand0", 1, true) ~= nil, "a full bag, you have no room and they stand at a case: the bag goes to their hand, no waiting for ever: " .. list())
shopping({ { 11, 3, 20 } }, { slow = 3, local_x = 1, dist = 10, toward = 20 }); hold(true); l1(); hold(false); rgo(300); check(W.walk_to == 21, "far away: they walk to where they will stand, not to the case: " .. tostring(W.walk_to))
shopping({ { 11, 6, 3 } }, { slow = 3, dist = 2, faces = 2.5, fighting = true }); hold(true); l1(); hold(false); rgo(300); check(string.find(list(), "turn for11:0", 1, true) ~= nil and has("turned to it") and has("1 emptied"), "with their back to a case next to them: they turn first: " .. list()); check(W.calmed and W.cleared, "and have no fighting stance")
shopping({ { 11, 6, 3 } }, { slow = 3, dist = 2, faces = 2.5, stiff = true }); hold(true); l1(); hold(false); rgo(400); check(has("1 emptied"), "they never turn: it goes on all the same")
start(); LABELS = {}; MOD_MENU("binds", true); run(3); check(PAGE == 1 and LABELS.bind_prefer == "Set preferred gun: TRIANGLE / Y, key F" and LABELS.bind_rush == "Rush: R2 / RT", "the page with the buttons and keys: " .. tostring(LABELS.bind_rush))
local function tap(key, pad) if key then W.keys[key] = true else W.buttons[pad] = true end; run(0.3); if key then W.keys[key] = nil else W.buttons[pad] = nil end; run(0.5) end
MOD_MENU("bind_prefer", true); run(3); check(LABELS.bind_prefer == "Set preferred gun: press any button or key", "it asks for one"); tap("G"); check(store.key_prefer == "G" and store.pad_prefer == nil and LABELS.bind_prefer == "Set preferred gun: TRIANGLE / Y, key G", "a key: " .. LABELS.bind_prefer)
MOD_MENU("bind_prefer", true); W.keys.V = true; run(3); W.keys.V = nil; run(3); tap("ESCAPE"); check(store.key_prefer == "G", "a key that was down before doesn't count, Escape leaves it")
W.pad = "none"; wheel(6, HIND); tap("F"); check(chose("Jason", nil, nil), "the old key does nothing now"); tap("G"); check(chose("Jason", "01B42DD9", nil), "the new one does it")
MOD_MENU("bind_rush", true); run(3); tap(nil, "DPAD_UP"); check(store.pad_rush == "DPAD_UP" and store.key_rush == nil and LABELS.bind_rush == "Rush: D-pad UP", "a controller button: " .. LABELS.bind_rush); MOD_MENU("bind_rush", true); run(1); check(LABELS.bind_rush ~= "", "again")
start(); LABELS = {}; MOD_MENU("binds", true); run(9); MOD_MENU("bind_seat", true); run(3); tap(nil, "TRIANGLE"); check(store.pad_seat == nil and store.pad_rob == nil and LABELS.bind_seat == "Passenger seat: taken by Rob the place", "taken: nothing changes: " .. LABELS.bind_seat); run(4); check(LABELS.bind_seat == "Passenger seat: CROSS / A", "and it says so for a moment"); MOD_MENU("bind_seat", true); run(3); tap(nil, "RT"); check(store.pad_seat == nil and string.find(LABELS.bind_seat, "only Triangle", 1, true), "a button that isn't on the page")
run(9); MOD_MENU("bind_seat", true); run(3); tap(nil, "SQUARE"); check(store.pad_seat == "SQUARE", "one that is free: " .. tostring(store.pad_seat) .. LABELS.bind_seat); run(9); MOD_MENU("bind_seat", true); run(3); tap("BACKSPACE"); check(store.pad_seat == nil and LABELS.bind_seat == "Passenger seat: CROSS / A", "Backspace: as it was"); MOD_MENU("binds_reset", true); run(3); LABELS = nil
PAGES = nil; start("keep settings"); run(2); check(PAGES == 4 and PAGE_ROW("trunk") == 1 and select(3, PAGE_ROW("prefer")) == "F", "the page in the pause menu gets the settings"); PAGE_CHANGE("trunk", 0); PAGE_CHANGE("fov", 100); PAGE_CHANGE("fov_launcher", 0); PAGE_CHANGE("rush", 0, "RB", "G"); run(2)
check(store.trunk == false and store.fov == "100" and store.fov_alone == true and store.pad_rush == "RB" and store.key_rush == "G" and PAGE_ROW("trunk") == 0 and PAGE_ROW("fov") == 100 and select(2, PAGE_ROW("rush")) == "RB", "and what is changed there counts and is kept"); PAGE_CHANGE("trunk", 1); PAGE_CHANGE("rush", 0, "RT", ""); run(2); check(store.trunk == true and store.pad_rush == "RT" and store.key_rush == "" and FOV_NOW == 100, "and back")
start(); run(40); check(FOV_NOW == 0, "the first person FOV: the game's own until you choose one"); MOD_NUMBER("fov", 100); run(3); check(FOV_NOW == 100 and store.fov == "100", "the slider sets it"); start(); run(40); check(FOV_NOW == 0, "kept apart in the checks")
start(); FOV_LAUNCHER = 95; run(40); check(FOV_NOW == 95, "the launcher's is used by itself"); FOV_LAUNCHER = 105; run(40); check(FOV_NOW == 105, "and followed when it changes"); FOV_SWITCH = nil; MOD_NUMBER("fov", 70); run(3); check(FOV_NOW == 70 and FOV_SWITCH == false and store.fov_alone == true, "moving the slider lets go of the launcher's"); MOD_MENU("fov_launcher", true); run(3); check(FOV_NOW == 105, "and the switch takes it again"); FOV_LAUNCHER = 0; run(40); check(FOV_NOW == 70, "none set there: the slider's")
shopping({ { 11, 6, 3 } }, { slow = 3 }); HAND_OF(PA, 21); hold(true); l1(); hold(false); rgo(5); check(HAND_OF(PA) == nil and string.find(list(), "away", 1, true) ~= nil and has("for the smash"), "a long gun picked: they empty their hands first: " .. list()); rgo(300); check(has("1 emptied"), "and rob it")
shopping({ { 11, 6, 3 } }, { slow = 5, stale = math.huge, glass = true, speed = 0, step = 5 }); hold(true); l1(); hold(false); rgo(20); check(not has("the glass is"), "the task of the case before is still there: nothing is made of it: " .. list())
shopping({ { 11, 6, 3 } }, { pieces = true, glass = true, noways = true }); hold(true); l1(); hold(false); rgo(200); check(has("the glass goes with the first grab") and string.find(list(), "smash0", 1, true) ~= nil and has("6 things in"), "a case without a smash of its own: the glass goes as they reach in: " .. list())
shopping(goods(), { slow = 5, broken = "WEAPON::IS_PED_ARMED" }); hold(true); l1(); hold(false); W.buttons.LT = true; rgo(5); W.buttons.LT = nil; rgo(600); check(has("rush turned off") and has("2 emptied"), "when the hurry part fails, the robbery goes on")
shopping(goods(), { slow = 10, armed = true }); hold(true); l1(); hold(false); W.buttons.LT = true; W.buttons.RT = true; rgo(3); check(not has("told to hurry"), "with a gun in your hand: R2 is the game's"); W.armed = nil; rgo(3); check(not has("told to hurry"), "held down before: no press"); W.buttons.RT = nil; rgo(2); W.buttons.RT = true; rgo(2); check(has("told to hurry") and W.pace == 3, "a new press counts, and they get the order again at once: " .. tostring(W.pace)); W.buttons.RT = nil; rgo(2); W.buttons.RT = true; rgo(2); check(has("told to slow down"), "again: no hurry"); W.buttons.RT = nil; W.buttons.LT = nil
shopping({ { 11, 20, 3 } }, { pieces = true, note = 33 }); hold(true); l1(); hold(false); rgo(6); check(W.note == 1 and has("said to take a new bag"), "loot that tells them to take a new bag, because yours is full: put right"); check(W.lock == 0, "and nothing stays locked")
shopping({ { 11, 20, 3 } }, { pieces = true, note = 1025 }); hold(true); l1(); hold(false); rgo(60); check(W.note == 1025 and not has("said to take a new bag"), "other notes are left alone")
shopping({ { 11, 6, 3 } }, { slow = 60, step = 1 }); hold(true); l1(); hold(false); rgo(20); W.street = true; rgo(30); W.street = false; rgo(200); check(list() == "for11:0 stop come for11:0 stop straight for11:0", "the way there was through the street: next time straight to the place: " .. list())
shopping({ { 11, 6, 3 }, { 11, 2, 4 } }, { slow = 60 }); hold(true); l1(); hold(false); rgo(20); W.street = true; rgo(30); check(has("they are out of the store") and string.find(list(), "come", 1, true) ~= nil, "out of the store: called back: " .. list()); W.street = false; rgo(100); check(string.find(list(), "for11:1", 1, true) ~= nil, "back in: they go on, another case first: " .. list())
shopping({ { 11, 6, 3 } }, { slow = 60 }); hold(true); l1(); hold(false); rgo(20); W.street = true; rgo(700); check(has("didn't come back into the store"), "they don't come back: over")
-- The jeweller 63881D62, seen in game (1.12.117): two cases in the window next to the front door. Their front is the street. "front 2.2 m, back 1.7 m away: the front", and out they went, three times.
do
  local function window(list_, o) o.window = o.window or 2.8; o.local_x = 1; o.dist = o.dist or o.window; shopping(list_, o); hold(true); l1(); hold(false) end
  window({ { 11, 1, 3 } }, { slow = 3 }); rgo(300)
  check(W.outings == nil and not has("out of the store") and has("from behind") and has("1 emptied, 0 skipped") and list() == "for11:0", "a case in the window: taken from inside the first time, never by the street: " .. list())
  check(has("the front is on the street") and W.local_x == 1 and W.turns == 2, "why is in the log, and its place is back as it was")
  window({ { 11, 1, 3 }, { 11, 1, 4 } }, { slow = 3, window = 3 }); rgo(500); check(W.outings == nil and has("2 emptied, 0 skipped"), "as far to the one side as to the other: also from inside: " .. list())
  window({ { 11, 1, 3 } }, { slow = 3, dist = -12, toward = 3 }); rgo(20); check(W.walk_to == 2, "from far away: they walk to the side in the store first, not to the street: " .. tostring(W.walk_to))
  window({ { 11, 20, 3 }, { 11, 1, 10 } }, { slow = 6, toward = 9, route = { [11] = 1, [9] = 5 } }); rgo(700); check(W.outings == nil and has("2 emptied, 0 skipped") and has("front and back of case 1: no way/5.0"), "the way by the street is the shorter one: it doesn't count: " .. list())
  window({ { 11, 1, 3 } }, { fails = { for11 = true } }); rgo(900); check(W.outings == nil and not has("from the front then") and has("0 emptied, 1 skipped"), "nothing comes of it from inside: never tried from the street: " .. list())
  for _, all in { 5, 0 } do
    window({ { 11, 1, 3 } }, { slow = 3, blind = all }); rgo(600)
    check(W.outings == 1 and has("from inside next time") and has("1 emptied, 0 skipped") and string.find(list(), "straight", 1, true) == nil, "the game can't tell the street from the store (" .. all .. "): called back once, then from inside: " .. list())
  end
  shopping({ { 11, 1, 3 } }, { slow = 3, local_x = 1, dist = 2.8, blind = 0 }); hold(true); l1(); hold(false); rgo(200); check(W.turns == nil and has("the front") and not has("on the street"), "no floor known on either side: as it was")
end
shopping({ { 11, 6, 3 } }, { slow = 60, speed = 0, glass = true, faces = 2 }); hold(true); l1(); hold(false); rgo(100); check(string.find(list(), "for11:0 smash0", 1, true) ~= nil and has("the glass is broken") and has("degrees off") and W.faces == 2 and string.find(list(), "for11:0 for11:0", 1, true) == nil, "standing before whole glass: it breaks, and they are not turned or moved: " .. list())
shopping({ { 11, 6, 3 } }, { slow = 60, glass = true, out = true }); hold(true); l1(); hold(false); rgo(30); check(string.find(list(), "for11:0 smash0", 1, true) ~= nil and has("the game sends them outside"), "sent to the street side of the glass: it breaks from in here: " .. list())
shopping({ { 11, 6, 3 }, { 11, 2, 4 } }, { slow = 60, out = true }); hold(true); l1(); hold(false); rgo(60); check(has("the game sends them outside, later") and string.find(list(), "for11:1", 1, true) ~= nil, "no glass left and still sent outside: another one first")

shopping({ { 11, 2, 3 }, { 11, 2, 14 } }, { toward = 14 }); hold(true); l1(); hold(false); rgo(300); check(list() == "for11:0 walk for11:1" and has("2 emptied"), "a case far away: closer first, then the task: " .. list())
shopping({ { 11, 2, 14 } }, { toward = 14, no_way = true, speed = 0 }); hold(true); l1(); hold(false); rgo(500); check(has("they get no closer than") and has("0 emptied, 1 skipped"), "no way there: given up after three visits: " .. list())

-- the security of a store: a wall with a door at x = 5, the alarm panel and the recorder behind it. X = this store
do
  local X, was = nil, {}
  local DOOR2 = id(207) -- a second one in the same wall, closed and never locked, with X.wall = "two"
  local DOOR, PROPS, GUARD, SHOPPER, THIRD = id(201), { [7] = id(202), [3] = id(203) }, id(204), id(205), id(206)
  local KINDS = { [0x4556828D] = true, [0x61B352B4] = true, [0x0649069F] = true }
  local function N2(name, sig, f) local o = N[name]; was[name] = o and o[2]; N[name] = { if o then o[1] else sig, function(...) if X then return f(...) end; assert(was[name], name); return was[name](...) end } end
  local function did(what) table.insert(sent, what) end
  local function where(h) if h == PA then return X.x, X.y, 1 + (if X.stairs and X.x > 6 then X.up else 0) elseif h == ME then return X.me or 0, 0, 1 elseif h == DOOR then return 5, -0.5, 0 elseif h == DOOR2 then if X.two then return 5, -4.5, 0 end; return nil elseif h == GUARD then return X.guard, 0.5, 0 elseif h == SHOPPER then return if X.later and not X.drawn_at then 2 else X.shop_x or 2, 0, 0 elseif h == THIRD then return X.third or 0, 0, 0 elseif X.crowd and X.crowd[h] then return X.x - 1, X.y + 1, 0 elseif h == PROPS[7] then return 8, 0, (X.up or 0) + (if X.low then 0 else 1.2) elseif h == PROPS[3] then return 8, 2, (X.up or 0) + (if X.low then 0 else 1.2) end; return 0, 0, 0 end
  local function thing(k) return k == 7 and X.panel or k == 3 and X.tape or nil end
  N2("ENTITY::GET_ENTITY_COORDS", "", where)
  N2("ENTITY::DOES_ENTITY_EXIST", "", function(h) return h == PA or h == ME or h == DOOR or (h == DOOR2 and X.wall == "two") or h == PROPS[7] or h == PROPS[3] or (h == GUARD and X.guard ~= nil) or (h == SHOPPER and X.shopper == true) or (h == THIRD and X.third ~= nil) or (X.crowd ~= nil and X.crowd[h] == true) end)
  N2("ENTITY::IS_ENTITY_DEAD", "", function(h) return h == PA and X.dead == true end)
  N2("SCRIPT::_GET_NEAREST_ROBBERY_SITE", "", function() return SITE end)
  N2("SCRIPT::_GET_ENTITY_FIXTURE_TYPE_COUNT", "", function(s, k) return if k == 7 then (if X.panel then 1 else 0) elseif k == 3 then (if X.tape then 1 else 0) elseif k == 5 then 1 elseif k == 0 then 2 else 0 end)
  N2("SCRIPT::_GET_ENTITY_FIXTURE_TRANSFORM", "", function(s, k, i, h, b) assert(k <= 11); buffer.writef32(b, 8, if k == 5 then 5 else 8); buffer.writef32(b, 12, if k == 3 then 2 else 0); buffer.writef32(b, 16, (X.up or 0) + (if X.low then 0 else 1.2)); return true end)
  N2("SCRIPT::_TRIGGER_ROBBERY_ITEM_EVENT", "", function(s, k, i, p, e) assert(s == SITE and p == PA and i == 0)
    if e == 0x9C51E8D3 then assert(k == 5); did("unlock"); if not X.stubborn then X.locked = false end elseif e == 0xDB47C986 then assert(k == 7); did("alarm"); if not X.dud then X.panel = 1 end elseif e == 0x1D86007E then assert(k == 3); did("tape"); X.tape = 2 else error("an event nobody knows") end end)
  N2("ENTITY::_GET_ENTITIES_NEAR_POINT", "", function(at, r, set, kind) X.set = {}; local px, py = string.unpack("<ff", at)
    for _, h in if kind == 3 then { DOOR, PROPS[7], PROPS[3], DOOR2 } else { ME, PA, GUARD, SHOPPER, THIRD } do local x, y = where(h); if x and N["ENTITY::DOES_ENTITY_EXIST"][2](h) and math.sqrt((x - px) ^ 2 + (y - py) ^ 2) <= r then table.insert(X.set, h) end end; if kind == 1 then for h in X.crowd or {} do table.insert(X.set, h) end end; return #X.set end)
  N2("ITEMSETS::CREATE_ITEMSET", "", function() X.sets = (X.sets or 0) + 1; return 61 end)
  N2("ITEMSETS::DESTROY_ITEMSET", "", function() X.sets -= 1 end)
  N2("ITEMSETS::GET_INDEXED_ITEM_IN_ITEMSET", "", function(i) return 900 + i end)
  N2("MISC::_DOES_ITEM_HAVE_VALID_BASE", "", function() return true end)
  N2("MISC::_GET_ENTITY_FROM_ITEM", "", function(i) return X.set[i - 899] end)
  N2("OBJECT::_IS_PROP_A_DOOR", "h->b", function(h) return h == DOOR or h == DOOR2 end)
  N2("OBJECT::_GET_DOOR_FROM_ENTITY", "h->u64", function(h) return if h == DOOR2 then "0x0000000000000D02" else "0x0000000000000D00" end)
  N2("OBJECT::_IS_LOCKED_DOOR", "u64->b", function(d) return X.locked == true and not (X.wall == "two" and d == 0xD02) end)
  N2("OBJECT::_REQUEST_SET_DOOR_FLAGS", "u64,b,i32,i32,i32->", function(d, on, mask, value) assert(on and mask == 1 and value == 0); did("flags"); if not X.bolted then X.locked = false end end)
  N2("OBJECT::_GET_DOOR_OPEN_RATIO", "u64->f32", function(d) return if X.wall == "two" and d == 0xD02 then 0 else X.ratio or 0 end)
  N2("OBJECT::_SET_DOOR_RATIO_AWAY_FROM_POSITION", "u64,f32,b,v3,i32->", function(d, r, _, from) if X.wall == "two" and d == 0xD02 then assert(r == 1); return did("open2") end; assert(not X.locked and r == 1); X.pushes = (X.pushes or 0) + 1; if X.relock and X.pushes == 1 then X.locked = true elseif not X.jam then X.ratio, X.shut = r, nil end; did("open"); X.leg_to = { if string.unpack("<f", from) < 5 then 6.1 else 3.9, 0 } end)
  N2("MISC::GET_MODEL_DIMENSIONS", "u64,buf,buf->", function(m, a, b) buffer.writef32(b, 0, X.wide or 1) end)
  N2("ENTITY::GET_ENTITY_MODEL", "h->u32", function() return 5 end)
  N2("ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS", "h,v3->v3", function(h, o) assert(h == DOOR or h == DOOR2); local along, off = string.unpack("<ff", o); return 5 - off, (if h == DOOR2 then -4.5 else -0.5) + along, 0 end)
  -- a room behind x = 5, with a door in the wall there; the panel hangs at x = 8 on a wall at 8.1
  local function way_to(to) local x, y, z = string.unpack("<fff", to); local floor = if X.up and x > 4.7 then X.up else 0
    if X.refuse == "first" then X.refuse = string.sub(to, 1, 12) end; if X.refuse == string.sub(to, 1, 12) then return {} end -- a real no about one place, the others are fine
    if X.nowhere and NOW_TICK() < X.nowhere then return {} end
    if math.abs(z - floor) > 0.7 then return {} end
    if X.up and not X.stairs and x > 4.7 then return {} end
    if x > 8.1 and x < 30 then return if X.behind then { { X.x, X.y, 0 }, { x, y, floor } } else {} end
    if (X.locked or X.shut) and not X.round and (x > 5) ~= (X.x > 5) then return {} end
    if X.short and x > 7 then return { { X.x, X.y, 0 }, { X.short, 0, floor } } end
    return { { X.x, X.y, if X.x > 6 then floor else 0 }, { x, y, floor } } end
  local function walk(p, to) assert(p == PA); local x, y = string.unpack("<ff", to); X.to = { x, y }; did(string.format("walk%.0f", x)) end
  N2("TASK::TASK_FOLLOW_NAV_MESH_TO_COORD", "h,buf->", function(p, b) if p == GUARD and X.group == "CIVMALE" then did("sent"); X.guard = buffer.readf32(b, 8); return end; if p == SHOPPER then did("sent"); X.sent_to = buffer.readf32(b, 8); if not X.stays then X.shop_x = X.sent_to end; return end; assert(buffer.len(b) >= 0x78 and buffer.readi32(b, 0x20) == -1 and (buffer.readf32(b, 0x18) == 2 or buffer.readf32(b, 0x18) == 3) and buffer.readf32(b, 0x2C) == 40000 and buffer.readu32(b, 0x70) == 0, "no time: they would be put there"); X.pace = buffer.readf32(b, 0x18); X.follows = (X.follows or 0) + 1; local to = buffer.readstring(b, 8, 12); if X.mute == "first" then X.mute = to end; local mute = X.mute == to or (X.mute == "room" and string.unpack("<f", to) > 6.5); X.route = { way = if mute then {} else way_to(to), mute = mute, at = NOW_TICK() + 6, was = if X.route and not X.route.mute and X.route.at <= NOW_TICK() then (if #X.route.way > 0 then 3 else 2) else 1 }; if #X.route.way > 0 then walk(p, to) else X.to = nil end end)
  N2("PED::SET_PED_MOVE_RATE_OVERRIDE", "h,f32->", function(h, v) assert(h == PA); X.rate = v end)
  N2("TASK::GET_NAVMESH_ROUTE_RESULT", "h->i32", function() local w = X.route; return if not w then 0 elseif w.mute then 1 elseif NOW_TICK() < w.at then w.was elseif #w.way > 0 then 3 else 2 end)
  N2("PATH::_FIND_CLOSEST_NAVMESH_POINT", "v3,f32,i32->v3", function(at, r, f) assert(f == 3 or f == 0); if X.only0 and f == 3 then return 0, 0, 0 end; local x, y, z = string.unpack("<fff", at); if X.nomesh then return 0, 0, 0 end; local floor = if X.up and X.stairs then X.up else 0; if math.abs(z - floor) > r then return 0, 0, 0 end; return math.min(x, 7.5), y, floor end)
  N2("TASK::TASK_GO_STRAIGHT_TO_COORD", "", function(p, a, b) local xy = string.pack("<ff", 0, 0); did("straight"); X.leg = X.leg_to; if X.wait and X.down then X.wait = nil elseif X.leg_to then X.to = X.leg_to end end)
  N2("ENTITY::GET_ENTITY_SPEED", "", function() return if X.to and not X.stuck and not (X.x > 4.5 and X.x < 5 and (X.jam or X.shut)) then 2 else 0 end)
  N2("TASK::CLEAR_PED_TASKS", "", function(h) if h == SHOPPER or (h == GUARD and X.group == "CIVMALE") then return end; assert(h == PA); if X.early and X.doing == 0x264B3697 then X.locked = true end; X.to, X.doing, X.clip = nil, nil, nil; did("clear") end)
  N2("TASK::TASK_TURN_PED_TO_FACE_COORD", "", function() X.turned = true end)
  N2("TASK::_TASK_ENTITY_INTERACTION", "h,buf->b", function(p, b) local flags = buffer.readu32(b, 0); assert(p == PA and (flags == 0 or flags == 32) and buffer.readu32(b, 4) == 0 and buffer.readu32(b, 0x34) == 2); local what, on = buffer.readu32(b, 8), buffer.readstring(b, 0x10, 16)
    if what == 0x264B3697 then assert(DOOR_FLAGS and DOOR_SORT == 17 and on == DOOR and math.abs(X.x - 5) < 1.4, "at the door"); did("screwdriver")
    elseif what == 0xC8A25754 then assert(DOOR_SORT ~= 17 and on == DOOR and math.abs(X.x - 5) < 1.4, "at the door"); did("snapgun") elseif what == 0x21768CA1 then assert(on == PROPS[7]); did("press") elseif what == 0x5F0E9292 then assert(on == PROPS[3]); did("pull") else error("an animation nobody knows") end
    X.picked = NOW_TICK(); assert(X.noguns, 'no gun in the way'); if X.refuses then return false end; if X.first_no and flags == 0 then return true end; X.doing = what; return true end)
  N2("TASK::GET_SCRIPT_TASK_STATUS", "", function(h, t) if X.early and X.doing == 0x264B3697 and NOW_TICK() > X.picked + 60 then X.locked = false end; if X.doing and NOW_TICK() > X.picked + (if X.doing == 0xC8A25754 or X.doing == 0x264B3697 then (X.prompt or 150) else X.anim or 105) then if X.doing == 0xC8A25754 and X.by_game then X.locked = false end; X.doing = nil end; return if t == 0x31 and h == PA and X.doing then 1 else 7 end)
  N2("STREAMING::HAS_ANIM_DICT_LOADED", "u32->b", function(d) assert(d >= 0xD1C70000 and d <= 0xD1C70009, "a dictionary, not a clip set"); return X.dict == true end)
  N2("ENTITY::_GET_ENTITY_ATTACHED_TO_PED_RIGHT_HAND", "h->h", function(h) assert(h == PA); return if X.tool and X.doing then PROPS[3] else id(0) end)
  N2("ENTITY::_GET_ENTITY_ATTACHED_TO_PED_LEFT_HAND", "h->h", function(h) assert(h == PA); return if X.holds then PROPS[7] else id(0) end)
  N2("STREAMING::DOES_ANIM_DICT_EXIST", "u32->b", function(d) return d >= 0xD1C70000 and d <= 0xD1C70002 or d == 0xD1C70009 end)
  N2("ENTITY::IS_ENTITY_PLAYING_ANIM", "h,u32,u32,i32->b", function(h, d, c, how) assert(h == PA and how == 1); if c == 0x3A2C7FD0 then return (X.doing == 0xC8A25754 or X.doing == 0x264B3697) and not X.leaves and not X.by_game and NOW_TICK() > X.picked + (X.prompt or 150) - 12 end; local own = X.doing == 0xC8A25754 and 0x8BC85AA7 or X.doing == 0x21768CA1 and 0x64878D8A or X.doing == 0x5F0E9292 and 0x4297EC12; return (own == c and not X.unseen) or (X.clip == c and NOW_TICK() < X.clip_till) end)
  N2("STREAMING::REQUEST_ANIM_DICT", "u32->", function() X.dict = true end)
  N2("TASK::PLAY_ENTITY_SCRIPTED_ANIM", "h,buf->", function(p, b) assert(p == PA and buffer.readf32(b, 0x18) == 1 and buffer.readi32(b, 0x28) == -1); assert(buffer.readu32(b, 8) >= 0xD1C70000 and X.turned); local c = buffer.readu32(b, 12); if buffer.readu32(b, 8) == 0xD1C70009 then return end; did("clip" .. string.format("%08X", c)); if not X.no_clip then X.clip, X.clip_till = c, NOW_TICK() + (if buffer.readu32(b, 0x38) == 1 then 1e9 else 90) end end)
  N2("PATH::NAVMESH_REQUEST_PATH", "", function(p, _, to) assert(p == PA); X.asked = X.asked or {}; if X.last and NOW_TICK() - X.last < 30 then return -1 end; X.last = NOW_TICK(); X.paths = (X.paths or 0) + 1; assert(X.paths == 1, "one at a time"); X.id = (X.id or 32) + 1; X.asked[X.id] = { way = way_to(to), at = NOW_TICK() + 30 }; return X.id end)
  N2("PATH::_NAVMESH_CLEAR_REQUESTED_PATH", "", function(id) assert(X.asked[id], "not given back twice"); X.asked[id] = nil; X.paths -= 1; return true end)
  N2("PATH::_NAVMESH_REQUESTED_PATH_QUERY_STATUS", "", function(id) return if NOW_TICK() >= X.asked[id].at then 1 else 0 end)
  N2("PATH::_NAVMESH_REQUESTED_PATH_WAYPOINTS_FOUND", "", function(id) return #X.asked[id].way > 0 end)
  N2("PATH::_NAVMESH_REQUESTED_PATH_NUM_WAYPOINTS", "", function(id) return #X.asked[id].way end)
  N2("PATH::_NAVMESH_REQUESTED_PATH_WAYPOINT_BY_INDEX", "", function(id, n) return table.unpack(X.asked[id].way[n + 1]) end)
  N2("SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE", "", function(a, b) local x, y, z = string.unpack("<fff", a); local x2, y2, z2 = string.unpack("<fff", b); X.hit = nil
    if X.shelf and X.drawn_at then X.shelf_at = X.shelf_at or { X.x, X.y } end -- something at head height between where they drew the gun and the guard, that the game's own answer doesn't see
    if X.nook and math.abs(z - z2) < 0.01 and x2 - x > 3 and x > X.nook[1] and x < X.nook[2] then X.hit = { x + 2, y, z }; return 5 end -- a stretch from where the guard can't be seen
    if X.shelf_at and math.abs(z - z2) < 0.01 and x2 > x and (X.shelf == "long" and x < 19.5 or X.shelf == true and x2 - x > 3 and math.abs(x - X.shelf_at[1]) + math.abs(y - X.shelf_at[2]) < 0.5) then X.hit = { x + math.min(3, (x2 - x) / 2), y, z }; return 5 end
    if X.wall and (x > 5) ~= (x2 > 5) and not (X.ajar and math.abs(y + (y2 - y) * (5 - x) / (x2 - x)) < 0.5) then X.hit = { 5, 0, z }; return 5 end -- as in the game: the wall is there from both sides
    if X.thing then X.hit = { 7.8, 0, z, PROPS[7] } elseif X.narrow and math.abs(y - y2) > 0.6 then X.hit = { x, y, z } elseif math.abs(x - x2) < 0.001 and z2 < z - 1 then local floor = if X.up and x > 4.7 then X.up else 0; if not X.nofloor and z > floor and z2 < floor then X.hit = { x, 0, if X.well and x < 7.2 then floor - 1.6 else floor } end
    elseif X.cover and X.cover[math.floor(z2 * 100 + 0.5)] then X.hit = { (x + x2) / 2, 0, (z + z2) / 2 } elseif X.low and z2 < -0.1 then X.hit = { (x + x2) / 2, 0, (z + z2) / 2 } elseif (x > 8.1) ~= (x2 > 8.1) then X.hit = { 8.1, 0, z } elseif X.locked and x < 5 and x2 > 5 then X.hit = { 5, 0, z } elseif X.solid and x < 7.8 and x2 > 7.8 then X.hit = { 7.8, 0, z, PROPS[7] } end; return 5 end)
  N2("SHAPETEST::GET_SHAPE_TEST_RESULT", "", function(_, h, e, _, what) buffer.writeu8(h, 0, if X.hit then 1 else 0); if X.hit then for i = 1, 3 do buffer.writef32(e, i * 4 - 4, X.hit[i]) end; if X.hit[4] then buffer.writestring(what, 0, X.hit[4]) end end; return 2 end)
  N2("WEAPON::_DISABLE_WEAPON_SELECTION_FOR_PED", "h,b,i32->", function(h, now, n) assert(h == PA and n == 0); X.noguns = true end)
  N2("WEAPON::_ENABLE_WEAPON_SELECTION_FOR_PED", "h,b->", function(h) assert(h == PA); X.noguns = false end)
  N2("WEAPON::GET_CURRENT_PED_WEAPON", "", function(h, b) assert(h == PA); buffer.writeu32(b, 0, X.gun or 0x5595784F); return X.gun ~= nil end)
  N2("WEAPON::SET_CURRENT_PED_WEAPON", "", function(h, w) assert(h == PA); if w == 0x5595784F then X.gun = nil; did("away") else assert((X.guard or X.people and X.people[GUARD]) and not X.noguns, "no gun without a guard"); if (X.no_draw or 0) > 0 then X.no_draw -= 1; did("draw"); return end; X.gun = w; X.drawn_at = NOW_TICK(); did("draw") end end)
  N2("WEAPON::GET_BEST_PED_WEAPON", "h,b,b->u32", function() return if X.noguns then 0 else 0xA001 end)
  N2("WEAPON::IS_PED_ARMED", "", function(h) if h == PA then return X.gun ~= nil end; return h == GUARD and X.armed == true or h == SHOPPER and X.armed2 == true end)
  N2("PED::IS_PED_HUMAN", "h->b", function() return true end)
  N2("PED::GET_PED_RELATIONSHIP_GROUP_HASH", "h->u32", function(h) return h == GUARD and (X.group or "SECURITY_GUARD") or (h == SHOPPER and X.two or h == THIRD) and "SECURITY_GUARD" or "CIVMALE" end)
  N2("PED::_GET_PED_ROLE", "h->u32", function() return 0 end)
  N2("PED::IS_PED_INCAPACITATED", "h->b", function(h) return h == GUARD and X.down == true end)
  N2("PED::IS_PED_FATALLY_INJURED", "h->b", function() return false end)
  N2("ENTITY::SET_ENTITY_INVINCIBLE", "h,b->", function(h, on) assert(h == GUARD); X.safe = on; X.nobody = X.nobody or on end); N2("ENTITY::SET_ENTITY_ONLY_DAMAGED_BY_PLAYER", "h,b->", function(h, on) assert(h == GUARD); X.safe = on; X.shielded = X.shielded or on end)
  N2("ENTITY::GET_ENTITY_HEALTH", "h->i32", function(h) assert(h == GUARD); return 200 - 30 * (X.landed or 0) end); N2("PED::GET_PED_LAST_DAMAGE_BONE", "h,buf->b", function(h, b) assert(h == GUARD); buffer.writei32(b, 0, 55120); return true end)
  local PARTS = { [55120] = { "knee", 0.1, -0.45 }, [43312] = { "knee", -0.1, -0.45 }, [45454] = { "foot", 0.1, -0.9 }, [33646] = { "foot", -0.1, -0.9 }, [34606] = { "hand", 0.3, 0 }, [22798] = { "hand", -0.3, 0 }, [53675] = { "elbow", 0.3, 0.25 }, [54187] = { "elbow", -0.3, 0.25 } }
  local function shot_at(what) X.shot_back = N["ENTITY::GET_ENTITY_HEADING"][2](PA) > 0; X.aimed = what; did("shoot"); X.fired_at = X.fired_at or NOW_TICK(); X.orders = (X.orders or 0) + 1; if not X.no_shot then X.shots = NOW_TICK() + 6 end end
  local function part_at(v) local x, y, z = string.unpack("<fff", v); for _, part in PARTS do if math.abs(x - X.guard) < 0.01 and math.abs(y - 0.5 - part[2]) < 0.01 and math.abs(z - part[3]) < 0.01 then return part[1] end end; return string.format("%.2f %.2f %.2f", x - X.guard, y - 0.5, z) end
  N2("TASK::TASK_SHOOT_WITH_WEAPON", "h,buf->", function(p, b) assert(p == PA and X.gun); if buffer.readu32(b, 0) == 0 then assert(buffer.readstring(b, 4, 16) == GUARD); did("aim") else assert(X.wounds and not X.safe, "aimed shots really hurt, and they go down by it"); local at_body = buffer.readstring(b, 4, 16) == GUARD; assert((at_body or buffer.readstring(b, 4, 16) == string.rep("\0", 16)) and buffer.readu32(b, 0x44) == 0xC6EE6B4C, "how to fire"); X.aimed = if at_body then "body" else part_at(buffer.readstring(b, 0x30, 12)); did("shoot"); X.fired_at = NOW_TICK(); if not X.no_shot then X.shots = NOW_TICK() + 6 end end end)
  N2("PED::_IS_PED_INTIMIDATED", "h->b", function(h) return h == GUARD and X.quits == true end); N2("WEAPON::GET_CURRENT_PED_WEAPON_ENTITY_INDEX", "h,i32->h", function(h, n) assert(h == PA and n == 0); return if X.gun and not X.no_model then GUARD else string.rep("\0", 16) end); N2("ENTITY::IS_ENTITY_VISIBLE", "h->b", function() return true end); N2("PED::IS_PED_FLEEING", "h->b", function(h) return X.runs == h or h == GUARD and X.runs == true end); N2("TASK::IS_PED_CUFFED", "h->b", function() return false end)
  N2("PED::_IS_PED_AIMING", "h->b", function(h) assert(h == PA); return X.gun ~= nil and not X.not_aiming end)
  N2("PED::TIME_SINCE_PED_LAST_SHOT", "h->f32", function(h) assert(h == PA); return if X.shots and NOW_TICK() >= X.shots then (NOW_TICK() - X.shots) / 30 else 500 end)
  N2("TASK::_TASK_FORCE_SHOOT_AT_ENTITY_WHILE_AIMING", "h,h,i32,u32,b->", function(p, g, ms, how) assert(p == PA and g == GUARD and X.gun and X.safe and how == 0 and X.runs ~= true); X.aimed = "body"; did("shoot"); X.fired_at = X.fired_at or NOW_TICK(); if not X.no_shot then X.shots = NOW_TICK() + 6 end end)
  N2("PED::GET_PED_BONE_COORDS", "h,i32,v3->v3", function(h, bone) assert(h == GUARD); local part = PARTS[bone]; if not part or X.no_bones then return 0, 0, 0 end; return X.guard, 0.5 + part[2], part[3] end)
  N2("TASK::_TASK_FORCE_SHOOT_AT_COORD_WHILE_AIMING", "h,v3,i32,u32,b->", function(p, v, ms, how) assert(p == PA and X.gun and X.wounds and not X.safe and how == 0 and X.runs ~= true); shot_at(part_at(v)) end)
  N2("CAMERA::GET_FINAL_RENDERED_CAM_COORD", "->v3", function() return X.me or 0, 0, 1.6 end); N2("CAMERA::GET_FINAL_RENDERED_CAM_ROT", "i32->v3", function() return 0, 0, math.rad(X.yaw or -90) end); N2("GRAPHICS::GET_SCREEN_COORD_FROM_WORLD_COORD", "v3,buf,buf->b", function(w, x, y) local _, _, z = string.unpack("<fff", w); buffer.writef32(x, 0, 0.5); buffer.writef32(y, 0, if X.focus ~= nil then 0.5 - z / 20 else 0.5); return (X.yaw or -90) == -90 end)
  N2("PLAYER::IS_SPECIAL_ABILITY_ACTIVE", "h,i32->b", function(h, which) assert(h == ME and (which == 0 or which == 1)); return X.focus == true and which == 1 end) -- 1 is focus mode, seen in the 1.12.61 log
  -- Focus mode's own list of who it leaves alone (X.plain), and the colour somebody has now (X.blue). Flag 844 only took off the fade
  -- through walls (seen in game: still blue), so nobody may get it any more.
  local function no_blue(h) return h == GUARD or h == SHOPPER or h == THIRD end
  N2("PED::GET_PED_CONFIG_FLAG", "", function(h, f) assert(not (no_blue(h) and f == 844), "844 doesn't take the blue away"); return was["PED::GET_PED_CONFIG_FLAG"](h, f) end)
  N2("PED::SET_PED_CONFIG_FLAG", "", function(h, f, v) assert(not (no_blue(h) and f == 844), "844 doesn't take the blue away"); return was["PED::SET_PED_CONFIG_FLAG"](h, f, v) end)
  N2("ENTITY::_PREVENT_ENTITY_INTERACTION", "h,b->", function(h, on) assert(no_blue(h)); X.plain = X.plain or {}; X.plain[h] = on end)
  N2("GRAPHICS::_REMOVE_ENTITY_FROM_ENTITY_MASK", "h->", function(h) assert(no_blue(h) and X.plain and X.plain[h], "first on the list, then the colour off"); X.blue = X.blue or {}; X.blue[h] = 0; if X.pink then X.pink[h] = nil end; X.wiped = (X.wiped or 0) + 1 end)
  N2("GRAPHICS::_ADD_ENTITY_TO_ENTITY_MASK_WITH_INTENSITY", "h,i32,f32->", function(h, channel, much) assert(no_blue(h) and channel == 5 and much > 0.4 and much < 0.95, "the spare channel, about as strong as the blue (0.75), not full on"); X.blue = X.blue or {}; X.blue[h] = 0; X.pink = X.pink or {}; X.pink[h] = much end)
  N2("INTERIOR::GET_ROOM_KEY_FROM_ENTITY", "h->u32", function(h) return if h == GUARD and X.other_room then 22 else 11 end)
  N2("ENTITY::GET_ENTITY_HEADING", "", function(h) assert(h == PA); local aims = 0; for _, one in sent do if one == "aim" then aims += 1 end end; return if X.back and aims < 2 then math.pi / 2 else -math.pi / 2 end)
  N2("GRAPHICS::_SET_HIGHLIGHT_FOR_ENTITY", "h,b,v3->", function(h, on, v) assert(h == GUARD or h == SHOPPER or h == THIRD); local r, g, b = string.unpack("<fff", v); assert(not on or (r > g * 2 and b > g), "pink"); X.lit = X.lit or {}; X.lit[h] = on; X.lit_last = h; if h == GUARD then X.glow = on end; X.glows = (X.glows or 0) + 1 end)
  N2("PED::REGISTER_TARGET", "h,h,b->", function(p, g) assert(p == PA and g == GUARD) end)
  N2("TASK::TASK_COMBAT_PED", "h,h,u32,i32,i32,i32->", function(p, g, a, b, c, d) assert(p == PA and g == GUARD and X.safe and a == 0 and b == 0 and c == -1 and d == 0); did("fight"); if X.no_shot ~= 2 then X.shots = NOW_TICK() + 6 end end)
  N2("ENTITY::HAS_ENTITY_CLEAR_LOS_TO_ENTITY", "h,h,i32,i32->b", function(p, g) assert(p == PA and g == GUARD); if X.blocked_los then X.unseen = X.unseen or X.follows or 0; if X.clears and (X.follows or 0) > X.unseen then X.blocked_los = nil end end; return not X.blocked_los end)
  N2("ENTITY::IS_ENTITY_ON_SCREEN", "h->b", function() return X.watched == true end)
  N2("ENTITY::SET_ENTITY_COORDS_NO_OFFSET", "h,v3,b,b,b,f32->", function(h) assert(h == SHOPPER); did("put"); X.shop_x = -3 end)
  -- the game's own list of bullets that hit someone lasts one frame; the first X.misses shots of your partner hit something else
  N2("MISC::_GET_NUMBER_OF_BULLETS_IMPACTED_ENTITY", "h,b,b->i32", function(h, yours, direct) assert(h == GUARD and direct); if X.you_shoot then return 1 end; if yours or not X.shots or NOW_TICK() ~= X.shots then return 0 end; if X.fell_at ~= X.shots then X.fell_at = X.shots; X.fell = (X.fell or 0) + 1; if X.fell > (X.misses or 0) then X.landed = (X.landed or 0) + 1; if X.landed >= (X.need or 1) and X.wounds and not X.safe then X.down = true; did("wound") end end end; return if X.fell > (X.misses or 0) then 1 else 0 end)
  N2("ENTITY::IS_ENTITY_A_VEHICLE", "h->b", function() return X.car == true end)
  N2("ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY", "h,h,b,b->b", function(h, by) assert(h == GUARD and (by == ME or by == PA)); if by == PA then return X.hits == true end; return X.you_hit == true end)
  N2("MISC::SHOOT_SINGLE_BULLET_BETWEEN_COORDS", "v3,v3,i32,b,u32,h,b,f32,b->", function(a, b, hurt, _, gun, by) assert(X.safe and gun == 0xA001 and by == PA and string.unpack("<f", b, 9) < -0.4, "at the leg, of someone who can't be hurt"); did("bullet") end)
  N2("PED::IS_PED_SHOOTING", "h->b", function() return X.shots ~= nil and NOW_TICK() >= X.shots end)
  N2("PED::SET_PED_DIES_WHEN_INJURED", "h,b->", function(h, on) assert(h == GUARD and on == false); X.wounds = true end)
  N2("PED::SET_PED_CAN_BE_INCAPACITATED", "h,b->", function(h, on) assert(h == GUARD and on) end)
  N2("PED::_FORCE_AI_INCAPACITATION", "h->b", function() error("nobody is made to fall: only bullets do that") end)
  N2("PED::_SET_DOWNED_DURATION", "h,f32->", function() end)
  N2("PED::_SET_PED_BLEEDOUT_TIME", "h,f32->", function() end)
  N2("PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS", "h,b->", function(h, on) if h == SHOPPER or (h == GUARD and X.group == "CIVMALE") then X.shop_deaf = on; return end; assert(h == PA); X.deaf = on end)
  N2("PAD::DISABLE_CONTROL_ACTION", "", function(g, c) if c == "INPUT_LOOK_BEHIND" then X.no_look = true end end)
  local mem, runs = PROMPT_MEMORY, GRAB_RUN
  local function addr(v) return string.format("0x%016X", v) end
  PROMPT_MEMORY = function(a, size) if X then local b = buffer.create(size)
      if X.hands and a >= 0x750000000 and a < 0x750300000 and a % 0x100000 == 0x9C then assert(W.lock == 1); buffer.writeu32(b, 0, 0x9C0 + (a - 0x750000000) // 0x100000); return b end -- their number, their tasks: X.hands[who] is where hands up is to be seen
      if X.hands and a >= 0x751000000 and a < 0x751300000 then assert(W.lock == 1); local k, off = (a - 0x751000000) // 0x100000, a % 0x100000; local h = ({ GUARD, SHOPPER, THIRD })[k + 1]
        if off == 0x650 then ptr(b, 0, addr(0x752000000 + k * 0x100000)) elseif off == 0x3B8 then buffer.writeu32(b, 0, 2) elseif off == 0x350 then buffer.writeu32(b, 0, 0x2F0004) elseif off == 0x354 then buffer.writeu32(b, 0, if X.hands[h] == "list" then 4 elseif X.hands[h] == "floor" then 0x650004 else 0x300004) else return nil end; return b end
      if a >= 0x750000000 and a < 0x750300000 then local h = ({ GUARD, SHOPPER, THIRD })[(a - 0x750000000) // 0x100000 + 1]; local base = a - a % 0x100000; local off = a - base
        if off == 0x28 then ptr(b, 0, string.format("0x%016X", base + 0x1000)) elseif off == 0x101C then buffer.writeu32(b, 0, 2) elseif off == 0x1020 then ptr(b, 0, string.format("0x%016X", base + 0x2000))
        elseif off == 0x2000 then ptr(b, 0, string.format("0x%016X", base + 0x3000)) elseif off == 0x2008 then ptr(b, 0, string.format("0x%016X", base + 0x4000)) elseif off == 0x3010 then buffer.writeu32(b, 0, 4) elseif off == 0x4010 then buffer.writeu32(b, 0, 9)
        elseif off == 0x4030 then buffer.writeu32(b, 0, X.blue and X.blue[h] or 0) elseif off == 0x4020 then buffer.writeu32(b, 0, 0x770000 + math.floor((X.pink and X.pink[h] or 0) * 255) * 256) else return nil end; return b end
      if a == BASE + 0x9AAE570 then ptr(b, 0, "0x0000000760000000"); return b elseif a >= 0x760000000 and a < 0x760010000 then buffer.writeu32(b, 0, 1); return b end
      for k, at in { [7] = 0x730000000, [3] = 0x731000000 } do
        if a == at then ptr(b, 0, addr(BASE + (if k == 7 then 0x637C050 else 0x637E340))); return b elseif a == at + (if k == 7 then 0xD0 else 0xDC) then buffer.writeu32(b, 0, thing(k)); return b
        elseif a == at + 0x18 then ptr(b, 0, addr(at + 0x1000)); return b elseif a == at + 0x1000 then ptr(b, 0, addr(0x732000000)); return b elseif a == at + 0x2000 then ptr(b, 0, addr(at + 0x3000)); return b
        elseif a == at + 0x301C then buffer.writeu32(b, 0, if k == 7 then 0x21768CA1 else 0x5F0E9292); return b end end
      if a == BASE + 0xAB73AE8 then ptr(b, 0, addr(0x740000000)); return b elseif a == 0x740000020 or a == 0x740000030 then buffer.writeu32(b, 0, if a == 0x740000020 then 1 else 16); return b
      elseif a == 0x740000028 or a == 0x740000038 or a == 0x740000068 then ptr(b, 0, addr(0x741000000 + (a - 0x740000028) * 0x1000)); return b
      elseif a == 0x741000000 then buffer.fill(b, 0, 0x80, 16) -- the lock: two in the set; the panel: in the set behind it; the recorder: four in the list
        for k, x in { { 0x4B45F1BC, 2 * 0x800000, 0xD1C70009, 0xD1C70000 }, { 0x13B4F645, 0x40000000, 0, 0 }, { 0x8BF626F7, 4 * 0x800000, 100, 0 }, { 0x00000777, 0x800000, 0xD1C70001, 0 }, { 0x4B375787, 0x800000, 0xD1C70001, 0 } } do buffer.writeu8(b, k, bit32.band(x[1], 0x7F)); for n = 1, 4 do buffer.writeu32(b, 0xC + k * 16 + n * 4, x[n]) end end; return b
      elseif a >= 0x741010000 and a < 0x741010080 then local slot = (a - 0x741010000) // 8; if slot == 5 then buffer.writeu32(b, 0, 0x13B4F645); buffer.writeu32(b, 4, 0x777) end; return b
      elseif a >= 0x741040190 and a < 0x7410401A0 then buffer.writeu32(b, 0, if a == 0x741040198 then 0xD1C70002 else 0xD1C70008); return b end
      if a == 0x732000018 then ptr(b, 0, addr(BASE + 0x777)); return b end
      end; return mem(a, size) end
  GRAB_RUN = function(at, a, b, list, c) if X then if at == 0x25D40F0 then local r, g, l = c // 2^40, c // 2^20 % 2^20, c % 2^20; assert(a == 0x760000000 and b == 7 and r > 900 and g < 30 and l > 400 and r > l, "a pure pink, in the slot of channel 5"); X.slot = NOW_TICK(); return 0 end
    if X.hands and at == 0x526E340 then return if WHO_ASKED == GUARD then 0x750000000 elseif WHO_ASKED == SHOPPER then 0x750100000 elseif WHO_ASKED == THIRD then 0x750200000 else 0 end
    if X.hands and at == 0x4DA10F0 then assert(W.lock == 1); return if a >= 0x9C0 and a <= 0x9C2 then 0x751000000 + (a - 0x9C0) * 0x100000 else 0 end
    if X.hands and at == 0x4F3EA40 and a >= 0x752000000 and a < 0x752300000 then assert(W.lock == 1); return if b == 0 and X.hands[({ GUARD, SHOPPER, THIRD })[(a - 0x752000000) // 0x100000 + 1]] == "task" then 0x753000000 else 0 end
    if at == 0x526E340 then return if X.lit_last == GUARD then 0x750000000 elseif X.lit_last == SHOPPER then 0x750100000 elseif X.lit_last == THIRD then 0x750200000 else 0 end; if at == 0x2800D50 then local h = ({ [0x750000000] = GUARD, [0x750100000] = SHOPPER, [0x750200000] = THIRD })[a]; assert(h and W.lock == 1, "the list is read under the lock"); return if X.plain and X.plain[h] then 1 else 0 end; if at == 0x17AC740 and a == 0 then assert(W.lock == 1); return if WHOSE == PROPS[7] and thing(7) then 0x730000000 elseif WHOSE == PROPS[3] and thing(3) then 0x731000000 else 0 end; if at == 0x17AC740 then assert(W.lock == 1 and thing(b)); return if b == 7 then 0x730000000 else 0x731000000 elseif at == 0x777 then assert(W.lock == 1 and thing(if a == 0x730001000 then 7 else 3) == b); return a + 0x1000 end end; return runs(at, a, b, list, c) end

  local function go(n) for _ = 1, n do
    if X.to and not X.stuck then local dx, dy = X.to[1] - X.x, X.to[2] - X.y; local l = math.sqrt(dx * dx + dy * dy); local s = math.min(l, 2.5 / 30); local x = if l > 0.01 then X.x + dx / l * s else X.x
      if (X.locked or X.jam or X.shut) and X.x < 5 and x > 4.6 then x = X.x end; if l > 0.01 then X.x, X.y = x, X.y + dy / l * s end end
    run(1 / 30) end end
  N2("ENTITY::SET_ENTITY_NO_COLLISION_ENTITY", "h,h,b->", function(a, b, on) assert(on == false and (a == PA or b == PA) and a ~= ME and b ~= ME); X.freed = (X.freed or 0) + 1 end)
  N2("ENTITY::_REMOVE_ALL_NO_COLLISION_ENTITIES", "h->", function(h) assert(h == PA); X.freed = nil; X.back = true end)
  local function store_with(o) L1, G, R2_ROW = nil, nil, nil; X = nil; seat({ newid = true, bags = {} }); X = { x = 0, y = 0, panel = 0, tape = 0, locked = true, safe = false }; for k, v in o or {} do X[k] = v end; MOD_MENU("rob", false); MOD_MENU("seat", false); MOD_MENU("secure", true); go(10) end
  local function menu(on) W.buttons.DPAD_RIGHT = on or nil; go(5); if on ~= (W.fx == true) then GAME_MENU(on) end; W.fx = on or nil; go(5) end
  local function r3() crims(go, "CIRCLE") end
  local function order(n) menu(true); r3(); menu(false); go(n) end

  do -- the page of the security order, behind its switch: you say which part
    local ALL = { "ALARM AND TAPE", "DISABLE THE ALARM", "TAKE THE TAPE", "TAKE OUT THE GUARDS" }
    local function there() local s = {}; for _, words in ALL do if AVAILABLE({ words }) then table.insert(s, words) end end; return table.concat(s, ", ") end
    local function first() return AVAILABLE({ "DISABLE SECURITY...", "DISABLE SECURITY", "DISABLE THE ALARM", "TAKE THE TAPE", "TAKE OUT THE GUARDS", "LEAVE THE GUARDS", "LEAVE THE SECURITY" }) end
    local function paged(o) store_with(o); MOD_MENU("secure_page", true); go(5) end
    local function press(button) W.buttons[button] = true; if button == "CROSS" then W.buttons.A = true end; go(4); W.buttons[button] = nil; W.buttons.A = nil; go(2) end
    local function pick(button, n) menu(true); r3(); go(8); press(button); menu(false); go(n) end
    store_with({ locked = false }); menu(true); check(first() == "DISABLE SECURITY", "security page switched off: the order as it was"); r3(); go(8); check(there() == "" and X.deaf, "and no page, they go at once"); menu(false)
    paged({ locked = false }); menu(true); check(first() == "DISABLE SECURITY...", "switched on, an alarm and a tape: the row opens a page: " .. tostring(first())); r3(); go(8)
    check(there() == "DISABLE THE ALARM, TAKE THE TAPE" and not X.deaf and list() == "", "the page has what the store has, and nobody goes yet: " .. there()); check(OURS() == 2, "two rows of ours on it, none for both: " .. OURS() .. " " .. MOD_ROWS())
    menu(false); go(60); check(there() == "" and OURS() == 0 and not X.deaf and list() == "", "the menu closed without a choice: nothing is left, nobody goes")
    menu(true); check(first() == "DISABLE SECURITY...", "and the order is there again"); menu(false)
    paged({ locked = false }); pick("TRIANGLE", 900); check(X.panel == 1 and X.tape == 0 and has("secure: over") and has("Alarm off") and not string.find(list(), "tape", 1, true), "only the alarm: then it is over, the tape stays: " .. list()); check(OURS() == 0 and X.deaf == false, "and nothing is left behind")
    menu(true); check(first() == "TAKE THE TAPE", "after that only the tape is left: one order, no page: " .. tostring(first())); r3(); menu(false); go(900); check(X.tape == 2, "and it goes at once: " .. list())
    paged({ locked = false }); pick("CROSS", 900); check(X.panel == 0 and X.tape == 2 and has("secure: over") and not string.find(list(), "alarm", 1, true) and not has("seat: ordered"), "only the tape: the alarm stays on, and nobody is sent to a car: " .. list())
    paged({ locked = false }); menu(true); r3(); go(8); press("CIRCLE"); check(OURS() == 2 and not X.deaf, "Circle chooses nothing on this page, he doesn't want one for both"); menu(false); go(30); check(list() == "" and X.panel == 0 and X.tape == 0, "and nobody goes: " .. list())
    paged({ guard = 17 }); X.x = 14; menu(true); r3(); go(8); check(there() == "DISABLE THE ALARM, TAKE THE TAPE, TAKE OUT THE GUARDS", "a guard in the room: a third row: " .. there()); press("SQUARE"); menu(false); go(5); menu(true); check(first() == "LEAVE THE GUARDS", "chosen: the same row stops it, no page: " .. tostring(first())); menu(false)
    go(900); check(X.down and X.panel == 0 and X.tape == 0 and has("secure: over"), "only the guards: the alarm and the tape stay as they are: " .. list())
    paged({ guard = 17, tape = false }); X.x = 14; menu(true); r3(); go(8); check(there() == "DISABLE THE ALARM, TAKE OUT THE GUARDS", "an alarm and a guard: those two: " .. there()); menu(false)
    paged({ tape = false }); menu(true); check(first() == "DISABLE THE ALARM", "one thing in the store: one order, no page"); r3(); menu(false); go(20); check(X.deaf, "and they go at once")
    paged({ locked = false }); menu(true); W.buttons.RT = true; go(2); W.buttons.RT = nil; go(6); W.buttons.CIRCLE = true; go(40); check(there() ~= "" and OURS() == 2 and not X.deaf, "Circle still held: the page is there, and the same press chooses nothing"); W.buttons.CIRCLE = nil; go(8); check(OURS() == 2 and not X.deaf, "let go: still there"); menu(false)
    paged({ locked = false }); MOD_MENU("rob", true); go(5); pick("TRIANGLE", 600); check(X.panel == 1 and X.tape == 0 and not has("rob: ordered"), "with the other orders on: Triangle on this page isn't an order to rob: " .. list())
    paged({ locked = false }); menu(true); r3(); go(8); MOD_MENU("seat", true); go(2); press("CROSS"); menu(false); go(600); check(X.tape == 2 and X.panel == 0 and not has("seat: ordered"), "and Cross isn't an order for the passenger seat: " .. list()); MOD_MENU("seat", false)
    paged({ locked = false }); W.fp = true; go(3); menu(true); W.buttons.RT = true; go(2); W.buttons.RT = nil; go(8); for _, kind in { 0xC11A5A52, 0x8EF9F631, 0x0E235304, 0x2FE1502C } do FORGET(kind) end; MADE_AT = {}; W.buttons.B = true; W.buttons.CIRCLE = true; go(2); W.buttons.B = nil; W.buttons.CIRCLE = nil; go(8); local many = #MADE_AT; check(many >= 2 and OURS() == many, `first person: the page of what to disable is open: {many}`); PLACED_ROWS("first person, the page of what to disable", many, { 2, -0.6, 1.822 }); menu(false); W.fp = nil; go(5) -- the camera here looks along x and its screen can't be asked: 2 m ahead, 60 cm right, 22 cm up
    paged({ locked = false }); menu(true); r3(); go(8); MOD_MENU("secure", false); go(5); check(there() == "" and OURS() == 0, "switched off while the page is open: gone"); menu(false); MOD_MENU("secure_page", false)
  end
  store_with(); check(ROB_ROW() == nil, "security: no row without the menu"); menu(true); check(ROB_ROW() == "DISABLE SECURITY", "in the menu: the order"); r3(); check(ROB_ROW() == nil and X.deaf, "Circle on the page takes it"); menu(false); go(900)
  check(list() == "walk4 clear snapgun unlock clear open straight walk8 clear press alarm walk8 clear pull tape clear", "door, five seconds of snap gun, alarm, tape: " .. list()); check(has("secure: over") and has("Alarm off and camera footage gone") and X.sets == 0 and X.paths == 0 and X.deaf == false, "over, and nothing is left behind")
  do
    local before = PROMPT_MEMORY; PROMPT_MEMORY = function(a, size) if a == 0x660000034 then local b = buffer.create(size); buffer.writeu32(b, 0, DOOR_FLAGS); return b end; if a == 0x66100009C or a == 0x662000050 or a == 0x66200100D then local b = buffer.create(size); if size == 8 then buffer.writeu32(b, 0, 0x62001000); buffer.writeu32(b, 4, 6) elseif size == 1 then buffer.writeu8(b, 0, DOOR_SORT) else buffer.writeu32(b, 0, 7) end; return b end; return before(a, size) end
    DOOR_FLAGS, DOOR_SORT = 0x1001, 17; store_with({ shopper = true }); order(1100); check(string.find(list(), "clear screwdriver", 1, true) and string.find(list(), "alarm", 1, true) and not string.find(list(), "snapgun", 1, true) and has("the lock takes the screwdriver: door flags 00001001, sort 17"), "a lock for a screwdriver: that, no snap gun: " .. list())
    check(has("people in the way, they can walk through them") and X.back and X.freed == nil, "nobody there can be bumped into, and that ends with the order")
    store_with({ wide = 3, early = true }); order(1100); check(string.find(list(), "clear screwdriver clear open straight", 1, true) and X.panel == 1 and not has("not through the door") and not has("still shut"), "a garage door that opens before the animation ends: they finish it, or it is locked again: " .. list())
    DOOR_FLAGS, DOOR_SORT = 0x1001CC3, 1; store_with(); order(900); check(string.find(list(), "snapgun", 1, true) and not string.find(list(), "screwdriver", 1, true) and X.panel == 1, "the same lock at an ordinary door: the snap gun: " .. list())
    DOOR_FLAGS = 0x1000101; store_with(); order(900); check(not string.find(list(), "snapgun", 1, true) and not string.find(list(), "screwdriver", 1, true) and X.locked and X.panel == 0, "one that has to be blown open: not theirs: " .. list())
    store_with(); menu(true); crims(go, "SQUARE"); menu(false); go(100); check(list() == "" and has("the lock takes only explosives") and not has("one door ordered") and X.locked, "also not when you ask for it: " .. list())
    DOOR_FLAGS = 0x1000001; store_with(); menu(true); crims(go, "SQUARE"); menu(false); go(100); check(list() == "" and has("the lock takes nothing they have") and not has("one door ordered"), "a vault: no lock to pick, not theirs: " .. list())
    store_with(); order(900); check(not string.find(list(), "snapgun", 1, true) and X.locked, "also not on their way to the alarm: " .. list())
    do -- "Stop at a locked door": the order ends there, and a door is its own order
      DOOR_FLAGS, DOOR_SORT = 0x1001CC3, 1
      local function stops(o) store_with(o); MOD_MENU("locked_stops", true); go(5) end
      local function untouched() return X.locked and X.panel == 0 and X.tape == 0 and not string.find(list(), "snapgun", 1, true) and not string.find(list(), "walk4", 1, true) end
      stops({ wall = true }); order(900); check(untouched() and has("3.0 m from it shuts it in, snap gun") and has("The security is behind a locked door"), "seen with rays: that door shuts them both in, one message: " .. list())
      stops(); order(900); check(untouched() and has("secure: over") and X.deaf == false, "the alarm behind a lock to pick: dropped, and they never walk to that door: " .. list()); check(has("The alarm is behind a locked door"), "and you are told why")
      menu(true); crims(go, "SQUARE"); menu(false); go(600); check(not X.locked and X.panel == 0 and has("the door is unlocked"), "your own order for that door still opens it: " .. list()); order(900); check(X.panel == 1 and X.tape == 2, "and then the same order works: " .. list())
      DOOR_FLAGS = 0x1000101; stops(); order(900); check(untouched() and has("secure: over") and has("The alarm is behind a door for explosives"), "a door for explosives: the same, with its own words: " .. list())
      DOOR_FLAGS = 0x1001CC3; stops({ mute = "room", wall = true }); order(900); check(untouched() and has("secure: over") and has("behind a locked door"), "the game says neither yes nor no about the places behind it, as in his store: dropped too: " .. list())
      local function still() return not string.find(list(), "walk", 1, true) and X.x == 0 end
      stops({ wall = true }); go(600); order(40); check(still() and untouched() and has("secure: dropped") and has("known already"), "looked at on your way there: dropped within a second or so, not a step: " .. list())
      stops({ wall = true }); order(400); check(still() and untouched() and has("secure: dropped") and has("secure: over"), "not known yet: asked while they stand still: " .. list())
      stops({ wall = true, ajar = true }); order(400); check(still() and untouched() and has("shuts it in"), "locked and standing ajar, seen through the gap: still shut in, not a step: " .. list())
      stops({ wall = true, guard = 3 }); order(400); check(still() and untouched() and not has("about to shoot") and not X.fired_at and not X.drawn_at and has("secure: over"), "a guard before that locked door: dropped, no gun out: " .. list())
      stops({ wall = true, round = true }); order(60); check(not has("is behind a") and string.find(list(), "walk", 1, true), "the game does know a way round: not dropped: " .. list())
      stops({ locked = false, guard = 3 }); order(400); check(has("about to shoot a guard"), "no lock: a guard on the way is still taken out: " .. list())
      stops({ locked = false }); order(900); check(X.panel == 1 and X.tape == 2 and not has("is behind a"), "no lock: straight there: " .. list())
      stops({ locked = false, shut = true, wall = true }); order(900); check(X.panel == 1 and X.tape == 2 and not has("is behind a"), "only closed: opened, as before: " .. list())
      stops({ two = true, wall = "two" }); order(200); check(has("to a closed door") and not has("is behind a"), "another door there that is only closed: that way, not dropped: " .. list())
      stops({ x = 7, wall = true }); order(600); check(X.panel == 1 and X.tape == 2 and X.locked, "in that room already: the lock doesn't matter: " .. list())
      MOD_MENU("locked_stops", false); store_with(); order(900); check(X.panel == 1 and string.find(list(), "snapgun", 1, true), "switched off: they pick it on the way, as before: " .. list())
    end
    DOOR_FLAGS, DOOR_SORT = nil, nil
    PROMPT_MEMORY = before
  end
  ;(function() -- a real store, saved in the game with "Save store layouts": its walls, doors and floor, and his orders played again in it
    local function rows(text) local l = {}; for one in string.gmatch(text, "%S+") do local r = {}; for v in string.gmatch(one, "[^,]+") do table.insert(r, tonumber(v)) end; table.insert(l, r) end; return l end
    local R, T, now = nil, {}, nil -- the store; what was there before; the door whose flags are read
    local function P(name, sig, f) local o = N[name]; T[name] = o or false; N[name] = { if o then o[1] else sig, function(...) if X and R then return f(...) end; assert(o, name); return o[2](...) end } end
    local function load(name)
      local s = STORES[name]; local r = { zero = s.zero, step = s.step, cells = {}, at = {}, shut = {}, doors = {}, walls = rows(s.walls), things = rows(s.things) }
      for i, c in rows(s.cells) do local key = c[1] * 1000 + c[2]; r.cells[i] = { x = s.zero[1] + c[1] * s.step, y = s.zero[2] + c[2] * s.step, z = c[3], gx = c[1], gy = c[2] }; r.at[key] = r.at[key] or {}; table.insert(r.at[key], i) end
      for _, e in rows(s.shut) do r.shut[string.format("%d,%d,%d,%d", e[1], e[2], e[3], e[4])] = true end
      for i, d in rows(s.doors) do -- along: to its lock; out: to its first side
        local wide, garage = d[15], d[14] > 1.8; local nx, ny = (d[5] - d[2]) / 1.1, (d[6] - d[3]) / 1.1; local ax, ay = ny, -nx; if not garage and (d[11] - d[2]) * ax * wide + (d[12] - d[3]) * ay * wide < 0 then ax, ay = -ax, -ay end
        local half = if garage then 0 else wide / 2
        r.doors[i] = { h = id(245 + i), id = 0xE00 + i, x = d[2] - ax * half, y = d[3] - ay * half, z = d[4], mx = d[2], my = d[3], ax = ax, ay = ay, nx = nx, ny = ny, low = if garage then -d[14] / 2 else math.min(wide, 0), high = if garage then d[14] / 2 else math.max(wide, 0), half = d[14] / 2, locked = d[16] == 1, open = d[17], flags = if d[19] == 1 then 0x1000101 else 0x1001FC3 } end
      return r end
    local function door_of(h) for _, d in R.doors do if d.h == h or d.id == h then return d end end; return nil end
    local function cross(x, y, x2, y2, cx, cy, ax, ay, half) -- how far along the line it meets a piece of wall with this middle and direction
      local dx, dy = x2 - x, y2 - y; local under = dx * ay - dy * ax; if math.abs(under) < 1e-6 then return nil end
      local t = ((cx - x) * ay - (cy - y) * ax) / under; local u = ((cx - x) * dy - (cy - y) * dx) / under; return if t > 0.001 and t < 1 and math.abs(u) <= half then t else nil end
    local function open_to(c, x, y) for _, w in R.walls do if math.abs(w[1] - x) + math.abs(w[2] - y) < 3 and cross(c.x, c.y, x, y, w[1], w[2], -w[5], w[4], 0.3) then return false end end; return true end -- no floor inside a wall or on the other side of it
    local function cell(x, y, z) local gx, gy, best, far = math.round((x - R.zero[1]) / R.step), math.round((y - R.zero[2]) / R.step), nil, 0.75; for i = -1, 1 do for k = -1, 1 do for _, n in R.at[(gx + i) * 1000 + gy + k] or {} do local c = R.cells[n]; local dx, dy = x - c.x, y - c.y; local l = math.sqrt(dx * dx + dy * dy); if l < far and math.abs(c.z - z) < 0.7 and open_to(c, x + dx / (l + 0.01) * 0.1, y + dy / (l + 0.01) * 0.1) then best, far = n, l end end end end; return best end
    local function free(a, b) -- from one place on the floor to the next
      local x, y = math.min(a.gx, b.gx), math.min(a.gy, b.gy); if math.abs(a.z - b.z) > 0.45 or R.shut[string.format("%d,%d,%d,%d", x, y, math.max(a.gx, b.gx), math.max(a.gy, b.gy))] then return false end
      for _, d in R.doors do if d.open < 0.5 and cross(a.x, a.y, b.x, b.y, d.mx, d.my, d.ax, d.ay, d.half + 0.1) then return false end end; return true end
    local function clear(a, b) -- in a straight line over the floor, with room for their shoulders
      local dx, dy = b[1] - a[1], b[2] - a[2]; local l = math.sqrt(dx * dx + dy * dy); if l < 0.01 then return true end; local sx, sy = -dy / l * 0.25, dx / l * 0.25
      for side = -1, 1, 2 do local x, y, x2, y2 = a[1] + sx * side, a[2] + sy * side, b[1] + sx * side, b[2] + sy * side
        for _, w in R.walls do if cross(x, y, x2, y2, w[1], w[2], -w[5], w[4], 0.3) then return false end end; for _, d in R.doors do if d.open < 0.5 and cross(x, y, x2, y2, d.mx, d.my, d.ax, d.ay, d.half) then return false end end end
      for n = 1, math.floor(l / 0.4) do if not cell(a[1] + dx * n * 0.4 / l, a[2] + dy * n * 0.4 / l, 2.25) then return false end end; return true end
    local function way(x, y, z, to) local tx, ty, tz = string.unpack("<fff", to); local from, goal = cell(x, y, z), cell(tx, ty, tz); if not from or not goal then return {} end
      local came, list, at = { [from] = 0 }, { from }, 1
      while list[at] and not came[goal] do local n = list[at]; at += 1; local c = R.cells[n]; for _, s in { { 1, 0 }, { 0, 1 }, { -1, 0 }, { 0, -1 } } do for _, m in R.at[(c.gx + s[1]) * 1000 + c.gy + s[2]] or {} do if not came[m] and free(c, R.cells[m]) then came[m] = n; table.insert(list, m) end end end end
      if not came[goal] then return {} end
      local l, n = { { tx, ty, tz } }, goal; while n ~= 0 do local c = R.cells[n]; table.insert(l, 1, { c.x, c.y, c.z }); n = came[n] end; table.insert(l, 1, { x, y, z })
      local short, k = { l[1] }, 1; while k < #l do local far = math.min(#l, k + 30); while far > k + 1 and not clear(l[k], l[far]) do far -= 1 end; k = far; table.insert(short, l[k]) end; return short end -- only its corners, as the game gives them
    local function behind() -- how far along their way they stop behind someone: the game's walk does that, unless flag 67 is on
      if W.flag[67] or not X.people then return math.huge end; if X.behind_of == X.way then return X.behind end; X.behind_of, X.behind = X.way, math.huge
      local gone = 0; for i = 2, #X.way do local a, b = X.way[i - 1], X.way[i]; local l = math.sqrt((b[1] - a[1]) ^ 2 + (b[2] - a[2]) ^ 2)
        for s = 0.1, l, 0.1 do for _, who in X.people do local function off(d) return math.sqrt((a[1] + (b[1] - a[1]) * d / l - who[1]) ^ 2 + (a[2] + (b[2] - a[2]) * d / l - who[2]) ^ 2) end; if off(s) < 0.6 and off(s) < off(s - 0.1) then X.behind = gone + s - 0.1; return X.behind end end end; gone += l end; return X.behind end
    local function place() if not X.way then return X.x, X.y end; local left = (NOW_TICK() - X.way_from) / 30 * 2.5; local stop = behind(); local held = left >= stop; left = math.min(left, stop) -- they walk, 2.5 m a second
      for i = 2, #X.way do local a, b = X.way[i - 1], X.way[i]; local l = math.sqrt((b[1] - a[1]) ^ 2 + (b[2] - a[2]) ^ 2); if left < l then local k = left / l; return a[1] + (b[1] - a[1]) * k, a[2] + (b[2] - a[2]) * k, not held end; left -= l end; local e = X.way[#X.way]; return e[1], e[2] end
    local function stand() X.x, X.y = place(); X.way = nil end
    local function person(h) return X.people and X.people[h] end
    local function where(h) local who = person(h); if who then return who[1], who[2], 3.21 end; if h == PA then local x, y = place(); X.x0, X.y0 = x, y; return x, y, 3.27 elseif h == ME then return X.mx, X.my, 3.2 end; for _, d in R.doors do if d.h == h then return d.x, d.y, d.z end end; for k, p in PROPS do if p == h then for _, t in R.things do if t[1] == k then return t[3], t[4], t[5] end end end end; return 0, 0, 0 end
    P("ENTITY::GET_ENTITY_COORDS", "", where)
    P("ENTITY::DOES_ENTITY_EXIST", "", function(h) return h == PA or h == ME or h == PROPS[7] or h == PROPS[3] or door_of(h) ~= nil or person(h) ~= nil end)
    P("ENTITY::IS_ENTITY_A_PED", "h->b", function(h) return h == ME or h == PA or person(h) ~= nil end)
    P("PED::GET_PED_RELATIONSHIP_GROUP_HASH", "h->u32", function(h) return if h == GUARD then "SECURITY_GUARD" else "CIVMALE" end)
    P("ENTITY::_GET_ENTITIES_NEAR_POINT", "", function(at, r, _, kind) X.set = {}; local px, py = string.unpack("<ff", at); local l = { ME, PA }; for h in X.people or {} do table.insert(l, h) end; if kind == 3 then l = { PROPS[7], PROPS[3] }; for _, d in R.doors do table.insert(l, d.h) end end; for _, h in l do local x, y = where(h); if math.sqrt((x - px) ^ 2 + (y - py) ^ 2) <= r then table.insert(X.set, h) end end; return #X.set end)
    P("SCRIPT::_GET_ENTITY_FIXTURE_TYPE_COUNT", "", function(_, k) local n = 0; for _, t in R.things do if t[1] == k then n += 1 end end; return n end)
    P("SCRIPT::_GET_ENTITY_FIXTURE_TRANSFORM", "", function(_, k, i, _, b) for _, t in R.things do if t[1] == k and t[2] == i then for n = 0, 2 do buffer.writef32(b, 8 + n * 4, t[3 + n]) end; return true end end; return false end)
    P("OBJECT::_IS_PROP_A_DOOR", "", function(h) return door_of(h) ~= nil end); P("OBJECT::_GET_DOOR_FROM_ENTITY", "", function(h) return string.format("0x%016X", door_of(h).id) end)
    P("OBJECT::_IS_LOCKED_DOOR", "", function(d) return door_of(d).locked end); P("OBJECT::_GET_DOOR_OPEN_RATIO", "", function(d) return door_of(d).open end)
    P("OBJECT::_SET_DOOR_RATIO_AWAY_FROM_POSITION", "", function(d, r) assert(not door_of(d).locked); door_of(d).open = r; did("open") end)
    P("ENTITY::GET_ENTITY_MODEL", "", function(h) local d = door_of(h); return string.format("0x%016X", if d then d.id else 5) end)
    P("MISC::GET_MODEL_DIMENSIONS", "", function(m, a, b) local d = door_of(m); if d then buffer.writef32(a, 0, d.low); buffer.writef32(b, 0, d.high) else buffer.writef32(b, 0, 1) end end)
    P("ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS", "", function(h, o) local d = door_of(h); local along, off = string.unpack("<ff", o); return d.x + d.ax * along + d.nx * off, d.y + d.ay * along + d.ny * off, d.z end)
    P("SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE", "", function(a, b) local x, y, z = string.unpack("<fff", a); local x2, y2, z2 = string.unpack("<fff", b); X.hit = nil
      if math.abs(x - x2) + math.abs(y - y2) < 0.01 then local n = cell(x, y, math.clamp(2.25, math.min(z, z2), math.max(z, z2))); if n and R.cells[n].z <= z and R.cells[n].z >= z2 then X.hit = { x, y, R.cells[n].z } end; return 5 end
      local best, what = 1, nil
      for _, w in R.walls do local t = cross(x, y, x2, y2, w[1], w[2], -w[5], w[4], 0.3); if t and t < best then local h = z + (z2 - z) * t; if (if w[6] == 1 then h > w[3] - 0.42 or w[3] > 3.74 --[[ measured from on top of a desk: the desk is below it ]] else h < w[3] + 0.43) then best, what = t, w[7] == 1 and PROPS[7] end end end
      for _, d in R.doors do if d.open < 0.5 then local t = cross(x, y, x2, y2, d.mx, d.my, d.ax, d.ay, d.half); if t and t < best then best, what = t, d.h end end end
      for h, who in X.people or {} do local l = math.sqrt((x2 - x) ^ 2 + (y2 - y) ^ 2); local t = cross(x, y, x2, y2, who[1], who[2], -(y2 - y) / l, (x2 - x) / l, 0.25); if t and t < best then best, what = t, h end end -- people are hit as well
      if what ~= nil then X.hit = { x + (x2 - x) * best, y + (y2 - y) * best, z + (z2 - z) * best, what or nil } end; return 5 end)
    P("TASK::TASK_FOLLOW_NAV_MESH_TO_COORD", "", function(p, b) if person(p) then did("sent"); return end; assert(p == PA); stand(); local w = way(X.x, X.y, 2.25, buffer.readstring(b, 8, 12)); X.follows = (X.follows or 0) + 1; X.route = { way = w, at = NOW_TICK() + 6, was = 1 }; X.pace = 2; if #w > 0 then X.way, X.way_from = w, NOW_TICK(); did("walk") end end)
    P("PATH::NAVMESH_REQUEST_PATH", "", function(_, from, to) X.asked = X.asked or {}; if X.last and NOW_TICK() - X.last < 30 then return -1 end; X.last = NOW_TICK(); X.paths = (X.paths or 0) + 1; X.id = (X.id or 32) + 1; local x, y, z = string.unpack("<fff", from); X.asked[X.id] = { way = way(x, y, z - 1, to), at = NOW_TICK() + 30 }; return X.id end)
    P("PATH::_FIND_CLOSEST_NAVMESH_POINT", "", function() return 0, 0, 0 end) -- as in the game: nothing inside a store
    P("TASK::CLEAR_PED_TASKS", "", function(h) if person(h) then did("clerk cleared"); return end; assert(h == PA); stand(); X.doing, X.clip = nil, nil; did("clear") end)
    P("TASK::TASK_GO_STRAIGHT_TO_COORD", "", function(p, a) stand(); did("straight"); local x, y = string.unpack("<ff", a); X.way, X.way_from = { { X.x, X.y }, { x, y } }, NOW_TICK() end)
    P("ENTITY::GET_ENTITY_SPEED", "", function() local _, _, on = place(); return if on then 2 else 0 end)
    local memory, run_before = PROMPT_MEMORY, GRAB_RUN; DOOR_FLAGS, DOOR_SORT = 1, 1
    GRAB_RUN = function(at, a, ...) if at == 0x686700 then now = R and door_of(a) end; return if run_before then run_before(at, a, ...) else nil end
    PROMPT_MEMORY = function(a, size) if a == 0x660000034 then local b = buffer.create(size); buffer.writeu32(b, 0, if now then now.flags else 1); return b end; if a == 0x66100009C or a == 0x662000050 or a == 0x66200100D then local b = buffer.create(size); if size == 8 then buffer.writeu32(b, 0, 0x62001000); buffer.writeu32(b, 4, 6) elseif size == 1 then buffer.writeu8(b, 0, 1) else buffer.writeu32(b, 0, 7) end; return b end; return memory(a, size) end
    -- x, y: where your partner stands at the order; open: what is different about the doors, by number in the file
    local function real(name, x, y, o, doors) R = load(name); for i, how in doors do for k, v in how do R.doors[i][k] = v end end; o.x, o.y, o.mx, o.my, o.locked = x, y, o.mx or x - 1.5, o.my or y, false; store_with(o); MOD_MENU("locked_stops", true) end
    local function steps() return select(2, string.gsub(list(), "walk", "")) end

    -- 2F690B6F. 1 the shop's door, 2 and 5 the back doors, 3 takes the snap gun, 4 explosives, 6 the window of the counter. 1 January, 13:36
    local SHOP = { [1] = { locked = false, open = 1 } }
    real("2F690B6F", -620.42, 1635.28, { panel = 0, tape = 2 }, SHOP); order(300); check(X.panel == 1 and steps() <= 3, "real store: the alarm in the room they are in, as at 13:36:07: " .. list())
    real("2F690B6F", -620.42, 1635.28, { panel = 1, tape = 0 }, { [1] = { locked = false, open = 1 }, [2] = { open = 1 }, [3] = { locked = false, open = 1 } }); order(1500); check(X.tape == 2, "real store: with the back door and the door for the snap gun open, round the building to the tape: " .. list()); check(has("as far as seen: by a closed door") or has("as far as seen: nothing between"), "and the log says which way out it found")
    real("2F690B6F", -621.49, 1636.86, { panel = 1, tape = 0 }, SHOP); order(900); check(X.tape == 0 and steps() == 0 and has("secure: dropped"), "real store: the tape behind the snap gun door, seen through the window of the counter: not a step, as at 13:36:18 it was: " .. list())
    check(has("The tape is behind a locked door. Have it unlocked first") and has("shuts it in, snap gun"), "and the message is about the lock they can pick, not the door for explosives next to it")
    real("2F690B6F", -621.49, 1636.86, { panel = 1, tape = 0 }, SHOP); go(900); order(120); check(X.tape == 0 and steps() == 0 and has("secure: dropped"), "the same, looked at beforehand: " .. list())
    -- 13:57:50 with 1.12.114, from outside the back doors, which stood open, and for each way the guards can stand there. The clerk stands
    -- right in front of the window of the counter
    for n, guards in STORES["2F690B6F"].guards do
      for _, clerk in { false, STORES["2F690B6F"].clerk } do
      local people = { [SHOPPER] = clerk or nil, [GUARD] = guards[1] }
      real("2F690B6F", -627.38, 1642.50, { panel = 1, tape = 0, mx = -625.07, my = 1642.27, people = people }, { [2] = { open = 0.9 }, [5] = { open = 0.9 } }); order(900)
      local said = {}; for _, s in log do if string.find(s, "secure:", 1, true) then table.insert(said, string.sub(s, 1, 170)) end end
      check(X.tape == 0 and steps() == 0 and has("secure: dropped") and not has("not shut in") and not has("about to shoot") and not string.find(list(), "sent", 1, true) and not string.find(list(), "clerk cleared", 1, true), "real store, guards " .. n .. ": the tape from behind, " .. (if clerk then "the clerk at the window" else "no clerk") .. ": shut in, not a step, no guard: " .. list() .. " | " .. table.concat(said, " | "))
      end
      -- 13:36:18, from the shop, with everyone in their place
      real("2F690B6F", -621.49, 1636.86, { panel = 1, tape = 0, mx = -619.82, my = 1634.36, people = { [SHOPPER] = STORES["2F690B6F"].clerk, [GUARD] = guards[1] } }, SHOP); order(900)
      check(X.tape == 0 and steps() == 0 and has("secure: dropped") and has("shuts it in, snap gun") and has("a wall below it") and not has("not shut in") and not has("about to shoot") and not string.find(list(), "sent", 1, true) and not string.find(list(), "clerk cleared", 1, true), "real store, guards " .. n .. ": the tape from the shop, with the clerk and the guard there, nobody sent off: " .. list())
    end
    -- 1 January, 14:12: nobody who works there is sent off. The door for the snap gun is open now; the clerk is at their place, or in that doorway
    for _, spot in { "place", "doorway" } do
      local open = { [1] = { locked = false, open = 1 }, [3] = { locked = false, open = 1 } }; local c = load("2F690B6F").doors[3]
      local clerk = if spot == "place" then STORES["2F690B6F"].clerk else { c.mx, c.my }
      real("2F690B6F", -625.74, 1642.62, { panel = 1, tape = 0, mx = -624.94, my = 1642.10, people = { [SHOPPER] = clerk } }, open); order(900)
      check(X.tape == 2 and not string.find(list(), "sent", 1, true) and not string.find(list(), "clerk cleared", 1, true) and X.shop_deaf == nil and not W.flag[67], "real store, the clerk " .. (if spot == "place" then "at the window" else "in the doorway") .. ": stays there, your partner walks through them to the tape, and walks around people again after it: " .. list())
    end
    -- 63881D62, the alarm with a clear way to it, 1 January, 15:06:24: the guards had been shot down 70 seconds before and lay where they fell. The
    -- game had gone back to "not incapacitated" for one of them, and your partner went for that one first. For each place one lay at
    for n, lay in STORES["63881D62"].guards[1] do
      for _, how in { "floor", "out cold", "feet" } do
        OUT_COLD = if how == "out cold" then { [GUARD] = true } else nil
        real("63881D62", -308.08, 2307.09, { panel = 0, tape = 1, mx = -316.06, my = 2307.92, people = { [GUARD] = lay, [SHOPPER] = STORES["63881D62"].clerk }, hands = if how == "floor" then { [GUARD] = "floor" } else nil }, { [1] = { locked = false, open = 1 }, [2] = { open = 0 }, [3] = { open = 0 } }); order(900)
        if how ~= "feet" then check(X.panel == 1 and not has("about to shoot") and not string.find(list(), "draw", 1, true), "real store, a guard on the floor at place " .. n .. ", " .. how .. ": left alone, straight to the alarm: " .. list())
        elseif n == 1 then check(has("about to shoot"), "and one on their feet there is still a guard: " .. list()) end
      end
    end
    OUT_COLD = nil
    R = nil; for name, o in T do N[name] = o or nil end; PROMPT_MEMORY, GRAB_RUN, DOOR_FLAGS, DOOR_SORT = memory, run_before, nil, nil
  end)()
  store_with(); order(0); local at_door; for _ = 1, 600 do go(1); if at_door == nil and string.find(list(), "snapgun", 1, true) then at_door = NOW_TICK() end; if string.find(list(), "unlock", 1, true) then break end end; local took = (NOW_TICK() - at_door) / 30; check(took > 4.8 and took < 6.2, "until the prompt is done: " .. took)
  store_with({ stubborn = true }); order(900); check(string.find(list(), "unlock clear flags open straight walk", 1, true) ~= nil and X.panel == 1, "the store doesn't unlock it: the door itself: " .. list())
  store_with({ stubborn = true, bolted = true }); order(1500); check(has("stays locked") and has("They can't get to the security here") and X.panel == 0, "a door that stays shut: they give up, no endless tries: " .. list())
  store_with({ refuses = true }); order(900); check(string.find(list(), "snapgun clear clip8BC85AA7 unlock", 1, true) ~= nil and string.find(list(), "clip64878D8A alarm", 1, true) ~= nil and string.find(list(), "clip4297EC12 tape", 1, true) ~= nil and X.tape == 2, "the game refuses its animations: the clips alone: " .. list())
  store_with({ locked = false, gun = 0xA001 }); order(600); check(string.sub(list(), 1, 4) == "away" and not string.find(list(), "draw", 1, true) and X.panel == 1, "a gun in their hands goes away, no locked door: straight there: " .. list())
  store_with({ locked = false }); order(20); X.gun = 0xA001; go(6); check(X.gun == nil, "and again when the game gives them one")
  store_with({ guard = 7 }); order(1200); check(string.find(list(), "unlock clear open straight clear draw aim shoot wound clear straight", 1, true) ~= nil and X.panel == 1 and X.tape == 2 and X.safe == false and X.gun == nil, "a guard behind the door: one shot in the leg once it is open, then on with it: " .. list()); check(select(2, string.gsub(list(), "shoot", "")) == 1 and select(2, string.gsub(list(), "draw", "")) == 1, "once")
  store_with({ guard = 7, group = "CIVMALE" }); order(1200); check(not string.find(list(), "draw", 1, true) and X.panel == 1, "someone who works there: left alone")
  store_with({ guard = 7, group = "COP", armed = true }); order(1200); check(not string.find(list(), "draw", 1, true), "the police: not their business")
  store_with({ shopper = true, locked = false }); order(600); check(not string.find(list(), "draw", 1, true) and X.panel == 1, "a customer: left alone")
  store_with({ guard = 7 }); order(0); for _ = 1, 900 do go(1); if string.find(list(), "aim", 1, true) then break end end; check(not X.safe, "while they aim"); menu(true); check(ROB_ROW() == "LEAVE THE SECURITY", "the row to stop"); r3(); check(X.safe == false and has("you told them to stop"), "stopped: the guard is as before")
  store_with({ dud = true, tape = false }); order(900); check(has("alarm panel left out: it doesn't go off") and select(2, string.gsub(list(), "alarm", "")) == 2, "a panel that stays on: twice, then left: " .. list())
  store_with({ tape = false }); order(900); check(has("The cameras here have no recorder"), "cameras without a recorder: said so")
  store_with({ panel = 1, tape = 2 }); menu(true); check(ROB_ROW() == nil and has("no alarm, recorder or guard here"), "nothing left: no row"); menu(false)
  store_with({ stuck = true }); order(2400); check(has("they didn't get to that door") and has("secure: over"), "they don't get anywhere: over: " .. list())
  store_with({ locked = false, shut = true }); order(900); check(list() == "walk4 open straight walk8 clear press alarm walk8 clear pull tape clear", "a door that is only closed: opened, through it, on with it: " .. list())
  store_with({ relock = true }); order(900); check(has("still shut, open 0.00, and locked again") and X.panel == 1 and not has("not through the door"), "locked again right after: unlocked and pushed once more, no waiting before it: " .. list())
  store_with(); local words, most, shown = {}, 0, SHOWN; order(0); for _ = 1, 900 do DRAWN = {}; go(1); local n = 0; for _, d in DRAWN do if d[1] == "text" then n += 1; if d[2] ~= words[#words] then table.insert(words, d[2]) end end end; most = math.max(most, n) end
  check(table.concat(words, " | ") == "ALARM OFF | CAMERA FOOTAGE GONE" and most == 1, "on the screen: only when the alarm is off and when the tape is out, small: " .. table.concat(words, " | ")); DRAWN = {}; go(200); check(#DRAWN == 0, "and gone after a moment")
  store_with(); go(600); local before = #log; order(900); local ahead, used = false, false; for i = before + 1, #log do ahead = ahead or string.find(log[i], "scout: site", 1, true) ~= nil and string.find(log[i], "the camera recorder", 1, true) ~= nil; used = used or ahead and string.find(log[i], "the shortest of", 1, true) ~= nil end
  check(ahead and used and X.panel == 1 and X.tape == 2 and X.paths == 0, "while they are at the alarm the way to the recorder is looked for, and used: " .. list())
  store_with(); go(600); X.y = 3; go(600); order(1500); check(has("nearer now") and has("what is known is from outside") and X.panel == 1 and X.tape == 2, "through the door: ways found from outside are not used any more: " .. list())
  store_with({ y = 3, locked = false }); go(600); X.y = -3; go(400); X.y = 3; go(400); check(has("scout: site") and X.paths == 0, "walking back and forth between the two"); order(20); check(not has("nothing known yet"), "what was known of each is still known")
  store_with({ guard = 7, wait = true }); order(1200); check(X.panel == 1 and X.tape == 2 and has("they stand in the open door") and not has("after 5.1 seconds"), "they stand still in the open door after a guard: sent on, no five seconds: " .. list())
  store_with({ locked = false, shut = true, jam = true }); order(2400); check(has("not through the door") and has("secure: over") and X.panel == 0, "one that doesn't open: twice, then over")
  store_with({ locked = false }); order(40); X.shut = true; go(1200); check(X.panel == 1 and string.find(list(), "open straight", 1, true), "a door that closes before them: that door is next: " .. list())
  store_with({ locked = false, low = true }); order(900); check(X.panel == 1 and has("it hangs 0.0 m over the floor"), "a panel with its place on the floor: " .. list())
  store_with(); order(20); X.me = 80; go(10); check(has("you walked away") and X.deaf == false, "you leave: over")
  store_with(); order(20); MOD_MENU("secure", false); go(5); check(has("switched off") and X.deaf == false and X.paths ~= 1, "switched off: over")
  store_with({ guard = 7 }); order(0); for _ = 1, 900 do go(1); if string.find(list(), "aim", 1, true) then break end end; W.broken = "PED::IS_PED_SHOOTING"; go(100); check(has("secure turned off") and X.safe == false and X.deaf == false, "a game function fails: off, and the guard is as before")
  store_with(); MOD_MENU("debug", true); DRAWN = {}; order(60); MOD_DRAW(); local text = ""; for _, d in DRAWN do text ..= " " .. tostring(type(d) == "table" and (d.text or d[1]) or d) end; check(has("secure: ordered") and #DRAWN > 10, "the debug view draws"); MOD_MENU("debug", false)
  store_with({ up = 4, locked = false }); order(900); check(X.panel == 0 and has("the game knows no way to it") and not string.find(list(), "press", 1, true) and has("secure: over"), "another floor and no way up: left alone: " .. list())
  store_with({ locked = false, solid = true, behind = true }); order(900); check(X.panel == 1 and X.x < 8.1, "the panel is in its own way: still in sight")
  store_with({ locked = false, nofloor = true }); order(900); check(X.panel == 1 and has("0 places on the floor"), "the floor can't be measured: the spot below it")
  store_with({ locked = false, up = 4, stairs = true }); order(900); check(X.panel == 1 and X.tape == 2 and has("with it in sight"), "with stairs: up there: " .. list())
  store_with({ up = 4, stairs = true }); order(1500); check(string.find(list(), "snapgun unlock", 1, true) ~= nil and X.panel == 1 and X.tape == 2, "up there behind a locked door: the door first: " .. list())
  store_with({ locked = false, behind = true }); order(900); check(X.panel == 1 and X.tape == 2 and X.x < 8.1 and has("with it in sight"), "a way to the other side of the wall: never that: " .. X.x)
  store_with({ locked = false, me = 3 }); X.nowhere = NOW_TICK() + 100; order(900); check(has("a step towards you, then once more") and X.panel == 1 and X.tape == 2, "no way from where they stand: a step towards you, then again: " .. list())
  store_with({ up = 4, stairs = true, locked = false, low = true, well = true }); order(900); check(X.panel == 1 and has("it hangs 0.0 m over the floor"), "a panel next to stairs down: its own floor, not the stairs': " .. list())
  store_with({ locked = false, first_no = true }); order(1200); check(has("nothing seen of way 0") and has("way 1") and not string.find(list(), "clip", 1, true) and X.tape == 2, "the interaction as it is ends at once: with the flag of the doors: " .. list())
  store_with({ locked = false, unseen = true, tool = true, holds = true }); order(1200); check(has("something in their hands true") and not string.find(list(), "clip", 1, true) and X.tape == 2, "no clip known, but tools in their hands: that is it: " .. list())
  store_with({ locked = false, y = 3 }); order(1200); check(string.find(list(), "tape.*alarm") ~= nil and X.panel == 1 and X.tape == 2, "the recorder is nearer: that first, then the alarm: " .. list())
  store_with({ locked = false, y = -3 }); order(1200); check(string.find(list(), "alarm.*tape") ~= nil and X.panel == 1 and X.tape == 2, "the alarm is nearer: that first, then the recorder: " .. list())
  store_with({ y = 3 }); order(1500); check(string.find(list(), "snapgun unlock.*alarm.*tape") ~= nil and has("the alarm panel is nearer now") and not has("the camera recorder is nearer now") and X.panel == 1 and X.tape == 2, "behind the door the alarm is nearer: that first after all, and no going back and forth: " .. list())
  store_with({ locked = false, y = 3, tape = 2 }); order(900); check(X.panel == 1 and not string.find(list(), "tape", 1, true), "the nearer one is done already: the other one: " .. list())
  store_with(); order(10); check(X.pace == 2 and X.rate == nil, "walking there as usual"); X.near_me = true; W.buttons.LT = true; go(3); W.buttons.RT = true; go(2); W.buttons.RT = nil; go(3); check(has("told to hurry") and X.pace == 3 and X.rate == 1.25, "L2 at them and R2: they hurry, also with the robbing switched off"); W.buttons.LT = nil; local at_door; for _ = 1, 600 do go(1); if at_door == nil and string.find(list(), "snapgun", 1, true) then at_door = NOW_TICK() end; if string.find(list(), "unlock", 1, true) then break end end; took = (NOW_TICK() - at_door) / 30; check(took > 4.8 and took < 6.2, "the lock takes as long as your prompt: " .. took); go(900); check(X.panel == 1 and X.tape == 2, "and the rest: " .. list())
  store_with({ prompt = 1e9 }); order(1500); check(X.locked and not string.find(list(), "unlock", 1, true) and not has("secure: over"), "the prompt isn't finished: the door stays locked, they wait: " .. list()); X.prompt = 0; go(900); check(X.panel == 1, "and when it is: on with it: " .. list())
  -- until 1.12.102 the prompt came back here for as long as the door was locked. He wants it to stop them (31 December)
  store_with({ leaves = true }); order(1500); check(X.locked and not string.find(list(), "unlock", 1, true) and has("secure: over") and has("you left the lock") and X.panel == 0, "you leave the prompt: the order is over, and the door stays locked: " .. list())
  check(select(2, string.gsub(list(), "snapgun", "")) == 1, "and they don't start on the lock again: " .. list())
  X.leaves = nil; order(900); check(X.panel == 1 and not X.locked, "ordered again and finished: on with it: " .. list())
  do
    local before = PROMPT_MEMORY; PROMPT_MEMORY = function(a, size) if a == 0x660000034 then local b = buffer.create(size); buffer.writeu32(b, 0, DOOR_FLAGS); return b end; if a == 0x66100009C or a == 0x662000050 or a == 0x66200100D then local b = buffer.create(size); if size == 8 then buffer.writeu32(b, 0, 0x62001000); buffer.writeu32(b, 4, 6) elseif size == 1 then buffer.writeu8(b, 0, DOOR_SORT) else buffer.writeu32(b, 0, 7) end; return b end; return before(a, size) end
    DOOR_FLAGS, DOOR_SORT = 0x1001, 17; store_with({ prompt = 1e9 }); order(1500); check(X.locked and not string.find(list(), "unlock", 1, true) and select(2, string.gsub(list(), "screwdriver", "")) == 1, "the screwdriver waits for you as well, however long: " .. list()); X.prompt = 0; go(900); check(X.panel == 1 and has("you finished the prompt"), "and when it is done: on with it")
    DOOR_FLAGS, DOOR_SORT = nil, nil; PROMPT_MEMORY = before
  end
  -- his decision of 1 January 2027: people leave only for the order to empty the tills. Until 1.12.115 they were sent out here, or put elsewhere
  store_with({ locked = false, shopper = true, shop_x = 7.6, y = 0 }); order(20); check(W.flag[67] == true, "on their way: not around people, but through them"); order(0); go(900); check(not string.find(list(), "sent", 1, true) and X.shop_x == 7.6 and X.shop_deaf == nil and W.flag[67] == false, "someone who stands at the panel stays there, and when you stop it they walk around people again: " .. list())
  store_with({ locked = false, shopper = true, shop_x = 7.6, y = 0 }); order(900); check(X.panel == 1 and X.tape == 2 and X.shop_x == 7.6 and X.shop_deaf == nil and X.back and W.flag[67] == false, "and both are done with them there, and all is as before: " .. list())
  store_with({ locked = false, shopper = true, shop_x = 7.6, stuck = true, x = 6 }); order(300); check(not string.find(list(), "put", 1, true) and not string.find(list(), "sent", 1, true) and X.shop_x == 7.6, "nor moved when your partner is stuck and nobody looks: " .. list())
  store_with({ locked = false }); W.flag[67] = true; order(900); check(X.tape == 2 and W.flag[67] == true, "set by the game before the order: left as it was")
  store_with({ guard = 7, no_shot = true }); order(1500); check(string.find(list(), "draw aim shoot shoot clear aim shoot shoot clear", 1, true) and has("no shot came") and not string.find(list(), "fight", 1, true) and not string.find(list(), "bullet", 1, true), "no shot comes: aimed again, never as in a fight, where the head could be hit: " .. list())
  store_with({ guard = 7, no_shot = 2 }); order(1800); check(not string.find(list(), "wound", 1, true) and not string.find(list(), "bullet", 1, true) and has("that guard is left alone") and X.safe == false and X.panel == 1, "still none: the guard stays on their feet, and no bullet out of nowhere: " .. list())
  store_with({ by_game = true }); order(900); check(not string.find(list(), "unlock", 1, true) and X.panel == 1 and X.tape == 2 and has("unlocked by the game"), "the game unlocks it with the prompt: nothing to add: " .. list())
  store_with({ refuses = true }); order(10); W.buttons.LT = true; go(3); W.buttons.RT = true; go(2); W.buttons.RT = nil; W.buttons.LT = nil; at_door = nil; for _ = 1, 600 do go(1); if at_door == nil and string.find(list(), "clip8BC85AA7", 1, true) then at_door = NOW_TICK() end; if string.find(list(), "unlock", 1, true) then break end end; took = (NOW_TICK() - at_door) / 30; check(took > 2.8 and took < 3.6, "without a prompt and in a hurry: three seconds: " .. took)
  store_with({ locked = false, unseen = true }); order(1200); check(not string.find(list(), "clip", 1, true) and X.panel == 1 and X.tape == 2, "it runs, but which clip isn't known: left alone until it is done: " .. list())
  store_with({ locked = false, unseen = true, anim = 3 }); order(1200); check(has("its task is over") and string.find(list(), "clip64878D8A alarm", 1, true) and string.find(list(), "clip4297EC12 tape", 1, true) and X.tape == 2, "the game's own shows nothing: the clip, and only then the alarm: " .. list())
  store_with({ locked = false, unseen = true, anim = 3, no_clip = true }); order(1200); check(has("the clip doesn't show either") and X.panel == 1 and X.tape == 2, "nothing shows at all: it still gets done")
  store_with({ locked = false, short = 5.5 }); order(1500); check(has("the way there ends") and has("a door first"), "a way that ends before it: said so, and a door is tried")
  store_with({ locked = false }); order(0); local off, went; for _ = 1, 900 do go(1); if X.panel == 1 and not off then off = NOW_TICK() end; if off and X.doing == nil and not went then went = NOW_TICK() end; if X.tape == 2 then break end end; check(went and went - off > 15, "they finish the animation they are in: " .. (went or 0) - (off or 0))
  store_with({ locked = false }); order(60); check(X.noguns == true, "no guns while they do this"); order(5); check(X.noguns == false, "stopped: guns again")
  store_with({ locked = false, shut = true }); go(600); check(has("scout: a way in found") and X.follows == nil and X.paths == 0, "the way in is looked for before the order, and nobody walks for it"); order(20); check(list() == "walk4", "and he goes there at once: " .. list()); go(900); check(X.panel == 1 and X.tape == 2, "to the end")
  store_with({ locked = false, nofloor = true }); go(200); check(not has("places to ask for") and not has("no way from here"), "the store isn't loaded yet: looked at again later"); X.nofloor = nil; go(200); check(has("places to ask for") and has("scout: a way in found"), "and then it is")
  -- the alarm right behind a door you opened yourself: straight to it, no detour to another closed door
  store_with({ locked = false, shut = true, two = true }); go(700); check(has("ways known, the shortest"), "two closed doors, ways to both"); X.shut, X.ratio = nil, 1; order(20); check(has("a door changed since") and (list() == "walk7" or list() == "walk8"), "you opened one and order at once: straight to the alarm: " .. list())
  store_with({ shut = true, two = true }); go(700); X.locked, X.shut, X.ratio = false, nil, 1; local had = X.id; go(500); check(X.id > had and has("scout: a door changed, looking again"), "asked again without a step, as a door was unlocked"); had = X.id; go(300); check(X.id == had, "once, not on and on"); order(20); check(has("the shortest of") and (list() == "walk7" or list() == "walk8"), "and that is used: " .. list())
  store_with({ locked = false, shut = true, two = true }); go(700); X.x = 7; go(700); order(20); check(not has("a door changed") and (sent[1] == "walk7" or sent[1] == "walk8"), "no door changed but they walked on, past them: straight to the alarm: " .. list())
  -- seen in game (1.12.105): the game says nothing for a second about the first place at the alarm, and they went to a locked door instead
  store_with({ x = 6.2, mute = "first" }); order(120); check(X.mute ~= "first" and (list() == "walk7" or list() == "walk8" or string.find(list(), "^walk[78] clear press")) and has("no answer yet"), "no answer about one place at the alarm: another place at it, not the locked door: " .. list())
  -- seen in game (1.12.112): the alarm 1.9 m away in the same room, a no about one place at it, and they ran out of the room to a door
  local function stays() return (string.find(list(), "walk6", 1, true) or string.find(list(), "walk5", 1, true) or string.find(list(), "walk4", 1, true)) == nil and has("going to the alarm panel") end
  store_with({ x = 6.2, refuse = "first" }); order(120); check(X.refuse ~= "first" and stays(), "a no about one place at the alarm, in the same room: another place at it, not a door: " .. list())
  store_with({ x = 6.2, refuse = "first" }); for _ = 1, 40 do if X.refuse == "first" then go(5) end end; go(45); order(120); check(has("the way in: 1 places without a way") and stays(), "the same, known from the look beforehand: " .. list())
  store_with({ x = 6.2, mute = "room" }); order(400); check(string.find(list(), "walk6", 1, true) or string.find(list(), "walk5", 1, true), "no answer about any of them: the door after all: " .. list()); check(has("no answer yet about") and not has("no way to it, but one"), "and the log doesn't call that no way")
  store_with({ locked = false, shut = true }); go(20); order(900); check(X.panel == 1 and X.tape == 2 and X.paths == 0, "ordered in the middle of it: fine too")
  store_with({ locked = false, shut = true }); go(600); check(has("ways known, the shortest") and X.paths == 0, "every place asked for, the shortest known"); local asked = X.id; go(200); check(X.id == asked, "and nothing more while they stay there"); X.x = -8; go(200); check(X.id > asked, "they walked on: asked again from there"); X.x = 0; MENU_PRESS("route_clear"); go(5); check(has("scout: cleared"), "cleared"); asked = X.id; go(240); check(X.id > asked, "and looked for again at once")
  for k in store do check(string.sub(k, 1, 4) ~= "way_", "nothing about a store is kept in the settings: " .. k) end
  store.way_ABCD1234_7_0 = "5 0 0"; start("keep settings"); check(store.way_ABCD1234_7_0 == nil and store.secure ~= nil, "what earlier versions kept is gone")
  N2("INTERIOR::GET_INTERIOR_FROM_ENTITY", "", function(h) return if h == GUARD and X.next_door then 9 else 5 end)
  store_with({ guard = 25 }); X.panel, X.tape, X.next_door = nil, nil, true; go(200); menu(true); check(ROB_ROW() == nil, "the guard of the shop next door isn't one of this store"); menu(false)
  store_with({ guard = 25 }); X.panel, X.tape = nil, nil; go(200); order(10); check(has("no panel or recorder, so the guard") and X.gun == nil, "no alarm and no recorder: the guard himself"); X.x = 14; go(200); check(string.find(list(), "draw aim shoot wound clear", 1, true) ~= nil and has("the guard is down") and X.safe == false and X.gun == nil and X.deaf == false, "one shot in the leg, and that is all: " .. list()); menu(true); check(ROB_ROW() == nil, "nobody left: no row"); menu(false)
  store_with({ guard = 25 }); X.panel, X.tape = nil, nil; go(10); 
  do -- the sign, a second and a half before the shot, the light, and those who give up
    local function hunt(o) store_with(o); X.panel, X.tape = nil, nil; go(20); X.x = 14; order(0); local sign; for _ = 1, 300 do go(1); if not sign and has("secure: about to shoot a guard") then sign = NOW_TICK() end; if X.fired_at then break end end; return X.drawn_at end
    local sign = hunt({ guard = 25 }); check(sign and X.fired_at and (X.fired_at - sign) / 30 > 1.15 and (X.fired_at - sign) / 30 < 1.4, "nobody has to begin: the bar first, as it is nearly full the order to fire, which takes them half a second: " .. tostring(sign and X.fired_at and (X.fired_at - sign) / 30))
    go(20); check(X.down and X.safe == false and has("a shot of their own after 0.2"), "down with the first shot"); go(30); check(has("1 guards down, 0 got away"), "and over")
    hunt({ guard = 25, yaw = 90 }); local rings, low = 0, 0; for _, d in DRAWN do if d[1] ~= "text" and d[1] ~= "hint" then rings += 1 end end; check(has("about to shoot a guard, behind you") and rings >= 80, "behind you: said so, and the bar is on the screen: " .. rings)
    do hunt({ guard = 25 }); store_with({ guard = 25 }); X.panel, X.tape = nil, nil; go(20); X.x = 14; menu(true); r3(); W.buttons.DPAD_RIGHT = nil; local frames, empty, at, first = 0, 0, nil, nil -- looked at from the very first frame, while the menu still closes
      for i = 1, 400 do DRAWN = {}; if i == 6 then GAME_MENU(false); W.fx = nil end; go(1); local n = 0; for _, d in DRAWN do if d[1] == "shape" or d[1] == "circle" then n += 1 end end; if n >= 70 then frames += 1; at = at or true; first = first or n elseif at and not X.down then empty += 1 end; if X.down then break end end
      check(frames > 25 and empty == 0, "the bar is there in every frame until the shot, it doesn't blink: " .. frames .. ", without it: " .. empty)
      check(first ~= nil and first <= 80, "the bar starts empty: " .. tostring(first)) end
    do local function bar() DRAWN = {}; MOD_DRAW(); local pink, x, y = 0, 0, 0; for _, d in DRAWN do if d[1] == "circle" then x += d[2] + d[4] / 2; y += d[3] + d[5] / 2; pink += 1 end end; return pink, x / pink, y / pink end
      store_with({ guard = 25, not_aiming = true }); X.panel, X.tape = nil, nil; go(20); X.x = 14; order(0); for _ = 1, 300 do go(1); if has("about to shoot a guard") then break end end; go(36); check(not X.fired_at and has("told once more"), "they don't aim yet: no shot, told once more: " .. list()); X.not_aiming = nil; go(6); check(X.fired_at ~= nil and has("aiming already: true"), "and as soon as they do: the shot") end
    store_with({ guard = 25, blocked_los = true }); X.panel, X.tape = nil, nil; go(20); X.x = 14; order(0); go(120); check(not X.down and not X.fired_at and not X.shielded and string.find(list(), "fight", 1, true) == nil and has("no clear line of sight") and has("steps to a place with a clear line of sight"), "blocked line of sight: a few steps to a place where it is clear, never as in a fight: " .. list()); X.blocked_los = nil; go(150); check(X.down and X.safe == false, "and once the line is clear, the shot: " .. list())
    hunt({ guard = 25, blocked_los = true, clears = true }); go(20); local steps = 0; for _, l in log do if string.find(l, "steps to a place with a clear line of sight", 1, true) then steps += 1 end end; check(X.down and X.aimed == "knee" and steps == 1 and has("line free: true") and string.find(list(), "fight", 1, true) == nil, "the line is clear on the way there: one step, then this guard at the knee: " .. steps .. ", " .. list())
    hunt({ guard = 25, blocked_los = true }); go(900); check(not X.fired_at and not X.down and has("still no clear line of sight") and has("that guard again later") and has("that guard is left alone") and has("secure: over") and string.find(list(), "fight", 1, true) == nil, "it never gets clear: a few places, once more later, and no shot")
    hunt({ guard = 25, blocked_los = true, clears = true, narrow = true }); go(20); check(X.down and has("steps to a place with a clear line of sight, 1.0 m away"), "towards the guard first")
    hunt({ guard = 25 }); check(X.aimed == "knee", "the shot goes at a knee, not at the body: " .. tostring(X.aimed)); go(20); check(has("at the left knee") and has("seen to hit: true"), "and the log says where, and if it hit")
    -- you can shoot the guard your partner is busy with (he couldn't, for 9 seconds)
    check(X.down and not X.nobody and X.safe == false, "you can hurt the guard the whole time"); check(not X.shielded, "and so can your partner: no protection at all")
    -- shot at places that aren't vital, until they go down by it (his decision)
    hunt({ guard = 25, need = 3 }); local first = NOW_TICK(); for _ = 1, 150 do go(1); if X.down then break end end; local took = (NOW_TICK() - first) / 30; go(6); check(X.down and X.orders == 3 and X.aimed == "knee" and took < 2.6 and has("hit 1 in that guard") and has("hit 3 in that guard, at the left knee: health 110, last hit in part 55120, down: true, dead: false") and has("after 3 hits"), "three bullets it takes: three in the knee, one after another: " .. tostring(X.orders) .. " in " .. took .. " seconds"); go(40); check(has("1 guards down, 0 got away"), "and then it is over")
    hunt({ guard = 25, need = 99 }); go(1200); check(not X.down and X.orders == 20 and has("still on their feet after 10 hits") and has("that guard is left alone") and has("secure: over") and X.safe == false, "never goes down: ten hits, later ten more, then over: " .. tostring(X.orders))
    -- his decision, 30 December: "just down a guard surrendering". These expected no shot before; now that holds for one who runs
    hunt({ guard = 25, need = 99 }); for _ = 1, 60 do go(1); if X.landed then break end end; X.runs = true; go(150); check(X.landed == 1 and X.orders == 1 and has("that guard runs or is cuffed, no shot") and has("secure: over"), "runs after the first hit: no second one: " .. tostring(X.orders))
    hunt({ guard = 25, need = 3 }); for _ = 1, 60 do go(1); if X.landed then break end end; X.quits = true; go(150); check(X.down and X.orders == 3 and has("1 guards down, 0 got away"), "gives up after the first hit: shot until they are down: " .. tostring(X.orders))
    store_with({ guard = 25 }); X.panel, X.tape = nil, nil; go(20); X.x = 14; order(0); for _ = 1, 300 do go(1); if has("secure: about to shoot a guard") then break end end; go(6); X.down = true; go(120)
    check(not X.fired_at and X.safe == false and has("that guard went down before your partner put them down, dead: false, hit by a bullet of theirs: false") and has("secure: over"), "you take down the guard your partner is about to shoot: no shot at someone on the floor, and on: " .. list())
    check(has("1 guards down, 0 got away") and not has("No guard to take out here"), "and that one is counted as down")
    store_with({ guard = 25, not_aiming = true }); X.panel, X.tape = nil, nil; go(20); X.x = 14; order(0); for _ = 1, 300 do go(1); if has("about to shoot a guard") then break end end; go(60); check(has("still not aimed at that guard after 1."), "they don't turn to the guard: the log says what they are doing")
    check(not X.fired_at, "no aim after 1.8 seconds: no shot"); go(40); check(not X.fired_at and has("aiming anew"), "aimed at anew, still no shot"); X.not_aiming = nil; go(60); check(X.fired_at and X.down and not has("aiming already: false"), "and as soon as they aim, the shot, and that guard goes down")
    hunt({ guard = 25, not_aiming = true }); go(700); check(not X.fired_at and not X.down and has("enough for now") and has("that guard again later") and has("that guard is left alone") and has("secure: over") and not has("turned off:"), "they never get to aim: no shot at all, that guard later once more, then left alone, and the order ends")
    -- only a shot that hits puts a guard down (he saw one go down from a shot at a table)
    hunt({ guard = 25, misses = 1 }); go(24); check(not X.down and not X.safe and has("shot 1 missed that guard") and has("seen to hit: false"), "a shot that hits a table: the guard stays on their feet"); go(80); check(X.down and X.orders == 2 and X.aimed == "foot" and has("a bullet of theirs hit that guard"), "and is aimed at again, now at a foot, and goes down when that hits: " .. tostring(X.orders) .. ", " .. tostring(X.aimed))
    hunt({ guard = 25, misses = 99 }); go(900); check(not X.down and X.safe == false and has("shot 4 missed that guard") and has("that guard again later") and has("that guard is left alone") and X.orders == 8, "nothing hits: four shots, later four more, then left alone, on their feet and as before: " .. tostring(X.orders))
    hunt({ guard = 25, misses = 99, you_shoot = true }); go(40); check(not X.down and has("shot 1 missed that guard"), "your bullets in that guard don't count as theirs")
    hunt({ guard = 25, misses = 1 }); go(24); X.quits = true; go(100); check(X.down and X.orders == 2 and has("1 guards down, 0 got away"), "a guard who gives up after a miss is shot at again and goes down: " .. tostring(X.orders))
    store_with({ guard = 25, no_draw = 2 }); X.panel, X.tape = nil, nil; go(20); X.x = 14; order(0); for _ = 1, 300 do go(1); if has("secure: about to shoot a guard") then break end end; go(66); X.gun = 0xA001; go(60); check(has("1.6 seconds since the turn order") and has("gun out: false, told to aim: false, their tasks") and X.down and not has("turned off:"), "the gun comes out late: the log says which way they face once the turn order is over")
    hunt({ guard = 25, shelf = true, behind = true }); check(X.shelf_at and X.fired_at and X.x - X.shelf_at[1] >= 0.4 and has("the game says clear: true, something in the way 3.0 m") and has("steps to a place with a clear line of sight"), "the game says clear, but something is in the way: a step first, and it goes on until the ray is free too: " .. tostring(X.shelf_at and X.x - X.shelf_at[1])); go(20); check(X.down and has("the mod's own ray finds nothing in the way"), "and from there the shot")
    store_with({ guard = 25, shelf = "long", behind = true }); X.panel, X.tape = nil, nil; go(20); X.x = 14; order(0); local went = 0; for _ = 1, 300 do go(1); if has("still no clear line of sight") then break end; went = math.max(went, X.x) end; check(has("still no clear line of sight") and not X.fired_at and went < 14.2, "no place near that has a clear line: not at once straight up to that guard, no shot: " .. went)
    for _ = 1, 600 do go(1); if X.fired_at then break end end; check(has("that guard again later") and X.fired_at and X.x >= 19.5 and X.x < 21.5, "later once more: only as far as it takes to see them, and the shot from there: " .. X.x)
    hunt({ guard = 25, blocked_los = true, clears = true, misses = 1 }); go(200); check(has("steps to a place with a clear line of sight") and has("shot 1 missed that guard") and X.down, "a miss after such a step counts as one too")
    local function bar_at(line) for _, l in log do local n = string.match(l, line .. ".*bar (%d+)%%"); if n then return tonumber(n) end end; return -1 end
    hunt({ guard = 25 }); go(20); check(bar_at("a shot of their own") >= 85 and bar_at("that shot:") >= 99, "the bar is full as the shot falls: " .. bar_at("a shot of their own") .. " and " .. bar_at("that shot:"))
    hunt({ guard = 25, back = true }); go(40); check(X.fired_at and X.shot_back == false and X.down and has("told once more"), "their back is turned while the game says they aim: aimed again, and no shot before they face that guard")
    -- as seen in game: only the turn order turns them, 60 degrees a second, and clearing their tasks stops that
    local turned_away
    local function turner(o, begins, aside, stiff)
      local off, from, was_f = begins, nil, {}; turned_away = false
      local function now_off() if from and not stiff then return math.max(0, off - math.clamp((NOW_TICK() - from) / 30 - 0.2, 0, 1.3) * 60) end; return off end
      local function swap(name, f) local old = N[name][2]; was_f[name] = old; N[name][2] = function(...) f(...); return old(...) end end
      swap("TASK::TASK_TURN_PED_TO_FACE_COORD", function() off = now_off(); from = NOW_TICK() end)
      swap("TASK::CLEAR_PED_TASKS", function(h) if h == PA then off = now_off(); from = nil end end)
      swap("TASK::TASK_FOLLOW_NAV_MESH_TO_COORD", function(p) if p == PA and aside and not turned_away and has("stands in the line of the shot") then turned_away = true; off = aside; from = nil elseif p == PA then off = now_off(); from = NOW_TICK() end end) -- a step turns them too
      was_f["ENTITY::GET_ENTITY_HEADING"] = N["ENTITY::GET_ENTITY_HEADING"][2]; N["ENTITY::GET_ENTITY_HEADING"][2] = function() return -math.pi / 2 + math.rad(now_off()) end
      hunt(o); local at_shot = now_off(); go(20)
      for name, f in was_f do N[name][2] = f end
      return at_shot
    end
    do -- as in the game: 95 degrees a second after 0.4 seconds, for as long as the order says; an aim order from the side stops it, and no turn order helps after that
      local off, from, ms, stuck, old = 178, nil, 0, false, {}
      local function now_off() if from then return math.max(0, off - math.max(0, math.min((NOW_TICK() - from) / 30, ms / 1000) - 0.4) * 95) end; return off end
      local function swap(name, f) local was = N[name][2]; old[name] = was; N[name][2] = function(...) f(...); return was(...) end end
      swap("TASK::TASK_TURN_PED_TO_FACE_COORD", function(_, _, long) if not stuck then off = now_off(); from, ms = NOW_TICK(), long end end)
      swap("TASK::TASK_FOLLOW_NAV_MESH_TO_COORD", function(p) if p == PA and not stuck then off = now_off(); from, ms = NOW_TICK(), 3000 end end)
      swap("TASK::CLEAR_PED_TASKS", function(h) if h == PA then off = now_off(); from = nil end end)
      swap("TASK::TASK_SHOOT_WITH_WEAPON", function(_, b) off = now_off(); from = nil; if buffer.readu32(b, 0) == 0 and off >= 60 then stuck = true end end)
      old["ENTITY::GET_ENTITY_HEADING"] = N["ENTITY::GET_ENTITY_HEADING"][2]; N["ENTITY::GET_ENTITY_HEADING"][2] = function() return -math.pi / 2 + math.rad(now_off()) end
      hunt({ guard = 25 }); local at = now_off(); go(20)
      for name, f in old do N[name][2] = f end
      check(not stuck and at < 60 and X.down and has("the turn goes on first") and not has("still not aimed at that guard"), string.format("their back to the guard when the gun comes out: the turn isn't stopped by the aim: %.0f degrees off at the shot, stopped: %s", at, tostring(stuck)))
    end
    for _, how in { "far", "close" } do -- as in the game, 19:36 with 1.12.76: the turn order does nothing at all, an aim order from the side doesn't either; a walk turns them, 120 degrees a second after 0.5
      local off, from, old, begun = 123, nil, {}, nil
      local function now_off() if from then return math.max(0, off - math.max(0, (NOW_TICK() - from) / 30 - 0.5) * 120) end; return off end
      local function swap(name, f) local was = N[name][2]; old[name] = was; N[name][2] = function(...) f(...); return was(...) end end
      swap("TASK::TASK_FOLLOW_NAV_MESH_TO_COORD", function(p) if p == PA then off = now_off(); from = NOW_TICK() end end)
      swap("TASK::CLEAR_PED_TASKS", function(h) if h == PA then off = now_off(); from = nil end end)
      swap("TASK::TASK_SHOOT_WITH_WEAPON", function() off = now_off(); from = nil end)
      old["ENTITY::GET_ENTITY_HEADING"] = N["ENTITY::GET_ENTITY_HEADING"][2]; N["ENTITY::GET_ENTITY_HEADING"][2] = function() return -math.pi / 2 + math.rad(now_off()) end
      hunt({ guard = if how == "far" then 25 else 17, behind = true }); local at, x = now_off(), X.x; go(20)
      for name, f in old do N[name][2] = f end
      check(at < 60 and X.down and x > 14.2 and x < 16 and has("a step of 1.2 m towards them to turn") and not has("still not aimed at that guard"), string.format("the turn order does nothing: a step towards the guard turns them, %s: %.0f degrees off at the shot, %.1f m walked", how, at, x - 14))
    end
    local at = turner({ guard = 25, shopper = true, later = true, shop_x = 20, behind = true }, 0, 96); check(turned_away and has("steps to a place with a free line") and at < 60 and X.down and has("aiming already: true") and not has("aiming already: false"), string.format("after a step aside they turn to that guard before they shoot: %.0f degrees off at the shot", at))
    at = turner({ guard = 25 }, 130); check(at < 60 and X.down and not has("aiming already: false"), string.format("turned away at first: a turn isn't stopped halfway: %.0f degrees off at the shot", at))
    at = turner({ guard = 25, shopper = true, later = true, shop_x = 20, behind = true }, 0, 40); check(turned_away and X.down and not has("turning first"), "40 degrees off after a step aside: they aim at once, as before")
    turner({ guard = 25, shopper = true, later = true, shop_x = 20, behind = true }, 0, 96, true); check(not X.fired_at and has("turned for 1.") and has("no aim after") and not has("turned off:"), "they don't turn at all: not waited for longer than a step can take to begin (1.5 seconds in game), and no shot from there")
    hunt({ guard = 25, armed2 = true, shopper = true, two = true, shop_x = 1 }); check(X.fired_at and has("a guard with a gun out stands further off") and not has("turned off"), "the nearest guard comes first, also before one with a gun out")
    hunt({ guard = 25 }); go(20); check(X.glows == nil, "no glow while its switch is off")
    store_with({ guard = 25 }); MOD_MENU("glow", true); X.panel, X.tape = nil, nil; go(20); X.x = 14; order(0); for _ = 1, 300 do go(1); if has("secure: about to shoot a guard") then break end end; go(5); check(X.glow == true and X.glows > 3 and not X.fired_at, "the guard they are about to shoot glows, before the shot"); go(90); check(X.down and X.glow == false, "and no longer once he is down")
    store_with({ guard = 25 }); MOD_MENU("glow", true); X.panel, X.tape = nil, nil; go(20); X.x = 14; order(0); for _ = 1, 300 do go(1); if has("secure: about to shoot a guard") then break end end; go(5); order(5); check(X.glow == false and not X.down, "told to stop: the glow goes too"); MOD_MENU("glow", false)
    hunt({ guard = 25, yaw = 0 }); check(has("about to shoot a guard, on your right"), "you look north, that guard is east: the bar is on your right"); hunt({ guard = 25, yaw = 180 }); check(has("about to shoot a guard, on your left"), "you look south: on your left")
    local function room_of(o) store_with(o); MOD_MENU("glow", true); X.panel, X.tape = nil, nil; go(20); X.x = 14; order(0); for _ = 1, 300 do go(1); if has("secure: about to shoot a guard") then break end end; go(5) end
    room_of({ guard = 25, shopper = true, two = true, shop_x = 1 }); go(300); local shot = 0; for _, l in log do if string.find(l, "secure: guard shot", 1, true) then shot += 1 end end; check(X.down and shot == 1 and has("1 guards down") and has("1 left for you"), "two guards: one is for your partner, one for you: " .. shot); menu(true); check(ROB_ROW() == nil, "and asked again the other one is still yours"); menu(false)
    room_of({ guard = 25, shopper = true, two = true, shop_x = 29, third = -5 }); check(X.lit and X.lit[GUARD] and X.lit[SHOPPER] and not X.lit[THIRD] and not X.fired_at, "three guards: the two your partner chose glow, the third is yours"); order(5); check(X.lit and X.lit[GUARD] == false and X.lit[SHOPPER] == false, "told to stop: both glows go")
    room_of({ guard = 25, shopper = true, two = true, shop_x = 28, third = 5 }); check(X.lit and X.lit[GUARD] and X.lit[SHOPPER] and not X.lit[THIRD] and has("at most 3.0 m from each other"), "two guards 3 m from each other and one alone, who is nearer: your partner takes the two"); order(5)
    room_of({ guard = 25, shopper = true, two = true, shop_x = 30.1, third = 10 }); check(X.lit and X.lit[GUARD] and X.lit[SHOPPER] and not X.lit[THIRD] and has("at most 5.1 m from each other"), "two guards 5.1 m from each other and one alone right next to your partner: the two all the same"); order(5)
    room_of({ guard = 16, shopper = true, two = true, shop_x = 35.5, third = 26 }); check(X.lit and X.lit[GUARD] and X.lit[THIRD] and not X.lit[SHOPPER], "two groups about as close together: the one nearer to your partner"); order(5)
    room_of({ guard = 25, shopper = true, two = true, shop_x = 2, third = 37 }); check(X.lit and X.lit[GUARD] and X.lit[THIRD] and not X.lit[SHOPPER] and has("at most 12.0 m from each other"), "three guards far apart: the nearest, then the one with the shortest way from him"); order(5)
    hunt({ guard = 25, shopper = true, later = true, shop_x = 20, narrow = true }); go(30); check(has("no place with a free line: 80 looked at") and has("track: 0.0 P0.0,0.0,") and has("G1*!:11.0,0.5") and has("C2:6.0,0.0") and has("track high: 0.0,0.0"), "the log says why there is no free place, and where everyone and the walls were")
    store_with({ guard = 25, other_room = true }); X.panel, X.tape = nil, nil; X.x = 14; go(200); menu(true); check(ROB_ROW() == nil, "a guard in another room of the store: not for this order"); menu(false)
    hunt({ guard = 25, shopper = true, shop_x = 17, behind = true }); check(X.fired_at and X.x > 16.7 and X.x < 20 and has("walks on, 11.0 m to that guard: someone in the line from here: true") and not has("stands in the line of the shot") and not has("steps to a place"), "a customer stands in the line on the way there: on past them, and only then the stop, with no second move: " .. X.x)
    hunt({ guard = 25, shopper = true, shop_x = 23, behind = true }); check(has("about to shoot a guard") and has("someone stands in the line of the shot, waiting") and X.x >= 19.5 and X.x < 24, "they stay in the line all the way: no nearer than 5 m for it, then as before: " .. X.x)
    store_with({ guard = 25, nook = { 11.5, 13 }, behind = true }); X.panel, X.tape = nil, nil; go(20); X.x = 9; order(0); for _ = 1, 300 do go(1); if X.fired_at then break end end; check(X.fired_at and X.x >= 13 and X.x < 16 and has("something in the way there: true") and not has("steps to a place"), "seen from here, but not from where they would come to a stand: on until both are free: " .. X.x)
    hunt({ guard = 25, shopper = true, later = true, shop_x = 20, narrow = true }); go(500); check(not X.fired_at and has("stands in the line of the shot") and has("that guard is left alone"), "a customer stays between them and there is no way round: no shot through anyone")
    store_with({ guard = 25, shopper = true, shop_x = 20, narrow = true }); X.panel, X.tape = nil, nil; go(20); X.x = 14; order(0); go(90); local held = X.fired_at == nil; X.shop_x = 2; go(60); check(held and X.down, "out of the way: then the shot")
    room_of({ guard = 25, focus = false }); go(1); local plain = #DRAWN; X.focus = true; go(1); check(#DRAWN < plain + 10, "focus mode: nothing of ours is drawn over the guard: " .. plain .. ", " .. #DRAWN)
    room_of({ guard = 25, shopper = true, two = true, shop_x = 29, third = -5 }); check(X.plain and X.plain[GUARD] and X.plain[SHOPPER] and not X.plain[THIRD], "the guards your partner chose lose the blue of focus mode, yours keeps it"); order(5); check(X.plain and X.plain[GUARD] == false and X.plain[SHOPPER] == false, "told to stop: they get it back")
    room_of({ guard = 25 }); local off = X.plain and X.plain[GUARD]; go(200); check(off and X.down and X.plain[GUARD] == false, "down: he gets it back too")
    room_of({ guard = 25 }); MOD_MENU("glow", false); go(3); check(X.plain and X.plain[GUARD] == false, "the glow switched off: he gets it back")
    store_with({ guard = 25 }); X.panel, X.tape = nil, nil; go(20); X.x = 14; order(0); go(60); check(X.plain == nil, "without the glow nobody loses it")
    store_with({ guard = 25 }); X.plain = { [GUARD] = true }; MOD_MENU("glow", true); X.panel, X.tape = nil, nil; go(20); X.x = 14; order(0); go(60); order(5); check(X.plain[GUARD] == true, "someone the game itself left without it stays that way"); MOD_MENU("glow", false)
    room_of({ guard = 25, focus = true, blue = { [GUARD] = 0xFF00 } }); check(X.plain and X.plain[GUARD] and X.blue[GUARD] == 0, "already in focus mode when you order: the blue he has goes off as well"); X.blue[GUARD] = 0xAB00; go(1); check(X.blue[GUARD] == 0, "and when something colours him again, it goes off again"); go(3); check(has("0000AB00"), "the log says which colour that was")
    room_of({ guard = 25 }); local once = X.wiped; go(5); check(once == 1 and X.wiped == 1, "nothing colours him: his colour is left alone after the first time")
    room_of({ guard = 25, shopper = true, two = true, shop_x = 29, third = -5, focus = true }); local always, low, high = true, 9, 0; for _ = 1, 30 do go(1); local p = X.pink and X.pink[GUARD]; always = always and p ~= nil and X.pink[SHOPPER] == p and X.slot == NOW_TICK(); low, high = math.min(low, p or 9), math.max(high, p or 0) end; check(always and not (X.pink and X.pink[THIRD]), "focus mode: it paints the chosen guards pink itself, in every frame, and not yours"); check(high > low * 1.5, string.format("and it breathes: %.2f to %.2f", low, high)); check(not has("coloured again"), "our own pink isn't taken for the blue")
    room_of({ guard = 25, focus = true }); X.focus = false; go(2); check(X.pink and next(X.pink) == nil and X.lit[GUARD] and X.plain[GUARD], "out of focus mode: that paint is off, the normal glow stays"); local last = X.slot; go(5); check(last and X.slot == last, "and the game's colours are left alone"); X.focus = true; go(3); check(X.pink and X.pink[GUARD], "in again: pink again"); order(5); check(X.pink and next(X.pink) == nil and X.plain[GUARD] == false, "told to stop in focus mode: the paint goes, he is the game's again")
    room_of({ guard = 25 }); check(X.pink == nil and X.slot == nil, "without focus mode nothing is painted")
    store_with({ guard = 25, shopper = true, later = true, shop_x = 20, blocked_los = true, narrow = true }); X.panel, X.tape = nil, nil; go(20); X.x = 14; order(0); go(900); check(string.find(list(), "fight", 1, true) == nil and not X.down and has("that guard is left alone"), "no fight either while someone stands between them: " .. list())
    store_with({ guard = 25, shopper = true, shop_x = 2, blocked_los = true }); X.panel, X.tape = nil, nil; go(20); X.x = 14; order(0); for _ = 1, 200 do go(1); if has("steps to a place with a clear line of sight") then break end end; X.shop_x = 20; X.blocked_los = nil; go(60); check(has("steps to a place with a clear line of sight") and not X.fired_at and not X.down, "someone walks in between during that step: no shot through them: " .. list())
    store_with({ guard = 25, shopper = true, shop_x = 20, narrow = true }); X.panel, X.tape = nil, nil; go(20); X.x = 14; order(0); for _ = 1, 200 do go(1); if has("stands in the line of the shot") then break end end; go(80); X.no_shot = 2; X.blocked_los = true; X.shop_x = 2; go(4); X.blocked_los = nil; go(1); X.shop_x = 20; go(80); local still = not has("that guard is left alone"); X.no_shot = nil; X.shop_x = 2; go(60); check(still and X.down, "the line was free for a moment: the wait begins anew, and then the shot")
    store_with({ guard = 25 }); X.panel, X.tape = nil, nil; go(20); X.x = 14; order(0); go(200); check(X.down and has("shots: your partner fired, by an order: true"), "a shot by an order is in the log"); go(60); X.shots = NOW_TICK(); go(8); check(has("shots: your partner fired, by an order: false"), "the log tells a shot of their own after the order from an ordered one")
    hunt({ guard = 25, shopper = true, later = true, shop_x = 20, behind = true }); local dx, dy = 25 - X.x, 0.5 - X.y; local beside = math.abs((20 - X.x) * dy + X.y * dx) / math.sqrt(dx * dx + dy * dy); check(X.fired_at and beside > 0.45 and has("steps to a place with a free line"), string.format("a customer stays between them: a few steps aside, then the shot past them: at %.1f %.1f, %.2f m past", X.x, X.y, beside)); go(20); check(X.down and not has("that guard is left alone"), "and that guard is down")
    store_with({ guard = 25, shopper = true, later = true, shop_x = 20, narrow = true }); X.panel, X.tape = nil, nil; go(20); X.x = 14; order(0); for _ = 1, 300 do go(1); if has("that guard again later") then break end end; local later = has("that guard again later") and not X.fired_at; X.shop_x = 2; go(120); check(later and X.down, "no way round and they stay: not written off, tried once more, and then the shot")
    hunt({ guard = 25, no_draw = 2 }); go(20); check(X.down and has("no gun in their hands") and not has("that guard is left alone"), "the gun comes out too late: not written off either, tried once more"); store_with({ guard = 25, no_draw = 99 }); X.panel, X.tape = nil, nil; go(20); X.x = 14; order(0); go(300); check(not X.fired_at and has("that guard is left alone") and has("secure: over"), "it never comes out: over after the second time")
    store_with({ guard = 32 }); X.panel, X.tape = nil, nil; go(1300); X.x = 14; order(0); go(3); check(not has("no clear line to that guard"), "a guard too far to shoot from here, the mod runs longer than 40 seconds: not dropped at once"); for _ = 1, 600 do go(1); if X.down then break end end; check(X.down and not has("no clear line to that guard"), "they walk closer and shoot: from " .. tostring(X.x))
    store_with({ guard = 32 }); X.panel, X.tape = nil, nil; go(20); X.x = 14; order(0); local gone; for i = 1, 1320 do X.x = 14; go(1); if has("no clear line to that guard") then gone = i / 30; break end end; check(gone and gone > 38 and gone < 42 and not X.fired_at, "no way to get closer: only dropped after 40 seconds: " .. tostring(gone))
    hunt({ guard = 25 }); go(20); check(has("seen to hit: true"), "a hit is in the log as well")
    hunt({ guard = 25, low = true }); check(X.aimed == "hand", "legs behind a counter: the hand: " .. tostring(X.aimed))
    hunt({ guard = 25, cover = { [-45] = true } }); check(X.aimed == "foot", "knees covered: a foot, a leg hurts more than an arm: " .. tostring(X.aimed)); hunt({ guard = 25, cover = { [-45] = true, [-90] = true } }); check(X.aimed == "hand", "feet as well: a hand: " .. tostring(X.aimed)); hunt({ guard = 25, cover = { [-45] = true, [-90] = true, [0] = true } }); check(X.aimed == "elbow", "hands as well: an elbow: " .. tostring(X.aimed)); hunt({ guard = 25, cover = { [0] = true, [25] = true, [-45] = true } }); check(X.aimed == "foot", "only the feet free: a foot: " .. tostring(X.aimed))
    hunt({ guard = 25, no_bones = true }); check(X.aimed == "0.00 0.00 -0.50", "no such parts in the game's answer: knee height, never the middle: " .. tostring(X.aimed))
    store_with({ guard = 25, blocked_los = true }); X.panel, X.tape = nil, nil; go(20); X.x = 14; order(0); for _ = 1, 300 do go(1); if has("steps to a place with a clear line of sight") then break end end; go(20); X.blocked_los = nil; go(90)
    check(X.aimed == "knee" and X.down and string.find(list(), "clear aim shoot wound clear", 1, true) ~= nil and has("line free: true"), "had to step aside: once the line is clear it is this guard, at the knee: " .. tostring(X.aimed) .. ", " .. list())
    store_with({ guard = 25, quits = true }); X.panel, X.tape = nil, nil; go(20); menu(true); check(ROB_ROW() ~= nil, "one who gave up: someone to take out all the same"); menu(false)
    store_with({ guard = 25, runs = true }); X.panel, X.tape = nil, nil; go(20); menu(true); check(ROB_ROW() == nil, "one who runs: nobody to take out"); menu(false)
    store_with({ guard = 25 }); X.panel, X.tape = nil, nil; go(20); X.x = 14; order(0); for _ = 1, 300 do go(1); if has("secure: about to shoot a guard") then break end end; X.quits = true; go(120); check(X.fired_at and X.down and X.aimed == "knee" and has("dead: false") and has("1 guards down, 0 got away"), "gives up when a gun comes out: wounded like the others: " .. list())
    store_with({ guard = 25 }); X.panel, X.tape = nil, nil; go(20); X.x = 14; order(0); for _ = 1, 300 do go(1); if has("secure: about to shoot a guard") then break end end; X.runs = true; go(120); check(not X.fired_at and not X.down and X.safe == false and has("that guard runs or is cuffed, no shot") and has("0 guards down, 1 got away"), "runs when a gun comes out: no shot: " .. list())
    for _, how in { "task", "list" } do
      store_with({ guard = 25 }); X.panel, X.tape = nil, nil; go(20); X.x = 14; order(0); for _ = 1, 300 do go(1); if has("secure: about to shoot a guard") then break end end; X.hands = { [GUARD] = how }; go(120)
      check(X.fired_at and X.down and X.aimed == "knee" and has(", hands up: true, gave up: true") and has("1 guards down, 0 got away") and X.gun == nil, "puts their hands up (" .. how .. "): wounded like the others, and the order is over: " .. list())
      store_with({ guard = 25, shopper = true, two = true, shop_x = 28, third = -5 }); X.panel, X.tape = nil, nil; go(20); X.x = 14; order(0); for _ = 1, 60 do go(1); if has("at most 3.0 m from each other") then break end end; X.hands = { [GUARD] = how }; go(200)
      check(X.down and X.aimed == "knee" and has(", hands up: true, gave up: true") and has("shot, dead: false"), "one of two puts their hands up (" .. how .. "): not passed over, wounded first as the nearer one: " .. list())
    end
    store_with({ guard = 25, shopper = true, two = true, shop_x = 28, third = -5 }); X.panel, X.tape = nil, nil; go(20); X.x = 45; order(0); for _ = 1, 60 do go(1); if has("at most 3.0 m from each other") then break end end; X.runs = SHOPPER; go(30); X.x = 14; go(200)
    check(X.down and has("1 guards down, 1 got away"), "the first of two runs: on to the next, who is shot: " .. list())
    store_with({ guard = 25 }); X.panel, X.tape = nil, nil; X.hands = {}; go(20); X.x = 14; order(0); go(200); check(X.down and has("your partner has a gun in their hands, while") and has(", hands up: false, gave up: false, tasks 2F 30"), "someone who does other things is shot as before, and the log says what they do and what is in your partner's hands")
    -- every guard is in the log: in a crowd, and the ones left for you
    local crowd = {}; for i = 1, 25 do crowd[id(214 + i)] = true end
    store_with({ guard = 25, shopper = true, two = true, shop_x = 28, third = -5, crowd = crowd }); X.panel, X.tape = nil, nil; X.hands = {}; go(20); X.x = 45; order(0); go(10); X.hands = { [THIRD] = "task" }; go(30)
    local theirs, yours = 0, 0; for _, l in log do if string.find(l, "secure: guard G%d+ %(your partner's%), hands up") then theirs += 1 elseif string.find(l, "secure: guard G%d+ %(yours%), hands up: true, gave up: true") then yours += 1 end end
    check(theirs >= 2 and yours == 1 and has("gun out: false, down: false"), "in a crowd every guard is in the log, also the one left for you: " .. theirs .. ", " .. yours); X.crowd = nil; go(60)
    -- the live map
    local head, wrote = N["ENTITY::GET_ENTITY_HEADING"][2], nil; N["ENTITY::GET_ENTITY_HEADING"][2] = function() return 0 end
    store_with({ guard = 6, shopper = true }); SAVED_FILE = nil; go(60); check(SAVED_FILE == nil, "live map: off until it is turned on, nothing is written")
    do -- the layout of a store, saved once
      local probe, most, rays = N["SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE"][2], 0, 0
      N["SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE"][2] = function(...) rays += 1; return probe(...) end
      local function many(text, part) local _, n = string.gsub(text, part, ""); return n end
      local function list_of(text, name) return string.match(text, '"' .. name .. '":%[(.-)%]%]') or "" end
      store_with({ guard = 6, shopper = true, wall = true, locked = true }); SAVED_FILE = nil; go(60); check(SAVED_FILE == nil and not has("layout:") and not has("snap"), "store layouts: off until it is turned on")
      MOD_MENU("layouts", true); go(5); for _ = 1, 3000 do rays = 0; go(1); most = math.max(most, rays); if SAVED_FILE then break end end; go(5); local w = SAVED_FILE or ""
      check(has("layout:") and has(" saved: ") and string.find(w, '{"format":1,', 1, true) == 1 and string.sub(w, -3) == "]}\n", "store layouts: saved by itself: " .. string.sub(w, 1, 300))
      check(string.find(w, "[7,0,8.000,0.000,1.200]", 1, true) ~= nil and string.find(w, "[3,0,8.000,2.000,1.200]", 1, true) ~= nil, "the alarm and the recorder are in it")
      check(string.find(list_of(w, "doors"), ",1,0.00,", 1, true) ~= nil, "the door too, and that it is locked: " .. list_of(w, "doors"))
      local near, back = 0, 0; for x in string.gmatch(list_of(w, "cells"), "%[(%-?%d+),") do if 8 + tonumber(x) * 0.5 < 5 then near += 1 else back += 1 end end
      check(near > 100 and back > 30, "the floor on both sides of the locked door: " .. near .. ", " .. back)
      check(many(list_of(w, "walls"), "%[5%.00,") > 20 and many(list_of(w, "walls"), "%[8%.10,") > 5, "and the walls: " .. many(list_of(w, "walls"), "%[5%.00,"))
      check(most > 5 and most <= 30, "a few rays in every tick: " .. most); check(list() == "", "nobody is told to do anything: " .. list())
      SAVED_FILE = nil; go(300); check(SAVED_FILE == nil, "once is enough")
      store_with({ guard = 6, shopper = true }); MOD_MENU("layouts", true); order(20); check(has("snap: an order, site") and has("snap doors:") and has("snap people:") and has(" G"), "where everyone is at an order is in the log")
      MOD_MENU("layouts", false); go(5); MOD_MENU("layouts", true); MOD_MENU("debugging", false); SAVED_FILE = nil; go(1500); check(SAVED_FILE == nil and store.layouts == true, "Debugging off: no layouts either, its own switch stays"); MOD_MENU("debugging", true)
      store_with({}); MOD_MENU("layouts", false); MOD_MENU("layouts", true); go(70); X.me = 90; SAVED_FILE = nil; go(10); check(has("not finished, you left") and SAVED_FILE == nil, "you leave in the middle of it: nothing half is saved")
      check(not has("turned off:"), "and it never stops working"); MOD_MENU("layouts", false); go(5); SAVED_FILE = nil
      N["SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE"][2] = probe; store_with({ guard = 6, shopper = true })
    end
    X.hands = { [GUARD] = "task" }; X.armed = true; MOD_MENU("map", true); go(60); wrote = SAVED_FILE or ""
    check(string.find(wrote, '"me":[0.00,0.00,1.00,0],"p":[0.00,0.00,1.00,0]', 1, true) ~= nil and string.find(wrote, "%[%d+,1,6.00,0.50,0.00,24%]") ~= nil and string.find(wrote, "%[%d+,0,2.00,0.00,0.00,0%]") ~= nil, "live map: you, your partner, a guard with a gun and their hands up, and someone else: " .. string.sub(wrote, 1, 400))
    local _, rows = string.gsub(wrote, '"far":%[', ""); local far = string.match(wrote, '"far":%[([^%]]*)%]') or ""; local _, commas = string.gsub(far, ",", "")
    check(rows == 4 and commas == 63 and string.find(far, "[1-9]") ~= nil, "live map: the walls around both, high up and low down: " .. rows .. ", " .. far)
    X.thing = true; go(60); check(string.find(SAVED_FILE or "", "[,%[]%-78[,%]]") ~= nil and not string.find(SAVED_FILE or "", "-100", 1, true), "live map: a thing is told from a wall"); X.car = true; go(60); check(string.find(SAVED_FILE or "", "[,%[]%-10078[,%]]") ~= nil and not string.find(SAVED_FILE or "", "[,%[]%-78[,%]]"), "live map: and a vehicle from a thing, so it isn't remembered"); X.thing, X.car = nil, nil; go(60)
    check(has(", hands up: true, gave up: true") and list() == "", "live map: what a guard does is in the log without an order too, and nobody is told anything: " .. list())
    W.cut = true; go(60); check(string.find(SAVED_FILE or "", '"wait":"a cutscene"', 1, true) ~= nil, "live map: waits in a cutscene"); W.cut = false; go(60); check(string.find(SAVED_FILE or "", '"people"', 1, true) ~= nil, "and goes on after it")
    MOD_MENU("map", false); go(5); check(string.find(SAVED_FILE or "", '"wait":"off"', 1, true) ~= nil, "live map: off again"); SAVED_FILE = nil; go(60); check(SAVED_FILE == nil and not has("turned off:"), "and then nothing is written")
    MOD_MENU("map", true); go(30); MOD_MENU("debugging", false); go(5); check(string.find(SAVED_FILE or "", '"wait":"off"', 1, true) ~= nil and store.map == true, "Debugging off: the live map stops, its own switch stays"); SAVED_FILE = nil; go(60); check(SAVED_FILE == nil, "and nothing is written"); MOD_MENU("debugging", true); go(30); check(SAVED_FILE ~= nil, "on again: it goes on"); MOD_MENU("map", false); go(5); SAVED_FILE = nil
    N["ENTITY::GET_ENTITY_HEADING"][2] = head
  end
  do -- one door, and nothing else
    local function door() menu(true); crims(go, "SQUARE"); menu(false) end
    store_with(); menu(true); crims(go, "SQUARE"); menu(false); go(900); check(list() == "walk4 clear snapgun unlock clear clear" and X.locked == false and X.panel == 0 and X.tape == 0 and has("over after") and has("the door is unlocked") and X.deaf == false, "the door you want open: that one, and no more: " .. list())
    store_with({ guard = 3 }); door(); go(900); check(not string.find(list(), "draw", 1, true) and X.locked == false, "nobody is shot at for it: " .. list())
    store_with({ leaves = true }); door(); go(600); check(X.locked and select(2, string.gsub(list(), "snapgun", "")) == 1 and has("you left the lock") and SHOWN == "You left the lock, your partner stops" and X.deaf == false, "only with the prompt: leaving it stops them, and you are told: " .. list())
    do -- your own gun: quiet while the prompt is on your screen, and only then
      local hits = {}; local function quiet() QUIET = nil; go(1); return QUIET ~= nil end
      store_with({ prompt = 9999 }); check(not quiet(), "no lock: your gun works"); door(); go(20); local walking = quiet(); go(280); check(not walking and quiet(), "on their way to the door your gun works, at the lock it is quiet")
      local all = true; for _ = 1, 40 do all = all and quiet() end; check(all, "every frame, or a shot gets through")
      W.buttons.RT = true; go(10); W.buttons.RT = nil; go(10); W.buttons.RT = true; go(3); X.doing = nil; for _ = 1, 60 do go(1); if has("secure: over") then break end end; check(has("you left the lock") and quiet(), "the prompt gone with the trigger still down: no shot from that"); W.buttons.RT = nil; go(2); check(not quiet() and has("lock: your gun was kept quiet for") and has("you pulled the trigger 2 times"), "let go: it works again, and the log says how often it was pulled")
      store_with({ prompt = 9999 }); door(); go(300); W.buttons.RT = true; go(3); X.doing = nil; go(120); check(has("secure: over") and not quiet(), "held for longer: it shoots after a second, there can be a fight"); W.buttons.RT = nil
      store_with({ leaves = true }); door(); go(600); check(has("you left the lock") and not quiet(), "you left the lock: it works again")
      store_with(); door(); go(900); check(not X.locked and not quiet(), "the lock open: it works again")
      store_with({ unseen = true, first_no = true }); door(); go(5); check(not quiet(), "nothing of a prompt yet: it works")
    end
    store_with({ prompt = 9999 }); door(); go(600); check(X.locked and not has("secure: over"), "the prompt still on your screen: they stay at it, however long it takes"); door(); go(5); check(has("you told them to stop"), "and the same row stops it")
    store_with({ locked = false }); door(); go(60); check(list() == "" and not has("one door ordered"), "no locked door: no such order: " .. list())
    store_with({ stuck = true }); door(); go(2000); check(has("from the other side of the door") and has("can't get to that door"), "they don't get there: the other side, then over")
  end
  do -- a sticky bomb on a door that only opens with explosives: yours, put there by your partner, blown by you
    local DICT, MODEL, SPEC, AMMO = 0x3A3F365D, nil, 636149820, 0xF84B15C2
    local before = PROMPT_MEMORY; PROMPT_MEMORY = function(a, size) if a == 0x660000034 then local b = buffer.create(size); buffer.writeu32(b, 0, DOOR_FLAGS); return b end; if a == 0x66100009C or a == 0x662000050 or a == 0x66200100D then local b = buffer.create(size); if size == 8 then buffer.writeu32(b, 0, 0x62001000); buffer.writeu32(b, 4, 6) elseif size == 1 then buffer.writeu8(b, 0, DOOR_SORT) else buffer.writeu32(b, 0, 7) end; return b end; return before(a, size) end
    local kept = {}; local function P(name, sig, f) kept[name] = N[name] or false; local old = N[name] and N[name][2]; N[name] = { if N[name] then N[name][1] else sig, function(...) return f(old, ...) end } end
    P("STREAMING::HAS_ANIM_DICT_LOADED", "", function(old, d) if d == DICT then return X.moves == true end; return old(d) end)
    P("STREAMING::REQUEST_ANIM_DICT", "", function(old, d) if d == DICT then X.moves = not X.no_moves; return end; return old(d) end)
    P("STREAMING::HAS_MODEL_LOADED", "", function(old, m) if X.no_model then return false end; if m == 0xD4C46F6C then X.asked_at = X.asked_at or X.x; if X.no_yours then return false end end; return old(m) end)
    P("STREAMING::IS_MODEL_VALID", "u64->b", function() return not (X and X.unknown) end)
    P("ENTITY::ATTACH_ENTITY_TO_ENTITY", "", function(old, o, p, bone, at, ...) assert(p == PA and bone == 42 and W.prop_bone_hash == 0x81D2D8BE, "in the right hand"); X.held_turn = { string.unpack("<fff", (...)) }; X.in_hand, X.held_at = true, string.unpack("<f", at); did("bomb_out"); return old(o, p, bone, at, ...) end)
    P("OBJECT::DELETE_OBJECT", "", function(old) assert(X.in_hand or X.fixed, "only the one in their hand or on the door"); did(if X.in_hand then "hand_empty" else "door_empty"); X.in_hand, X.fixed = nil, nil end)
    P("ENTITY::DETACH_ENTITY", "h,b,b->", function(_, o) assert(o == id(0x55) and X.in_hand); X.in_hand, X.fixed = nil, {}; did("fixed"); X.touch = if X.pressed_at then (NOW_TICK() - X.pressed_at) / 30 else nil end)
    P("ENTITY::FREEZE_ENTITY_POSITION", "h,b->", function(old, o, on) if o ~= id(0x55) then return old(o, on) end; X.fixed.still = on end)
    P("ENTITY::SET_ENTITY_COLLISION", "h,b,b,b->", function(old, o, ...) if o ~= id(0x55) then return old(o, ...) end end)
    P("ENTITY::SET_ENTITY_COORDS_NO_OFFSET", "", function(old, o, to, ...) if o ~= id(0x55) then return old(o, to, ...) end; X.fixed.at = { string.unpack("<fff", to) } end)
    P("ENTITY::SET_ENTITY_ROTATION", "h,v3,i32,b->", function(_, o, r, order) assert(o == id(0x55) and order == 2); X.fixed.turn = { string.unpack("<fff", r) } end)
    P("ENTITY::GET_ENTITY_COORDS", "", function(old, h, ...) if h ~= id(0x55) then return old(h, ...) end; if X.fixed then return unpack(X.fixed.at) end; return X.x + (if X.x < 5 then 0.55 else -0.55), 0.04, 1.02 end)
    P("FIRE::ADD_OWNED_EXPLOSION", "h,v3,i32,f32,b,b,f32->", function(_, by, at, kind, much, heard, unseen) local x, y = string.unpack("<ff", at); assert(by == ME and kind == 1 and heard and not unseen, "yours, a sticky bomb"); X.blasts = X.blasts or {}; table.insert(X.blasts, math.round(much * 10) / 10); assert(math.abs(x - 5) < 0.2 and x < 5 and math.abs(y) < 0.2, "at the door, on their side: " .. x .. " " .. y); did("blown"); if not X.strong and much > (X.needs or 0) then DOOR_FLAGS = 0x1280100; X.locked = false end end)
    P("FIRE::IS_EXPLOSION_IN_SPHERE", "i32,v3,f32->b", function() return true end)
    P("ENTITY::DOES_ENTITY_EXIST", "", function(old, h) if h == id(0x55) then return X.in_hand == true or X.fixed ~= nil end; return old(h) end)
    P("TASK::PLAY_ENTITY_SCRIPTED_ANIM", "", function(old, p, b) if buffer.readu32(b, 8) ~= DICT then return old(p, b) end; assert(p == PA and buffer.readu32(b, 0x38) == 0 and X.turned, "once, facing the door"); local c = buffer.readu32(b, 12); if c == 0x686179DD then did("takes") else assert(c == 0x2B8B613A); did("presses"); X.pressed_at = NOW_TICK() end end)
    P("WEAPON::GET_PED_AMMO_BY_TYPE", "h,u32->i32", function(_, h, a) assert(h == ME and a == AMMO); return X.bombs or 0 end)
    P("WEAPON::SET_PED_AMMO_BY_TYPE", "h,u32,i32,u32->", function(_, h, a, n, why) assert(h == ME and a == AMMO); if why == 0x4EB1D11A then assert(n == X.bombs + 1); did("back") else assert(why == 0x8C646009 and n == X.bombs - 1 and not X.in_hand, "only when it is there"); did("paid") end; X.bombs = n end)
    P("MISC::SHOOT_SINGLE_BULLET_BETWEEN_COORDS_IGNORE_ENTITY", "v3,v3,i32,b,u32,h,b,f32,b,h,h->", function() error("no shot: that makes no bomb") end)
    P("MISC::IS_PROJECTILE_TYPE_WITHIN_DISTANCE", "v3,u32,f32,b->b", function(_, at, w, r) assert(w == SPEC); return X.old_bomb == true end)
    P("MISC::GET_COORDS_OF_PROJECTILE_TYPE_WITHIN_DISTANCE", "h,u32,f32,buf,b,b->b", function() return false end)
    -- the last step and the turn: they stop short of it, looking 70 degrees past the door, and turn 60 degrees a second
    local off = function() local o = X.askew or 70; if X.squared then return 0 end; if X.turn_at and not X.stiff then o = math.max(0, o - (NOW_TICK() - X.turn_at) * 2) end; return o end
    P("TASK::TASK_GO_STRAIGHT_TO_COORD", "", function(_, p, a, b) local t = buffer.create(8); buffer.writestring(t, 0, string.pack("<I8", tonumber(a) or 0)); assert(p == PA); X.last_step = NOW_TICK(); X.to = { if X.x < 5 then 4.4 else 5.6, 0 } end)
    P("TASK::TASK_TURN_PED_TO_FACE_COORD", "", function(old, p, at, ...) if p == PA and X.last_step and not X.turn_at then local x, y = string.unpack("<ff", at); assert((x > 5) == (X.x < 5) and math.abs(x - X.x) > 3 and math.abs(y - X.y) < 0.05, "square to the door, through it"); X.turn_at = NOW_TICK() end; return old(p, at, ...) end)
    P("ENTITY::SET_ENTITY_HEADING", "h,f32->", function(_, p, h) assert(p == PA and X.turn_at and math.abs(h + math.pi / 2) < 0.01); X.squared = true end)
    P("ENTITY::GET_ENTITY_HEADING", "", function(old, h) if not X.bombs then return old(h) end; return (if X.x < 5 then -math.pi / 2 else math.pi / 2) + math.rad(off()) end)
    P("TASK::PLAY_ENTITY_SCRIPTED_ANIM", "", function(old, p, b) if buffer.readu32(b, 8) == DICT and not X.began_off then X.began_off, X.began_x, X.began_y = off(), X.x, X.y end; return old(p, b) end)
    P("ENTITY::GET_WORLD_POSITION_OF_ENTITY_BONE", "h,i32->v3", function(_, h, bone) return 1, 2, 3 end)
    P("ENTITY::_GET_WORLD_ROTATION_OF_ENTITY_BONE", "h,i32,b,i32->v3", function(_, h, bone, _, order) assert(order == 2); return 0.1, 0.2, 0.3 end)
    P("ENTITY::GET_ENTITY_ROTATION", "h,i32->v3", function(_, h, order) assert(order == 2); return 0.4, 0.5, 0.6 end)
    local function bombs_with(o) store_with(o); MOD_MENU("plant", true); go(5) end
    local function row() return AVAILABLE({ "UNLOCK THE DOOR", "PLANT A STICKY BOMB", "LEAVE THE DOOR", "BLOW THE BOMB" }) end
    local function door() menu(true); local r = row(); crims(go, "SQUARE"); menu(false); return r end
    DOOR_FLAGS, DOOR_SORT = 0x1000101, 1; bombs_with({ bombs = 3 }); local r = door(); go(600)
    check(r == "PLANT A STICKY BOMB" and list() == "walk4 clear bomb_out takes presses fixed paid clear", "a door for explosives: your partner takes a bomb out and presses it on: " .. tostring(r) .. ", " .. list())
    check(X.bombs == 2 and has("The bomb is on the door") and X.locked and X.deaf == false and X.noguns == false and not X.in_hand, "one of yours is gone, the door waits for you to blow it, nothing is left in their hand: " .. tostring(X.bombs))
    check(X.touch and X.touch > 0.26 and X.touch < 0.45, "it is there as their hand touches the door: " .. tostring(X.touch))
    check(X.began_off and X.began_off <= 6 and has("plant: facing the door after"), "they face the door before they take it out: " .. tostring(X.began_off) .. " degrees off")
    check(X.began_x and math.abs(X.began_x - 4.4) < 0.13 and math.abs(X.began_y) < 0.13, "from its middle, as far as a hand reaches: " .. tostring(X.began_x) .. ", " .. tostring(X.began_y))
    check(X.held_at and math.abs(X.held_at + 0.008) < 0.001 and has("the same as yours"), "it is the bomb you carry, in the middle of their hand: " .. tostring(X.held_at))
    local f = X.fixed or {}; check(f.still and f.at and math.abs(f.at[1] - 4.96) < 0.03 and math.abs(f.at[2] - 0.04) < 0.01 and math.abs(f.at[3] - 1.02) < 0.01, "it stays on the door, flat on it, where their hand was: " .. (if f.at then table.concat(f.at, " ") else "no"))
    -- a turn is Rz * Rx * Ry. The bomb lies on its back: its back is -z, its top +z
    local function turned(r, v) local x, y, z = v[1], v[2], v[3]; local c, s = math.cos(r[2]), math.sin(r[2]); x, z = c * x + s * z, c * z - s * x; c, s = math.cos(r[1]), math.sin(r[1]); y, z = c * y - s * z, s * y + c * z; c, s = math.cos(r[3]), math.sin(r[3]); return { c * x - s * y, s * x + c * y, z } end
    local function same(a, b) return math.abs(a[1] - b[1]) + math.abs(a[2] - b[2]) + math.abs(a[3] - b[3]) < 0.01 end
    local back, long = turned(f.turn or { 0, 0, 0 }, { 0, 0, -1 }), turned(f.turn or { 0, 0, 0 }, { 1, 0, 0 }); check(same(back, { 1, 0, 0 }) and math.abs(long[3]) < 0.01, "its flat back is to the door, not to the floor, and it lies level: " .. table.concat(back, " "))
    check(X.held_turn and same(X.held_turn, { 0.1961, -1.3025, 1.7779 }), "in their hand as well: turned with its back to the door as the hand gets there")
    check(X.asked_at and X.asked_at < 4 and has("the model of your bomb is there after"), "your own bomb is asked for from the order on, while they walk: " .. tostring(X.asked_at))
    go(3000); check(X.fixed and X.locked and not string.find(list(), "blown", 1, true), "it never goes off by itself"); menu(true); check(row() == "BLOW THE BOMB", "the row now blows it: " .. tostring(row())); menu(false)
    X.me, X.x = 4, 4.4; door(); go(90); check(string.find(list(), "door_empty blown", 1, true) ~= nil and not X.locked and has("The door is open") and X.bombs == 2, "it goes off, as yours, however near the two of you are, and the door is open: " .. list())
    go(300); check(select(2, string.gsub(list(), "blown", "")) == 1, "only once"); menu(true); check(row() ~= "BLOW THE BOMB", "and the row is gone"); menu(false); DOOR_FLAGS = 0x1000101
    local function planted(o) o.bombs = 3; bombs_with(o); door(); go(600); return X.fixed and X.bombs == 2 end
    check(planted({}), "on the door"); X.me, X.x = -6, -6; door(); go(90); check(X.blasts and table.concat(X.blasts, " ") == "0.2" and not X.locked, "a weak one opens it: no more than that: " .. (if X.blasts then table.concat(X.blasts, " ") else "none")); DOOR_FLAGS = 0x1000101
    check(planted({ needs = 0.3 }), "on the door"); X.me, X.x = -6, -6; door(); go(120); check(X.blasts and table.concat(X.blasts, " ") == "0.2 0.5" and not X.locked and has("still shut after explosion 1") and has("The door is open"), "it needs more: a stronger one after it, and then no more: " .. (if X.blasts then table.concat(X.blasts, " ") else "none")); DOOR_FLAGS = 0x1000101
    -- your own detonate button
    local function tap(n) W.buttons.DPAD_RIGHT = true; go(n or 4); W.buttons.DPAD_RIGHT = nil; go(10) end
    local function blown() return string.find(list(), "blown", 1, true) ~= nil end
    check(planted({}), "on the door"); check(has("press right on the D-pad"), "it says which button"); X.me, X.x = 4, 4.4; tap(); check(blown(), "right on the D-pad next to it: it goes off"); go(90); DOOR_FLAGS = 0x1000101
    check(planted({}), "on the door"); X.me, X.x = -6, -6; tap(30); check(not blown(), "held for a second, as for the partner menu: nothing"); menu(true); menu(false); go(60); check(not blown(), "the partner menu opened and closed: nothing")
    MENU_IS_OPEN = 1; tap(); MENU_IS_OPEN = 0; check(not blown() and has("the mod menu is open"), "in the mod menu: nothing")
    W.partner_phone = true; tap(); W.partner_phone = nil; check(not blown() and has("your phone is out"), "with your phone out: nothing")
    W.incar[ME] = true; W.buttons.DPAD_RIGHT = true; go(4); W.buttons.DPAD_RIGHT = nil; go(2); W.incar[ME] = nil; go(5); check(not blown() and has("you are in a vehicle"), "in a car: nothing")
    W.actions = { INPUT_DETONATE = true }; go(5); W.actions = nil; go(5); check(not blown(), "the key for it doesn't count while you use the controller")
    tap(); go(80); check(blown() and not X.locked and has("your detonate button, right on the D-pad") and has("The door is open"), "a short press from far enough: it goes off: " .. list()); DOOR_FLAGS = 0x1000101
    tap(); go(40); check(select(2, string.gsub(list(), "blown", "")) == 1, "pressed again with no bomb there: nothing")
    check(planted({}), "on the door"); X.me, X.x = -6, -6; W.keys.W = true; go(10); tap(); check(not blown(), "on the keyboard the button of the controller doesn't count"); W.actions = { INPUT_DETONATE = true }; go(3); W.actions = nil; go(80); W.keys.W = nil; check(blown() and has("your detonate button, the game's key"), "the game's own key for it does: " .. list()); go(30); DOOR_FLAGS = 0x1000101
    -- your own bomb doesn't load
    check(planted({ no_yours = true }), "on the door"); check(has("the one of the gun shop: yours is known true, there false") and X.held_at and math.abs(X.held_at + 0.014) < 0.001 and math.abs(X.fixed.at[1] - 5) < 0.001, "it doesn't load: the one of the gun shop, flat on the door, and the log says why: " .. tostring(X.held_at) .. " " .. tostring(X.fixed.at and X.fixed.at[1]) .. " " .. tostring(has("the one of the gun shop")) .. " " .. tostring(has("there false")))
    check(planted({ unknown = true }), "on the door"); check(has("the game knows it false") and has("yours is known false, there false"), "the game doesn't know it: the same, without waiting")
    check(planted({ strong = true }), "on the door"); X.me, X.x = -6, -6; door(); go(150); check(X.blasts and table.concat(X.blasts, " ") == "0.2 0.5 1", "stronger each time, three at most"); check(has("The door stayed shut"), "it doesn't open the door: that is said")
    check(planted({}), "on the door"); X.locked = false; go(60); check(not X.fixed and X.bombs == 3 and has("you get your bomb back"), "opened another way: the bomb comes off, back to you: " .. list())
    check(planted({}), "on the door"); MOD_MENU("plant", false); go(20); check(not X.fixed and X.bombs == 3, "switched off: the same: " .. list())
    check(planted({}), "on the door"); X.me = 200; go(20); check(not X.fixed and X.bombs == 3 and has("you are far away"), "you leave: the same: " .. list())
    check(planted({}), "on the door"); X.fixed = nil; go(20); check(X.bombs == 3 and has("it is gone"), "the thing vanishes: the same: " .. list()); menu(true); check(row() == "PLANT A STICKY BOMB", "and it can be done again"); menu(false)
    bombs_with({ bombs = 3, stiff = true }); door(); go(600); check(X.squared and X.bombs == 2 and X.began_off == 0 and has("the rest was set"), "they don't turn: set after a while, as at a car door: " .. list())
    bombs_with({ bombs = 0 }); door(); go(100); check(list() == "" and has("no sticky bomb for that door") and not has("one door ordered"), "you have none: nobody goes there: " .. list())
    bombs_with({ bombs = 2, old_bomb = true }); door(); go(100); check(list() == "" and has("a bomb on that door already") and X.bombs == 2, "one is on it already: not another: " .. list())
    bombs_with({ bombs = 2, no_model = true, no_moves = true }); door(); go(600); check(string.find(list(), "clear paid", 1, true) ~= nil and X.bombs == 1, "without the model and the moves it still works, after a while: " .. list()); X.me, X.x = -6, -6; door(); go(90); check(string.find(list(), "blown", 1, true) ~= nil and not X.locked, "and it can be blown: " .. list()); DOOR_FLAGS = 0x1000101
    bombs_with({ bombs = 2 }); door(); for _ = 1, 300 do go(1); if X.in_hand then break end end; check(X.in_hand == true, "with it in their hand"); check(door() == "LEAVE THE DOOR", "the same row stops it"); go(60); check(not X.in_hand and X.bombs == 2 and not string.find(list(), "paid", 1, true) and not string.find(list(), "fixed", 1, true) and has("you told them to stop"), "called back before: the bomb goes from their hand, you keep yours: " .. list())
    bombs_with({ bombs = 2 }); door(); for _ = 1, 300 do go(1); if X.in_hand then break end end; X.locked = false; go(60); check(X.bombs == 2 and not X.in_hand and has("no bomb needed"), "someone opened it meanwhile: no bomb: " .. list())
    bombs_with({ bombs = 3 }); order(900); check(not string.find(list(), "bomb", 1, true) and not string.find(list(), "fixed", 1, true) and X.bombs == 3 and X.locked, "never by themselves on their way to the alarm: " .. list())
    P("ENTITY::_GET_ENTITIES_NEAR_POINT", "", function(old, at, r, set, kind) local n = old(at, r, set, kind); if kind == 3 and X and X.in_hand then table.insert(X.set, id(0x55)); n += 1 end; return n end)
    P("ENTITY::GET_ENTITY_MODEL", "", function(old, h) if h == id(0x55) then return "0xEA459C59D4C46F6C" end; return old(h) end)
    P("ENTITY::IS_ENTITY_ATTACHED_TO_ENTITY", "h,h->b", function(_, a, b) assert(a == id(0x55) and b == PA); return X.in_hand == true end)
    bombs_with({ bombs = 2 }); door(); for _ = 1, 300 do go(1); if X.in_hand then break end end; check(X.in_hand and store.order_runs == "yes", "in the middle of it"); start("keep settings"); go(20); check(not X.in_hand and X.bombs == 2 and has("a bomb was left in their hand"), "the mod was loaded anew just then: the bomb goes from their hand")
    DOOR_FLAGS = 0x1000001; bombs_with({ bombs = 3 }); r = door(); go(100); check(r == "UNLOCK THE DOOR" and list() == "" and X.bombs == 3, "a vault: no bomb: " .. list())
    DOOR_FLAGS = 0x1001CC3; bombs_with({ bombs = 3 }); r = door(); go(900); check(r == "UNLOCK THE DOOR" and string.find(list(), "snapgun", 1, true) ~= nil and X.bombs == 3, "a lock to pick: the snap gun, as before: " .. list())
    DOOR_FLAGS = 0x1200101; bombs_with({ bombs = 3 }); r = door(); go(100); check(r ~= "PLANT A STICKY BOMB" and X.bombs == 3, "one that is blown already: no bomb")
    DOOR_FLAGS = 0x1000101; store_with({ bombs = 3 }); r = door(); go(100); check(r == "UNLOCK THE DOOR" and list() == "" and has("the lock takes only explosives") and X.bombs == 3, "switched off: as before: " .. list())
    -- two doors: one 5 metres to your right, one 8 metres straight ahead, in the middle of your view. The nearest one counts
    local D2 = id(0x59)
    P("ENTITY::DOES_ENTITY_EXIST", "", function(old, h) if h == D2 then return X ~= nil and X.ahead ~= nil end; return old(h) end)
    P("ENTITY::GET_ENTITY_COORDS", "", function(old, h, ...) if h == D2 then return -0.5, 8, 0 end; return old(h, ...) end)
    P("ENTITY::_GET_ENTITIES_NEAR_POINT", "", function(old, at, r, set, kind) local n = old(at, r, set, kind); local x, y = string.unpack("<ff", at); if kind == 3 and X and X.ahead and math.sqrt((x + 0.5) ^ 2 + (y - 8) ^ 2) <= r then table.insert(X.set, D2); n += 1 end; return n end)
    P("OBJECT::_IS_PROP_A_DOOR", "", function(old, h) return h == D2 or old(h) end)
    P("OBJECT::_GET_DOOR_FROM_ENTITY", "", function(old, h) return if h == D2 then "0x0000000000000D02" else old(h) end)
    P("ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS", "", function(old, h, o) if h ~= D2 then return old(h, o) end; local along, off = string.unpack("<ff", o); return -0.5 + along, 8 + off, 0 end)
    local run = GRAB_RUN; GRAB_RUN = function(rva, a, ...) if rva == 0x686700 and X and X.ahead and (tonumber(a) == 0xD02 or string.find(tostring(a), "D02", 1, true)) then return 0x668000000 end; if run then return run(rva, a, ...) end; return nil end
    local mem = PROMPT_MEMORY; PROMPT_MEMORY = function(a, size) if a == 0x668000034 then local b = buffer.create(size); buffer.writeu32(b, 0, X.ahead); return b end; return mem(a, size) end
    local function near(flags, ahead) DOOR_FLAGS = flags; bombs_with({ bombs = 3, ahead = ahead, yaw = 0 }); local r = door(); go(20); return r end
    r = near(0x1000101, 0x1001CC3); check(r == "PLANT A STICKY BOMB" and has("plant: ordered") and has("5.0 m from you"), "a bomb door is nearer than one with a lock: that one: " .. tostring(r))
    r = near(0x1001CC3, 0x1000101); check(r == "UNLOCK THE DOOR" and not has("plant: ordered") and has("5.0 m from you"), "a lock is nearer than a bomb door: that one: " .. tostring(r))
    r = near(0x1000001, 0x1000101); check(r == "PLANT A STICKY BOMB" and has("8.0 m from you"), "the nearest is a vault, nothing for them: the next one: " .. tostring(r))
    r = near(0x1000001, 0x1001CC3); check(r == "UNLOCK THE DOOR" and has("8.0 m from you"), "the same with a lock: " .. tostring(r))
    do -- the glow on the door they open: the one the row is about, then the one they are on, until it isn't locked
      local F, LIT, SET, was = nil, {}, 0, {}
      local function put(name, sig, f) was[name] = N[name] or false; N[name] = { sig, f } end
      local LINK = id(0x57) -- lies next to the alarm; only there when a check says so
      local function which(h) return h == DOOR and "door" or h == D2 and "second" or h == PROPS[7] and "alarm" or h == PROPS[3] and "tape" or h == LINK and "linked" or nil end
      local NODE = { door = 0x690000000, second = 0x6A0000000, alarm = 0x6B0000000, tape = 0x6C0000000, linked = 0x6D0000000 }
      put("GRAPHICS::_SET_HIGHLIGHT_FOR_ENTITY", "h,b,v3->", function(h, on, v) local r, g, b = string.unpack("<fff", v); assert(which(h), "only doors, the alarm and the recorder"); assert(not on or (r > g * 2 and b > g), "pink"); LIT[which(h)] = on or nil; SET += 1 end)
      put("PLAYER::IS_SPECIAL_ABILITY_ACTIVE", "h,i32->b", function(_, k) return F.focus == true and k == 1 end)
      put("ENTITY::_PREVENT_ENTITY_INTERACTION", "h,b->", function(h, on) assert(which(h)); F.alone[which(h)] = on or nil; F.puts += 1 end)
      put("GRAPHICS::_REMOVE_ENTITY_FROM_ENTITY_MASK", "h->", function(h) assert(F.alone[which(h)], "first on the list, then the colour off"); F.pink[which(h)] = nil end)
      put("GRAPHICS::_ADD_ENTITY_TO_ENTITY_MASK_WITH_INTENSITY", "h,i32,f32->", function(h, channel, much) assert(which(h) and channel == 5 and much > 0.4 and much < 0.95); F.pink[which(h)] = much end)
      local run2, mem2 = GRAB_RUN, PROMPT_MEMORY
      GRAB_RUN = function(at, a, b, list, c)
        if at == 0x526E340 then return 0 elseif at == 0xC51680 then return NODE[which(WHO_ASKED) or "door"]
        elseif at == 0x2800D50 then assert(W.lock == 1, "the list is read under the lock"); for name, node in NODE do if node == a then return if F.alone[name] then 1 else 0 end end; error("whose list is that")
        elseif at == 0x25D40F0 then assert(a == 0x760000000 and b == 7); F.slot += 1; return 0 end
        return run2(at, a, b, list, c) end
      PROMPT_MEMORY = function(a, size) for _, node in NODE do if a == node + 0x28 then return nil end end; return mem2(a, size) end
      local function glow(flags, o) o = o or {}; o.bombs = 3; LIT, SET, F = {}, 0, { alone = {}, pink = {}, puts = 0, slot = 0 }; DOOR_FLAGS = flags; bombs_with(o); MOD_MENU("glow_things", true); go(5) end
      local function lit() return (if LIT.door then "door" else "") .. (if LIT.second then "second" else "") end
      local LOCK, BOMB, VAULT = 0x1001CC3, 0x1000101, 0x1000001
      glow(LOCK); check(lit() == "", "no menu: no door glows"); menu(true); check(row() == "UNLOCK THE DOOR" and lit() == "door", "the menu open: the door it would be glows: " .. lit()); menu(false); check(lit() == "" and F.puts == 2 and not F.alone.door, "closed without an order: off again")
      glow(LOCK, { leaves = true }); door(); go(300); check(lit() == "" and X.locked and has("you left the lock"), "you left the lock: off")
      glow(LOCK, { prompt = 9999 }); door(); go(300); check(lit() == "door" and X.locked, "on their way and at the lock: it glows"); X.locked = false; go(15); check(lit() == "" and not F.alone.door, "unlocked: off"); local n = SET; go(60); check(SET == n, "and left alone from then on")
      glow(LOCK); door(); go(900); check(not X.locked and lit() == "" and string.find(list(), "snapgun", 1, true) ~= nil, "they open it as before, and it is off: " .. list())
      glow(LOCK, { leaves = true }); door(); go(100); check(lit() == "door", "ordered: it glows"); door(); go(5); check(lit() == "" and has("you told them to stop"), "you stop them: off")
      glow(LOCK, { leaves = true }); order(0); go(200); check(lit() == "door", "disabling the security: the door they unlock on the way glows too: " .. lit()); X.locked = false; go(60); check(lit() == "", "and not after it")
      glow(LOCK, { leaves = true }); door(); go(100); MOD_MENU("glow_things", false); go(5); check(lit() == "" and X.locked, "switched off meanwhile: off")
      glow(LOCK, { leaves = true }); door(); go(100); W.cut = true; go(5); check(lit() == "", "a cutscene: off"); W.cut = nil; go(5)
      glow(LOCK, { wide = 3, leaves = true }); door(); go(100); check(lit() == "door", "a garage door: the same")
      glow(VAULT); menu(true); check(row() == "UNLOCK THE DOOR" and lit() == "", "a vault, nothing for them: no glow"); menu(false)
      glow(LOCK, { locked = false }); menu(true); check(lit() == "", "a door that isn't locked: no glow"); menu(false)
      glow(BOMB); menu(true); check(row() == "PLANT A STICKY BOMB" and lit() == "door", "one for a bomb glows too"); menu(false); door(); go(600); check(X.fixed and X.locked and lit() == "door", "with the bomb on it: it goes on until you blow it")
      go(600); check(lit() == "door", "however long that takes"); X.me, X.x = -6, -6; door(); go(90); check(not X.locked and lit() == "" and not F.alone.door, "blown open: off")
      glow(BOMB, { ahead = VAULT, yaw = 0 }); menu(true); check(lit() == "door", "the vault isn't it: the one the order takes: " .. lit()); menu(false); glow(VAULT, { ahead = BOMB, yaw = 0 }); menu(true); check(lit() == "second", "the same the other way round: " .. lit()); menu(false)
      glow(LOCK, { ahead = LOCK, me = 4 }); menu(true); check(lit() == "door", "two locks: the nearest"); X.me = -20; go(3); X.me = -0.5; go(3); menu(false); check(lit() == "", "and off with the menu")
      glow(LOCK, { leaves = true }); F.focus = true; door(); go(100); check(lit() == "door" and F.alone.door and F.pink.door, "in focus mode: painted pink"); n = F.slot; go(5); check(F.slot == n + 5, "the pink is put in its slot once every frame"); F.focus = false; go(2); check(not F.pink.door and lit() == "door", "out of it: the usual glow only"); F.focus = true; go(2); X.locked = false; go(15); check(not F.pink.door and not F.alone.door and lit() == "", "unlocked: all off")
      do -- as in the game: the handle of a door is only good for the frame it was asked for in, a dead one does nothing any more
        local DEAD, run3 = string.rep("\17", 16), GRAB_RUN
        local function now(h) return if h == DOOR or h == D2 then string.pack("<I4", NOW_TICK() + 1) .. string.sub(h, 5) else h end
        local real; function real(h) if type(h) == "buffer" then for i = 0, buffer.len(h) - 16, 8 do local x = buffer.readstring(h, i, 16); if real(x) ~= x then local new = buffer.create(buffer.len(h)); buffer.copy(new, 0, h); buffer.writestring(new, i, real(x)); return new end end; return h end
          if type(h) ~= "string" or #h ~= 16 then return h end; local one = "\0\0\0\0" .. string.sub(h, 5); if h == one or not which(one) then return h end; return if now(one) == h then one else DEAD end
        HANDLES = function(f, ...) local a = { ... }; for i = 1, select("#", ...) do a[i] = real(a[i]) end; local r = { f(unpack(a, 1, select("#", ...))) }; for i, x in r do r[i] = now(x) end; return unpack(r) end
        GRAB_RUN = function(...) WHO_ASKED = real(WHO_ASKED); return run3(...) end
        local function said(what) local n = 0; for _, l in log do if string.find(l, what, 1, true) then n += 1 end end; return n end
        local function steady(n) for _ = 1, n do go(1); if lit() ~= "door" then return false end end; return true end
        for _, k in { { "a lock", LOCK }, { "a garage door", LOCK, 3 }, { "a bomb door", BOMB } } do
          glow(k[2], { wide = k[3] }); local on, off = said("glow: on door"), said("glow: off the door"); menu(true); check(steady(40) and said("glow: on door") == on + 1, k[1] .. ", a new handle every frame: it glows without a break, said once: " .. said("glow: on door") - on)
          menu(false); check(lit() == "" and not F.alone.door and F.puts == 2 and said("glow: off the door") == off + 1, k[1] .. ": off with the menu, and off focus mode's list: " .. lit() .. " " .. F.puts)
        end
        glow(LOCK, { leaves = true }); F.focus = true; door(); go(100); local slots = F.slot; check(steady(30) and F.slot == slots + 30 and F.alone.door and F.pink.door, "in focus mode: painted pink in every frame: " .. F.slot - slots)
        F.alone.door = nil; go(2); check(F.alone.door and F.pink.door, "the game made the door anew: on the list again")
        F.focus = false; go(2); check(lit() == "door" and not F.pink.door, "out of focus mode: the usual glow only"); F.focus = true; go(2); X.locked = false; go(15); check(lit() == "" and not F.pink.door and not F.alone.door, "unlocked: all off")
        glow(BOMB, { ahead = LOCK, yaw = 0 }); menu(true); check(lit() == "door", "the nearest of two"); X.me, X.x = -0.5, -0.5; menu(false); check(lit() == "", "and none is left lit: " .. lit())
        glow(BOMB); door(); go(600); check(X.fixed and lit() == "door", "a bomb on it: it glows"); X.me, X.x = -6, -6; door(); go(90); check(not X.locked and lit() == "" and not F.alone.door, "blown open: off")
        HANDLES, GRAB_RUN = nil, run3
      end
      glow(BOMB); MOD_MENU("glow_things", false); go(3); door(); go(600); check(X.fixed and SET == 0 and F.puts == 0, "switched off: nothing is ever lit"); X.me, X.x = -6, -6; door(); go(90)
      do -- the alarm panel and the recorder they go for: one at a time, from when they are on their way to it until it is off
        local run4, M, seen = GRAB_RUN, nil, {}
        GRAB_RUN = function(at, a, b, list, c) if at == 0x17AC740 and a == 0 then assert(W.lock == 1, "asked under the lock"); M.asked += 1; local w = which(WHOSE); return if M.link == false then 0 elseif M.beside then (if w == "linked" then 0x730000000 else 0) elseif w == "alarm" then 0x730000000 elseif w == "tape" then 0x731000000 else 0 end; return run4(at, a, b, list, c) end
        P("ENTITY::DOES_ENTITY_EXIST", "", function(old, h) if h == LINK then return M ~= nil and M.beside == true end; return old(h) end)
        P("ENTITY::GET_ENTITY_COORDS", "", function(old, h, ...) if h == LINK then return 8.4, 0, 1.2 end; return old(h, ...) end)
        P("ENTITY::_GET_ENTITIES_NEAR_POINT", "", function(old, at, r, set, kind) local n = old(at, r, set, kind); local x, y = string.unpack("<ff", at); if kind == 3 and M and M.beside and math.sqrt((x - 8.4) ^ 2 + y ^ 2) <= r then table.insert(X.set, LINK); n += 1 end; return n end)
        local function all() local l = {}; for name in LIT do table.insert(l, name) end; table.sort(l); return table.concat(l, "+") end
        local function shop(o, m) M = m or {}; M.asked = 0; LIT, SET, F = {}, 0, { alone = {}, pink = {}, puts = 0, slot = 0 }; seen = {}; DOOR_FLAGS = LOCK; store_with(o); MOD_MENU("glow_things", true); go(5) end
        local function watch(n) for _ = 1, n do go(1); local now = all(); if now ~= seen[#seen] then table.insert(seen, now) end end; return table.concat(seen, ",") end
        local function until_lit(what, n) for _ = 1, n or 900 do if all() == what then return true end; go(1) end; return false end
        shop({ locked = false }); menu(true); check(all() == "", "the menu alone: neither the alarm nor the recorder glows: " .. all()); menu(false)
        order(0); local way = watch(1200); check(X.panel == 1 and X.tape == 2 and way == ",alarm,,tape," or way == "alarm,,tape,", "what glows is what they go for: the alarm, then the tape, each in one go: " .. way)
        check(all() == "" and next(F.alone) == nil and has("glow: on alarm panel") and has("glow: off alarm panel") and has("glow: on camera recorder") and has("glow: off camera recorder") and not has("nothing to switch off"), "done: off, and the log says so"); local n = SET; go(60); check(SET == n, "left alone from then on")
        shop({ turn_at = 0 }); order(0); way = watch(1500); check(X.panel == 1 and string.find(way, "door,", 1, true) and string.find(way, "alarm,", 1, true) and not string.find(way, "+", 1, true), "a locked door first: the door, then the alarm, never two at once: " .. way)
        shop({ locked = false }, { link = false }); order(0); check(until_lit("alarm") and has("the nearest thing"), "its link can't be read: the prop they use there: " .. all()); go(1200); check(X.panel == 1 and X.tape == 2 and all() == "", "and off after it: " .. all())
        shop({ locked = false }, { beside = true }); order(0); check(until_lit("linked"), "the game says another one next to it is the alarm: that one: " .. all()); check(M.asked < 40, "and it isn't asked in every frame: " .. M.asked)
        shop({ locked = false }); order(0); check(until_lit("alarm"), "on their way"); order(0); go(5); check(all() == "" and next(F.alone) == nil and has("you told them to stop"), "you stop them: off: " .. all())
        shop({ locked = false }); order(0); check(until_lit("alarm"), "on their way again"); MOD_MENU("glow_things", false); go(5); check(all() == "" and next(F.alone) == nil and not has("secure: over"), "switched off meanwhile: off, and they go on"); go(1200); check(X.panel == 1 and X.tape == 2, "to the end")
        shop({ locked = false }); order(0); check(until_lit("alarm"), "and again"); W.cut = true; go(5); check(all() == "", "a cutscene: off"); W.cut = nil; go(5)
        shop({ locked = false }); F.focus = true; order(0); check(until_lit("alarm"), "in focus mode"); go(3); check(F.alone.alarm and F.pink.alarm, "in focus mode: painted pink"); n = F.slot; go(5); check(F.slot == n + 5, "the pink is put in its slot once every frame: " .. F.slot - n); F.focus = false; go(2); check(not F.pink.alarm and all() == "alarm", "out of it: the usual glow only"); order(0); go(5); check(all() == "" and next(F.pink) == nil and next(F.alone) == nil, "and all off at the end")
        shop({ locked = false }); MOD_MENU("glow_things", false); go(3); order(0); go(1200); check(X.panel == 1 and SET == 0 and F.puts == 0, "switched off: never lit")
        shop({}); MOD_MENU("locked_stops", true); go(3); order(0); way = watch(200); check(X.panel == 0 and way == "" and not has("glow: on alarm") and not has("glow: on camera"), "behind a locked door and they stay: neither glows: " .. way); MOD_MENU("locked_stops", false)
        check(not has("turned off:"), "and it turns nothing off"); M, GRAB_RUN = { asked = 0 }, run4
      end
      check(not has("turned off:"), "and the glow turns nothing off")
      GRAB_RUN, PROMPT_MEMORY = run2, mem2; for name, f in was do N[name] = f or nil end; DOOR_FLAGS = 0x1000101
    end
    GRAB_RUN, PROMPT_MEMORY = run, mem
    check(not has("turned off:"), "and nothing is turned off")
    -- the test button: both ways of making one, on the wall in front of you
    local LIVE, HELD, T = id(0x71), id(0x72), nil
    P("ENTITY::GET_ENTITY_HEADING", "", function(old, h) if h == ME then return 0 end; return old(h) end)
    P("SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE", "", function(old, a, b, ...) if T and T.wall then T.ray = { string.unpack("<fff", a) } end; return old(a, b, ...) end)
    P("SHAPETEST::GET_SHAPE_TEST_RESULT", "", function(old, p, h, e, s, what, x) if not (T and T.ray) then return old(p, h, e, s, what, x) end; buffer.writei32(h, 0, 1); buffer.writef32(e, 0, T.ray[1]); buffer.writef32(e, 4, 2); buffer.writef32(e, 8, T.ray[3]); T.ray = nil; return 2 end)
    P("MISC::SHOOT_SINGLE_BULLET_BETWEEN_COORDS_IGNORE_ENTITY", "", function(old, a, b, n, d, gun, by, ...) if not T then return old(a, b, n, d, gun, by, ...) end; local x, y = string.unpack("<ff", a); local _, y2 = string.unpack("<ff", b); assert(gun == SPEC and by == ME and math.abs(x + 0.35) < 0.01 and y < 2 and y2 > 2, "into the wall, on the left"); T.shot = NOW_TICK() end)
    P("WEAPON::_GET_PROJECTILE_LAUNCHED_BY_PED", "h->h", function(_, h) assert(h == ME); return if T.shot and T.flies and NOW_TICK() == T.shot + 4 then LIVE else id(0) end)
    P("WEAPON::GET_CURRENT_PED_WEAPON", "", function(old, h, b, ...) if h ~= ME then return old(h, b, ...) end; buffer.writeu32(b, 0, T.gun); return true end)
    P("WEAPON::GET_CURRENT_PED_WEAPON_ENTITY_INDEX", "", function(old, h, n) if h ~= ME then return old(h, n) end; return if T.taken then id(0) else HELD end)
    P("ENTITY::GET_ENTITY_MODEL", "", function(old, h) if h == HELD then return if T.gun == SPEC then "0x126DED406FCE2C6B" else "0x0000000000000005" end; return old(h) end)
    P("ENTITY::DOES_ENTITY_EXIST", "", function(old, h) if h == HELD or h == LIVE then return not T.blown end; return old(h) end)
    P("ENTITY::GET_ENTITY_COORDS", "", function(old, h, ...) if h == LIVE then return -0.35, 1.98, 1.2 elseif h == HELD then return T.at[1], T.at[2], T.at[3] end; return old(h, ...) end)
    P("WEAPON::GET_WEAPON_OBJECT_FROM_PED", "h->h", function(_, h) assert(h == ME and T.gun == SPEC, "never a gun"); T.taken = true; return HELD end)
    P("ENTITY::SET_ENTITY_COORDS_NO_OFFSET", "", function(old, h, to, ...) if h ~= HELD then return old(h, to, ...) end; T.at = { string.unpack("<fff", to) } end)
    P("WEAPON::_SHIFT_WEAPON_OBJECT_TO_PROJECTILE", "h->", function(_, h) assert(h == HELD and T.taken and T.at, "taken, and in its place"); T.live = true end)
    P("ENTITY::SET_ENTITY_VELOCITY", "h,v3->", function(_, h, v) local _, y = string.unpack("<ff", v); assert(h == HELD and T.live and y > 0, "to the wall"); T.at[2] = 1.97 end)
    P("MISC::GET_COORDS_OF_PROJECTILE_TYPE_WITHIN_DISTANCE", "", function() return false end)
    local function test(o) store_with({ bombs = 3 }); T = o; MENU_PRESS("bomb_test"); go(200) end
    test({ wall = true, flies = true, gun = SPEC }); check(T.shot and T.live and has("way 1: on the wall true") and has("way 2: on the wall true") and has("Left: on the wall. Right: on the wall"), "bomb test: both ways, and where each one goes")
    T.blown = true; go(10); check(has("bomb test: way 1: gone after") and has("bomb test: way 2: gone after"), "and when they are blown"); go(2000); check(has("bomb test: over"), "then it ends")
    test({ wall = true, gun = SPEC }); check(T.live and has("way 1: on the wall false") and has("Left: no bomb. Right: on the wall"), "the first way makes none: said so")
    test({ wall = true, gun = 0x1234 }); check(T.shot and not T.taken and has("No sticky bomb in your hand"), "another gun in your hand stays there")
    test({ gun = SPEC }); check(not T.shot and not T.taken and has("Stand 1 to 3 metres from a wall"), "no wall: nothing is done")
    store_with({ bombs = 3 }); T = { wall = true, gun = SPEC }; MOD_MENU("debugging", false); MENU_PRESS("bomb_test"); go(60); check(not T.shot and not T.taken, "Debugging off: nothing"); MOD_MENU("debugging", true)
    check(not has("turned off:"), "and the test turns nothing off"); T = nil
    -- the other test button: an explosion of the mod's own at such a door, and how you hold a bomb
    local K = nil
    P("WEAPON::GET_CURRENT_PED_WEAPON", "", function(old, h, b, ...) if not K or h ~= ME then return old(h, b, ...) end; buffer.writeu32(b, 0, if K.holds then SPEC else 5); return true end)
    P("WEAPON::GET_CURRENT_PED_WEAPON_ENTITY_INDEX", "", function(old, h, n) if K and h == ME then return HELD end; return old(h, n) end)
    P("ENTITY::DOES_ENTITY_EXIST", "", function(old, h) if K and h == HELD then return true end; return old(h) end)
    P("ENTITY::GET_ENTITY_MODEL", "", function(old, h) if K and h == HELD then return "0xEA459C59D4C46F6C" end; return old(h) end)
    P("ENTITY::GET_ENTITY_COORDS", "", function(old, h, ...) if K and h == HELD then return 1, 2, 3 elseif K and h == ME then return K.me, 0, 1 elseif K and h == PA then return K.pa, 0, 1 end; return old(h, ...) end)
    P("FIRE::ADD_OWNED_EXPLOSION", "h,v3,i32,f32,b,b,f32->", function(_, by, at, kind, much, heard, unseen, shake)
      local x, y, z = string.unpack("<fff", at); assert(by == ME and much == 1 and heard and not unseen and shake == 1, "yours, heard and seen"); assert(math.abs(x - 4.9) < 0.02 and math.abs(y) < 0.02 and z == 1, "on the door, on your side: " .. x .. " " .. y .. " " .. z)
      assert(math.abs(K.me - 5) >= 10 and math.abs(K.pa - 5) >= 10, "nobody near it"); K.blew = K.blew or {}; table.insert(K.blew, kind); if kind == K.opens then DOOR_FLAGS = 0x1280100; X.locked = false end end)
    P("FIRE::IS_EXPLOSION_IN_SPHERE", "i32,v3,f32->b", function(_, kind) return K.blew ~= nil and K.blew[#K.blew] == kind end)
    local function blow(o) DOOR_FLAGS = 0x1000101; store_with({ bombs = 3 }); K = o; K.me, K.pa = 3, -9; go(5); MENU_PRESS("blow_test"); go(60) end
    local function blown() return table.concat(K.blew or {}, " ") end
    blow({ holds = true, opens = 1 }); check(blown() == "" and has("hand: yours") and has("EA459C59D4C46F6C at 1.0000 2.0000 3.0000") and has("Get 10 metres back"), "blow test: how you hold the bomb is written down, nothing goes off near you")
    K.me = -6; go(90); check(blown() == "1" and has("The explosion opened the door") and has("the explosion was seen true"), "you are far enough: it goes off, and the door is open: " .. blown())
    go(300); check(blown() == "1", "only once")
    blow({ opens = 58 }); K.me = -6; go(200); check(blown() == "1 58" and has("isn't known") and has("The explosion opened the door"), "still shut after the first: the second kind: " .. blown())
    blow({}); K.me = -6; go(400); check(blown() == "1 58" and has("The door stayed shut, both times"), "neither opens it: that is said: " .. blown())
    blow({ opens = 1 }); K.pa, K.me = 2, -6; go(90); check(blown() == "" and has("Your partner is still too near"), "never with your partner next to it"); K.pa = -8; go(10); check(blown() == "1", "and once they are away it goes off"); go(90)
    blow({ opens = 1 }); go(2000); check(blown() == "" and has("you stayed too near"), "you stay there: nothing goes off")
    blow({ opens = 1 }); MENU_PRESS("blow_test"); K.me = -6; go(90); check(blown() == "" and has("nothing goes off"), "pressing it again stops it")
    DOOR_FLAGS = 0x1000001; store_with({ bombs = 3 }); K = { me = 3, pa = -9 }; go(5); MENU_PRESS("blow_test"); K.me = -6; go(90); check(blown() == "" and has("only opens with explosives"), "a vault: nothing goes off")
    DOOR_FLAGS = 0x1000101; store_with({ bombs = 3 }); K = { me = 3, pa = -9 }; MOD_MENU("debugging", false); MENU_PRESS("blow_test"); K.me = -6; go(90); check(blown() == "", "Debugging off: nothing goes off"); MOD_MENU("debugging", true)
    check(not has("turned off:"), "and this test turns nothing off"); K = nil
    DOOR_FLAGS, DOOR_SORT = nil, nil; PROMPT_MEMORY = before; for name, f in kept do N[name] = f or nil end
  end
  store_with({ guard = 7, group = "CIVMALE" }); X.panel, X.tape = nil, nil; go(20); menu(true); check(ROB_ROW() == nil and has("no alarm, recorder or guard here"), "only people who work there: no row, nobody is shot"); menu(false); X.armed = true; menu(true); check(ROB_ROW() == nil, "also not one with a gun"); menu(false)
  FISTS = 0; store_with({ shopper = true, x = 1.5 }); X.x = 1.5; W.grabs = SHOPPER; go(20); check(has("manners: your partner had hold of someone") and FISTS == 64 and string.find(list(), "clear", 1, true) ~= nil, "they grab a customer: told to let go, no more of it here: " .. tostring(FISTS)); W.grabs = nil
  MOD_MENU("secure", false); FISTS = nil
  X = nil; PROMPT_MEMORY, GRAB_RUN = mem, runs
end

-- a bank: a till with a teller at it, who is told to empty it, and the money that comes out
do
  local TELLER, MONEY, was, B = id(240), id(241), {}, { left = 9000, sent = {} }
  local function did(x) if x ~= "walks" or B.sent[#B.sent] ~= x then table.insert(B.sent, x) end end
  local function O(name, sig, f) was[name] = N[name]; N[name] = { if N[name] then N[name][1] else sig, f } end
  shopping({ { 2, 9000, 3 } })
  local function here(h) if h == TELLER and B.fled and NOW_TICK() >= B.fled then if B.spot then return B.spot[1], B.spot[2], 0 end; return 30, 0, 0 end; if h == PA and B.near and NOW_TICK() >= B.near then return 2.2, 0, 0 end; if B.pile and B.pile[h] then return (if B.went then 0.1 else 3) + B.pile[h], 0, 0 end; return if h == PA then 0 elseif h == ME then 1 elseif h == TELLER or h == MONEY then (if h == MONEY and B.went then 0.8 else 3) else 0, 0, 0 end
  local set = {}
  O("ENTITY::GET_ENTITY_COORDS", "", here)
  O("ENTITY::DOES_ENTITY_EXIST", "", function(h) return h == PA or h == ME or h == TELLER or h == id(242) or (B.pile ~= nil and B.pile[h] ~= nil) or (h == MONEY and B.out == true and not B.taken) end)
  O("ENTITY::IS_ENTITY_DEAD", "", function() return false end)
  O("ENTITY::_GET_ENTITIES_NEAR_POINT", "", function(at, r, _, kind) set = {}; if kind == 1 then set = { ME, PA, TELLER } elseif kind == 3 and B.pile then set = {}; for h in B.pile do table.insert(set, h) end elseif kind == 3 and B.out and not B.taken then set = { MONEY } end; return #set end)
  O("ITEMSETS::GET_INDEXED_ITEM_IN_ITEMSET", "", function(i) return 900 + i end); O("MISC::_DOES_ITEM_HAVE_VALID_BASE", "", function() return true end); O("MISC::_GET_ENTITY_FROM_ITEM", "", function(i) return set[i - 899] end)
  O("PED::IS_PED_HUMAN", "h->b", function() return true end); O("PED::IS_PED_INCAPACITATED", "h->b", function() return false end); O("PED::IS_PED_FATALLY_INJURED", "h->b", function() return false end)
  O("PED::GET_PED_RELATIONSHIP_GROUP_HASH", "h->u32", function() return "CIVMALE" end); O("PED::_GET_PED_ROLE", "h->u32", function() return 0 end); O("WEAPON::IS_PED_ARMED", "", function() return false end)
  O("WEAPON::GET_BEST_PED_WEAPON", "h,b,b->u32", function() return 0xA001 end); O("WEAPON::SET_CURRENT_PED_WEAPON", "", function(h, w) assert(h == PA); did(if w == 0xA001 then "draw" else "away") end)
  O("PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS", "h,b->", function(h, on) assert(h == TELLER or h == PA); if h == TELLER then B.still = on else B.deaf = on end end)
  O("TASK::TASK_SHOOT_WITH_WEAPON", "h,buf->", function() error("no gun at anyone here") end)
  O("TASK::TASK_GO_STRAIGHT_TO_COORD", "", function(p) assert(p == PA); did("walks"); B.went = true end)
  local down; O("SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE", "v3,v3,i32,h,i32->i32", function(a, b) local x, y, z = string.unpack("<fff", a); local x2, y2, z2 = string.unpack("<fff", b); down = if x == x2 and y == y2 and z2 < z then { x, y, -1 } else nil; return 9 end)
  O("SHAPETEST::GET_SHAPE_TEST_RESULT", "i32,buf,buf,buf,buf,b->i32", function(_, h, to) buffer.writei32(h, 0, if down then 1 else 0); if down then for k = 1, 3 do buffer.writef32(to, k * 4 - 4, down[k]) end end; return 2 end)
  O("ENTITY::_GET_LEFTOVER_LOOT_CASH_AMOUNT", "h->i32", function() return 9000 end); O("ENTITY::IS_ENTITY_ATTACHED", "h->b", function() return false end); O("ENTITY::IS_ENTITY_ATTACHED_TO_ENTITY", "h,h->b", function() return false end); O("PED::_CAN_PED_PICK_UP_ENTITY", "h,h->b", function() return true end)
  O("ENTITY::_GET_CARRIABLE_ENTITY_CARRY_TYPE", "h->i32", function() return 0 end); O("ENTITY::_GET_INFO_FOR_ITEM_ON_ENTITY", "h,buf,buf->", function() end); O("INVENTORY::_INVENTORY_GET_INVENTORY_ID_FROM_OBJECT", "h->i32", function() return -1 end)
  O("STREAMING::REQUEST_ANIM_DICT", "u32->", function() end); O("STREAMING::HAS_ANIM_DICT_LOADED", "u32->b", function() return true end); O("TASK::PLAY_ENTITY_SCRIPTED_ANIM", "h,buf->", function() did("reaches") end); O("TASK::TASK_TURN_PED_TO_FACE_COORD", "h,v3,i32->", function() end); O("STREAMING::DOES_ANIM_DICT_EXIST", "u32->b", function() return false end)
  O("ENTITY::GET_ENTITY_MODEL", "h->u32", function(h) return if h == MONEY or (B.pile and B.pile[h]) then 0x171950A2 else 0 end); O("ENTITY::_GET_OBJECT_ITEM_HASH", "h->i32", function() return B.item or 0 end); O("ENTITY::_GET_ENTITY_ATTACHED_AT_SLOT", "h,u32->h", function(h) return if B.bag then id(242) else id(0) end)
  O("ENTITY::SET_ENTITY_AS_MISSION_ENTITY", "h,b,b->", function() end); O("ENTITY::DELETE_ENTITY", "buf->", function(b) if B.pile then B.pile[buffer.readstring(b, 0, 16)] = nil; B.gone = (B.gone or 0) + 1; did("takes"); return end; assert(buffer.readstring(b, 0, 16) == MONEY); did("takes"); B.taken = true end)
  O("TASK::_STUFF_ROBBERY_ITEM_FOR_PED", "", function(p, m, s, k, i, a, b, how)
    if p == PA and a == id(0) then -- the tills by themselves, only with the switch and only when nobody is there
      assert(B.own and k == 2 and i == 0 and b == id(0) and (m == 2 and how == 0 or m == 1 and how ~= 0), "their own till"); local tx, ty = here(TELLER); assert(B.lies or math.sqrt((tx - W.shop[1][3]) ^ 2 + ty ^ 2) > 1.6, "nobody on their feet at it any more")
      did(if m == 2 then "robs" else "serves"); B.near = B.near or NOW_TICK() + 8; if m == 1 or not B.no_robber then B.pays = NOW_TICK() + 15 end; return end
    if p == PA then assert(m == 2 and k == 2 and (a == MONEY or B.pile[a]), "only the money"); did("collects"); assert(B.went, "walks by themselves"); B.asks = (B.asks or 0) + 1; if B.asks >= (B.bag_at or 1) then B.bag = true end; return end; if B.stubborn then did("asked"); return end; assert(p == TELLER and m == 1 and k == 2 and i == 0 and how ~= 0, "nobody grabs the teller"); did("empties"); B.at = NOW_TICK() + 90 end)
  O("TASK::_STUFF_ROBBERY_ITEM_FROM_OBJECT", "", function(p, s, k, i, what) assert(p == PA and k == 2 and what == MONEY); did("collects"); B.gets = NOW_TICK() + 60 end)
  local function bgo(n) for _ = 1, n do if B.at and NOW_TICK() >= B.at then B.at = nil; W.shop[1][2] = 0; B.out = true end; if B.gets and NOW_TICK() >= B.gets then B.gets = nil; B.taken = true end; if B.pays and NOW_TICK() >= B.pays then W.shop[1][2] = math.max(0, W.shop[1][2] - 3000); B.pays = if W.shop[1][2] > 0 then NOW_TICK() + 15 else nil end; run(1 / 30) end end
  hold(true); check(ROB_ROW() == "EMPTY THE TILLS", "a store with tills alone: said so"); l1(); hold(false); bgo(700)
  check(table.concat(B.sent, " ") == "empties walks collects reaches takes" and B.deaf == false and has("bundles taken in one grab, 5000 in all") and B.still == false, "they empty it when told, nobody is touched, and the money is collected: " .. table.concat(B.sent, " "))
  check(has("1 emptied"), "and that is all of it")
  B = { left = 9000, sent = {}, stubborn = true }; shopping({ { 2, 9000, 3 } }); hold(true); l1(); hold(false); bgo(90); check(B.deaf == true and not has("till 0 is next"), "one who is slow: waited for, and nobody interrupts your partner"); B.out = true; bgo(120)
  check(string.find(table.concat(B.sent, " "), "walks collects reaches takes", 1, true) and W.shop[1][2] == 9000, "a bundle lies there: that at once, the till isn't empty yet: " .. table.concat(B.sent, " ")); bgo(200)
  B = { left = 9000, sent = {}, stubborn = true }; shopping({ { 2, 9000, 3 } }); hold(true); l1(); hold(false); bgo(1100); check(has("didn't empty it") and B.still == false and not string.find(table.concat(B.sent, " "), "collects", 1, true) and has("rob: over"), "one who won't: left alone after a while: " .. table.concat(B.sent, " "))
  B = { sent = {} }; shopping({ { 2, 500, 3 } }); bgo(60); W.shop[1][2] = 0; bgo(3); B.out = true; bgo(60); hold(true); check(ROB_ROW() == "COLLECT THE MONEY", "somebody else emptied it: the money lies there"); l1(); hold(false); bgo(300); check(table.concat(B.sent, " ") == "walks collects reaches takes" and has("bundles taken in one grab, 5000 in all"), "and they get it: " .. table.concat(B.sent, " "))
  O("PED::_IS_PED_INTIMIDATED", "h->b", function(h) return h == TELLER and B.quits == true end); O("PED::IS_PED_FLEEING", "h->b", function() return false end); O("TASK::IS_PED_CUFFED", "h->b", function() return false end)
  O("PED::_GET_PED_ROLE", "h->u32", function(h) return if h == TELLER and B.guard then 0x771B9F1D else 0 end)
  B = { left = 9000, sent = {}, guard = true }; shopping({ { 2, 9000, 3 } }); hold(true); l1(); hold(false); bgo(300); check(has("a guard stands at it, left alone") and not string.find(table.concat(B.sent, " "), "empties", 1, true), "a guard is no teller: " .. table.concat(B.sent, " "))
  B = { left = 9000, sent = {}, guard = true, quits = true }; shopping({ { 2, 9000, 3 } }); hold(true); l1(); hold(false); bgo(700); check(has("a guard who gave up") and string.find(table.concat(B.sent, " "), "empties.*takes") ~= nil, "one who gave up can empty it as well: " .. table.concat(B.sent, " "))
  B = { sent = {}, pile = { [id(210)] = 0 }, bag = true }; shopping({ { 2, 500, 3 } }); W.shop[1][2] = 0; bgo(60); local nothing, tell = N["SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE"][2], N["SHAPETEST::GET_SHAPE_TEST_RESULT"]
  O("TASK::TASK_FOLLOW_NAV_MESH_TO_COORD", "h,buf->", function() did("around"); B.went = true end); N["SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE"][2] = function() return 9 end; O("SHAPETEST::GET_SHAPE_TEST_RESULT", "i32,buf,buf,buf,buf,b->i32", function(_, h, to) buffer.writei32(h, 0, 1); buffer.writef32(to, 0, 50); return 2 end)
  hold(true); l1(); hold(false); bgo(500); check(not B.gone and string.find(table.concat(B.sent, " "), "around", 1, true) and has("is behind something and there is no way around"), "money behind a wall stays there: " .. table.concat(B.sent, " "))
  B = { left = 9000, sent = {} }; shopping({ { 2, 9000, 3 } }); hold(true); l1(); hold(false); bgo(30); check(string.find(table.concat(B.sent, " "), "^empties") ~= nil and W.shop[1][2] == 9000, "no clear line to them: told all the same, and at once: " .. table.concat(B.sent, " ")); bgo(400); check(W.shop[1][2] == 0, "and they do it")
  N["SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE"][2] = nothing; N["SHAPETEST::GET_SHAPE_TEST_RESULT"] = tell
  do -- two piles of six, 2 m from each other
    local function piles() local p = {}; for k = 0, 11 do p[id(210 + k)] = (k % 6) * 0.05 + (if k > 5 then 0.9 else 0) end; return p end
    B = { sent = {}, pile = piles() }; shopping({ { 2, 500, 3 } }); W.shop[1][2] = 0; bgo(60); hold(true); l1(); hold(false); bgo(900)
    local grabs, two, three = 0, 0, 0; for g in string.gmatch(table.concat(B.sent, " "), "reaches( takes[ takes]*)") do local n = select(2, string.gsub(g, "takes", "")); grabs += 1; assert(n <= 3, "never more than three"); if n == 3 then three += 1 elseif n == 2 then two += 1 end end
    check(B.gone == 12 and grabs >= 4 and three >= 1, "two or three at a time, one pile after the other: " .. table.concat(B.sent, " "))
    B = { sent = {}, pile = piles(), bag_at = 3 }; shopping({ { 2, 500, 3 } }); W.shop[1][2] = 0; bgo(60); hold(true); l1(); hold(false); local from, first = NOW_TICK(), nil; for _ = 1, 600 do bgo(1); if B.gone and not first then first = NOW_TICK() - from end end
    check(first ~= nil and first < 30 * 3.5 and B.bag == true, "no bag yet: the money doesn't wait for it, and it is asked for: " .. tostring(first))
  end
  O("ENTITY::_REMOVE_ALL_NO_COLLISION_ENTITIES", "h->", function(h) assert(h == PA) end); O("WEAPON::_ENABLE_WEAPON_SELECTION_FOR_PED", "h,b->", function(h) assert(h == PA) end)
  do -- somebody stands on the nearest place, the till beside them has nobody at it, and the first is still being emptied
    B = { left = 9000, sent = {}, stubborn = true }; shopping({ { 2, 9000, 3 }, { 2, 500, 9 } }); hold(true); l1(); hold(false); bgo(150)
    check(has("asked") or string.find(table.concat(B.sent, " "), "asked", 1, true) ~= nil, "told"); check(not has("thing 1 is next") and not has("till 1 is next") and B.deaf == true, "nobody's till waits while others empty theirs")
    MOD_MENU("rob", false); rgo(5); check(B.deaf == false, "switched off: they can be interrupted again"); MOD_MENU("rob", true)
    B = { left = 9000, sent = {}, stubborn = true }; shopping({ { 2, 9000, 3 } }); hold(true); l1(); hold(false); bgo(60); check(B.deaf == true and store.order_runs == "yes", "an order runs: noted"); start("keep settings"); bgo(5); check(B.deaf == false and store.order_runs == "no" and has("reacts to things again"), "the mod was taken out in the middle of it: put right the next time")
  end
  do -- his wish: whoever is at a till is scared off, and your partner empties it. With a switch, off at first
    O("TASK::TASK_FLEE_PED", "h,h,i32,i32->", function(h, from, how, flags) assert(B.own and h == TELLER and from == PA and how == 5 and flags == 0); assert(not B.guard or B.quits, "no guard on their feet"); did("flees"); B.flees = (B.flees or 0) + 1; if not B.stays then B.fled = NOW_TICK() + 45 end end)
    N["TASK::TASK_FOLLOW_NAV_MESH_TO_COORD"][2] = function(h, b) if h ~= TELLER then did("around"); B.went = true; return end; assert(B.own); assert(not B.guard or B.quits, "no guard on their feet"); did("hides"); B.hides = (B.hides or 0) + 1
      local x, y = buffer.readf32(b, 8), buffer.readf32(b, 12); B.to = { x, y }; if not B.stays then B.spot = if B.short then { 3, 2.4 } else { x, y }; B.fled = NOW_TICK() + 45 end end
    O("TASK::TASK_COWER", "h,i32,h,u32->", function(h, ms, from, how) assert(h == TELLER and ms == -1 and from == PA and how == 0x836941FB); assert(B.spot and here(h) == B.spot[1], "where they are to cower"); did("cowers"); B.cowers = NOW_TICK() end)
    O("SCRIPT::_TRIGGER_ROBBERY_ITEM_EVENT", "u32,i32,i32,h,u32->", function(s, k, i, p, e) assert(B.own and s == SITE and k == 2 and i == 0 and p == PA and e == 0x53D142F1); did("opens"); B.inside = W.shop[1][2] end)
    O("INTERIOR::GET_INTERIOR_AT_COORDS", "v3->i32", function(v) local x, y = string.unpack("<ff", v); if B.nowhere and (math.abs(y) > 0.1 or x > 4 or x < -1) then return 0 end; return if B.wing and x > 3.5 then 6 else 5 end)
    local function own(o, till_x) B = { left = 9000, sent = {}, own = true }; for k, v in o or {} do B[k] = v end; shopping({ { 2, 9000, till_x or 3 } }); MOD_MENU("own_tills", true); if B.quiet then MOD_MENU("debugging", false); bgo(3); table.clear(log) end; hold(true); l1(); hold(false) end
    local function list_of() return table.concat(B.sent, " ") end
    own(); bgo(400); check(list_of() == "hides cowers robs opens" and W.shop[1][2] == 0 and B.still == false and B.deaf == false and has("1 emptied"), "sent off once, then they empty it: " .. list_of())
    check(has("till 0: 3000 came out as a robber"), "and what comes out is in the log")
    check(B.inside == 9000 and has("the drawer of till 0 is told to open"), "the drawer opens once, before the first bundle is out: " .. tostring(B.inside))
    check(not B.flees and B.to ~= nil and math.sqrt((B.to[1] - 3) ^ 2 + B.to[2] ^ 2) >= 2.5 and math.sqrt(B.to[1] ^ 2 + B.to[2] ^ 2) >= 1.5, "they stay in the store, away from the till and your partner"); check(has("cowers now, at their place"), "and cower there")
    own({ wing = true }); bgo(400); check(B.to ~= nil and B.to[1] <= 3.5 and B.cowers ~= nil, "never to a place outside or in another building: " .. tostring(B.to and B.to[1]))
    own({ short = true }); W.shop[1][2] = 60000; bgo(500); check(B.cowers ~= nil and has("short of their place") and string.find(list_of(), "robs", 1, true) ~= nil, "they don't get all the way but are out of the way: they cower there: " .. list_of())
    own({ nowhere = true }); bgo(400); check(list_of() == "flees robs opens" and has("no place to cower in the store"), "no place for it: sent away as before: " .. list_of())
    own({ quiet = true }); bgo(400); check(list_of() == "hides cowers robs opens" and W.shop[1][2] == 0 and B.still == false and B.deaf == false and #log == 0, "Debugging off: the same robbery and not a line in the log: " .. list_of() .. ", " .. #log)
    own({ stays = true }); bgo(900); check(B.hides == 4 and not B.cowers and not string.find(list_of(), "robs", 1, true) and has("won't leave, told 4 times") and has("rob: over") and B.still == false, "one who won't go: nobody grabs them, that till is left alone: " .. list_of())
    own({ out = true }); bgo(700); local money, till = string.find(list_of(), "takes", 1, true), string.find(list_of(), "robs", 1, true); check(money ~= nil and till ~= nil and money < till and W.shop[1][2] == 0, "money on the counter first, then the till: " .. list_of())
    own({ no_robber = true }); bgo(700); check(list_of() == "hides cowers robs opens robs serves" and W.shop[1][2] == 0 and has("came out as a cashier"), "the robber's way does nothing: then the cashier's: " .. list_of())
    own({ guard = true }); bgo(300); check(not B.flees and not B.hides and not string.find(list_of(), "robs", 1, true) and has("a guard stands at it, left alone"), "a guard on their feet isn't sent off: " .. list_of())
    own({ guard = true }); bgo(20); check(has("a guard stands at it, the others first"), "a guard at it: not dropped at once")
    own({ fled = 0 }); bgo(30); check(has("at the tills they hurry by themselves") and W.rate ~= nil and W.rate > 1.12, "in a hurry at the tills without being told: " .. tostring(W.rate)); bgo(400); check(not has("in the hurry they lost") and has("1 emptied"), "and nothing is lost by it")
    do -- a bundle that is on its way into their bag is still found for a moment, and was gone after a second time
      own({ fled = 0 }); bgo(20); local at; for _ = 1, 400 do bgo(1); if W.shop[1][2] == 0 and not at then at = NOW_TICK(); B.pile = { [id(211)] = 0 } elseif W.shop[1][2] < 9000 and not at then B.pile = { [id(210)] = 0 } end; if at and NOW_TICK() == at + 12 then B.pile = nil end; if at and has("rob: over") then break end end
      check(at ~= nil and not has("to the money at till") and not has("somebody empties it") and string.find(list_of(), "takes", 1, true) == nil, "what they put in their bag isn't gone after again: " .. list_of()); check(has("nothing left") and NOW_TICK() - at < 30 * 4, "and no long wait at the end: " .. tostring(at and (NOW_TICK() - at) / 30))
    end
    do -- someone who goes past the other tills, or who takes long to leave: no till is given up while there are others to empty
      local gives, opens, places, cower = N["TASK::_STUFF_ROBBERY_ITEM_FOR_PED"][2], N["SCRIPT::_TRIGGER_ROBBERY_ITEM_EVENT"][2], N["ENTITY::GET_ENTITY_COORDS"][2], N["TASK::TASK_COWER"][2]
      local function past(where, slow) -- where they are, seconds after the order; slow: how long a till takes
        B = { sent = {}, own = true, stays = true }; shopping({ { 2, 21000, 3 }, { 2, 21000, 1.3 }, { 2, 21000, -3 } }); MOD_MENU("own_tills", true); local from, order, pays = NOW_TICK(), {}, nil
        N["ENTITY::GET_ENTITY_COORDS"][2] = function(h) if h == TELLER then return where((NOW_TICK() - from) / 30), 0, 0 end; return places(h) end
        N["TASK::TASK_COWER"][2] = function(h) local x = where((NOW_TICK() - from) / 30); assert(h == TELLER); for _, one in W.shop do assert(math.abs(x - one[3]) >= 2, "never at a till") end end
        N["SCRIPT::_TRIGGER_ROBBERY_ITEM_EVENT"][2] = function() end
        N["TASK::_STUFF_ROBBERY_ITEM_FOR_PED"][2] = function(p, m, s, k, i) assert(p == PA and k == 2 and math.abs(where((NOW_TICK() - from) / 30) - W.shop[i + 1][3]) >= 1.6, "nobody at it any more"); if order[#order] ~= i then table.insert(order, i); pays = { i, NOW_TICK() + slow * 30 } end end
        hold(true); l1(); hold(false); for _ = 1, 1800 do bgo(1); if pays and NOW_TICK() >= pays[2] then W.shop[pays[1] + 1][2] = 0; pays = nil elseif pays and (pays[2] - NOW_TICK()) % 60 == 1 then W.shop[pays[1] + 1][2] -= 1 end; if has("rob: over") then break end end
        N["TASK::_STUFF_ROBBERY_ITEM_FOR_PED"][2], N["SCRIPT::_TRIGGER_ROBBERY_ITEM_EVENT"][2], N["ENTITY::GET_ENTITY_COORDS"][2], N["TASK::TASK_COWER"][2] = gives, opens, places, cower
        return table.concat(order, " "), B.hides or 0 end
      local order, told = past(function(t) return if t < 5 then 3 elseif t < 16 then -3 else 30 end, 8)
      check(has("3 emptied, 0 skipped") and not has("left alone"), "as in his bank: told at one till, then at another: that one is emptied when they are gone: " .. order .. ", told " .. told)
      order, told = past(function(t) return if t < 1 then 3 elseif t < 9 then 3 - (t - 1) * 0.9 else 30 end, 0.5)
      check(has("3 emptied, 0 skipped") and told == 1 and has("is on their way"), "walking past the other tills: not told anew: " .. order .. ", told " .. told)
      order, told = past(function(t) return if t < 17 then -3 else 30 end, 8)
      check(#order == 5 and string.sub(order, 5) == "2" and has("is still there, told 4 times: the others first") and has("3 emptied, 0 skipped"), "takes long to leave: that till comes last: " .. order .. ", told " .. told)
      order, told = past(function() return -3 end, 1)
      check(#order == 3 and not string.find(order, "2", 1, true) and has("won't leave, told 4 times") and has("2 emptied, 1 skipped") and has("rob: over"), "never leaves: the others, then that till is left alone, and the order ends: " .. order .. ", told " .. told)
    end
    do -- two tills, a guard at the first one: the other first, then back when he is gone
      B = { left = 9000, sent = {}, own = true, guard = true }; shopping({ { 2, 9000, 3 }, { 2, 9000, -4 } }); MOD_MENU("own_tills", true)
      local gives, opens = N["TASK::_STUFF_ROBBERY_ITEM_FOR_PED"][2], N["SCRIPT::_TRIGGER_ROBBERY_ITEM_EVENT"][2]; local order, pays = {}, nil
      N["TASK::_STUFF_ROBBERY_ITEM_FOR_PED"][2] = function(p, m, s, k, i) assert(p == PA and k == 2); if order[#order] ~= i then table.insert(order, i) end; pays = { i, NOW_TICK() + 15 } end; N["SCRIPT::_TRIGGER_ROBBERY_ITEM_EVENT"][2] = function() end
      hold(true); l1(); hold(false); for _ = 1, 900 do bgo(1); if pays and NOW_TICK() >= pays[2] then W.shop[pays[1] + 1][2] = 0; if pays[1] == 1 then B.fled = 0; B.guard = false end; pays = nil end end
      check(table.concat(order, " ") == "1 0" and has("2 emptied, 0 skipped"), "a guard at one till: the others first, then that one when nobody is there any more: " .. table.concat(order, " "))
      N["TASK::_STUFF_ROBBERY_ITEM_FOR_PED"][2] = gives; N["SCRIPT::_TRIGGER_ROBBERY_ITEM_EVENT"][2] = opens
    end
    do -- a guard who lies wounded at a till: the game says after a while that they aren't incapacitated, their tasks still say it
      local run_was, mem_was, task = GRAB_RUN, PROMPT_MEMORY, nil
      GRAB_RUN = function(at, a, b, list, c) if task and at == 0x526E340 and WHO_ASKED == TELLER then return 0x754000000 elseif task and at == 0x4DA10F0 and a == 0x9D0 then assert(W.lock == 1); return 0x755000000 end; return run_was(at, a, b, list, c) end
      PROMPT_MEMORY = function(a, size) if task and a >= 0x754000000 and a < 0x755001000 then local b = buffer.create(size)
          if a == 0x75400009C then buffer.writeu32(b, 0, 0x9D0) elseif a == 0x7550003B8 then buffer.writeu32(b, 0, 3) elseif a == 0x755000350 then buffer.writeu32(b, 0, 0x2E0001) elseif a == 0x755000354 then buffer.writeu32(b, 0, 0x210001) elseif a == 0x755000358 then buffer.writeu32(b, 0, task * 0x10000 + 1) else return nil end; return b end; return mem_was(a, size) end
      task = 0x65; own({ guard = true, lies = true }); bgo(900); check(W.shop[1][2] == 0 and has("1 emptied, 0 skipped") and not has("a guard stands at it"), "a guard lies wounded at it: emptied all the same: " .. list_of()); check(has("someone lies wounded at it") and has("tasks 2E 21 65") and not B.flees and not B.hides, "and the log says who lies there")
      task = 0x12; own({ guard = true }); bgo(300); check(W.shop[1][2] == 9000 and has("a guard stands at it, left alone: guard G") and has("tasks 2E 21 12, down: false") and not has("lies wounded"), "one on their feet: still left alone, and the log says who it is: " .. list_of())
      GRAB_RUN, PROMPT_MEMORY = run_was, mem_was
      -- bank 298A7957, 1 January, 14:52: someone knocked out on the floor, told four times to leave, and the till stayed full
      for _, guard in { false, true } do
        OUT_COLD = { [TELLER] = true }; own({ guard = guard or nil, lies = true, stays = true }); bgo(900); check(W.shop[1][2] == 0 and has("1 emptied, 0 skipped") and not B.flees and not B.hides and not B.cowers and not has("is sent off, time") and not has("stands at it"), "someone knocked out at a till, a guard: " .. tostring(guard) .. ": nobody tells them to leave, it is emptied: " .. list_of()); check(has("lies wounded at it") and has("knocked out: true"), "and the log says so")
      end
      OUT_COLD = nil; own({ stays = true }); bgo(100); check(has("the one at till 0 is sent off, time 1") and has("knocked out: false, lying: false"), "and whoever is sent off: the log says how they are")
    end
    do -- what a grab takes: the list of the till in the game's memory, and the mark without which the rest of it stays
      local run_was, mem_was, write_was, D = GRAB_RUN, PROMPT_MEMORY, GRAB_WRITE, nil
      local WORTH, ITEM = { 5000, 5000, 2000, 2000, 2000, 2000 }, { [5000] = 0x0E75D177, [2000] = 0x4D394EFD }
      PROMPT_MEMORY = function(a, size) if not D then return mem_was(a, size) end; local b = buffer.create(size)
        if a == 0x71E0000E4 then buffer.writeu32(b, 0, #WORTH); return b elseif a >= 0x71E0000E8 and a < 0x71E001000 then local n = (a - 0x71E0000E8) // 0x28 + 1; buffer.writeu32(b, 0, if (a - 0x71E0000E8) % 0x28 == 0 then 0x20000 + n elseif D.gone[n] then 5 else 1); return b
        elseif a == BASE + 0xABBE2E8 then ptr(b, 0, if D.other then "0x000000071D000000" else "0x000000071C000000"); return b elseif a == 0x71C000028 then ptr(b, 0, "0x000000071D000000"); return b elseif a == 0x71C000030 then buffer.writeu32(b, 0, 0); return b
        elseif a >= 0x71D000000 and a < 0x71D001000 then buffer.writeu32(b, 0, 0x20000); return b elseif a == 0x71F0003B4 then buffer.writeu8(b, 0, D.mark); return b elseif a == 0x714002298 and NOW_TICK() < D.known then return b end; return mem_was(a, size) end
      GRAB_WRITE = function(at, v, size) if at == 0x71F0003B4 then assert(size == 1); D.mark = v; D.marked = (D.marked or 0) + 1; return end; return write_was(at, v, size) end
      GRAB_RUN = function(at, a, b, list, c) if not D then return run_was(at, a, b, list, c) end
        if at == 0x17AC740 then assert(a == SITE and b == 2); return 0x71E000000 elseif at == 0x134D010 then assert(a == 0x717000000); return if D.no_kind then 0 else 0x71F000000 end
        if at == 0x312470 then PUT_NUMBER(a, ITEM[WORTH[(list - 0x720000000) // 0x1000]]); return 0 end
        if at == 0x2FAE020 then assert(W.lock == 1 and a == 0x714000000 and NUMBER_AT(list) == 64); G.extra = {}; for i = 1, NUMBER_AT(list + 4) do local h = NUMBER_AT(list + 4 + 4 * i); assert(h // 0x20000 == 4 + 32, "an object, of the right age"); local n = h % 0x20000; assert(n ~= G.aim and not D.gone[n], "never one that is gone"); table.insert(G.extra, n) end; return 0 end
        return run_was(at, a, b, list, c) end
      local function grabs(o) B = { sent = {}, own = true, fled = 0, no_robber = true }; shopping({ { 2, 18000, 3 } }); MOD_MENU("own_tills", true); hold(true); l1(); hold(false); bgo(20); W.limit, W.own = 1, 1; D = { gone = {}, mark = 1, grabs = {}, late = 5, known = 0 }; -- late: the game says what kind of grab it is a little after it began
        for k, v in o or {} do D[k] = v end
        for _ = 1, 700 do
          if not G and W.shop[1][2] > 0 and string.find(list_of(), "robs", 1, true) then for n = 1, #WORTH do if not D.gone[n] then G = { i = 0, aim = n, extra = {} }; D.done = NOW_TICK() + 15; D.known = NOW_TICK() + D.late; break end end end
          if G and NOW_TICK() >= D.done then local l = { G.aim }; if D.mark % 64 >= 32 and NOW_TICK() >= D.known then for k = 1, math.min(#G.extra, W.limit - 1) do table.insert(l, G.extra[k]) end end; table.insert(D.grabs, #l); for _, n in l do D.gone[n] = true; W.shop[1][2] -= WORTH[n] end; G = nil end
          bgo(1); if has("rob: over") then break end end; local d = D; G, D = nil, nil; return d end
      local d = grabs(); check(table.concat(d.grabs, " ") == "3 3" and has("2 bundles for") == false and has("3 bundles for 12000") and has("3 bundles for 6000"), "half the drawer in one grab, twice, and each bundle is counted: " .. table.concat(d.grabs, " ")); check(d.mark == 1 and W.limit == 1 and W.own == 1, "what was changed for it is put back: " .. d.mark .. " " .. W.limit .. " " .. W.own)
      check(has("known after 0") and not has("nothing was ever known"), "the kind of grab comes a little later: it waits for that")
      d = grabs({ late = 0 }); check(table.concat(d.grabs, " ") == "3 3" and has("3 bundles for 12000") and has("3 bundles for 6000") and d.mark == 1, "known at once: half the drawer as well: " .. table.concat(d.grabs, " "))
      d = grabs({ late = 99 }); check(table.concat(d.grabs, " ") == "1 1 1 1 1 1" and has("nothing was ever known") and has("1 bundles for 5000") and not d.marked and W.limit == 1, "never known: one at a time, nothing is changed, and the log says so: " .. table.concat(d.grabs, " "))
      d = grabs({ mark = 33 }); check(table.concat(d.grabs, " ") == "3 3" and not d.marked, "a grab that can take several already: left as it is"); d = grabs({ no_kind = true }); check(table.concat(d.grabs, " ") == "1 1 1 1 1 1" and has("without the mark") and has("1 bundles for 5000"), "another kind of grab: one at a time, as before: " .. table.concat(d.grabs, " "))
      d = grabs({ other = true }); check(table.concat(d.grabs, " ") == "1 1 1 1 1 1" and not d.marked, "objects it doesn't know: one at a time, nothing is changed")
      do -- the bag between tills, as in the game on 31 December: each bundle is 5% of a bag, a till 30%, and with the last grab still going on a handover throws what is in their hand on the floor
        local gives, opens, hands = N["TASK::_STUFF_ROBBERY_ITEM_FOR_PED"][2], N["SCRIPT::_TRIGGER_ROBBERY_ITEM_EVENT"][2], N["TASK::_HANDOVER_ITEM_TO_PED"][2]
        LOOT_TAG[0x0E75D177], LOOT_TAG[0x4D394EFD] = 0x57ADE6F1, 0x57ADE6F1
        local real, there = {}, N["ENTITY::DOES_ENTITY_EXIST"][2] -- here their bag is a real one
        for _, n in { "ENTITY::_GET_ENTITY_ATTACHED_AT_SLOT", "ENTITY::_GET_CARRIABLE_ENTITY_CARRY_TYPE", "ENTITY::_GET_INFO_FOR_ITEM_ON_ENTITY", "INVENTORY::_INVENTORY_GET_INVENTORY_ID_FROM_OBJECT" } do real[n] = N[n]; N[n] = was[n] end
        N["ENTITY::DOES_ENTITY_EXIST"][2] = function(h) return there(h) or (h ~= id(0) and W.bags[string.byte(h, 16)] ~= nil) end
        local function rounds(start_at, o) -- start_at: bundles in their bag already
          B = { sent = {}, own = true, fled = 0, no_robber = true }; local at, order, dropped, new = nil, {}, 0, nil
          N["TASK::_STUFF_ROBBERY_ITEM_FOR_PED"][2] = function(p, m, s, k, i) assert(p == PA and k == 2); if at ~= i then at = i; table.insert(order, i); D.gone = {} end; if bag_on(PA, "back") == id(0) then new = NOW_TICK() + 45 end end
          N["SCRIPT::_TRIGGER_ROBBERY_ITEM_EVENT"][2] = function() end
          N["TASK::_HANDOVER_ITEM_TO_PED"][2] = function(a, b, m) if G then dropped += 1 end; table.insert(order, "bag"); return hands(a, b, m) end
          D = { gone = {}, mark = 1, grabs = {}, late = 5, known = 0 }; shopping({ { 2, 18000, 3 }, { 2, 18000, 3.2 }, { 2, 18000, 3.4 } }, o); MOD_MENU("own_tills", true); W.bags = { [50] = { on = PA, at = "back", show = true, loot = { { 0x4D394EFD, start_at } } } }
          hold(true); l1(); hold(false); W.limit, W.own = 1, 1
          for _ = 1, 2500 do
            if new and NOW_TICK() >= new then new = nil; W.bags[60 + #order] = { on = PA, at = "back", show = true, loot = {} } end
            if at and not G and W.shop[at + 1][2] > 0 then for n = 1, #WORTH do if not D.gone[n] then G = { i = at, aim = n, extra = {} }; D.done = NOW_TICK() + 25; D.known = NOW_TICK() + D.late; break end end end
            if G and NOW_TICK() >= D.done then local l = { G.aim }; if D.mark % 64 >= 32 then for k = 1, math.min(#G.extra, W.limit - 1) do table.insert(l, G.extra[k]) end end; for _, n in l do D.gone[n] = true; W.shop[at + 1][2] -= WORTH[n] end; G = nil end
            bgo(1); if has("rob: over") then break end end
          local all, most = 0, 0; for _, g in W.bags do local n = 0; for _, x in g.loot do n += x[2] end; all += n; most = math.max(most, n) end
          G, D = nil, nil; return table.concat(order, " "), dropped, all, most end
        local order, dropped, all, most = rounds(13)
        check(string.find(order, "^%d bag %d %d") ~= nil and has("handing you the bag, they have: back 95.0%"), "95% after a till: you get the bag before the next one: " .. order); check(all == 13 + 18 and dropped == 0 and not has("had no bag to go into"), "and all of it is in a bag: " .. all .. ", dropped: " .. dropped)
        order, dropped, all, most = rounds(9); check(string.find(order, "^%d %d bag %d") ~= nil and dropped == 0, "the bag gets full in the middle of a till: that till first, nothing thrown on the floor: " .. order .. ", dropped: " .. dropped); check(all == 9 + 18 and not has("had no bag to go into"), "and all of it is in a bag as well: " .. all)
        order, dropped, all, most = rounds(2); check(string.find(order, "bag", 1, true) ~= nil == false or string.find(order, "^%d %d %d bag") ~= nil, "less than 95%: they keep it and go on: " .. order)
        order, dropped, all, most = rounds(13, { refuses = true }); check(not string.find(order, "bag", 1, true) and has("3 emptied") and all == 13 + 18 and not has("had no bag to go into"), "you have no room: they go on, and nothing is lost: " .. order .. ", " .. all)
        for n, f in real do N[n] = f end; N["ENTITY::DOES_ENTITY_EXIST"][2] = there
        LOOT_TAG[0x0E75D177], LOOT_TAG[0x4D394EFD] = nil, nil; N["TASK::_STUFF_ROBBERY_ITEM_FOR_PED"][2], N["SCRIPT::_TRIGGER_ROBBERY_ITEM_EVENT"][2], N["TASK::_HANDOVER_ITEM_TO_PED"][2] = gives, opens, hands
      end
      GRAB_RUN, PROMPT_MEMORY, GRAB_WRITE = run_was, mem_was, write_was
    end
    own({ no_robber = true, fled = 0 }, 9); bgo(100); check(string.find(list_of(), "^walks") ~= nil and has("a place at till 0") and not B.flees and not B.hides, "a till further away: to a place on the floor at it: " .. list_of())
    own(); bgo(20); MOD_MENU("rob", false); bgo(5); check(B.still == false and B.deaf == false, "stopped in between: they can react to things again"); MOD_MENU("rob", true)
    B = { left = 9000, sent = {} }; shopping({ { 2, 9000, 3 } }); MOD_MENU("own_tills", false); hold(true); l1(); hold(false); bgo(60); check(list_of() == "empties", "switched off: the tellers do it, as before: " .. list_of())
  end
  for n in was do N[n] = was[n] end; S_DONE = true
end

-- a bank with several tills, as it went in the game on 29 December: they are 2 m apart, the bundles lie in stacks and are called something
-- else every frame, and a bag is out 1.5 s after it was asked for, unless they are told to do something else before that
do
  local was, V = {}, nil
  local function O(name, sig, f) was[name] = N[name] or false; N[name] = { if N[name] then N[name][1] else sig, f } end
  local function clerk(i) return id(230 + i) end
  local function clerk_of(h) for i in V.clerks do if h == clerk(i) then return i end end; return nil end
  local function till_x(i) return W.shop[i + 1][3] end
  local function lying(h) for _, b in V.lies do if b.h == h and b.named == NOW_TICK() then return b end end; return nil end
  local function where(h) if h == PA then return V.x, V.y, 0 elseif h == ME then return 7, -4, 0 end; local i = clerk_of(h); if i then return till_x(i), 0.9, 0 end; local b = lying(h); if b then return b.x, b.y, b.z end; return 0, 0, 0 end
  local function there(h) return h == PA or h == ME or clerk_of(h) ~= nil or lying(h) ~= nil or (W.bags[50] ~= nil and h == id(50)) end
  O("ENTITY::GET_ENTITY_COORDS", "", where); O("ENTITY::DOES_ENTITY_EXIST", "", there); O("ENTITY::IS_ENTITY_DEAD", "", function() return false end)
  O("SCRIPT::_GET_ENTITY_FIXTURE_TRANSFORM", "", function(s, k, i, h, b) assert(s == SITE and k == 2); FIX_X = till_x(i); buffer.writef32(b, 8, FIX_X); return true end)
  O("ENTITY::_GET_ENTITIES_NEAR_POINT", "", function(at, r, _, kind) V.set = {}; local x, y = string.unpack("<ff", at)
    local function add(h) local hx, hy = where(h); if math.sqrt((hx - x) ^ 2 + (hy - y) ^ 2) <= r then table.insert(V.set, h) end end
    if kind == 1 then add(ME); add(PA); for i in V.clerks do add(clerk(i)) end end
    if kind == 3 then for _, b in V.lies do if b.named ~= NOW_TICK() then V.names += 1; b.h, b.named = string.pack("<I4I4I8", 5000 + V.names, 0, 0), NOW_TICK() end; add(b.h) end end; return #V.set end)
  O("ITEMSETS::GET_INDEXED_ITEM_IN_ITEMSET", "i32,i32->i32", function(i) return 900 + i end); O("MISC::_DOES_ITEM_HAVE_VALID_BASE", "i32->b", function() return true end); O("MISC::_GET_ENTITY_FROM_ITEM", "i32->h", function(i) return V.set[i - 899] end)
  O("ENTITY::GET_ENTITY_MODEL", "h->u32", function(h) local b = lying(h); return if not b then 0xBA6 elseif b.model then b.model elseif b.worth == 5000 then 0x171950A2 else 0x30122F21 end)
  O("ENTITY::_GET_OBJECT_ITEM_HASH", "h->i32", function(h) local b = lying(h); return if not b then 0 elseif b.item then b.item elseif b.worth == 5000 then 0x0E75D177 else 0x4D394EFD end)
  O("ENTITY::_GET_LEFTOVER_LOOT_CASH_AMOUNT", "h->i32", function() return -1 end); O("ENTITY::IS_ENTITY_ATTACHED", "h->b", function() return false end); O("ENTITY::IS_ENTITY_A_PED", "h->b", function(h) return h == ME or h == PA or clerk_of(h) ~= nil end)
  O("PED::IS_PED_HUMAN", "h->b", function() return true end); O("PED::IS_PED_INCAPACITATED", "h->b", function() return false end); O("PED::IS_PED_FATALLY_INJURED", "h->b", function() return false end)
  O("PED::GET_PED_RELATIONSHIP_GROUP_HASH", "h->u32", function() return "CIVMALE" end); O("PED::_GET_PED_ROLE", "h->u32", function() return 0 end); O("WEAPON::IS_PED_ARMED", "", function() return false end)
  O("PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS", "h,b->", function() end); O("ENTITY::SET_ENTITY_NO_COLLISION_ENTITY", "h,h,b->", function() end); O("ENTITY::_REMOVE_ALL_NO_COLLISION_ENTITIES", "h->", function(h) assert(h == PA) end); O("WEAPON::_ENABLE_WEAPON_SELECTION_FOR_PED", "h,b->", function(h) assert(h == PA) end)
  O("STREAMING::REQUEST_ANIM_DICT", "u32->", function() end); O("STREAMING::HAS_ANIM_DICT_LOADED", "u32->b", function() return true end); O("STREAMING::DOES_ANIM_DICT_EXIST", "u32->b", function() return false end)
  O("TASK::PLAY_ENTITY_SCRIPTED_ANIM", "h,buf->", function(p) assert(p == PA) end); O("TASK::TASK_TURN_PED_TO_FACE_COORD", "h,v3,i32->", function(p) assert(p == PA) end)
  -- the floor is at -1, the counter goes 0.4 m to both sides of the tills and up to 0
  O("SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE", "v3,v3,i32,h,i32->i32", function(a, b) local x, y, z = string.unpack("<fff", a); local x2, y2, z2 = string.unpack("<fff", b); V.hit = nil
    if x == x2 and y == y2 then if math.abs(y) > 0.4 and z > -1 and z2 <= -1 then V.hit = { x, y, -1 } end; return 9 end
    V.probe = { x2, y2 }; for k = 0, 50 do local t = k / 50; local ny, nz = y + (y2 - y) * t, z + (z2 - z) * t; if math.abs(ny) < 0.4 and nz < -0.01 then V.hit = { x + (x2 - x) * t, ny, nz }; break end end; return 9 end)
  O("SHAPETEST::GET_SHAPE_TEST_RESULT", "i32,buf,buf,buf,buf,b->i32", function(_, h, to) buffer.writei32(h, 0, if V.hit then 1 else 0); if V.hit then for k = 1, 3 do buffer.writef32(to, k * 4 - 4, V.hit[k]) end end; return 2 end)
  O("ENTITY::GET_ENTITY_SPEED", "h->f32", function(h) return if h == PA and V.way then 3 else 0 end)
  O("TASK::TASK_GO_STRAIGHT_TO_COORD", "", function(p, x) local b = buffer.create(4); buffer.writeu32(b, 0, x); assert(p == PA and math.abs(buffer.readf32(b, 0) - V.probe[1]) < 0.001, "to where was looked last"); V.asked = nil; V.way = { V.probe } end)
  O("TASK::TASK_FOLLOW_NAV_MESH_TO_COORD", "h,buf->", function(p, b) assert(p == PA); local x, y = buffer.readf32(b, 8), buffer.readf32(b, 12); V.asked = nil; V.way = if (y > 0) == (V.y > 0) then { { x, y } } else { { 0, if V.y > 0 then 1 else -1 }, { 0, if y > 0 then 1 else -1 }, { x, y } } end)
  O("TASK::GET_SCRIPT_TASK_STATUS", "", function(h, t, u) if t == 0x69 then assert(h == PA); return if V.asked then 1 else 7 end; return was["TASK::GET_SCRIPT_TASK_STATUS"][2](h, t, u) end)
  O("TASK::CLEAR_PED_TASKS", "", function(h) if h == PA then V.asked, V.way = nil, nil end end)
  O("TASK::_STUFF_ROBBERY_ITEM_FOR_PED", "", function(p, m, s, k, i, a) assert(k == 2)
    if p == PA then local b = lying(a); assert(m == 2 and b, "only for money that lies there"); table.insert(V.asks, { told = i, lies = b.till }); V.asked = NOW_TICK(); V.off = V.pulls and #V.asks <= V.pulls; local gap = till_x(i) + (V.gap or 0); V.way = if V.off then { { gap, V.y }, { gap, 1 }, { till_x(i), 1 } } else nil; return end
    assert(m == 1 and p == clerk(i)); local c = V.clerks[i]; c.told += 1; if #c.gives > 0 and not c.at then c.at = NOW_TICK() + 90 end end)
  O("ENTITY::SET_ENTITY_AS_MISSION_ENTITY", "h,b,b->", function(h) assert(lying(h)) end)
  O("ENTITY::DELETE_ENTITY", "buf->", function(b) local one = lying(buffer.readstring(b, 0, 16)); assert(one, "only what lies there"); table.remove(V.lies, table.find(V.lies, one)); table.insert(V.taken, { till = one.till, at = NOW_TICK(), left = W.shop[one.till + 1][2], fell = V.last_fall, worth = one.worth }) end)
  local function vgo(n) for _ = 1, n do local now = NOW_TICK()
    for i, c in V.clerks do if c.at and now >= c.at and #c.gives > 0 then local worth = table.remove(c.gives, 1); W.shop[i + 1][2] -= worth; c.at = now + 42; V.last_fall = now; table.insert(V.falls, { at = now + 30, till = i, worth = worth }) end end -- on the counter a second after it left the till
    for k = #V.falls, 1, -1 do local f = V.falls[k]; if now >= f.at then table.remove(V.falls, k); V.high[f.till] = (V.high[f.till] or 0) + 1; table.insert(V.lies, { x = till_x(f.till) + 0.15, y = -0.1, z = 0.015 * V.high[f.till], worth = f.worth, till = f.till }) end end
    if V.asked and not W.bags[50] and now >= V.asked + 45 and (not V.off or not V.there or not V.way) then W.bags[50] = { on = PA, at = "back", loot = {}, show = true } end
    local to = V.way and V.way[1]; if to then local dx, dy = to[1] - V.x, to[2] - V.y; local far = math.sqrt(dx ^ 2 + dy ^ 2); if far <= 0.1 then V.x, V.y = to[1], to[2]; table.remove(V.way, 1); if #V.way == 0 then V.way = nil end else V.x += dx / far * 0.1; V.y += dy / far * 0.1 end end
    if V.y > 0.4 then V.behind = true end
    run(1 / 30) end end
  local FULL_TILL = { 5000, 5000, 5000, 2000, 2000, 2000 }
  local function bank(gives, o, bags) V = { x = 7, y = -3, lies = {}, falls = {}, high = {}, taken = {}, asks = {}, names = 0, clerks = {} }; for k, v in o or {} do V[k] = v end
    local tills = {}; for i, g in gives do V.clerks[i - 1] = { told = 0, gives = table.clone(g) }; table.insert(tills, { 2, 21000, 2 + i * 2 }) end
    shopping(tills, { bags = bags or {} }); local function press(on) W.buttons.DPAD_RIGHT = on or nil; vgo(5); GAME_MENU(on); W.fx = on or nil; vgo(5) end; press(true); crims(vgo, "TRIANGLE"); press(false) end
  local function own_bag() return { [50] = { on = PA, at = "back", loot = {}, show = true } } end
  local function in_bag() return if W.bags[50] then #W.bags[50].loot else 0 end
  local function order() local l = {}; for _, t in V.taken do table.insert(l, t.till .. ":" .. t.worth) end; return table.concat(l, " ") end
  local function noted() local l, all = {}, 0; for _, line in log do local t = string.match(line, "tills: a bundle of %d+ at till (%d+)"); if t then l[tonumber(t)] = (l[tonumber(t)] or 0) + 1; all += 1 end end; return l, all end
  local function sum() return string.format("noted %d, taken %d, in the bag %d, asked %d, left lying %d, behind the counter %s: %s", select(2, noted()), #V.taken, in_bag(), #V.asks, #V.lies, tostring(V.behind == true), order()) end

  bank({ {}, {}, FULL_TILL, FULL_TILL }, nil, own_bag()); vgo(2400) -- tills 0 and 1 stay full, as in the game
  local at, all = noted(); check(at[0] == nil and at[1] == nil and at[2] == 6 and at[3] == 6, "a bundle belongs to the till it lies at, not to the one next to it: " .. sum())
  check(all == 12 and #V.taken == 12, "a stack: every bundle is noted once, though it is called something else each frame, and all are taken: " .. sum())
  check(V.taken[1].left == 0, "they wait until the pile is full: " .. sum())
  local changes = 0; for k = 2, #V.taken do if V.taken[k].till ~= V.taken[k - 1].till then changes += 1 end end; check(changes == 1, "one pile after the other, all of it: " .. sum())
  check(V.clerks[2].told == 1 and V.clerks[3].told == 1, "who is emptying a till isn't told again in the middle of it")
  check(not V.behind and in_bag() == 12 and has("rob: over"), "never behind the counter, and all of it is in the bag: " .. sum())
  bank({ { 5000, 5000, 5000, 2000 } }, nil, own_bag()); vgo(900)
  check(#V.taken == 4 and V.taken[1].at - V.last_fall > 80 and V.taken[1].at - V.last_fall < 300, "a teller who stops half way: what lies there is taken after a moment: " .. sum())
  bank({ FULL_TILL }); vgo(1800)
  check(in_bag() == 6 and not V.behind, "no bag at first: it is asked for, comes out, and the money ends up in it: " .. sum())
  check(#V.asks == 1, "the bag gets the 1.5 s it needs, so once is enough: " .. sum())
  bank({ {}, {}, FULL_TILL, FULL_TILL }, { pulls = 99, gap = 8 }); vgo(2400) -- the way round the counter is far
  check(not V.behind, "asking for the bag never takes them behind the counter: " .. sum())
  check(in_bag() == 12, "the game walks them off while the bag is asked for: they come back, and it isn't lost: " .. sum())
  bank({ {}, {}, FULL_TILL, FULL_TILL }, { pulls = 4, gap = 2.5, there = true }); vgo(2400) -- as in the log of 1.12.54: near, no bag the first four times, then one at once
  check(not V.behind, "nor when the way round is right next to the till: " .. sum())
  check(in_bag() == 12 and has("they were going around the counter"), "four times without a bag, then one: nothing is lost: " .. sum())
  bank({ FULL_TILL, FULL_TILL, FULL_TILL, FULL_TILL }); vgo(2700)
  check(in_bag() == 20 or in_bag() == 24, "more than fits in one bag: it is full, and nothing is taken that has no place: " .. sum())
  do -- a piece of jewellery next to a till that was just emptied (CF5C8196, 1 January): it has a size too, but it is no money
    LOOT_TAG[0x961EDE90], LOOT_TAG[0xFAEF2A6A] = 0x3F31C960, 0x57ADE6F1
    local function gem() return { x = 4.4, y = -0.2, z = 0.02, worth = 1900, till = 0, model = 0x41BA7EF0, item = 0x961EDE90 } end
    bank({ FULL_TILL }, { lies = { gem() } }, own_bag()); vgo(1800)
    check(#V.taken == 6 and #V.lies == 1 and V.lies[1].item == 0x961EDE90, "jewellery at a till isn't money: all the bundles are taken, the piece stays: " .. sum()); check(not has("item 961EDE90 of size 1900, money -1, attached false: money"), "and it isn't noted as money")
    bank({ FULL_TILL }, { pulls = 99, gap = 2.5, lies = { gem() } }); vgo(2400)
    check(not has("m away, item 961EDE90"), "without a bag they never go for it either: " .. sum())
    bank({ FULL_TILL }, { lies = { { x = 4.4, y = -0.2, z = 0.02, worth = 5000, till = 0, model = 0x5150, item = 0xFAEF2A6A } } }, own_bag()); vgo(1800)
    check(#V.taken == 7 and #V.lies == 0, "marked bills that look different are still money: " .. sum())
    LOOT_TAG[0x961EDE90], LOOT_TAG[0xFAEF2A6A] = nil, nil
  end
  do -- the bundle they go for glows, one at a time, though they lie in a stack
    local LIT, ALONE, most, lights, missed, ran, runs = nil, {}, 0, {}, 0, GRAB_RUN, 0
    O("GRAPHICS::_SET_HIGHLIGHT_FOR_ENTITY", "h,b,v3->", function(h, on) local b = lying(h); assert(b, "only money, by the name it has now"); b.lit = on or nil; if on then lights[b] = true end; runs += 1 end)
    O("PLAYER::IS_SPECIAL_ABILITY_ACTIVE", "h,i32->b", function() return false end); O("ENTITY::_PREVENT_ENTITY_INTERACTION", "h,b->", function(h, on) ALONE[lying(h)] = on or nil end); O("GRAPHICS::_REMOVE_ENTITY_FROM_ENTITY_MASK", "h->", function(h) assert(ALONE[lying(h)]) end)
    GRAB_RUN = function(at, a, b, list, c) if at == 0x17AC740 then return 0 elseif at == 0x526E340 and lying(WHO_ASKED) then return 0 elseif at == 0xC51680 then return 0 end; return ran(at, a, b, list, c) end
    bank({ {}, {}, FULL_TILL, FULL_TILL }, nil, own_bag()); MOD_MENU("glow_things", true)
    for _ = 1, 2400 do local before = #V.taken; local was_lit = {}; for _, b in V.lies do if b.lit then table.insert(was_lit, b) end end; vgo(1); local now = 0; for _, b in V.lies do if b.lit then now += 1 end end; most = math.max(most, now); if #V.taken > before and #was_lit ~= 1 then missed += 1 end end
    local all = 0; for _ in lights do all += 1 end
    check(#V.taken == 12 and most == 1, "money on the counter: the bundle they go for glows, never two: " .. most .. ", " .. sum()); check(missed == 0 and all >= 2, "one glows whenever something is taken: " .. missed .. " missed, " .. all .. " lit")
    local left = 0; for _, b in V.lies do if b.lit then left += 1 end end; check(left == 0 and has("glow: on the money at till") and not has("turned off:"), "and none is left lit: " .. left); MOD_MENU("glow_things", false); GRAB_RUN = ran
  end
  for n, f in was do N[n] = f or nil end; V = nil
end

-- the glow in a store: the till or the display case they go for, one at a time. As in the game a prop is called something else every frame,
-- a case is full of things that are no part of it, and the game itself says which case or till a prop belongs to
do
  local was, V, F, LIT, SET, real_run, real_mem = {}, nil, nil, {}, 0, GRAB_RUN, PROMPT_MEMORY
  local function O(name, sig, f) was[name] = N[name] or false; N[name] = { if N[name] then N[name][1] else sig, f(N[name] and N[name][2]) } end
  local function prop(h) for _, p in V.props do if p.h == h and p.named == NOW_TICK() then return p end end; return nil end
  local function lights(h) return prop(h) or ((h == CAR or h == VAN) and { of = "car" } or nil) end -- with the menu open the car glows as well, as before
  O("ENTITY::_GET_ENTITIES_NEAR_POINT", "", function(old) return function(at, r, set, kind) V.set = nil; if kind ~= 3 then return old(at, r, set, kind) end
    V.looks += 1; V.set = {}; local x, y, z = string.unpack("<fff", at); for _, p in V.props do if p.named ~= NOW_TICK() then V.names += 1; p.h, p.named = string.pack("<I4I4I8", 9000 + V.names, 0, 0), NOW_TICK() end
      if math.sqrt((p.x - x) ^ 2 + y ^ 2 + (p.z - z) ^ 2) <= r then table.insert(V.set, p.h) end end; return #V.set end end)
  O("ITEMSETS::GET_INDEXED_ITEM_IN_ITEMSET", "", function(old) return function(i, set) return if V.set then 900 + i else old(i, set) end end); O("MISC::_DOES_ITEM_HAVE_VALID_BASE", "", function(old) return function(i) return V.set ~= nil or old(i) end end); O("MISC::_GET_ENTITY_FROM_ITEM", "", function(old) return function(i) return if V.set then V.set[i - 899] else old(i) end end)
  O("ENTITY::DOES_ENTITY_EXIST", "", function(old) return function(h) local n = string.unpack("<I4", h); if n > 9000 and string.sub(h, 5) == string.rep("\0", 12) then return prop(h) ~= nil end; return old(h) end end); O("ENTITY::GET_ENTITY_COORDS", "", function(old) return function(h, ...) local p = prop(h); if p then return p.x, 0, p.z end; return old(h, ...) end end)
  O("ENTITY::GET_ENTITY_MODEL", "", function(old) return function(h) return if prop(h) then 0xCA5E else old(h) end end); O("ENTITY::IS_ENTITY_ATTACHED", "h->b", function() return function() return false end end)
  O("ENTITY::_GET_OBJECT_ITEM_HASH", "h->i32", function() return function() return 0 end end); O("ENTITY::_GET_LEFTOVER_LOOT_CASH_AMOUNT", "h->i32", function() return function() return -1 end end)
  O("GRAPHICS::_SET_HIGHLIGHT_FOR_ENTITY", "h,b,v3->", function() return function(h, on, v) local p, r, g, b = lights(h), string.unpack("<fff", v); assert(p and p.of, "only a till or a case, by the name it has now"); assert(not on or (r > g * 2 and b > g), "pink"); if p.of == "car" then F.car = on or nil; return end; LIT[p.of] = on or nil; SET += 1 end end)
  O("PLAYER::IS_SPECIAL_ABILITY_ACTIVE", "h,i32->b", function() return function(_, k) return F.focus == true and k == 1 end end)
  O("ENTITY::_PREVENT_ENTITY_INTERACTION", "h,b->", function() return function(h, on) F.alone[lights(h).of] = on or nil end end)
  O("GRAPHICS::_REMOVE_ENTITY_FROM_ENTITY_MASK", "h->", function() return function(h) local p = lights(h); assert(F.alone[p.of], "first on the list, then the colour off"); F.pink[p.of] = nil end end)
  O("GRAPHICS::_ADD_ENTITY_TO_ENTITY_MASK_WITH_INTENSITY", "h,i32,f32->", function() return function(h, channel, much) assert(channel == 5 and much > 0.4 and much < 0.95); F.pink[lights(h).of] = much end end)
  -- each case has a place of its own in memory here, 0x1000 apart, and reads like the one the other checks know
  local function code(of) local k, i = string.match(of, "(%d+):(%d+)"); return (if k == "11" then 0x719000000 else 0x71E000000) + tonumber(i) * 0x1000 end
  local function plain(a) return if a >= 0x719000000 and a < 0x719010000 then 0x719000000 + a % 0x1000 else a end
  GRAB_RUN = function(at, a, b, list, c)
    if at == 0x17AC740 then if a == 0 then local p = prop(WHOSE); assert(W.lock == 1 and p, "asked about a prop that is there, under the lock"); return if p.of then code(p.of) else 0 end; assert(a == SITE); if b == 11 then real_run(at, a, b, list, c) end; return code(b .. ":" .. c) end
    if at == 0x3446EA0 then return if W.at and W.at[1] == 11 then code("11:" .. W.at[2]) else 0x719999000 end
    if at == 0x526E340 and lights(WHO_ASKED) then return 0 elseif at == 0xC51680 then V.asked = lights(WHO_ASKED); return if V.asked then 0x690000000 else 0
    elseif at == 0x2800D50 then assert(a == 0x690000000 and W.lock == 1, string.format("the list is read under the lock: %X, %s", a, tostring(W.lock))); return if F.alone[V.asked.of] then 1 else 0 elseif at == 0x25D40F0 then assert(a == 0x760000000 and b == 7); F.slot += 1; return 0 end
    return real_run(at, plain(a), b, list, c) end
  PROMPT_MEMORY = function(a, size) if a == 0x690000028 then return nil elseif a == 0x7FFFF4F80000 + 0x9AAE570 then local b = buffer.create(size); ptr(b, 0, "0x0000000760000000"); return b end; return real_mem(plain(a), size) end
  local function glow(list, o, missing) LIT, SET, F, V = {}, 0, { alone = {}, pink = {}, slot = 0 }, { props = {}, names = 0, looks = 0 }; local n = {}
    for _, t in list do n[t[1]] = (n[t[1]] or -1) + 1; local of = t[1] .. ":" .. n[t[1]]; if not missing then table.insert(V.props, { x = t[3] + 0.3, z = -0.2, of = of }) end; for k = 1, 30 do table.insert(V.props, { x = t[3] + k / 100, z = 0 }) end end -- rings, nearer to its place than the case itself
    shopping(list, o); MOD_MENU("glow_things", true); rgo(5) end
  local function lit() local l = {}; for of in LIT do table.insert(l, of) end; return table.concat(l, " ") end
  local function marks() return next(F.alone) ~= nil or next(F.pink) ~= nil end
  local function order() hold(true); l1(); hold(false) end
  local function fresh() return { { 11, 3, 7 }, { 11, 0, 4 }, { 11, 2, 5 }, { 2, 100, 20 } } end

  glow(fresh(), { slow = 4 }); check(lit() == "" and SET == 0, "no order: nothing glows"); hold(true); check(lit() == "" and SET == 0, "the menu alone: nothing in the store glows"); l1(); hold(false)
  local seen, goes, wrong, gaps, last = {}, {}, nil, 0, nil
  for _ = 1, 600 do rgo(1); local now = lit(); if string.find(now, " ", 1, true) then wrong = "two at once: " .. now end; if now ~= "" and now ~= last then last = now; table.insert(seen, now) end
    if W.at and W.task then local at = W.at[1] .. ":" .. W.at[2]; if goes[#goes] ~= at then table.insert(goes, at) end; if now ~= at then gaps += 1 end end end
  check(#goes >= 2 and table.concat(seen, ",") == table.concat(goes, ","), "what glows is what they go for, in the same order: " .. table.concat(seen, ",") .. " / " .. table.concat(goes, ",")); check(wrong == nil, tostring(wrong)); check(gaps <= 2 * #goes, "and without a break, though its name changes in every frame: " .. gaps)
  check(has("rob: over") and lit() == "" and not marks(), "over: off, and off focus mode's list: " .. lit()); check(has("glow: on case 2") and has("glow: off case 2") and not has("nothing to switch off"), "and the log says so"); local n = SET; rgo(60); check(SET == n, "left alone from then on")
  glow({ { 2, 100, 3 } }, { slow = 10 }); order(); rgo(30); check(lit() == "2:0" and has("glow: on till 0"), "a till: the same: " .. lit()); local said = 0; for _, l in log do if string.find(l, "glow: on till 0", 1, true) then said += 1 end end; check(said == 1, "said once: " .. said)
  order(); rgo(5); check(lit() == "" and not marks() and has("you told them to stop"), "you stop them: off")
  glow(fresh(), { slow = 10 }); order(); rgo(30); check(lit() == "11:2", "at a case: " .. lit()); MOD_MENU("glow_things", false); rgo(5); check(lit() == "" and not marks() and not has("rob: over"), "switched off meanwhile: off, and they go on")
  glow(fresh(), { slow = 10 }); order(); rgo(30); W.cut = true; rgo(5); check(lit() == "", "a cutscene: off"); W.cut = nil; rgo(5)
  glow(fresh(), { slow = 10 }); F.focus = true; order(); rgo(30); check(lit() == "11:2" and F.alone["11:2"] and F.pink["11:2"], "in focus mode: painted pink"); n = F.slot; rgo(5); check(F.slot == n + 5, "the pink is put in its slot once every frame: " .. F.slot - n); hold(true); rgo(3); n = F.slot; rgo(5); check(F.car and F.pink.car and F.pink["11:2"] and F.slot == n + 5, "the menu open: the car glows as well, both pink, and still once a frame: " .. F.slot - n); hold(false); F.focus = false; rgo(2); check(next(F.pink) == nil and lit() == "11:2", "out of it: the usual glow only"); order(); rgo(5); check(not marks() and lit() == "", "and all off at the end")
  glow(fresh(), { slow = 10 }); order(); rgo(30); hold(true); rgo(3); check(PICTURE_CLOCK == true, "the menu open while something of theirs glows: its wave keeps its speed"); hold(false); rgo(3); check(PICTURE_CLOCK == false, "and the clock is left alone after it")
  glow(fresh(), { slow = 10 }); order(); rgo(30); V.props[1 + 31 * 2].x += 0.4; rgo(40); check(lit() == "11:2", "its thing was moved a bit: found again: " .. lit()); order(); rgo(5); check(lit() == "", "and off after it")
  glow(fresh(), { slow = 10 }, true); order(); rgo(150); local told = 0; for _, l in log do if string.find(l, "glow: no thing found for case 2, 60 near it, 0000CA5E 0.01 m", 1, true) then told += 1 end end; check(SET == 0 and told == 1, "nothing there belongs to the case: nothing else is lit, said once: " .. told); check(V.looks < 90, "and it isn't looked for in every frame: " .. V.looks); check(not has("rob: over"), "they rob all the same")
  glow(fresh(), { slow = 2 }); MOD_MENU("glow_things", false); rgo(3); order(); rgo(300); check(SET == 0 and not marks() and has("rob: over"), "switched off: nothing is ever lit")
  check(not has("turned off:"), "and the glow turns nothing off")
  GRAB_RUN, PROMPT_MEMORY = real_run, real_mem; for name, f in was do N[name] = f or nil end; V = nil
end

-- the survey: two places with a store, one of them never loads
do
  local mem, home = PROMPT_MEMORY, nil
  PROMPT_MEMORY = function(a, size, ...)
    local b = buffer.create(size)
    if a == 0x7FFFF4F80000 + 0x9E25070 then buffer.writeu32(b, 0, 1); return b elseif a == 0x7FFFF4F80000 + 0x9E25078 then buffer.writeu32(b, 0, 0x50000000); buffer.writeu32(b, 4, 7); return b end
    if a >= 0x750000000 and a < 0x750001000 then local o = a - 0x750000000; if o == 0 then for k = 0, 15 do buffer.writeu8(b, k, if k < 3 then k + 1 else 0x80) end elseif (o - 0x10) % 0xD0 == 0 then buffer.writeu32(b, 0, 11 + (o - 0x10) // 0xD0) end; return b end
    return mem and mem(a, size, ...) or nil end
  seat(); local was = {}; for _, n in { "SCRIPT::_GET_ENTITY_FIXTURE_TYPE_COUNT", "SCRIPT::_GET_FIXTURE_ROBBERY_INFO", "SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE", "SHAPETEST::GET_SHAPE_TEST_RESULT", "SCRIPT::_GET_ENTITY_FIXTURE_TRANSFORM", "ENTITY::GET_ENTITY_COORDS" } do was[n] = N[n] end
  -- the store: its floor at -4, the counter 1.6 m around the till at x 1110 at -3, the map's point up at 5
  local hit, FLOOR, ignored, filled = nil, true, false, 0
  N["PLAYER::SET_EVERYONE_IGNORE_PLAYER"] = { "h,b->", function(h, on) assert(h == ME); ignored = on end }
  N["PED::INSTANTLY_FILL_PED_POPULATION"] = { "->", function() filled += 1 end }
  N["INTERIOR::GET_INTERIOR_AT_COORDS"] = { "v3->i32", function(v) return if string.unpack("<f", v) < 1112.5 then 7 else 0 end }
  N["SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE"] = { "v3,v3,i32,h,i32->i32", function(a, b) local x, y, z = string.unpack("<fff", a); local _, _, z2 = string.unpack("<fff", b); hit = nil
    local top = if math.sqrt((x - 1110) ^ 2 + y ^ 2) < 1.7 and x >= 1110 then -3 else -4
    if FLOOR and z2 < z - 1 and z2 <= top then hit = { x, y, top } end; return 9 end }
  N["SHAPETEST::GET_SHAPE_TEST_RESULT"] = { "i32,buf,buf,buf,buf,b->i32", function(id, h, to) buffer.writei32(h, 0, if hit then 1 else 0); if hit then for k = 1, 3 do buffer.writef32(to, k * 4 - 4, hit[k]) end end; return 2 end }
  N["SCRIPT::_GET_ENTITY_FIXTURE_TRANSFORM"] = { "u32,i32,i32,h,buf->b", function(s, k, i, h, b) buffer.writef32(b, 8, if k == 2 then 1110 else 1116); buffer.writef32(b, 12, 0); buffer.writef32(b, 16, -3); return true end }
  local at, frozen, safe, places = { 0, 0, 0 }, false, false, 0
  N["MISC::_GET_DISCOVERABLE_LOCATION_ATTRIBUTE_AS_INT"] = { "u32,u32->i32", function(i) return ({ [11] = 0x111, [12] = 0, [13] = 0x333 })[i] end }
  N["MISC::_GET_DISCOVERABLE_LOCATION_ATTRIBUTE_HASH"] = { "u32,u32->u32", function(i) return if i == 11 then 0xB8650D01 else i end }; local pop
  N["PED::_SET_POP_CLOCK_TIME_OVERRIDE"] = { "i32,i32,i32->", function(h) pop = h end }; N["PED::_CLEAR_POP_CLOCK_TIME_OVERRIDE"] = { "->", function() pop = nil end }
  N["MISC::_GET_DISCOVERABLE_LOCATION_ANCHOR_COORDS"] = { "u32->v3", function(i) return i * 100, 0, 5 end }
  N["SCRIPT::_GET_ENTITY_FIXTURE_TYPE_COUNT"] = { "u32,i32->i32", function(s, k) return if s == 0x111 and places > 0 then k else 0 end }
  N["SCRIPT::_GET_FIXTURE_ROBBERY_INFO"] = { "u32,i32,buf->b", function() return false end }
  N["SCRIPT::_IS_MEMBER_OF_ROBBERY_SITE"] = { "h,u32,b->b", function() return false end }
  N["ENTITY::SET_ENTITY_COORDS_NO_OFFSET"] = { "h,v3,b,b,b,f32->", function(h, v) assert(h == ME); at = { string.unpack("<fff", v) }; places += 1 end }
  N["ENTITY::FREEZE_ENTITY_POSITION"] = { "h,b->", function(h, on) assert(h == ME); frozen = on end }
  N["ENTITY::_IS_ENTITY_FROZEN"] = { "h->b", function() return frozen end }
  N["ENTITY::GET_ENTITY_HEADING"] = { "h->f32", function() return 90 end }; N["ENTITY::SET_ENTITY_HEADING"] = { "h,f32->", function(h, x) assert(h == ME and x == 90); home = true end }
  N["ENTITY::SET_ENTITY_INVINCIBLE"] = { "h,b->", function(h, on) assert(h == ME); safe = on end }
  SAVED_FILE = nil; MOD_MENU("debugging", false); go(600); MENU_PRESS("warp_payday"); MENU_PRESS("survey"); go(5); check(SAVED_FILE == nil and places == 0 and not frozen, "Debugging off: no list of stores, and nobody is moved"); MOD_MENU("debugging", true)
  SAVED_FILE = nil; go(600); check(has("survey: 2 stores on the map") and SAVED_FILE ~= nil and places == 0, "the list is made by itself, and nobody is moved")
  MENU_PRESS("survey"); go(8); check(frozen and safe and ignored and at[1] == 1100 and at[3] == 6, "started: at the nearest one, at the map's point"); go(45); check(not frozen and filled == 1 and at[3] == -3 and at[1] < 1110 and at[1] > 1106, "loaded: down on the floor, not on the counter, away from the safe: " .. table.concat(at, " ")); go(150); check(at[1] == 1300, "written down after a few seconds, on to the next: " .. at[1]); go(480); check(home and not frozen and not safe and at[1] == 0, "the one that doesn't load is left, and back where you were")
  check(string.find(SAVED_FILE, '"site": "00000111".-"loaded": true.-"fixtures": %[0, 1, 2, 3') ~= nil and string.find(SAVED_FILE, '"site": "00000333".-"loaded": false, "tried": true') ~= nil, "both are in the file")
  MENU_PRESS("survey"); go(20); MENU_PRESS("survey"); go(5); check(not frozen and not safe and has("stopped from the menu"), "stopped half way: the same")
  home = nil; MENU_PRESS("survey_guards"); FLOOR = false; go(300); check(frozen and pop == 12 and at[1] == 1100, "the security only: the cash place, with the people of midday, no floor there yet"); FLOOR = true; go(60); check(not frozen and at[3] == -3, "and inside when there is one"); go(1700); check(home and not frozen and not ignored and pop == nil and has("survey: security level 2") and string.find(SAVED_FILE, '"checked": true, "level": 2') ~= nil, "a panel and nobody there after 45 seconds: level 2, back home, the other place isn't one for this")
  local PAT = nil; home = nil; at = { 0, 0, 0 }; N["ENTITY::SET_ENTITY_COORDS_NO_OFFSET"] = { "h,v3,b,b,b,f32->", function(h, v) if h == PA then PAT = { string.unpack("<fff", v) } else assert(h == ME); at = { string.unpack("<fff", v) }; places += 1 end end }
  N["MISC::_GET_DISCOVERABLE_LOCATION_ANCHOR_COORDS"] = { "u32->v3", function(i) return i * 100, 0, 5 end }
  MENU_PRESS("warp_payday"); go(8); check(frozen and safe and at[1] == 1100, "to the payday loan store: at its place on the map"); go(60); check(not frozen and not safe and at[3] == -3 and PAT ~= nil and PAT[3] == -3 and math.sqrt((PAT[1] - at[1]) ^ 2 + (PAT[2] - at[2]) ^ 2) < 1.1 and has("warp: there"), "inside, on the floor, and your partner next to you")
  MENU_PRESS("warp_bank"); go(5); check(not frozen and not safe, "none on the map: said so"); at = { 0, 0, 0 }; FLOOR = false; MENU_PRESS("warp_payday"); go(900); check(not frozen and not safe and at[1] == 0 and has("warp: it didn't load, back"), "it doesn't load: back where you were")
  for n, f in was do N[n] = f end; PROMPT_MEMORY = mem
end
