# Neo Geo CD compatibility

Automatic run (`tools/batch_ngcd.sh` + `tools/batch_report.py`) over 93 images: 2400 frames headless in
interpreter mode with start/key presses, as of 2026-11-27.

**"Image" only means: the screen is not a single colour** – not that the game is playable or free of
errors. Manual tests are still pending.

Result: **92 of 93 with an image.** Open: *Shinsetsu Samurai Spirits (fan translation)* – it now loads
(3837 files on the disc, previously it failed at a fixed limit of 512) and uses the BIOS loading VBlank
`$C0A518`, but hangs in a wait loop. **Cause (2026-11-29, verified with Rizin on a RAM snapshot and
`NGL_BREAK`):** the translation loads `EXT_SYS.PRG` (`$132000`), its own CD driver. It writes drive commands
into the BIOS-internal ring buffer `$10F472` (write pointer `$10F651`, `$1329BC`), programs the LC8951
decoder directly (`$FF0101/$FF0103`, `$1328A4`) and waits at `$133874` until the read pointer `$10F650`
catches up. Only the CD communication interrupt of the real BIOS advances it (vector `$58` → `$C004EC`,
decoder `$54` → `$C004F2`). Supporting it would mean modelling the CD drive protocol and the LC8951 –
emulator work for an unofficial title, so it is deferred.

Important fixes on the way from 68 → 92: correct load list format, upload/MESS_OUT/FIX_CLEAR/LSP_1st,
"drive ready" flags, the BIOS request sequence (init → request 2), type-8 files with RAM cache, NGCD
interrupt assignment (VBlank L1/`$68`, timer L3/`$64`).

