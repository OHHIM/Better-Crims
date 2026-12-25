# Better Crims

A mod for GTA VI that makes your partner keep up with you. When you take a gun from the trunk, change clothes, put on a mask or stow a bag, they do the same.

It works whether you play as Jason or Lucia. Every feature has its own switch and is off until you turn it on.

![A long gun highlighted in the trunk wheel. Pressing the button takes its pink star away and puts it back, then Lucia takes the gun from the trunk.](docs/images/preferred-guns.webp)

## Features

### Preferred guns

Each character has a preferred long gun for each of the two slots. To set one, highlight it in the trunk wheel and press Triangle (Y on Xbox, F on keyboard). A pink star marks it there and in the normal weapon wheel.

From then on, when you take a long gun from the trunk, your partner takes theirs for that slot.

### Quick equip

![Lucia opens the trunk wheel with no long guns and closes it carrying both. A few seconds later Jason has his two as well.](docs/images/quick-equip.webp)

In the trunk wheel, tap D-pad left (left arrow on keyboard) to take out both of your preferred guns at once. Your partner takes theirs too.

### Clean clothes

![Lucia changes outfit twice at the back of a car. Each time, Jason changes into a different outfit a moment later.](docs/images/clean-clothes.webp)

Change at your vehicle into clothes the police don't recognise. If they know what your partner is wearing, your partner changes into one of their saved outfits that the police don't know.

There is a second switch for people who want their partner to change every time they do.

### Masks

![Lucia puts on a full mask. Jason pulls up a neck gaiter, then adds a hat and glasses. When she takes the mask off, his come off as well.](docs/images/masks.webp)

The game already gives your partner a gaiter or bandana when you put on a full mask. With this on, they add the hat and glasses they wore last. Take your mask off and all of theirs comes off.

### Bags in the trunk

![Lucia puts a stash bag in the trunk and the storage count goes from one to two. Jason's bag follows and it goes to three.](docs/images/bags-in-the-trunk.webp)

Put a stash bag in the trunk and your partner puts theirs in as well, as many as fit. It works at any vehicle you stand at.

### Full bags

When you fill your stash bag, you hand it to your partner without opening a menu. Each of you can carry two.

## What you need

- GTA VI, Xbox build 1.0.2.1, on PC
- [VISE](https://github.com/letilav0/VISE) 0.9.9

I made and tested it with VODKA 0.9.2. I have not tried other launchers or builds.

## Install

1. Close the game.
2. Download `better_crims.asi` from the [latest release](https://github.com/OHHIM/Better-Crims/releases/latest) and put it in your launcher's `plugins` folder.
3. Start the game and open the VISE mods menu. Go to Extensions & Custom Menus, then Better Crims.
4. Turn on what you want.

| Switch | Feature |
|---|---|
| Take long guns from the trunk | Preferred guns and quick equip |
| Change out of known clothes | Clean clothes |
| Always change with you | Your partner changes every time you do |
| Hat and glasses with a gaiter | Masks |
| Hand over full bags | Full bags |
| Partner stows bags too | Bags in the trunk |

The same menu has three buttons that do something once, right away: change your partner's outfit, hand over your bag, and have your partner stow their bags.

To remove the mod, close the game and delete `better_crims.asi` and `better_crims.json` from the `plugins` folder.

## Good to know

- Nothing happens during missions or cutscenes.
- Your partner needs saved outfits before they can change into one.
- The button pictures are untested on controllers other than PlayStation.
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
