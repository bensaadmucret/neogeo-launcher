# Static recompilation (68000 → C)

The launcher does not emulate the main CPU: a game's 68000 code is **translated into C ahead of time** and
built as a native library. At run time a dispatcher calls the translated routines. Musashi is only needed as
the reference (verify) and as a fallback for untranslated addresses. Video, sound and I/O hardware as well
as the BIOS remain as a model or HLE (as in sf3comp and neogeorecomp).

## Building blocks

| Part | File | Origin |
|---|---|---|
| Translator (decoder, discovery, C emitter) | `third_party/neogeorecomp/tools/m68krecomp/` | neogeorecomp (MIT), adapted – see `VENDORED.md` |
| Flag helpers, register set | `third_party/neogeorecomp/include/neogeorecomp/cpu.h`, `src/cpu.c` | neogeorecomp |
| Bus binding | `src/rt/neogeorecomp/bus.h` | own |
| Dispatcher, modules, verify | `src/recomp_rt.c` | own |
| Pipeline per game | `tools/recomp_ngcd.py` | own |

## Modules instead of fixed ROM regions

On the Neo Geo CD the code lives in RAM and is loaded at run time (Art of Fighting 2: main PRG at
`$000000`, three overlays alternating at `$080000`). Every program file is translated as its own **module**
at its load address. A module becomes active as soon as the BIOS HLE loads exactly this file (name,
address, size and FNV-1a hash of the content match) – this keeps overlays and disc variants safely apart.

Cartridges: the first MiB of the P-ROM is the module `PROM` at `$000000`; every bank base seen in the
window `$200000-$2FFFFF` becomes its own module (`BANKn` when MiB-aligned, `BANKX<base>` for arbitrary bases
of SMA/PVC cartridges), registered when the bank is switched (`recomp_bank_changed()`).

## Pipeline

```sh
python3 tools/recomp_ngcd.py game.chd            # or a cartridge set: kof94.zip
./build/cmake/neogeo-launcher game.chd           # uses ~/.cache/neogeo-launcher/recomp/<id>/game.so
```

1. Profile run in the interpreter: which program files are loaded where (`--profile`, `--export-prg`), plus
   a training run with random input.
2. Translation per module: seeds from the vector table and header, jump tables, pointer scan.
3. Build of the game library (`game.so`, one entry table per module).
4. Run with the library; addresses that still end up in the interpreter are fed back as seeds (feedback)
   until none remain.

Everything generated is derived from the game's code and stays in the cache (never commit it).

## Cycle accuracy ("exact mode", default)

For the recompiled game to run exactly like the reference, it must accept interrupts at the same points.
For that (generator option `--exact`):

- Budget check after **every** instruction and on every taken branch (previously only on backward
  branches) – time slices end like in Musashi after the instruction that exceeds the budget; every
  instruction address is a re-entry point.
- After writes to the SR, return to the dispatcher (immediate interrupt acceptance).
- Timing like Musashi in 68000 mode: data-dependent MULU/MULS, Scc Dn +2 when the condition is true, DBcc
  12/10/14 cycles (condition true / branch / counter expired), taken exceptions with exactly the exception
  cycles (instruction cycles are taken back).
- Runtime: continuous line target (the overhang is subtracted), interrupt acceptance 44 cycles, reset
  cycles missing from line 0 as in Musashi, BIOS HLE without cycle cost.

`--fast` generates code without these checks (slightly faster, not cycle-exact).

## Verification

- `--verify`: every native block is recomputed with Musashi from the same state (registers, flags, write
  sequence, cycles; blocks with I/O only cycles).
- End to end: identical input in interpreter and native mode, compared by RAM/VRAM/Z80 hash per frame
  (`NGL_HASHLOG`), PC and cycle overhang per raster line (`NGL_LINELOG`), screenshots, WAV.
- Batch: `tools/recomp_batch.py` over whole folders, with untrained random input per seed. Results:
  `docs/compat-module.md` (all 113 cartridge sets) and `docs/PLAN.md` (all 93 CD titles).

### Result Art of Fighting 2 (first title, 2026-11-27)

