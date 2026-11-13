/* The Next's video (video.h): setting it up and loading the screens, the tiles and the
 * opponent's faces.  Its code is in the switchable bank 23 (meson.build, src/far_call.asm): it
 * maps MMU0-3 as it needs, but not MMU6-7. */
#include "far.h"
#include "video.h"

#include <arch/zxn.h>
#include <intrinsic.h>
#include <stddef.h>
#include <string.h>
#include <z80.h>

#include "assets.h"
#include "layout.h"
#include "music_play.h"
#include "next_mem.h"
#include "pack.h"

void video_null_isr(void); /* (video_next.c) */

/* A palette (or the sprites' patterns) on their way from the pack: in the scratch pages, at their
 * end (a screen's pieces, read to SCRATCH_ADDR, are under 9K), mapped by s_scratch (not in main
 * memory: it has little room) */
#define S_PAL ((uint8_t *)SCRATCH_ADDR + 0x3c00)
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

/* The scratch pages there instead, the same way */
static void s_scratch(void)
{
    s_mmu2 = ZXN_READ_REG(0x52);
    s_mmu3 = ZXN_READ_REG(0x53);
    ZXN_NEXTREGA(0x52, SCRATCH_PAGE);
    ZXN_NEXTREGA(0x53, SCRATCH_PAGE + 1);
}

