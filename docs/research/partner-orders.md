# The partner menu, robbing, security and tills: findings by version

Game 1.0.2.1, VISE 0.9.9. Findings by version, oldest first: later entries correct earlier ones. What is open is in CONTRIBUTING.md.

## The menu
- Built in story.c f_30f7cc / f_30fffc (refresh). Every order becomes one prompt in f_8eb15:
  `_REGISTER_STANDALONE_INTERACTION(slot, 0, player ped, 0, 1, 0, 0, 0)`, `_SET_PLAYER_ACTION_PROMPT_PROCESS_HASH(id, 107361153 Lucia / 519333021 Jason)`,
  the label, `_ADD_INTERACTION_OPTION_FLAG(id, 1690063712)` and `(id, 1615610909)`. Greyed out = `_HALT_INTERACTION`.
- Which orders show: f_2d838a / f_1bd069, per slot the available order with the best priority. Orders are listed in f_113fa6; what each does: f_3cf3b7 (table at `t12`).
- A slot is an entry of interaction_slots (a file of the game); the entry names the button (INPUT_...).

| Slot | Button | Used by the menu |
|---|---|---|
| 0xC11A5A52 | INPUT_SCRIPT_RUP (Triangle) | yes |
| 0x8EF9F631 | INPUT_SCRIPT_RRIGHT (Circle) | yes, "Hand over..." |
| 0x0E235304 | INPUT_SCRIPT_RDOWN (Cross) | yes |
| 0x2FE1502C | INPUT_SCRIPT_RLEFT (Square) | yes |
| 0x4556828D | INPUT_SCRIPT_LB (L1) | yes |
| 0x98E6E599 | INPUT_SWITCH_CHARACTER (D-pad right) | yes |
| 0x57F5A7C7 | INPUT_SCRIPT_LT (L2), same settings as the L1 slot | no |
| 0x0649069F | INPUT_SCRIPT_RT (R2), same | no |
| 0xF1CBDD9D | INPUT_SCRIPT_RB (R1), same | no |

- Own words: `VISE::_SET_INTERACTION_PROMPT_TEXT` "i32,buf->" ("ready" in vodla/vise.log). Press: `_GET_HAS_INTERACTION_BEEN_COMPLETED(id)`. Remove: `_UNREGISTER_STANDALONE_INTERACTION(id)`.
  `IS_PLAYER_CONTROL_ON(id)` is "does this prompt still exist". Recipe: VISE docs/luau-cookbook.md section 5.

## Getting in
- Driver seat, the game's own order: f_2bbd82, `TASK_ENTER_VEHICLE(partner, car, 60000, -1, speed, -2147221439)`.
- Any passenger seat, same state machine (f_2bc098): `TASK_ENTER_VEHICLE(partner, car, 20000, -2, speed, 65)`.
  Both: speed 1.0, 1.5 when more than 7.5 m away, 3.0 in a hurry; asked again every 2 s when the partner is not on the way (f_2bbe47, f_2bc15a).
- Seat 0 = front passenger.
- Trap: while the game's drive order runs and nobody is at the wheel, it moves the partner from the passenger seat to the wheel (f_161ea0, TASK_SHUFFLE_TO_NEXT_VEHICLE_SEAT).
- Not known: whether the partner stays seated while you are on foot.

## Robbing
- Mall robbery (mission_mall_robbery_ai_looting.c, from line 25360) is AI robbers emptying display cases:
  1. `_GET_FIXTURE_ROBBERY_INFO(site, index, info)`: f_8 of the info true = something is left in it
  2. `TASK::_IS_LOOT_TASK_INTERRUPTIBLE(ped, 1)`: free for the next one
  3. `TASK::_STUFF_ROBBERY_ITEM_FOR_PED(ped, 2, site, 11, index, 0, 0, 0, -1.0, 0)`
- Exe 0x447b930: mode above 2 or a fixture that does not exist = nothing happens. Script task 105 (0x69).
- Kinds: 1 safe, 2 till, 11 display case. `_GET_ENTITY_FIXTURE_TYPE_COUNT(site, kind)` = how many. `_GET_ENTITY_FIXTURE_TRANSFORM` = where.
- Which shop: `_GET_NEAREST_ROBBERY_SITE(coords, radius, 0, 0)`. Is a robbery on: `_HAS_PED_ROBBERY_SITE_FLAG(player, site, 0 / 2 / 3)` (meaning of each flag not known).
- `info` is a typed script object; Luau and plain buffers can't make one. VISE docs/gps-route.md shows the layout (type hash at descriptor +0x10).
- Not known: whether loot taken by an AI lands in their stash bag. That mission's script gives its robbers none.

## Seen in game (25 Dec 2026)
- 1.8.0: the order works. The partner sat after about 3 s and got out 2.6 s later while the player was on foot; they stay when the player gets in.
- Reason: a follower copies you. "You Drive" takes the partner out of your group first (story f_1e093f: _REMOVE_FOLLOWER_FROM_PED, REMOVE_PED_FROM_GROUP, two moods, decision maker), has them TASK_STAND_STILL in the seat (f_162181), and puts them back at the end (f_1e07f1). 1.8.1 does the same.
- 1.8.0's prompt (slot 0x57F5A7C7, no place set) did not show. No game script uses that slot. 1.8.1 uses 0x532F1B97, which missions put on the player, and places it like the menu does (_ALTER_PLAYER_ACTION_SET_COORDS, _SET_FLAG 4).

## 1.8.2
- Prompts of a menu must be on the list 0x215AE687 (interaction_slots, section 0x1E20D9E1). The INPUT_SCRIPT_LT ones aren't, so the game hid ours. The mod now registers the spare 0x61B352B4 (INPUT_SCRIPT_RLEFT, used by no script) and changes the button of that one prompt from 703 to 707 (INPUT_SCRIPT_LT), at +0x2E8 of the prompt object (table 0x98F84A0, lookup as in 0x8BC570). Not confirmed in game yet.
- TASK_STAND_STILL without an end is what kept the partner in the car. `follows` stays true all along in game, so it can't be used to decide whether to mend.
- Voice lines: PLAY_PED_AMBIENT_SPEECH_NATIVE(ped, params). Params as set up by shared.c f_1bb42: +8 context hash, +0x24 who it is said to. Context names aren't known. The mod logs `speech: you / your partner 0x...` for 12 s after the menu was open, to find the ones "You Drive" uses.

