/* The music's engine (music.h), in its code page with the mixer (MUS_CODE_PAGE at 0x6000: run
 * through mus_call, music_isr.asm, with the music's pages mapped: next_mem.h): starting a song,
 * setting up the copper's program, and keeping the ring of mixed halves full.  After s3mplay's
 * next_main.c and next_start.c. */
#include <arch/zxn.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "assets.h"
#include "far.h"
#include "mixer.h"
#include "next_mem.h"
#include "s3m.h"
#include "sound_play.h"

#define SLOT(k) ((uint8_t *)SLOT_ADDR + (uint16_t)(k)*SLOT_SIZE)
#define DAC_B 0x2c
#define DAC_AD 0x2d
#define DAC_C 0x2e

/* (music_isr.asm) */
extern volatile uint8_t g_mus_r, g_mus_w;
extern uint8_t g_mus_quiet;
extern uint16_t g_mus_half_bytes, g_mus_src, g_mus_off;
void mus_install(void);

/* (music_next.c: the machine's timing) */
extern uint8_t g_mus_type;
extern uint16_t g_mus_lines;
extern bool g_mus_hz60;

extern bool g_mus_song;   /* a song playing (else silence) */
extern uint8_t g_mus_which; /* which (ChooseMusic's number; the one loaded when g_mus_song) */
#define SONG_TITLE 13       /* (menu.c TitleMenu) */
#define TITLE_SAMPLES 254   /* (a frame's: the copper's 2K holds 256, s_samples is 8-bit) */
#if MIX_HALF_MAX < TITLE_SAMPLES / 2 || SLOT_SIZE < TITLE_SAMPLES / 2 * 8
#error "the title song's half is more than the mixer or a slot holds"
#endif
static uint8_t s_samples; /* a frame's */
static uint8_t s_half;    /* a half's */
static uint8_t s_silence;
/* a sample playing (sound_play.h), in place of a song: its next byte and its end, in far memory */
static uint32_t s_pcm, s_pcm_end;

/* (sfx_engine.c) */
void sfx_frame(void);

/* The samples a frame: about 8kHz in the game (8040Hz at 60Hz, 8000Hz at 50Hz; tools/music_check.py
 * MUS_RATE).  s3mplay plays at 11kHz (9.6kHz with more than 12 channels playing), but in the game
 * the mixing's time is the game's: at 8kHz it costs about a quarter less.  The title song, which
 * only the menu plays, at the most the copper's program holds (15240Hz at 60Hz, 12700Hz at 50Hz):
 * the menu has the time (notes/progress.md, 2026-11-12).  (Silence, and so the sampled effects, at
 * 8kHz: SFX_PCM is 8kHz.) */
static void s_set_rate(void)
{
    if (g_mus_song && g_mus_which == SONG_TITLE)
        s_samples = TITLE_SAMPLES;
    else
        s_samples = g_mus_hz60 ? 134 : 160;
    s_half = s_samples / 2;
    g_mus_half_bytes = (uint16_t)s_half * 8;
}

/* The loaded song from its start (or silence, if none: !g_mus_song) */
void mus_start(void)
{
    s_pcm = s_pcm_end = 0;
    g_sfx_pcm = 0;
    if (!g_mus_song) {
        s_set_rate();
        s_silence = 0x80;
        return;
    }
    s_set_rate();
    uint16_t rate = (uint16_t)s_samples * (g_mus_hz60 ? 60 : 50);
    mix_init(rate, s_half);
    ZXN_WRITE_MMU0(REPLAY_PAGE);
    ZXN_WRITE_MMU1(REPLAY_PAGE + 1);
    s3m_play(rate);
    ZXN_WRITE_MMU0(VOL_PAGE);
    ZXN_WRITE_MMU1(VOL_PAGE + 1);
    mix_post_table(0);
    s_silence = mix_silence();
}

/* The copper's program's slots for a half: every MOV at silence, and the WAITs for its
 * samples' places (s3mplay next_start.c slots_build) */
