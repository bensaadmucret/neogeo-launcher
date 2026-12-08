/* Sound: the original Z80 sound driver (SOUND3.Z80 from the disc, or the M1 ROM) runs on a Z80 core
 * (floooh/chips) and drives a YM2610 (ymfm). CD-DA comes directly from the BIN image. Output: 44.1 kHz
 * stereo. */
#define CHIPS_IMPL
extern "C" {
#include "ngcd.h"
#include "savestate.h"
#include "dsp.h"
}
#include "z80.h"
#include "ymfm_opn.h"
#include <vector>
#include <cstring>
#include <cmath>
#include <cstdlib>

static const int OUT_RATE = 44100;

class YmIf : public ymfm::ymfm_interface {
public:
    int32_t timer[2] = { -1, -1 };   /* remaining YM cycles, -1 = off */
    bool irq = false;
    void ymfm_set_timer(uint32_t tnum, int32_t clocks) override { timer[tnum] = clocks; }
    void ymfm_update_irq(bool asserted) override { irq = asserted; }
    uint8_t ymfm_external_read(ymfm::access_class type, uint32_t address) override {
        if (ng->sys == SYS_AES) {     /* cartridge: V-ROMs (A and B possibly separate) */
            if (type == ymfm::ACCESS_ADPCM_A) return address < ng->vroma_size ? ng->vroma[address] : 0;
            if (type == ymfm::ACCESS_ADPCM_B) return address < ng->vromb_size ? ng->vromb[address] : 0;
            return 0;
        }
        if (type == ymfm::ACCESS_ADPCM_A || type == ymfm::ACCESS_ADPCM_B)
            return ng->pcm[address & 0xFFFFF];
        return 0;
    }
    void expire(uint32_t t) { m_engine->engine_timer_expired(t); }
};

static YmIf ymif;
static ymfm::ym2610 *ym;
static z80_t z80;
static uint64_t pins;
static bool nmi_pending;
unsigned long snd_stat_cmd, snd_stat_ymw, snd_stat_nmi_ack;

static uint32_t ym_rate;
static int ym_div = 144;            /* YM cycles per sample */
static double ym_acc;                 /* fraction of YM samples */
static std::vector<int32_t> ym_buf;   /* stereo pairs (L,R) of this frame */
static std::vector<int16_t> out_ring; /* finished 44.1 kHz samples */
static size_t ring_r, ring_w;
static int16_t cd_buf[588 * 2 * 8];
static int cd_avail, cd_idx;
static double out_acc;                /* fraction of 44.1 kHz output samples */
static int audio_mode;                /* 0 original, 1 clean DSP output */
static int env_audio_mode = -1;

extern "C" int sound_output_rate(void) { return OUT_RATE; }

extern "C" void sound_init(void)
{
    ym = new ymfm::ym2610(ymif);
    ym->reset();
    ym_rate = ym->sample_rate((uint32_t)YM_CLOCK);
    /* cycles per sample as an integer (YM2610: 144): samples per line are thus exact and independent of the
       master clock, as on the hardware (512 YM cycles per raster line). */
    ym_div = (int)(YM_CLOCK / ym_rate + 0.5);
    out_ring.assign(OUT_RATE, 0);
    const char *lp_env = getenv("NGL_AUDIO_LP");
    double lp_hz = lp_env && *lp_env ? strtod(lp_env, NULL) : 0.0;
    dsp_init((double)YM_CLOCK / ym_div, OUT_RATE, lp_hz, getenv("NGL_AUDIO_RAW") != NULL);
    const char *mode_env = getenv("NGL_AUDIO_MODE");
    if (mode_env && (!strcmp(mode_env, "clean") || !strcmp(mode_env, "dsp"))) env_audio_mode = 1;
    if (mode_env && (!strcmp(mode_env, "original") || !strcmp(mode_env, "legacy"))) env_audio_mode = 0;
    audio_mode = env_audio_mode >= 0 ? env_audio_mode : 0;
    pins = z80_init(&z80);
}

/* Select the output path. The original path is bit-identical to the direct digital mix used before the DSP
   output chain; the clean path uses the filtered resampler. Switching drops a few queued milliseconds. */
extern "C" void sound_set_output_mode(int mode)
{
    if (env_audio_mode >= 0) mode = env_audio_mode;
    audio_mode = mode == 1 ? 1 : 0;
    dsp_reset();
    ring_r = ring_w;
}

extern "C" void sound_reset_z80(void)
{
    ng->z80_bank[0] = 0x1E; ng->z80_bank[1] = 0x0E; ng->z80_bank[2] = 0x06; ng->z80_bank[3] = 0x02;   /* linear initial mapping */
    pins = z80_reset(&z80);
    nmi_pending = false;
    ng->sound_reply = 0;
}

extern "C" void sound_write_cmd(uint8_t cmd)
{
    ng->sound_cmd = cmd;
    snd_stat_cmd++;
    if (ng->trace) port_log("snd cmd %02x (frame %llu line %d)\n", cmd, (unsigned long long)ng->frame, ng->vpos);
    nmi_pending = true;
}

