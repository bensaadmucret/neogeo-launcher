# Roadmap (early phases)

Approach modelled on sf3comp (runtime + interpreter as the reference + static recompilation) and
ntm-decomp (complete classification, byte verification, no ROM data in the repository).

> Overall planning (launcher for all Neo Geo systems): see `docs/PLAN.md`. This file records the plan of
> the first phases, when the project started as a port of a single Neo Geo CD game.

## Phase 1 – playable runtime ✅

- [x] Disc access, HLE BIOS, LSPC renderer, Z80/YM2610, CD-DA
- [x] Headless test mode (screenshots, audio recording, key script)
- [ ] Listening test of sound/music, level balance YM ↔ CD-DA
- [x] Memory card (SYS_CARD commands) with a file backend
- [ ] Check the sprite limit of 96 per line and timing against reference recordings
- [ ] Configurable key mapping (aspect ratio and filters: done, see the in-game menu)

## Phase 2 – static recompilation 68k → C ✅

1. **Code coverage**: a run-time tracer that records every executed instruction address per program
   file, plus static reachability from the vectors and indirect jump tables (REA/Ghidra).
2. **Translator**: generates C from the 68000 code at build time from the user's disc; generated code
   stays in the cache, never in the repository.
3. **Verification**: every translated block is compared with Musashi (registers, flags, memory accesses).
   Untranslated code falls back to the interpreter.
4. **Overlays**: program files loaded later replace parts of earlier ones; each file is translated on its
   own and activated by a checksum of the loaded data.

Phase 2 is done for all 93 Neo Geo CD titles and all 113 cartridge sets (`docs/recomp.md`).

## Phase 3 – readable rewrites

Step-by-step replacement of central routines (game loop, fight logic, AI, object/sprite system, sound
commands) with readable C, each checked call by call against the original. RAM variables are named in a
per-game names table.
