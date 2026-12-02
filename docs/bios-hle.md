# Disc layout and BIOS interface (analysis results)

Results of analysing `P056.PRG` (Art of Fighting 2, the first title studied; REA/Ghidra + Capstone) and the
behaviour of the Neo Geo CD BIOS (CDZ version, examined only as a reference, not needed by the port).
All addresses are 68k addresses.

## Disc

- Track 1: MODE1/2352, ISO9660 with 87 files; tracks 2–40: CD-DA.
- `IPL.TXT`: boot load list `name,bank,offset(hex)`.
- `P056.PRG` (1 MiB) loads to `$000000`, standard Neo Geo header at `$100` (NGH `$0056`), entries USER
  `$122`, PLAYER_START `$128`, DEMO_END `$12E`, COIN_SOUND `$134`.
- Overlays `P056_TIT/ORG/END.PRG` (`$4E000` each) are loaded to `$080000` at run time.
- File formats: PRG raw big-endian; SPR = sprite RAM format (16×16 tiles, 128 bytes, blocks top right /
  bottom right / top left / bottom left, bytes per row = plane 1,0,3,2, found by a smoothness measure over
  all 24 permutations); FIX = 8×8 tiles, 32 bytes, column-wise; Z80 = Z80 RAM from 0; PCM = ADPCM RAM.

### Load targets (bank, offset)

| Type | Target |
|---|---|
| PRG | 68k RAM `offset` |
| FIX | FIX RAM `offset/2` |
| SPR | sprite RAM `bank*1 MiB + offset` (plain copy, bank switch at the 1 MiB boundary) |
| OBJ | like SPR, but **run-length encoded** (see below) |
| Z80 | Z80 RAM `offset/2` |
| PCM | ADPCM RAM `(bank&1)*512 KiB + offset/2` |
| PAT | patch of the ADPCM table in Z80 RAM (see below) |

Offsets are given in units of the 68k upload window; byte-wide targets (FIX, Z80, PCM) only occupy odd
addresses there, hence the factor 1/2.

### OBJ files (packed sprites)

The CD BIOS has its own load handler for `.OBJ` (type 7; `$C0DDE6`, jump table `$C0DD66`) and unpacks the
data while writing into the upload window (`$C09E64`, table `$C09DD2`; read with REA/Rizin from
`neocd_z.rom`, image byte-swapped per word): one block per 2 KB sector, the first longword `d7` = element
count (0 = empty, otherwise `d7.w + 1` elements, because `dbra` only counts the low word). Each element is
a longword that is copied; if it is 0, a longword `n` follows and `n.w` more zero longwords are written. The
target continues across sectors. Art of Fighting (the only NGCD title with `.OBJ`) used to show a broken
logo; its title screen is now pixel-identical to Geolith.

### PAT files

Entries of 10 bytes: `Z80 address.w, start.w, end.w, start2.w, end2.w`, ending at address 0.
`base = ((bank<<20) | offset) >> 8`; `(start+base)/2` and `(end+base)/2 − 1` are written as little-endian
words to `z`, `z+2`. If the second pair is ≠ 0, it follows at `z+5` and `z+7`.

## BIOS entries used by the games

| Address | Function | HLE behaviour |
|---|---|---|
| `$C00444` | SYSTEM_RETURN | call USER again with request 3 (title/game) |
| `$C0044A` | SYSTEM_IO | update the input variables `$10FD94..`; start in the title → PLAYER_START |
| `$C00450` | CREDIT_CHECK | home system: nothing to do |
| `$C0045C` | READ_CALENDAR | MVS only: nothing to do |
| `$C00468` | SYS_CARD | memory card commands (see below) |
| `$C0046E` | SYS_CARD_ERROR | nothing |
| `$C00552` | load file list (`a0`) | entries: 12-byte name, `0`, bank.b, offset.l; ends at name[0]=0 |
| `$C0055E` | back to the CD menu | the game restarts (never returns on real hardware; an `rts` ran to the old A6 value, Last Hope `$C306`) |
| `$C0056A` | CD-DA command, `d0` = command<<8 \| track | like the mailbox (see below) |

USER requests (jump table at `$8F4A`): 0 = init (returns via SYSTEM_RETURN), 2 = demo, 3 = title/game (do
not return).

Interrupts on the NGCD: VBlank = **level 1, but vector `$68`**; raster timer = **level 3, vector `$64`**;
level 2 is used for CD interrupts. Acknowledge via `$3C000C`: bit 2 VBlank, bit 1 timer. (An earlier
assumption "VBlank = level 2" was wrong and only showed with Last Blade 2, whose VBlank handler lowers the
mask.) The VBlank handler calls SYSTEM_IO itself and jumps into the BIOS via `trap #0` as long as bit 7 of
`$10FD80` is not set.