/* Cartridge Z80: $0000-$7FFF M1 fixed, $8000-$BFFF/$C000-$DFFF/$E000-$EFFF/$F000-$F7FF banks (16/8/4/2 KiB),
   $F800-$FFFF RAM 2 KiB. Bank select: IN from port $08-$0B, upper address byte = bank. */
static inline uint8_t *cart_z80_ptr(uint16_t a, bool wr)
{
    if (a >= 0xF800) return &ng->z80ram[a];
    if (wr) return NULL;
    uint32_t o;
    if (a < 0x8000) o = a;
    else if (a < 0xC000) o = (uint32_t)ng->z80_bank[3] * 0x4000 + (a & 0x3FFF);
    else if (a < 0xE000) o = (uint32_t)ng->z80_bank[2] * 0x2000 + (a & 0x1FFF);
    else if (a < 0xF000) o = (uint32_t)ng->z80_bank[1] * 0x1000 + (a & 0x0FFF);
    else o = (uint32_t)ng->z80_bank[0] * 0x0800 + (a & 0x07FF);
    return ng->m1_size ? &ng->m1[o % ng->m1_size] : NULL;
}

static uint8_t io_read(uint8_t port, uint16_t addr)
{
    if (ng->sys == SYS_AES && port >= 0x08 && port <= 0x0B) {
        ng->z80_bank[port - 0x08] = (uint8_t)(addr >> 8);
        return 0;
    }
    switch (port) {
    case 0x00: nmi_pending = false; snd_stat_nmi_ack++; return ng->sound_cmd;
    case 0x04: return ym->read(0);
    case 0x05: return ym->read(1);
    case 0x06: return ym->read(2);
    case 0x07: return ym->read(3);
    }
    return 0;
}

static void io_write(uint8_t port, uint8_t v)
{
    switch (port) {
    case 0x04: case 0x05: case 0x06: case 0x07: ym->write(port & 3, v); snd_stat_ymw++; break;
    case 0x0C: ng->sound_reply = v; break;
    }
}

static void ym_timers(int clocks)
{
    for (int t = 0; t < 2; t++) {
        if (ymif.timer[t] < 0) continue;
        ymif.timer[t] -= clocks;
        if (ymif.timer[t] <= 0) {
            ymif.timer[t] = -1;
            ymif.expire((uint32_t)t);   /* the engine may reset the timer */
        }
    }
}

extern "C" void sound_run_line(void)
{
    if (!ng->z80_reset) {
        for (int c = 0; c < Z80_CYC_PER_LINE; c++) {
            if (nmi_pending) pins |= Z80_NMI; else pins &= ~Z80_NMI;
            if (ymif.irq) pins |= Z80_INT; else pins &= ~Z80_INT;
            pins = z80_tick(&z80, pins);
            if (pins & Z80_MREQ) {
                uint16_t a = Z80_GET_ADDR(pins);
                if (ng->sys == SYS_AES) {
                    if (pins & Z80_RD) { uint8_t *p = cart_z80_ptr(a, false); Z80_SET_DATA(pins, p ? *p : 0xFF); }
                    else if (pins & Z80_WR) { uint8_t *p = cart_z80_ptr(a, true); if (p) *p = Z80_GET_DATA(pins); }
                }
                else if (pins & Z80_RD) { Z80_SET_DATA(pins, ng->z80ram[a]); }
                else if (pins & Z80_WR) { ng->z80ram[a] = Z80_GET_DATA(pins); }
            } else if (pins & Z80_IORQ) {
                uint8_t port = (uint8_t)Z80_GET_ADDR(pins);
                if (pins & Z80_M1) { Z80_SET_DATA(pins, 0xFF); }
                else if (pins & Z80_RD) { Z80_SET_DATA(pins, io_read(port, Z80_GET_ADDR(pins))); }
                else if (pins & Z80_WR) { io_write(port, Z80_GET_DATA(pins)); }
            }
        }
        /* NMI is edge-triggered: release the pin after acceptance */
        if (!nmi_pending) pins &= ~Z80_NMI;
    }
    ym_timers(Z80_CYC_PER_LINE * 2);                 /* YM clock = 2 x Z80 clock */

    /* generate YM samples for this line */
    ym_acc += (double)(Z80_CYC_PER_LINE * 2) / ym_div;
    while (ym_acc >= 1.0) {
        ymfm::ym2610::output_data o;
        ym->generate(&o, 1);
        int32_t l = o.data[0] + o.data[2] / 2;
        int32_t r = o.data[1] + o.data[2] / 2;
        ym_buf.push_back(l);
        ym_buf.push_back(r);
        ym_acc -= 1.0;
    }
}