## 1.8.3 (corrects 1.8.2)
- Log of 1.8.2: the button at +0x2E8 of a prompt read 51, not 703. It is a place in the list of controls (*(0xA335F0(0) + 0x308), 0x160 each, name at +0x128). The game changes it with 0x570FFE0(prompt, {u16 number, u8 pad}); 1.8.3 calls that, under the lock 0xAAD44E0 the script functions use (0x4B40 / 0x4D9DAB0).
- Where the menu floats: _ALTER_PLAYER_ACTION_SET_COORDS + SET_FLAG 4 per definition (story f_8eb15, updated by the menu's timer). The records are at *(0xA9B3E18): count +0x7CB4, list +0x7CB8; in one: name +0x9C, coords +0x40, flags +0x50.
- "You Drive" speech (story f_33704f): ask/answer pairs. f_2bc96a: 1245336754 / -1115433805. The answer waits for the question.
- "Regroup" speech (f_332d3c, asks in f_13905e): on foot -2002110924, partner in a vehicle -1048020451, far 85982984; under fire 158796830 / -273371948. Answers -648262610, under fire 204264834 or 1478022306. Used for the seat order.
- "Regroup" with the partner in a vehicle is f_361ba7: TASK_LEAVE_ANY_VEHICLE plus the speech.
- PLAY_PED_AMBIENT_SPEECH_NATIVE settings start 8 bytes into the buffer: line +0x10, voice +0x14, spoken to +0x2C. (The offsets noted for 1.8.2 were 8 too low.) IS_AMBIENT_SPEECH_PLAYING did not see the menu's lines.

## 1.8.4
- In game (1.8.3): the Regroup lines play and are answered, get out works. L2 was refused by the mod's own check: the first bytes of 0x4B40 differ in memory (the loader changes the code around gs:[0x58]). Only the two functions that matter are checked now.
- The menu floats next to the PLAYER while your partner is near.
- "Move over" from the wheel leaves the game's drive order running, so "You drive" does nothing. The mod sends them back with TASK_SHUFFLE_TO_NEXT_VEHICLE_SEAT -1 + TASK_STAND_STILL on Cross, and adds the row (0x0E235304) when the game doesn't have it. "You drive" lines: 4A3A54B2, answer BD83D4B3.

## 1.8.5
- 1.8.4 log: the button became L2 (number 115 of the controls), the menu's rows have no place override, and ours was still not shown.
- How the game judges a prompt: 0x4F9FD70 per prompt -> 0xFEFA0 -> 0x36D9460 gives the first verdict, kept at +0x70 (1 = fine, else a reason number). Only then +0x78 / +0x80 are worked out; 0x36DC420 collects the good ones per group. 0 at +0x78 means it failed at +0x70.
- 1.8.5 logs +0x70.. for ours and for the game's own rows, plus every differing word ("seat ours", "seat theirs", "seat differs: offset:ours/theirs"), and tries 2FE1502C (Square row), 4556828D (L1 row), 61B352B4 in turn.
- L2 only for vehicles with a map marker (GET_BLIP_FROM_ENTITY, several channels) or the one the player used last. The scripts' own list of owned vehicles is in script memory.

## 1.8.6: why the row was refused
- Log of 1.8.5: reason 20 (0x14) at +0x70 for ours, whatever definition it was made from; 1 for the game's rows. In 0x36D9460 that is the control of the prompt being switched off: control +0x115 must be 1 and +0x116 bit 0 clear (or +0x118 & 0x20). INPUT_SCRIPT_LT is off while the partner menu is open.
- PAD::ENABLE_CONTROL_ACTION(0, name, true) sets those (0x4BECC40 -> 0x16F6B80). 1.8.6 calls it every frame, and falls back to INPUT_CONTEXT_LT, then INPUT_FRONTEND_LT.
- L2 is always about the vehicle the player used last, wherever it is.

## 1.8.7
- CONFIRMED in game (1.8.6): the L2 row is in the floating menu, with INPUT_CONTEXT_LT (number 407), switched on every frame with ENABLE_CONTROL_ACTION. INPUT_SCRIPT_LT stayed refused. This is how to add any row to the partner menu.
- Far from the player (seen at about 30 m) the game sends a waiting partner on their way about 1.4 s after they sat down, in spite of TASK_STAND_STILL. Which script does it isn't known. 1.8.7 repeats the order 4 times a second beyond 15 m and sends them back in up to 3 times.

## State on 25 Dec 2026, 17:35
- Better Crims 1.8.7 is released (commit 6c307db, tag v1.8.7). L2 passenger seat confirmed in game, also from about 35 m.
- To add a row to the partner menu: definition 2FE1502C / 4556828D when free, control INPUT_CONTEXT_xx switched on every frame, then dress_prompt. L2 is taken. Free in the menu most of the time: L1.

## "Rob the place"
- One order: the partner takes everything in the store, until another command. No separate orders per thing.
- When the partner's bag is full they hand it to the player by themselves, the same way the player's own full bag goes to the partner now (loot feature: hand_over / sync_loot, reversed).

### What the game has (from the code, not tried in game)
- Class names come from Plunder: `plunder extract`, `resolve`, `export --script 0e8e47d1` (story). Story has Partner.PartnerRoam.Behaviours.Robbery (functions 22ac05, 34f4b0, 2f7c41, 360f6, states 22ae68..36262): the partner takes a position, a combat style, alerts people. It never loots, so looting has to come from the mod.
- Things that can be robbed at a site, by kind: 1 safe, 2 till, 4 door panel, 7 alarm panel, 8 alarm bell, 11 cabinet (display case), 14 rally point. Goods on shelves are not among them.
- `_GET_FIXTURE_ROBBERY_INFO(site, index, out)`: out is a script object: pointer to its type, then the data from +8. Only the type's hash at +0x18 is read, so a made-up one works. Hashes: RobberySafeInfo 5678D12F, RobberyTillInfo 4DA0B18B, RobberyCabinetInfo 9B9CF860. Data f_8 true = something left.
- `_STUFF_ROBBERY_ITEM_FOR_PED(ped, 2, site, kind, index, 0, 0, 0, -1.0, 0)` is what DirtRacerMallRobbery gives its AI robbers for cabinets (11), when `_IS_LOOT_TASK_INTERRUPTIBLE(ped, 1)`. Tills: mode 1, kind 2, done by cashiers for the player.
- `_HANDOVER_ITEM_TO_PED(from, to, 3)` takes any two characters.

### Only a test in game can tell
1. Does the partner do the cabinet task, and the till task with mode 2?
2. Does the loot land in the partner's own bag?
3. Does the handover work from partner to player?

### Built in 1.9.0 (not yet confirmed in game)
- L1 row from 4556828D in the partner menu, "ROB THE PLACE" / "STOP ROBBING". Offered within 25 m of a robbery site that has loot left.
- Display cases: _STUFF_ROBBERY_ITEM_FOR_PED, mode 2 (script task 105). Tills: _STUFF_ROBBERY_ITEM_FROM_OBJECT (script task 166). The other one is tried when the first gets nothing, four tries, then skipped.
- What is left: case info +0x10, till info +0xC. The info object starts with a pointer to a type, whose name is read at +0x18.
- The log lines start with "[BC] rob".

### 1.9.1 (what the first test showed, and the fix)
- Seen in game: the case task works, one object at a time (20 objects = 20 grabs). The loot did not go into the bag the partner was given (it stayed at 25.0%); they make their own bag, and the mod does not see that one as a stash bag.
- Why one at a time: a grab (task 0xD > +0x158/+0x3A4 > object with vtable +0x170 = 0x2F8FBB0) has a list of extra objects: count +0x230C, handles +0x2310. The player's grab fills it (0x2FAE020). 0x5D24B80 trims it to the limit at [grab+0x2298]+0x16C, or the thing's own at +0x320. 0x2FB9A60 empties all of them, for any character. The partner's list stays empty.
- 1.9.1 fills it with 0x2FAE020: the nearest, up to a third of the case. Limits are raised for that grab and put back.
- L1 row: the control to switch on is the one the row has (number 13 in the list), not INPUT_SCRIPT_LB.
- Open: how the partner's own bag is attached ("rob: they have ... (back: ...)" in the log), which the handover of a full one needs.

### 1.9.2 (second test, 1.9.1)
- 1.9.1's bigger grabs never ran: the loot grab is a class of its own (type 2, vtable 0x63B57F0, slot 0x170 = 0x2FB9A60). The check wanted the base class (0x2F8FBB0). Also looked for below the looting task 0x16B now (children: count +0x68, first +0x20, type +0xD0 & 0x7FF).
- The partner's own bag is a stash bag (kind 1) with no item behind it, so nothing the partner takes is stored anywhere. A real bag in their hand doesn't get it either (stayed at 25.0%). To fix: the mod has to add the loot itself. INVENTORY::_INVENTORY_ADD_ITEM_BY_GUID(inventory, request) is the only add call in the scripts (shared, f_691d23); the layout of the request is not known yet. Contents of a thing: _GET_ENTITY_FIXTURE_CONTENTS (item f_0, count f_C).
- That empty bag stays on their back, and then a bag thrown to them falls on the floor (handover state 7). It is taken away after the robbery.
- Till: not where there are display cases. The task on a till makes the partner hold up whoever is behind it.
- Speech of the partner in a robbery (story, Behaviours.Robbery): 2091683113 at the start (once), 244818323 / -316983267 in place near the player, 466816233 to the crowd every 3-5 s, -305429491 waiting, 831648048 leaving. 1.9.2 uses 244818323 from the player.

### Asked for next, after this works
- One order: partner disables alarms and cameras. Check whether breaking the door sets off the alarm (then they say no), check for people in the back: threaten them, wound a guard who doesn't comply. Kinds 4 door panel, 7 alarm panel, 8 alarm bell are at the jeweller's (5: 3 of an unknown kind, cameras?).

### 1.9.3 (third test, 1.9.2): corrections
- Bigger grabs work (type 2 grab below 16B > 89 > 8B > D).
- Wrong in the 1.9.2 notes: the partner's own bag is NOT empty. It is an object with an inventory of its own (_INVENTORY_GET_INVENTORY_ID_FROM_OBJECT, root by _INVENTORY_IS_INVENTORY_ROOT_GUID), as a bag on the floor. The game's story script reads such bags the same way (near 3ad9xx). 1.9.2 deleted it after a robbery, with the loot. 1.9.3 never does.
- In a pawn/jewellery store with bigger pieces the partner got a new bag nearly every grab and dropped the old one. How full those were is in the log from 1.9.3 on ("another bag, the one before had").
- A thrown bag reads as empty for a second or two while it is in the air.
- Stuck: task 16B with nothing below it, standing still. 1.9.3 puts that case off after 3 s, three visits at most.
- Debug view ("debug" switch): facts at the top left, marks on cases, planned way by NAVMESH_REQUEST_PATH.

### 1.9.4
- Buttons in the partner menu: L1 = take weapon from partner, R1 = change character. The rob order is on R2 now (row 0x0649069F, INPUT_SCRIPT_RT), shooting is off while the row shows.
- F7 turns the debug view on and off. 1.9.3 only drew it in the first 30 seconds.
- The partner's own bag read 0.0% after five cases: its loot is not in the loot slot under the root. 1.9.4 goes through all of it and logs "bag inside".

### 1.9.5 (test of 1.9.4)
- The looting task 0x16B has steps, in its type field (+0xD0 >> 18 & 0x7F): 0 choose, 1 walk, 2/3 smash, 4 till, 5 take, 6 done. Where it walks to: 0x344A070(task, out, out).
- Mode 2 at a case whose glass is whole goes to step 3. If the game can't make a smash for them there, it waits for good (0x344A1E0 makes no task, 0x34497E0 only waits). Case state at +0xC0 of the case: 0 whole, 1 broken, 2 empty.
- 1.9.5 sends the case event A7DAF862 then (_TRIGGER_ROBBERY_ITEM_EVENT; handler 0x2DDE400). It is also what sets off what follows a smashed case.
- The game doesn't store what a character it plays takes. 1.9.5 adds it: _INVENTORY_ADD_ITEM_BY_GUID(own inventory of the bag, object). Object: type pointer (hash D21B3990DF027728 at type+0x10), data from +8: reason +0, item +0x1C, quantity +0x20, container guid +0x24, slot +0x34, pathset -1 +0x38 (shared f_219db1). Item of an object: 0x312470(out, object, 0, 1).
- R2 row: INPUT_SCRIPT_RT is switched off there, INPUT_CONTEXT_RT used.

### Plan: two ways to rob
1. Normal rob: as now. Get this right first.
2. Quick rob: when the alarm goes off, the cover is blown or the police are called. They run from case to case and shoot the glass before they get there.

### 1.9.6 (test of 1.9.5)
- Works in game: loot goes into the partner's bag (60.8% after 13 cases, read back from the bag), the smashed event breaks the glass (case 16), the R2 row shows with INPUT_CONTEXT_RT.
- The game's looting task ends at once for a case more than about 5 m away. 1.9.6 walks them closer first (TASK_GO_TO_COORD_ANY_MEANS), then gives the task.
- The bag's model doesn't change with what is in it when the mod adds it.
- The overlay went over the game's limit for things drawn in a frame, so its last lines were missing. Letters are drawn once now, the trail first.

## 1.9.7 / 1.9.8

- 1.9.7: the passenger seat order falls back to another car near you when the last used one is gone.
- Rows floating next to the partner or standing in the corner: a flag (4) per kind of row, not per prompt. Story `f_8eb15` sets it with `_ALTER_PLAYER_ACTION_SET_FLAG(def, 4, 0)` or clears it with `_ALTER_PLAYER_ACTION_CLEAR_FLAG(def, 4)`. It stays on the kind until changed.
- Records per kind: table at [0xA9B3E18]+0x7CD0, size +0x7CD8, nodes {hash, +8 record, +0x10 next}. Record +0x40 place, +0x50 flags. (The list at +0x7CB8 stays empty for these rows, which is why 1.9.7 and before never set the flag.)
- 1.9.8 reads the flag of the game's own rows and gives ours the same. Log: "seat place: floating / in the corner, like the others". Not yet seen in game.

## 1.9.9

- 1.9.8 in game: rows read "floating, like the others". The partner's walks, glass and bag loot work; 5.7% per grab of three (1.9% a piece, the same as the player's).
- Wrong before: "the game drops the bag when the next grab won't fit". It doesn't; the partner's bag went to 157.7%. The guess from the last grab also handed over a bag at 64.6% (all of a bag seen for the first time counted as one grab). Full is now the game's own 98.8%.
- Third bag: the player had one in the hand and one on the back, so _HAS_SOCIAL_INTERACTION_OPTION said no and the partner went on filling.
- 1.9.9: then the full bag goes from their back to their left hand, TASK::_REQUEST_CARRIABLE_ENTITY_MOVE_TO_SOCKET(ped, bag, human_left_hand 0xC9843C43, 0 (then 2), false), and ENTITY::_BLOCK_CARRIABLE_ATTACH_POINT(bag, human_duffle_back) keeps it there (once; three places). _UNSET_CARRIABLE_ATTACH_POINT before a handover and at the end. As 6e7119d7 f_d0f9 does. The call needs the ped's carry task 0x12A with that bag in it (0x3043530). Not yet seen in game.

