# PLAN: from a single-game port to a general Neo Geo launcher

Goal: a native launcher for **all Neo Geo games** – Neo Geo CD (NGCD/CDZ), AES (home cartridge) and MVS
(arcade) – that reads the user's own dumps, translates the 68000 code locally into C and models the
hardware natively. Slang shaders (bundled Sonkun/guest presets) and save states are done; possibly netplay
later. State: 2026-11-30.

Principles (taken from ntm-decomp, sf3comp, neogeorecomp):

1. **No game data, no BIOS, no translated game code in the repository.** Everything is created locally from
   the user's files. CI builds without game data (today: the AppImage workflow; an audit script against
   accidentally committed ROM/BIOS files is still to be written).
2. **No game hacks.** If a game misbehaves, the hardware/BIOS model is corrected. Per game there is only
   *metadata* (file layout, hashes, settings).
3. **Interpreter as the oracle.** Every translated block is checked against Musashi (registers, flags,
   writes). What is not translated runs in the interpreter.
4. **HLE where it can be documented, real BIOS optional.** Every HLE function is verified against the real
   BIOS (as with the first title: CD-DA mailbox, PAT, soft DIPs, BIOS data tables).

---

## 1. Starting point

| Component | State in this repository (at the start) | neogeorecomp (sp00nznet, MIT) |
|---|---|---|
| 68k | Musashi interpreter | **AOT translator 68k→C** + Musashi fallback, `--verify` |
| BIOS | **HLE for NGCD** (load list, CD-DA, card, soft DIPs, data tables) | real MVS BIOS, translated too; no AES, no CD |
| Video | line renderer, zoom, sticky, timer | line renderer |
| Sound | Z80 (chips) + ymfm + CD-DA | Z80 (superzazu) + ymfm, banking |
| Media | CUE/BIN, ISO9660 | P/S/M/V/C ROM files, no ZIP |
| Memory card | ✅ (HLE, one file per entry) | ❌ |
| Games | Art of Fighting 2 (NGCD) playable | Metal Slug, Neo Drift Out (MVS) |

**Consequence:** the two projects complement each other with almost no overlap. neogeorecomp had the more
mature translator and MVS banking, this project NGCD, HLE BIOS, memory card and the analysis tools.
Decision: **adopt neogeorecomp's translator** (MIT, vendored with upstream contributions in mind) instead of
writing one, with our CD/HLE/card components as a separate layer. An evaluation milestone (M2) came first,
because neogeorecomp was still alpha and covered only two games.

### Geolith as reference and code source (checked 2026-11-27)

[Geolith](https://github.com/libretro/geolith-libretro) (Rupert Carmichael, NGCD part Romain Tisserand;
**BSD-3-Clause**; very active) emulates AES, MVS, CD and CDZ with the **real BIOS** (LLE). Components like
ours: Musashi, ymfm (C version); plus its own Z80. Used as a reference only (not in the repository).

