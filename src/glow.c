/* The hints' glow and the bomb's blast.
 *
 * The hints' glow (the original's gworld.c SurfaceDrawColor, from players.c GlowBlobs: a blob
 * that would pop with the falling pair, drawn every 3 ticks tinted towards its colour's glow by
 * glowArray's weight, out of 256, up to half): here the blob's tiles in a palette of its own,
 * its colour's pens blended so towards the glow colour.  The tilemap's palettes 7 and 9-13 are
 * free (the charred colours', now drawn by sprites: build_assets.py), six of them, more than the
 * four colours that can glow at once (each player's pair's two); each is given to a colour while
 * it glows, and taken back for another once its colour has not glowed for a while (GlowBlobs
 * calls each 3 ticks; when the pair lands, PlaceBlobs draws the glowing blobs again in their own
 * palettes).
 *
 * The bomb's blast (the original's blitter.c SurfaceBlitAlpha, from zap.c: a frame of PICT_205
 * each tick, through its mask, on the board's sprite surface): its frame's four sprite patterns
 * (build_assets.py blast_asset) copied into SPR_BLAST's four, and shown by draw.c DrawSprites
 * at twice the size, in front of the board's other sprites.  Both players' blasts at once share
 * the patterns: the later frame shows in both.  The frames are kept in BLAST_PAGE (on the host,
 * an array), loaded with the glow's colours.
 *
 * On the Next in bank 19 with its data. */
#include "far.h" /* (first: the switchable banks) */
/* (only this bank calls these: tools/far_stubs.py, no stubs - far_local: video_sprite_patterns */

#include <stdint.h>
#include <string.h>

#include "main.h"
#include "gworld.h"
#include "draw.h"
#include "gameticks.h"
#include "layout.h"
#include "assets.h"
#include "pack.h"
#include "video.h"
#ifdef __Z88DK_ZXNEXT__
#include <arch/zxn.h>
#include "next_mem.h"
#include <intrinsic.h>
#include <z80.h>
#include "music_play.h"
#define S_BLAST ((const uint8_t *)0x2000) /* (BLAST_PAGE, at MMU1 while it is read) */

/* (video.h; here, as only this uses it) */
void video_sprite_patterns(uint8_t first, const uint8_t *src, uint8_t n)
{
    /* (the interrupts off: the music's puts the sprites up through the same port, 0x303b) */
    intrinsic_di();
    z80_outp(0x303b, first >> 1);
    for (uint16_t k = (uint16_t)n << 7; k; k--)
        z80_outp(0x5b, *src++);
    if (g_mus_running)
        intrinsic_ei();
}
#else
static uint8_t s_blast[BLAST_SIZE];
#define S_BLAST s_blast
#endif

#define SLOTS 6
#define STALE 9 /* (ticks: a palette not used for longer is free again) */
static const uint8_t s_slot_pal[SLOTS] = {7, 9, 10, 11, 12, 13};

static uint8_t s_pens[kBlobTypes][32]; /* (each colour's own palette, the tiles': from the pack) */
static uint8_t s_loaded;
static uint8_t s_colour[SLOTS], s_weight[SLOTS]; /* (each palette's colour, 0 none; its weight) */
static MTicks s_used[SLOTS];

void GlowInit(void)
{
    if (s_loaded)
        return;
    pack_seek(ASSET_PALETTES);
    pack_read(s_pens, sizeof(s_pens));
    pack_seek(ASSET_BLAST);
#ifdef __Z88DK_ZXNEXT__
    {
        static uint8_t buf[512];
        uint8_t mmu1 = ZXN_READ_REG(0x51);
        for (uint16_t at = 0; at < BLAST_SIZE; at += sizeof(buf)) {
            pack_read(buf, sizeof(buf));
            ZXN_NEXTREG(0x51, BLAST_PAGE);
            memcpy((uint8_t *)S_BLAST + at, buf, sizeof(buf));
            ZXN_NEXTREGA(0x51, mmu1);
        }
    }
#else
    pack_read(s_blast, BLAST_SIZE);
#endif
    s_loaded = 1;
}

