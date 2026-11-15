/* The hints' glow, the bomb's blast and the opponent's glows.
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
 * The opponent's glows and panic (the original's opponent.c UpdateOpponent: areas of the face
 * tinted towards the character's glow colours by its glow arrays, pulsing; all of it towards
 * yellow, by glowArray, when the computer's board is nearly full): the face's pixels have palette
 * entries of their own (build_assets.py FACE_PAL0, FACE_RANGES: the face's, then each glow's),
 * recoloured here - from the screen's own, read at its load - each time the original would draw
 * the face again (DrawOpponent).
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
#include "level.h"
#include "opponent.h"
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

static int16_t s_blast_x[2], s_blast_y[2]; /* (the blast to show this tick: its top left) */
static uint8_t s_blast_on[2];

static const uint8_t s_face_ranges[][3] = FACE_RANGES;
static uint8_t s_face_pal[128];       /* (the face's 64 entries, the screen's own) */
static const uint8_t *s_face_n;        /* (its ranges' sizes) */
static uint8_t s_face_tinted;          /* (not as the screen's own) */
static uint8_t s_face_skip;            /* (every other call while tinting is skipped: the pulse is slow) */

#define TAB_STRIDE 64 /* (32 bytes' table: glow_asm.asm's; the byte after: made) */
#define TAB_BYTES (3 * kGlowArraySize * TAB_STRIDE)
#define IDX_OFFSET TAB_BYTES      /* (then each of the face's 64 entries' 3 indices: glow_range's) */
#define IDX_BYTES (64 * 3)
#define SLOT_OFFSET 6016          /* (glow_asm.asm's SLOT: 0x2000 + this, 32-aligned) */
#ifdef __Z88DK_ZXNEXT__
#define S_TAB ((uint8_t *)0x2000)
#define S_IDX (S_TAB + IDX_OFFSET)
#else
static uint8_t s_tab_host[TAB_BYTES + IDX_BYTES];
#define S_TAB s_tab_host
#define S_IDX (s_tab_host + IDX_OFFSET)
#endif

/* each of the face's 64 entries' three table indices (glow_asm.asm: the low byte of the slot's
 * address and these: 0x80 | the red level, 8 + the green's, 16 + the blue's), from its screen's
 * own bytes; the first 128 of s_face_pal */
static void s_indices(void)
{
    uint8_t e, *d = S_IDX;
    for (e = 0; e < 64; e++) {
        uint8_t hi = s_face_pal[e * 2], lo = s_face_pal[e * 2 + 1] & 1;
        *d++ = 0x80 | (hi >> 5);
        *d++ = 0x80 | (8 + ((hi >> 2) & 7));
        *d++ = 0x80 | (16 + ((hi & 3) << 1 | lo));
    }
}

void GlowInit(unsigned long screen, unsigned char index)
{
    pack_seek(screen + FACE_PAL0 * 2); /* (the screen's palette: the face's entries) */
    pack_read(s_face_pal, sizeof(s_face_pal));
    s_face_n = s_face_ranges[index];
    s_face_tinted = 0;
    s_face_skip = 0;
#ifdef __Z88DK_ZXNEXT__
    {
        uint8_t mmu1 = ZXN_READ_REG(0x51);
        ZXN_NEXTREG(0x51, GLOW_TAB_PAGE);
        memset(S_TAB, 0, TAB_BYTES);
        s_indices();
        ZXN_NEXTREGA(0x51, mmu1);
    }
#else
    memset(S_TAB, 0, TAB_BYTES);
    s_indices();
#endif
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
    s_blast_x[p] = g_lay.board_x[p] + destRect->left * 2 / 3 - 8;
    s_blast_y[p] = BOARD0_Y + (destRect->top - kBlobVertSize) * 2 / 3 - 8;
    s_blast_on[p] = 1;
}

