/* The title menu (menu.h).  On the Next in the front end's bank (far.h), its globals too
 * (meson.build: --bss): so nothing here is passed to another bank's functions but what is on
 * the stack. */
#include "far.h" /* (first: the switchable banks) */
#include "menu.h"

#include "main.h"
#include "MTypes.h"
#include "gworld.h"
#include "game.h"
#include "random.h"
#include "zap.h"
#include "music.h"
#include "soundfx.h"

#include "assets.h"
#include "keys.h"
#include "pack.h"
#include "video.h"

/* The items' lighting, as the original's titleGlow: how dark (0 lit, GLOW_OFF as the original
 * leaves the others), stepping GLOW_STEP a frame; those not yet in the port darker still */
#define GLOW_OFF 192
#define GLOW_STEP 6
#define GLOW_DISABLED GLOW_OFF
#define ENABLED ((1 << MENU_1P) | (1 << MENU_2P) | (1 << MENU_QUIT))

/* the original's level.c's falling blobs */
#define SPLATS 16      /* kNumSplats */
#define IDLE_SPLAT -2  /* kIdleSplat */
#define FALLING -1     /* kFallingSplat */
#define SPLAT_STEP 2   /* kIncrementPerFrame */
#define SPLAT_TYPE 4   /* kSplatType: GetZapStyle's style */

static uint8_t s_pal[MENU_ITEMS * MENU_PENS * 2]; /* the items' colours, lit */
static uint8_t s_glow[MENU_ITEMS], s_shown[MENU_ITEMS];
static uint8_t s_item, s_bottom;
static int16_t s_top[SPLATS], s_left[SPLATS];
static int8_t s_state[SPLATS];
static uint8_t s_colour[SPLATS], s_add, s_time;

static uint8_t s_enabled(uint8_t i) { return (ENABLED >> i) & 1; }

/* an item's colours, darkened by its glow, into Layer 2's palette (one not yet in the port gray:
 * its colours so dark would be red, or nothing) */
static void s_item_palette(uint8_t i)
{
    uint8_t out[MENU_PENS * 2];
    const uint8_t *src = s_pal + i * (MENU_PENS * 2);
    uint16_t k = 255 - s_glow[i];
    for (uint8_t n = 0; n < MENU_PENS * 2; n += 2) {
        uint8_t hi = src[n], lo = src[n + 1];
        uint8_t r = (uint8_t)(((hi >> 5) * k + 127) / 255);
        uint8_t g = (uint8_t)((((hi >> 2) & 7) * k + 127) / 255);
        uint8_t b = (uint8_t)((((hi & 3) << 1 | (lo & 1)) * k + 127) / 255);
        if (!s_enabled(i))
            r = g = b = (uint8_t)((hi >> 5) + ((hi >> 2) & 7) + ((hi & 3) << 1 | (lo & 1)) > 4 ? 1 : 0);
        out[n] = (uint8_t)(r << 5 | g << 2 | b >> 1);
        out[n + 1] = b & 1;
    }
    video_l2_palette(MENU_PAL0 + i * MENU_PENS, out, MENU_PENS);
}

/* ---- moving between the items: four rows, then the bottom one (controls, high scores,
 * quit: left to right) ---- */

static const uint8_t s_bottom_row[3] = {MENU_CONTROLS, MENU_HISCORES, MENU_QUIT};

/* the row of item i (the bottom row 4) */
static uint8_t s_row(uint8_t i) { return i < MENU_HISCORES ? i : 4; }

/* the item to go to in row r, if any (else 0xff): the bottom row's last chosen, or the nearest
 * enabled to it */
static uint8_t s_in_row(uint8_t r)
{
    if (r < 4)
        return s_enabled(r) ? r : 0xff;
    for (uint8_t d = 0; d < 3; d++) {
        if (s_bottom + d < 3 && s_enabled(s_bottom_row[s_bottom + d]))
            return s_bottom_row[s_bottom + d];
        if (s_bottom >= d && s_enabled(s_bottom_row[s_bottom - d]))
            return s_bottom_row[s_bottom - d];
    }
    return 0xff;
}

static void s_move(uint8_t m)
{
    uint8_t r = s_row(s_item);
    if (m & (M_UP | M_DOWN)) {
        for (;;) {
            if (m & M_UP ? r == 0 : r == 4)
                return;
            r += m & M_UP ? -1 : 1;
            uint8_t i = s_in_row(r);
            if (i != 0xff) {
                s_item = i;
                return;
            }
        }
    }
    if (r == 4 && (m & (M_LEFT | M_RIGHT))) {
        uint8_t c = s_bottom;
        for (;;) {
            if (m & M_LEFT ? c == 0 : c == 2)
                return;
            c += m & M_LEFT ? -1 : 1;
            if (s_enabled(s_bottom_row[c])) {
                s_bottom = c;
                s_item = s_bottom_row[c];
                return;
            }
        }
    }
}

/* ---- the falling blobs (the original's GameStartMenu: its coordinates, 640x480; shown at half
 * size, the blob's 16-pixel sprite centred on its 12) ---- */

