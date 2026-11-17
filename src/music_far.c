/* The music on the Next (music_play.h): setting up, and the original's ChooseMusic.  In the
 * switchable bank 22 (meson.build, src/far_call.asm), as they are called seldom; the rest is in
 * main memory (music_next.c), and the music's own pages (music_engine.c, music_load.c). */
#include "far.h"
#include "music_play.h"

#include <arch/zxn.h>
#include <stdbool.h>

#include "config.h"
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
static bool s_machine_hz60;  /* the machine's own rate, at the start */
static bool s_written;       /* the rate written (NR 0x05) by the game */

/* The refresh rate: g_force_hz's (config.h), else the machine's own - written only if asked
 * for, or to put the machine's back - and the timing that follows from it.  (The Pentagon's
 * timing is always 50Hz.)  The rate is not read back after the write: JNext gives the old one
 * straight after. */
static void s_set_hz(void)
{
    bool hz60 = g_force_hz ? g_force_hz == 60 : s_machine_hz60;
    if (g_mus_type == 3)
        hz60 = false;
    else if (g_force_hz || s_written) {
        ZXN_NEXTREGA(0x05, (ZXN_READ_REG(0x05) & ~0x04) | (hz60 ? 0x04 : 0));
        s_written = g_force_hz != 0;
    }
    g_mus_hz60 = hz60;
    static const uint16_t lines[4][2] = {{312, 264}, {311, 264}, {311, 264}, {320, 320}};
    g_mus_lines = lines[g_mus_type][g_mus_hz60];
    g_mus_tenths = g_mus_hz60 ? 5 : 6;
    /* The two halves' lines: the first's (the top of the copper's program) at 240, below the
     * picture, where the sprites go up too; the second's half a frame before (in the frame's
     * first half, while the copper plays its top) */
    g_mus_line2 = (uint8_t)(240 - g_mus_lines / 2);
}

void music_init(void)
{
    g_mus_type = ((ZXN_READ_REG(0x03) >> 4) - 1) & 3;
    s_machine_hz60 = (ZXN_READ_REG(0x05) & 0x04) != 0;
#ifdef CC_FORCE_HZ /* (tests: JNext keeps the last run's rate; candy.ini's set aside) */
    g_force_hz = CC_FORCE_HZ;
#endif
    s_set_hz();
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

/* The refresh rate changed to g_force_hz's (the settings menu): the music stopped, and the song
 * playing started again from its start (ChooseMusic: its copper's program, at the new rate) */
void ChooseMusic(short which);

void music_set_hz(void)
{
    bool song = g_mus_song;
    music_stop();
    s_set_hz();
    ChooseMusic(song ? s_loaded : -1);
}

/* Song WHICH is the one playing (the menu coming back from the high scores keeps it going) */
bool music_is_playing(short which)
{
    return g_mus_song && s_loaded == which;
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
