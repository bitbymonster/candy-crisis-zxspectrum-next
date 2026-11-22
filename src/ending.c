/* The end of the game (port.h PortTotalVictory; the original's level.c RegisteredVictory, after
 * TotalVictory's high score): its 7 pictures, each scrolled through the screen while its message
 * and its credits' bubble fade in, and the bubble out, over song 14 (tools/build_assets.py
 * ending_picture, ending_overlay).
 *
 * As the original: each picture scrolled 250 steps of 4 ticks (up or down, by s_dir), faded in
 * and out; its message fading in from step 20 (here all of it at once, not a letter at a time),
 * its bubble from step 10, out from 210 (here by its palette, in 3-bit steps); a key skips to the
 * next picture (the original's mouse button); BREAK, the port's, leaves.  The pictures are
 * halved: 365 rows, of which 256 are shown (the original's 480 and 16 lines of it above and
 * below), scrolled through their last 109 (the original scrolls 250 of 730).
 *
 * Its data, read from the pack before the song starts (the pack's reads stop the music), kept
 * above the largest song's pages (ENDING_PAGE); each picture unpacked into the pages after them,
 * by rows, and copied a row at a time into Layer 2 as it scrolls (NR 0x17, Layer 2's rows a ring
 * of 256).  The overlay is the tilemap (the game's tiles put back after), mixed with Layer 2
 * (NR 0x15's layers 111: Layer 2 + the tilemap - 5, each 3-bit component), so that a pen above 5
 * lightens the picture and below darkens it: the bubble, its text, the message and its shadow are
 * a pen each, of tile palettes 0 (the bubble's) and 1 (the message's).
 *
 * On the Next in bank 3: the far pages it reads mapped at 0x0000-0x3fff (MMU0-1) and the pages it
 * writes at 0x4000 (MMU2), each only while it uses them (the code there, banks 20 and 21, is not
 * called meanwhile; the music's interrupt keeps MMU0-3 as it finds them). */
#include "far.h" /* (first: the switchable banks) */

#include <stdint.h>
#include <string.h>

#include "main.h"
#include "music.h"
#include "game.h"
#include "gameticks.h"
#include "assets.h"
#include "keys.h"
#include "menu.h"
#include "pack.h"
#include "video.h"
#ifdef __Z88DK_ZXNEXT__
#include <arch/zxn.h>
#include "next_mem.h"
#define FAR0 ((uint32_t)ENDING_PAGE << 13)
#define L2_PAGE_OF(s) ((s) ? L2_PAGE2 : L2_PAGE)
#else
#include "lzsa2.h"
#define FAR0 0UL
static uint8_t s_far[600000UL]; /* (the host's far memory: the pictures, the picture unpacked) */
#endif

#define STEPS 250        /* (a picture's, 4 ticks each) */
#define SHOWN 256        /* (its rows on the screen) */
#define SCROLL (ENDING_ROWS - SHOWN)
#define FADE 16          /* (frames: a fade in or out) */
#define PIECES ((ENDING_ROWS * 320UL + 8191) / 8192)

static const uint32_t s_asset[ENDING_PICTURES] = ENDING_ASSETS;
static const uint16_t s_size[ENDING_PICTURES][2] = ENDING_SIZES;
static const int8_t s_dir[ENDING_PICTURES] = {1, -1, 1, -1, 1, -1, -1}; /* (the original's scrollDir) */

static uint32_t s_at[ENDING_PICTURES]; /* (each picture's data in far memory; its overlay's after) */
static uint32_t s_buf;                 /* (the picture unpacked: its rows) */
static uint8_t s_last;                 /* (a key down at the last tick) */

/* ---- far memory ---- */

#ifdef __Z88DK_ZXNEXT__
static uint8_t s_mmu[3];

static void s_keep(void)
{
    s_mmu[0] = ZXN_READ_REG(0x50);
    s_mmu[1] = ZXN_READ_REG(0x51);
    s_mmu[2] = ZXN_READ_REG(0x52);
}

static void s_back(void)
{
    ZXN_NEXTREGA(0x50, s_mmu[0]);
    ZXN_NEXTREGA(0x51, s_mmu[1]);
    ZXN_NEXTREGA(0x52, s_mmu[2]);
}