| Part | Content (read from the code) | Use for us |
|---|---|---|
| `geo_cd.c` (2240 lines) | NGCD hardware at register level: drive protocol (status, TOC, play, seek, pause, CDZ detection), DMA unit with the BIOS command patterns, transfer areas, bus requests, CD-DA registers, IRQs; sector clock 1×/2× (CDZ) in master clocks; optional BIOS patch against wait loops | basis for an **original mode with the real CD BIOS** (M3) and reference to check our HLE |
| `geo_lc8951.c` | LC8951 CD decoder chip | likewise |
| `geo_m68k.c` / `geo_neo.c` | board models: standard bank switching, NEO-SMA (random generator, scrambled bank addresses, per-game tables), NEO-PVC (palette packing, bank switching), KOF98, Metal Slug X, linkable, PRO-CT0, Brezzasoft, bootlegs; assignment by the header's **NGH number** plus heuristics (P-ROM size) | board/protection model for **M4/M5** |
| `geo_rtc.c`, `geo_memcard.c` | MVS calendar (uPD4990A), memory card | M4 |
| `geo_lspc.c` | sprites, FIX bank switching variants, sprite limit 96 configurable, timer IRQ incl. reload special case, palettes (resistor network model) | comparison with our renderer |
| `geo.c` | 24 MHz master clock, 1536 master clocks/line × 264 lines, 68k/Z80/LSPC/CD interleaved **per instruction** (we: per raster line), watchdog | model for finer coupling (M4b) |
| `NONBUGS` | effects that also occur on real hardware (e.g. Galaxy Fight CD demo, Karnov's Revenge CD demo) | classify differences correctly |

**Limits:** also only instruction-accurate (Musashi) – no substitute for M4b; cartridges only in **.NEO
format** (decrypted), no MAME ZIPs, no decryption – the load layer for MAME sets is our own work (M4/M5).

**Comparison (2026-11-27):** Geolith built as a libretro core, driven by `tools/lr_harness.c`, image
comparison with `tools/frame_compare.py`. First title: images pixel-identical except colour rounding
(≤ 2 steps, palette `raw`), game events (start, sound commands) identical to the raster line. Geolith stays
the **reference for the hardware layer** – the project's goal is static recompilation, not an emulator.

---

## 2. Target architecture (as planned; the actual layout is in the README)

```
launcher/   library, game selection, settings, input mapping
  └─ starts ─▶ one runtime for all systems
core/       board model: dispatcher (translated blocks → Musashi fallback, verify), bus per system,
            LSPC, audio (Z80 + YM2610 + CD-DA), BIOS HLE (CD, AES, MVS) | real BIOS (optional)
media/      ZIP, CHD, CUE/BIN, ISO9660, ROM layouts, decryption
storage/    memory card, backup RAM (MVS), save states
recomp/     68k→C translator (neogeorecomp-based), discovery, feedback loop
frontend/   window, scaling, librashader (slang)
tools/      analysis, audit, golden tests
```

### Flow for the user

1. The launcher points to folders with dumps (ZIP, CHD, CUE/BIN).
2. Detection → game, system, layout. Unknown sets: notice, interpreter mode.
3. **First start:** the interpreter runs immediately. In the background the translator builds a native
   library per game (`~/.cache/neogeo-launcher/recomp/<id>/game.so`). From the next start on it is loaded.
4. Settings per game: region, soft DIPs, shader; controls of both players global (M9).

---

## 3. Milestones

Every milestone has a checkable acceptance criterion.

### M1 – restructuring into a generic project ✅ (mostly)
- ✅ Project renamed (Neo Geo Launcher), CHD read directly, mailbox from the header, load list / upload /
  MESS_OUT / FIX_CLEAR / LSP_1st / layer control.
- ✅ 92 of 93 NGCD titles with an image (open: fan translation *Shinsetsu Samurai Spirits*,
  `docs/compat-ngcd.md`).
- Game-specific constants (mailbox address, file names) derived from the header or the disc like the BIOS
  does (`$107`/`$13A`).

### M2 – evaluation and integration of the translator ✅ (all 93 NGCD titles bit-exact; coverage in §7)
- ✅ neogeorecomp translator vendored (changes marked `NGL:`, intended as upstream contributions) and
  extended: exact mode (budget check per instruction), entry lists, timing like Musashi (MULU/MULS, Scc,
  DBcc, exceptions).
- ✅ Modules per loaded program file (name, address, size, FNV-1a hash), game library via `dlopen`, feedback
  loop (interpreter entries are translated afterwards), `--verify`.
- ✅ The launcher builds a missing game library in the background on first start and loads it from the
  next start on.
- ✅ First title: 100 % native, 0 verify mismatches, 3000 frames bit-identical (RAM/VRAM/Z80/sound).
- ✅ Batch over all 93 NGCD titles (`tools/recomp_batch.py`): every game is translated and compared over
  2400 frames with identical input against the interpreter (RAM/VRAM/Z80 hash per frame), plus a random
  test with 4 seeds. 2026-11-29 (batch v9): all 93 bit-exact, 90 without a fallback address, see §7.
- **Acceptance:** every booting NGCD title ≥ 99 % native and bit-exact to the interpreter in the scripted run.

#### Translator bugs found

| Bug | Symptom | Fix |
|---|---|---|
| `Scc Dn` always 4 cycles | the 68000 needs 6 cycles when the condition is true (Musashi `CYC_SCC_R_TRUE`). Interrupts arrived 2 cycles late → different raster lines, RAM different from frame 6 (2020 Super Baseball) | `emit.c`: `if (cc) ng_cycles += 2` for target Dn, except `st`/`sf` (fixed table values 6/4) |
| `DBcc` with a true condition 14 instead of 12 cycles | the +2 for the expired counter was also added when the condition held; invisible with `dbra`, wrong with `dbne`/`dbeq` (ADK World from frame 54) | `emit.c`: +2 only in the "counter expired" branch |
| Exceptions too expensive | Musashi counts exactly the exception cycles for a taken exception and takes the instruction cycles back (TRAP/ILLEGAL/TRAPV/Line-A/F 34, division by zero 38, CHK 40). The translator counted instruction + 34 (`trap` 38 instead of 34; Breakers from frame 2) | `emit.c`: `emit_exception()` matches the table value |
| PC with the upper byte set | Burning Fight jumps via `$0A017C24`; the dispatcher masked only for the lookup, the routine compared the full value → endless loop with a log flood (cause of the OOM crashes) | `recomp_rt.c`: `CPU.pc` 24 bits; invalid dispatch falls back to the interpreter |
| Code duplication | every routine contained all code reachable from it; shared paths were emitted many times (Power Spikes II: 2.93 million instructions for 105,457 distinct ones, 700 MB of C, gcc > 50 GB) | `recomp.c`: **partition** in exact mode – every instruction only in its owner routine, jumps into foreign code through the dispatcher. Breakers: library 63 → 21 MB, still bit-exact |

Found with `NGL_LINELOG` (PC and cycle overhang per raster line, both modes side by side) and `--verify`
(reports blocks with a different cycle count including the address).

#### Batch result (2400 frames, interpreter vs. recompiled)

**2026-11-27: all 93 NGCD titles bit-exact to the interpreter.** Native share in training 99.5–100 %;
exception Double Dragon (0 %): its main code lives in `DDPRG.ACM` (type-8 copy in 68k RAM) and was not
reported to the recompiler – fixed, then 100 % native and bit-exact.

**Runtime profile** (Breakers, recompiled, sampled with gdb): video ~52 %, sound (Z80/YM) ~27 %, translated
68k code including the dispatcher ~17 %. Headless ~400 fps. On the Neo Geo the 68k is not the bottleneck;
the value of the recompilation lies in the translated, readable C code (phase 3), not in speed. The
partition costs ~8 % of total run time (more dispatcher passes).

**Building without OOM:** C files ≤ 16 MB (otherwise more files), gcc -O1 needs ~70 × the source size;
parallel compilers limited by `MemAvailable` or `NGL_MEM_GB`. Batches as a systemd service with
`MemoryMax` (see README). The compiler runs with `-pipe`, because a full `/tmp` used to cause silent build
failures.

### M3 – Neo Geo CD complete ✅ (acceptance verified; optional points open)
- HLE extended to all entries used by NGCD games (systematic scan over the library; behaviour verified
  against the CD BIOS).
- Comparison runs against Geolith (image per frame) for all booting NGCD titles.
- **Acceptance:** compatibility list, e.g. 20 NGCD titles up to the first fight/level. ✅ verified
  automatically (2026-11-29): with the key script more than 40 titles are in gameplay at frame 2000, 83
  titles match Geolith ≥ 75 % in the first 2000 frames, all others inspected (randomness/time offset/BIOS
  RAM leftover, `docs/compat-ngcd.md`).
- Fix (2026-11-30, reported by the user): Last Blade 2 showed "DISK I/O ERROR (ID = 0003)" at the third
  fight. The game checks after every 8th load list that the BIOS read-check counter `$10FE85` is non-zero
  (the real BIOS counts drive status reports with the expected position, `$EB8A`); the HLE now leaves the
  counters like a working drive. The address occurs on 92 of 93 discs, so other titles were probably
  affected as well; only Last Blade 2 was checked in detail.
- Fix (2026-12-01, reported by the user): Last Blade 2 had no music on some stages. CD-DA track numbers are
  BCD (BIOS `$B73C`); the HLE read them as binary, so `$20`–`$28` asked for tracks 32–40 (silence) and
  `$10`–`$19` played the wrong track. Every disc with ten or more audio tracks could ask for such a track.
  The mailbox now also waits for the track byte like the BIOS (`$B0E4`). Details in `docs/bios-hle.md`.
- Open (optional): loading screens, the real CD BIOS as a reference mode, a manual play test.

### M4 – AES and MVS (cartridge games) ✅ for home mode
- ROM layouts (P/S/M/V/C), ZIP loading, P-ROM banking > 2 MB, Z80 banking, region.
- BIOS: HLE AES for home mode. MVS mode (real BIOS, coins, hardware DIPs) deferred by the user's decision.
- **Acceptance:** Metal Slug, Neo Drift Out, KOF 94/95, Samurai Shodown 2 playable – ✅ (all 113 sets
  bit-exact, `docs/compat-module.md`).

### M4b – hardware accuracy (later)
So far the yardstick is **Musashi**: "bit-exact" means the recompiled code behaves exactly like the
interpreter – not necessarily like the hardware. Musashi computes whole instructions with table cycles,
accepts interrupts only after the instruction (fixed 44 cycles) and knows no bus cycles; 68k, Z80 and video
are synchronised once per raster line. FPGA cores (MiSTer) are based on chip analysis and bus-cycle
accurate. Goal: that accuracy in software without changing the approach (reference interpreter as the
oracle, recompiled code bit-exact to it – only the oracle gets more accurate).

- **Bus-accurate 68000 as the reference:** evaluate e.g. Moira (MIT, from vAmiga) as the oracle; the
  translator emits cycles per bus access instead of per instruction.
- **Finer coupling:** 68k ↔ Z80 ↔ YM2610 ↔ LSPC per cycle or event-driven instead of per raster line; LSPC
  with the VRAM access scheme per pixel clock (sprite limit, raster effects).
- **Reference data from real hardware:** test ROMs on real hardware or the MiSTer core, recordings as golden
  runs.
- **Acceptance:** selected test ROMs and scenes (slowdown, raster effects) match recordings of reference
  hardware; recompiled code bit-exact to the new oracle.

### M5 – protected and encrypted sets ✅
- C/S ROM encryption (CMC42/CMC50), M1/V ROM (CMC50, PCM2), P-ROM protection (SMA, PVC, kof98, mslugx),
  ported from MAME (BSD-3) in `src/cart_prot.c`.
- **Acceptance:** KOF 99/2000/2001, Metal Slug 3/4/5, Garou playable – ✅ (bit-exact).

### M6 – launcher (in progress)
- ✅ Library view (folder scan, status "native/translating/interpreter"), per-game settings, fullscreen,
  integer scaling, in-game menu.
- ✅ Several ROM folders, chosen in the GUI with a folder browser (CD images and cartridge sets may live
  apart).
- ✅ Fullscreen setting applies to the library window and to every game start (2026-11-30).
- ✅ AppImage (2026-11-30): `tools/build_appimage.sh`, installed layout (`bin/`, `share/neogeo-launcher/`,
  `lib/neogeo-launcher/librashader.so`), SDL bundled, build paths removed from all binaries
  (`-ffile-prefix-map`, Rust `--remap-path-prefix`), the script aborts if a home path remains. A local Fedora
  build needs glibc 2.43; releases come from the Ubuntu 22.04 workflow. Icon: `tools/make_icon.py`
  (arcade stick ray-cast as pixel art, no text).
- Open: arcade sticks without SDL controller mapping (details in M9); low input latency as a goal of the output chain.
- ✅ Frame rate (0.4, 2026-12-02): DISPLAY → FRAME RATE. ORIGINAL (VRR): 59.60 Hz (the home/CD clock, also used
  for cartridges, which run in home mode), precise timer (sleep + spin), vsync on. 60 HZ (VSYNC), default: one
  emulated frame per vsync on 60 Hz screens, N per vsync on 120/180/240 Hz, an accumulator at 60 Hz otherwise;
  the game runs 0.7 % faster. AUTO (EXPERIMENTAL): ORIGINAL from 100 Hz up, else 60 Hz (VRR cannot be detected
  through SDL). Sound: resampled from 59.60 to the actual rate (linear), queue steered to 60 ms (±0.5 %
  feedback for clock drift). Vsync that does not wait (offscreen, hidden windows) is detected (passes much
  faster than the refresh) and replaced by the timer; probed again every 30 s. Fast forward switches vsync
  off. Diagnostics: `NGL_PACE_LOG=1` (game fps, passes/s, audio queue every 5 s), `NGL_VSYNC_LOG=1`.
  Offscreen: ORIGINAL 59.60 fps, 60 HZ 60.5 fps (timer fallback incl. probes), queue settles at 60 ms. Not yet
  measured on a real VRR or 60 Hz screen.
- **Acceptance:** a new user gets from dump to game without the command line.

### M7 – comfort
- ✅ Save states (2026-11-30): `src/savestate.{h,c}`, one symmetric `X_state()` per module (main, cart_prot,
  hle_bios, sound, recomp_rt), header with version and structure sizes, miniz-compressed, 10 slots per game
  (`~/.local/share/neogeo-launcher/states/<id>/`), menu pages + F5/F8 (F6/F7 slot). Translated code: an
  activation log (loads + invalidations) is replayed on load. ymfm patched: `ym2610::save_restore` also
  saves `m_last_fm` (FM is computed every 4th sample; without it the first samples after a load were
  undefined). The run mode is stored as well and converted on load (registers in ng_cpu or Musashi, line
  overhang as line_target or ngl_int_carry), so interpreter and native states load either way.
  Check: `tools/state_check.py`. Result: kof94 (native + interpreter), mslug, kof98, mslugx, kof2000 (SMA),
  mslug5/kof2003 (PVC), garou, samsho5 and 5 CD games (Metal Slug, AoF2, FF3, Last Resort, Magician Lord):
  900 frames after the load bit-exact in picture, RAM and sound; Metal Slug CD interpreter -> native and
  native -> interpreter bit-exact (100 % native after the load). No preview images (user decision: they
  would break the retro look of the menu).
- Open: fast forward, screenshots, audio latency options,
  optional rollback netplay (requires determinism).
- **Acceptance:** save state round trip bit-exact (save → load → identical frames).

### M8 – slang shaders ✅ (moved ahead)
- Output through OpenGL 3.3, **librashader** loads `.slangp` presets.
- **Bundled** (user decision, Sonkun gave permission): Sonkun's crt-guest-advanced-hd presets (v3, 810) and
  guest's crt-guest-advanced presets, with only the passes/includes/LUTs they reference from
  libretro/slang-shaders (`tools/vendor_shaders.py`, `third_party/shaders/`, 7.4 MB, licences in
  `LICENSES.md`). No RetroArch paths or symlinks; flat and curved presets are offered.
- 0.2 (2026-12-01): crt-royale (presets folder incl. crt-royale-fast with 4k) added as collection CRT-ROYALE;
  the browser hides folders without presets and `refs/`. 0.3: koko-aio (briefly in 0.2) removed again at the
  user's request.
- Preset browser: collections (Sonkun, Guest, CRT-Royale, optional own folder) → folders as nested pages (mask → flat /
  curved → 1080p / 1440p / 4K). Bundled presets are stored as `bundled:<relative path>` (AppImage mount paths
  change on every start). `NGL_SHADER_CHECK=<N>` compiles every Nth bundled preset and quits.
- Open: shader load time (large presets compile for a few seconds), maybe a preview in the preset browser;
  acceptance "Sonkun preset smooth at 4K, with VRR and at 60 Hz"; OpenGL vs. Vulkan see M9.

### M9 – later (collected 2026-11-30)
Collected wishes, not yet scheduled. The order is a suggestion.

**Input**
- ✅ Remappable controls for two players (2026-12-01): per player one key and one gamepad button (or LT/RT)
  for each of Up/Down/Left/Right, A–D, Start, Select (`src/input.h`, stored as `p1.keys=`/`p1.pad=` in
  `launcher.ini`). Page CONTROLS → PLAYER 1/2 in the library settings and in the in-game menu
  (`src/controls_ui.cpp`): A waits 5 s for the new key/button (`neoui::Menu::capture`), Esc cancels,
  Delete/Y clears; a key is unique over both players (assigning it takes it from the old input), keys of
  the launcher (Esc, F1, F5–F8, F11, F12, Tab) are refused. Player 1 = first gamepad, player 2 = second,
  hot-plugging (a removed pad frees its slot). Defaults P1 arrows/ASDF/Enter/Backspace, P2 IJKL/7890/2/3
  (the former alternative keys ZXCV, 1 and P are gone). Changes in the in-game menu apply at once.
  Button combinations A+B, C+D, B+C, A+B+C as extra rows (appended after Select, so older settings files
  stay valid); defaults on the gamepad A+B = RB, C+D = LB. PlayStation pads (name contains DualSense/PS4/...)
  show CROSS/CIRCLE/SQUARE/TRIANGLE, L1/R1, L2/R2, CREATE/OPTIONS.
  Tests: `NGL_GUI_KEYS` takes `#<scancode>` / `!<button>` (queued key/button events);
  `NGL_TEST_HOLD=sc,...@from-to` holds keys in the game and logs P1/P2/status bytes.
- Open: profiles per controller GUID, arcade sticks that report only as joysticks (not as SDL game
  controllers), choosing which pad is player 1, configurable menu combination (now Select+Start / Esc / F1).

**Launcher menu**
- ✅ Text size (2026-12-01): setting "TEXT SIZE" SMALL / MEDIUM / LARGE, default MEDIUM (smaller than
  before). The pixel scale stays an integer: the largest that keeps a virtual 600x450 / 480x360 / 360x270
  screen inside the window – 1080p: 2/3/4, 1440p: 3/4/5, 2160p: 4/6/8 (previously always "large"). At 1080p
  MEDIUM shows 19 instead of 12 games and the long titles in full. Since 0.3 the in-game menu uses the same setting (pixel scale from the window, so it matches the library) and offers it under DISPLAY; its box is up to 44 columns / 84 % of the width. With SMALL the box keeps the pixel width of MEDIUM (more columns, 0.5).
  Test hook: `NGL_GUI_SIZE=WxH` sets the window size (with `SDL_VIDEODRIVER=offscreen`, `NGL_GUI_SHOT`).
- Optional: cover or title screenshot per game in the library (taken by the launcher, no downloaded art).

**Publishing on GitHub**
- Set up git: author identity (GitHub noreply address), the repository's LICENSE (MIT suggested; the vendored
  shaders keep their GPL/MIT licences in `third_party/shaders/LICENSES.md`), check the history once more for
  personal data and game data, `.gitignore`, release workflow `.github/workflows/appimage.yml` (Ubuntu
  22.04 build, so the glibc requirement stays low).

