/* High-level emulation of the Neo Geo CD BIOS functions used by games. No BIOS code is executed: every jump
 * to $C00xxx is intercepted in the instruction hook and handled here in C.
 * Entries used by games (found by scanning P056.PRG):
 *   $C00444 SYSTEM_RETURN        $C0044A SYSTEM_IO          $C00450 CREDIT_CHECK
 *   $C0045C READ_CALENDAR        $C00468 SYS_CARD           $C0046E SYS_CARD_ERROR
 *   $C00552 load file list (a0)  $C0055E return to CD menu  $C0056A CD-DA command (d0: high = command, low =
 * track)
 * Semantics of the NGCD entries: see docs/bios-hle.md. */
#include "ngcd.h"
#include <stdarg.h>
#include "m68k.h"
#include "recomp_rt.h"
#include "savestate.h"
#include "platform.h"
#include <string.h>
#include <ctype.h>
#include <stdlib.h>
#include <time.h>
#include <math.h>
#include <sys/stat.h>
#include <errno.h>
#include <dirent.h>

/* BIOS variables in work RAM */
#define BIOS_SYSTEM_MODE  0x10FD80
#define BIOS_MVS_FLAG     0x10FD82
#define BIOS_COUNTRY      0x10FD83
#define BIOS_P1STATUS     0x10FD94
#define BIOS_STATCURNT    0x10FDAC
#define BIOS_STATCHANGE   0x10FDAD
#define BIOS_USER_REQUEST 0x10FDAE
#define BIOS_USER_MODE    0x10FDAF
#define BIOS_START_FLAG   0x10FDB4
#define BIOS_PLAYER_MOD1  0x10FDB6   /* 0 never played, 1 playing, 2 continue, 3 game over */
#define BIOS_GAME_DIP     0x10FD84   /* soft DIPs: 2x time, 2x count, 10x list option */
#define BIOS_DATE         0x10FDD2
#define BIOS_CRDF         0x10FDC4   /* card command */
#define BIOS_CRDRESULT    0x10FDC6   /* 0 = OK, $80 no card, $82 not found, $84 write error */
#define BIOS_CRDPTR       0x10FDC8   /* buffer pointer */
#define BIOS_CRDSIZE      0x10FDCC   /* length */
#define BIOS_CRDNGH       0x10FDCE   /* NGH number of the game */
#define BIOS_CRDFILE      0x10FDD0   /* sub-number (byte, 0-15) or bit mask after "search" */
#define BIOS_STATCURNT_RAW 0x10FEDC

#define RAM(a) ng->ram[(a) & 0x1FFFFF]

static uint8_t prev_in[2], rep_timer[2];
static uint8_t cdda_last_track;
static int cdda_mailbox = -1;   /* Z80 address of the CD-DA mailbox, -1 = none */

/* Like the BIOS: header byte $107 (without bit 7) 0/1 -> fixed address $FEF8, otherwise the word at $13A (0 =
   game uses no mailbox). */
static void cdda_mailbox_init(void)
{
    uint8_t v = ng->ram[0x107] & 0x7F;
    if (v <= 1) cdda_mailbox = 0xFEF8;
    else {
        uint16_t w = rd16(&ng->ram[0x13A]);
        cdda_mailbox = w ? w : -1;
    }
    if (ng->trace) port_log("CD-DA mailbox: %s%04X\n", cdda_mailbox < 0 ? "none " : "Z80 $", cdda_mailbox < 0 ? 0 : cdda_mailbox);
}

/* ---------- helpers ------------------------------------------------------ */
static void hle_restart(void);
static void hle_boot_cart(bool reset_cpu);

static void do_rts(void)
{
    uint32_t sp = m68k_get_reg(NULL, M68K_REG_A7);
    m68k_set_reg(M68K_REG_PC, bus_read32(sp));
    m68k_set_reg(M68K_REG_A7, sp + 4);
}

static void do_rte(void)
{
    uint32_t sp = m68k_get_reg(NULL, M68K_REG_A7);
    uint16_t sr = bus_read16(sp);
    uint32_t pc = bus_read32(sp + 2);
    m68k_set_reg(M68K_REG_A7, sp + 6);
    m68k_set_reg(M68K_REG_SR, sr);
    m68k_set_reg(M68K_REG_PC, pc);
}

static void call_user(uint8_t request)
{
    RAM(BIOS_USER_REQUEST) = request;
    RAM(BIOS_SYSTEM_MODE) = 0x80;
    m68k_set_reg(M68K_REG_A7, 0x10F300);
    m68k_set_reg(M68K_REG_SR, 0x2700);
    m68k_set_reg(M68K_REG_PC, 0x122);
}

/* ---------- loading files ------------------------------------------------- */
static void apply_pat(const uint8_t *p, long n, int bank, uint32_t offset)
{
    uint16_t base = (uint16_t)((((uint32_t)bank << 20) | offset) >> 8);
    for (long i = 0; i + 10 <= n; i += 10) {
        uint16_t z = rd16(p + i);
        if (!z) break;
        uint16_t v[4];
        int cnt = (rd32(p + i + 6) != 0) ? 4 : 2;
        for (int k = 0; k < cnt; k++) {
            v[k] = (uint16_t)((uint16_t)(rd16(p + i + 2 + 2 * k) + base) >> 1);
            if (k & 1) v[k]--;
        }
        for (int k = 0; k < cnt; k++) {
            uint16_t za = (uint16_t)(z + 2 * k + (k >= 2 ? 1 : 0));
            ng->z80ram[za] = (uint8_t)v[k];
            ng->z80ram[(uint16_t)(za + 1)] = v[k] >> 8;
        }
    }
}

/* Target types as in the BIOS: 0 PRG (also .TXT), 1 FIX, 2 SPR, 3 Z80, 4 PCM, 5 PAT, 7 OBJ (=SPR), 8 = "A"
   variant (.ARG/.AIX/.APR/.A80/.ACM/.AAT/.AXT/.ABJ): copy into 68k RAM that the BIOS keeps as a cache for the
   file of the same name with the actual type. */
enum { T_PRG = 0, T_FIX = 1, T_SPR = 2, T_Z80 = 3, T_PCM = 4, T_PAT = 5, T_OBJ = 7, T_CACHE = 8 };

static int ext_type(const char *ext)
{
    static const char *names[] = { "PRG", "FIX", "SPR", "Z80", "PCM", "PAT", "", "OBJ" };
    for (int t = 0; t < 8; t++) if (names[t][0] && !strcasecmp(ext, names[t])) return t;
    if (!strcasecmp(ext, "TXT")) return T_PRG;
    return -1;
}