/* lin's page and the next at 0x0000: lin there (good for 8K) */
static const uint8_t *s_far01(uint32_t lin)
{
    ZXN_NEXTREGA(0x50, (uint8_t)(lin >> 13));
    ZXN_NEXTREGA(0x51, (uint8_t)(lin >> 13) + 1);
    return (const uint8_t *)((uint16_t)lin & 0x1fff);
}

static uint8_t *s_unpack_src, *s_unpack_dst;

/* LZSA2 from s_unpack_src to s_unpack_dst (unlzsa2.asm) */
static void s_unpack(void) __naked
{
    __asm
        EXTERN unlzsa2
        ld hl, (_s_unpack_src)
        ld de, (_s_unpack_dst)
        jp unlzsa2
    __endasm;
}
#else
#define s_keep()
#define s_back()
#define s_far01(lin) ((const uint8_t *)s_far + (lin))
#endif

/* n bytes of the pack's asset into far memory at lin: the next free */
static uint32_t s_load(uint32_t lin, uint32_t asset, uint16_t n)
{
    pack_seek(asset);
    while (n) {
#ifdef __Z88DK_ZXNEXT__
        uint16_t k = 0x2000 - ((uint16_t)lin & 0x1fff);
        if (k > n)
            k = n;
        s_keep();
        ZXN_NEXTREGA(0x52, (uint8_t)(lin >> 13));
        pack_read((void *)(0x4000 + ((uint16_t)lin & 0x1fff)), k);
        s_back();
#else
        uint16_t k = n;
        pack_read(s_far + lin, k);
#endif
        lin += k;
        n -= k;
    }
    return lin;
}

/* ---- the picture ---- */

/* picture n's rows into s_buf */
static void s_unpack_picture(uint8_t n)
{
    uint32_t lin = s_at[n] + 512;
    for (uint8_t k = 0; k < PIECES; k++) {
        s_keep();
        const uint8_t *p = s_far01(lin);
        uint16_t len = p[0] | p[1] << 8;
#ifdef __Z88DK_ZXNEXT__
        ZXN_NEXTREGA(0x52, (uint8_t)(s_buf >> 13) + k);
        s_unpack_src = (uint8_t *)p + 2;
        s_unpack_dst = (uint8_t *)0x4000;
        s_unpack();
#else
        lzsa2_unpack(p + 2, s_far + s_buf + (uint32_t)k * 8192);
#endif
        s_back();
        lin += 2 + len;
    }
}

/* the picture's row r into Layer 2's row r & 255 */
static void s_row(uint16_t r)
{
    s_keep();
    const uint8_t *p = s_far01(s_buf + (uint32_t)r * 320);
#ifdef __Z88DK_ZXNEXT__
    for (uint8_t g = 0; g < 10; g++) {
        ZXN_NEXTREGA(0x52, L2_PAGE_OF(g_l2) + g);
        uint8_t *d = (uint8_t *)0x4000 + (uint8_t)r;
        for (uint8_t c = 32; c; c--, d += 256)
            *d = *p++;
    }
#else
    uint8_t *l2 = video_l2_pixels() + (uint8_t)r;
    for (uint16_t x = 0; x < 320; x++, l2 += 256)
        *l2 = *p++;
#endif
    s_back();
}

static void s_scroll(uint16_t top)
{
#ifdef __Z88DK_ZXNEXT__
    ZXN_NEXTREGA(0x17, (uint8_t)top);
#else
    video_l2_scroll((uint8_t)top);
#endif
}

/* a 3-bit component scaled by f of FADE */
#define S_FADE(c) ((uint8_t)(((c) * f + FADE / 2) / FADE))

/* picture n's palette, its colours at f of FADE, into the shown Layer 2 palette */
static void s_palette(uint8_t n, uint8_t f)
{
#ifndef __Z88DK_ZXNEXT__
    static uint8_t out[512];
#endif
    s_keep();
    const uint8_t *p = s_far01(s_at[n]);
#ifdef __Z88DK_ZXNEXT__
    ZXN_NEXTREGA(0x43, (g_l2 ? 0x50 : 0x10) | g_l2 << 2); /* (the palette shown, auto-increment) */
    ZXN_NEXTREG(0x40, 0);
#endif
    for (uint16_t i = 0; i < 512; i += 2) {
        uint8_t hi = p[i], lo = p[i + 1];
        uint8_t r = S_FADE(hi >> 5), g = S_FADE((hi >> 2) & 7), b = S_FADE((hi & 3) << 1 | (lo & 1));
        hi = (uint8_t)(r << 5 | g << 2 | b >> 1);
        lo = b & 1;
#ifdef __Z88DK_ZXNEXT__
        ZXN_NEXTREGA(0x44, hi);
        ZXN_NEXTREGA(0x44, lo);
#else
        out[i] = hi;
        out[i + 1] = lo;
#endif
    }
    s_back();
#ifndef __Z88DK_ZXNEXT__
    video_l2_palette(0, out, 256);
#endif
}

