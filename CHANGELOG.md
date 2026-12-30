# Changelog

## 1.12.60 (test version)

Everything since 1.12.27. Tested in Darner with VISE 1.2.0. The last changes to the guards (1.12.60) haven't been seen working in the game yet.

New:

- Glow on the guard: the guards your partner takes out glow pink until they are down. In focus mode they should lose the game's blue, so the pink shows. Off until you turn it on.
- Passenger seat: at a locked car your partner uses a key cloner or a slim jim, and you finish the prompt. The order in the menu becomes Cancel Unlock while they work.
- The version is in the Debug section of the settings.

Changed:

- Guards: your partner takes about half of the guards in the room you are in. The others are yours. Guards with a gun in their hands come first.
- Guards: the shot goes at a knee, foot, hand or elbow. If someone stands in the way, your partner waits, and leaves that guard alone after 4 seconds.
- Banks: your partner waits in front of the counter until a teller is done, and puts each bundle in the bag once.

Fixed:

- The bar at a guard started almost full. It waits until your partner aims now.
- The arrow to the guard only pointed the right way when you looked north.
- The settings page in the pause menu works with frame generation on.
- The partner menu could end up in the corner of the screen.
- Crims was missing from the menu with a PlayStation controller when a second, idle controller was there.
- Saved outfits: one that can't be loaded is skipped, they don't snap back, and two outfits no longer mix. The list in the trunk wheel no longer jumps back to the start.
- Together after a load: switching characters stays in the same place, and Split Up works the first time.
- The camera faces forward when you leave first person.

## 1.12.27 (test version)

Seen working in game with 1.12.26: guards, unlocking doors, disabling the security, and your partner next to you after a load.

Changed:

- Every message of the mod is now in the style of the game's prompts, in pink. Where the mod can't draw, it is a subtitle.

Fixed:

- The bar that points to the guard was blinking. It is also full when the shot falls now, not before or after.
- After a load your partner could stand on your head.
- If the game or the mod stopped in the middle of an order, your partner reacts to things again the next time.

## 1.12.26 (test version)

The changes haven't been seen working in the game yet, except where kunaiss tested them.