static int file_type(const char *name)
{
    const char *ext = strrchr(name, '.');
    ext = ext ? ext + 1 : "";
    int t = ext_type(ext);
    if (t >= 0) return t;
    if (strlen(ext) == 3 && (ext[0] == 'A' || ext[0] == 'a')) {
        static const char *cache_ext[] = { "RG", "IX", "PR", "80", "CM", "AT", "XT", "BJ" };
        for (int k = 0; k < 8; k++) if (!strcasecmp(ext + 1, cache_ext[k])) return T_CACHE;
    }
    return -1;
}

/* cache of type-8 files: base name + last two characters of the extension -> RAM copy */
typedef struct { char base[16]; char tail[3]; uint32_t ram; long size; } CacheEnt;
static CacheEnt cache_tab[32]; static int ncache;

static void cache_add(const char *name, uint32_t ram, long size)
{
    const char *dot = strrchr(name, '.');
    if (!dot || ncache >= 32) return;
    CacheEnt *c = NULL;
    for (int i = 0; i < ncache; i++)
        if (!strncasecmp(cache_tab[i].base, name, (size_t)(dot - name)) && cache_tab[i].base[dot - name] == 0 &&
            !strcasecmp(cache_tab[i].tail, dot + 2)) c = &cache_tab[i];
    if (!c) c = &cache_tab[ncache++];
    snprintf(c->base, sizeof c->base, "%.*s", (int)(dot - name), name);
    snprintf(c->tail, sizeof c->tail, "%s", dot + 2);
    c->ram = ram; c->size = size;
}

static CacheEnt *cache_find(const char *name)
{
    const char *dot = strrchr(name, '.');
    if (!dot || strlen(dot) != 4) return NULL;
    for (int i = 0; i < ncache; i++)
        if (strlen(cache_tab[i].base) == (size_t)(dot - name) && !strncasecmp(cache_tab[i].base, name, (size_t)(dot - name)) &&
            !strcasecmp(cache_tab[i].tail, dot + 2)) return &cache_tab[i];
    return NULL;
}

/* .OBJ: run-length encoded sprite data, unpacked as in the CD BIOS ($C09E64, verified with REA/Rizin): one
   block per 2 KB sector. d7 = first longword (0: empty); then d7.w+1 elements (dbra counts only the low
   word): copy a longword; if it was 0, a longword n follows and n.w more zero longwords. Target: sprite RAM
   from bank*1 MiB + offset, continuous across sectors (no bank switch as with SPR). Returns the end (offset). */
static uint32_t obj_unpack(int bank, uint32_t offset, const uint8_t *src, long size)
{
    uint32_t d = (uint32_t)(bank & 3) * 0x100000 + offset;
    for (long sec = 0; sec < size; sec += 0x800) {
        long p = sec, end = sec + 0x800 < size ? sec + 0x800 : size;
#define RD32(q) ((q) + 4 <= end ? (uint32_t)src[q] << 24 | (uint32_t)src[(q) + 1] << 16 | (uint32_t)src[(q) + 2] << 8 | src[(q) + 3] : 0u)
        uint32_t d7 = RD32(p); p += 4;
        if (!d7) continue;
        for (uint32_t k = 0; k <= (d7 & 0xFFFF) && p + 4 <= end; k++) {
            uint32_t v = RD32(p); p += 4;
            for (int b = 0; b < 4; b++) ng->spr[(d + (uint32_t)b) & 0x3FFFFF] = (uint8_t)(v >> (24 - 8 * b));
            d += 4;
            if (v == 0) {
                uint32_t n = RD32(p) & 0xFFFF; p += 4;
                for (uint32_t z = 0; z < n; z++, d += 4)
                    for (int b = 0; b < 4; b++) ng->spr[(d + (uint32_t)b) & 0x3FFFFF] = 0;
            }
        }
#undef RD32
    }
    return d;
}

/* Writes a block into the target memory. Offsets in units of the 68k upload window (byte-wide targets
   FIX/Z80/PCM: offset/2). */
static void write_area(int type, int bank, uint32_t offset, const uint8_t *src, long size)
{
    switch (type) {
    case T_OBJ: obj_unpack(bank, offset, src, size); break;
    case T_PRG: case T_CACHE: for (long i = 0; i < size; i++) ng->ram[(offset + i) & 0x1FFFFF] = src[i]; break;
    case T_FIX: for (long i = 0; i < size; i++) ng->fix[((offset >> 1) + i) & 0x1FFFF] = src[i]; break;
    case T_SPR: {
        uint32_t d = (uint32_t)(bank & 3) * 0x100000 + offset;
        for (long i = 0; i < size; i++) ng->spr[(d + i) & 0x3FFFFF] = src[i];
        break;
    }
    case T_Z80: for (long i = 0; i < size; i++) ng->z80ram[((offset >> 1) + i) & 0xFFFF] = src[i]; break;
    case T_PCM: {
        uint32_t d = (uint32_t)(bank & 1) * 0x80000 + (offset >> 1);
        for (long i = 0; i < size; i++) ng->pcm[(d + i) & 0xFFFFF] = src[i];
        break;
    }
    case T_PAT: apply_pat(src, size, bank, offset); break;
    }
}

bool hle_load_file(const char *name, int bank, uint32_t offset)
{
    long size = disc_file_size(name);
    static uint8_t buf[0x400000];
    int type = file_type(name);
    if (size < 0) {
        CacheEnt *c = cache_find(name);   /* like the BIOS: serve from the RAM copy of a type-8 file */
        if (!c || type < 0) { port_log("HLE: file %s missing\n", name); return false; }
        size = c->size;
        for (long i = 0; i < size; i++) buf[i] = ng->ram[(c->ram + i) & 0x1FFFFF];
        if (ng->trace) port_log("HLE: %s from RAM cache $%06x\n", name, c->ram);
        write_area(type, bank, offset, buf, size);
        if (type == T_PRG) recomp_on_load(name, offset, buf, (size_t)size);   /* activate the module here too */
        return true;
    }
    if (size > (long)sizeof buf) size = sizeof buf;
    disc_read_file(name, buf, size);
    if (ng->trace) port_log("HLE: lade %-12s bank=%d off=%06x size=%06lx\n", name, bank, offset, size);
    if (type < 0) { port_log("HLE: unknown file type %s\n", name); return false; }
    write_area(type, bank, offset, buf, size);
    if (type == T_CACHE) cache_add(name, offset, size);
    /* program files and type-8 copies in 68k RAM (.ACM etc.: Double Dragon executes code there) */
    if (type == T_PRG || type == T_CACHE) recomp_on_load(name, offset, buf, (size_t)size);
    return true;
}

