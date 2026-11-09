/* The AY's sound effects (sound_play.h), in the music's code page (MUS_CODE_PAGE at 0x6000: run
 * from the interrupt's mixing, music_engine.c mus_fill), their tables in the ring's page
 * (next_mem.h SFX_AY_ADDR, mapped at MMU1 meanwhile): a frame of each effect playing, each
 * frame, to its chip's registers.  After the original's soundfx.c: the same effect
 * asked for again on a chip starts again (its voice rewound), and a pitch (freq) plays it
 * 1 + freq / 16 times as fast and as high (CMVoice_SetPitch). */
#include <arch/zxn.h>
#include <stdbool.h>
#include <stdint.h>

#include "next_mem.h"
#include "sfx_data.h"
#include "sound_play.h"

#define s_data ((const uint8_t *)SFX_AY_ADDR)
static const uint16_t s_start[SFX_COUNT] = SFX_START;
static const uint8_t s_len[SFX_COUNT] = SFX_LEN;

/* The chips: selected (port 0xFFFD: 1 L R 1 1 1 N N, N 3 for AY 0, 2 AY 1, 1 AY 2), and heard on
 * the left (L), the right (R) or both */
static const uint8_t s_select[3] = {0xdf, 0xbe, 0xfd};

__sfr __banked __at 0xfffd s_ay_reg;
__sfr __banked __at 0xbffd s_ay_dat;

typedef struct { /* (10 bytes: sfx_frame.asm V_) */
    const uint8_t *p; /* its frames */
    uint16_t pos;     /* the frame, 8.8 */
    uint16_t step;    /* frames a frame shown, 8.8 */
    uint16_t scale;   /* its periods', 8.8 (1/(1 + freq/16): at most 1.0) */
    uint8_t len;      /* frames (0: not playing) */
    uint8_t which;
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

static void s_take(void)
{
    while (s_tail != g_sfx_head) {
        const uint8_t *q = g_sfx_q[s_tail & (SFX_QUEUE - 1)];
        s_tail++;
        uint8_t which = q[0] & 31, chip = q[0] >> 5, freq = q[1];
        if (which >= SFX_COUNT || chip > 2 || !s_len[which])
            continue;
        /* the same effect's voice; or a free one; or the one furthest through */
        voice_t *v = sfx_v[chip], *use = 0;
        for (uint8_t k = 0; k < 3; k++)
            if (v[k].len && v[k].which == which)
                use = &v[k];
        if (!use)
            for (uint8_t k = 0; k < 3; k++)
                if (!v[k].len)
                    use = &v[k];
        if (!use) {
            use = v;
            for (uint8_t k = 1; k < 3; k++)
                if ((v[k].pos >> 8) * 4 / v[k].len > (use->pos >> 8) * 4 / use->len)
                    use = &v[k];
        }
        uint8_t f = 16 + (freq > 239 ? 239 : freq);
        use->which = which;
        use->p = s_data + s_start[which];
        use->len = s_len[which];
        use->pos = 0;
        use->step = (uint16_t)(((uint32_t)s_step * f) >> 4);
        use->scale = 4096 / f;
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