| Measurement | Result |
|---|---|
| Translation | 3 modules, 11,389 routines in the main PRG, ~44,000 entries |
| Native execution (3000-frame scenario) | 100 % of cycles, 0 interpreter sections |
| Verify | 2.36 million blocks, 0 mismatches, 0 cycle differences |
| End to end, 3000 frames | RAM, VRAM, Z80 RAM identical in all frames, sound bit-identical |

## Static coverage

Seeds: vectors/header, pointer scan (every 32-bit word pointing to plausible code), jump tables and the
feedback from profile runs. Extensions, each verified with REA (Rizin/Ghidra) and runtime evidence:

- **Jump tables** `jmp tbl(pc,dn)`: fixed-size slots; empty `rts`/`nop` slots in the middle of the table
  and code slots before the first `jmp` are included; a computed jump into an instruction sequence
  (unrolled loop) seeds the base.
- **Inline parameters:** subroutines that read their return address and return past it (write it back or
  `jmp (An)`) are executed per call site in a sandbox (Musashi, image read-only, own stack); the real
  continuation is seeded, the data is not read as code. Art of Fighting 2: 443 such calls (e.g. `$0007E8`,
  `$000768`).
- **Constant shift of the return address:** if a routine changes its return address only with
  `addi`/`addq #n,(a7)` (Ragnagard `$0BD4`: `movea.l (a7),a1 ... addi.l #$E,(a7)`, task registration with
  inline parameters), the continuation is statically known – even if the sandbox simulation fails. Applies
  to `explore` and `plausible_code`.
- **Code pointers in inline data:** the skipped inline bytes are checked for 16-bit addresses below `$8000`
  and 32-bit pointers (Ragnagard: function address `$1FC4` in the registration call).
- **Calls that remove their return address** (`movem.l (a7)+,<one reg>` and similar as the first
  instruction, Ragnagard `$0E8E` = task end, data behind it) end the path for `plausible_code`. `explore`
  continues behind them, because task switches (yield, `$0D6A`) save the address and resume there later – a
  stop there produced 545 fallbacks (measured and reverted). Diagnostics: `NGL_PLAUSIBLE_DEBUG=addr` reports
  where and why `plausible_code` rejects; `NGL_OWNER_DEBUG=addr` reports the ownership decision (partition)
  including flags.
- **Checked and rejected:** code in script entries found statically through `lea X(pc),An` + `jsr d(An)`
  (Metal Slug) – the chain start is computed at run time (no pointer in any of the 22 files), the rule
  produced 2398 weak entries without a hit. Left to the learning translation.