/* Load list in RAM (like the BIOS): name NUL-terminated (upper case, .OBJ -> .SPR), bank byte, round up to an
   even address, offset (32 bits). Ends at an empty name. */
static void cd_ready(void)
{
    RAM(0x10F6D9) = 1;   /* BIOS: drive ready / loading finished */
    RAM(0x10F6C3) = 1;
}

/* The BIOS counts, while it reads, the drive status reports whose position agrees with the expected one:
   $10FE84 counts reports, $10FE85 the agreeing ones (both cleared when a read starts, BIOS $EB8A). A drive
   that reads correctly leaves $10FE85 non-zero. Last Blade 2 checks this after every 8th load list (game code
   $28468) and shows "DISK I/O ERROR (ID = 0003)" when a test load of 000000CN.PRG leaves it at zero. */
#define BIOS_READ_REPORTS 0x10FE84
#define BIOS_READ_GOOD    0x10FE85

static void load_file_list(uint32_t a0)
{
    RAM(BIOS_READ_REPORTS) = 1;
    RAM(BIOS_READ_GOOD) = 1;
    for (int guard = 0; guard < 128 && bus_read8(a0); guard++) {
        char name[32];
        int k = 0;
        uint8_t c;
        while ((c = bus_read8(a0++)) != 0)
            if (k < 31) name[k++] = (char)(c >= 'a' ? c - 0x20 : c);
        name[k] = 0;
        char *semi = strchr(name, ';');          /* ignore the ISO version suffix ";1" */
        if (semi) { *semi = 0; k = (int)(semi - name); }
        if (k >= 4 && !strcmp(name + k - 4, ".OBJ")) strcpy(name + k - 4, ".SPR");
        int bank = bus_read8(a0++);
        a0 = (a0 + 1) & ~1u;
        uint32_t off = bus_read32(a0);
        a0 += 4;
        hle_load_file(name, bank, off);
    }
    cd_ready();
}

/* $C00546: upload a memory block. Parameters: $10FEDA type, $10FEDB bank, $10FEF4 target offset, $10FEF8
   source address, $10FEFC length. Offset/bank are advanced. */
static void upload_block(void)
{
    int type = RAM(0x10FEDA) & 0x0F;
    int bank = RAM(0x10FEDB);
    uint32_t off = rd32(&ng->ram[0x10FEF4 & 0x1FFFFF]);
    uint32_t src = rd32(&ng->ram[0x10FEF8 & 0x1FFFFF]);
    uint32_t len = rd32(&ng->ram[0x10FEFC & 0x1FFFFF]);
    if (ng->trace) port_log("HLE: Upload typ=%d bank=%d off=%06x src=%06x len=%06x\n", type, bank, off, src, len);
    static uint8_t tmp[0x100000];
    if (len > sizeof tmp) len = sizeof tmp;
    for (uint32_t i = 0; i < len; i++) tmp[i] = bus_read8(src + i);
    write_area(type, bank, off, tmp, (long)len);
    off += len;
    if (type == T_SPR || type == T_OBJ) {
        while (off >= 0x100000) { off -= 0x100000; bank++; }
        RAM(0x10FEDB) = (uint8_t)bank;
        ng->spr_bank = (uint8_t)bank;
    }
    wr32(&ng->ram[0x10FEF4 & 0x1FFFFF], off);
}

/* ---------- cartridge BIOS functions that CD games use too -------------- */
static void vram_fill(uint16_t addr, uint16_t val, int count)
{
    bus_write16(0x3C0004, 1);
    bus_write16(0x3C0000, addr);
    for (int i = 0; i < count; i++) bus_write16(0x3C0002, val);
}

static void fix_clear(void)          /* $C004C2 */
{
    vram_fill(0x701E, 0x00FF, 0x4C0);
    for (int i = 0; i < 0x20; i++) bus_write16(0x3C0002, 0x0020);
    vram_fill(0x6FFE, 0x0020, 0x20);
}

static void lsp_1st(void)            /* $C004C8: all sprites off */
{
    vram_fill(0x8000, 0x0FFF, 0x200);
    vram_fill(0x8200, 0x0000, 0x200);
    vram_fill(0x8400, 0xB000, 0x200);
}

/* $C004CE MESS_OUT: processes the pointer list $10FF00..[$10FDBE]. Every command list consists of pairs
   (parameter, command). See docs/bios-hle.md. */
static uint32_t mo_fmt;              /* bit 16: count mode, bit 17: word data, low word: end code/count */
static uint16_t mo_addr;
static uint32_t mo_src;              /* data pointer of the last output */

static void mo_put(uint16_t w) { bus_write16(0x3C0002, w); }

static void mo_output(void)
{
    if (mo_fmt & 0x20000) {          /* word data */
        uint16_t endc = (uint16_t)mo_fmt;
        if (mo_fmt & 0x10000) { uint16_t n = endc; do { mo_put(bus_read16(mo_src)); mo_src += 2; } while (--n); }
        else for (;;) { uint16_t w = bus_read16(mo_src); mo_src += 2; if (w == endc) break; mo_put(w); }
    } else {                         /* byte data, upper byte from the format */
        uint16_t hi = (uint16_t)(mo_fmt & 0xFF00);
        uint8_t endc = (uint8_t)mo_fmt;
        if (mo_fmt & 0x10000) { uint8_t n = endc; do { mo_put(hi | bus_read8(mo_src++)); } while (--n); }
        else for (;;) { uint8_t b = bus_read8(mo_src++); if (b == endc) break; mo_put(hi | b); }
    }
}

static uint32_t mo_text(uint32_t a, uint8_t pal, bool mapped)
{
    for (int row = 0; row < 2; row++) {
        uint16_t hi = (uint16_t)((pal << 8) + row * 0x100);
        uint32_t p = a;
        for (;;) {
            uint8_t c = bus_read8(p++);
            if (c == 0xFF) break;
            if (!mapped || (c >= 0x20 && c < 0x60) || c >= 0x80) { mo_put((uint16_t)(hi | c)); continue; }
            uint8_t c2 = (uint8_t)((c < 0x20 ? c : c - 0x40) + 0x80);
            uint16_t w = (uint16_t)(hi | c2);
            uint16_t out = w & 0xF0FF;
            if (!(w & 0x100)) out = (uint16_t)((out & 0xFF00) | ((out + 0x40) & 0xFF));
            mo_put(out);
        }
        if (row == 0) { mo_addr++; bus_write16(0x3C0000, mo_addr); }
        else a = p;
    }
    return (a + 1) & ~1u;
}

