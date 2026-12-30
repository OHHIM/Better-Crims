# Better Crims

A mod for GTA VI that makes your partner keep up with you, adds its own page of orders to their menu, and gives you a first person view.

When you take a gun from the trunk, change clothes, put on a mask or stow a bag, your partner does the same. You can send them to the passenger seat, or tell them to rob the store you are in or switch off its alarm. It works whether you play as Jason or Lucia, in VODKA, Darner and Tequila. Every feature has its own switch and is off until you turn it on.

![Ten clips, one after the other. Preferred guns: Lucia marks a gun in the trunk wheel with a pink star and takes it out. Quick equip: Lucia takes both guns with one press and Jason has his two as well. Clean clothes: Lucia changes at the trunk and Jason changes after her. Masks: Jason covers his face when Lucia puts on a mask. Bags in the trunk: Lucia stows her bag and Jason stows his. Passenger seat: Jason sends Lucia to the passenger seat and calls her out again. Rob the place: Lucia gives the order and Jason smashes a display case and fills his bag. Rush: Lucia tells Jason to hurry. First person while aiming, and first person while walking.](docs/images/better-crims.webp)

This is the `dev` branch. It has things that are still being tested. To help, read [CONTRIBUTING.md](CONTRIBUTING.md). What is known about the game is in [docs/research](docs/research/README.md).