- **Internal returns in the simulation:** return addresses of `jsr`/`bsr` executed during the simulation
  never count as a continuation past inline data (Gowcaizer: `bsr $8562` at `$84E8`, containing
  `jsr $2A82` with return address `$856A` – it lay in the window behind the call site); exceptions (`trap` =
  the game's task switch) end the simulation without a verdict.
- **Return to the call site with a changed stack:** C helper routines replace the return address with their
  result (`movea.l (a7),a0; move.l d0,(a7); jmp (a0)`, Power Spikes II `$AF1D0`; verified with REA/Rizin).
  The simulation used to run on into the caller, and a later return counted as a continuation past inline
  data – real code was skipped. A return exactly to the call site now counts regardless of stack depth.
- **Inline parameters behind a branch or a vector:** the pre-check follows both arms of conditional
  branches (bounded search) and static `jmp` targets (Over Top: `jsr $3648` → `jmp $3DD2.l` → text routine)
  instead of only linearly – Ninja Commando `$C080` branches via `beq.w` into the text output `$A68E`
  (`movea.l (sp)+,a0` ... `jmp (a0)`; verified with REA/Ghidra).
- **Inline parameters through a helper register:** the return address is read via `lea d(a7),An` and
  advanced with `addi.l #n,(An)` (ADK `$03D50C`, 4 call sites); recognised like a direct access through A7.
- **Long straight blocks:** a pointer counts as code if decoding works without error up to an
  `rts`/`jmp`/`bra` – now up to 2048 instead of 256 instructions (Art of Fighting 3 `$042558`:
  initialisation of 356 instructions, reachable only through an object pointer; library +7 %).
- **Self-relative offset tables** (target = table start + word from the table), in several forms:
  `lea T(pc),a0; adda.w (a0,d0.w),a0; jsr (a0)`, `... move.w (a0,d0.w),d0; lea (a0,d0.w),a0; jmp (a0)`,
  `... move.w (a0,d0.w),d1; add.l a0,d1; movea.l d1,a0; jmp (a0)`, `lea T(pc),a0; adda.w T(pc,d0.w),a0;
  jmp (a0)` (Ironclad) and `lea T(pc),a1; moveq #0,d1; move.w 0(a1,d0.w),d1; adda.l d1,a1; jsr (a1)`
  (KOF '95). The table ends at the smallest target at the latest (code follows). KOF '98: script
  interpreter with ~10,000 targets.
- **Offset table with a separate base, result stored:** `lea T.l,a0; move.w 0(a0,d0.w),d0; lea B(pc),a0;
  adda.w d0,a0; jsr create_object` (Samurai Shodown III `$069FB2`; verified with REA/Rizin and a runtime watch
  on handler pointers and stack). Table bases also via `lea abs.l` / `movea.l #imm`. Because of long stub
  chains the linear sweep now runs until nothing changes (previously 16 passes).
- **Tables of absolute 16-bit addresses:** `movea.w T(pc,d0.w),a6; jsr (a6)` (code below `$8000`, Street
  Slam `$4554`); empty jump table slots also as `nop; nop` (Street Slam `$12250`). Both verified with
  REA/Rizin.
- **Pointers from other modules:** every module is also searched for 32-bit pointers into its range in all
  other loaded program files (`--xref`; Top Hunter: constructors in `G046_0.PRG`, pointers only in
  `G046_1.PRG`; verified with a runtime watch). Weak entries. Cartridges: banks share the window
  `$200000`; for `BANKX...` modules (arbitrary base, SMA/PVC) only pointers from modules with another base
  count (KOF 2000: pointers from `BANK2` produced a routine of ~213,000 instructions in `BANKX60f800`).
- **Zero runs:** a path from a weak entry ends before 8 zero bytes (`ori.b #0,d0` twice) with a return to
  the dispatcher. KOF 2000: the SMA bank base `$62D000` extends past the end of the P-ROM, otherwise one
  routine ran over ~241,000 zero instructions (81 MB of C). `plausible_code` already rejects
  `ori.b #0,d0`.
- **Jump tables with a base from the caller:** `jmp 0(a1,d1.w)` into 4-byte slots (`rts; nop`,
  `jmp d16(pc)`), `a1` set by the caller (Pleasure Goal `$0BD23E`; verified with REA/Rizin). Runs of at
  least four valid slots anywhere in the image are searched (weak entries).
- **Threaded code:** `lea B(pc),An` ... `move.w (Am)+,Dn; jmp (An,Dn.w)` – handlers at B + a word from script
  data (Ironclad: `a1 = $4DE6`, scripts through the pointer at `$25000`; verified with REA/Ghidra). The
  scripts cannot be parsed statically, so every 16-bit word of the image is checked as an offset; an entry
  only if the code from B + word ends in exactly the same dispatch instruction (weak entry). Ironclad: 1825
  candidates, library +8 %.
- **Backward jumps into unrolled sequences:** `lea X(pc),a1; suba.w d1,a1; jsr (a1)` jumps backwards from X
  into a sequence of identical instructions (3 Count Bout `$032F1C`: 8 × `move.w d2,(a0)+`, `rts` at X).
  Data often precedes it, so only as far back as identical instructions of equal length continue.

Measurement Art of Fighting 2 – library from the 2400-frame training, test with **untrained** random input
(`NGL_RANDOM_INPUT`, 2 × 20,000 frames):

| State | Fallback addresses | Interpreter sections | Bit-exact |
|---|---|---|---|
| before | 21 | 656 | yes |
| jump tables | 12 | 62 | yes |
| + inline parameters | **0** | **0** | yes |

Cross-check with Ghidra (via REA, raw image from `$000000`): of 567 functions Ghidra finds, only `$0287BA`
is missing from our dispatch table (no reference in the program, probably dead code).

Measurement with 10,000 frames of random input (seed 1, untrained), 2026-11-28:

| Game | before | + linear sweep | + offset tables / backward jumps |
|---|---|---|---|
| KOF '98 | 440 | 112 | **0** (also seeds 2 and 4; bit-exact) |
| 3 Count Bout | – | 8 | **0** (also seed 2; bit-exact) |
| Art of Fighting 3 | – | 336 | **0** (plausibility check up to 2048 instructions; seeds 1, 2; bit-exact) |
| Cyber-Lip | – | 6 | **4** (rest: self-modifying code, correct in the interpreter; bit-exact) |
| Ironclad | – | 6 | **0** (self-relative table + threaded code; seeds 1, 2; bit-exact) |
| Last Hope | – | 2 (only 4.68 % native!) | **0**, 100 % native (HLE bug: return to the CD menu via `rts` executed RAM data; now a restart; found with REA) |
| Ninja Commando | – | 5 | **0** (inline parameters behind a branch; seeds 1, 2; bit-exact) |
| Pleasure Goal | – | 23 | **0** (slot tables; seeds 1, 2; bit-exact) |
| Power Spikes II | – | 46 | **0** (simulation: return to the call site; seeds 1, 2; bit-exact) |
| Samurai Shodown III | – | 17 | **0** (linear sweep until stable + offset table with base; seeds 1, 2; bit-exact) |
| Sengoku 2 | – | 1 (12,450 interpreter sections) | **0**, 100 % native (RAM jump vector executed directly; seeds 1, 2; bit-exact) |
| Street Slam | – | 2 (9 after the HLE restart fix) | **0** (16-bit address tables, nop slots; seeds 1, 2; bit-exact) |
| KOF '95 | – | 151 | **0** (self-relative table via adda.l Dn,An and others; seeds 1, 2; bit-exact) |
| Top Hunter | – | 5 | **0** (pointers from other modules; seeds 1, 2; bit-exact) |
| Voltage Fighter Gowcaizer | – | 2 (seed 2 not bit-exact!) | **0**, bit-exact (upper PC byte; internal returns) |
| Over Top | – | 11 (seed 2) | **0** (pre-check follows static jmp; bit-exact) |
| Ragnagard | – | 62 (seed 3) | 31/27/20/18 for seeds 1–4, 100 % native (rest: coroutine continuations only from runtime data – a case for learning) |
| Aggressors of Dark Kombat | – | 4 | **0** (inline parameters through a helper register; seeds 1, 2; bit-exact) |

**Promoting weak entries:** if a real reference (branch target, `move.l #imm`, `lea`, pointer scan) hits an
entry that previously only the linear sweep had set, it becomes strong (KOF '99: `$A6000` behind an `rts`
was weak before `move.l #$A6000,(a4)` was explored; a misdecode inside its operand then owned its code and
data that gets written).

**Entries in the middle of instructions:** an entry inside an instruction of a strong routine (the pointer
scan hit an operand – Fatal Fury 2: `$2112` inside the operand of `jsr $54C8.l`) counts as weak. The linear
sweep counts only instruction starts, not covered bytes (KOF '99: an offset-decoded instruction at `$1A010`
otherwise hid the handler `$1A014`).

**Ownership of instructions (partition):** an instruction belongs to the first routine found that contains
it – unless that routine is *weak* and a strong routine contains it as well. Weak is an entry that only
comes from the linear sweep or that instructions access as data (`btst d0,$7212C.l` – more likely a variable
the pointer scan took for a code pointer). Reason: if the game writes to such a "routine", it is
invalidated and used to take the body of the real function behind it along (Cyber-Lip
`$07212C`/`$072130`). A pure proximity rule ("nearest preceding entry") made KOF '98 worse and was rejected.

Limit: **self-modifying code** (Cyber-Lip rewrites jump targets `jmp $xxxx` and immediates) runs correctly
in the interpreter after the write; learning does not help here.

**Simple RAM instructions:** games build jump vectors and small stubs in work RAM at run time (Sengoku 2
`$10D894`: `jmp abs.l`, rebuilt every frame; ADK games: hooks `$10E900` = `rts`, `$10EA00` = `rte`, stubs
"`jsr abs.l; nop ×3; jmp abs.l`" at `$1060E6`; verified with a runtime watch). Without a translation the
dispatcher executes `nop`, `rts`, `rte`, `jmp (xxx).L` and `jsr (xxx).L` directly, with the cycles from
Musashi's table (4/16/20/12/20).

**RAM code modules:** longer routines copied into work RAM (World Heroes 2, Thrash Rally) are saved as a
snapshot of `$100000–$10FFFF` at the first miss (profile: `--export-prg`, learning: `DIR/prg`, line
`RAMCODE pc hash`). With `--ram` the translator builds a module `@RAM` from it, only from the entry (no scans
– RAM otherwise holds data), and emits the bytes under its instructions. The runtime activates it at a miss
only if the RAM content there matches exactly; if the game overwrites the code, write detection takes over,
and the next miss checks again. Several variants at the same address are separate modules.

| Game | before | with RAM modules |
|---|---|---|
| World Heroes 2 (random, seeds 1, 2) | 97.45 % native, 474,000 interpreter sections | **100 %**, 0 (learned in training) |
| Thrash Rally (random, seeds 1–3) | 99.75 %, 27,000 | **100 %**, 0 (after one learning round with seed 1) |

**Upper PC byte:** Musashi keeps the PC 32 bits wide. If a game jumps through a pointer with a flag bit set
(Gowcaizer: PC `$800478AA`), the upper byte ends up in return addresses and exception frames, and the game
reads it back later (only one byte at `$10F272` differed, frames 570–729 with seed 2; found through a RAM
snapshot, the line log and a watch). The runtime carries it as `ng_pc_hi`; the generator ORs it into static
targets, pushed return addresses, PC-relative addresses and exception frames. Routines and lookup keep
working with 24 bits (Burning Fight's protection still works).

## Learning translation

What the static analysis does not find (e.g. targets that only appear in game data), the launcher learns
during play:

1. Runtime in learning mode (`--learn DIR`; automatic in windowed mode with a cached library): every
   address that must run in the interpreter as `MISS addr origin` and every program file without a
   translation as `LOAD ...` in `DIR/learned.txt`; the file itself to `DIR/prg/`. Known entries are not
   written again – an address that must stay in the interpreter permanently (overwritten code) thus does not
   trigger endless re-translation.
2. On exit, if something new was found: `recomp_ngcd.py --learn` in the background. No training run;
   profiles + `learned.txt` are translated, the library built, briefly checked (1200 frames) and `game.so`
   replaced atomically (the old one stays on failure). Duration: 3 Count Bout ~13 s.
3. A full rebuild (`recomp_ngcd.py` without `--learn`, e.g. after a translator update) includes
   `learned.txt`; nothing learned is lost.

Measured with the old translator (before the offset tables), KOF '98: 449 fallback addresses (seed 1) →
after one learning round 0 with seed 1, 7 with seed 2 → after a second round 0/3/0 with the never-learned
seeds 2/4/6; all runs bit-exact. KOF '98 also learns 29 program files that are only loaded during free play.

## Overwritten and self-modifying code

The generator emits per module the bytes covered by translated instructions (`mX_ng_code_ranges`). The
runtime marks them when a module is activated (bit mask over 2 MB of RAM, plus 64 KB pages for fast
rejection in the write path). If the game writes – from translated code or from the interpreter – to such a
byte, the routine of the affected instruction loses all its entries; that code then runs in the
interpreter. A routine currently running returns to the dispatcher after the current instruction. If the
BIOS reloads a program file, the range is re-evaluated (module by hash).

Checked with `NGL_POKE=addr@frame[=value16]` (write through the CPU path): unchanged value → routine handed
to the interpreter, result bit-exact; changed code (`NOP`) → interpreter and recompiled code behave
bit-identically. In the games checked so far, no write into translated code occurs. Not covered: copies the
BIOS HLE makes into the program area outside of file loading.

Limits: coverage applies to the scenarios played; unplayed paths fall back to the interpreter until they are
translated through the feedback.
