# Helping with Better Crims

Make your pull request against the `dev` branch. `main` is the last full release.

## Setting up

1. `pip install ziglang`, then `python build.py`. This makes `better_crims.asi`.
2. Put it in the `plugins` folder, see [Install](README.md#install).
3. With `enable_plugin_watch = true` in `vise.ini` you can copy a new build over the old one while the game runs. It loads when the game isn't paused. Look for `Better Crims x.y.z loaded` in `crims.log`.

## Checks

- `python run_tests.py path/to/luau` runs all checks without the game. It needs a built copy of [Luau](https://github.com/luau-lang/luau) in a folder named `b` or `build` inside it. They have only been run on Linux. On Windows, use WSL.
- `python tools/check_names.py path/to/vi-natives src/better_crims.cpp src/security.hpp src/crims_menu.hpp src/survey.hpp src/tills.hpp src/partner_memory.hpp src/layouts.hpp src/live_map.hpp` finds functions the game doesn't have.
- The checks use a made-up game. They show that the mod's own logic is right, not that the game does what we think. Say in your pull request what you saw in the game.
- `tests/stores` has real stores, saved in the game with "Save store layouts" on the Debug tab: floor, walls, doors, and where the people stood. The checks play orders in them. To add one, copy `better_crims_layout_<site>.json` from the `plugins` folder.
- `python tests/live.py` shows a map of what your partner does while you play. Turn on Debugging and Live map first.

## Where things are

| File | What it does |
|---|---|
| `src/better_crims.cpp` | Settings, guns, clothes, masks, bags, seat, first person, robbing and the debug view |
| `src/crims_menu.hpp` | The Crims page in your partner's menu |
| `src/security.hpp` | Doors, alarm panels, recorders and guards |
| `src/tills.hpp` | Tellers and money |
| `src/survey.hpp`, `src/layouts.hpp` | The list of stores, and the layout of one store for the checks |
| `src/live_map.hpp` | What the live map shows |
| `src/partner_memory.hpp` | Together after a load, by kunaiss. Its checks are in `tests/partner_memory.cpp` |
| `src/pause_page.hpp`, `src/game_font.hpp` | The page in the pause menu, and its font |
| `src/host_vise.hpp`, `src/sony_pad.hpp` | Everything that talks to VISE and Windows |
| `src/game_write.hpp`, `src/picture_clock.hpp` | Writing to the game quickly, and the speed of the pink glow in the menu |
| `vise` | The parts of the VISE 1.2.5 SDK the mod is built with |
| `docs/research` | What is known about the game |

## Rules

- Your partner stays in the store while they rob.
- Never delete a bag with loot in it.
- Your partner only hurts guards, and never kills them. A guard who gives up is wounded like the others.
- People are only sent away from a till. In every other order they stay and your partner walks through them. People on the floor are ignored.
- Your partner walks. No teleporting.
- The game's own orders and menus keep working.
- Nothing happens in missions or cutscenes.
- A new feature gets its own switch, is off until it is turned on, and shows what it is doing in the debug view (End, with Debugging on). Without Debugging the log stays nearly empty.
- If the game isn't the version we know, the mod leaves its code alone. Check the bytes before you call or change anything by address.
- Works next to Extended Trunk Outfits, More Saved Outfits, ExtendedShops and Kerosene.
- `VEHICLE::GET_CLOSEST_VEHICLE` crashed the game. Don't use it.

## Open

- **A bundle at the first till.** At the first grab, while the bag is still coming out, a bundle can fall. Your partner goes back for it later without a bag. Look for `a kind of grab without the mark` in the log.
- **Ways in.** In a store with several locked doors next to each other your partner can still pick the wrong one. Once they gave up on a door after 3 seconds (`the game has no way any more`).
- **Gun near a wall in first person.** `wall_ahead` takes the angle of the camera for degrees. It is in radians.
- **Vaults.** A bank vault (01000001) has no lock to pick.
- **Waiting in a car.** At about 30 m a script of the game sends a waiting partner away. Which one isn't known.
- **Buttons.** D-pad up and L3 don't work in launchers that hide the controller. The game's own names for them aren't known.
- VODKA, VCRR, Tequila, controllers other than PlayStation, and keyboards need testing.
