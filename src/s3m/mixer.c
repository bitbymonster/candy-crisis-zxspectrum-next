/* The mixer (mixer.h).  Shared by the Next and the host build: only mix_run, mix_fill and
 * mix_out differ (mix.asm on the Next), and they do the same sums, so the host's WAV is what
 * the Next plays.
 *
 * Positions and steps are st3play's: 16.16, the sample advancing by the step after each
 * output sample.  A run reads at most 512 bytes past where it starts (mix_run_max), so it may
 * go past the sample's end into the SAMPLE_PAD bytes after it (s3m_load.c: the loop repeated,
 * or a fade to silence); the position is wrapped back into the loop after each run, as ST3
 * wraps it after each sample, which gives the same samples. */
#include "mixer.h"

#include <stddef.h>
#include <string.h>

#include "arith.h"
#include "far.h"
#ifdef __Z88DK_ZXNEXT__
#include "next_mem.h"

/* (candycrisis: here, as the replayer's own data is not mapped while mixing: s3m.c) */
uint16_t s3m_rate;
uint32_t s3m_tick_len;
typedef char s_song_fits[sizeof(song_t) <= SONG_END - SONG_ADDR ? 1 : -1];
#include <arch/zxn.h>
#endif

mix_run_t g_run;
uint8_t g_mix_half;
uint8_t g_mix_active;

static uint32_t s_tick_left;      /* samples to the next tick, 16.16 */
/* (candycrisis: FastMusic's tick, and whether it is on: music_isr.asm's, in main memory) */
static uint32_t s_tick_len_fast;
#ifdef __Z88DK_ZXNEXT__
extern uint8_t g_mus_fast;
#else
uint8_t g_mus_fast;
#endif
static uint8_t s_live;             /* bit n: output n has channels in this half */
static uint8_t s_dirty[4];         /* bit n: output n's samples in a slot aren't silence */
static uint8_t s_silence;          /* the post table's output for 0 */

#ifdef __Z88DK_ZXNEXT__
#define ACC(side) ((uint8_t *)(ACC_ADDR + ((uint16_t)(side) << 8)))
#define POST ((uint8_t *)POST_ADDR)
void mix_fill(void);             /* mix.asm: g_fill.n sums of g_fill.value at g_fill.acc */
void mix_out(void);              /* mix.asm: g_outp.n sums at g_outp.acc out to g_outp.dst */
#else
static uint8_t s_acc[3][MIX_HALF_MAX * 2];
#define ACC(side) (s_acc[side])
static uint8_t s_post[2048];
#define POST s_post
uint8_t g_out[3][MIX_HALF_MAX];
uint8_t g_voltab[64][256];
#endif

/* (the Next's in mix.asm reads these) */
struct {
    uint8_t *acc;
    uint16_t value;
    uint8_t n;
} g_fill;
struct {
    uint8_t *acc;
    uint8_t *dst;
    uint8_t n;
} g_outp;

/* The steps for recent speeds (a speed's step takes two long divisions) */
#define STEP_CACHE 64
static uint16_t s_step_spd[STEP_CACHE]; /* (0: none) */
static uint8_t s_step_i[STEP_CACHE];
static uint16_t s_step_f[STEP_CACHE];
uint16_t g_udiv_rem;

/* ST3's volume curve, 0-63 (st3play sbpro.c) */
static const uint8_t xvol_st3[64] = {
    0,   4,   8,   12,  16,  20,  24,  28,  32,  36,  40,  44,  48,  52,  56,  60,
    64,  68,  72,  76,  80,  85,  89,  93,  97,  101, 105, 109, 113, 117, 121, 125,
    129, 133, 137, 141, 145, 149, 153, 157, 161, 165, 170, 174, 178, 182, 186, 190,
    194, 198, 202, 206, 210, 214, 218, 222, 226, 230, 234, 238, 242, 246, 250, 255};

#ifndef __Z88DK_ZXNEXT__
void mix_run(void)
{
    const uint8_t *src = g_run.src;
    uint16_t frac = g_run.frac;
    uint8_t *acc = g_run.acc;
    const uint8_t *vt = g_voltab[g_run.vol];
    for (uint8_t i = 0; i < g_run.n; i++) {
        uint16_t sum = (uint16_t)(acc[0] | acc[1] << 8) + vt[*src];
        acc[0] = (uint8_t)sum;
        acc[1] = (uint8_t)(sum >> 8);
        acc += 2;
        uint32_t f = (uint32_t)frac + g_run.stepf;
        frac = (uint16_t)f;
        src += g_run.stepi + (f >> 16);
    }
    g_run.src = src;
    g_run.frac = frac;
    g_run.acc = acc;
}