| Game | Status | Sound commands | CD-DA commands | missing BIOS calls |
|---|---|---|---|---|
| 2020 Super Baseball (JP) | image | 213 | 4 | 0 |
| 3 Count Bout (JP) | image | 41 | 7 | 0 |
| ADK World (JP) | image | 24 | 8 | 0 |
| Aero Fighters 2 (JP) | image | 22 | 6 | 0 |
| Aero Fighters 3 (JP) | image | 36 | 7 | 0 |
| Aggressors of Dark Kombat (JP) | image | 41 | 7 | 0 |
| Alpha Mission II (JP) | image | 39 | 13 | 0 |
| Andro Dunos (FR) | image | 109 | 0 | 0 |
| Art of Fighting (JP) | image | 24 | 7 | 0 |
| Art of Fighting 2 (JP) | image | 64 | 7 | 0 |
| Art of Fighting 3 - The Path of the Warrior (NA) | image | 110 | 11 | 0 |
| Bang2 Busters (FR) | image | 38 | 0 | 0 |
| Baseball Stars 2 (JP) | image | 48 | 5 | 0 |
| Baseball Stars Professional (JP) | image | 19 | 4 | 0 |
| Blue's Journey (JP) | image | 17 | 6 | 0 |
| Breakers (JP) | image | 66 | 13 | 0 |
| Burning Fight (JP) | image | 38 | 7 | 0 |
| Crossed Swords (JP) | image | 19 | 7 | 0 |
| Crossed Swords II (JP) | image | 20 | 4 | 0 |
| Cyber-Lip (JP) | image | 25 | 5 | 0 |
| Double Dragon (JP, Rev 1) | image | 157 | 4 | 0 |
| Far East of Eden - Kabuki Klash (JP) | image | 41 | 9 | 0 |
| Fatal Fury - King of Fighters (JP) | image | 40 | 10 | 0 |
| Fatal Fury 2 (JP) | image | 35 | 9 | 0 |
| Fatal Fury 3 - Road to the Final Victory (JP, Rev 3) | image | 85 | 12 | 0 |
| Fatal Fury Special (JP, Rev 1) | image | 79 | 12 | 0 |
| Football Frenzy (JP) | image | 24 | 7 | 0 |
| Galaxy Fight - Universal Warriors (JP) | image | 79 | 4 | 0 |
| Ghost Pilots (JP) | image | 29 | 5 | 0 |
| Ironclad (JP) | image | 62 | 3 | 0 |
| Karnov's Revenge (JP) | image | 57 | 4 | 0 |
| King of the Monsters 2 (JP) | image | 44 | 9 | 0 |
| Last Hope (DE) | image | 17 | 3 | 0 |
| Last Resort (JP) | image | 374 | 310 | 0 |
| League Bowling (JP) | image | 26 | 3 | 0 |
| Magical Drop II (JP) | image | 20 | 7 | 0 |
| Magician Lord (JP) | image | 31 | 8 | 0 |
| Metal Slug (JP) | image | 17 | 2 | 0 |
| Metal Slug 2 (JP) | image | 40 | 4 | 0 |
| Mutation Nation (JP) | image | 188 | 4 | 0 |
| Nam-1975 (JP) | image | 33 | 12 | 0 |
| Neo Drift Out - New Technology (JP) | image | 24 | 7 | 0 |
| Neo Turf Masters (JP) | image | 23 | 3 | 0 |
| Ninja Combat (JP) | image | 447 | 4 | 0 |
| Ninja Commando (JP) | image | 20 | 8 | 0 |
| Ninja Master's - Haou Ninpou Chou (JP) | image | 46 | 4 | 0 |
| Over Top (JP) | image | 160 | 7 | 0 |
| Pleasure Goal - 5 on 5 Mini Soccer (JP) | image | 23 | 9 | 0 |
| Power Spikes II (JP) | image | 5 | 5 | 0 |
| Pulstar (JP) | image | 17 | 8 | 0 |
| Puzzle Bobble (JP) | image | 84 | 4 | 0 |
| Puzzled (JP) | image | 56 | 7 | 0 |
| Ragnagard (JP) | image | 59 | 7 | 0 |
| Real Bout Fatal Fury (JP) | image | 111 | 12 | 0 |
| Real Bout Fatal Fury 2 - The Newcomers (JP) | image | 135 | 12 | 0 |
| Real Bout Fatal Fury Special (JP) | image | 127 | 7 | 0 |
| Riding Hero (JP) | image | 26 | 9 | 0 |
| Robo Army (JP) | image | 78 | 4 | 0 |
| Samurai Shodown (JP) | image | 76 | 6 | 0 |
| Samurai Shodown II (JP) | image | 108 | 9 | 0 |
| Samurai Shodown III - Blades of Blood (JP) | image | 54 | 7 | 0 |
| Samurai Shodown IV - Amakusa's Revenge (JP) | image | 48 | 8 | 0 |
| Savage Reign (JP, Rev 1) | image | 121 | 8 | 0 |
| Sengoku (JP) | image | 117 | 7 | 0 |
| Sengoku 2 (JP) | image | 45 | 9 | 0 |
| Shinsetsu Samurai Spirits - Bushidou Retsuden (English Translated, Rev 1.1) | black | 0 | 0 | 0 |
| Soccer Brawl (JP) | image | 18 | 8 | 0 |
| Street Slam (JP) | image | 75 | 3 | 0 |
| Super Sidekicks (JP) | image | 71 | 8 | 0 |
| Super Sidekicks 2 - The World Championship (JP) | image | 12 | 5 | 0 |
| Super Sidekicks 3 - The Next Glory (JP) | image | 15 | 6 | 0 |
| The King of Fighters '94 (JP, Rev 1) | image | 32 | 5 | 0 |
| The King of Fighters '95 (JP, Rev 1) | image | 29 | 4 | 0 |
| The King of Fighters '96 (JP) | image | 32 | 4 | 0 |
| The King of Fighters '97 (JP) | image | 20 | 4 | 0 |
| The King of Fighters '98 - The Slugfest (JP) | image | 18 | 4 | 0 |
| The King of Fighters '99 - Millennium Battle (JP) | image | 22 | 4 | 0 |
| The Last Blade (JP) | image | 90 | 26 | 0 |
| The Last Blade 2 (JP) | image | 73 | 25 | 0 |
| The Super Spy (JP) | image | 81 | 6 | 0 |
| Thrash Rally (JP) | image | 11 | 4 | 0 |
| Top Hunter - Roddy & Cathy (JP) | image | 43 | 10 | 0 |
| Top Player's Golf (JP) | image | 15 | 4 | 0 |
| Treasure of the Caribbean (FR) | image | 9 | 1 | 0 |
| Twinkle Star Sprites (JP) | image | 28 | 9 | 0 |
| Viewpoint (JP) | image | 16 | 3 | 0 |
| Voltage Fighter Gowcaizer (JP) | image | 55 | 5 | 0 |
| Windjammers (JP) | image | 85 | 3 | 0 |
| World Heroes (JP) | image | 7 | 4 | 0 |
| World Heroes 2 (JP) | image | 31 | 8 | 0 |
| World Heroes 2 Jet (JP) | image | 66 | 9 | 0 |
| World Heroes Perfect (JP, Rev 1) | image | 51 | 7 | 0 |
| Zintrick (JP) | image | 36 | 7 | 0 |

