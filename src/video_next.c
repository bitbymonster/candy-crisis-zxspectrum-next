/* The Next's video (video.h), on the hardware: what is used each frame, in main memory (the
 * rest, setting up and loading, is in video_load_next.c); the memory it uses is in next_mem.h. */
#include "video.h"

#include <arch/zxn.h>
#include <intrinsic.h>
#include <string.h>
#include <z80.h>

#include "assets.h"
#include "music_play.h"
#include "next_mem.h"
#include "pack.h"

static uint8_t s_attr[SPRITES_MAX * 5]; /* the next frame's sprites (their attributes) */
static uint8_t s_shown, s_next;          /* the sprites shown, and given for the next frame */
static volatile uint8_t s_fresh;         /* s_attr finished (video_sprites_end), not yet shown */

/* (every interrupt's handler, here in main memory: video_load_next.c video_init) */
void video_null_isr(void) __naked
{
    __asm
        ei
        reti
    __endasm;
}

/* s_upload_n bytes of s_attr to the sprites' attributes (port 0x57) */
static uint16_t s_upload_n;

static void s_upload(void) __naked
{
    __asm
        ld hl, _s_attr
        ld de, (_s_upload_n)
        ld bc, 0x0057
    upload_loop:
        ld a, d
        or e
        ret z
        outi                ; (B counts down, out to C: kept at port 0x57 by B = 1 each time)
        inc b
        dec de
        jr upload_loop
    __endasm;
}

void video_sprite(uint8_t n, int16_t x, int16_t y, uint8_t pattern, uint8_t pal)
{
    uint8_t *a = s_attr + n * 5;
    a[0] = (uint8_t)x;
    a[1] = (uint8_t)y;
    a[2] = (uint8_t)(pal << 4 | ((x >> 8) & 1));
    a[3] = 0xc0 | (pattern >> 1);  /* (visible, a fifth byte) */
    a[4] = 0x80 | (uint8_t)((pattern & 1) << 6) | ((y >> 8) & 1) | /* (4 bits a pixel) */
           (pal & VIDEO_X2 ? 0x0a : 0); /* (X and Y at twice the size) */
}

/* (video_sprite_patterns: glow.c's, in a bank, as only it uses it) */

void video_sprites_begin(void)
{
    s_fresh = 0;
}


void video_sprites_end(uint8_t n)
{
    s_next = n;
    s_fresh = 1;
}

/* The sprites given to the hardware (and those shown before and not now, hidden) */
static void s_sprites(void)
{
    z80_outp(0x303b, 0);
    s_upload_n = (uint16_t)s_next * 5;
    s_upload();
    for (uint8_t i = s_next; i < s_shown; i++) {
        z80_outp(0x303b, i);
        z80_outp(0x57, 0);
        z80_outp(0x57, 0);
        z80_outp(0x57, 0);
        z80_outp(0x57, 0);
    }
    s_shown = s_next;
    s_fresh = 0;
    /* (on: video_load_screen turns them off; video_load_next.c.  The layers' order kept: ending.c
     * mixes them) */
    ZXN_NEXTREGA(0x15, (ZXN_READ_REG(0x15) & 0x1c) | 0x23);
}

/* (the music's interrupt at line 240, below the picture: music_isr.asm) the sprites, if the game
 * has finished a set since the last */
void video_sprites_isr(void)
{
    if (s_fresh)
        s_sprites();
}

void video_tile(uint8_t col, uint8_t row, uint16_t tile, uint8_t pal)
{
    uint8_t *e = (uint8_t *)TILEMAP_ADDR + (row * TILEMAP_COLS + col) * 2;
    /* (bank 5 in, then the game's code back: it is always bank 21 there when a tile is drawn) */
    ZXN_NEXTREG(0x52, 10);
    e[0] = (uint8_t)tile;
    e[1] = (uint8_t)(pal << 4 | tile >> 8);
    ZXN_NEXTREGA(0x52, CODE_MID_PAGE);
}

void video_tile4(uint8_t col, uint8_t row, uint16_t first, uint8_t pal)
{
    uint8_t *e = (uint8_t *)TILEMAP_ADDR + (row * TILEMAP_COLS + col) * 2;
    uint8_t p4 = first == TILE_BLANK ? 0 : pal << 4, d = first == TILE_BLANK ? 0 : 1;
    uint16_t t = first;
    /* (bank 5 in once for the four, then the game's code back, as video_tile) */
    ZXN_NEXTREG(0x52, 10);
    e[0] = (uint8_t)t;
    e[1] = p4 | (uint8_t)(t >> 8);
    t += d;
    e[2] = (uint8_t)t;
    e[3] = p4 | (uint8_t)(t >> 8);
    t += d;
    e[TILEMAP_COLS * 2] = (uint8_t)t;
    e[TILEMAP_COLS * 2 + 1] = p4 | (uint8_t)(t >> 8);
    t += d;
    e[TILEMAP_COLS * 2 + 2] = (uint8_t)t;
    e[TILEMAP_COLS * 2 + 3] = p4 | (uint8_t)(t >> 8);
    ZXN_NEXTREGA(0x52, CODE_MID_PAGE);
}