static void mess_out(void)
{
    if (RAM(0x10FDC2)) return;
    RAM(0x10FDC2) = 1;
    uint32_t stack = 0x10FECA;
    uint32_t a0 = 0x10FF00;
    while (a0 < rd32(&ng->ram[0x10FDBE & 0x1FFFFF])) {
        uint32_t ptr = bus_read32(a0); a0 += 4;
        uint32_t a1 = ptr ? ptr : a0;
        for (int guard = 0; guard < 100000; guard++) {
            uint8_t par = bus_read8(a1), cmd = bus_read8(a1 + 1);
            a1 += 2;
            if (cmd >= 14) { a0 = 0xFFFFFFFF; break; }
            if (cmd == 0) { if (!ptr) a0 = a1; break; }
            switch (cmd) {
            case 1: mo_fmt = (uint32_t)par << 16 | bus_read16(a1); a1 += 2; break;
            case 2: bus_write16(0x3C0004, (uint16_t)(int16_t)(int8_t)par); break;
            case 3: mo_addr = bus_read16(a1); a1 += 2; bus_write16(0x3C0000, mo_addr); break;
            case 4: mo_src = bus_read32(a1); a1 += 4; mo_output(); break;
            case 5: mo_addr = (uint16_t)(mo_addr + bus_read16(a1)); a1 += 2; bus_write16(0x3C0000, mo_addr); break;
            case 6: mo_output(); break;
            case 7: mo_src = a1; mo_output(); a1 = (mo_src + 1) & ~1u; break;
            case 8: bus_write16(0x3C0004, 0x20); a1 = mo_text(a1, par, false); break;
            case 9: bus_write16(0x3C0004, 0x20); a1 = mo_text(a1, par, true); break;
            case 10: { uint32_t t = bus_read32(a1); a1 += 4; bus_write32(stack, a1); stack += 4; a1 = t; break; }
            case 11: stack -= 4; a1 = bus_read32(stack); break;
            case 12: { uint16_t w = bus_read16(a1); a1 += 2; uint8_t n = par; do mo_put(w); while (--n); break; }
            case 13: { uint16_t w = bus_read16(a1); a1 += 2; uint8_t n = par;
                       do { mo_put(w); w = (uint16_t)((w & 0xFF00) | ((w + 1) & 0xFF)); } while (--n); break; }
            }
        }
    }
    wr32(&ng->ram[0x10FDBE & 0x1FFFFF], 0x10FF00);
    wr32(&ng->ram[0x10FEC6 & 0x1FFFFF], 0x10FECA);
    RAM(0x10FDC2) = 0;
}

/* $C00570: layer control, d0 bit 0 = FIX on, bit 1 = sprites on, bit 2 = video on */
static void layer_control(uint32_t d0)
{
    ng->fix_disable = !(d0 & 1);
    ng->spr_disable = !(d0 & 2);
    ng->video_enable = (d0 & 4) != 0;
}

static bool load_ipl(void)
{
    static char txt[4096];
    long n = disc_read_file("IPL.TXT", (uint8_t *)txt, sizeof txt - 1);
    if (n <= 0) return false;
    txt[n] = 0;
    for (char *line = strtok(txt, "\r\n"); line; line = strtok(NULL, "\r\n")) {
        char name[32]; int bank = 0; unsigned off = 0;
        char *c1 = strchr(line, ','); if (!c1) continue;
        char *c2 = strchr(c1 + 1, ','); if (!c2) continue;
        snprintf(name, sizeof name, "%.*s", (int)(c1 - line), line);
        bank = (int)strtol(c1 + 1, NULL, 16);
        off = (unsigned)strtoul(c2 + 1, NULL, 16);
        hle_load_file(name, bank, off);
    }
    return true;
}

/* ---------- input (SYSTEM_IO) ----------------------------------------------- */
static void update_player(int p, uint8_t cur)
{
    uint32_t base = BIOS_P1STATUS + 6 * p;
    uint8_t prev = prev_in[p];
    RAM(base + 0) = 1;                     /* standard joystick */
    RAM(base + 1) = prev;                  /* PREVIOUS */
    RAM(base + 2) = cur;                   /* CURRENT */
    RAM(base + 3) = (uint8_t)(cur & ~prev);/* CHANGE */
    uint8_t rep = (uint8_t)(cur & ~prev);
    if (cur && cur == prev) {
        if (++rep_timer[p] >= 16) { rep = cur; rep_timer[p] = 12; }
    } else rep_timer[p] = 0;
    RAM(base + 4) = rep;                   /* REPEAT */
    RAM(base + 5) = rep_timer[p];          /* TIMER */
    prev_in[p] = cur;
}

static bool system_io(void)
{
    update_player(0, ng->in_p1);
    update_player(1, ng->in_p2);
    uint8_t st = ng->in_status;
    uint8_t old = RAM(BIOS_STATCURNT_RAW);
    RAM(BIOS_STATCURNT) = st;
    RAM(BIOS_STATCHANGE) = (uint8_t)(st & ~old);
    RAM(BIOS_STATCURNT_RAW) = st;

    /* Home system (no coins): start calls PLAYER_START - always in title/demo, in game only for players not
       currently playing (join/continue). */
    uint8_t pressed = (uint8_t)(st & ~old);
    uint8_t mode = RAM(BIOS_USER_MODE);
    uint8_t flag = 0;
    if ((pressed & ST_P1START) && (mode != 2 || RAM(BIOS_PLAYER_MOD1) != 1)) flag |= 1;
    if ((pressed & ST_P2START) && (mode != 2 || RAM(BIOS_PLAYER_MOD1 + 1) != 1)) flag |= 2;
    if (flag) {
        RAM(BIOS_START_FLAG) = flag;
        if (ng->trace) port_log("HLE: PLAYER_START flag=%d mode=%d pmod=%d/%d (frame %llu)\n", flag, mode,
                                RAM(BIOS_PLAYER_MOD1), RAM(BIOS_PLAYER_MOD1 + 1), (unsigned long long)ng->frame);
        return true;  /* caller jumps to PLAYER_START */
    }
    return false;
}

/* ---------- CD-DA ----------------------------------------------------------- */
/* track is BCD like everything the BIOS keeps about the disc: $10 = track 10, $28 = track 28 (BIOS $B73C turns
   it into a table index with hi*10+lo). Last Blade 2 asks for $10-$28. */
