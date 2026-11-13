/* The tutorial's balloon (draw.h Balloon*: src/game/tutorial.c, the original's StartBalloon and
 * UpdateBalloon, calls them), drawn into Layer 2's screen as the original drew into its own: a
 * white rounded box, its tail the font's characters 1 (dark) and 2 (white) over each other, the
 * text in the original's balloon font at two thirds (tools/build_assets.py balloon_asset: 4
 * levels of ink, as the tutorial's palette's greys).  Its right, and its tail's bottom, at
 * BALLOON_RIGHT, BALLOON_BOTTOM: left of the board in the one-player layout, above the opponent.
 * There is less room there than the original's balloon had, so each message is laid out here
 * (BalloonOpen), its words wrapped to S_TEXT_W - the original's line breaks are spaces, but for
 * a blank line - and each character drawn where that puts it, whatever the original's own
 * position for it (the logic, its typing, is the original's).  At the start (BalloonInit) the
 * screen shown is copied into the other (free in a game but for loading the next screen: the
 * tutorial loads none), and each balloon is erased from that copy.
 *
 * On the Next in bank 19 with its data: the screen's pages are mapped at 0x0000 (the shown) and
 * 0x2000 (the copy) while it draws - the code there (bank 20's) is not called meanwhile, and the
 * music's interrupt keeps MMU0-1 as it finds them. */
#include "far.h" /* (first: the switchable banks) */
/* (on the Next only tutorial.c, in this bank, calls these: tools/far_stubs.py, no stubs -
 * far_local: BalloonInit BalloonWidth BalloonOpen BalloonChar BalloonErase */
#include "draw.h"

#include <stdint.h>
#include <string.h>

#include "assets.h"
#include "pack.h"
#include "video.h"
#ifdef __Z88DK_ZXNEXT__
#include <arch/zxn.h>
#include "next_mem.h"
#endif

/* the font (balloon_asset): the greys' palette indices, each code's width, its glyph's offset in
 * the data after them */
static uint8_t s_font[BALLOON_SIZE];
#define S_GREY s_font
#define S_WIDTH (s_font + 4)
#define S_OFFSET (s_font + 4 + 128)
#define S_GLYPHS (s_font + 4 + 128 + 256)

/* the balloon shown: from s_x0, s_y0 to BALLOON_RIGHT, BALLOON_BOTTOM, with its tail; s_open if
 * there is one; each of its message's characters' place (from the text's top left: x, line) */
static uint16_t s_x0;
static uint8_t s_y0, s_open;
static uint8_t s_cx[256], s_cy[256];

#define S_TEXT_W 92 /* (the text's width at most: Layer 2's pixels) */
#define S_LINE 13   /* (a line's height: the original's 20 at two thirds) */
#define S_LEFT 6    /* (the text from the box's left, top) */
#define S_TOP 5
#define S_TAIL 14   /* (below the box: the tail's rows) */

#define INK 0   /* (the text's: darker where darker) */
#define DARK 1  /* (the tail's edge, over the backdrop: its darker half, black) */
#define WHITE 2 /* (the tail's inside, over its edge: lighter by its ink) */

#ifdef __Z88DK_ZXNEXT__
static uint8_t s_mmu0, s_mmu1;
#define L2_PAGE_OF(s) ((s) ? L2_PAGE2 : L2_PAGE)

static void s_map(void)
{
    s_mmu0 = ZXN_READ_REG(0x50);
    s_mmu1 = ZXN_READ_REG(0x51);
}

static void s_unmap(void)
{
    ZXN_NEXTREGA(0x50, s_mmu0);
    ZXN_NEXTREGA(0x51, s_mmu1);
}

/* column x of the screen shown (at 0x0000) */
static uint8_t *s_shown(uint16_t x)
{
    ZXN_NEXTREGA(0x50, L2_PAGE_OF(g_l2) + (x >> 5));
    return (uint8_t *)((x & 31) << 8);
}

/* column x of the copy (at 0x2000) */
static uint8_t *s_kept(uint16_t x)
{
    ZXN_NEXTREGA(0x51, L2_PAGE_OF(!g_l2) + (x >> 5));
    return (uint8_t *)(0x2000 + ((x & 31) << 8));
}
#else
static uint8_t s_copy[320 * 256];
#define s_map()
#define s_unmap()
#define s_shown(x) (video_l2_pixels() + (uint16_t)(x) * 256)
#define s_kept(x) (s_copy + (uint16_t)(x) * 256)
#endif

/* a grey's level (0 paper to 3 ink), or 0xff for any other colour */
static uint8_t s_level(uint8_t c)
{
    for (uint8_t l = 0; l < 4; l++)
        if (c == S_GREY[l])
            return l;
    return 0xff;
}

