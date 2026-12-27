# Built in 1.3.0 (25 December 2026)

The rule: under his full mask the partner also gets hat and glasses when their own mask leaves room (gaiter, bandana). When his mask comes off, the partner's mask, hat and glasses ALL come off.
Code: `sync_masks` and `mask_partner`. Log lines: `masks: your mask ... is on, a full one`, `masks: ... to add, ... to take off`, `masks: ... puts it on: true`, and as a warning `masks: outfit ... itself changed` (then a saved outfit was altered: fix that first).
The conflict list call with the hand-made array is new in the game too. 1.3.0 also no longer takes "hat and glasses off" for a change of clothes.

# RESULT OF THE GAME TEST (25 Dec 2026)

- **The game already copies masks, hats and glasses to the partner, one kind at a time.** You put a mask on: the partner puts theirs on. Off: theirs off. The same for hats and for glasses. Both characters, both wheels, also with different kinds of mask. Better Crims has no code for this. The line below that says the partner only talks about masks is WRONG.
- The game picks the partner's item itself; it looks like the last one they used.
- What it does not do: a mask alone brings only the partner's mask, not their hat and glasses. That part is what the mod adds.
- Not tested: you wear hat and glasses, then a full-face mask pushes them off. Does the partner lose theirs too?
- `WeaponWheelRoot` +0x103 = 1 on the Items tab, page 4 and page 5: confirmed.
- Whole outfits are chosen in that tab too, so "Items tab open" is not enough: a mask that changes together with two or more other clothes is an outfit change.
- Inventory record +0x28 = 1 follows what is worn, for both: confirmed.
- A gaiter can also hide the face in state `base` (2F3AAB01, 222EEBD6 in an outfit); trust `face_concealed`, not the state.

# Masks: what the game does (25 Dec 2026, read from its scripts; nothing changed in the mod yet)

[code] = read in the game's scripts or program, [open] = needs the game.

## Is the face hidden
- [code] `PED::_IS_PED_WEARING_ITEM_WITH_TAG(ped, joaat("pedappearance"), joaat("face_concealed"))`. Works for any mask, also from clothing mods that carry the tag.
- Do NOT use `_IS_PED_WEARING_ITEM_IN_CATEGORY` with `face_concealed` (0x9C5D9C90): per vi-natives it is not in this build's table and always gives false.

## Two kinds of mask
- [code] An outfit is a list of kits, each with a state. Kit categories that are masks: 1963323202 `masks`, -1083077830 (neck gaiters), -1191653202 `bandanas`. Style (`style` property): `neckgaiter`, `bandana`, `balaclava`, `respirator`, ...
- [code] Neck gaiter: stays on, only its state changes: `raised` = over the face, `base` = on the neck. (gamemodes f_11f5ae)
- [code] Bandana: `base` = over the face, `DOWN` = lowered.
- [code] All other masks: put in the outfit, or taken out.
- [code] The game's own "mask off" (shared f_5e77d2): if the mask has a lowered state use that, otherwise remove it. Hat and glasses are not touched: exactly that rule.

## Does it leave room for a hat and glasses
- [code] The game's rule: `MISC::_GET_GARMENT_CATEGORY_AND_CONFLICTS(kit | state << 32, &category, &array)` lists the categories a kit pushes out; everything in those categories is removed first (shared f_5e737e). No list of masks needed.
- [code] The third argument must be a script array. A zeroed one faults. A hand-made one is enough and nothing is allocated: +0x08 count 0, +0x0C capacity (64), +0x10 element size 4, +0x14 0, +0x20 pointer to a fake type with byte +0x6C = 1 and u16 +0x70 = 4, elements from +0x28 (program 0x143EB1D10, 0x140E5EEE0, 0x1414A2360). Only possible in the plugin, not in Luau. [open] not run yet.

## What the partner owns
- [code] Wardrobe: `INVENTORY_FIND_GUID_AT_SLOT(inventory, 4)`, then the children in a slot: mask 837782796, hat -1606948449, glasses 1730017037. The kit of an item is at +0x18 of `ITEMDATABASE_FILLOUT_ITEM_INFO`. Record +0x28 = 1 means worn now: [game] seen for both of them (his mask 88C33563, her sunglasses 7496486E).
- [game] She owns 45 masks, 55 hats, 53 glasses; he 59, 91, 48. So the mod has to pick one.
- [open] The few that are in the wheel are not in the inventory (parts 5 to 12 were read); the game's scripts keep them. Proposal: the mod remembers the last mask, hat and glasses each of them wore, like it does with guns.
- [code] Which one the game takes (story f_502f): the equipped one, else the last used of that kind, else any they own.

## The partner can wear one
- [code] The story puts masks on the partner's ped and takes them off through the same functions as for the player (story f_3d18 / f_3e89 with slot 837782796, called at 40133 to 40223 and in f_1e01fe).
- [code] Outside those scripts the partner only talks about masks: story f_3657d5 / f_2d5bb9 set speech flags, nothing is put on.
- Plan: the way the mod already dresses the partner (copy their look, change the mask's state or insert/remove it, load, apply). Confirmed in the game for whole outfits.
- [open] Whether the wardrobe's "equipped" mark must follow (`INVENTORY::_INVENTORY_EQUIP_ITEM_WITH_GUID(inventory, &guid, on, joaat("Default"))`, plain pointers).

## When
- `WeaponWheelRoot` +0x103 = Items tab [open]. Page 4 weapon wheel, 5 trunk wheel.

## Next
Test: as each character put on and take off a gaiter and a full-face mask in the Items tab of both wheels, with a hat and glasses on. Read the [BCM] lines: states, what gets pushed off, the tab bytes, the +0x28 marks.
`vodla\scripts\BetterCrims_MaskProbe.luau` only reads; its lines start with [BCM]. Take it out of `scripts` after the test.

## 1.3.2 (25 December): partner's hat and glasses no longer come off first

Cause: script `story`, f_2e5381. Your full mask pushes your own hat and glasses off, the game sees "player has none, partner has" and takes the partner's off. The mod put them back about 3 seconds later.
Fix: `patch::g_hats` in host_vise.hpp changes the two "take off" blocks in memory (code 0x2e6274 and 0x2e6400, 42 bytes each) to skip while loc.0 (you are masked) is set. Bytes of story.zscript, name64 d2601e252151e04b, code at +0x180. Only while the masks switch is on, checked by hash, put back when off. Log: `[BC] hats: ready`.

## Hot reload

VISE has it built in: `enable_plugin_watch = true` in vise.ini. VISE runs a copy from plugins\.vise-hot, so the .asi in plugins is not locked: copy the new build over it and VISE swaps it in. Plugins that look for files next to themselves get the wrong folder: better_crims handles that since 1.3.2, ExtendedShops too, vise-textures does not (it would look for mods\textures in the wrong place).