void video_clear(uint8_t col, uint8_t row, uint8_t cols, uint8_t rows)
{
    uint8_t *e = (uint8_t *)TILEMAP_ADDR + (row * TILEMAP_COLS + col) * 2;
    /* (bank 5 in once, as video_tile4) */
    ZXN_NEXTREG(0x52, 10);
    for (; rows; rows--, e += TILEMAP_COLS * 2) {
        uint8_t *f = e;
        for (uint8_t c = cols; c; c--) {
            *f++ = (uint8_t)TILE_BLANK;
            *f++ = (uint8_t)(TILE_BLANK >> 8);
        }
    }
    ZXN_NEXTREGA(0x52, CODE_MID_PAGE);
}

void video_l2_palette(uint8_t first, const uint8_t *src, uint16_t n)
{
    /* (Layer 2's palette in use: NR 0x43 bit 2, which video_load_screen leaves set as it is,
     * the rest 0; then as it was) */
    uint8_t sel = ZXN_READ_REG(0x43);
    ZXN_NEXTREGA(0x43, sel & 0x04 ? 0x50 | 0x04 : 0x10);
    ZXN_NEXTREGA(0x40, first);
    while (n--) {
        ZXN_NEXTREGA(0x44, src[0]);
        ZXN_NEXTREGA(0x44, src[1]);
        src += 2;
    }
    ZXN_NEXTREGA(0x43, sel);
}

void video_sprite_clip(uint8_t y0, uint8_t y1)
{
    ZXN_NEXTREG(0x1c, 0x02); /* (the sprites' clip index reset) */
    ZXN_NEXTREG(0x19, 0);
    ZXN_NEXTREG(0x19, 159);
    ZXN_NEXTREGA(0x19, y0);
    ZXN_NEXTREGA(0x19, y1);
}

/* The game's clock (music.h): tenths of a tick due, from the half frames counted */
static uint8_t s_halves, s_due;
/* (for measuring, tools/game_load.py) ticks begun late (due already when the last ended), the
 * ticks let go (behind by more than video_frame catches up), the most due at once (tenths) */
uint16_t g_vf_late, g_vf_lost;
uint8_t g_vf_most;
/* (for tools/screen_check.py, which sets g_vf_hold) the game held between two ticks, and the last
 * one's sprites up (g_vf_shown): the screen shows it, whole */
volatile uint8_t g_vf_hold, g_vf_shown;

uint8_t g_vf_frames0, g_vf_behind;
uint16_t g_vf_line0;

/* (video.h) the tick's start, now: again if the frame or the line's high bit changed meanwhile */
static void s_tick_start(void)
{
    uint8_t hi;
    do {
        g_vf_frames0 = g_mus_frames;
        hi = ZXN_READ_REG(0x1e);
        g_vf_line0 = (uint16_t)(hi & 1) << 8 | ZXN_READ_REG(0x1f);
    } while (g_vf_frames0 != g_mus_frames || hi != ZXN_READ_REG(0x1e));
}

int video_frame(void)
{
    if (g_l2_held) /* (its board and texts drawn by now) */
        video_show_screen();
    music_resume(); /* (if the pack's reads stopped it) */
    while (g_vf_hold) {
        if (!g_mus_running)
            s_sprites();
        g_vf_shown = !s_fresh;
    }
    if (!g_mus_running) {
        /* until the raster is past line 240 (below the picture), by the line's low byte; then
         * the sprites */
        while (ZXN_READ_REG(0x1f) == 240)
            ;
        while (ZXN_READ_REG(0x1f) != 240)
            ;
        s_sprites();
        g_vf_behind = 0;
        s_tick_start();
        return 0;
    }
    /* With the music, its interrupt puts up the sprites, and the game's next tick is due
     * every 60th of a second: at once if behind (by up to 4 ticks: more is let go) */
    for (uint8_t first = 1;; first = 0) {
        uint8_t h = g_mus_halves;
        uint8_t d = h - s_halves;
        s_halves = h;
        if (d > 16)
            d = 16;
        s_due += d * g_mus_tenths;
        if (s_due > g_vf_most)
            g_vf_most = s_due;
        if (s_due > 50) {
            g_vf_lost += s_due - 50;
            s_due = 50;
        }
        if (s_due >= 10) {
            g_vf_late += first;
            s_due -= 10;
            g_vf_behind = s_due;
            s_tick_start();
            return 0;
        }
    }
}