static void s_unbank5(void)
{
    ZXN_NEXTREGA(0x52, s_mmu2);
    ZXN_NEXTREGA(0x53, s_mmu3);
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
/* Layer 2's two screens (next_mem.h): the one shown (0: L2_BANK, 1: L2_BANK2), which is also
 * which of Layer 2's two palettes is in use (NR 0x43 bit 2).  A level's screen is unpacked into
 * the other with its palette, and both shown at once when it is ready (video_load_screen).  At
 * the start, 1: the loader (tools/nex_stub.asm) shows the loading screen there, in the second
 * palette, and it stays until the first screen is shown. */
uint8_t g_l2; /* (video.h) */
uint8_t g_l2_held; /* (video.h) */
#define L2_PAGE_OF(s) ((s) ? L2_PAGE2 : L2_PAGE)

static void s_palette(uint8_t sel, uint8_t first, const uint8_t *src, uint16_t n)
{
    ZXN_NEXTREGA(0x43, sel | g_l2 << 2); /* (auto-increment on; Layer 2's palette in use kept) */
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
    ZXN_NEXTREG(0x68, 0x90);                         /* the ULA off; the extended keys on their own (keys.h) */

    /* Hardware IM 2, every vector at a do-nothing handler, the interrupts off for now */
    for (uint8_t i = 0; i < 16; i++)
        IM2_TABLE[i] = (uint16_t)video_null_isr;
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
    /* (Layer 2 the loading screen, as the loader left it: the second screen, its palette the
     * second; the first palette black) */
    g_l2 = 1;
    ZXN_NEXTREGA(0x12, L2_BANK2);
    ZXN_NEXTREG(0x43, 0x14);
    ZXN_NEXTREG(0x40, 0);
    for (uint16_t i = 0; i < 512; i++)
        ZXN_NEXTREG(0x44, 0);
    z80_outp(0x123b, 0x02);        /* Layer 2 shown */
}

/* A part of a screen (build_assets.py screen_asset: w columns of h bytes, in compressed pieces of
 * k columns, from the pack's position) into the Layer 2 screen at page base, its top left at x, y.
 * Each piece is read to the scratch pages' start and unpacked after it (under 8K each), then its
 * columns copied, the screen's pages at 0x2000.  (The scratch pages mapped: s_scratch.) */
static void s_part(uint8_t base, uint16_t x, uint8_t y, uint8_t w, uint8_t h, uint8_t k)
{
    uint8_t mmu1 = ZXN_READ_REG(0x51);
    for (uint8_t c = 0; c < w; c += k) {
        pack_read(&s_len, 2);
        pack_read((void *)SCRATCH_ADDR, s_len);
        s_src = SCRATCH_ADDR;
        s_dst = SCRATCH_ADDR + 0x2000;
        s_unpack();
        const uint8_t *src = (const uint8_t *)(SCRATCH_ADDR + 0x2000);
        for (uint8_t i = 0; i < k; i++, x++, src += h) {
            ZXN_NEXTREGA(0x51, base + (x >> 5));
            memcpy((uint8_t *)0x2000 + ((x & 31) << 8) + y, src, h);
        }
    }
    ZXN_NEXTREGA(0x51, mmu1);
}

/* One of the opponent's faces into the Layer 2 screen at page base, at the layout's place (the
 * face's page at 0x0000, Layer 2's at 0x2000, a column at a time; then the game's code back: this
 * runs at 0xc000) */
static void s_face(uint8_t frame, uint8_t base)
{
    uint8_t piece = frame / OPP_PIECE;
    const uint8_t *src = (const uint8_t *)((frame - piece * OPP_PIECE) * (OPPONENT_W * OPPONENT_H));
    uint8_t mmu0 = ZXN_READ_REG(0x50), mmu1 = ZXN_READ_REG(0x51);
    ZXN_NEXTREGA(0x50, OPP_PAGE + piece);
    for (uint8_t x = g_lay.opp_x; x < g_lay.opp_x + OPPONENT_W; x++) {
        ZXN_NEXTREGA(0x51, base + (x >> 5));
        memcpy((uint8_t *)0x2000 + ((x & 31) << 8) + OPPONENT_Y, src, OPPONENT_H);
        src += OPPONENT_H;
    }
    ZXN_NEXTREGA(0x50, mmu0);
    ZXN_NEXTREGA(0x51, mmu1);
}

void video_load_screen(uint32_t asset, uint8_t how)
{
    uint32_t parts[SCREEN_PARTS];
    uint8_t base = L2_PAGE_OF(!g_l2);
    pack_seek(asset);
    s_scratch();
    pack_read(S_PAL, 512);
    if (how & (VIDEO_FACES | VIDEO_DIM))
        pack_read(parts, sizeof(parts));
    if (how & VIDEO_DIM) {
        /* (each colour's components halved: RRRGGGBB, 0000000B - blue's top two bits its
         * halved value, so its low one the second byte) */
        for (uint8_t *c = S_PAL; c != S_PAL + 512; c += 2) {
            uint8_t hi = c[0];
            c[0] = (hi >> 1) & 0x6d;
            c[1] = hi & 1;
        }
    }
    uint8_t mmu1 = ZXN_READ_REG(0x51);
    for (uint8_t i = 0; i < 10; i++) {
        pack_read(&s_len, 2);
        pack_read((void *)SCRATCH_ADDR, s_len);
        ZXN_NEXTREGA(0x51, base + i); /* (MMU1: a page of the screen not shown) */
        s_src = SCRATCH_ADDR;
        s_dst = 0x2000;
        s_unpack();
        ZXN_NEXTREGA(0x51, mmu1);
    }
    if (how & VIDEO_FACES) {
        /* the parts, where the layout has them (build_assets.py screen_asset: the boards', the
         * strips', the next window's; then the faces, the layout's) */
        static const uint8_t places[4][6] = {
            /* the part (and + p, but the next window's), its x in the layout, its y (0: the
             * score's, the layout's), its columns, its rows, its columns to a piece */
            {0, offsetof(Layout, board_x), BOARD0_Y, BOARD_W, BOARD_H, BOARD_PIECE},
            {2, offsetof(Layout, gray_x), GRAY0_Y, 96, 16, STRIP_PIECE},
            {2, offsetof(Layout, score_x), 0, 96, 16, STRIP_PIECE},
            {4, offsetof(Layout, next_x), NEXT0_Y, 24, 48, NEXT_PIECE}};
        const uint8_t *lay = (const uint8_t *)&g_lay;
        for (uint8_t p = 0; p < 2 - g_lay.one; p++)
            for (const uint8_t *t = places[0]; t != places[4]; t += 6) {
                pack_seek(asset + parts[t[0] + (t[0] < 4 ? p : 0)]);
                s_part(base, lay[t[1] + p], t[2] ? t[2] : lay[offsetof(Layout, score_y) + p], t[3], t[4], t[5]);
            }
        pack_seek(asset + parts[5 + g_lay.one]);
        for (uint8_t i = 0; i < OPP_FRAMES / OPP_PIECE; i++) {
            pack_read(&s_len, 2);
            pack_read((void *)SCRATCH_ADDR, s_len);
            ZXN_NEXTREGA(0x51, OPP_PAGE + i); /* (the faces' pages, then as it was) */
            s_src = SCRATCH_ADDR;
            s_dst = 0x2000;
            s_unpack();
            ZXN_NEXTREGA(0x51, mmu1);
        }
        s_face(0, base); /* (the screen shows the first) */
    }
    /* its palette into Layer 2's palette not in use */
    s_palette(g_l2 ? 0x10 : 0x50, 0, S_PAL, 256);
    s_unbank5(); /* (MMU2-3 as they were) */
    if (how & VIDEO_HOLD) {
        g_l2_held = 1;
        ZXN_NEXTREG(0x6b, 0x02); /* (the tiles hidden till then: they are the next screen's) */
    } else
        video_show_screen();
}

void video_l2_palette_next(uint8_t first, const uint8_t *src, uint16_t n)
{
    s_palette(g_l2 ? 0x10 : 0x50, first, src, n);
}

void video_show_screen(void)
{
    /* below the picture, the screen loaded and its palette shown: the interrupts off from line
     * 230 (the music's, at 240 too, would delay it) */
    for (;;) {
        uint8_t l = ZXN_READ_REG(0x1f);
        if (!(ZXN_READ_REG(0x1e) & 1) && l >= 230 && l < 240)
            break;
    }
    intrinsic_di();
    while (ZXN_READ_REG(0x1f) != 240)
        ;
    g_l2 = !g_l2;
    g_l2_held = 0;
    ZXN_NEXTREG(0x6b, 0x82); /* (the tiles shown) */
    ZXN_NEXTREGA(0x12, g_l2 ? L2_BANK2 : L2_BANK);
    /* (and the sprites off, as they are the last screen's until the game's next set: s_sprites
     * puts them on again) */
    ZXN_NEXTREGA(0x15, ZXN_READ_REG(0x15) & ~0x01);
    ZXN_NEXTREGA(0x43, g_l2 << 2);
    if (g_mus_running)
        intrinsic_ei();
}

void video_opponent(uint8_t frame)
{
    s_face(frame, L2_PAGE_OF(g_l2));
}

/* Player p's board's columns (BOARD_W, each BOARD_H bytes from BOARD0_Y) from Layer 2's screen
 * at page from to the one at page to: the source's pages mapped at 0x0000, the destination's at
 * 0x2000 (as s_face) */
static void s_board_copy(uint8_t p, uint8_t from, uint8_t to)
{
    uint8_t mmu0 = ZXN_READ_REG(0x50), mmu1 = ZXN_READ_REG(0x51);
    uint16_t x = g_lay.board_x[p];
    for (uint8_t c = 0; c < BOARD_W; c++, x++) {
        uint16_t at = ((x & 31) << 8) + BOARD0_Y;
        ZXN_NEXTREGA(0x50, from + (x >> 5));
        ZXN_NEXTREGA(0x51, to + (x >> 5));
        memcpy((uint8_t *)0x2000 + at, (const uint8_t *)at, BOARD_H);
    }
    ZXN_NEXTREGA(0x50, mmu0);
    ZXN_NEXTREGA(0x51, mmu1);
}

void video_board(uint8_t p, uint32_t asset)
{
    if (!asset) {
        s_board_copy(p, L2_PAGE_OF(!g_l2), L2_PAGE_OF(g_l2));
        return;
    }
    s_board_copy(p, L2_PAGE_OF(g_l2), L2_PAGE_OF(!g_l2));
    pack_seek(asset);
    s_scratch();
    s_part(L2_PAGE_OF(g_l2), g_lay.board_x[p], BOARD0_Y, BOARD_W, BOARD_H, SELECT_PIECE);
    s_unbank5(); /* (MMU2-3 as they were) */
}

void video_load_tiles(void)
{
    pack_seek(ASSET_TILES);
    s_bank5();
    pack_read((void *)(TILE_PATTERNS + 32 * TILE_BLOB), TILES_SIZE);
    s_unbank5();
    s_scratch();
    pack_read(S_PAL, 512);
    s_palette(0x30, 0, S_PAL, 256); /* (the tilemap's first palette) */
    s_palette(0x20, 0, S_PAL, 256); /* (the sprites' first palette: the same) */
    z80_outp(0x303b, 0);           /* the sprite patterns, from the first (through the scratch, */
    for (uint16_t at = 0; at < SPRITES_SIZE; at += 0x2000) { /* 8K at a time) */
        uint16_t k = SPRITES_SIZE - at < 0x2000 ? SPRITES_SIZE - at : 0x2000;
        pack_read((void *)SCRATCH_ADDR, k);
        const uint8_t *p = (const uint8_t *)SCRATCH_ADDR;
        for (uint16_t i = 0; i < k; i++)
            z80_outp(0x5b, *p++);
    }
    s_unbank5();
}

/* (video.h; in this bank, as main memory is full) */
void video_sprite_colour(uint8_t index, uint8_t r, uint8_t g, uint8_t b)
{
    /* (NR 0x43: the sprites' first palette to write, the palettes in use kept) */
    uint8_t sel = ZXN_READ_REG(0x43);
    ZXN_NEXTREGA(0x43, (sel & 0x0f) | 0x20);
    ZXN_NEXTREGA(0x40, index);
    ZXN_NEXTREGA(0x44, (r & 0xe0) | ((g >> 3) & 0x1c) | (b >> 6));
    ZXN_NEXTREGA(0x44, (b >> 5) & 1);
    ZXN_NEXTREGA(0x43, sel);
}

/* (video.h; in this bank, as main memory is full) */
void video_tile_palette(uint8_t pal, const uint8_t *src)
{
    uint8_t sel = ZXN_READ_REG(0x43);
    s_palette(0x30, pal << 4, src, 16);
    ZXN_NEXTREGA(0x43, sel);
}

/* (video.h; in this bank, as main memory is full) */
void video_sprite_palette(uint8_t first, const uint8_t *src, uint16_t n)
{
    uint8_t sel = ZXN_READ_REG(0x43);
    s_palette(0x20, first, src, n);
    ZXN_NEXTREGA(0x43, sel);
}