static void cdda_command(uint8_t cmd, uint8_t track)
{
    if (ng->trace) port_log("CDDA cmd=%02x track=$%02x (frame %llu)\n", cmd, track, (unsigned long long)ng->frame);
    if (!(cmd & 2)) cdda_last_track = (uint8_t)((track >> 4) * 10 + (track & 15));
    switch (cmd & 3) {
    case 0: case 1: {
        uint32_t lba, frames;
        if (cdda_last_track && disc_track_info(cdda_last_track, &lba, &frames)) {
            ng->cdda_track = cdda_last_track;
            ng->cdda_start = lba;
            ng->cdda_len = frames;
            ng->cdda_pos = 0;
            ng->cdda_loop = (cmd & 3) == 0;
            ng->cdda_paused = false;
        }
        break;
    }
    case 2: ng->cdda_paused = true; break;
    case 3: ng->cdda_paused = false; break;
    }
}

void hle_frame(void)
{
    if (ng->trace && ng->frame % 300 == 0)
        port_log("CDDA state track=%d paused=%d loop=%d pos=%u/%u (frame %llu)\n", ng->cdda_track, ng->cdda_paused,
                 ng->cdda_loop, ng->cdda_pos, ng->cdda_len, (unsigned long long)ng->frame);
    if (cdda_mailbox < 0) return;
    uint16_t mb = (uint16_t)cdda_mailbox;
    uint8_t cmd = ng->z80ram[mb];
    uint8_t trk = ng->z80ram[(uint16_t)(mb + 1)];
    /* like the BIOS ($B0BE): a command that takes a track waits until the track byte is there (the Z80 writes the
       command first), otherwise both bytes are consumed */
    if (!(cmd & 2) && !trk) return;
    {
        ng->z80ram[mb] = 0;
        ng->z80ram[(uint16_t)(mb + 1)] = 0;
        if (cmd != 0xFF && (cmd & 0x7F) <= 7) cdda_command(cmd & 0x7F, trk);
    }
}

/* ---------- memory card (SYS_CARD) ---------------------------------------
 * Instead of reproducing the file system of the real card, the port stores every entry as its own file
 * <save_dir>/card/<NGH>_<subnumber>.bin. Commands: 0 format, 1 search, 2 load, 3 save, 4 delete, 5 read
 * title, 6 write user name, 7 read user name. */
static void card_path(char *out, size_t n, uint16_t ngh, int sub)
{
    snprintf(out, n, "%s/card/%04X_%X.bin", ng->save_dir, ngh, sub & 15);
}

static void card_mkdir(void)
{
    char p[600];
    plat_mkdir(ng->save_dir);
    snprintf(p, sizeof p, "%s/card", ng->save_dir);
    plat_mkdir(p);
}

static uint8_t card_command(void)
{
    if (!ng->save_dir[0]) return 0x80;
    uint8_t cmd = RAM(BIOS_CRDF);
    uint16_t ngh = rd16(&ng->ram[BIOS_CRDNGH & 0x1FFFFF]);
    int sub = RAM(BIOS_CRDFILE) & 15;
    uint32_t ptr = rd32(&ng->ram[BIOS_CRDPTR & 0x1FFFFF]);
    uint16_t size = rd16(&ng->ram[BIOS_CRDSIZE & 0x1FFFFF]);
    char path[600];
    if (ng->trace) port_log("SYS_CARD cmd=%d ngh=%04x sub=%d ptr=%06x size=%d\n", cmd, ngh, sub, ptr, size);
    card_mkdir();
    switch (cmd) {
    case 0: { /* format: delete all card entries (triggered by the game) */
        char dir[560];
        snprintf(dir, sizeof dir, "%s/card", ng->save_dir);
        DIR *d = opendir(dir);
        if (d) {
            struct dirent *e;
            while ((e = readdir(d))) {
                size_t l = strlen(e->d_name);
                if (l > 4 && !strcmp(e->d_name + l - 4, ".bin")) {
                    snprintf(path, sizeof path, "%s/%s", dir, e->d_name);
                    remove(path);
                }
            }
            closedir(d);
        }
        return 0;
    }
    case 1: { /* search: bit mask of the existing sub-numbers */
        uint16_t mask = 0;
        for (int k = 0; k < 16; k++) {
            card_path(path, sizeof path, ngh, k);
            FILE *f = fopen(path, "rb");
            if (f) { mask |= (uint16_t)(1 << k); fclose(f); }
        }
        wr16(&ng->ram[BIOS_CRDFILE & 0x1FFFFF], mask);
        return 0;
    }
    case 2: { /* load */
        card_path(path, sizeof path, ngh, sub);
        FILE *f = fopen(path, "rb");
        if (!f) return 0x82;
        for (uint16_t i = 0; i < size; i++) {
            int c = fgetc(f);
            bus_write8(ptr + i, (uint8_t)(c == EOF ? 0 : c));
        }
        fclose(f);
        return 0;
    }
    case 3: { /* save (atomically via a temporary file) */
        char tmp[620];
        card_path(path, sizeof path, ngh, sub);
        snprintf(tmp, sizeof tmp, "%s.tmp", path);
        FILE *f = fopen(tmp, "wb");
        if (!f) return 0x84;
        for (uint16_t i = 0; i < size; i++) fputc(bus_read8(ptr + i), f);
        bool ok = fclose(f) == 0;
        if (!ok || plat_rename(tmp, path)) return 0x84;
        return 0;
    }
    case 4: /* delete */
        card_path(path, sizeof path, ngh, sub);
        remove(path);
        return 0;
    case 6: case 7: { /* user name (16 bytes) */
        snprintf(path, sizeof path, "%s/card/username.bin", ng->save_dir);
        FILE *f = fopen(path, cmd == 6 ? "wb" : "rb");
        if (!f) { if (cmd == 7) for (int i = 0; i < 16; i++) bus_write8(ptr + i, ' '); return 0; }
        for (int i = 0; i < 16; i++) {
            if (cmd == 6) fputc(bus_read8(ptr + i), f);
            else { int c = fgetc(f); bus_write8(ptr + i, (uint8_t)(c == EOF ? ' ' : c)); }
        }
        fclose(f);
        return 0;
    }
    default:
        return 0;
    }
}

/* ---------- calendar / soft DIPs ------------------------------------------ */
static uint8_t bcd(int v) { return (uint8_t)((v / 10) << 4 | (v % 10)); }

static void read_calendar(void)
{
    time_t t = ng->fixed_time ? (time_t)946684800 /* 2000-01-01 */ : time(NULL);
    struct tm *tm = ng->fixed_time ? gmtime(&t) : localtime(&t);
    RAM(BIOS_DATE + 0) = bcd(tm->tm_year % 100);
    RAM(BIOS_DATE + 1) = bcd(tm->tm_mon + 1);
    RAM(BIOS_DATE + 2) = bcd(tm->tm_mday);
    RAM(BIOS_DATE + 3) = (uint8_t)tm->tm_wday;
    RAM(BIOS_DATE + 4) = bcd(tm->tm_hour);
    RAM(BIOS_DATE + 5) = bcd(tm->tm_min);
    RAM(BIOS_DATE + 6) = bcd(tm->tm_sec);
}

