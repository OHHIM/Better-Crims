# The page in the pause menu (1.9.29)

- Row: VISE ABI 1.5/1.10 register_pause_entry, TOP_LEVEL, the Settings icon (own pictures aren't supported there).
- While the game is paused NO script tick runs (seen: a reload in the pause menu did nothing until the game went on). So the page is drawn on the overlay's thread (register_hud) and what is changed waits for the next tick.
- The game's sprites are no way: 400 a frame for all scripts, a page needs about 600.
- The overlay takes pictures (canvases) of at most 1024 x 1024, 16 of them. The page is one picture made by us, cut in pieces, made again only when something changes (about 25 ms at 1440p).
- The game's font: its archive (scaleform_fontlib.rpf) is closed once the game runs. VISE reads the file at start-up and keeps the bytes (opened_fontlib). They are found in memory by "GFX" + size (926563), on a worker, 5 s for 6.7 GB, drawn by VISE's own kit_atlas.cpp/swf_raster.cpp (MIT, in vise/kit).
- Without VISE's parts or the font there is no row, and everything stays in the VISE menu. The log says why ("font:", "pause page:").
- Places and colours measured on a 2558x1440 picture of the game's Settings page. The palms are drawn by us.