## 1.9.10

- Seen with 1.9.9: a 100.7% bag was handed over properly. After that the game itself changed the partner's bag in the middle of grabs: back bag to the left hand, a new one on the back, the one in the hand dropped. At 32.3, 3.8, 3.8, 3.8, 3.8, 20.9, 5.7, 5.7%. Not the size (all pieces 1.9%), nor the kind of piece. Why it does so is not known; 14 cases before that had none.
- Closed places of a bag (+0x948/+0x960/+0x978 of its component 0x21) are read by 0x40B8D30 < 0xAC8600. Used by the loot code that picks how to grab (0x5D24E00 > 0x302F4E0) and by the check whether a bag may go somewhere (0x17B6C00). A direct move (0x3043530, also _REQUEST_CARRIABLE_ENTITY_MOVE_TO_SOCKET) does not ask.
- 1.9.10 closes both hands to the back bag until it is full, as 050f4d5f f_3cf0a does, and opens them before a handover, a move or the end. Not yet seen in game. The log says "another bag, the one before had X% in it: the game changed it" if it still happens.
- Seen in game: closing the hands did NOT stop it. The game still changed the bag at 26.6, 9.5, 15.2, 9.5, 5.7, 5.7, 19.0, 7.6, 1.9%. The new bag now comes before the old one goes to the hand. Cases 10, 13 and 25 of store CF5C8196 did it in both bad runs. Table and next steps: ../HANDOFF.md, job 1.
- The check for "the game sends them outside" (since 1.9.5) has never fired in the log, though the partner was seen walking out. Solved later, see 1.9.11 to 1.9.13.

## 1.9.11: why the partner dropped bags

- Every early bag change in the log came while the PLAYER had a bag of 98.8% or more. None without (1.9.8 handed over 96.9%: no changes).
- Cause: near the player the game puts a note on each piece of loot (component of the piece, +0x1050 the piece, +0x106C the note; filled by `_SET_ITEM_PROMPT_INFO_REQUEST` from shared f_7ad73d / f_6b616e). It is worked out from the player's bag: 1 = fits, 33 = full, take out a new bag. Whoever grabs the piece follows bit 0x20 (0x40B93C0, latched in 0x1BB2930), also the partner.
- 1.9.11 clears that bit for the pieces of the case the partner is at, every tick (in sweep()). Closing the hands (1.9.10) is out again.
- Log: "N pieces said to take a new bag, because yours is full".
- Going outside: the glass is broken for them when the place the game picks is behind the case, they are stopped when they walk away from the case (step 1, more than 1.5 m further than before), and called back when they are in no interior. Log: "rob spot", "rob inside". Not yet seen in game.

## 1.9.12

- 1.9.11 in game: four stores, no early bag change, also with two full bags on the player. 104.5% in the left hand, a new one on the back. The cause was the note on the loot.
- Moving the full bag by hand has no animation. 1.9.12 sets the "take a new bag" bit on the loot when the PARTNER's bag is full, so the game does its own change. The move by hand is only the fallback after 12 s.
- Skipped window cases (63881D62 cases 2 and 5): glass not whole, the place to stand is inside but its only route is through the street. 1.9.12 then sends them straight to it (TASK_GO_STRAIGHT_TO_COORD: ped, 80 bytes by value: place, +0x10 speed, +0x14 ms, +0x1C radius, +0x20 heading 40000).
- CF5C8196 cases 2 and 4 are never closer than 9 m: no route. Not solved.
- Tills: the game counts them as an amount (2000 to 18000), nothing went into a bag. 1.9.12 logs the item under the hand ("a grab at the till: ...") and puts that in. Marked Bills are 0E75D177, 20B875FC, 38AA25DF, 4D394EFD, FAEF2A6A. Not known which one a till gives, or how many.
- "partner bags" in the log: what the partner carries outside a robbery too.

## 1.9.13

- Confirmed in game: all four bag places fill (two on the player, two on the partner).
- CF5C8196 cases 2 and 4 can be reached: both were emptied in the 1.9.12 test. What kept the partner away the time before is not known.
- Most "later" lines of 1.9.12 came from its own rule "walks away from the case" (cases 16, 14, 9: only going around furniture). Rule taken out. Now only being in no interior counts.
- 4B82E29D: "the task ended" for cases 0, 1, 2, 7, 13, 15, for a reason that is not known. 1.9.13 logs combat, falling and whether events can disturb them; walks them straight to the place and puts them on it from within 1.6 m; notices after 0.8 s, not 2.
- People near the partner don't collide with them while they rob (SET_ENTITY_NO_COLLISION_ENTITY(partner, person, false), undone with _REMOVE_ALL_NO_COLLISION_ENTITIES). Kind 1 in _GET_ENTITIES_NEAR_POINT is people.
- The notes on the loot took up to 36 ms a tick. Their addresses are now kept for 2 s and looked at ten times a second.
- First person: a short R3 also works in a vehicle. There it goes by what the view is (_IS_IN_FULL_FIRST_PERSON_MODE), not by what the mod last set.

