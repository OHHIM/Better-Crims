# First person FOV (1.9.21)

- Asked for by players: the view is too narrow, and it should be the same as their Larp-More-Better setting.
- Larp-More-Better (GPL-3.0, github.com/larp-more-better/larp-more-better, read at eb5ba05): slider "First-Person FOV (Experimental)", 60 to 120, saved as `[controls] first_person_fov` in `lmb.toml` next to larp-launcher.exe; 0 is off. The launcher starts the game with `--config "...\lmb.toml"`. It only works while ITS first person is on (apps/larp/src/first_person_fov.rs), never in the game's own first person, which this mod uses.
- VODKA: `[picture] first_person_fov` in data\7952987A\settings.ini.
- How it is applied: the game hands its final camera to the renderer in 0xF51CB0 (rcx the frame, +0x50 the vertical angle; the game's own is 54, that is 84 across 16:9). A VISE hook (ABI 1.6) on it changes the angle when the player's own camera is the only one and the view mode is 2. When the angle is not the game's own any more, another mod was first and it is left alone.
- Log: "fov: ...", "fov seen: ...".

## 1.9.28: "forced back into first person"

F7 is VODKA's own hotkey for its first person view, which holds the camera there every frame. The debug view of this mod was on F7 too, so one press did both. The debug view is on End now (F1 to F4, F6 to F11 are all taken by VODKA, VISE or its menus). When the view is still first person a second after R3 asked for third, a message says that the launcher's own is on.
