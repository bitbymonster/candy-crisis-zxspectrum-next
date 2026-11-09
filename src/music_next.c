/* The music on the Next (music_play.h): what must be in main memory - stopping and starting
 * the interrupt and the copper, for the pack's reads and video_frame - and the calls into the
 * music's pages (music_engine.c, music_load.c) through mus_call (music_isr.asm).  Setting up and
 * choosing a song are in bank 23 (music_far.c). */
#include "music_play.h"

#include <arch/zxn.h>
#include <intrinsic.h>
#include <stdbool.h>
#include <z80.h>

#include "next_mem.h"
#include "sound_play.h"

/* (music_isr.asm) */
extern uint8_t g_mus_line2, g_mus_fast;
/* (music_engine.c: in its page) */
void mus_copper(void);

uint8_t g_mus_type;   /* the machine's timing: 0 48K, 1 128K, 2 +3/Next, 3 Pentagon */
uint16_t g_mus_lines; /* a frame's raster lines */
bool g_mus_hz60;
uint8_t g_mus_tenths;
uint8_t g_mus_running;
bool g_mus_song;     /* a song to play (else silence): music_engine.c */
uint8_t g_mus_which; /* the song to load: music_load.c */
bool g_mus_started;  /* the copper set up once (else nothing to resume) */
static bool s_halted; /* stopped by music_halt, to start again */

/* fn called with the music's pages, page at 0x6000 (music_isr.asm _mus_call): fn's result in
 * L kept */
uint8_t mus_call_c(uint16_t page, void *fn) __z88dk_callee __naked
{
    (void)page;
    (void)fn;
    __asm
        EXTERN _mus_call
        pop de              ; (the return address)
        pop bc              ; page
        pop hl              ; fn
        push de
        ld a, c
        jp _mus_call
    __endasm;
}

void music_halt(void)
{
    if (!g_mus_running)
        return;
    intrinsic_di();
    ZXN_NEXTREG(0x22, 0x04); /* the line interrupt off (the ULA's too) */
    ZXN_NEXTREG(0x62, 0);    /* the copper stopped */
    ZXN_NEXTREG(0x2c, 0x80);
    ZXN_NEXTREG(0x2d, 0x80);
    ZXN_NEXTREG(0x2e, 0x80);
    /* the AY's sound effects silent meanwhile (sfx_engine.c: their registers all set again at
     * the next frame) */
    for (uint8_t c = 0xff; c >= 0xfd; c--) { /* (AY 0, 1, 2, heard both sides: sfx_engine.c s_select) */
        z80_outp(0xfffd, c);
        for (uint8_t r = 8; r < 11; r++) {
            z80_outp(0xfffd, r);
            z80_outp(0xbffd, 0);
        }
    }
    g_sfx_reset = 1;
    g_mus_running = 0;
    s_halted = true;
}

/* The copper started from silence with the ring full, and the line interrupt on: first at line
 * 240, for slot 2 (a first half).  Turned on between the two lines, so that it can't have been
 * due already (one that had would come at once) */
void music_go(void)
{
    mus_call_c(MUS_CODE_PAGE, mus_copper);
    for (;;) {
        uint8_t hi = ZXN_READ_REG(0x1e) & 1;
        uint8_t l = ZXN_READ_REG(0x1f);
        if (!hi && l > g_mus_line2 && l < 232)
            break;
    }
    ZXN_NEXTREG(0x23, 240);
    ZXN_NEXTREG(0x22, 0x06); /* the line interrupt on, the ULA's off */
    g_mus_running = 1;
    s_halted = false;
    g_mus_started = true;
    intrinsic_ei();
}

void music_resume(void)
{
    if (s_halted && g_mus_started)
        music_go();
}

/* The original's music.c (port): the tempo a third faster (mixer.c) */
void FastMusic(void)
{
    g_mus_fast = 1;
}

void SlowMusic(void)
{
    g_mus_fast = 0;
}