void SurfaceBlitAlpha(SDL_Surface *back, SDL_Surface *source, SDL_Surface *alpha, SDL_Surface *dest,
                      const MRect *backRect, const MRect *sourceRect, const MRect *alphaRect, const MRect *destRect)
{
    uint8_t p, f = (uint8_t)(sourceRect->top / kBlastHeight);
    (void)back; (void)source; (void)alpha; (void)backRect; (void)alphaRect;
    if (dest == playerSpriteSurface[0])
        p = 0;
    else if (dest == playerSpriteSurface[1])
        p = 1;
    else
        return;
    if (f >= BLAST_FRAMES)
        return;
#ifdef __Z88DK_ZXNEXT__
    uint8_t mmu1 = ZXN_READ_REG(0x51);
    ZXN_NEXTREG(0x51, BLAST_PAGE);
#endif
    video_sprite_patterns(SPR_BLAST, S_BLAST + f * 512, 4);
#ifdef __Z88DK_ZXNEXT__
    ZXN_NEXTREGA(0x51, mmu1);
#endif
    /* (the 48x48 at two thirds, in the middle of the 64x64 the sprites cover) */
    draw_blast_x[p] = g_lay.board_x[p] + destRect->left * 2 / 3 - 8;
    draw_blast_y[p] = BOARD0_Y + (destRect->top - kBlobVertSize) * 2 / 3 - 8;
    draw_blast_on[p] = 1;
}

/* a 3-bit component blended towards an 8-bit one by w of 256 */
static uint8_t s_mix(uint8_t c, uint8_t to, uint16_t w)
{
    uint16_t v = ((uint16_t)c * 255 / 7 * (256 - w) + (uint16_t)to * w) >> 8;
    return (uint8_t)((v * 7 + 127) / 255);
}

void SurfaceDrawColor(const MRect *myRect, int blob, int state, int r, int g, int b, int w)
{
    uint8_t p, i, slot = SLOTS, oldest = 0;
    MTicks now = GameTickCount();
    if (blob < kFirstBlob || blob > kLastBlob)
        return;
    if (g_drawSurface == playerSurface[0])
        p = 0;
    else if (g_drawSurface == playerSurface[1])
        p = 1;
    else
        return;
    if (myRect->top < kBlobVertSize) /* (the grid's row 0, above the board) */
        return;
    /* the colour's palette, or a free one (or the longest unused) */
    for (i = 0; i < SLOTS; i++) {
        if (s_colour[i] == blob) {
            slot = i;
            break;
        }
        if (now - s_used[i] > now - s_used[oldest])
            oldest = i;
    }
    if (slot == SLOTS) {
        if (s_colour[oldest] && now - s_used[oldest] < STALE)
            return; /* (all glowing: not this one) */
        slot = oldest;
        s_colour[slot] = (uint8_t)blob;
        s_weight[slot] = 0xff; /* (not yet written) */
    }
    s_used[slot] = now;
    if (s_weight[slot] != (uint8_t)w) {
        uint8_t out[32];
        const uint8_t *src = s_pens[blob - kFirstBlob];
        s_weight[slot] = (uint8_t)w;
        out[0] = src[0];
        out[1] = src[1];
        for (i = 2; i < 32; i += 2) {
            uint8_t hi = src[i], lo = src[i + 1];
            uint8_t cr = s_mix(hi >> 5, (uint8_t)r, (uint16_t)w);
            uint8_t cg = s_mix((hi >> 2) & 7, (uint8_t)g, (uint16_t)w);
            uint8_t cb = s_mix((uint8_t)((hi & 3) << 1 | (lo & 1)), (uint8_t)b, (uint16_t)w);
            out[i] = (uint8_t)(cr << 5 | cg << 2 | cb >> 1);
            out[i + 1] = cb & 1;
        }
        video_tile_palette(s_slot_pal[slot], out);
    }
    /* the blob's four tiles (players.c GlowBlobs has just drawn them) in that palette */
    video_tile4((uint8_t)((g_lay.board_x[p] + myRect->left * 2 / 3) >> 3),
                (uint8_t)((BOARD0_Y + (myRect->top - kBlobVertSize) * 2 / 3 - TILE_Y0) >> 3),
                TILE_BLOB + state * 4, s_slot_pal[slot]);
}