static void cdda_next(int32_t *l, int32_t *r)
{
    *l = *r = 0;
    if (!ng->cdda_track || ng->cdda_paused) return;
    if (cd_idx >= cd_avail) {
        if (ng->cdda_pos >= ng->cdda_len) {
            if (ng->cdda_loop) ng->cdda_pos = 0;
            else { ng->cdda_track = 0; return; }
        }
        uint32_t n = ng->cdda_len - ng->cdda_pos;
        if (n > 8) n = 8;
        size_t got = disc_read_audio(ng->cdda_start + ng->cdda_pos, n, cd_buf);
        if (!got) { ng->cdda_track = 0; return; }
        ng->cdda_pos += (uint32_t)got;
        cd_avail = (int)got * 588;
        cd_idx = 0;
    }
    *l = cd_buf[cd_idx * 2];
    *r = cd_buf[cd_idx * 2 + 1];
    cd_idx++;
}

static inline int16_t clamp16(int32_t v) { return (int16_t)(v < -32768 ? -32768 : v > 32767 ? 32767 : v); }

static bool ring_push(int16_t l, int16_t r)
{
    size_t next = (ring_w + 2) % out_ring.size();
    if (next == ring_r) return false;   /* buffer full */
    out_ring[ring_w] = l;
    out_ring[ring_w + 1] = r;
    ring_w = next;
    return true;
}

/* At the end of the frame: use either the original direct digital mix, or resample the YM stream through
   the clean output model and mix it with CD-DA at the original 3/4 relative level. */
extern "C" void sound_end_frame(void)
{
    out_acc += (double)OUT_RATE * LINES_PER_FRAME * Z80_CYC_PER_LINE / Z80_CLOCK;
    int n = (int)out_acc;
    out_acc -= n;
    if (n <= 0) { ym_buf.clear(); return; }
    if (n > 1024) n = 1024;                 /* 44.1/59.2 is about 745; 1024 is only a safety bound */

    if (audio_mode == 0) {
        size_t in_n = ym_buf.size() / 2;
        for (int i = 0; i < n; i++) {
            int32_t yl = 0, yr = 0;
            if (in_n) {
                double pos = (double)i * in_n / n;
                size_t k = (size_t)pos;
                if (k >= in_n) k = in_n - 1;
                yl = ym_buf[k * 2]; yr = ym_buf[k * 2 + 1];
            }
            int32_t cl, cr;
            cdda_next(&cl, &cr);
            if (!ring_push(clamp16(yl + (cl * 3) / 4), clamp16(yr + (cr * 3) / 4))) break;
        }
        ym_buf.clear();
        return;
    }

    for (size_t i = 0; i + 1 < ym_buf.size(); i += 2) dsp_put(ym_buf[i], ym_buf[i + 1]);
    ym_buf.clear();

    static float chip[1024 * 2];
    static int16_t cd[1024 * 2], mixed[1024 * 2];
    size_t got = dsp_get_float(chip, (size_t)n);
    for (size_t i = 0; i < got; i++) {
        int32_t cl, cr;
        cdda_next(&cl, &cr);
        cd[i * 2] = (int16_t)cl;
        cd[i * 2 + 1] = (int16_t)cr;
    }
    dsp_mix_output(mixed, chip, cd, got, 0.75f);

    for (size_t i = 0; i < got; i++)
        if (!ring_push(mixed[i * 2], mixed[i * 2 + 1])) break;
}

extern "C" int sound_fetch(int16_t *out, int max_frames)
{
    int n = 0;
    while (n < max_frames && ring_r != ring_w) {
        out[n * 2] = out_ring[ring_r];
        out[n * 2 + 1] = out_ring[ring_r + 1];
        ring_r = (ring_r + 2) % out_ring.size();
        n++;
    }
    return n;
}

extern "C" void sound_stats(void)
{
    port_log("Sound: %lu commands, %lu NMI acknowledges, %lu YM writes, Z80 PC=%04x\n",
             snd_stat_cmd, snd_stat_nmi_ack, snd_stat_ymw, z80.pc);
}

/* save states: Z80, YM2610 (ymfm's own serialisation), timers, partial samples and the CD-DA buffer. Queued
   output samples are not state: they are dropped on load. */
extern "C" void sound_state(ngstate_t *s)
{
    uint32_t zsize = (uint32_t)sizeof z80;
    ST_IO(s, zsize);
    if (zsize != sizeof z80) { st_fail(s); return; }
    ST_IO(s, z80);
    ST_IO(s, pins);
    ST_IO(s, nmi_pending);
    ST_IO(s, ymif.timer);
    ST_IO(s, ymif.irq);
    ST_IO(s, ym_acc);
    ST_IO(s, out_acc);
    ST_IO(s, cd_buf);
    ST_IO(s, cd_avail);
    ST_IO(s, cd_idx);
    std::vector<uint8_t> ybuf;
    uint32_t ylen = 0;
    if (st_saving(s)) {
        ymfm::ymfm_saved_state ys(ybuf, true);
        ym->save_restore(ys);
        ylen = (uint32_t)ybuf.size();
    }
    ST_IO(s, ylen);
    if (ylen > (1u << 20)) { st_fail(s); return; }
    ybuf.resize(ylen);
    st_io(s, ybuf.data(), ylen);
    if (!st_saving(s)) {
        ymfm::ymfm_saved_state ys(ybuf, false);
        ym->save_restore(ys);
        dsp_reset();
        ym_buf.clear();
        ring_r = ring_w;
    }
}