## Comparison with Geolith (M3, as of 2026-11-29)

Tool `tools/geolith_compare.py` (with `tools/scene_compare.py`): the launcher (HLE BIOS, interpreter)
against Geolith (real CD BIOS, libretro through `build/lr_harness`). Geolith settings: region Japan,
loading without drive time, no overscan crop, raw palette – with these the Art of Fighting 2 title screen
is pixel-identical. The offset (BIOS boot sequence, ~900 frames) is found by cross-correlation without
input, limited to 700–1400; then the same key script as the recompilation pipeline, shifted for Geolith.
Scene comparison: every launcher image (80×56) against the most similar Geolith image in a window around
the tracked offset; "equal" = mean colour deviation < 8.

**How to read it:** the first 2000 frames (start, title, menus, first scene) are the meaningful value.
After that, fights drift apart over time (chips coupled per raster line instead of per instruction), so
"overall" drops even for titles without errors (Art of Fighting 2: 91 % / 81 %).

Result (2026-11-29, late): 65 titles 90–100 %, 18 titles 75–89 %, 9 titles 50–74 %, none below; Shinsetsu
Samurai Spirits without an image.

Found and fixed:
- **Art of Fighting** – `.OBJ` sprites are run-length encoded (BIOS `$C09E64`, `docs/bios-hle.md`); the
  logo was broken, now 100 % / pixel-identical.
- **Last Resort** (50 → 100 %) – the CD BIOS presets sprite memory before the game starts (`$C091D6`:
  SCB1 = 0, SCB2 = `$0FFF`, SCB3 = 0, SCB4 = `$B000`); the game never sets SCB2 for its intro and
  explanation screen, with shrink 0 the sprites appeared as stripes.
- **Measurement errors Samurai Shodown II** (35 → 96 %), Neo Turf Masters (83 → 99 %) – the offset tracking
  drifted away over static titles with sparkle; the scene comparison now has a noise tolerance.

Checked, no error in the launcher (image pairs inspected, cause verified):
- **Cyber-Lip** – a foreign character in the FIX layer is a blinking element of the game.
- **Breakers, Double Dragon, Samurai Shodown III** – same flow, the game picks a different random opponent;
  afterwards the fights differ.
- **Sengoku** – request 2 toggles the word `$100080` (code `$11A2`) and thereby selects the starting phase of
  the attract loop. Request 0 does not initialise it; on real hardware a leftover of the BIOS boot animation
  sits there (object slots from `$100000`, head `$0081`, verified with a Geolith RAM snapshot), so Geolith
  starts with the demo and the launcher (zeroed RAM) with the intro. The game is correct; the BIOS leftovers
  are deliberately not reproduced.
