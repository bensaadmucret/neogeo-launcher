# Neo Geo Launcher

A native Linux launcher for Neo Geo games (Neo Geo CD and AES/MVS cartridges) built on **static
recompilation**: each game's 68000 program is translated ahead of time into C, compiled into a native
library and run directly on your CPU. It comes with a gamepad-driven library, CRT shaders, save states and
remappable controls for two players.

**No game data is included.** The repository contains no game code, no BIOS and no data derived from ROMs.
Program code, graphics, samples and music are read at run time from your own disc images and cartridge
sets, and everything generated from them (translated code, caches) stays on your machine.

Download the AppImage from the [releases](../../releases), make it executable and start it; add your ROM
folders in the library's settings.

**Requirements:** 64-bit x86 Linux (glibc 2.34 or newer) with OpenGL 3.3. The background translation needs
Python 3 and a C compiler; without them games still run, in the built-in interpreter. `ccache` is optional
and speeds up translating a game again.

| Distribution | Translation tools | FUSE, only if the AppImage does not start |
|---|---|---|
| Fedora | `sudo dnf install python3 gcc` | `sudo dnf install fuse-libs` |
| Debian / Ubuntu | `sudo apt install python3 gcc libc6-dev` | `sudo apt install libfuse2` (Ubuntu 24.04: `libfuse2t64`) |
| Arch | `sudo pacman -S --needed python gcc` | `sudo pacman -S --needed fuse2` |

## Features

- **Native game code** – translated once in the background, then the game runs as compiled code; no BIOS needed
- **Neo Geo CD and cartridges** – CHD/CUE disc images and MAME/FBNeo ZIP sets
- **Library** – gamepad-driven, with filters (favourites, recently played, CD, AES/MVS), play time per game
- **CRT shaders** – RetroArch slang presets through librashader, crt-guest-advanced and crt-royale bundled,
  your own presets possible; globally or per game
- **Save states** – 10 slots per game
- **Frame rate** – the console's original 59.60 Hz for VRR screens (FreeSync/G-Sync), or 60 Hz with vsync
  for tear-free play on any monitor
- **Two players** – remappable keys and gamepad buttons, button combinations (A+B, C+D, …)
- **Per-game settings** – region (Japan/USA/Europe) and the game's own soft DIP switches
- **AppImage** – one file, runs on current Linux distributions

![Library](docs/screenshots/library.png)
![In-game menu](docs/screenshots/ingame-menu.png)
![Display settings](docs/screenshots/display-menu.png)

## How this differs from an emulator

An emulator imitates the console's CPU while you play, reading the game's machine code one instruction at
a time. This launcher translates the game program of your copy into C once, compiles it and then runs it
directly on your CPU:

- **Translated, not interpreted.** The first start of a game translates it in the background; from then on
  it runs as native code. Until the translation is ready, the game plays in the built-in interpreter.
- **Exact.** The translated code behaves exactly like the original, down to every frame.
- **No BIOS.** The console's system functions (loading, CD audio, memory card, settings) are built in, so
  no BIOS file is needed.

The video and sound hardware around the CPU (sprites, YM2610 sound chip, the game's own sound program, CD
audio) is still reproduced in software.

## License

The launcher's own code is released under the MIT License (`LICENSE`). Neo Geo is a trademark of SNK; this
project is not affiliated with or endorsed by SNK.

Third-party components keep their own licences:

- [neogeorecomp](https://github.com/sp00nznet/neogeorecomp) (68k → C translator, adapted) – MIT
- [Musashi](https://github.com/kstenerud/Musashi) (68000 interpreter) – MIT
- [chips](https://github.com/floooh/chips) (Z80) – zlib
- [ymfm](https://github.com/aaronsgiles/ymfm) (YM2610) – BSD-3-Clause
- [libchdr](https://github.com/rtissera/libchdr) (CHD reader) – BSD-3-Clause
- [Dear ImGui](https://github.com/ocornut/imgui) – MIT
- [librashader](https://github.com/SnowflakePowered/librashader) (loaded at run time) – MPL-2.0
- [Press Start 2P](https://github.com/google/fonts/tree/main/ofl/pressstart2p) (menu font) – SIL OFL 1.1
- MAME (cartridge protection algorithms, load layouts, game metadata) – BSD-3-Clause
- Shader presets and passes from [libretro/slang-shaders](https://github.com/libretro/slang-shaders) and
  others – separate files under their authors' licences, listed in `third_party/shaders/LICENSES.md`