## CD-DA mailbox

Music is not requested by the 68k but by the **Z80 sound driver**: it writes command and track into its
RAM; the BIOS polls the mailbox once per frame and clears it afterwards.

- Address: header byte `$107` (without bit 7) ≤ 1 → fixed Z80 `$FEF8` (command) / `$FEF9` (track);
  otherwise the word at `$13A`. Art of Fighting 2: `$107 = $01` → `$FEF8`.
- Command ≤ 7, bit 2 only for BIOS-internal vector handling. Bit 1 set → the track is not taken over.
- The track is **BCD** (`$10` = track 10): the BIOS turns it into a table index with hi·10+lo (`$B73C`).
  Last Blade 2's Z80 table (sound commands `$21`–`$3F` → command/track at Z80 `$329E`) asks for `$02`–`$28`;
  read as binary, `$20`–`$28` pointed past the last track and those stages had no music (fixed 2026-12-01).
- A command without bit 1 and with track byte 0 is left in the mailbox until the track arrives (BIOS `$B0E4`):
  the Z80 writes the command byte first.
  - 0: play track, repeat
  - 1: play track once
  - 2: pause/stop
  - 3: resume
- Observed: sound command `$03` → CD-DA 2; `$29` → CD-DA 5/track 2 (intro); `$41` → CD-DA 4/track 3.

## BIOS data tables read directly by games

Games use the BIOS not only through entries but also **read data in the BIOS ROM**:

| Address | Content | Users in Art of Fighting 2 |
|---|---|---|
| `$C02000` | arctangent 64×64 bytes: `[y*64+x] = round(atan2(y,x)·128/π)`, (0,0)=64 | `$1AAAC`, `$23158` (angle from dx/dy) |
| `$C04000` | \|sine\| 256 words: `round(65536·|sin(πk/128)|)`, 1.0 as `$0001` | `$844`/`$848` (sin/cos), e.g. the opponent carousel |
| `$C04200` | 256-byte random table | `$82A` (random generator, index `$108286`) |

Arctangent and sine can be generated mathematically (verified against the CD BIOS: arctangent exact, sine
exact except 4 entries with swapped hex digits in the original, index 94/222 = `$BDFA`, 110/238 = `$67D4`,
which the port reproduces). The random table cannot be derived: the port reads it from an existing CD BIOS
(`neocd_z.rom`, byte swap detected) and otherwise uses its own permutation.

Symptoms without these tables: all carousel portraits on one point (radius × 0), "random" always 0.

## Soft DIPs (game settings)

Header `$116/$11A/$11E`: pointers to the tables for Japan/USA/Europe. Layout: 16-byte name, 2×2 bytes time
settings (`$FFFF` = none), 2 bytes counts (`$FF` = none), 10 bytes list options (high nibble = default,
low nibble = number of choices), then labels of 12 characters each (the Japanese table uses the BIOS
character set). The BIOS copies the defaults to `$10FD84` at start (times, counts, then the 10 option
indices). The Neo Geo CD has no menu for them; the launcher offers them per game (`--print-dips`, library
and in-game menu).

The table is read through the 68k bus like the BIOS does: Metal Slug's table lies in the cartridge bank
window (`$278018`, bank 0 at boot).

Symptom without initialisation (Art of Fighting 2): round time 0 → the game sticks at 10 seconds.

## Start, joining in and continue

`$10FDB6/$10FDB7` (PLAYER_MOD) per player: 0 = never played, 1 = playing, 2 = continue screen, 3 = game
over. On the home system the BIOS calls PLAYER_START (`$128`) on start – always in the title, in game for
every player not currently playing. This makes continue and player 2 joining work. There are no coins on
the home system; CREDIT_CHECK is a no-op there.

## Memory card

SYS_CARD parameters: `$10FDC4` command, `$10FDC6` result (0 = OK), `$10FDC8` buffer pointer, `$10FDCC`
length, `$10FDCE` NGH, `$10FDD0` sub-number. Art of Fighting 2 saves 64 bytes from `$106C00` (NGH `$0056`)
and at start also looks for a save of NGH `$0044` (Art of Fighting), result in `$10867C`.

Commands (`$10FDC4`): 0 format, 1 search (result: bit mask of the existing sub-numbers in `$10FDD0.w`),
2 load, 3 save, 4 delete, 5 title, 6/7 write/read user name. Error codes: `$80` no card (`$380000` bits 4/5
set), `$82` not found, `$84/$85` write error/full. The port stores each entry as a file
`<save_dir>/card/<NGH>_<sub-number>.bin` (written atomically).

## More NGCD entries (from the batch test over 93 titles)

