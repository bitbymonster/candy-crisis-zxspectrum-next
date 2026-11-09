/* The AY's sound effects (sound_play.h), in the music's code page (MUS_CODE_PAGE at 0x6000: run
 * from the interrupt's mixing, music_engine.c mus_fill), their tables in the ring's page
 * (next_mem.h SFX_AY_ADDR, mapped at MMU1 meanwhile): a frame of each effect playing, each
 * frame, to its chip's registers.  An effect has one to three parts (tools/sfx_ay.py), a table
 * and a channel each, started together.  After the original's soundfx.c: the same effect asked
 * for again on a chip starts again (its voices rewound), and a pitch (freq) plays it 1 + freq /
 * 16 times as fast and as high (CMVoice_SetPitch). */
#include <arch/zxn.h>
#include <stdbool.h>
#include <stdint.h>

#include "next_mem.h"
#include "sfx_data.h"
#include "sound_play.h"

#define s_data ((const uint8_t *)SFX_AY_ADDR)
static const uint8_t s_first[SFX_COUNT] = SFX_FIRST; /* (an effect's first table) */
static const uint8_t s_parts[SFX_COUNT] = SFX_PARTS; /* (and how many: a channel each) */
static const uint16_t s_start[SFX_TABLES] = SFX_START;
static const uint8_t s_len[SFX_TABLES] = SFX_LEN;

typedef struct { /* (10 bytes: sfx_frame.asm V_) */
    const uint8_t *p; /* its frames */
    uint16_t pos;     /* the frame, 8.8 */
    uint16_t step;    /* frames a frame shown, 8.8 */
    uint16_t scale;   /* its periods', 8.8 (1/(1 + freq/16): at most 1.0) */
    uint8_t len;      /* frames (0: not playing) */
    uint8_t which;    /* its table */
} voice_t;

/* (sfx_frame.asm: the voices, and what each chip's registers 0-10 were last sent, whether it is
 * silent; and the frame played to them) */
extern voice_t sfx_v[3][3];
extern uint8_t sfx_sent[3][11];
extern bool sfx_quiet[3];
void sfx_chips(void);
static uint8_t s_tail; /* the requests taken (g_sfx_head's count) */
static uint16_t s_step; /* (the tables' frames a frame shown, 8.8: 1 at 60Hz) */

extern bool g_mus_hz60; /* (music_next.c) */

/* The effects asked for, each part on a channel of its chip: the channel playing that part
 * already (rewound); else a free one; else, for the first part only, the one furthest through
 * (the others go without, rather than cut another effect short) */
static void s_take(void)
{
    while (s_tail != g_sfx_head) {
        const uint8_t *q = g_sfx_q[s_tail & (SFX_QUEUE - 1)];
        s_tail++;
        uint8_t which = q[0] & 31, chip = q[0] >> 5, freq = q[1];
        if (which >= SFX_COUNT || chip > 2 || !s_parts[which])
            continue;
        uint8_t f = 16 + (freq > 239 ? 239 : freq);
        uint16_t step = (uint16_t)(((uint32_t)s_step * f) >> 4), scale = 4096 / f;
        voice_t *v = sfx_v[chip];
        uint8_t used = 0;
        for (uint8_t p = 0; p < s_parts[which]; p++) {
            uint8_t t = s_first[which] + p, use = 3;
            for (uint8_t k = 0; k < 3; k++)
                if (!(used & 1 << k) && v[k].len && v[k].which == t)
                    use = k;
            if (use == 3)
                for (uint8_t k = 0; k < 3; k++)
                    if (!(used & 1 << k) && !v[k].len)
                        use = k;
            if (use == 3 && !p) {
                use = 0;
                for (uint8_t k = 1; k < 3; k++)
                    if ((v[k].pos >> 8) * 4 / v[k].len > (v[use].pos >> 8) * 4 / v[use].len)
                        use = k;
            }
            if (use == 3)
                break;
            used |= 1 << use;
            voice_t *u = &v[use];
            u->which = t;
            u->p = s_data + s_start[t];
            u->len = s_len[t];
            u->pos = 0;
            u->step = step;
            u->scale = scale;
        }
    }
}

/* The effects one frame on (each frame, from the interrupt) */
void sfx_frame(void)
{
    s_step = g_mus_hz60 ? 256 : 307;
    s_take();
    ZXN_WRITE_MMU1(SLOT_PAGE);
    if (g_sfx_reset) { /* (silenced behind its back: music_next.c music_halt) */
        g_sfx_reset = 0;
        for (uint8_t c = 0; c < 3; c++) {
            sfx_quiet[c] = 0;
            for (uint8_t r = 0; r < 11; r++)
                sfx_sent[c][r] = 0xff - (r >= 8); /* (unlike what is due) */
        }
    }
    sfx_chips();
    ZXN_WRITE_MMU1(VOL_PAGE + 1);
}