/* code c's glyph, its top left at x, y (Layer 2's), in mode INK, DARK or WHITE */
static void s_glyph(uint8_t c, uint16_t x, uint8_t y, uint8_t mode)
{
    uint8_t w = S_WIDTH[c];
    const uint8_t *g = S_GLYPHS + (S_OFFSET[c * 2] | S_OFFSET[c * 2 + 1] << 8);
    for (uint8_t i = (uint8_t)((2 * w + 2) / 3); i; i--, x++) {
        uint8_t *p = s_shown(x) + y;
        for (uint8_t b = BALLOON_ROWS / 4; b; b--) {
            uint8_t v = *g++;
            for (uint8_t k = 4; k; k--, p++, v <<= 2) {
                uint8_t l = v >> 6, now;
                if (!l)
                    continue;
                now = s_level(*p);
                if (mode == DARK) {
                    if (l >= 2)
                        *p = S_GREY[3];
                } else if (now != 0xff) {
                    if (mode == WHITE)
                        *p = S_GREY[now > l ? now - l : 0];
                    else if (l > now)
                        *p = S_GREY[l];
                }
            }
        }
    }
}

void BalloonInit(void)
{
    pack_seek(ASSET_BALLOON);
    pack_read(s_font, BALLOON_SIZE);
    /* the screen shown, kept */
    s_map();
    for (uint16_t x = 0; x < 320; x += 32)
        memcpy(s_kept(x), s_shown(x), 32 * 256);
    s_unmap();
    s_open = 0;
}

int BalloonWidth(unsigned char c)
{
    return c < 128 ? S_WIDTH[c] : 0;
}

void BalloonErase(void)
{
    if (!s_open)
        return;
    s_map();
    for (uint16_t x = s_x0; x < BALLOON_RIGHT; x++)
        memcpy(s_shown(x) + s_y0, s_kept(x) + s_y0, BALLOON_BOTTOM - s_y0);
    s_unmap();
    s_open = 0;
}

/* the width of the word at m (to a space, a line break or the end), in the original's pixels */
static uint16_t s_word(const char *m)
{
    uint16_t w = 0;
    for (; *m && *m != ' ' && *m != '\n'; m++)
        w += BalloonWidth((unsigned char)*m);
    return w;
}

void BalloonOpen(const char *message)
{
    /* (the corners' rounding: each of the top three rows' pixels left out at each end) */
    static const uint8_t round[3] = {3, 1, 1};
    uint16_t at = 0, most = 0, room = S_TEXT_W * 3 / 2; /* (the line's width so far, the widest: the
                                                           * original's pixels) */
    uint8_t line = 0, i;
    /* the layout: words to the line while they fit; a blank line for two line breaks */
    for (i = 0; message[i]; i++) {
        unsigned char c = (unsigned char)message[i];
        if (c == '\n' && message[i + 1] == '\n') {
            line += 2;
            at = 0;
            i++;
            continue;
        }
        if (c == ' ' || c == '\n') {
            if (at && at + BalloonWidth(' ') + s_word(message + i + 1) > room) {
                line++;
                at = 0;
            } else if (at)
                at += BalloonWidth(' ');
            s_cy[i] = 0xff; /* (none drawn) */
            continue;
        }
        s_cx[i] = (uint8_t)(at * 2 / 3);
        s_cy[i] = line;
        at += BalloonWidth(c);
        if (at > most)
            most = at;
    }
    BalloonErase();
    uint16_t w = most * 2 / 3 + 2 * S_LEFT;
    uint8_t y1 = BALLOON_BOTTOM - S_TAIL; /* (the box's bottom) */
    uint8_t h = (uint8_t)((line + 1) * S_LINE + 2 * S_TOP);
    s_x0 = BALLOON_RIGHT - w;
    s_y0 = h < y1 - 2 ? y1 - h : 2;
    s_map();
    for (uint16_t x = s_x0; x < BALLOON_RIGHT; x++) {
        uint8_t in = x - s_x0 < BALLOON_RIGHT - 1 - x ? x - s_x0 : BALLOON_RIGHT - 1 - x;
        uint8_t skip = in < 3 ? round[in] : 0;
        memset(s_shown(x) + s_y0 + skip, S_GREY[0], y1 - s_y0 - 2 * skip);
    }
    /* the tail: as the original's, at the box's right less 60 of its pixels, its bottom less 2 */
    s_glyph(1, BALLOON_RIGHT - 40, y1 - 1, DARK);
    s_glyph(2, BALLOON_RIGHT - 40, y1 - 1, WHITE);
    s_unmap();
    s_open = 1;
}

void BalloonChar(unsigned char c, int index)
{
    if (c >= 128 || !S_WIDTH[c] || !s_open || s_cy[index] == 0xff)
        return;
    s_map();
    s_glyph(c, s_x0 + S_LEFT + s_cx[index], (uint8_t)(s_y0 + S_TOP + s_cy[index] * S_LINE), INK);
    s_unmap();
}