**Documentation**
- README section "How it works and why": the game code is translated ahead of time from 68000 machine code
  into C and compiled into a native library, instead of an emulator interpreting every instruction at run
  time. Points to explain with measured numbers: CPU load and power use, frame timing and input latency,
  bit-exactness checks against the interpreter, what is still emulated (video, sound chips, Z80, CD drive)
  and what remains a fallback (interpreter for code that is not translated). Also say honestly what an
  emulator does better (coverage of every set, years of accuracy work, netplay).
- Guide "Adding your own shader presets": the MY PRESETS folder in the settings, which files a preset needs
  (the `.slangp` with relative paths to its passes, includes and LUTs), Vulkan GLSL slang presets work as-is
  (librashader translates them), and how to check one with `NGL_SHADER_CHECK`.

**Windows** ✅ (0.9, 2026-12-02; tested under Wine 11, not yet on real Windows)
- Portable ZIP: `neogeo-launcher.exe`, `m68krecomp.exe`, SDL2/SDL3, `librashader.dll` (C++ runtime static),
  `python/` (embeddable package 3.15), `tcc/` (TinyCC from source, LGPL), headers, shaders, fonts, licences.
  `plat_init()` points XDG_CONFIG/DATA/CACHE_HOME and TMP/TEMP to `<exe>/user/...`; nothing outside the folder.