static void s_slots_build(void)
{
    /* The samples evenly over the frame's lines - 264 at 60Hz, 311 at 50Hz (312 with the
     * 48K's timing, 320 the Pentagon's, which is always 50Hz) - in the raster's dots: 912 a
     * line with the 128K/+3/Next machine timings, 896 with the 48K's and Pentagon's
     * (rainbowislands sound.c) */
    uint16_t per_line = g_mus_type == 0 || g_mus_type == 3 ? 896 : 912;
    uint16_t step = (uint16_t)((uint32_t)g_mus_lines * per_line / s_samples);
    uint16_t line = 0, dot = 0;
    for (uint8_t i = 0; i < s_samples; i++) {
        uint8_t h = i < s_half ? 0 : 1;
        dot += step;
        while (dot >= per_line) {
            dot -= per_line;
            line++;
        }
        /* WAIT: 1hhhhhhv vvvvvvvv (h in 8-dot units).  The last dots of a line are never
         * matched, so wait for the start of the next line instead. */
        uint16_t l = line;
        uint8_t hpos = (uint8_t)(dot >> 4);
        if (per_line - dot < 100) {
            l++;
            hpos = 0;
        }
        uint8_t w0 = 0x80 | (hpos << 1) | (uint8_t)(l >> 8), w1 = (uint8_t)l;
        if (i == s_samples - 1)
            w0 = w1 = 0xff; /* the last WAIT: HALT, until the next frame */
        for (uint8_t k = h; k < RING; k += 2) {
            uint8_t *p = SLOT(k) + (uint16_t)(i - h * s_half) * 8;
            p[0] = DAC_B; /* MOV: 0rrrrrrr vvvvvvvv */
            p[1] = s_silence;
            p[2] = DAC_C;
            p[3] = s_silence;
            p[4] = DAC_AD;
            p[5] = s_silence;
            p[6] = w0;
            p[7] = w1;
        }
    }
}

/* A half of silence, or of the sample playing, into slot k: the same to the three DACs */
static void s_pcm_half(uint8_t k)
{
    static const uint32_t pcm[2][2] = SFX_PCM_TABLE; /* (offset, size) */
    uint8_t n = g_sfx_pcm;
    if (n) {
        g_sfx_pcm = 0;
        s_pcm = ((uint32_t)SFX_PAGE << 13) + pcm[n - 1][0];
        s_pcm_end = s_pcm + pcm[n - 1][1];
    }
    ZXN_WRITE_MMU1(SLOT_PAGE);
    uint8_t *p = SLOT(k) + 1;
    uint8_t i = 0;
    if (s_pcm < s_pcm_end) {
        const uint8_t *src = far_map(s_pcm); /* (8K on from it: a half is less) */
        uint8_t m = s_pcm_end - s_pcm < s_half ? (uint8_t)(s_pcm_end - s_pcm) : s_half;
        s_pcm += m;
        for (; i < m; i++, p += 8)
            p[0] = p[2] = p[4] = *src++;
    }
    for (; i < s_half; i++, p += 8)
        p[0] = p[2] = p[4] = s_silence;
    ZXN_WRITE_MMU1(VOL_PAGE + 1);
}

/* The ring mixed full (from the interrupt, and before it starts); and the AY's sound effects'
 * frames due played first (sound_play.h).  While the song is loaded (g_mus_quiet bit 0: music.h) it
 * is not mixed - its loader uses the post table, and may be loading over it - but the
 * sample playing, or silence, is. */
void mus_fill(void)
{
    while (g_sfx_due) {
        g_sfx_due--;
        sfx_frame();
    }
    while ((int8_t)(g_mus_w - g_mus_r) < RING) {
        uint8_t k = g_mus_w & (RING - 1);
        if (g_mus_song && !(g_mus_quiet & 1))
            mix_half(SLOT(k) + 1, k);
        else
            s_pcm_half(k);
        g_mus_w++;
    }
}

/* The copper started on silent slots 0 and 1 (a frame of silence) and the ring mixed full from
 * slot 2, for the interrupt to send (music_next.c turns it on) */
void mus_copper(void)
{
    ZXN_WRITE_MMU1(SLOT_PAGE);
    s_slots_build();
    ZXN_NEXTREGA(DAC_B, s_silence);
    ZXN_NEXTREGA(DAC_C, s_silence);
    ZXN_NEXTREGA(DAC_AD, s_silence);
    ZXN_NEXTREG(0x62, 0); /* (stopped while it is loaded) */
    g_mus_src = (uint16_t)SLOT(0);
    g_mus_off = 0;
    mus_install();
    g_mus_src = (uint16_t)SLOT(1);
    g_mus_off = g_mus_half_bytes;
    mus_install();
    ZXN_NEXTREG(0x61, 0);
    ZXN_NEXTREG(0x62, 0xc0); /* (from the top at each frame) */
    ZXN_WRITE_MMU1(VOL_PAGE + 1);
    g_mus_r = g_mus_w = 2;
    mus_fill();
}