static void mix_fill(void)
{
    uint8_t *p = g_fill.acc;
    for (uint8_t i = 0; i < g_fill.n; i++) {
        *p++ = (uint8_t)g_fill.value;
        *p++ = (uint8_t)(g_fill.value >> 8);
    }
}

static void mix_out(void)
{
    const uint8_t *p = g_outp.acc;
    for (uint8_t i = 0; i < g_outp.n; i++, p += 2)
        g_outp.dst[i] = POST[(p[0] | p[1] << 8) & 2047];
}
#endif

/* ---- tables ---- */

void mix_init(uint16_t rate, uint8_t half)
{
    (void)rate;
    g_mix_half = half;
    s_tick_left = 0;
    memset(s_step_spd, 0, sizeof(s_step_spd));
    s_live = 0;
    memset(s_dirty, 0, sizeof(s_dirty));

    /* The volume tables: for volume v, unsigned sample s -> (s - 128) * xvol >> 8, plus 128
     * (each table a page; on the Next pages VOL_PAGE-VOL_PAGE+1, mapped at 0x0000 while mixing) */
    for (uint8_t v = 0; v < 64; v++) {
#ifdef __Z88DK_ZXNEXT__
        if ((v & 31) == 0)
            ZXN_WRITE_MMU6(VOL_PAGE + (v >> 5));
        uint8_t *t = (uint8_t *)(0xc000 + ((uint16_t)(v & 31) << 8));
#else
        uint8_t *t = g_voltab[v];
#endif
        uint8_t s = 0;
        do {
            int16_t p = (int16_t)((int8_t)(s ^ 0x80)) * xvol_st3[v];
            /* (>> 8 rounding down, as st3play's on a signed value; unsigned, as -p + 255 can
             * be past sdcc's 16-bit int) */
            t[s] = (uint8_t)((p >= 0 ? p >> 8 : -(int16_t)(((uint16_t)-p + 255) >> 8)) + 128);
        } while (++s);
    }
}

void mix_post_table(int8_t boost)
{
    /* st3play's SBPro_Init: the "squeeze volume table" */
    int16_t mv = song.mastervol;
    while (boost > 0) {
        mv += mv >> 2 > 1 ? mv >> 3 : 1;
        boost--;
    }
    while (boost < 0) {
        mv -= mv >> 3;
        boost++;
    }
    if (mv < 16)
        mv = 16;
    if (mv > 255)
        mv = 255;
    uint16_t c = (uint16_t)((2048u * 16) / (uint16_t)mv);
    uint16_t a = (2048 - c) / 2;
    uint16_t b = a + c;
    uint16_t delta16 = (uint16_t)(65536UL / c);
    uint16_t smp16 = 0;
    for (uint16_t i = 0; i < 2048; i++) {
        uint8_t v;
        if (i < a) {
            v = 0;
        } else if (i < b) {
            v = (uint8_t)(smp16 >> 8);
            smp16 += delta16;
        } else {
            v = 255;
        }
        POST[i] = v; /* (st3play's value ^ 0x80: the DACs are unsigned) */
    }
    s_silence = POST[1024];
}

uint8_t mix_silence(void)
{
    return s_silence;
}

/* ---- steps and ticks ---- */

void mix_set_step(zchn_t *ch, uint16_t spd)
{
    /* st3play's m_speed: hz = 14317056 / spd, then (hz << 16) / rate, 16.16 */
    uint8_t h = ((uint8_t)spd ^ (uint8_t)(spd >> 6)) & (STEP_CACHE - 1);
    if (s_step_spd[h] != spd) {
        g_udiv_rem = 0;
        uint32_t hz = udiv32(14317056, spd);
        g_udiv_rem = (uint16_t)(hz >> 16); /* (at most 3: less than the rate) */
        uint32_t q = udiv32(hz << 16, s3m_rate);
        s_step_spd[h] = spd;
        s_step_i[h] = q >> 16 > 255 ? 255 : (uint8_t)(q >> 16);
        s_step_f[h] = (uint16_t)q;
    }
    ch->m_stepi = s_step_i[h];
    ch->m_stepf = s_step_f[h];
}

