# Helping with Better Crims

Make your pull request against the `dev` branch. `main` is the last full release.

## Setting up

1. `pip install ziglang`, then `python build.py`. This makes `better_crims.asi`.
2. Put it in the `plugins` folder, see [Install](README.md#install).
3. With `enable_plugin_watch = true` in `vise.ini` you can copy a new build over the old one while the game runs. It loads when the game isn't paused. Look for `Better Crims x.y.z loaded` in `vise.log`.

## Checks

- `python run_tests.py path/to/luau` runs all checks without the game. It needs a built copy of [Luau](https://github.com/luau-lang/luau) in a folder named `b` or `build` inside it. They have only been run on Linux. On Windows, use WSL.
- `python tools/check_names.py path/to/vi-natives src/better_crims.cpp src/security.hpp src/crims_menu.hpp src/survey.hpp src/tills.hpp` finds functions the game doesn't have.
- The checks use a made-up game. They show that the mod's own logic is right, not that the game does what we think. Say in your pull request what you saw in the game.

## Where things are

| File | What it does |
|---|---|
| `src/better_crims.cpp` | Settings, guns, clothes, masks, bags, seat, first person, robbing and the debug view |
| `src/crims_menu.hpp` | The Crims page in your partner's menu |
| `src/security.hpp` | Doors, alarm panels, recorders and guards |
| `src/tills.hpp` | Tellers and money |
| `src/survey.hpp` | The list of stores |
| `src/pause_page.hpp`, `src/game_font.hpp` | The page in the pause menu, and its font |
| `src/host_vise.hpp`, `src/sony_pad.hpp` | Everything that talks to VISE and Windows |
| `docs/research` | What is known about the game |

## Rules

- Your partner stays in the store while they rob.
- Never delete a bag with loot in it.
- Your partner only hurts guards, and never kills them.
- The game's own orders and menus keep working.
- Nothing happens in missions or cutscenes.
- A new feature gets its own switch, is off until it is turned on, and shows what it is doing in the debug view (End).
- If the game isn't the version we know, the mod leaves its code alone. Check the bytes before you call or change anything by address.
- Works next to Extended Trunk Outfits, More Saved Outfits, ExtendedShops and Kerosene.
- `VEHICLE::GET_CLOSEST_VEHICLE` crashed the game. Don't use it.

## Open

- **Locks.** The screwdriver was seen in game. Not seen yet: that the lock waits for the prompt, however long you take (`pick` in `src/security.hpp`).
- **Guards.** Until 1.12.22 your partner only aimed, as the order to shoot had no firing pattern. It has one now, and a normal fight as the second try (`wound` in `src/security.hpp`). Not seen in game yet.
- **Money of the tellers.** Two or three bundles a grab, a second after they get there (`src/tills.hpp`). Not seen in game yet.
- **People in the way.** Whoever stands at an alarm or a recorder is sent out of the room (`send_away` in `src/security.hpp`). Not seen in game yet.
- **Cars.** The game has a slim jim and a key cloner. How it chooses between them isn't known. The debug view shows the lock of the car next to you.
- **Buttons.** D-pad up and L3 only work through the launcher. The game's own names for them aren't known.
- Other controllers than PlayStation, and keyboards, need testing.