## 1.9.14

- Confirmed in game in 1.9.13: first person in the car, stuck less, the fourth bag handed over right.
- Early bag changes were back in 1.9.13 (51.3%, 89.3%): the notes were only looked at ten times a second. Every tick again, from the kept addresses.
- `_STUFF_ROBBERY_ITEM_FOR_PED` argument 9 is the speed (move blend ratio, at most 3; -1 = a walk). Read in 0x447B930 > 0x9C7A60, kept at task +0x364. 1.9.14: 2, in a hurry 3. Also SET_PED_MOVE_RATE_OVERRIDE 1.1 / 1.3.
- The place to stand is one fixed local offset for a kind of case: object +0x18 > +0x30 (0x19482C0, slot 0x80 of vtable 0x637C510). On the customers' side. That is why the partner walks around the counter. 1.9.14 turns x and y of it around (choose_side) when the partner is much closer to the other side, and puts it back after the case (drop_side). It is shared by all cases of that kind while it is turned.
- Hurry: half a case per grab, no waiting for the end of the animation, glass broken on arrival, 20% of the grabs lost (pieces are gone).
- The log line of a finished case now says where the time went: to get there, to begin, taking, to finish.

## 1.9.15

- 1.9.14 turned the robbery off at the first L2: IS_PED_ARMED is in WEAPON, not PED. All 170 functions the mod calls are now checked against the list (tools/check_names.py). The hurry part has its own switch, so the robbery goes on when it fails.
- First times from the log, at normal speed: case of 8, 2.8 s to begin, 2.5 s taking, 0.5 s to finish; case of 1, 4.7 s to begin.

## 1.9.16

- Seen in game with 1.9.15: rush works. Runs past the case, slow starts, a pause at the end, loot taken through whole glass.
- Glass: the task only smashes a case that has smash points (count at case +0xCC, state 0 at +0xC0). In store CF5C8196 only cases 1, 2, 4, 9, 13, 16 and 24 seem to have any (those are the ones the mod had to break). At the others the task reaches through. Now the mod breaks the glass 0.25 s into the first grab. There is no swing for it. In a hurry the glass with smash points goes when they arrive, not from 2.5 m: that ended the task.
- Old task: after an order the task of the case before is still there for a while. Its place and step were taken for the new case's. 0x3446EA0(task) gives the case a task is at; compared with the case the mod means.
- Next case: chosen by straight distance, so they were sent around benches (cases 24, 8, 7, 6: 9 to 12 s for 1.4 to 4 m). While they are at a case the mod now asks the game for the real way (NAVMESH_REQUEST_PATH) to the front and back of the six nearest, one path at a time. The shortest is next. Log: "rob: planned", "is next".
- Speed: in a hurry they slow down at 3 m and 1.5 m (SET_PED_MAX_MOVE_BLEND_RATIO).
- Not known yet: how long the last grab holds them back. The line per case now gives it ("until the last one let go").

## 1.9.17

- 1.9.16 in game (log): overshoot gone, planned ways work. "Until the last one let go" was 1.1 to 1.7 s at every case: after an order the game plays the last grab to its end.
- Correction to 1.9.16: every case in CF5C8196 has smash points. The game's own smash does run ("tasks: 16B 89 8B" at case 22: 0x89 is a melee task). It is chosen once, on entering step 3 (0x3449770 > 0x344A1E0 > 0x1DB0E90, a melee action picked by how they stand). When none fits the task waits for good. 1.9.16 broke the glass itself before that in a hurry.
- 1.9.17: no early break. No smash after 0.2 s: put on the place, facing the case, task given again, twice at most, then the glass is broken as before. Log: "they smash it themselves", "no smash came, asked for again", "put on the place, X m and Y degrees off".
- End of a grab: CLEAR_PED_TASKS_IMMEDIATELY(ped, false, true) once _IS_LOOT_TASK_INTERRUPTIBLE says yes. Not with a bag in their hand.
- Skipped wall cases 2 and 4: the walk went to the case itself, 14 m around, and they never moved. Now to the place in front of it.
- Hurry: R2 instead of Triangle. When the way around is 2.5 m longer than straight on and only something low is between (probes at 0.6 m over and 0.35 m under the hips), they run at it and get TASK_CLIMB. Log: "over what is in the way", "the climb is over".

## 1.9.18

- 1.9.17 in game: spun around at every case, almost no smashes, 144 s of nothing at case 3 of 4B82E29D. Climbing over a bench works (TASK_CLIMB, about 1.2 s).
- Headings are in RADIANS (SET_ENTITY_HEADING, GET_ENTITY_HEADING). 1.9.17 gave degrees.
- CLEAR_PED_TASKS_IMMEDIATELY at the end of a grab spoils the next case: no smash comes. In the same run the 7 cases after they had a bag in their hand (no cut then) were all smashed by the game itself. Taken out. The second at the end of each grab is back. Don't try that again; a gentler way is not known.
- 144 s: "moving the full bag to their hand" waited until they could be interrupted, and _IS_LOOT_TASK_INTERRUPTIBLE says no when they stand at a case without a grab. Now it only waits during a grab.
- They are only put on the place when they stand still for 0.3 s and it is off by more than 0.15 m or 20 degrees. One more try for the smash, then the glass is broken for them.
- Rush hint at the bottom right (width - 249, 935). A climb has to save 1.25 m (was 2.5).

## 1.9.19

- 1.9.18 in game: still no smash in CF5C8196 (0 of 28), so the cut at the end of a grab was NOT the cause; that conclusion of 1.9.18 is wrong. Over all logs CF5C8196 shows a swing at 2 to 4 of more than 100 cases, 4B82E29D at 7 in a row and at 1 other. What the choice depends on is not known.
- Being put on the place looked like teleporting. Asking twice for a smash made them walk in circles for 5 to 6 s. Both removed. No swing within 0.4 s: the glass is broken for them.
- Climbing also at normal speed. TASK_CLIMB only when they face it (it did nothing with their back to it), up to three tries.
- Idea for the smash: the game's swing is a melee action. 1.9.19 logs which one ("they smash it themselves, action XXXXXXXX") and how they stand, also when none comes. _SET_PED_MELEE_ACTION only works while task 0x89 runs. The game builds the swing like this (0x344A1E0): 0x2DE89C0(case, A, ped), 0x1BBEC10(B, task's ped, A, seed), 0x6D5560(A, B), choice 0x1DB0E90, 0x56E8A50 makes the task, 0x20D670 puts it under the robbery task. With a known action, 0x13D7DC0([0xABB6490]+8, action) finds it and 0xA410B0 puts it in the choice.

## 1.9.20