/* Reads the soft DIP table like the BIOS does, through the 68k bus: some tables lie in the cartridge bank
 * window (Metal Slug: $278018, bank 0 at boot), which ram[] does not mirror. */
static void dip_table(int region, uint8_t *out, size_t n)
{
    uint32_t tab = rd32(&ng->ram[0x116 + 4 * region]) & 0xFFFFFF;
    for (size_t i = 0; i < n; i++) out[i] = bus_read8(tab + (uint32_t)i);
}

/* Like the BIOS: table of the region (pointers from $116) -> defaults to $10FD84. Then overrides from the
   port configuration. */
static void init_soft_dips(void)
{
    uint8_t tabbuf[32];
    dip_table(RAM(BIOS_COUNTRY), tabbuf, sizeof tabbuf);
    const uint8_t *src = &tabbuf[16];
    for (int i = 0; i < 6; i++) RAM(BIOS_GAME_DIP + i) = src[i];
    for (int i = 0; i < 10; i++) RAM(BIOS_GAME_DIP + 6 + i) = src[6 + i] >> 4;
    for (int i = 0; i < 2; i++)
        if (ng->dip_count[i] >= 0 && src[4 + i] != 0xFF) RAM(BIOS_GAME_DIP + 4 + i) = (uint8_t)ng->dip_count[i];
    for (int i = 0; i < 10; i++) {
        int nchoices = src[6 + i] & 0x0F;
        if (ng->dip_opt[i] >= 0 && ng->dip_opt[i] < nchoices) RAM(BIOS_GAME_DIP + 6 + i) = (uint8_t)ng->dip_opt[i];
    }
    if (ng->trace) {
        port_log("Soft-DIPs:");
        for (int i = 0; i < 16; i++) port_log(" %02x", RAM(BIOS_GAME_DIP + i));
        port_log("\n");
    }
}

/* --print-dips: the game's soft DIP settings for the library frontend, from the user's own ROM. Labels come
 * from the USA table (the Japanese table uses the BIOS character set), defaults from the active region.
 *   NAME <title>
 *   COUNT <i> <default> <label>                 (special setting: count, BCD)
 *   OPT <i> <default> <choices> <label>|<choice 0>|<choice 1>...
 * Time settings (BCD mm:ss) are listed as TIME <i> <mmss> <label> for information. */
static void dip_text(const uint8_t *p, char *out)
{
    int n = 0;
    for (int i = 0; i < 12; i++) out[n++] = (p[i] >= 0x20 && p[i] < 0x7F && p[i] != '|') ? (char)p[i] : '?';
    while (n > 0 && out[n - 1] == ' ') n--;
    out[n] = 0;
}

static char *dips_buf; static size_t dips_len, dips_cap;
static void dips_out(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(dips_buf + dips_len, dips_cap > dips_len ? dips_cap - dips_len : 0, fmt, ap);
    va_end(ap);
    if (n > 0) dips_len += (size_t)n;
}

/* the same text into buf (for the in-game menu); returns its length (truncated to n-1) */
size_t hle_dips_text(char *buf, size_t bufsize)
{
    dips_buf = buf; dips_len = 0; dips_cap = bufsize;
    if (bufsize) buf[0] = 0;

    uint8_t lab[0x400], def[32];
    dip_table(1, lab, sizeof lab);
    dip_table(RAM(BIOS_COUNTRY), def, sizeof def);
    char t[16];
    int n = 0;
    for (int i = 0; i < 16; i++) t[n++] = (lab[i] >= 0x20 && lab[i] < 0x7F) ? (char)lab[i] : '?';
    while (n > 0 && t[n - 1] == ' ') n--;
    t[n] = 0;
    dips_out("NAME %s\n", t);
    const uint8_t *s = lab + 32;
    for (int i = 0; i < 2; i++) {
        uint16_t tv = (uint16_t)(def[16 + 2 * i] << 8 | def[17 + 2 * i]);
        if ((lab[16 + 2 * i] << 8 | lab[17 + 2 * i]) == 0xFFFF) continue;
        char l[16]; dip_text(s, l); s += 12;
        dips_out("TIME %d %04x %s\n", i, tv, l);
    }
    for (int i = 0; i < 2; i++) {
        if (lab[20 + i] == 0xFF) continue;
        char l[16]; dip_text(s, l); s += 12;
        dips_out("COUNT %d %d %s\n", i, def[20 + i], l);
    }
    for (int i = 0; i < 10; i++) {
        uint8_t v = lab[22 + i];
        if (!v) break;
        int nch = v & 0x0F;
        if (s + 12 * (nch + 1) > lab + sizeof lab) break;
        char l[16]; dip_text(s, l); s += 12;
        dips_out("OPT %d %d %d %s", i, def[22 + i] >> 4, nch, l);
        for (int c = 0; c < nch; c++) { dip_text(s, l); s += 12; dips_out("|%s", l); }
        dips_out("\n");
    }
    if (dips_len >= bufsize && bufsize) dips_len = bufsize - 1;
    return dips_len;
}

void hle_print_dips(void)
{
    static char buf[8192];
    hle_dips_text(buf, sizeof buf);
    fputs(buf, stdout);
}

/* ---------- Instruction-Hook ------------------------------------------------ */
/* diagnostics: NGL_PCTRACE=1 remembers the last 64 instruction addresses (printed on exception/breakpoint) */
static uint32_t pcring[64]; static unsigned pcpos; static int pctrace = -1;

/* diagnostics: NGL_BREAK=addr[,addr...] and NGL_BREAK_FRAMES=from-to log registers */
static unsigned brk[8]; static int nbrk = -1;
static unsigned long long brk_from, brk_to = ~0ull;

static void break_init(void)
{
    nbrk = 0;
    const char *e = getenv("NGL_BREAK");
    while (e && *e && nbrk < 8) { brk[nbrk++] = (unsigned)strtoul(e, (char **)&e, 16); if (*e == ',') e++; }
    const char *f = getenv("NGL_BREAK_FRAMES");
    if (f) { brk_from = strtoull(f, (char **)&f, 10); if (*f == '-') brk_to = strtoull(f + 1, NULL, 10); }
}

