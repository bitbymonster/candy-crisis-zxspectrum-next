/* The music on the Next (music_play.h): setting up, and the original's ChooseMusic.  In the
 * switchable bank 23 (meson.build, src/far_call.asm), as they are called seldom; the rest is in
 * main memory (music_next.c), and the music's own pages (music_engine.c, music_load.c). */
#include "far.h"
#include "music_play.h"

#include <arch/zxn.h>
#include <stdbool.h>

#include "next_mem.h"

/* (music_isr.asm) */
void music_isr(void);
extern uint8_t g_mus_line2, g_mus_fast;
/* (music_next.c) */
extern uint8_t g_mus_type, g_mus_which;
extern uint16_t g_mus_lines;
extern bool g_mus_hz60, g_mus_song;
uint8_t mus_call_c(uint16_t page, void *fn) __z88dk_callee;
void music_go(void);
/* (music_engine.c, music_load.c: in their pages) */
void mus_start(void);
bool mus_load(void);
void mus_load_sfx(void);

static int8_t s_loaded = -1; /* the song in far memory (ChooseMusic's number) */

void music_init(void)
{
    g_mus_type = ((ZXN_READ_REG(0x03) >> 4) - 1) & 3;
    g_mus_hz60 = (ZXN_READ_REG(0x05) & 0x04) && g_mus_type != 3;
#ifdef CC_FORCE_HZ /* (tests: JNext keeps the last run's rate, and reads back the old one) */
    ZXN_NEXTREGA(0x05, (ZXN_READ_REG(0x05) & ~0x04) | (CC_FORCE_HZ == 60 ? 0x04 : 0));
    g_mus_hz60 = CC_FORCE_HZ == 60;
#endif
    static const uint16_t lines[4][2] = {{312, 264}, {311, 264}, {311, 264}, {320, 320}};
    g_mus_lines = lines[g_mus_type][g_mus_hz60];
    g_mus_tenths = g_mus_hz60 ? 5 : 6;
    /* The two halves' lines: the first's (the top of the copper's program) at 240, below the
     * picture, where the sprites go up too; the second's half a frame before (in the frame's
     * first half, while the copper plays its top) */
    g_mus_line2 = (uint8_t)(240 - g_mus_lines / 2);
    ZXN_NEXTREGA(0x08, ZXN_READ_REG(0x08) | 0x08); /* the 8-bit DACs on */
    /* The AY chips, for the sound effects (sound_play.h): the three on (turbosound), as AYs, each
     * mono (its three channels together, then to the side its selection says) */
    ZXN_NEXTREGA(0x06, (ZXN_READ_REG(0x06) & ~0x03) | 0x01);
    ZXN_NEXTREGA(0x08, ZXN_READ_REG(0x08) | 0x02);
    ZXN_NEXTREGA(0x09, ZXN_READ_REG(0x09) | 0xe0);
    mus_call_c(MUS_LOAD_PAGE, mus_load_sfx); /* (the samples: next_mem.h SFX_PAGE) */
    IM2_TABLE[0] = (uint16_t)music_isr;            /* (source 0: the line interrupt) */
}

/* The original's music.c (port): the song for ChooseMusic(n) is the pack's SONG_n; loaded
 * unless it is the one in far memory already, and played from its start; -1, silence.  The
 * interrupt runs on either way, as the game's clock. */
void PreloadMusic(short which)
{
    /* (not over a song playing: it is loaded where that one is) */
    if (which < 0 || which >= 15 || which == s_loaded || g_mus_song)
        return;
    g_mus_which = (uint8_t)which;
    s_loaded = -1;
    if (mus_call_c(MUS_LOAD_PAGE, mus_load))
        s_loaded = (int8_t)which;
    music_resume();
}

void ChooseMusic(short which)
{
    music_quiet(); /* (the song not mixed from here: the interrupt runs on while it loads) */
    g_mus_song = false;
    g_mus_fast = 0;
    if (which >= 0 && which < 15) {
        if (which != s_loaded) {
            g_mus_which = (uint8_t)which;
            s_loaded = -1;
            if (mus_call_c(MUS_LOAD_PAGE, mus_load))
                s_loaded = (int8_t)which;
        }
        g_mus_song = s_loaded == which;
    }
    music_stop();
    mus_call_c(MUS_CODE_PAGE, mus_start);
    music_go();
}
