/* The hints' glow (the original's gworld.c SurfaceDrawColor, from players.c GlowBlobs: a blob
 * that would pop with the falling pair, drawn every 3 ticks tinted towards its colour's glow by
 * glowArray's weight, out of 256, up to half): here the blob's tiles in a palette of its own,
 * its colour's pens blended so towards the glow colour.  The tilemap's palettes 7 and 9-13 are
 * free (the charred colours', now drawn by sprites: build_assets.py), six of them, more than the
 * four colours that can glow at once (each player's pair's two); each is given to a colour while
 * it glows, and taken back for another once its colour has not glowed for a while (GlowBlobs
 * calls each 3 ticks; when the pair lands, PlaceBlobs draws the glowing blobs again in their own
 * palettes).
 *
 * On the Next in bank 19 with its data. */
#include "far.h" /* (first: the switchable banks) */

#include <stdint.h>

#include "main.h"
#include "gworld.h"
#include "draw.h"
#include "gameticks.h"
#include "layout.h"
#include "assets.h"
#include "pack.h"
#include "video.h"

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
    s_loaded = 1;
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