| Address | Function | Behaviour |
|---|---|---|
| `$C00552` / `$C00564` | load file list (with/without loading screen, flag `$10FDDC`) | entries: name NUL-terminated (upper case, `.OBJ`→`.SPR`, ISO suffix `;1` ignored), bank byte, round up to an even address, offset.l; afterwards the read-check counters `$10FE84`/`$10FE85` are non-zero, as with a drive that reads correctly (the BIOS counts status reports whose position agrees, `$EB8A`; Last Blade 2 shows "DISK I/O ERROR (ID = 0003)" if `$10FE85` stays 0) |
| `$C00546` | upload a memory block | `$10FEDA` type, `$10FEDB` bank, `$10FEF4` target offset, `$10FEF8` source, `$10FEFC` length; offset/bank are advanced |
| `$C00570` | layer control | `d0` bit 0 FIX on, bit 1 sprites on, bit 2 video on (`$FF0115/$FF0111/$FF0119`) |
| `$C004C2` | FIX_CLEAR | fill the FIX map: `$6FFE` 32× `$0020`, `$701E` 1216× `$00FF`, then 32× `$0020` |
| `$C004C8` | LSP_1st | SCB2 = `$0FFF`, SCB3 = 0, SCB4 = `$B000` for all 512 entries |
| `$C004CE` | MESS_OUT | text output through command lists (see below) |
| `$C00456`, `$C00474` | CREDIT_DOWN, HOW_TO_PLAY | home system: no effect |

`$10F6D9`/`$10F6C3`: "drive ready" flags, 1 after every load. Several games wait for them (e.g. Samurai
Shodown).

### MESS_OUT commands

Pointer list `$10FF00`…`[$10FDBE]` (pointer 0 = commands follow directly), lock `$10FDC2`, sub-list stack
from `$10FECA` (pointer `$10FEC6`). Each command: parameter byte, command byte.

| No. | Meaning |
|---|---|
| 0 | end of the list |
| 1 | data format: parameter bit 0 = count mode, bit 1 = word data; next word = end code/count (byte mode: high byte = upper byte of every word) |
| 2 | VRAM auto increment = parameter (signed) |
| 3 | VRAM address = next word |
| 4 | output data from a pointer (next long) |
| 5 | VRAM address += next word |
| 6 | continue output from the last data pointer |
| 7 | output data directly from the list |
| 8 | 8×16 text (parameter = upper byte), second row with +`$100` |
| 9 | like 8 with a character mapping for kana |
| 10/11 | call sub-list / return |
| 12 | output the next word parameter times |
| 13 | like 12, low byte counts up |

## Sequence after SYSTEM_RETURN

After the init (request 0) the CD BIOS sets the user mode to 1 and calls USER with **request 2**
(title/demo); before that it resets the player status `$10FDB6..`, sends sound reset `$03`, acknowledges
interrupts and resets the MESS_OUT buffer.

## File type 8 ("A" extensions) and RAM cache

`.ARG/.AIX/.APR/.A80/.ACM/.AAT/.AXT/.ABJ` are loaded into 68k RAM like PRG and registered by the BIOS as a
cache. If the game later requests the file of the same name with the actual type (`DDPRG.ACM` →
`DDPRG.PCM`), it is served from the RAM copy. `.TXT` counts as PRG.

## Sprite memory before the game starts

Before starting a game the CD BIOS calls `$C091D6` (callers `$C05920`, `$C05A0E`, `$C0FAEE`, `$C15586`):
SCB1 `$0000-$5FFF` = 0, SCB2 = `$0FFF` (full size), SCB3 = 0, SCB4 = `$B000`. The HLE does the same in
`hle_boot`/`hle_restart` (`bios_clear_sprites`). Last Resort relies on it.

Not reproduced: leftovers of the BIOS boot animation in work RAM (object slots from `$100000`, `$80` bytes
each, head `$0081`). Sengoku reads `$100080` uninitialised and therefore starts its attract loop at a
different point (`docs/compat-ngcd.md`).

## BIOS loading VBlank `$C0A518`

During loading the CD BIOS installs this handler in vector `$68`; some games do so themselves. It updates
inputs, CD/CD-DA status and MESS_OUT, clears the frame wait flag `$10F6D8`, increments `$10F746`/`$10F770`,
acknowledges the VBlank and returns via RTE.

## Cartridges (AES home mode)

For cartridge sets the HLE behaves like the AES BIOS: work RAM cleared, sprite memory preset as above, the
Z80 starts from the M1 ROM, USER request 0, `BIOS_MVS_FLAG` = 0. The BIOS VBlank `$C00438` follows MVS BIOS
`$C11646` (sp-s2, read with REA/Rizin): acknowledge, watchdog; without the lock `$10FEE3` run SYSTEM_IO and
clear the frame wait flag `$10FE8C`; increment `$10FEE4` (rbff2 waits for this flag at `$1916`).