static void break_check(unsigned pc)
{
    for (int i = 0; i < nbrk; i++)
        if (brk[i] == pc && ng->frame >= brk_from && ng->frame <= brk_to) {
            port_log("BRK %06x f%llu l%d D:", pc, (unsigned long long)ng->frame, ng->vpos);
            for (int r = M68K_REG_D0; r <= M68K_REG_D7; r++) port_log(" %08x", m68k_get_reg(NULL, r));
            port_log(" A:");
            for (int r = M68K_REG_A0; r <= M68K_REG_A7; r++) port_log(" %08x", m68k_get_reg(NULL, r));
            port_log("\n");
            if (pctrace > 0) {
                port_log("  before:");
                for (int k = 40; k < 64; k++) port_log(" %06x", pcring[(pcpos + k) & 63]);
                port_log("\n");
            }
        }
}

void hle_break_check(unsigned int pc) { if (nbrk) { if (nbrk < 0) break_init(); if (nbrk) break_check(pc); } }

void hle_instr_hook(unsigned int pc)
{
    if (pctrace) { if (pctrace < 0) pctrace = getenv("NGL_PCTRACE") != NULL; if (pctrace) pcring[pcpos++ & 63] = pc; }
    if (pctrace > 0) {   /* diagnostics: first place where the stack drops below $100000 */
        static int sp_reported;
        uint32_t sp = m68k_get_reg(NULL, M68K_REG_A7);
        if (!sp_reported && sp < 0x100000 && ng->frame > 0) {
            sp_reported = 1;
            port_log("SP WARNING: A7=%06x at PC=%06x (frame %llu)\n  before:", sp, pc, (unsigned long long)ng->frame);
            for (int k = 40; k < 64; k++) port_log(" %06x", pcring[(pcpos + k) & 63]);
            port_log("\n");
        }
    }
    if (nbrk) { if (nbrk < 0) break_init(); if (nbrk) break_check(pc); }
    if (pc < 0xC00000 || pc >= 0xD00000) return;
    switch (pc) {
    case 0xC00444: /* SYSTEM_RETURN: like the CD BIOS -> user mode 1, request 2 (title/demo) */
        wr32(&ng->ram[0x10FDBE & 0x1FFFFF], 0x10FF00);   /* reset the MESS_OUT buffer */
        RAM(0x10FDC2) = 0;
        for (int i = 0; i < 8; i++) RAM(0x10FDB6 + i) = 0; /* player status */
        video_lspc_write(0x3C000C, 7);                     /* acknowledge interrupts */
        sound_write_cmd(3);                                /* Sound-Reset */
        RAM(BIOS_USER_MODE) = 1;
        call_user(2);
        return;
    case 0xC0044A:
        if (system_io()) { m68k_set_reg(M68K_REG_PC, 0x128); return; } /* PLAYER_START, RTS goes to the caller */
        do_rts();
        return;
    case 0xC00450: /* CREDIT_CHECK: home system, always enough credits */
        do_rts();
        return;
    case 0xC0045C: /* READ_CALENDAR */
        read_calendar();
        do_rts();
        return;
    case 0xC00468: /* SYS_CARD */
        RAM(BIOS_CRDRESULT) = card_command();
        do_rts();
        return;
    case 0xC0046E: /* SYS_CARD_ERROR */
        do_rts();
        return;
    case 0xC00552: /* load file list (with loading screen) */
    case 0xC00564: /* load file list (without loading screen) */
        load_file_list(m68k_get_reg(NULL, M68K_REG_A0));
        do_rts();
        return;
    case 0xC00546: upload_block(); do_rts(); return;
    case 0xC00570: layer_control(m68k_get_reg(NULL, M68K_REG_D0)); do_rts(); return;
    case 0xC004C2: fix_clear(); do_rts(); return;
    case 0xC004C8: lsp_1st(); do_rts(); return;
    case 0xC004CE: mess_out(); do_rts(); return;
    case 0xC00456: /* CREDIT_DOWN: home system */
    case 0xC00474: /* SYSTEM_HOW_TO_PLAY: MVS only */
        do_rts(); return;
    case 0xC0055E:
        /* Return to the CD menu: never returns on real hardware; games jump in via jmp, often after link
         * (Last Hope $C306). An rts used to run to the old A6 value and executed RAM data as code. Without a
         * CD menu the launcher restarts the game. */
        port_log("HLE: game requests return to the CD menu - restarting\n");
        hle_restart();
        return;
    case 0xC0056A: {
        uint32_t d0 = m68k_get_reg(NULL, M68K_REG_D0);
        cdda_command((d0 >> 8) & 0x7F, (uint8_t)d0);
        do_rts();
        return;
    }
    case 0xC0A518: /* VBlank handler that the CD BIOS (and some games) installs in $68 during loading phases */
        system_io();
        mess_out();
        RAM(0x10F6D8) = 0;                                 /* frame wait flag */
        wr32(&ng->ram[0x10F746 & 0x1FFFFF], rd32(&ng->ram[0x10F746 & 0x1FFFFF]) + 1);
        wr32(&ng->ram[0x10F770 & 0x1FFFFF], rd32(&ng->ram[0x10F770 & 0x1FFFFF]) + 1);
        video_lspc_write(0x3C000C, 4);
        do_rte();
        return;
    case 0xC00438: /* BIOS VBlank (trap #0 in BIOS mode) */
        if (ng->sys == SYS_AES) {
            /* like MVS BIOS $C11646 (sp-s2, read with REA/Rizin): acknowledge, watchdog; without the lock
             * $10FEE3 SYSTEM_IO and clear the frame wait flag $10FE8C; counter $10FEE4. rbff2 sets
             * BIOS_SYSTEM_MODE = 0 and waits for this flag at $1916. */
            video_lspc_write(0x3C000C, 4);
            if (!RAM(0x10FEE3)) { system_io(); RAM(0x10FE8C) = 0; }
            RAM(0x10FEE4)++;
            do_rte();
            return;
        }
        video_lspc_write(0x3C000C, 4);
        system_io();
        do_rte();
        return;
    default:
        if (pc < 0xC00440) {   /* exception vector: SR and PC are stacked */
            static int reported;
            uint32_t sp = m68k_get_reg(NULL, M68K_REG_A7);
            if (reported++ < 8) {
                port_log("HLE: CPU exception via vector %06x, PC=%06x SR=%04x (frame %llu)\n", pc,
                         bus_read32(sp + 2), bus_read16(sp), (unsigned long long)ng->frame);
                if (pctrace > 0 && reported == 1) {
                    port_log("  last addresses:");
                    for (int k = 48; k < 64; k++) port_log(" %06x", pcring[(pcpos + k) & 63]);
                    port_log("\n");
                }
            }
            do_rte();
            return;
        }
        port_log("HLE: unhandled BIOS entry %06x (caller %06x)\n", pc,
                 bus_read32(m68k_get_reg(NULL, M68K_REG_A7)));
        do_rts();
        return;
    }
}