unsigned char BlastSprites(unsigned char p, unsigned char n)
{
    /* (four sprites at twice the size; then gone, till SurfaceBlitAlpha's next frame) */
    if (s_blast_on[p] && n <= SPRITES_MAX - 4)
        for (uint8_t i = 0; i < 4; i++)
            video_sprite(n++, s_blast_x[p] + ((i & 1) << 5), s_blast_y[p] + ((i & 2) << 4),
                         (uint8_t)(SPR_BLAST + i), BLAST_PAL | VIDEO_X2);
    s_blast_on[p] = 0;
    return n;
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

/* an 8-bit component blended towards another by w of 256 (w up to 192): the same as
 * (c * (256 - w) + to * w) >> 8, with one multiply and no 32-bit values */
static uint8_t s_mix8(uint8_t c, uint8_t to, uint16_t w)
{
    if (to >= c)
        return (uint8_t)(c + ((((uint16_t)(to - c)) * w) >> 8));
    return (uint8_t)(c - ((((uint16_t)(c - to)) * w + 255) >> 8));
}

/* a 3-bit component as 8 bits (n * 255 / 7), and an 8-bit one back as 3 ((v * 7 + 127) / 255:
 * x / 255 as (x + 1 + (x >> 8)) >> 8, exact below 65535).  (Division by 7 and 255 were most of
 * this function's 728K cycles a call.) */
static const uint8_t s_up3[8] = { 0, 36, 72, 109, 145, 182, 218, 255 };
static uint8_t s_down3(uint8_t v)
{
    uint16_t x = (uint16_t)v * 7 + 127;
    return (uint8_t)((x + 1 + (x >> 8)) >> 8);
}

/* the 3-bit components' results (3 channels, 8 levels each) for a glow's weight wg towards its
 * colour g (none if wg is 0) and the panic's wp: the face has only 8 levels a channel, so each
 * is worked out once, not at each of a range's entries */
static struct { uint8_t lut[32], to[3], wg, wp, scratch[2]; const uint8_t *src; uint8_t n, tint; const uint8_t *lutp, *idxp, *midp; uint8_t mid[24]; } s_lut; /* (glow_asm.asm's) */
#ifdef __Z88DK_ZXNEXT__
void glow_lut(void *p) __z88dk_fastcall; /* (glow_asm.asm) */
void glow_range(void *p) __z88dk_fastcall;
void glow_panic(void *p) __z88dk_fastcall;
#else
static void glow_lut(void *p) /* (the specification of glow_asm.asm) */
{
    uint8_t c, n, v;
    (void)p;
    for (c = 0; c < 3; c++)
        for (n = 0; n < 8; n++) {
            v = s_up3[n];
            if (s_lut.wg)
                v = s_mix8(v, s_lut.to[c], s_lut.wg);
            s_lut.mid[c * 8 + n] = v;
            if (s_lut.wp) /* (the panic's yellow: _5TO8(31), _5TO8(31), _5TO8(22)) */
                v = s_mix8(v, c == 2 ? 181 : 255, s_lut.wp);
            v = s_down3(v);
            if (c == 0)
                s_lut.lut[n] = (uint8_t)(v << 5);
            else if (c == 1)
                s_lut.lut[8 + n] = (uint8_t)(v << 2);
            else {
                s_lut.lut[16 + n] = v >> 1;
                s_lut.lut[24 + n] = v & 1;
            }
        }
}
static void glow_panic(void *p) /* (the specification of glow_asm.asm's) */
{
    uint8_t c, n, v;
    (void)p;
    for (c = 0; c < 3; c++)
        for (n = 0; n < 8; n++) {
            v = s_down3(s_mix8(s_lut.midp[c * 8 + n], c == 2 ? 181 : 255, s_lut.wp));
            if (c == 0)
                s_lut.lut[n] = (uint8_t)(v << 5);
            else if (c == 1)
                s_lut.lut[8 + n] = (uint8_t)(v << 2);
            else {
                s_lut.lut[16 + n] = v >> 1;
                s_lut.lut[24 + n] = v & 1;
            }
        }
}
#endif
static void s_build(const Glow *g, uint16_t wg, uint16_t wp)
{
    s_lut.wg = (uint8_t)wg;
    s_lut.wp = (uint8_t)wp;
    if (wg) {
        s_lut.to[0] = g->colorR;
        s_lut.to[1] = g->colorG;
        s_lut.to[2] = g->colorB;
    }
    glow_lut(&s_lut);
}

/* The tables, 3 sets (the panic's, each glow's) of kGlowArraySize frames: each 32 bytes (glow_lut's
 * table), a byte, 1 once made, and from byte 40 the levels before the panic's blend (glow_lut's
 * mid, 24 bytes: for a glow with the panic at once, which glow_panic finishes).  Made when a
 * frame first comes, not all at once: a glow's colour, its arrays and the panic's are constants
 * of a level; GlowInit clears them.  In GLOW_TAB_PAGE on the Next (at MMU1 while OpponentGlow
 * runs), an array on the host. */
static const uint8_t *s_tabled(uint8_t set, uint8_t frame, const Glow *g, uint16_t wg, uint16_t wp)
{
    uint8_t *t = S_TAB + (set * kGlowArraySize + frame) * TAB_STRIDE;
    if (!t[32]) {
        s_build(g, wg, wp);
        memcpy(t, s_lut.lut, 32);
        memcpy(t + 40, s_lut.mid, 24); /* (for the panic with it: glow_panic) */
        t[32] = 1;
    }
    return t;
}

void OpponentGlow(int glows)
{
    uint8_t k, i, at = 0, any = panicFrame != 0;
    const uint8_t *lut = 0;
    uint16_t wp = panicFrame ? (uint16_t)glowArray[panicFrame] : 0, wg = 0;
    const Glow *g = 0;
    if (!s_face_n)
        return;
    for (k = 0; k < kGlows; k++)
        if (glows && glowFrame[k])
            any = 1;
    if (!any && !s_face_tinted)
        return;
    if (any && (s_face_skip ^= 1)) /* (a tint half as often: its end always shows) */
        return;
#ifdef __Z88DK_ZXNEXT__
    uint8_t mmu1 = ZXN_READ_REG(0x51);
    ZXN_NEXTREG(0x51, GLOW_TAB_PAGE);
    ZXN_NEXTREGA(0x43, (g_l2 ? 0x50 : 0x10) | g_l2 << 2); /* (the palette shown, auto-increment) */
    ZXN_NEXTREG(0x40, FACE_PAL0);
#else
    static uint8_t out[128];
#endif
    for (k = 0; k < 3; k++) {
        if (k) { /* (glow k - 1's: its colour, by its arrays, if it pulses) */
            g = &character[1].glow[k - 1];
            wg = 0;
            if (glows && glowFrame[k - 1] && (g->colorR || g->colorG || g->colorB))
                wg = (uint16_t)(g->isHeavy ? heavyGlowArray : lightGlowArray)[glowFrame[k - 1]];
        }
        if (wg && wp) { /* (both: this glow's levels before the panic, kept, with the panic's) */
            s_lut.midp = s_tabled(k, glowFrame[k - 1], g, wg, 0) + 40;
            s_lut.wp = (uint8_t)wp;
            glow_panic(&s_lut);
            lut = s_lut.lut;
        } else if (wg)
            lut = s_tabled(k, glowFrame[k - 1], g, wg, 0);
        else if (wp)
            lut = s_tabled(0, (uint8_t)panicFrame, 0, 0, wp);
#ifdef __Z88DK_ZXNEXT__
        s_lut.src = s_face_pal + at;
        s_lut.n = s_face_n[k];
        s_lut.tint = wg || wp;
        s_lut.lutp = lut;
        s_lut.idxp = S_IDX + (at >> 1) * 3;
        if (s_lut.n)
            glow_range(&s_lut);
        at += s_face_n[k] * 2;
#else
        for (i = s_face_n[k]; i; i--, at += 2) {
            uint8_t hi = s_face_pal[at], lo = s_face_pal[at + 1];
            if (wg || wp) {
                uint8_t b = (uint8_t)((hi & 3) << 1 | (lo & 1));
                hi = lut[hi >> 5] | lut[8 + ((hi >> 2) & 7)] | lut[16 + b];
                lo = lut[24 + b];
            } else
                lo &= 1; /* (untinted: the screen's own) */
            out[at] = hi;
            out[at + 1] = lo;
        }
#endif
    }
#ifndef __Z88DK_ZXNEXT__
    video_l2_palette(FACE_PAL0, out, at / 2);
#endif
#ifdef __Z88DK_ZXNEXT__
    ZXN_NEXTREGA(0x51, mmu1);
#endif
    s_face_tinted = any;
}