New, by [kunaiss](https://github.com/kunaiss):

- Together after a load: your partner is next to you again when you load a save you made together. It was the plugin Partner Memory. Off until you turn it on.
- The mod keeps its own log, `crims.log`, and the one of the start before.
- Small words on the screen when the alarm is off and when the tape is out.

Changed, by kunaiss in [pull request 2](https://github.com/OHHIM/Better-Crims/pull/2):

- Disable security: whichever is closest comes first, the alarm or the recorder. It was always the alarm.
- Your partner waits less at doors, and looks for the way to the next thing while they work on the first.
- Garage doors: they stand before the middle, and finish the animation so the door isn't locked again.

Changed:

- Guards: a pink bar like the game's own points to the guard and fills up until the shot. The pink at the side of the screen is gone.
- Tills: your partner takes the money on the counter first, and only empties a till themselves when nobody else is at it.
- People in the store no longer interrupt your partner while they rob.

Fixed:

- Your partner no longer uses the snap gun on a bank vault.
- They walk to the money by themselves. Before, they could stand still for 10 seconds.

## 1.12.25 (test version)

Includes 1.12.24, which was never released. The changes since then haven't been seen working in the game yet.

New:

- Unlock The Door, on the Crims page (Square, X on Xbox): your partner unlocks the locked door you look at, and does nothing else. If you use Square for another order, it goes on the button that is free.
- Pink at the side of the screen that shows where the guard is your partner is about to shoot. It starts wide and gets smaller until they fire.

Changed:

- Take out the guards: your partner starts it, a second and a half after a warning. You don't have to shoot first.
- All tellers are told to empty their tills at once, and your partner takes the money while they are at it.

Fixed:

- Guards who give up or run are not shot at.
- The snap gun, the screwdriver or nothing: which one a door takes now follows the game's own rules. Doors that need explosives are left alone.
- Money behind a wall or a shutter is no longer taken through it.
- Guards who are still on their feet are not told to empty a till.

## 1.12.23 (test version)

None of this has been seen working in the game yet.

New:

- Debug page: go to the nearest bank, payday loan store, pawn shop or jewelry store, together with your partner.

Fixed:

- A lock no longer opens by itself after 12 seconds. You have to finish the prompt. If you leave it, it comes back.
- Your partner takes out their gun and shoots at a guard themselves. Before, they only aimed and the guard fell down.
- People who stand at an alarm or a recorder are sent out of the way. Walking through them wasn't enough.
- Your partner starts on the money of a teller after about a second. Before, they waited up to 12 seconds for a bag.
- They take two or three bundles at a time from one pile, and no more than fits in their bag.

## 1.12.22 (pre-release)

A test version, for people who want to help with the mod. Things marked "not tested" haven't been seen working in the game yet.

New:

- The Crims page: R2 in your partner's menu opens a page with the orders of this mod. They no longer cover the game's own ones, like Hand Over.
- Disable security: your partner unlocks the doors on the way, switches off the alarm and takes the tape of the cameras.
- Take out the guards: in stores without an alarm or a recorder. Your partner joins in when you have shot a guard. They aim for the leg, so the guard lives.
- Empty the tills: your partner holds the tellers of a bank at gunpoint and puts the money in their bag.
- The orders are named after what a store has, for example Empty The Tills or Take The Tape.
- Screwdriver or snap gun, by what the lock takes. Not tested.
- Debug page: a survey of all stores, and one of their guards.
- Research notes, a list of 738 places that can be robbed, and CONTRIBUTING.md.

Fixed:

- Buttons work in Tequila, and in other launchers where the mod couldn't see the controller or the keyboard.
- Darner: PlayStation controllers work.
- The mod no longer searches gigabytes of memory for the game's font at every start, which caused stutter.
- First person: the round of R3 while you aim no longer skips a view, and your partner's menu stays in view.
- Your partner no longer grabs or strangles people who work in a store.
- Your partner only goes for the guards of the store you are in, not for those next door.
- People no longer get in your partner's way at an alarm or a recorder. Not tested.

Changed:

- New buttons: Triangle to rob, Circle for the security and Cross for the passenger seat, all on the Crims page. If you chose your own buttons for these before, look at them again.

## 1.10.0

Includes everything from the 1.9.20-rc.1 test version.

New:

- Rob the place: a new order in your partner's menu, on R2. They smash the display cases and empty them into their stash bag, or the tills in a store without any, and hand you the bag when it is full. They climb over a counter when that is shorter.
- Rush: hold L2 and look at your partner while they rob, then press R2. They take more at a time, but lose one grab in five.
- A page in the pause menu with all settings and buttons.
- You can choose the button and key for everything the mod does.
- First person has a field of view slider, from 60 to 120 degrees. It can also use the one from your launcher.
- First person: a short click of R3 also works in a car.

Changed:

- Passenger seat: your partner gets into the car you stand next to. If there is none, they go to your last car, and if that one is gone, to another car near you.

Fixed since the test version:

- Your partner now smashes the glass at almost every case, also when you have your gun out.
- They no longer walk all the way around after climbing a counter.
- The Rush prompt no longer disappears.
- The key that shows what your partner is doing is now End. F7 is also a key of VODKA.

## 1.8.7

- Passenger seat: a new order in your partner's menu, on L2. It sends them to the passenger seat of the last car you used, moves them over when they are at the wheel, and calls them out again.

## 1.7.2

- First person with R3: click the right stick while walking to switch between third and first person.
- While you aim, R3 goes round third person, down the sights or scope, and first person with the gun lower.
- In first person the gun doesn't fire when a wall is right in front of you.

## 1.3.2

First public version.

- Preferred guns: set one long gun per slot for each character. Your partner takes theirs when you take yours.
- Quick equip: take out both preferred guns with one press in the trunk wheel.
- Clean clothes: your partner changes into an outfit the police don't know when you do.
- Masks: your partner adds a hat and glasses to their gaiter or bandana when you wear a full mask.
- Full bags: you hand a full stash bag to your partner.
- Bags in the trunk: your partner puts their bags in when you do.