/* ---- the overlay ---- */

/* tile palette pal's pens 1 and 2 grey levels a and b (0-7; 5 leaves the picture as it is) */
static void s_pens(uint8_t pal, uint8_t a, uint8_t b)
{
    uint8_t out[6];
    out[0] = 0;
    out[1] = 0;
    out[2] = (uint8_t)(a << 5 | a << 2 | a >> 1);
    out[3] = a & 1;
    out[4] = (uint8_t)(b << 5 | b << 2 | b >> 1);
    out[5] = b & 1;
#ifdef __Z88DK_ZXNEXT__
    ZXN_NEXTREGA(0x43, 0x30 | g_l2 << 2); /* (the tilemap's first palette; Layer 2's in use kept) */
    ZXN_NEXTREGA(0x40, pal << 4);
    for (uint8_t i = 0; i < 6; i++)
        ZXN_NEXTREGA(0x44, out[i]);
#else
    static uint8_t full[32];
    memcpy(full, out, 6);
    video_tile_palette(pal, full);
#endif
}

/* the bubble's (w) and the message's (m) weights, 0-31, as the original's: the bubble white
 * at up to half, its text black; the message white, its shadow black */
static void s_overlay_pens(uint8_t w, uint8_t m)
{
    s_pens(0, (uint8_t)(5 + (2 * w + 15) / 31), (uint8_t)(5 - (5 * w + 15) / 31));
    s_pens(1, (uint8_t)(5 + (2 * m + 15) / 31), (uint8_t)(5 - (5 * m + 15) / 31));
}

/* picture n's overlay: its tiles, and the tilemap */
static void s_overlay(uint8_t n)
{
    uint32_t lin = s_at[n] + s_size[n][0];
    s_keep();
    const uint8_t *p = s_far01(lin);
    uint16_t tiles = p[0] | p[1] << 8;
#ifdef __Z88DK_ZXNEXT__
    uint8_t mmu3 = ZXN_READ_REG(0x53);
    ZXN_NEXTREG(0x52, 10); /* (bank 5: the tile patterns) */
    ZXN_NEXTREG(0x53, 11);
    memcpy((uint8_t *)TILE_PATTERNS + 32 * ENDING_TILE0, p + 2, tiles * 32);
    ZXN_NEXTREGA(0x53, mmu3);
#else
    video_tile_patterns(ENDING_TILE0, p + 2, tiles);
#endif
    s_back();
    lin += 2 + (uint32_t)tiles * 32;
    video_clear(0, 0, TILEMAP_COLS, TILEMAP_ROWS);
    for (;;) {
        uint8_t col, row, cols, rows, pal;
        s_keep();
        p = s_far01(lin);
        col = p[0];
        if (col == 0xff) {
            s_back();
            break;
        }
        row = p[1];
        cols = p[2];
        rows = p[3];
        pal = p[4];
        s_back();
        lin += 5;
        for (uint8_t r = 0; r < rows; r++)
            for (uint8_t c = 0; c < cols; c++, lin += 2) {
                uint16_t t;
                s_keep();
                p = s_far01(lin);
                t = p[0] | p[1] << 8;
                s_back();
                if (t)
                    video_tile(col + c, row + r, ENDING_TILE0 - 1 + t, pal);
            }
    }
}

/* ---- the sequence ---- */

/* a tick: 1 if the window was closed, 2 for BREAK, 3 for a key (pressed, not held), else 0 */
static uint8_t s_tick(void)
{
    uint8_t any;
    if (video_frame())
        return 1;
    g_ticks++;
    g_port_seed++; /* (as the game's own ticks: main.c) */
    input_read();
    if (key_down(KEY_BREAK))
        return 2;
    any = input_menu() || keys_any() != KEY_NONE;
    if (any && !s_last) {
        s_last = any;
        return 3;
    }
    s_last = any;
    return 0;
}