- `src/platform.{h,c}`: processes (CreateProcess + job object for "cancel the whole tree"; fork/exec on Linux),
  capture of stdout, LoadLibrary, UTF-8 paths (manifest: active code page UTF-8, DPI aware), atomic rename
  (MoveFileEx), drive list for the folder browser, console attach for `--version`/`--headless`.
- Game libraries: a DLL cannot import from the .exe, so generated code is compiled with `-DNGL_HOST_TABLE`
  (cpu.h/bus.h variables become pointers, functions wrappers in `src/rt/ngl_host_impl.h`); the launcher calls
  `ngl_bind(&host)` after loading and finds tables through `ngl_lookup` (TinyCC exports only marked symbols).
- Measured under Wine: Metal Slug and Last Blade 2 CD translate in 8 s each with TinyCC (gcc on Linux: minutes),
  100 % native, frames identical to the Linux interpreter; TinyCC code 664 frames/s headless (gcc -O1: 867).
- Build: `tools/build_windows.sh` (Fedora: mingw64-gcc-c++ mingw64-SDL2 rust-std-static-x86_64-pc-windows-gnu;
  TinyCC's runtime library is compiled by a Linux-hosted cross tcc, so nothing runs under Wine); release
  workflow job `windows` on Ubuntu with the official SDL2 MinGW package.
- Open: test on real Windows (OpenGL window, shaders, gamepads, audio); SmartScreen warns about unsigned .exe
  files; Windows on ARM.

**Graphics API: OpenGL, Vulkan or both** (to decide)
- Now: OpenGL 3.3 with librashader's GL runtime. The slang presets are written for Vulkan GLSL; librashader
  translates them via SPIR-V for OpenGL. All 816 bundled presets compile this way.
- Vulkan through librashader's Vulkan runtime would run the shaders without the translation step and may be
  faster with heavy presets at 4K; it costs a second output path (swapchain, Dear ImGui Vulkan backend,
  present modes for VRR/low latency).
- Proposal: measure first (GPU time per frame of a heavy Sonkun preset at 4K, OpenGL vs. RetroArch Vulkan as
  a reference). Only if Vulkan is clearly better: add it as an option "Video driver: OpenGL / Vulkan" with
  OpenGL as the fallback.

**Library: play time, favourites, recently played** ✅ (2026-12-01)
- Done as described below. Recently played lists every game started at least once (no limit). The favourite
  marker `*` sits in front of the system column, because long titles are cut off at the end. Play time is
  real time per frame while the menu is closed (gaps count at most 1/4 s), saved every minute and at the end
  (also on SIGTERM, which SDL turns into a quit event). Tested offscreen: 600 frames → 10 s; menu open from
  frame 300 to 900 → 5 s; favourite toggled with the GUI keys and saved.
- Total play time per game, shown in the game info overview (row "PLAY TIME", e.g. "12 H 34 MIN"). Counted
  only while the game runs and is not paused in the in-game menu; written when the game ends (and every few
  minutes, so a crash loses little). Stored per game next to the game settings (key: the same name as
  `game_settings_name()`), together with the time of the last start.
- Favourites: an option "FAVOURITE: YES/NO" in the game options; favourites get a marker in the list.
- Two more library filters (X cycles through them): "FAVOURITES" and "RECENTLY PLAYED". Recently played is
  sorted by the last start, newest first, and lists only games that were started at least once (or a fixed
  number, e.g. the last 20 – to decide when implementing).
- Existing filters: ALL GAMES, NEO GEO CD, AES/MVS, NATIVE, NOT TRANSLATED (`src/gui.cpp`, `enum Filter`).

**Accepted proposals** (2026-11-30)
- ✅ Frame rate choice (0.4, see M6); input latency still open.
- Fast forward and screenshots, see M7.
- Per-game scaling and aspect (a per-game shader preset already exists: `GameSettings::shader_mode`).
- MVS mode (arcade BIOS, coin slots, DIP switches) after home mode is done.
- Listening test of the sound for the top 25 games.
- Translation progress shown in the library when a game is started for the first time.
- Memory card manager in the launcher (list, copy, delete saves).

---

## 4. Verification and tests

- **Time base:** all clocks from one master clock (68000 ÷2, Z80 ÷6, YM2610 ÷3, pixel ÷4), 1536 master
  clocks per line × 264 lines. **Home systems (AES, Neo Geo CD/CDZ): 24.167829 MHz → 59.599484 Hz; MVS:
  24.000000 MHz → 59.185606 Hz** (values as in Geolith). In the code `MASTER_CLOCK` in `src/ngcd.h`.
  Checked: the emulation per frame does not depend on the master clock (RAM/VRAM/Z80 hashes over 3000 frames
  identical); it only sets the real-time speed and the ratio to CD-DA (fixed 44.1 kHz).
- **Accuracy levels:** (1) recompiled code bit-exact to the interpreter (current), (2) interpreter
  bus-cycle accurate to the hardware (M4b).
- **Block verify** against Musashi for every translated block.
- **HLE verify:** per BIOS function a comparison HLE vs. real BIOS.
- **Comparison emulator Geolith** (local): same input, compare the image per frame; effects from Geolith's
  `NONBUGS` count as hardware-faithful.
- **Golden runs** (local, not in CI): input script → screenshot/audio hashes per game (`--headless`,
  `--press`, `--shot`, `--wav`, `--dump`).
- **CI:** build without game data, Musashi conformance tests, audit against accidentally committed ROM/BIOS
  files.

## 5. Licences

Musashi (MIT), ymfm (BSD-3), chips (zlib), neogeorecomp (MIT), libchdr (BSD-3; brings miniz, MIT, also used
for save states), Dear ImGui (MIT), MAME parts
(BSD-3: cartridge protection, load layouts, metadata), Geolith (BSD-3, reference), Moira (MIT, candidate for
M4b), librashader (MPL-2.0, loaded at run time; header MIT), Press Start 2P font (OFL). Own code: licence to
be decided before the first release (MIT fits all components). No GPL code is linked into the program. The
bundled shader presets are data files run by librashader; they keep their own licences (GPL-2/3, MIT, public
domain), listed in `third_party/shaders/LICENSES.md` with the GPL texts beside them.

## 6. Risks

| Risk | Countermeasure |
|---|---|
| neogeorecomp stays alpha / is not maintained | own maintenance of the vendored copy; the translator is small (decode/recomp/emit) |
| Self-modifying/loaded code (NGCD overlays) | translation per loaded range with a checksum, otherwise interpreter |
| Timing-critical games (raster effects, sprite limit) | keep the line-accurate model, verify incl. cycles; bus-cycle accurate in M4b |
| Musashi differs from real hardware (oracle only as good as the interpreter) | M4b: bus-accurate 68000 as the new oracle, recordings of reference hardware |
| Stutter on 60 Hz monitors (original 59.60/59.19 Hz) | VRR output or selectable matching to 60 Hz (M6) |
| Legal | own dumps only, nothing distributed, audit in CI |

## 7. Handover and next steps (updated 2026-11-30)

**The goal remains static recompilation (68k → C), not an emulator.** Hardware model and BIOS HLE are only
the runtime layer for the translated code; Geolith serves as the reference. **Way of working:** every gap is
verified with REA (Ghidra/Rizin: disassembly, byte search, cross references; for computed addresses runtime
evidence with `NGL_BREAK`/`NGL_WATCH`), then a general rule in the translator – no game hacks, no guessing.
Details of all rules: `docs/recomp.md`.

### M4 – state (2026-11-29), priority: 25 games
- **The user wanted speed: the 25 top titles first** (`docs/compat-top25.md`, links in `build/top25/`).
- Cartridges run in home mode with HLE AES (no AES BIOS needed): `src/cart.c` (ZIP, load table from MAME via
  `tools/mame_layouts.py`), bus/video/sound/HLE with `ng->sys == SYS_AES`.
- Recompilation: P-ROM as module `PROM` ($000000) and `BANKn` ($200000, one table per bank). **All 25
  titles 100 % native and bit-exact** (2 seeds).
- Batch: `NGL_MEM_GB=11 python3 -P tools/recomp_batch.py build/top25 build/top25_report.md --jobs 3
  --seeds 1,2 --coverage 8000` as a systemd service with MemoryMax=14G (without NGL_MEM_GB: OOM).
- Fallbacks verified (Metal Slug): chained condition records "data + code, `lea next(pc),a1; rts`" – target
  only known at run time in A1, same class as NGCD Metal Slug; left to the learning translation.
- Sound: all 25 with levels without clipping (`--wav`); listening test sent to the user, feedback pending.
- Image against FBNeo (`build/lr_harness <fbneo_libretro.so> set.zip --press 1400:e` = coin): samsho2,
  blazstar, kof97 identical in gameplay (only shifted in time because of the MVS BIOS). The zoom table
  `000-lo.lo` comes from the set.

### M5 – state (2026-11-29): all 113 cartridge sets
- Protection/encryption in `src/cart_prot.c` (from MAME, BSD-3): CMC42/CMC50 (C/S, M1), SMA (kof99, garou,
  mslug3, kof2000), PCM2 (V), kof2k2 (P), PVC (mslug5, svc, kof2003), kof98, mslugx.
- Recompilation with banks at arbitrary bases (`BANKX<base>`, `recomp_bank_changed()`).
- **All 113 sets bit-exact, 100 % native, 105 without fallback** (`docs/compat-module.md`). kof2000/kof99
  only fast after two translator rules (pointers only from modules with another base for BANKX; zero runs
  end weak paths) – 113 s / 126 s.
- Fix (2026-11-30, reported by the user): Garou and Metal Slug 3 are CMC42 sets with a 512 KiB banked FIX
  character set; only 128 KiB were cut from the C-ROM, so the HUD (life bars, timer, names) showed tiles from
  the wrong bank. The recompilation check could not see this (interpreter and native share the video code).
- Open: listening test (incl. PCM2 titles); fallbacks samsho5 (10), ragnagrd (11), magdrop3 (8), twinspri
  (7) can be verified with REA if needed.

### M6 – state (2026-11-29)
- **User requirement:** GUI, all code comments and program output in English, no German in the code
  (checked with hunspell de/en over all comments and strings). README and `docs/` are English as well.
- `src/gui.cpp` (Dear ImGui 1.93.1 + SDL2 renderer): starts without arguments. Folder scan (`cart_probe`,
  titles from `src/cart_titles.inc`, generated by `tools/mame_layouts.py`), cache ids via `--print-id` in
  the background (`~/.cache/neogeo-launcher/library_ids.tsv`), status from the cache folder, queue (one job,
  `systemd-run --scope -p MemoryMax=¾ RAM`, a helper removes `.running` even after the GUI exits), game as a
  child process.
- Per game: region (`--region`), soft DIPs with labels from the ROM (`--print-dips`). The soft DIP table is
  now read through the bus (Metal Slug: table in the bank window, previously unrelated bytes).
- User decision: home mode (AES) only for now; MVS mode (real BIOS) deferred.
- **Slang shaders:** `src/present.cpp` – the game window is OpenGL 3.3 core; librashader 0.12.1 via
  `dlopen` (`tools/build_librashader.sh`), bundled presets (see M8). Pitfalls
  (verified): the input texture needs `GL_TEXTURE_MAX_LEVEL 0` (otherwise black, mipmap samplers),
  `frame_gl_opt_t.brightness_nits = 200` (0 = black), the output keeps the input's row order.
- In-game menu (ImGui): Select+Start / Esc / F1; pauses; shader (preset browser, parameters, global/per game),
  video/audio, region/soft DIPs, restart (`execv`), back to the library. Settings: `src/settings.{h,cpp}`
  (shared with the GUI). The game process reads region/soft DIPs itself (windowed only, never headless –
  batch runs stay reproducible).
- 0.6 (2026-12-02): menu structure RESUME / SAVE STATE / LOAD STATE (slot with left/right) / DISPLAY (sections
  SHADER: on/off, PRESET with left/right = previous/next preset of its folder, SAVE FOR, SHADER SETTINGS page;
  PICTURE; MENU: text size) / VOLUME / CONTROLS / GAME SETTINGS / RESTART / QUIT TO LIBRARY / QUIT LAUNCHER
  (exit status 10, the library quits too). neoui: page rows can carry a value changed with left/right; on
  rows without a value right opens the page and left goes back. Library: right = game options, LB/RB = letter.
- 0.7: marquee for cut text (`neoui::field`: 1.5 s wait, 5 chars/s, 1.5 s rest; selected row, title, hint
  line); preset stepping deferred (name at once, load 400 ms after the last step; loading on every step
  blocked the loop, queued key repeats skipped entries); ".." in the preset browser; SHADER SETTINGS above
  SAVE FOR; DISPLAY row without the preset name.
- In-game menu rebuilt for gamepad-only use (user requirement): own page/row model (actions, choices
  "LABEL < VALUE >", numbers, sub-pages, section headers), input polled from gamepads (d-pad, left stick,
  A/B, LB/RB, repeat when held) and keys; drawn with ImGui draw lists only, Press Start 2P at integer
  multiples of 8 px, box up to 86 % of the window high and only as wide as its 44 text columns (0.3), without a frame
  (the game stays visible and undimmed around it), black at 75 % opacity, white text with shadow, red/yellow accents. Shader page
  with *Panel & mask* (subpixel layout via the preset's own parameter: `mask_layout`, `MONITOR_SUBPIXELS`,
  `SubpixelPattern`, `BGR`, `*_SUBPX_ORIENTATION`; no installed shader supports real OLED layouts such as
  RWBG or QD-OLED, only RGB/BGR), all parameters grouped by the shaders' `[ SECTION ]` entries. Tests:
  `NGL_PRESENT_MENU=<frame>` opens the menu, `NGL_MENU_KEYS=<digits>` plays menu input (1 up, 2 down,
  3 left, 4 right, 5 accept, 6 back, 7/8 page).
- Library frontend rebuilt in the same style (user requirement): the menu core moved to `src/neoui.{h,cpp}`
  (rows/pages, gamepad/keyboard input with repeat, drawing); `gui.cpp` keeps scanning, ids, queue and
  launching. Game list with letter jumps (left/right), filter (X), game options (Y: settings, translate,
  retranslate, queue, cancel, interpreter, info), main menu (Start/Esc), settings with a folder browser
  for ROM and shader folders. Tests: `NGL_GUI_KEYS=<letters>` (a=up, b=down, c=left, d=right, e=OK, f=back,
  g/h=page, i=X, j=Y, k=Start), `NGL_GUI_TEST_SETTINGS=<path part>`, `NGL_GUI_SHOT=image.bmp@ms`.
- Removed: the game-specific options `--time/--difficulty/--rounds` and `neogeo-launcher.cfg`; diagnostics
  renamed to `NGL_BREAK`, `NGL_WATCH`, `NGL_WATCH_VRAM`, `NGL_SPR_PLANES`.
- Tests: `NGL_GUI_SHOT=image.bmp@ms`, `NGL_GUI_SIZE=WxH`, `NGL_GUI_TEST_TRANSLATE_ALL=1`, `NGL_GUI_TEST_SETTINGS=<path part>`,
  `NGL_PRESENT_SHOT=image.bmp@frame`, `NGL_PRESENT_TEST_RESTART=N`,
  `NGL_SHADER_DEBUG=1`; all offscreen with `SDL_VIDEODRIVER=offscreen`.
- Next steps: see M9 (GitHub setup, documentation, OpenGL vs. Vulkan, accepted proposals) and the open points of M6–M8.

### Where things are
- Work happens on `main`.
- Never replace a build while a run uses it; use a separate build folder for experiments.

### Results (NGCD)
- **Batch v9** (all translator rules, random training with seed 101, 4 coverage seeds 1–4, 4 games in
  parallel): **93 titles in 56 min, all bit-exact** – in training and with all 4 seeds; **90 titles without
  any fallback address**. Rest, each verified with REA:

  | Title | max. fallbacks | Classification |
  |---|---|---|
  | Cyber-Lip | 4 | self-modifying code (jump targets/immediates), correct in the interpreter |
  | Metal Slug | 6 | code in script entries, chain start computed at run time (no pointer in 22 files) – learning |
  | Ragnagard | 12 | coroutine continuations only in object data (`$2C3B4`) – learning |

- History: v4 23 titles with fallbacks (1 seed), v5 8, v8 4, v9 3.
- **Real bugs found** (all fixed): upper PC byte (Gowcaizer was not bit-exact with seed 2 – batch v4 only
  checked seed 1); the inline simulation skipped real code (Power Spikes II, Gowcaizer); the BIOS HLE "return
  to the CD menu" ran into RAM data via `rts` (Last Hope 4.68 % native).
- **M3 comparison v3** (`build/m3/geolith_report.md`): 65 titles 90–100 %, 18 titles 75–89 %, 9 titles
  50–74 %, none below. All titles below 75 % inspected – no further image errors (details in
  `docs/compat-ngcd.md`). Re-run: `python3 -P tools/geolith_compare.py <ngcd folder> --jobs 4` (≈ 20 min);
  `--keep` keeps the image sequences under `build/m3/<game>/`.
- Diagnostics: `--dump` also writes `.pal`; `build/lr_harness --dump F:prefix` (up to 16 dumps) provides
  Geolith's program RAM, VRAM and palette – the local Geolith core is patched for that (`libretro.c`, IDs
  `0x100+GEO_MEMTYPE_*`). **Note zsh:** do not pass options as a string variable (`$O` is not split into
  words), use an array.