static uint8_t s_sprite(uint8_t n, const MRect *r, uint8_t colour, uint8_t type)
{
    video_sprite(n, (r->left >> 1) - 2, (r->top >> 1) + 8 - 2, SPR_BLOB + type, colour - kFirstBlob);
    return n + 1;
}

/* the blobs: a frame on (startMenuTime: s_time), and their sprites; the sprites' count */
static uint8_t s_splats(void)
{
    uint8_t n = 0;
    s_time++;
    if (--s_add == 0) {
        for (uint8_t b = 0; b < SPLATS; b++) {
            if (s_state[b] == IDLE_SPLAT) {
                uint8_t side = (uint8_t)RandomBefore(2);
                s_top[b] = -24 - RandomBefore(15);
                s_left[b] = side == 0 ? RandomBefore(110) : 640 - kBlobHorizSize - RandomBefore(110);
                s_colour[b] = (uint8_t)((s_time >> 2) % kBlobTypes + 1);
                s_state[b] = FALLING;
                break;
            }
        }
        s_add = 5;
    }
    for (uint8_t b = 0; b < SPLATS; b++) {
        MRect r;
        r.top = s_top[b];
        r.left = s_left[b];
        r.bottom = r.top + kBlobVertSize;
        r.right = r.left + kBlobHorizSize;
        if (s_state[b] == FALLING) {
            s_top[b] += 6 + r.bottom / 20;
            r.top = s_top[b];
            r.bottom = r.top + kBlobVertSize;
            if (r.bottom >= 480) {
                s_top[b] = 480 - kBlobVertSize;
                r.top = s_top[b];
                s_state[b] = 1;
            } else {
                n = s_sprite(n, &r, s_colour[b], kNoSuction);
            }
        }
        if (s_state[b] >= 0 && s_state[b] <= kZapFrames) {
            if (s_state[b] <= kZapFrames - SPLAT_STEP) {
                int colour = s_colour[b], type = 0;
                for (int8_t splat = -3; splat <= 3; splat++) {
                    if (splat) {
                        MRect chunk = r;
                        GetZapStyle(0, &chunk, &colour, &type, splat, s_state[b], SPLAT_TYPE);
                        n = s_sprite(n, &chunk, s_colour[b], (uint8_t)type);
                    }
                }
                n = s_sprite(n, &r, s_colour[b], (uint8_t)type);
            }
            s_state[b] += SPLAT_STEP;
            if (s_state[b] > kZapFrames)
                s_state[b] = IDLE_SPLAT;
        }
    }
    return n;
}

uint8_t TitleMenu(void)
{
    uint8_t held, last = 0xff; /* (anything held at the start waits to be let go) */
    video_sprites_begin();
    video_sprites_end(0);
    video_load_screen(ASSET_SCREEN_MENU, 0);
    video_clear(0, 0, TILEMAP_COLS, TILEMAP_ROWS);
    video_sprite_clip(0, 255);
    pack_seek(ASSET_SCREEN_MENU + MENU_PAL0 * 2);
    pack_read(s_pal, sizeof(s_pal));
    for (uint8_t i = 0; i < MENU_ITEMS; i++) {
        s_glow[i] = s_enabled(i) ? GLOW_OFF : GLOW_DISABLED;
        s_shown[i] = 0xff;
    }
    for (uint8_t b = 0; b < SPLATS; b++)
        s_state[b] = IDLE_SPLAT;
    s_add = 5;
    s_item = MENU_1P;
    s_bottom = 1;
    ChooseMusic(13);
    for (;;) {
        input_read();
        held = input_menu();
        uint8_t pressed = held & ~last;
        last = held;
        if (pressed & M_SELECT)
            break;
        s_move(pressed);
        for (uint8_t i = 0; i < MENU_ITEMS; i++) {
            if (!s_enabled(i))
                ;
            else if (i == s_item)
                s_glow[i] = s_glow[i] > GLOW_STEP ? s_glow[i] - GLOW_STEP : 0;
            else
                s_glow[i] = s_glow[i] + GLOW_STEP < GLOW_OFF ? s_glow[i] + GLOW_STEP : GLOW_OFF;
            if (s_glow[i] != s_shown[i]) {
                s_shown[i] = s_glow[i];
                s_item_palette(i);
            }
        }
        video_sprites_begin();
        video_sprites_end(s_splats());
        if (video_frame())
            return MENU_QUIT;
        g_port_seed++; /* (the game's pieces: from how long the menu was up, too) */
    }
    if (s_item != MENU_QUIT)
        PlayMono(kChime);
    /* (until the key is let go: the game's own keys can be the menu's) */
    do {
        video_sprites_begin();
        video_sprites_end(s_splats());
        if (video_frame())
            return MENU_QUIT;
        input_read();
    } while (input_menu() & M_SELECT);
    video_sprites_begin();
    video_sprites_end(0);
    video_sprite_clip(BOARD0_Y, BOARD0_Y + 191);
    return s_item;
}
