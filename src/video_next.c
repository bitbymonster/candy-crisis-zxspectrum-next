/* The Next's video (video.h), on the hardware; the memory it uses is in next_mem.h. */
#include "video.h"

#include <arch/zxn.h>
#include <intrinsic.h>
#include <string.h>
#include <z80.h>

#include "assets.h"
#include "next_mem.h"
#include "pack.h"

static uint8_t s_pal[512]; /* a palette on its way from the pack */
static uint8_t s_attr[SPRITES_MAX * 5]; /* the next frame's sprites (their attributes) */
static uint8_t s_shown, s_next;          /* the sprites shown, and given for the next frame */
static uint16_t s_len;
static uint16_t s_src, s_dst;

/* Bank 5 (the tilemap and its patterns) mapped at 0x4000-0x7fff, and what was there put back:
 * game code is there while it runs (next_mem.h) */
static uint8_t s_mmu2, s_mmu3;

static void s_bank5(void)
{
    s_mmu2 = ZXN_READ_REG(0x52);
    s_mmu3 = ZXN_READ_REG(0x53);
    ZXN_NEXTREG(0x52, 10);
    ZXN_NEXTREG(0x53, 11);
}

static void s_unbank5(void)
{
    ZXN_NEXTREGA(0x52, s_mmu2);
    ZXN_NEXTREGA(0x53, s_mmu3);
}

static void s_null_isr(void) __naked
{
    __asm
        ei
        reti
    __endasm;
}

/* LZSA2 from s_src to s_dst (unlzsa2.asm) */
static void s_unpack(void) __naked
{
    __asm
        EXTERN unlzsa2
        ld hl, (_s_src)
        ld de, (_s_dst)
        jp unlzsa2
    __endasm;
}

/* n 9-bit colours (2 bytes each, as NR 0x44 takes them) into the palette chosen by sel (NR
 * 0x43), from index first */
static void s_palette(uint8_t sel, uint8_t first, const uint8_t *src, uint16_t n)
{
    ZXN_NEXTREGA(0x43, sel); /* (auto-increment on) */
    ZXN_NEXTREGA(0x40, first);
    while (n--) {
        ZXN_NEXTREGA(0x44, src[0]);
        ZXN_NEXTREGA(0x44, src[1]);
        src += 2;
    }
}