[**Download the latest release**](https://github.com/OHHIM/Better-Crims/releases/latest)

- [Features](#features)
- [The Crims page](#the-crims-page)
- [Rob the place](#rob-the-place)
- [Rush](#rush)
- [Disable security](#disable-security)
- [Passenger seat](#passenger-seat)
- [Guns](#guns)
- [Clothes and masks](#clothes-and-masks)
- [Bags](#bags)
- [Together after a load](#together-after-a-load)
- [First person](#first-person)
- [Settings and buttons](#settings-and-buttons)
- [Install](#install)

## Features

| Feature | What it does | Switch in the menu |
|---|---|---|
| [Rob the place](#rob-the-place) | Your partner empties the display cases or the tills of the store you are in and hands you each full bag. | Tell your partner to rob the place |
| [Rush](#rush) | They hurry while they rob, but lose some of the loot. | The same switch |
| [Disable security](#disable-security) | Your partner switches off the alarm of a store, takes the tape of its cameras, unlocks a door, or takes out the guards. Still being tested. | Tell your partner to disable the security |
| [Passenger seat](#passenger-seat) | Send your partner to the passenger seat, and call them out again. | Send partner to the passenger seat |
| [Preferred guns](#guns) | One long gun for each slot, for each character. When you take yours out of the trunk, your partner takes theirs. | Take long guns from the trunk |
| [Quick equip](#guns) | One press in the trunk wheel takes out both of your preferred guns. | Take long guns from the trunk |
| [Clean clothes](#clothes-and-masks) | You change into clothes the police don't know, and your partner does too. | Change out of known clothes, Always change with you |
| [Masks](#clothes-and-masks) | You put on a full mask, and your partner adds a hat and glasses to their gaiter or bandana. | Hat and glasses with a gaiter |
| [Bags in the trunk](#bags) | You stow a stash bag, and your partner stows theirs. | Partner stows bags too |
| [Full bags](#bags) | Your stash bag is full, and you hand it to your partner without opening a menu. | Hand over full bags |
| [Together after a load](#together-after-a-load) | You saved with your partner next to you, and they are there again when you load that save. New in this version. | Partner next to you after a load |
| [First person](#first-person) | First person on foot and while aiming, with a field of view slider. | First person with R3 |
| [Pause menu page](#settings-and-buttons) | All settings and buttons on a page of their own in the pause menu. | Always there |

## The Crims page

Hold D-pad right to open your partner's menu and press R2 (RT on Xbox) for Crims. It opens a page with the orders of this mod, like the game's own Hand Over page. The game's orders stay where they were.

| Order | PlayStation | Xbox |
|---|---|---|
| Rob The Place | Triangle | Y |
| Disable Security | Circle | B |
| Unlock The Door | Square | X |
| Passenger Seat | Cross | A |

An order is only on the page when your partner can do it there. The clips below are from an older version, which had the orders in the first menu.

## Rob the place

![Lucia opens Jason's menu in a jewellery store and picks Rob The Place. He smashes a display case, empties it into his bag and goes on to the next one.](docs/images/rob-the-place.webp)

In a store, open the [Crims page](#the-crims-page) and press Triangle (Y on Xbox).

- They go from case to case, smash the glass and empty each one into their stash bag, until nothing is left.
- In a store without display cases they empty the tills. In a jewellery store they leave the till alone.
- In a bank they tell all tellers to empty their tills, and put the money in their bag as it comes. They hurt nobody for it. People in the store don't interrupt them.
- They plan their way through the store, and climb over a counter when that is shorter than walking around it.
- When their bag is full, they hand it to you and go on. If you have no room, they keep it in their hand and fill another.
- You can keep your gun out while they work.

To stop them, press the button on the Crims page again or give them any other order. The order isn't there during missions, or while you are in a vehicle.

## Rush

![Lucia looks at Jason while he robs the store and presses the Rush button. The prompt changes to Slow Down and he takes more from each case at a time.](docs/images/rush.webp)

While your partner robs a store, hold L2 (LT on Xbox) and look at them. Above their name is a new prompt, Rush. Press R2 (RT on Xbox) and they hurry.

| | Normal | Rush |
|---|---|---|
| Takes from a case | A third at a time | Half at a time |
| A case with fewer than five pieces | As above | Everything in one grab |
| Loot | Keeps all of it | Loses one grab in five |

Press it again to slow them down.

R2 is also the button to shoot, so with a gun in your hand the prompt is only there if you put Rush on [another button](#settings-and-buttons). In the clip it is on R1.

## Disable security

In a store with an alarm, a camera recorder or guards, open the [Crims page](#the-crims-page) and press Circle (B on Xbox).

- They switch off the alarm panel and take the tape out of the camera recorder, whichever is closest to them first.
- They have no gun in their hands while they do it.
- If a guard is near it, they shoot the guard in the leg and go on. The guard lives.
- In a store without an alarm and a recorder, like most banks, the order is Take Out The Guards. Your partner takes about half of the guards in the room you are in, and the others are yours. They shoot at an arm or a leg after a warning, then go on to the next, and wait when someone stands in the way. A pink bar, like the one the game shows when someone notices you, points to that guard and fills up until the shot. Guards who give up are left alone. With Glow on the guard turned on, the guards your partner chose glow pink.
- At a locked door they use a snap gun, or a screwdriver at one that rolls up. You finish the prompt on your screen. They can't open bank vaults or doors that need explosives.
- To open one door and nothing else, look at it and press Square (X on Xbox) on the Crims page.
- Small words near the bottom of the screen tell you when the alarm is off and when the tape is out.
- To stop them, press the button on the Crims page again.

This is still being tested, see [Good to know](#good-to-know).

## Passenger seat

Open the [Crims page](#the-crims-page) and press Cross (A on Xbox). What it does depends on where your partner is.

| Your partner is | The menu says | They |
|---|---|---|
| On foot | Passenger Seat | Get into the car you stand next to and wait for you. If there is none, they go to the last car you used, however far it is. If that one is gone, they take another car near you. |
| At the wheel | Move Over | Slide across to the passenger seat. You Drive sends them back. |
| In any other seat | Get Out | Get out and follow you again |

If the car is locked, they unlock it with a key cloner or a slim jim, and you finish the prompt on your screen. Both of you say something when you give the order. The order isn't there while you're in a vehicle yourself. [Watch the clip](docs/images/passenger-seat.webp).

## Guns

**Preferred guns.** Each character has one long gun for each of the two slots. Highlight it in the trunk wheel and press Triangle (Y on Xbox, F on keyboard). A pink star marks it, here and in the normal weapon wheel. Play as your partner to set theirs. From then on, when you take a long gun out of the trunk, your partner takes theirs for that slot. [Watch the clip](docs/images/preferred-guns.webp).

**Quick equip.** Tap D-pad left (left arrow on keyboard) in the trunk wheel to take out both of your preferred guns at once. Your partner takes theirs too. [Watch the clip](docs/images/quick-equip.webp).

## Clothes and masks

**Clean clothes.** Change at your vehicle into clothes the police don't recognise. If they know what your partner is wearing, your partner changes into a saved outfit they don't know. With Always change with you on, your partner changes every time you do, also when their own clothes are fine. Your partner needs saved outfits for this. [Watch the clip](docs/images/clean-clothes.webp).

**Masks.** The game gives your partner a gaiter or bandana when you put on a full mask. With this on, they add the hat and glasses they wore last. Take yours off and all of theirs comes off. [Watch the clip](docs/images/masks.webp).

The menu also has a button that changes your partner's outfit right away.

## Bags

**Bags in the trunk.** Put a stash bag in the trunk of any vehicle and your partner puts theirs in too, as many as fit. [Watch the clip](docs/images/bags-in-the-trunk.webp).

**Full bags.** Fill your stash bag and you hand it to your partner without opening a menu. Each of you can carry two.

The menu also has two buttons that work right away: hand over your bag, and have your partner stow their bags.

## Together after a load

Every save, autosaves too, remembers if your partner was with you. When you load it, they are next to you again and follow you. If you start in a car, they are in the passenger seat. If you were alone, you stay alone.

- It works for saves you make after you turned it on.
- It does nothing in missions.
- While you are together, the game no longer offers Meet Up when you look at your partner.
- Your saves are not changed. The notes are in `better_crims_saves.ini` in the `plugins` folder.
- Take Partner Memory out of your `plugins` folder if you have it. Its notes are taken over.

This is made by [kunaiss](https://github.com/kunaiss).

## First person

R3 is a click of the right stick.

| When | R3 does this |
|---|---|
| Walking, or in a car | Switches between third and first person |
| Aiming | Goes from third person to down the sights or scope, then to first person with the gun lower, then back to third person |
| Held | Looks behind you, as in the normal game |
| With L3 | Focus, as in the normal game |

First person stays on when you stop aiming, until you click R3 again. If a wall is right in front of you, the gun won't fire, so you can't shoot through it. Watch the clips: [aiming](docs/images/first-person-aiming.webp), [walking](docs/images/first-person-walking.webp).

**Field of view.** A slider sets how wide you see in first person, from 60 to 120 degrees. 84 is the game's own. Zooming in while you aim stays as strong as it was. If you set a first person field of view in VODKA or Larp-More-Better, the mod uses that one until you move the slider.

If your launcher holds the game in first person by itself, R3 can't take you out of it. The mod tells you when that happens. In VODKA the key for that is F7.

## Settings and buttons

There are two places for the settings, and they stay the same in both.

- **The pause menu.** Better Crims has its own row there, with a gear. The page looks like the game's settings and has three tabs: Partner, Camera and Buttons. L1 and R1 change tabs. Square sets one row back to normal. Hold Triangle to set everything back to normal, which also turns all features off.
- **The VISE mods menu.** Go to Extensions & Custom Menus, then Better Crims. The buttons that do something right away are only here.

You can change the button and the key for everything the mod does. Choose the row, then press the button, key or mouse button you want.

| Action | Controller | Xbox | Keyboard |
|---|---|---|---|
| Set preferred gun | Triangle | Y | F |
| Quick equip | D-pad left | D-pad left | Left arrow |
| First person | R3 | RS | Not set |
| Crims page | R2 | RT | Not set |
| Rob the place | Triangle | Y | Not set |
| Disable security | Circle | B | Not set |
| Unlock a door | Square | X | Not set |
| Passenger seat | Cross | A | Not set |
| Rush | R2 | RT | Not set |

The Crims page can only go on L2, R2, L3 or R3, because the other buttons already do something in that menu. The orders on the page can go on Triangle, Circle, Cross or Square.

## Install

You need GTA VI, Xbox build 1.0.2.1, on PC and [VISE](https://github.com/letilav0/VISE), 0.9.9 or newer. The newest version of the mod is tested with VISE 1.2.0 in Darner.

1. Close the game.
2. Download `better_crims.asi` from the [releases page](https://github.com/OHHIM/Better-Crims/releases) and put it in the `plugins` folder. With VODKA that is the one of the launcher, with Darner the one next to `darner.exe`, with VCRR the one in `bin`. In Tequila the folder is called `mods`.
3. Start the game, open the pause menu and choose Better Crims.
4. Turn on what you want.

To update, close the game and replace `better_crims.asi`. Your settings are kept.

To remove the mod, close the game and delete `better_crims.asi`, `better_crims.json`, `better_crims_saves.ini`, `crims.log` and `crims.old.log` from the `plugins` folder.

## Good to know

- Your partner does nothing during missions or cutscenes.
- If your partner disappears, their bags can go with them. Put the bags in the trunk before you leave.
- If a chair is in front of a display case, your partner may take the loot without breaking the glass.
- If you aim near a safehouse in first person, the gun can sit in the wrong place. Third person is fine there.
- Disable security: if your partner stands still, wait a few seconds. They try again from another spot.
- I tested it with VODKA and Darner and a PlayStation controller. In Darner the mod reads that controller itself. A player confirmed that the buttons work in Tequila. The button pictures are untested on other controllers.
- If something goes wrong in a store, press End to show what your partner is doing and send me a picture with your `crims.log`. It is off every time the game starts.
- The mod keeps its own log, `crims.log`, in the `plugins` folder. It is new at every start; the one before is `crims.old.log`. After a crash, copy it before you start the game twice.
- No game files are changed. The mod edits a few bytes of two game scripts in memory: one so quick equip puts each gun in the right slot, one so your mask doesn't take off your partner's hat and glasses. Through VISE it also steps in at four places in the game's code: one for the first person field of view, one so your partner always swings at the glass, and two to see that you save or load. If the game version is different, it leaves them alone.

## Build it yourself

You need Python.

```
pip install ziglang
python build.py
```

This makes `better_crims.asi` in the same folder. The checks run without the game. They need a built copy of [Luau](https://github.com/luau-lang/luau):

```
python run_tests.py path/to/luau
```

## Credits

- [kunaiss](https://github.com/kunaiss) made Together after a load, first as the plugin Partner Memory, and the changes to the security order and the log of this mod in [pull request 2](https://github.com/OHHIM/Better-Crims/pull/2).
- [VISE](https://github.com/letilav0/VISE) (MIT) runs the mod. The files in `vise/` come from it.
- [Kerosene](https://github.com/ACDevkit/Kerosene) and [Deep Pockets](https://github.com/tv7/DeepPockets) (both MIT) showed how the gun inventory is laid out and what the guns are called.
- Extended Trunk Outfits by Vausito (MIT) showed how to edit a game script in memory safely.

## Licence

[MIT](LICENSE). The files in `vise/` keep [their own MIT licence](vise/LICENSE).