/* ---------- BIOS data tables ------------------------------------------------
 * The game reads three tables directly from the BIOS ROM:
 *   $C02000  arctangent 64x64 bytes: [y*64+x] = round(atan2(y,x)*128/pi), (0,0)=64
 *   $C04000  |sine| 256 words: round(65536*|sin(pi*k/128)|), 1.0 as $0001
 *   $C04200  256-byte random table (the game's random generator at $82A)
 * With a CD BIOS its data is used; without one the tables are generated. */
static void gen_bios_tables(void)
{
    uint8_t *b = ng->bios;
    memset(b, 0, sizeof ng->bios);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++)
            b[0x2000 + y * 64 + x] = (x | y) ? (uint8_t)lround(atan2(y, x) * 128.0 / M_PI) : 64;
    for (int k = 0; k < 256; k++) {
        long v = lround(65536.0 * fabs(sin(M_PI * k / 128.0)));
        wr16(&b[0x4000 + 2 * k], (uint16_t)(v >= 65536 ? 1 : v));
    }
    /* reproduce the deviations of the original table (swapped hex digits) */
    wr16(&b[0x4000 + 2 * 94], 0xBDFA);  wr16(&b[0x4000 + 2 * 222], 0xBDFA);
    wr16(&b[0x4000 + 2 * 110], 0x67D4); wr16(&b[0x4000 + 2 * 238], 0x67D4);
    /* replacement random table: permutation 0..255 (xorshift, fixed seed) */
    uint8_t *r = &b[0x4200];
    for (int i = 0; i < 256; i++) r[i] = (uint8_t)i;
    uint32_t st = 0x2F6B1D3Bu;
    for (int i = 255; i > 0; i--) {
        st ^= st << 13; st ^= st >> 17; st ^= st << 5;
        int j = (int)(st % (uint32_t)(i + 1));
        uint8_t t = r[i]; r[i] = r[j]; r[j] = t;
    }
}

bool hle_load_bios_data(const char *path)
{
    if (path) {
        FILE *f = fopen(path, "rb");
        if (f) {
            size_t n = fread(ng->bios, 1, sizeof ng->bios, f);
            fclose(f);
            if (n == sizeof ng->bios) {
                if (rd16(&ng->bios[0x4002]) == 0x4806)       /* byte-swapped per word */
                    for (size_t i = 0; i < n; i += 2) { uint8_t t = ng->bios[i]; ng->bios[i] = ng->bios[i + 1]; ng->bios[i + 1] = t; }
                if (rd16(&ng->bios[0x4002]) == 0x0648) {
                    ng->have_bios = true;
                    port_log("BIOS data tables from %s\n", path);
                    return true;
                }
            }
        }
    }
    gen_bios_tables();
    ng->have_bios = true;   /* data area is valid (generated) */
    port_log("BIOS data tables generated (no CD BIOS found; own random table)\n");
    return false;
}

/* ---------- cold boot ---------------------------------------------------- */
/* Preset sprite memory like the CD BIOS does before starting a game ($C091D6, callers include $C05920,
 * $C0FAEE; read with REA/Rizin from neocd_z.rom): SCB1 $0000-$5FFF = 0, SCB2 = $0FFF (full size), SCB3 = 0,
 * SCB4 = $B000. Last Resort never sets SCB2 itself for its intro/explanation sprites; with shrink 0 they
 * appeared as narrow vertical stripes. */
static void bios_clear_sprites(void)
{
    vram_fill(0x0000, 0x0000, 0x6000);
    lsp_1st();
}

/* Reload and start the game as after power-on (without a CPU reset pulse, so that it can also be called from
 * within a running interpreter/recompiled section). */
static void hle_restart(void)
{
    if (ng->sys == SYS_AES) { hle_boot_cart(false); return; }
    memset(ng->ram, 0, sizeof ng->ram);
    bios_clear_sprites();
    if (!load_ipl()) port_log("HLE: IPL.TXT missing\n");
    RAM(BIOS_MVS_FLAG) = 0;
    RAM(BIOS_COUNTRY) = (uint8_t)ng->region;
    init_soft_dips();
    read_calendar();
    cdda_mailbox_init();
    cd_ready();
    ng->z80_reset = false;
    sound_reset_z80();
    call_user(0);
}

/* Cartridge in home mode: no IPL/CD; the P-ROM is already in ram[0..0xFFFFF] (cart_load). Like the AES BIOS:
 * clear work RAM, preset sprites, the Z80 starts from the M1 ROM, USER request 0. */
static void hle_boot_cart(bool reset_cpu)
{
    memset(ng->ram + 0x100000, 0, 0x100000);
    bios_clear_sprites();
    cart_set_bank(0);
    cart_prot_reset();
    RAM(BIOS_MVS_FLAG) = 0;     /* home system (AES) */
    RAM(BIOS_COUNTRY) = (uint8_t)ng->region;   /* 0 Japan, 1 USA, 2 Europe */
    init_soft_dips();
    read_calendar();
    ng->z80_reset = false;
    sound_reset_z80();
    if (reset_cpu) m68k_pulse_reset();
    call_user(0);
}

void hle_boot(void)
{
    if (ng->sys == SYS_AES) { hle_boot_cart(true); return; }
    memset(ng->ram, 0, sizeof ng->ram);
    bios_clear_sprites();
    if (!load_ipl()) port_log("HLE: IPL.TXT missing\n");
    RAM(BIOS_MVS_FLAG) = 0;     /* home system */
    RAM(BIOS_COUNTRY) = (uint8_t)ng->region;   /* 0 Japan, 1 USA, 2 Europe */
    init_soft_dips();
    read_calendar();
    cdda_mailbox_init();
    cd_ready();
    ng->z80_reset = false;
    sound_reset_z80();
    m68k_pulse_reset();
    call_user(0);
}

/* save states: HLE state that lives outside the 68k RAM */
void hle_state(ngstate_t *s)
{
    ST_IO(s, prev_in);
    ST_IO(s, rep_timer);
    ST_IO(s, cdda_last_track);
    ST_IO(s, cdda_mailbox);
    ST_IO(s, mo_fmt);
    ST_IO(s, mo_addr);
    ST_IO(s, mo_src);
    ST_IO(s, cache_tab);
    ST_IO(s, ncache);
}