void mix_set_tempo(uint8_t bpm)
{
    /* A tick's length in samples, 16.16.  As ST3 timed it (st3play's bpm2SamplesPerTick): with
     * an SB, its own mixing rate's whole samples a tick; with a GUS, the PIT's ticks. */
    uint32_t x;
    if (song.gus) {
        uint16_t hz = (uint16_t)bpm * 50 / 125;
        if (hz < 19)
            hz = 19;
        uint16_t pit = (uint16_t)(1193180UL / hz);
        x = (uint32_t)s3m_rate * pit; /* / 1193181.8 (the PIT's real clock) */
        s3m_tick_len = (x / 1193182) << 16 | (((x % 1193182) >> 5) << 16) / (1193182 >> 5);
    } else {
        uint16_t nms = song.stereomode ? 22000 : 43478;
        uint16_t spt = (uint16_t)((uint32_t)nms * 125 / ((uint16_t)bpm * 50));
        x = (uint32_t)s3m_rate * spt; /* / nms */
        s3m_tick_len = (x / nms) << 16 | ((x % nms) << 16) / nms;
    }
    /* (candycrisis: and 1.3 times as fast, for FastMusic, the original's music.c) */
    g_udiv_rem = 0;
    s_tick_len_fast = udiv32(s3m_tick_len, 13) * 10;
}

/* ---- mixing ---- */

/* The segment being mixed (mix.asm reads it: keep the order) */
struct {
    zchn_t *ch;       /* the first sample channel */
    uint8_t s0, n;    /* the samples */
    uint8_t count[3]; /* the channels mixed into each output (mix_scan) */
} g_seg;
const uint16_t g_zchn_size = sizeof(zchn_t);
const uint8_t g_maxn[24] = { /* the longest run for a step's whole part i: 512 / (i + 1) */
    128, 128, 128, 128, 102, 85, 73, 64, 56, 51, 46, 42,
    39,  36,  34,  32,  30,  28, 26, 25, 24, 23, 22, 21};
#ifdef __Z88DK_ZXNEXT__
typedef char s_offsets[offsetof(zchn_t, m_lin) == 14 ? 1 : -1]; /* (mix.asm ZC_*) */
#endif

#ifdef __Z88DK_ZXNEXT__
void mix_scan(void);     /* mix.asm: as below */
void mix_channels(void);
#else
#define PLAYING(ch) ((ch)->m_ins && ((ch)->m_stepi | (ch)->m_stepf) && (ch)->m_pos < (ch)->m_end)

static const uint8_t s_zero = 0x80; /* (a silent sample) */

/* At the end of the sample (pos at or past m_end): into the loop, or the channel stops.
 * False if it stopped. */
static bool s_wrap(zchn_t *ch, uint16_t *pos)
{
    uint16_t len = ch->m_end - ch->m_loop;
    if (ch->m_loop != 65535 && len) {
        do
            *pos -= len;
        while (*pos >= ch->m_end);
        return true;
    }
    ch->m_stepi = 0;
    ch->m_stepf = 0;
    return false;
}

/* One channel through the segment's samples */
static void s_mix_channel(zchn_t *ch)
{
    uint8_t n = g_seg.n;
    uint16_t pos = ch->m_pos;
    g_run.frac = ch->m_poslow;
    g_run.stepi = ch->m_stepi;
    g_run.stepf = ch->m_stepf;
    g_run.vol = ch->m_mixvol;
    g_run.acc = ACC(ch->m_side) + ((uint16_t)g_seg.s0 << 1);
    uint8_t maxn = g_maxn[ch->m_stepi < sizeof(g_maxn) ? ch->m_stepi : sizeof(g_maxn) - 1];
    while (n) {
        uint8_t k = n < maxn ? n : maxn;
        const uint8_t *a0 = far_map(ch->m_lin + pos);
        g_run.src = a0;
        g_run.n = k;
        mix_run();
        pos += (uint16_t)(g_run.src - a0);
        n -= k;
        if (pos >= ch->m_end && !s_wrap(ch, &pos)) {
            if (n) { /* silence for the rest */
                g_run.stepi = 0;
                g_run.stepf = 0;
                g_run.src = &s_zero;
                g_run.n = n;
                mix_run();
            }
            break;
        }
    }
    ch->m_pos = pos;
    ch->m_poslow = g_run.frac;
}

/* A channel at volume 0: its position moved on, unmixed */
static void s_skip_channel(zchn_t *ch)
{
    uint8_t n = g_seg.n;
    uint32_t f = (uint32_t)ch->m_poslow + (uint32_t)n * ch->m_stepf;
    uint32_t p = (uint32_t)ch->m_pos + (uint16_t)n * ch->m_stepi + (f >> 16);
    uint16_t pos = p > 0xffff ? 0xffff : (uint16_t)p;
    ch->m_poslow = (uint16_t)f;
    if (pos >= ch->m_end)
        s_wrap(ch, &pos);
    ch->m_pos = pos;
}