/* picture n: 1 to end the sequence */
static uint8_t s_picture(uint8_t n)
{
    int8_t dir = s_dir[n];
    uint16_t top = dir > 0 ? 0 : SCROLL, step, r;
    uint8_t f, t, w = 0, m = 0, k;
    s_palette(n, 0);
    s_overlay_pens(0, 0);
    s_unpack_picture(n);
    for (r = top; r < top + SHOWN; r++)
        s_row(r);
    s_scroll(top);
    s_overlay(n);
    for (f = 1; f <= FADE; f++) {
        s_palette(n, f);
        if ((k = s_tick()) == 1 || k == 2)
            return 1;
    }
    for (step = 0; step < STEPS; step++) {
        uint16_t want = (uint16_t)(step * (uint16_t)SCROLL / (STEPS - 1));
        if (dir < 0)
            want = SCROLL - want;
        while (top != want) {
            if (dir > 0) {
                top++;
                s_row(top + SHOWN - 1);
            } else {
                top--;
                s_row(top);
            }
            s_scroll(top);
        }
        /* (the original's weights: the message's from step 20, the bubble's from 10, out from 210) */
        k = step >= 20 ? (uint8_t)(step - 20) : 0;
        m = k > 31 ? 31 : k;
        k = step <= 210 ? (step >= 10 ? (uint8_t)(step - 10) : 0) : (step <= 241 ? (uint8_t)(241 - step) : 0);
        w = k > 31 ? 31 : k;
        s_overlay_pens(w, m);
        for (t = 0; t < 4; t++) {
            k = s_tick();
            if (k == 1 || k == 2)
                return 1;
            if (k == 3)
                step = STEPS;
        }
    }
    for (f = FADE; f--;) {
        s_palette(n, f);
        s_overlay_pens((uint8_t)(w * f / FADE), (uint8_t)(m * f / FADE));
        if ((k = s_tick()) == 1 || k == 2)
            return 1;
    }
    return 0;
}

void PortTotalVictory(void)
{
    uint32_t lin = FAR0;
    uint8_t n;
    if (!g_pack_full) { /* (the demo: the pictures and their song are in candy.dat) */
        PortDemoEnd();
        return;
    }
    video_sprites_begin();
    video_sprites_end(0);
    video_clear(0, 0, TILEMAP_COLS, TILEMAP_ROWS);
    /* the song, then the pictures above it, then the song started (the pack's reads stop it) */
    ChooseMusic(-1);
    PreloadMusic(14);
    for (n = 0; n < ENDING_PICTURES; n++) {
        s_at[n] = lin;
        lin = s_load(lin, s_asset[n], s_size[n][0]);
        lin = s_load(lin, s_asset[n] + s_size[n][0], s_size[n][1]);
    }
    s_buf = (lin + 0x1fff) & ~0x1fffUL;
#ifdef __Z88DK_ZXNEXT__
    uint8_t nr15 = ZXN_READ_REG(0x15), nr68 = ZXN_READ_REG(0x68);
    if (s_buf + PIECES * 8192UL > (uint32_t)SFX_PAGE << 13)
        return; /* (no room: not on a 2MB Next) */
    ZXN_NEXTREGA(0x15, (nr15 & 0xe3) | 0x1c); /* (layers 111: Layer 2 + the tilemap - 5) */
    ZXN_NEXTREGA(0x68, nr68 | 0x60);          /* (the tilemap the colour mixed, not the ULA) */
#else
    video_mix(1);
#endif
    ChooseMusic(14);
    s_last = 1; /* (a key down from the game waits to be let go) */
    for (n = 0; n < ENDING_PICTURES; n++)
        if (s_picture(n))
            break;
    /* the game's as it was: the layers, the scroll, the tiles and their palettes */
#ifdef __Z88DK_ZXNEXT__
    ZXN_NEXTREGA(0x15, nr15);
    ZXN_NEXTREGA(0x68, nr68);
#else
    video_mix(0);
#endif
    s_scroll(0);
    video_clear(0, 0, TILEMAP_COLS, TILEMAP_ROWS);
    video_load_tiles();
    ChooseMusic(-1);
}