- **Magical Drop II, The Last Blade, Twinkle Star Sprites, Ragnagard** – the same screens, fades/wipes
  shifted in time.
- **Real Bout Fatal Fury 2** – the same fight, characters at different positions over time.

All titles below 75 % have thus been inspected.

| Game | equal up to frame 2000 | equal overall | offset |
|---|---|---|---|
| 2020 Super Baseball (JP) | 82 % | 90 % | +912 |
| 3 Count Bout (JP) | 97 % | 86 % | +908 |
| ADK World (JP) | 98 % | 64 % | +908 |
| Aero Fighters 2 (JP) | 99 % | 99 % | +916 |
| Aero Fighters 3 (JP) | 95 % | 97 % | +904 |
| Aggressors of Dark Kombat (JP) | 87 % | 42 % | +936 |
| Alpha Mission II (JP) | 99 % | 81 % | +928 |
| Andro Dunos (FR) | 97 % | 98 % | +900 |
| Art of Fighting (JP) | 100 % | 99 % | +912 |
| Art of Fighting 2 (JP) | 91 % | 81 % | +912 |
| Art of Fighting 3 - The Path of the Warrior (NA) | 79 % | 70 % | +888 |
| Bang2 Busters (FR) | 98 % | 99 % | +904 |
| Baseball Stars 2 (JP) | 92 % | 96 % | +908 |
| Baseball Stars Professional (JP) | 91 % | 96 % | +968 |
| Blue's Journey (JP) | 98 % | 98 % | +908 |
| Breakers (JP) | 54 % | 27 % | +1064 |
| Burning Fight (JP) | 100 % | 100 % | +912 |
| Crossed Swords (JP) | 100 % | 100 % | +916 |
| Crossed Swords II (JP) | 100 % | 94 % | +908 |
| Cyber-Lip (JP) | 98 % | 98 % | +908 |
| Double Dragon (JP, Rev 1) | 58 % | 29 % | +904 |
| Far East of Eden - Kabuki Klash (JP) | 98 % | 88 % | +1252 |
| Fatal Fury - King of Fighters (JP) | 97 % | 97 % | +908 |
| Fatal Fury 2 (JP) | 100 % | 100 % | +904 |
| Fatal Fury 3 - Road to the Final Victory (JP, Rev 3) | 95 % | 56 % | +904 |
| Fatal Fury Special (JP, Rev 1) | 95 % | 46 % | +904 |
| Football Frenzy (JP) | 99 % | 89 % | +908 |
| Galaxy Fight - Universal Warriors (JP) | 96 % | 58 % | +904 |
| Ghost Pilots (JP) | 100 % | 100 % | +908 |
| Ironclad (JP) | 97 % | 98 % | +904 |
| Karnov's Revenge (JP) | 98 % | 90 % | +904 |
| King of the Monsters 2 (JP) | 99 % | 87 % | +912 |
| Last Hope (DE) | 100 % | 100 % | +904 |
| Last Resort (JP) | 100 % | 98 % | +1048 |
| League Bowling (JP) | 88 % | 94 % | +904 |
| Magical Drop II (JP) | 55 % | 27 % | +908 |
| Magician Lord (JP) | 93 % | 97 % | +900 |
| Metal Slug (JP) | 100 % | 100 % | +908 |
| Metal Slug 2 (JP) | 98 % | 99 % | +912 |
| Mutation Nation (JP) | 87 % | 93 % | +908 |
| Nam-1975 (JP) | 100 % | 100 % | +908 |
| Neo Drift Out - New Technology (JP) | 100 % | 99 % | +908 |
| Neo Turf Masters (JP) | 99 % | 99 % | +904 |
| Ninja Combat (JP) | 99 % | 99 % | +916 |
| Ninja Commando (JP) | 98 % | 99 % | +908 |
| Ninja Master's - Haou Ninpou Chou (JP) | 98 % | 87 % | +904 |
| Over Top (JP) | 98 % | 85 % | +904 |
| Pleasure Goal - 5 on 5 Mini Soccer (JP) | 99 % | 98 % | +912 |
| Power Spikes II (JP) | 99 % | 99 % | +912 |
| Pulstar (JP) | 100 % | 100 % | +908 |
| Puzzle Bobble (JP) | 100 % | 97 % | +904 |
| Puzzled (JP) | 100 % | 99 % | +908 |
| Ragnagard (JP) | 58 % | 28 % | +900 |
| Real Bout Fatal Fury (JP) | 89 % | 50 % | +904 |
| Real Bout Fatal Fury 2 - The Newcomers (JP) | 72 % | 34 % | +920 |
| Real Bout Fatal Fury Special (JP) | 87 % | 59 % | +904 |
| Riding Hero (JP) | 98 % | 99 % | +908 |
| Robo Army (JP) | 100 % | 98 % | +912 |
| Samurai Shodown (JP) | 97 % | 48 % | +904 |
| Samurai Shodown II (JP) | 96 % | 85 % | +904 |
| Samurai Shodown III - Blades of Blood (JP) | 74 % | 36 % | +908 |
| Samurai Shodown IV - Amakusa's Revenge (JP) | 86 % | 43 % | +920 |
| Savage Reign (JP, Rev 1) | 88 % | 68 % | +904 |
| Sengoku (JP) | 59 % | 77 % | +700 |
| Sengoku 2 (JP) | 78 % | 87 % | +908 |
| Shinsetsu Samurai Spirits - Bushidou Retsuden (English Translated, Rev 1.1) | – | – | no image (own CD driver, see above) |
| Soccer Brawl (JP) | 95 % | 97 % | +908 |
| Street Slam (JP) | 88 % | 80 % | +904 |
| Super Sidekicks (JP) | 97 % | 96 % | +908 |
| Super Sidekicks 2 - The World Championship (JP) | 100 % | 100 % | +904 |
| Super Sidekicks 3 - The Next Glory (JP) | 100 % | 100 % | +892 |
| The King of Fighters '94 (JP, Rev 1) | 76 % | 38 % | +904 |
| The King of Fighters '95 (JP, Rev 1) | 86 % | 44 % | +904 |
| The King of Fighters '96 (JP) | 86 % | 45 % | +900 |
| The King of Fighters '97 (JP) | 100 % | 73 % | +904 |
| The King of Fighters '98 - The Slugfest (JP) | 98 % | 94 % | +904 |
| The King of Fighters '99 - Millennium Battle (JP) | 100 % | 100 % | +904 |
| The Last Blade (JP) | 55 % | 24 % | +904 |
| The Last Blade 2 (JP) | 97 % | 74 % | +896 |
| The Super Spy (JP) | 100 % | 99 % | +908 |
| Thrash Rally (JP) | 98 % | 86 % | +912 |
| Top Hunter - Roddy & Cathy (JP) | 96 % | 98 % | +908 |
| Top Player's Golf (JP) | 100 % | 100 % | +908 |
| Treasure of the Caribbean (FR) | 99 % | 99 % | +896 |
| Twinkle Star Sprites (JP) | 57 % | 44 % | +904 |
| Viewpoint (JP) | 89 % | 94 % | +904 |
| Voltage Fighter Gowcaizer (JP) | 94 % | 50 % | +908 |
| Windjammers (JP) | 98 % | 52 % | +888 |
| World Heroes (JP) | 98 % | 72 % | +912 |
| World Heroes 2 (JP) | 94 % | 46 % | +904 |
| World Heroes 2 Jet (JP) | 86 % | 50 % | +904 |
| World Heroes Perfect (JP, Rev 1) | 79 % | 41 % | +904 |
| Zintrick (JP) | 83 % | 92 % | +912 |