- 1.9.19 in game: moving through the store is efficient, climbing works well.
- Smash: depends on the picked weapon. With 6EE185AC (Mason & Keen Longshot, on Jason's back) none at more than 40 cases, wherever they stood. With 5595784F (empty hands) the game's own smash at cases 5 and 2 of 63881D62; one more, case 0, was logged with the shotgun still picked, perhaps while changing; case 3 there had none with empty hands. 1.9.20 picks empty hands before each case (SET_CURRENT_PED_WEAPON(ped, 5595784F, true, 0, false, false, 4), as the game's scripts do). Not yet seen in game.
- The melee action read at +0x5C0 was 0; not needed if the above works.
- RUSH: drawn as a row over HAND OVER BAG (54 from the right edge, y 917), with or without L2, while you look at them with no weapon in your hand. Log: "rush row".
- Bags in the 1.9.19 run: two full ones handed over and received, the third kept in the hand, the fourth on the back. None lost.

## 1.9.22: no smash, two causes from the 1.9.21 log

- Facing: started right next to a case at 120 to 170 degrees off, the game skips the turn and finds no smash. Now TASK_TURN_PED_TO_FACE_COORD first (at most 2.5 s, "turned to it in" in the log).
- Player armed: 10 cases in a row without a smash while the player held a gun, 6 in a row with one after it was put away. Working theory, NOT proven: the partner goes into action mode. Now SET_PED_USING_ACTION_MODE(partner, false, -1) while robbing. The log line for each case says "you armed" and "ready to fight" so the next run settles it.
- New: "Buttons and keys..." page in the VISE menu. Settings pad_<id>, key_<id>.

## 1.9.23: from the 1.9.22 run

- Smash: 20 of 20 cases with the player's gun away, 0 of 3 with it out. Action mode was on in all of them, whatever we asked: it is NOT the cause (1.9.22's theory was wrong). Now _ENABLE_PED_COMBAT_STANCE(partner, false) for the robbery, _CLEAR_ at the end. Not proven yet. If it still fails, the log has "flags with a smash (+) and without (-)": their config flags compared.
- Went 10 m around for case 19: the plan said "over", but the check before the climb failed once and hop() then never tried again. Now it looks again every 0.3 s for the first 6 s; the reason is in the log ("rob climb"). Paths are now asked for every tick, some cases were left before the plan was through.
- Turning to a case ends at 46 degrees off instead of 26 (smash works to about 53).
- In a hurry: fewer than 4 pieces go in one grab.
- Buttons: one row per order, press any button or key. No swapping: a taken one is refused.

## 1.9.24: from the 1.9.23 run

- No smash, two groups: player armed for a while (cases 1, 3, 8, perfect stance), and too far from the case, 1.1 to 1.5 m (15, 25, 13, 24, 27). Combat stance off did not help. No config flag differed.
- So the swing is now GIVEN. Hook on 0x1DB0E90 (category 0x9E886003, ped at [[rcx]]+0x890, choice in rdx). When the game picks one, its name is looked up in the action table ([0xABB6490]+8, list +0xA0, count u16 +0xA8, 16 bytes each: name, action) and kept per kind of case (settings swing_bench, swing_wall). When it picks none, 0xA410B0(choice, action) puts that one in. Log: "the swing for a bench is", "no swing: the game asked N times, found, given". asked 0 = the task gave up before asking.
- Climb: both climbs left them on the same side ("climb is over" was no proof). They started it on a slant. Now straight at the bench by the surface normal of the shape test, and checked that they are past it, 3 tries.
- Rush row only while L2 is held. In a hurry fewer than 5 pieces go in one grab.

## 1.9.25: from two robberies with 1.9.24

- Giving the swing WORKS: he swings at every case, also with the player's gun out. Climbing works too, the second try helps.
- Which swing (player armed): at benches C999D684 hit 1 of 9, 6247D819 7 of 8 (the one that looks best); walls at 1 m A7A3E407 3 of 3; cases he stands 0.4 m from (site 4B82E29D) CB1EB521 9 of 10. Now fixed by height and distance, no more learning, also over the game's own choice. Hits come 0.49 to 0.76 s into the swing (0.97 for B2B94499), the glass is broken for him after 0.95.
- Rush row went away because the player had a gun out. With a button that doesn't shoot it now stays.
- Passenger seat: a car within 4.5 m of the player that is nearer than the last used one is the one, also never driven.

## 1.9.26: from the 1.9.25 run

- Confirmed in game: swings and animations perfect, passenger seat fix works, keybinds work.
- Rush row gone while its button worked: the game draws a limited number of sprites a frame and drops the LAST ones. The debug view (route dots, two sprites each) was drawn before it. Now the row comes first, the debug view last, its trail at the very end.
- Case 3: three climbs failed (first from 1.0 m away: too far; a mirror may stand there). Then the plan for that case was thrown away and the side was chosen by straight line: from behind, all the way around. Now a climb begins under 0.75 m, the next tries are half a metre to either side, and after failing the measured way on foot decides.

## 1.9.27: from the 1.9.26 run

- Rush row: it stays.
- TASK_CLIMB ends ON TOP of the counter (0.2 m past its edge). 1.9.26 took that for "over it" and asked for a way from there; the navmesh took them back down on the near side and around. Now a third step: straight on (no navmesh) to 0.6 m past the far side, whose place is found with a probe from behind. Over it = past the far edge and back at floor height.

## 1.11.0 test: disable the security (src/security.hpp), not yet seen in game
- Fixtures: door 5, alarm panel 7, recorder 3, camera 0. Events: doorunlock 0x9C51E8D3, turnoffalarmpanel 0xDB47C986, removetape 0x1D86007E.
- Panel state +0xD0 (0 armed, 1 off, 2 ringing, 3 destroyed), recorder +0xDC (0 on, 1 off, 2 tape gone, 3 destroyed). Prompt of the state +0x1C = its animation.
- Animations with _TASK_ENTITY_INTERACTION: snap gun 0xC8A25754 at the door, the others from the prompt. Clips alone when the game refuses.
- PLAY_ENTITY_SCRIPTED_ANIM takes a script object (8 bytes of type first), _TASK_ENTITY_INTERACTION and TASK_SHOOT_WITH_WEAPON a plain struct.
- Guard: relationship group SECURITY_GUARD, role guard, or armed and not COP. Group and role names are not confirmed: the log line "secure: someone ..." has them.

## 1.11.1
- The partner menu shows three rows at most and leaves out the others (every screenshot; the log has up to seven registered). Ours pushed out HAND OVER BAG, and DISABLE SECURITY never showed. Ours are now drawn over the two faces, never registered in the menu.
- Darner reads the DualSense itself: no SDL3, XInput or GameInput, so VISE has no controller there ("pad none"). src/sony_pad.hpp reads the reports from Windows when VISE has none.
- Darner loads VISE and its plugins from GTAVI-DUMP\native\plugins (log GTAVI-DUMP\native\vise.log).

## 1.12.0: the Crims page
- Correction to 1.11.1: the row "... WEAPON" in that screenshot is the game's own page for "Hand over...". Ours were showing on it.
- Pages of the game: f_3545bb / f_3545eb take the rows away (f_8edd7), and 100 ms later f_310430 / f_310446 make those of the page (lists +0x148 / +0x150, the main one is +0x140). f_30fb27 (menu closes) only takes away rows that still exist.
- The limit of rows: list 0x4BF330C7 in interaction_slots (all but two definitions use it), field BCAE433C = 4, one of them the partner's name. Record 0x20 bytes, the field at +0x14. Who reads it is not found, so it isn't changed.
- src/crims_menu.hpp: one row CRIMS... (R2), its page uses the game's Triangle, Circle and Cross rows.
- First test of the security order (1.11.1, site CF5C8196): alarm off with the game's animation, tape out with the clip alone. No door was reported as locked. The path took over 1 s.

## 1.12.1
- TASK_GO_STRAIGHT_TO_COORD with a time (+0x14) puts the character there when the time is over. -1 = never; that is what most scripts of the game give.
- The way to a panel needs the height of its own floor: the ped's height sent them to the spot below it.
- After a change of view while aiming, IS_PLAYER_FREE_AIMING is false for a while with L2 still held (Darner).
- The menu's list is found in memory from a prompt's definition (+0x138 = list) and its size set from 4 to 6. Not yet seen in game whether the menu shows more rows.
- 1.12.2: the list was not within 32 MB of the definitions; looked for in all memory now ("crims list:" in the log, with the words around it).

## 1.12.3 (corrects 1.11.1 and 1.12.x about the size of the menu)
- The menu has no limit of three rows: five seen at once. The search for its list in memory is gone again. (The record, if ever needed: name, 12 bytes, 1.0f, -1, 0, size, 2.)
- A second Crims row, one on the Crims page and one that stayed on the screen: the row of the version before, left there by a hot reload with the menu open. Handles are kept in the program's environment (BETTER_CRIMS_ROWS) and taken away by the next version.
- Walking: TASK_FOLLOW_NAV_MESH_TO_COORD(ped, script object): +0 place, +0x10 pace, +0x18 time (-1 none), +0x1C radius, +0x24 and +0x50 40000.0. The scripts' own way (1644 calls), instead of TASK_GO_TO_COORD_ANY_MEANS.
- Where to stand: PATH::_FIND_CLOSEST_NAVMESH_POINT "v3,f32,i32->v3" (radius, 3), zero when there is none.
- Seen in game (1.12.2, site CF5C8196): walked there, a guard with his gun out (group B85C6736, role 771B9F1D) shot in the leg and alive, alarm off while it rang, tape out, all with the game's animations, 15 s.

## 1.12.4
- 1.12.3 crashed at every order to disable the security: TASK_FOLLOW_NAV_MESH_TO_COORD (56dcf50) reads object+8 and object+0x48 with vmovaps, so the object has to be at 8 past a multiple of 16. Object<N> does that; the tests refuse anything else. Same for PLAY_ENTITY_SCRIPTED_ANIM.
- _FIND_CLOSEST_NAVMESH_POINT with 3 as last number found no floor within 1.2 m of the panel in CF5C8196, where they had walked before. Now 0 is asked too, then the spot below it and around it. The log says what wider circles give.

## 1.12.5 (1.12.4 was handed over as the public hotfix)
- Seen in 1.12.4: _FIND_CLOSEST_NAVMESH_POINT finds no floor inside stores, up to 10 m. Places to stand at are now measured with rays: floor, then sight to the thing all the way (a wall right behind it tells the side).
- NAVMESH_REQUEST_PATH has eight slots (3a8def0), -1 when full or within a second of something. All places and both sides of locked doors within 12 m are asked at once, six at most. No way to the thing but one to a locked door: that door first.
- A way with 0 points was never followed by a look for locked doors: that was why nobody went to the door in 4B82E29D.
- Guns: _DISABLE_WEAPON_SELECTION_FOR_PED(ped, false, 0) / _ENABLE_WEAPON_SELECTION_FOR_PED(ped, false), as the scripts do. Putting the gun away every tick made them swap without end and broke off the animation.
- The end of the panel or recorder waits for the animation. Before, the next walk cut it off.

## 1.12.6 (corrects 1.12.5)
- The game's ways don't go through closed doors, locked or not. Seen in CF5C8196: a way while the door stood at 0.14, none once it was shut.
- NAVMESH_REQUEST_PATH takes one question a second (3a8df0c), otherwise -1. So places are tried with the walking task itself: GET_NAVMESH_ROUTE_RESULT 2 = no way, 3 = a way, as the scripts read it.
- Closed doors: walk to the near side, snap gun when locked, _SET_DOOR_RATIO_AWAY_FROM_POSITION(door, 1.0, true, from, 2), straight through, then look again.
- The panel in CF5C8196 has its place at floor level, the recorders hang 0.8 to 0.9 m over it.
- With weapon selection off, GET_BEST_PED_WEAPON gives nothing: ask first.

## 1.12.7
- Seen in 1.12.6: CF5C8196 done (door unlocked, through it, alarm, tape), 4B82E29D upstairs and tape. No animation anywhere.
- ActionClipSet in the action data is a clip set, not a dictionary: HAS_ANIM_DICT_LOADED never says yes to it. Table of clip sets: [ab73ae8]: +0x20 number of groups, +0x28 groups of 0x110 (16 bytes, then 16 x hash, place). The dictionary is somewhere in the set; the log line "clips: set" shows the first 96 bytes.
- _TASK_ENTITY_INTERACTION refuses the snap gun (0xC8A25754) for a partner. For the panel and recorder the task runs, but nothing was seen: IS_ENTITY_PLAYING_ANIM(ped, dict, clip, 1) now tells, and then the clip is played alone.
- GET_NAVMESH_ROUTE_RESULT 3 is also said of a way that ends before a closed door. The end of the asked route is compared with the goal.

## 1.12.8 (corrects 1.12.7)
- Clip set table [ab73ae8]: entry = hash, word, two words. Bits 23 to 29 of the word: number of dictionaries; one or two of them stand in the entry, more in the list at +0x68 from the index in the entry. Bit 30: there is another set to fall back on, table +0x30 size, +0x38 pairs. The dictionaries are the hashes REQUEST_ANIM_DICT takes.
- The panel in 4B82E29D: its place is on the floor of the upper storey; one ray had hit the stairs 1.6 m lower and all other places were dropped for it.
- The handle of a door is gone when they get there ("prop not found", then the snap gun is refused): looked up again by its door id.

## 1.12.9
- Confirmed in game 1.12.8: both stores done, all three animations seen (the clip alone: dictionaries FFB4EF91 lock, 5034123C panel, B5A5CB3B recorder). No tools in the hands.
- _TASK_ENTITY_INTERACTION +4 is the sort of interaction: 0 with a name in +8 (as the scripts do), 2 takes a thing up. It was 2 all the time, taken by the game and over at once. The tools (snapgun, 0xB51833D5, vHS) are props of the interaction itself.
- Whether it shows: any clip of its sets, or something new in a hand (_GET_ENTITY_ATTACHED_TO_PED_RIGHT_HAND, LEFT_HAND).
- Alarm first, first way remembered per thing, rush also for the security (3 s at a lock).

## 1.12.10
- Confirmed in game 1.12.9: the game's own animations with tools. Panel: flag 32 (way 1), runs without a known clip or tool; recorder and lock: flag 0, tool in the hand after 2.1 to 2.5 s.
- The snap gun interaction of the partner shows YOU the prompt (MinigameType 5). That stays: the lock opens only when it is finished. Its end: clip success (520BD21E) or exit (4B45F1BC), or the task over.
- A place without a way costs about 1.2 s (the walking task never said 2 before that). Order of trying now from rays: doors of the room of the thing, outer side only, then the rooms around it. The way in that worked is in the settings: way_<site>_<kind>_<number>.

## 1.12.11
- Confirmed in game 1.12.10: all works; both locks were "unlocked by the game" when the prompt was done.
- Scouting: within 40 m of a store the way in is asked for with NAVMESH_REQUEST_PATH, one a second, from where the partner is. Skipped when way_<site> is in the settings. Nobody is spawned.
- Partner's menu in first person: rows float at a point at your head. Flag 4 of the row's kind (story f_8eb15 clears it for its own corner layout) is cleared for the whole menu while in first person, and set again after.

## 1.12.12: where the partner menu floats, and the Debug section
- 0x503A40 makes each row's picture from its record (per kind). Record +0x40 (a point in the world) is used when it isn't 0 0 0, else the place at the head. Flag 4 = floats.
- First person: `place_menu` writes a point 2 m in front of the camera into the record of every kind each tick, so that the menu starts at 60 % / 38 % of the screen (settings `menu_x`, `menu_y`). Zero again when the menu closes or in third person.
- Debug page (VISE menu and pause page): overlay, "Ignore the saved routes" (`fresh`, off at every start), clear this store / all (`way_*` settings), row with the state of the route. `sync_route_words`, `clear_routes`, `look_at_route` in security.hpp.

## 1.12.13: the menu's anchor, and ways per visit
- 1.12.12 wrote the point after the menu had opened: no use. The rows share one widget, and its anchor is made with the first row (0x1BBCA10): tile +0xC8 bit 9 set = a point in the world (vtable 0x66E0090, point at +0x10, moved each frame by 0xF3CC60), else the head. So the point is written all the time in first person, before the menu opens. 0x98E6E599 (D-pad right itself) is left alone.
- The security's way in is no longer kept in the settings (`way_*` removed at start). `sync_scouting` asks for every place, remembers the length of each way, asks again when the partner has walked 6 m, and `shortest_way` picks from where they stand at the order.

## 1.12.14: survey, guard without a panel, no grabbing, menu anchor
- All places on the map: table [0x9E25070] (groups of 16, 0xD10 bytes, nodes 0xD0, id first). Attribute 2051796047 (as int) = its robbery site, 253941193 "subtype" and 1970058341 "brand" (hash). Sites themselves only exist while loaded (0x2E01AF0, at most 0x30), and the map files hold no site hashes in the clear (searched all .zmap, .zmt, .ztyp).
- src/survey.hpp: list by itself after 15 s, "Survey every store" (Debug page) teleports past all of them, file better_crims_stores.json in the plugins folder. Fixtures by kind 0..16: 0 camera, 1 safe, 2 till, 3 recorder, 4 door panel, 5 safe door, 7 alarm panel, 8 bell, 11 case, 14 rally point.
- Guard = group rel_guard (B85C6736) or role 771B9F1D. Armed people who are not guards are no longer shot.
- Security order without panel or recorder: the guard marked by the player (list at player parts 0x4DA6540 +0x10E0, +0x30 ids, +0x38 count: not seen in game yet), else the nearest to the partner; one shot in the leg.
- Strangling: the till task (_STUFF_ROBBERY_ITEM_FROM_OBJECT) makes the partner hold up whoever is behind it. Tills with someone within 1.6 m wait up to 25 s. sync_manners lets go of anyone who isn't hostile.
- Menu: move_anchor writes the point into the rows shown (prompt +0x1F0, +0xF0) and into what their picture hangs on (0xF3CD40, 0xC1A850, +0xB0) every tick. Log line "menu anchor".

## 1.12.15
- Font report from a player (gigabytes read four times, stutter): the search read all committed memory, also what was paged out. Now: font kept in %LOCALAPPDATA%\Better Crims\font.gfx after it was found once; else a Windows font at once, one slow search of what is resident, after two starts without it never again.
- Row names by store: ROB THE PLACE / EMPTY THE TILLS, DISABLE SECURITY / DISABLE THE ALARM / TAKE THE TAPE / TAKE OUT THE GUARD. Tills never where there are cases.
- Survey looks at all stores within 250 m of each stop, and goes on by itself after a hot reload (setting survey_home).
- Subtypes of places are joaat: 3A15DB98 bank, 0A1D2E2D convenience, D85C6E4D jewelry, AE8A0040 pawn, 359A0E32 deli, 80409109 bar, FCC7049B kiosk, AA91F7C1 foodtruck, F2D189B2 liquor, 6A0BF12F gasstation, 5869864A ammunation, C2286F01 clothing, 049177FE electronics.

## Survey of 26 December (1.12.14 and 1.12.15)
- 463 of 738 places on the map loaded (434 sites), 564 visited. The game crashed at 20:58 local, 48 minutes into the second run: read of null + 8 inside the game's script interpreter (0x3DE2550, darner.exe+0x3de5770), no frame of ours on the stack. Probably a script of the game that lost what it was working with when the player was moved away.
- Banks (20 of 22): no panel in any, a recorder in one, tills 16000-84000, guards 3-7 in all 9 where people had loaded.

## 1.12.16: tellers, money that lies there, all guards, security level (none of it seen in game yet)
- src/tills.hpp: a till with someone at it: gun out, aim (TASK_SHOOT_WITH_WEAPON mode 0), and the teller gets _STUFF_ROBBERY_ITEM_FOR_PED(teller, 1, site, 2, till, 0, 0, 141924578, 1.0, 0) as e2da123d f_c871 does; after 9 s once more with 1406223089. What comes out is not known: every new prop within 3 m of a till whose content fell is in the log ("tills: new at till N, model ...") and collected with _STUFF_ROBBERY_ITEM_FROM_OBJECT(partner, site, 2, till, prop, 0), then _FOR_PED mode 2 with the prop.
- Order: tills of 2000 and more (taken to be marked bills), cases, small tills (not where there are cases), money lying around.
- The guard order goes on until no guard is on their feet. Level: 4 = two armed or four guards, 3 = one armed or two guards, 2 = a guard or a panel, 1 = camera or recorder, 0 nothing.
- "Survey the security": waits for people (up to 45 s), population set to midday with _SET_POP_CLOCK_TIME_OVERRIDE. Fields "checked" and "level" in better_crims_stores.json.
- B8650D01 has no name yet: 5 places with 16000 to 42000 in the tills, panels, guards.

## 1.12.17: the survey goes inside
- The place of a store on the map can be up in the roof (jeweller 4B82E29D: 12.1, the street 3). Now: there first, frozen, until the store is loaded; then the floor near a till is looked for with rays (lowest height that three places share, same interior as the till, till in sight, away from safe and recorder), you are put there and let go, INSTANTLY_FILL_PED_POPULATION, people counted from then. Log: "survey: inside ...", "no place on the floor found".
- People ignore you during it (SET_EVERYONE_IGNORE_PLAYER). After a hot reload it goes on by the process id in survey_home, no longer by being frozen.

## 1.12.18: only the guards of the store itself
- Survey of 27 Dec (an earlier run, 106 places, 99 from inside): guards were counted 45 m around, also those of the shop next door. in_store(): same interior as the store's own things, or within 12 m of one when outside. Used for the order, the level and the survey. 42 places set to be looked at again.
- Banks: all 22 have guards, all with one or two armed. No bank has an alarm panel, two have a recorder.

## 1.12.19: levels by the number of guards
- Guards are always armed (seen in game); IS_PED_ARMED only tells that the gun is out. Level: 4 = four guards or more, 3 = two or three, 2 = one, or an alarm panel, 1 = camera or recorder, 0 = nothing. "armed" in better_crims_stores.json = the gun was out.
- Final survey: stores.json. Banks 15 at 4, 3 at 3, 4 at 2; jewellers 1/13/5 and one with nothing; cash places 1/1/5; pawn 13 at 2; gun shops 1. The interior check works in game (deli 8F142B3B: 0 guards, 3 next door).

## 1.12.20: after the first bank robbery (298A7957, 1.12.19)
- Seen in game: tellers of a bank empty their tills by themselves once guns are out. 18000 goes 13000, 8000, then 2000 at a time: model 171950A2 = 5000, 30122F21 = 2000 (from the order they came in). They lie loose on the counter when not attached.
- 1.12.19 took 20 props around each till for money (nothing known about the till before) and stood at them for minutes. Now only bundles, or things with an item of a size, or cash.
- The first tills order got lost: the teller at till 2 was fatally injured, at_the_till still found him, hold_teller said he is gone, over and over.
- The game doesn't note down what the partner takes, so the bag stayed at 0%. Bundles are now deleted and their item put in the bag (_GET_OBJECT_ITEM_HASH, else 38AA25DF): not seen in game.
- _STUFF_ROBBERY_ITEM_FOR_PED(partner, 2, site, 2, till, prop) walked them there and took a bag out; _FROM_OBJECT did nothing in 12 s.
- Guards: TASK_SHOOT_WITH_WEAPON mode 1 at a place gave no shot. Now at the ped with +0x49 and +0x4D set, as the scripts do, and a bullet of the mod's own if none is seen in 2.5 s. The partner joins in only after you hit, downed or killed a guard; 4 s between two guards.

## 1.12.21: buttons as the game sees them (Tequila and other launchers)
- Report from a player on Tequila (log: 1.10.0, VISE 0.9.9, same game build): rob offered 18 times and seat 9 times, never chosen, last input a keyboard. Those rows only listened to R2 and L2 of the launcher's controller. Not proven, no answer from the player yet.
- is_down(): own key, then "its row in the menu was chosen" (_GET_HAS_INTERACTION_BEEN_COMPLETED), then the launcher's or our own controller, then the game: IS_CONTROL_PRESSED(0, INPUT_SCRIPT_RUP, _RRIGHT, _RDOWN, _LB, _RB, _LT, _RT, _RS, _PAD_DOWN, _PAD_LEFT, _PAD_RIGHT, INPUT_CONTEXT_A, _B, _X, _Y, _LT, _RT, INPUT_ATTACK for R2, INPUT_AIM for L2). All names are used by the game's scripts. D-pad up and L3 aren't known.
- First person (R3) takes the game's only without a controller of the launcher's, as it counts frames.
- Log "crims: opened, by ...", debug view line "Input: ...". Not seen in game yet.

## 1.12.22: which tool a lock takes, people in the way, the money at once
- 1.12.21 is confirmed by the player on Tequila: the buttons work there.
- Interactions are in data.rpf/a9b703374090dbe0.zmt. Group "generic" (doors): C8A25754 snap gun, 264B3697 screwdriver, 793F9E0F the same without a tool, 7AEDD24A, 211C3488 and others. Group "Vehicles": 68CEFCEE and F8C56C5B also use a screwdriver.
- The game's choice (0xD20EF0): list of doors around at 0xA951B80 (count 0xA951B7C, 0x80 bytes each: +0x28 the door, +0x30 place, +0x71 bits of what can be done there). Bit 2 -> 0x36E6DC0 snap gun, bit 3 -> 0x36E6480 screwdriver or bare hands, by 0x36E5020: door record (0x686700 by door id) +0x34 & 0x201000 == 0x1000. Log: "the lock takes the ...: door flags ..., the game offers ...". Read from the code, NOT seen in game yet.
- Names of tools in the scripts: tool_snap_gun, tool_screwdriver, tool_slim_jim, tool_key_cloner, tool_crowbar, tool_lockpick, tool_bolt_cutters. MinigameType: 8 slim jim, 17 screwdriver, 20 key cloner, 21 snap gun.
- Cars: how the game chooses between slim jim and key cloner isn't known. Debug view and log ("car: ...") show lock state, _SUPPORTS_VEHICLE_KEYS, _VEHICLE_IS_KEY_LOCKED of the car next to you, to hold against the game's own prompt.
- Bank 298A7957 with 1.12.20/21: 14 bundles, 55000, bag to 70%. Items of the bundles: 171950A2 = 0E75D177, 30122F21 = 4D394EFD, each 5% of a bag. Missed: he held a teller for 25 s while money lay at two tills, and bundles put down more than 8 s after a till last fell weren't noticed.

## 1.12.23: the prompt decides, a real shot, people sent out, grabs of three
- 1.12.22 in game: the screwdriver shows. The lock opened by itself after 12 seconds: that was the mod's own limit, not the game. The prompt waits. Finished = the clip 3A2C7FD0 or B7C6BC4E of the sets 4B375787 / 520473AD (state EDDF41D9). Left = "exit" (728E4B44) of C575C92A (state 6AD08B3F).
- TASK_SHOOT_WITH_WEAPON in mode 1 needs a firing pattern at +0x44 (C6EE6B4C, e8bbb61c f_2603f). It was 0, so they only aimed. If no shot comes: TASK_COMBAT_PED. Not seen in game yet.
- SET_ENTITY_NO_COLLISION_ENTITY (0x13B7360) works, but the walking task still goes around people. Those within 2.5 m of the panel or recorder are sent to where the partner was at the order. Not seen in game yet.
- Tills: the first grab waited up to 12 s for a bag, and took everything within 1.9 m. Now 1 s, and two or three from one pile (0.7 m).

## 1.12.24
- 1.12.23 in game: real shots, but 0.4 to 2.6 s after the order, up to 3.8 s in a fight. Guards who gave up were shot. Money was taken through a wall.
- A shot is seen by IS_PED_SHOOTING or by TIME_SINCE_PED_LAST_SHOT (seconds).
- Gave up: PED::_IS_PED_INTIMIDATED (task 16E, 0x5E8F0E0), IS_PED_FLEEING, TASK::IS_PED_CUFFED. _IS_PED_COWERING always says no in this build.

## 1.12.25: which tool a door takes (corrects 1.12.22)
- What can be done at a door: 0xE7C7D0(which, person, entry) for 0 to 6, jump table 0x6758D6C. It goes by the record (+0x34) and the sort of door (component 0x4FBBE70 +0x50, byte +0xD).
  - 2, snap gun (0xE7CFC0): sort 1 or 9, 0x1000 without 0x200000, closed, from the outside.
  - 3, screwdriver (0xE7CC00): sort 17 or 18 (rolls up), 0x1000 from outside, always from inside. 0x36E5020 only picks between screwdriver and bare hands there.
  - 4, explosives (0xE7D1B0): sort 1, 3 to 8 or 12, 0x100 without 0x1000, not barred (0x400).
  - Seen: 01001CC3 = snap gun, 01000101 = explosives, 010010C3 = the back garage door of a pawn shop, screwdriver.
- 1.12.24 in game: tellers were never told to empty the tills, 12 s each went into looking for a clear line. Now all of them are told at once, without a line.
- _TASK_FORCE_SHOOT_AT_ENTITY_WHILE_AIMING with pattern C6EE6B4C did nothing for 0.5 s. The scripts mostly give it 0. Not seen in game yet.

## 1.12.26
- 1.12.25 in game: tellers empty their tills at once. The snap gun was used on a bank vault: door flags 01000001, no 0x1000 (pick) and no 0x100 (blow open). Only 0x1000 counts now. The handle of a door can be another one by the time they get there, so its sort is kept.
- Aiming already, TASK_SHOOT_WITH_WEAPON in mode 1 gave no shot in 0.7 s. _TASK_FORCE_SHOOT_AT_ENTITY_WHILE_AIMING with pattern 0 did after 0.27 and 0.83 s. That one comes first now.
- _STUFF_ROBBERY_ITEM_FOR_PED for the partner ended at once, six times in a row. They walk by themselves to a place with a clear line over the counter. The task is only for the bag.
- The bar of the game when someone notices you: 434 from the middle of the screen (of 1080 high), 22 degrees long, filled from the middle.

## 1.12.26: together after a load (by kunaiss, from Partner Memory 1.1.2)
- 0x28B8330 (slot, type): every save of the story starts here. 0x289D6D0 (slot, ?, ?): a load, 0 when it was taken. 0x78CCD78 state and 0x692CF3C result of a save: 1 busy, 0 saved, 2 failed. 0x78B4880: name of the save last used, "SARC0015". Slot 15 is the autosave.
- While you are apart the game's script keeps your partner frozen, hidden and without collision, in lists by script and reason: record 0x51CCAF0 of the object 0x350170, lists at +0x10, off the list with 0x19D0A70. A script can only take back its own. Its reasons: 268DC584, 994EDFE1, 9B210C12.
- Meet Up on focus: the list of kinds that aren't offered is at *(0xA9B3E18) + 0x1B04, 16 at most. 0x36D6610 adds one.
- Changed for this mod: started or switched on while you play, nobody is moved. Without that a hot reload counted as a load.

## 1.12.27
- 1.12.26 in game: guards, doors, the security and the respawn work. The bar was blinking: it was only drawn on the ten steps a second of the order, not every frame.
- From the order to shoot to the shot: 0.83, 0.89 and 0.93 s, aiming already. Told a second time: 1.46 and 1.55 s. The bar is timed for 0.85 s.
- After a load the partner stood 1.8 m from the player for 15 s: on their head. Checked after a load now.

## 1.12.28 to 1.12.50
- The slim jim (0xF556F2B6) and the key cloner (0x18476421) at a car are player actions, not interactions with the car. 0x68CEFCEE and 0xF8C56C5B are the screwdriver at the boot.
- TASK_ENTER_VEHICLE with flag 64 puts them in the seat at once. Flag 1 walks and opens the door.
- Model hashes are the low 64 bits of MurmurHash3 x64 128 of the name in lower case. Headings and the angles for attaching are in radians.
- _RESET_GAMEPLAY_CAM_HEADING_AND_PITCH turns the camera straight forward at once.

## 1.12.51 to 1.12.56: money on the counter
- The handle of a loose bundle is another one on the next frame. A bundle is known by its place.
- _STUFF_ROBBERY_ITEM_FOR_PED mode 2: the bag is out 1.4 to 1.6 s later when they stay at the money. Left alone, it walks them behind the counter.

## 1.12.57 to 1.12.60: guards
- TASK_SHOOT_WITH_WEAPON takes a person at +0x04, or a place at +0x30 with +0x04 empty. Bones for a place: knees 55120 and 43312, feet 45454 and 33646, hands 34606 and 22798, elbows 53675 and 54187.
- TASK_COMBAT_PED: the game picks the target.
- The angle of the gameplay camera is in radians.
- Seen in the game: config flag 844 does not take the blue of focus mode off a person. The lock-on reads it too (read from code).

## 1.12.61 to 1.12.80: guards, continued
- Pink in focus mode, seen in the game: the guard goes on the list of who focus mode leaves alone, and gets the colour on channel 5. 844 alone does nothing visible.
- TASK_TURN_PED_TO_FACE_COORD works for the partner, also with the gun in hand: 82 to 18 degrees in 1.1 s. TASK_ACHIEVE_HEADING does not. CLEAR_PED_TASKS stops a turn that is going on.
- TASK_SHOOT_WITH_WEAPON on someone who is not in front of them often gives no shot. Turn first.

## 1.12.81 to 1.12.87: the partner empties the tills
- _STUFF_ROBBERY_ITEM_FOR_PED mode 2 empties a till for the partner, straight into the bag. Seen in the game.
- A till has a state at +0x228: 0 closed, 1 open, 2 empty. _TRIGGER_ROBBERY_ITEM_EVENT(site, 2, till, nobody, 1406223089) opens the drawer.
- TASK_FLEE_PED takes people out of the store. TASK_COWER keeps them in it.
- IS_PED_INCAPACITATED goes back to no after a while for someone who still lies there. Task 0x65 in the list at +0x350 stays.

## 1.12.89 to 1.12.94: a sticky bomb on a door
- There is no task for planting. The clips are in dictionary 0x3A3F365D: fwd_mid_enter 0x686179DD, fwd_mid_base 0x2B8B613A.
- MISC::SHOOT_SINGLE_BULLET_BETWEEN_COORDS_IGNORE_ENTITY makes no bomb. Seen in the game.
- What works: the model on the door as a plain thing, and FIRE::ADD_OWNED_EXPLOSION kind 1 in front of the door. The 4th value is the strength: 0.2 opens the door.

## 1.12.95 to 1.12.102: the glow, and the wave in it
- _SET_HIGHLIGHT_FOR_ENTITY takes any entity. The handle of a door is dead on the next frame: look the door up again every frame, or the glow stays on.
- The wave in the glow follows the game's time, which the partner menu slows to 0.10. The mod writes the times for the shaders once more after 0xFFD1B0.

## 1.12.103 to 1.12.112: locks and ways
- PLAYER::DISABLE_PLAYER_FIRING reads neither of its arguments. It switches off "attack" and "attack from a vehicle" for one frame. The prompt at a lock does not need them.
- Asking for a way with TASK_FOLLOW_NAV_MESH_TO_COORD makes them walk, also when there is none. NAVMESH_REQUEST_PATH asks while they stand still.
- A door can be locked and stand ajar.

## 1.12.116 to 1.12.119: people in the way
- Ped config flag 67, PCF_DisablePedAvoidance: with it the partner walks through people instead of waiting for them. Seen in the game.
- GET_INTERIOR_FROM_COLLISION tells the floor in front of a shop window from the one behind it.
- WAS_PED_KNOCKED_OUT is a state of now, not of the past.

## 1.12.120 to 1.12.122: first person
- WriteProcessMemory on the game's own memory took about 0.6 ms in a block of 256 MB. A plain write after VirtualQuery takes 0.7 microseconds.
- The rows of a menu page share one thing they hang on, made with the first row: a place if the record of that row's button has one, else the player's head. The game drops the record of a button together with its own row, so write the place again right before the rows are made.

## 1.12.125 (released as 1.13.0)
- Seen in game: a finished key clone unlocked the car, and the mod still said Unlock cancelled. It looks every frame if you get into the car, but at the prompt only four times a second. Now it cancels only while the car is locked. The fix hasn't been seen in the game yet.
- Seen in game: for 8 seconds after a till gets emptier, every new thing near it that has a size counts as money. In a jewellery store that can be a piece of jewellery (961EDE90), and the partner gets stuck there. Now only the known bundles, marked bills and things with cash count. Not seen in the game yet.
