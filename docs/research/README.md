# Research

What is known about the parts of GTA VI this mod uses. All of it is about the Xbox build 1.0.2.1. Addresses are offsets from the start of the program.

| File | What is in it |
|---|---|
| [partner-orders.md](partner-orders.md) | The partner's menu, passenger seat, robbing, bags, security, doors, guards, tills. By version, oldest first. Later entries correct earlier ones, so read to the end. |
| [masks.md](masks.md) | Masks, hats and glasses, and what your partner copies from you |
| [first-person-fov.md](first-person-fov.md) | The field of view in first person |
| [pause-page.md](pause-page.md) | The page in the pause menu |
| [stores.json](stores.json) | 738 places on the map that can be robbed: what is in them, their guards and a security level |

"Seen in game" means it was tried. Anything without that was read from the code and can be wrong.

## stores.json

- `site`: the number the game's functions take. `kind`: the hash of the sort of place, for example D85C6E4D for a jewellery store. `at`: the place on the map, which can be up in the roof.
- `fixtures`: how many there are of each kind, 0 to 16. 0 camera, 1 safe, 2 till, 3 recorder, 4 door panel, 5 door, 7 alarm panel, 8 bell, 11 display case, 14 rally point.
- `value`: what was in the tills (place 2) and how many pieces were in the cases (place 11).
- `loaded`: false means the game didn't load it during the survey, so its numbers mean nothing.
- `guards` and `level` are only reliable where `checked` is true. `gun_out`: guards who had their gun in their hands. All guards have one.
- Level 4 is four guards or more, 3 is two or three, 2 is one guard or an alarm panel, 1 is a camera or a recorder, 0 is nothing.

The mod can do the survey again: Better Crims > Debug.

## Looking things up yourself

The game's own scripts and files are not in this repository, because they belong to Rockstar. You can read them from your own copy.

- [vi-natives](https://github.com/ragetools/vi-natives): names and arguments of the game's functions. Many names are guesses. Check how the scripts call them.
- vicerpf unpacks the game's archives, turns its data files into XML and shows its scripts as text. Names like `f_2e5381` in the notes are functions in that text.
- `tools/exe.py` shows the code of the game's program: by address, who calls it, and which code uses a number.