### Building blocks added during the recompilation work
| Component | Where | Summary |
|---|---|---|
| Learning translation | `src/recomp_rt.c`, `src/main.c`, `tools/recomp_ngcd.py --learn` | collect fallbacks, unknown files and RAM code while playing (`learned.txt`), translate them in the background on exit, replace `game.so` atomically |
| Translator rules | `m68krecomp/recomp.c` | self-relative/absolute 16-bit/offset tables, threaded code, slot tables, unrolled sequences backwards, inline parameters (alias, branches, vector, constant shift, code pointers in inline data, internal returns, traps), pointers from other modules (`--xref`), linear sweep until stable, weak entries (sweep/data access), zero runs |
| Upper PC byte | `emit.c`, `cpu.c`, `recomp_rt.c` | `ng_pc_hi` like Musashi's 32-bit PC |
| RAM code | `recomp_rt.c`, `m68krecomp --ram`, pipeline | simple RAM instructions directly (nop/rts/rte/jmp/jsr abs.l); RAM modules from snapshots, activated only on identical bytes |
| Fast batch | `tools/recomp_batch.py` | `--jobs`, `--seeds`, interpreter cache (`~/.cache/neogeo-launcher/interp/`, key includes the launcher hash), interpreter and recompiled code in parallel; `ccache` for building |