void video_init(void)
{
    intrinsic_di();
    /* The loader can hand over with DivMMC paged over the bottom 16K: paged out (port 0xE3),
     * its automapping off (NR 0x0A bit 4) but for the pack's calls (pack_next.c) */
    z80_outp(0xe3, 0);
    ZXN_NEXTREGA(0x0a, ZXN_READ_REG(0x0a) & ~0x10);
    ZXN_NEXTREG(0x07, 0x03);                         /* 28MHz */
    ZXN_NEXTREGA(0x08, ZXN_READ_REG(0x08) | 0x40);   /* no memory contention */
    ZXN_NEXTREG(0x68, 0x80);                         /* the ULA off */

    /* Hardware IM 2, every vector at a do-nothing handler, the interrupts off for now */
    for (uint8_t i = 0; i < 16; i++)
        IM2_TABLE[i] = (uint16_t)s_null_isr;
    ZXN_NEXTREG(0xc0, 0xe1); /* (vectors at 0xE0 + 2 x the source) */
    __asm
        ld a, 0xbf          ; (next_mem.h IM2_I)
        ld i, a
        im 2
    __endasm;

    /* The tilemap: 40x32 with attributes, 512 tiles, in bank 5; scrolled so that tile row r
     * is at line 8r + TILE_Y0 */
    s_bank5();
    memset((void *)TILEMAP_ADDR, 0, TILEMAP_COLS * TILEMAP_ROWS * 2);
    memset((void *)TILE_PATTERNS, 0, 32); /* (tile 0: blank) */
    s_unbank5();
    ZXN_NEXTREGA(0x6e, (TILEMAP_ADDR - 0x4000) >> 8);
    ZXN_NEXTREGA(0x6f, (TILE_PATTERNS - 0x4000) >> 8);
    ZXN_NEXTREG(0x6b, 0x82);       /* on, 40x32, attributes, 512 tiles */
    ZXN_NEXTREG(0x6c, 0);
    ZXN_NEXTREG(0x4c, 0);          /* pen 0 transparent */
    ZXN_NEXTREG(0x2f, 0);
    ZXN_NEXTREG(0x30, 0);
    ZXN_NEXTREGA(0x31, (256 - TILE_Y0) & 0xff);
    ZXN_NEXTREG(0x1c, 0x0f);       /* (the clip windows' indices reset) */
    ZXN_NEXTREG(0x1b, 0);
    ZXN_NEXTREG(0x1b, 159);
    ZXN_NEXTREG(0x1b, 0);
    ZXN_NEXTREG(0x1b, 255);

    /* Layer 2: 320x256, unscrolled, unclipped, behind the tilemap (and the sprites in front:
     * S-U-L); its palette black until a screen is loaded */
    ZXN_NEXTREGA(0x12, L2_BANK);
    ZXN_NEXTREG(0x70, 0x10);
    ZXN_NEXTREG(0x16, 0);
    ZXN_NEXTREG(0x71, 0);
    ZXN_NEXTREG(0x17, 0);
    ZXN_NEXTREG(0x18, 0);
    ZXN_NEXTREG(0x18, 159);
    ZXN_NEXTREG(0x18, 0);
    ZXN_NEXTREG(0x18, 255);
    ZXN_NEXTREG(0x14, 0xe3);       /* the transparent colour */
    ZXN_NEXTREG(0x4a, 0);          /* black behind */
    /* Sprites over the border (the 320x256 area), clipped to the boards' rows (in that mode the
     * clip window's x is in 2-pixel units) */
    ZXN_NEXTREG(0x15, 0x2b);       /* sprites visible, over the border, clipped there; S-U-L */
    ZXN_NEXTREG(0x19, 0);
    ZXN_NEXTREG(0x19, 159);
    ZXN_NEXTREGA(0x19, BOARD0_Y);
    ZXN_NEXTREGA(0x19, BOARD0_Y + 191);
    ZXN_NEXTREG(0x4b, 0);          /* sprite pen 0 transparent */
    for (uint8_t i = 0; i < SPRITES_MAX; i++) {
        z80_outp(0x303b, i);       /* (all hidden) */
        z80_outp(0x57, 0);
        z80_outp(0x57, 0);
        z80_outp(0x57, 0);
        z80_outp(0x57, 0);
    }
    memset(s_pal, 0, sizeof(s_pal));
    s_palette(0x10, 0, s_pal, 256);
    z80_outp(0x123b, 0x02);        /* Layer 2 shown */
}

void video_load_screen(uint32_t asset)
{
    pack_seek(asset);
    pack_read(s_pal, 512);
    s_mmu2 = ZXN_READ_REG(0x52);
    s_mmu3 = ZXN_READ_REG(0x53);
    ZXN_NEXTREGA(0x52, SCRATCH_PAGE);
    ZXN_NEXTREGA(0x53, SCRATCH_PAGE + 1);
    uint8_t mmu1 = ZXN_READ_REG(0x51);
    for (uint8_t i = 0; i < 10; i++) {
        pack_read(&s_len, 2);
        pack_read((void *)SCRATCH_ADDR, s_len);
        ZXN_NEXTREGA(0x51, L2_PAGE + i); /* (MMU1: one 8K page of Layer 2, then as it was) */
        s_src = SCRATCH_ADDR;
        s_dst = 0x2000;
        s_unpack();
        ZXN_NEXTREGA(0x51, mmu1);
    }
    s_unbank5(); /* (MMU2-3 as they were) */
    s_palette(0x10, 0, s_pal, 256);
}

void video_load_tiles(void)
{
    pack_seek(ASSET_TILES);
    s_bank5();
    pack_read((void *)(TILE_PATTERNS + 32 * TILE_BLOB), TILES_SIZE);
    s_unbank5();
    pack_read(s_pal, 512);
    s_palette(0x30, 0, s_pal, 256); /* (the tilemap's first palette) */
    s_palette(0x20, 0, s_pal, 256); /* (the sprites' first palette: the same) */
    z80_outp(0x303b, 0);           /* the sprite patterns, from the first */
    for (uint16_t left = SPRITES_SIZE; left; ) {
        uint16_t n = left > sizeof(s_pal) ? sizeof(s_pal) : left;
        pack_read(s_pal, n);
        for (uint16_t i = 0; i < n; i++)
            z80_outp(0x5b, s_pal[i]);
        left -= n;
    }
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
    s_bank5();
    e[0] = (uint8_t)tile;
    e[1] = (uint8_t)(pal << 4 | tile >> 8);
    s_unbank5();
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
    for (uint16_t i = 0; i < (uint16_t)s_next * 5; i++)
        z80_outp(0x57, s_attr[i]);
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
