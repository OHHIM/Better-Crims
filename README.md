# Better Crims

A mod for GTA VI that makes your partner keep up with you, adds an order to their menu, and gives you a first person view.

When you take a gun from the trunk, change clothes, put on a mask or stow a bag, your partner does the same. It works whether you play as Jason or Lucia. Every feature has its own switch and is off until you turn it on.

![Eight clips playing together. Quick equip: Lucia takes both guns from the trunk wheel and Jason ends up with his two. Preferred guns: a pink star marks a gun in the wheel. Clean clothes: Jason changes outfit after Lucia does. Masks: Jason covers his face when Lucia puts on a mask. Bags in the trunk: Jason stows his bag after Lucia. First person while aiming: the view goes from third person to down the sights to first person. First person while walking: the view looks behind, then goes back to third person. Passenger seat: Jason picks Passenger Seat in the partner menu and Lucia gets into the car, then he picks Get Out and she gets out.](docs/images/better-crims.webp)

[**Download the latest release**](https://github.com/OHHIM/Better-Crims/releases/latest)

## Features

| Feature | What it does | Switch in the menu |
|---|---|---|
| Quick equip | Tap D-pad left (left arrow on keyboard) in the trunk wheel to take out both of your preferred guns. Your partner takes theirs too. | Take long guns from the trunk |
| Preferred guns | Each character has one long gun for each of the two slots. Highlight it in the trunk wheel and press Triangle (Y on Xbox, F on keyboard). A pink star marks it. When you take a long gun out, your partner takes theirs for that slot. | Take long guns from the trunk |
| Clean clothes | Change at your vehicle into clothes the police don't recognise. If they know what your partner is wearing, your partner changes into a saved outfit they don't know. | Change out of known clothes |
| | The same, but your partner changes every time you do. | Always change with you |
| Masks | The game gives your partner a gaiter or bandana when you put on a full mask. With this on, they add the hat and glasses they wore last. Take yours off and all of theirs comes off. | Hat and glasses with a gaiter |
| Bags in the trunk | Put a stash bag in the trunk of any vehicle and your partner puts theirs in too, as many as fit. | Partner stows bags too |
| Full bags | Fill your stash bag and you hand it to your partner without opening a menu. Each of you can carry two. | Hand over full bags |
| Passenger seat | Send your partner to the passenger seat of your last car, and call them out again. [How it works](#passenger-seat). | Send partner to the passenger seat |
| First person | Switch to first person on foot or while aiming. [How it works](#first-person-controls). | First person with R3 |

The same menu has three buttons that do something once, right away: change your partner's outfit, hand over your bag, and have your partner stow their bags.

### Passenger seat

Hold D-pad right to open your partner's menu, then press L2 (LT on Xbox). What it does depends on where your partner is.

| Your partner is | The menu says | They |
|---|---|---|
| On foot | Passenger Seat | Go to the last car you used, however far it is, get in and wait for you |
| At the wheel | Move Over | Slide across to the passenger seat. You Drive sends them back. |
| In any other seat | Get Out | Get out and follow you again |

Both of you say something when you give the order. The order isn't there while you're in a vehicle yourself. I have only tried it on a controller.

### First person controls

R3 is a click of the right stick.

| When | R3 does this |
|---|---|
| Walking | Switches between third and first person |
| Aiming | Goes from third person to down the sights or scope, then to first person with the gun lower, then back to third person |
| Held | Looks behind you, as in the normal game |
| With L3 | Focus, as in the normal game |

First person stays on when you stop aiming, until you click R3 again. If a wall is right in front of you, the gun won't fire, so you can't shoot through it.

## Install

You need GTA VI, Xbox build 1.0.2.1, on PC and [VISE](https://github.com/letilav0/VISE) 0.9.9.

1. Close the game.
2. Download `better_crims.asi` from the [latest release](https://github.com/OHHIM/Better-Crims/releases/latest) and put it in your launcher's `plugins` folder.
3. Start the game and open the VISE mods menu. Go to Extensions & Custom Menus, then Better Crims.
4. Turn on what you want.

To remove the mod, close the game and delete `better_crims.asi` and `better_crims.json` from the `plugins` folder.

## Good to know

- Your partner does nothing during missions or cutscenes.
- Your partner needs saved outfits before they can change into one.
- If you aim near a safehouse in first person, the gun can sit in the wrong place. Third person is fine there.
- I made and tested it with VODKA 0.9.2 and a PlayStation controller. I have not tried other launchers or builds, and the button pictures are untested on other controllers.
- No game files are changed. The mod edits a few bytes of two game scripts in memory: one so quick equip puts each gun in the right slot, one so your mask doesn't take off your partner's hat and glasses. If the game version is different, it leaves them alone.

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

- [VISE](https://github.com/letilav0/VISE) (MIT) runs the mod. The files in `vise/` come from it.
- [Kerosene](https://github.com/ACDevkit/Kerosene) and [Deep Pockets](https://github.com/tv7/DeepPockets) (both MIT) showed how the gun inventory is laid out and what the guns are called.
- Extended Trunk Outfits by Vausito (MIT) showed how to edit a game script in memory safely.

## Licence

[MIT](LICENSE). The files in `vise/` keep [their own MIT licence](vise/LICENSE).
