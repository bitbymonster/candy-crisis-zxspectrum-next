/* The Next's video (video.h), on the hardware: what is used each frame, in main memory (the
 * rest, setting up and loading, is in video_load_next.c); the memory it uses is in next_mem.h. */
#include "video.h"

#include <arch/zxn.h>
#include <intrinsic.h>
#include <string.h>
#include <z80.h>

#include "assets.h"
#include "next_mem.h"
#include "pack.h"

static uint8_t s_attr[SPRITES_MAX * 5]; /* the next frame's sprites (their attributes) */
static uint8_t s_shown, s_next;          /* the sprites shown, and given for the next frame */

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
    a[4] = 0x80 | (uint8_t)((pattern & 1) << 6) | ((y >> 8) & 1); /* (4 bits a pixel) */
}

void video_sprites_end(uint8_t n)
{
    s_next = n;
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

int video_frame(void)
{
    /* until the raster is past line 240 (below the picture), by the line's low byte */
    while (ZXN_READ_REG(0x1f) == 240)
        ;
    while (ZXN_READ_REG(0x1f) != 240)
        ;
    /* then the sprites given (and those shown before and not now, hidden) */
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
    return 0;
}