### Lessons learned
- Comparison scripts need their own files per run (fixed file names in the scratchpad were overwritten by
  parallel runs → false "different" reports).
- Do not replace a build while a batch or regression uses it; tools a running batch calls may only change
  backwards-compatibly.
- Temporary image sequences do not belong in `/tmp` (the quota filled up), but under `build/m3/`.
- Calibrate a comparison method on a known title first and check outliers in the image before treating
  values as errors (overscan, palette, offset with static/animated images).
- Abort outdated full runs instead of waiting; run a regression selection first (a few titles in parallel,
  several seeds), then the full run.
- Weak/strong entries: misdecodes of the pointer scan in operands can own real code; `NGL_OWNER_DEBUG=addr`
  shows ownership, flags and overlapping instructions.
- Always check new rules against the titles already fixed (a pure proximity rule for instruction ownership
  and a path end behind task switches made KOF '98 and Ragnagard worse – both measured and reverted).
- `pgrep -f <pattern>` in a wait loop matches the loop's own command line; wait on the service instead.

### Tools
| Tool | Purpose |
|---|---|
| `tools/recomp_batch.py --jobs 3 --seeds 1,2 --coverage 8000 [--resume]` | translate all titles, check bit-exactness, random test |
| `tools/recomp_ngcd.py [--learn] [--work DIR]` | translate one game or translate what was learned (`NGL_BIN_DIR`, `NGL_MEM_GB`, `NGL_NO_CCACHE`) |
| `--learn DIR`, `--profile file` | learning mode; `LOAD`/`MISS`/`RAMCODE` lines |
| `NGL_BREAK=addr` (+`_FRAMES`), `NGL_WATCH=addr` (+`_FRAMES`) | registers at a code address, memory accesses with the PC (runtime evidence) |
| `NGL_HASHLOG`, `NGL_LINELOG`, `--dump F:prefix`, `--verify` | narrow down bit-exactness (frame → raster line → byte) |
| REA (Ghidra, Rizin) | disassembly at any address, byte search, cross references; Ghidra sees only few functions from entry 0 (Neo Geo vector table), Rizin is often more direct for single spots |