/* The channels playing at a volume, counted by output */
static void mix_scan(void)
{
    g_seg.count[0] = g_seg.count[1] = g_seg.count[2] = 0;
    zchn_t *ch = g_seg.ch;
    for (uint8_t i = 0; i < PCM_CHANNELS; i++, ch++)
        if (ch->m_mixvol && PLAYING(ch))
            g_seg.count[ch->m_side]++;
}

/* Each channel playing mixed (or at volume 0, moved on) through the segment */
static void mix_channels(void)
{
    zchn_t *ch = g_seg.ch;
    for (uint8_t i = 0; i < PCM_CHANNELS; i++, ch++) {
        if (!PLAYING(ch))
            continue;
        if (ch->m_mixvol)
            s_mix_channel(ch);
        else
            s_skip_channel(ch);
    }
}
#endif

/* n samples from s0, all of one tick */
static void s_mix_segment(uint8_t s0, uint8_t n)
{
    g_seg.ch = song.ch;
    g_seg.s0 = s0;
    g_seg.n = n;
    mix_scan();

    /* each sum starts at 1024, less the volume tables' 128s it will have */
    g_fill.n = n;
    for (uint8_t s = 0; s < 3; s++) {
        uint8_t bit = 1 << s;
        uint8_t count = g_seg.count[s];
        if (!count && !(s_live & bit))
            continue; /* (not used: mix_half leaves it out) */
        if (!(s_live & bit) && s0) { /* (used from part way through the half) */
            g_fill.acc = ACC(s);
            g_fill.value = 1024;
            g_fill.n = s0;
            mix_fill();
            g_fill.n = n;
        }
        g_fill.acc = ACC(s) + ((uint16_t)s0 << 1);
        g_fill.value = 1024 - ((uint16_t)count << 7);
        mix_fill();
        s_live |= bit;
        g_mix_active += count;
    }
    mix_channels();
}

void mix_half(uint8_t *dst, uint8_t slot)
{
    uint8_t s0 = 0;
    uint8_t left = g_mix_half;
    s_live = 0;
    g_mix_active = 0;
    while (left) {
        if (s_tick_left < 0x10000) {
#ifdef __Z88DK_ZXNEXT__
            /* (candycrisis: the replayer's code in place of the volume tables for its tick) */
            ZXN_WRITE_MMU0(REPLAY_PAGE);
            ZXN_WRITE_MMU1(REPLAY_PAGE + 1);
            s3m_tick();
            ZXN_WRITE_MMU0(VOL_PAGE);
            ZXN_WRITE_MMU1(VOL_PAGE + 1);
#else
            s3m_tick();
#endif
#ifndef __Z88DK_ZXNEXT__
            if (s3m_trace)
                s3m_trace();
#endif
            s_tick_left += g_mus_fast ? s_tick_len_fast : s3m_tick_len;
        }
        uint8_t n = left;
        if ((s_tick_left >> 16) < n)
            n = (uint8_t)(s_tick_left >> 16);
        s_mix_segment(s0, n);
        s0 += n;
        left -= n;
        s_tick_left -= (uint32_t)n << 16;
    }

    /* out through the post table: the outputs used now, and silence once for those that
     * were used the last time this slot was made */
#ifdef __Z88DK_ZXNEXT__
    ZXN_WRITE_MMU1(SLOT_PAGE); /* (candycrisis: the interrupt reads MMU1 back, no g_mmu1) */
#else
    (void)dst;
#endif
    for (uint8_t s = 0; s < 3; s++) {
        uint8_t bit = 1 << s;
#ifdef __Z88DK_ZXNEXT__
        g_outp.dst = dst + s * 2;
#else
        g_outp.dst = g_out[s];
#endif
        if (s_live & bit) {
            g_outp.acc = ACC(s);
            g_outp.n = g_mix_half;
            mix_out();
        } else if (s_dirty[slot] & bit) {
            g_fill.acc = ACC(s);
            g_fill.value = 1024;
            g_fill.n = g_mix_half;
            mix_fill();
            g_outp.acc = ACC(s);
            g_outp.n = g_mix_half;
            mix_out();
        }
#ifndef __Z88DK_ZXNEXT__
        else {
            for (uint8_t i = 0; i < g_mix_half; i++)
                g_out[s][i] = s_silence;
        }
#endif
    }
#ifdef __Z88DK_ZXNEXT__
    ZXN_WRITE_MMU1(VOL_PAGE + 1);
#endif
    s_dirty[slot] = s_live;
}
