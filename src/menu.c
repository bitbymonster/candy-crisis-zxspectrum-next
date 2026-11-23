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
#include "music_play.h"
#include "config.h"
#include "soundfx.h"
#include "score.h"
#include "gameticks.h"
#include "hiscore.h"

#include <string.h>

#include "assets.h"
#include "config.h"
#include "keys.h"
#include "pack.h"
#include "video.h"
#include "layout.h"
#include "draw.h"
#include "version.h"
#include "level.h"
#include "tutorial.h"
#ifdef __Z88DK_ZXNEXT__
#include <arch/zxn.h>
#include "download.h"
#else
#include <stdlib.h>
#include <time.h>
#endif

/* The items' lighting, as the original's titleGlow: how dark (0 lit, GLOW_OFF as the original
 * leaves the others), stepping GLOW_STEP a frame; those not yet in the port darker still */
#define GLOW_OFF 192
#define GLOW_STEP 6
#define GLOW_DISABLED GLOW_OFF
#define ENABLED ((1 << MENU_TUTORIAL) | (1 << MENU_1P) | (1 << MENU_2P) | (1 << MENU_SOLITAIRE) | (1 << MENU_HISCORES) | \
                 (1 << MENU_SETTINGS) | (1 << MENU_QUIT))

/* the original's level.c's falling blobs */
#define SPLATS 16      /* kNumSplats */
#define IDLE_SPLAT -2  /* kIdleSplat */
#define FALLING -1     /* kFallingSplat */
#define SPLAT_STEP 2   /* kIncrementPerFrame */
#define SPLAT_TYPE 4   /* kSplatType: GetZapStyle's style */

static uint8_t s_pal[MENU_ITEMS * MENU_PENS * 2 + LOGO_PENS * 2]; /* the items' colours, lit, then
                                                                  * the logo's (after them) */
static uint8_t s_dark[LOGO_PENS * 2]; /* (black: the logo's colours but on the settings page;
                                       * video_l2_palette's, in main memory, can read it) */
static uint8_t s_glow[MENU_ITEMS], s_shown[MENU_ITEMS];
static uint8_t s_item, s_bottom;
static int16_t s_top[SPLATS], s_left[SPLATS];
static int8_t s_state[SPLATS];
static uint8_t s_colour[SPLATS], s_add, s_time;

static uint8_t s_hidden; /* the items hidden (the settings page) */
static uint8_t s_held;   /* (s_item_palette: into the screen loaded and not yet shown) */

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
        if (s_hidden)
            r = g = b = 0;
        out[n] = (uint8_t)(r << 5 | g << 2 | b >> 1);
        out[n + 1] = b & 1;
    }
    if (s_held)
        video_l2_palette_next(MENU_PAL0 + i * MENU_PENS, out, MENU_PENS);
    else
        video_l2_palette(MENU_PAL0 + i * MENU_PENS, out, MENU_PENS);
}

/* ---- moving between the items: four rows, then the bottom one (controls, high scores,
 * quit: left to right) ---- */

static const uint8_t s_bottom_row[3] = {MENU_SETTINGS, MENU_HISCORES, MENU_QUIT};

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
    if (--s_add == 0 && !s_hidden) { /* (none new over the settings page) */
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

/* A frame of the menu's screen: the blobs, the frame shown, the keys read: nonzero if the window
 * was closed (the host's) */
static uint8_t s_frame(void)
{
    video_sprites_begin();
    video_sprites_end(s_splats());
    if (video_frame())
        return 1;
    input_read();
    return 0;
}

/* ---- the settings (keys.h, config.h): a page over the menu's screen, its items hidden.  A row
 * for each control and the joysticks, a column for each player; the refresh rate (the Next's,
 * config.h g_force_hz: unchanged or 60Hz); then done (no "defaults": the rows within the 16 lines
 * from the foot that a television may not show; a key is set again as easily).  The text
 * in the score's font (score.c characterList, as tiles: draw.c s_char), the chosen in yellow
 * (the tilemap's palette 7, the charred blobs' once: no longer used) ---- */

#define PAL_CHOSEN 7
#define C_ROWS 8       /* the four controls, the joystick, the refresh rate, the download, done */
#define C_JOY 4
#define C_HZ 5         /* (config.h g_force_hz: one cell, in player 1's column) */
#define C_DL 6         /* (the rest of the game, candy.dat: a cell too: whether it is here) */
#define C_DONE 7
#define C_LABEL 3      /* (columns: the labels', each player's) */
#define C_P0 13
#define C_P1 26
#define C_WIDTH 12

static const uint8_t s_c_row[C_ROWS] = {13, 15, 17, 19, 21, 23, 25, 27}; /* (tile rows: 2 each; 27 at lines 220-235) */
static const char *const s_c_label[C_ROWS] = {"LEFT", "RIGHT", "ROTATE", "DROP", "JOYSTICK",
                                              "REFRESH", "DOWNLOAD", "DONE"};
static uint8_t s_c_row_at, s_c_col; /* the cell chosen: its row, column (0, 1: the player) */
static uint8_t s_get(void);          /* (the demo's section, below: the download and its result) */

/* the text of n characters (at most C_WIDTH: blanks after) at col, row in palette pal */
static void s_text(uint8_t col, uint8_t row, const char *text, uint8_t n, uint8_t width, uint8_t pal)
{
    for (uint8_t i = 0; i < width; i++, col++) {
        char c = i < n ? text[i] : ' ';
        uint8_t k = 0;
        while (k < 41 && characterList[k] != c)
            k++;
        if (k == 41) {
            video_tile(col, row, TILE_BLANK, 0);
            video_tile(col, row + 1, TILE_BLANK, 0);
        } else {
            video_tile(col, row, TILE_DIGIT + k * 2, pal);
            video_tile(col, row + 1, TILE_DIGIT + k * 2 + 1, pal);
        }
    }
}

/* a cell of the page: a control's keys, a joystick ("NONE", "1", "2"), the refresh rate
 * ("UNCHANGED", "60HZ", "50HZ"), or "PRESS A KEY" (waiting for one); in yellow if chosen */
static void s_cell(uint8_t r, uint8_t p, uint8_t waiting)
{
    char text[C_WIDTH + 8];
    uint8_t n = 0, pal = r == s_c_row_at && (p == s_c_col || r >= C_HZ) ? PAL_CHOSEN : PAL_DIGITS;
    if (waiting) {
        for (const char *t = "PRESS A KEY"; *t; t++)
            text[n++] = *t;
    } else if (r == C_HZ) {
        if (g_force_hz) {
            text[n++] = (char)('0' + g_force_hz / 10);
            text[n++] = '0';
            text[n++] = 'H';
            text[n++] = 'Z';
        } else
            for (const char *t = "UNCHANGED"; *t; t++)
                text[n++] = *t;
    } else if (r == C_DL) {
        for (const char *t = g_pack_full ? "ALL HERE" : "NOT HERE"; *t; t++)
            text[n++] = *t;
    } else if (r == C_JOY) {
        if (g_joystick[p])
            text[n++] = (char)('0' + g_joystick[p]);
        else
            for (const char *t = "NONE"; *t; t++)
                text[n++] = *t;
    } else {
        n = key_name(g_keys[p][r][0], text);
        if (g_keys[p][r][1] != KEY_NONE) {
            text[n++] = ' ';
            n += key_name(g_keys[p][r][1], text + n);
        }
        if (n > C_WIDTH)
            n = C_WIDTH;
    }
    s_text(p ? C_P1 : C_P0, s_c_row[r], text, n, C_WIDTH, pal);
}

static void s_c_label_at(uint8_t r)
{
    uint8_t n = 0, pal = r == s_c_row_at && r >= C_DONE ? PAL_CHOSEN : PAL_DIGITS;
    while (s_c_label[r][n])
        n++;
    s_text(C_LABEL, s_c_row[r], s_c_label[r], n, 9, pal);
}

static void s_c_draw(void)
{
    s_text(C_P0, 10, "PLAYER 1", 8, 8, PAL_DIGITS);
    s_text(C_P1, 10, "PLAYER 2", 8, 8, PAL_DIGITS);
    for (uint8_t r = 0; r < C_ROWS; r++) {
        s_c_label_at(r);
        if (r <= C_JOY) {
            s_cell(r, 0, 0);
            s_cell(r, 1, 0);
        } else if (r == C_HZ || r == C_DL)
            s_cell(r, 0, 0);
    }
}

/* row r's cell in column c, if it has cells */
static void s_c_cell_at(uint8_t r, uint8_t c)
{
    if (r <= C_JOY)
        s_cell(r, c, 0);
    else if (r == C_HZ || r == C_DL)
        s_cell(r, 0, 0);
}

/* the chosen cell changed to r, c: it and the last drawn again */
static void s_c_move(uint8_t r, uint8_t c)
{
    uint8_t r0 = s_c_row_at, c0 = s_c_col;
    s_c_row_at = r;
    s_c_col = c;
    s_c_label_at(r0);
    s_c_label_at(r);
    s_c_cell_at(r0, c0);
    s_c_cell_at(r, c);
}

static void s_yellow(void)
{
    uint8_t out[MENU_PENS * 2];
    /* (the yellow: the digits' palette, its red and blue swapped, then the green the blue) */
    pack_seek(ASSET_PALETTES + PAL_DIGITS * 32);
    pack_read(out, sizeof(out));
    for (uint8_t n = 0; n < sizeof(out); n += 2) {
        uint8_t hi = out[n], lo = out[n + 1];
        uint8_t r = hi >> 5, b = (hi & 3) << 1 | (lo & 1);
        out[n] = (uint8_t)(b << 5 | b << 2 | r >> 1);
        out[n + 1] = r & 1;
    }
    video_tile_palette(PAL_CHOSEN, out);
}

/* the settings page, until done or BREAK (the settings then saved): 1 if the window was closed,
 * 2 after the download (its screen is up: the menu again), else 0 */
static uint8_t s_settings(void)
{
    uint8_t last = 0xff;
    s_yellow();
    s_hidden = 1;
    for (uint8_t i = 0; i < MENU_ITEMS; i++)
        s_item_palette(i);
    video_l2_palette(LOGO_PAL0, s_pal + MENU_ITEMS * MENU_PENS * 2, LOGO_PENS); /* (the logo) */
    s_c_row_at = 0;
    s_c_col = 0;
    s_c_draw();
    for (;;) {
        if (s_frame())
            return 1;
        uint8_t held = input_menu(), pressed = held & ~last;
        last = held;
        uint8_t r = s_c_row_at, c = s_c_col;
        if (pressed & M_BACK)
            break;
        if (pressed & M_UP && r > 0)
            s_c_move(r - 1, c);
        else if (pressed & M_DOWN && r < C_ROWS - 1)
            s_c_move(r + 1, c);
        else if (pressed & M_LEFT && c > 0 && r <= C_JOY)
            s_c_move(r, 0);
        else if (pressed & M_RIGHT && c < 1 && r <= C_JOY)
            s_c_move(r, 1);
        if (!(pressed & M_SELECT))
            continue;
        if (r == C_DONE)
            break;
        if (r == C_DL) {
#ifdef __Z88DK_ZXNEXT__
            if (!g_pack_full) { /* (its own screen: the menu then begins again, as after a game) */
                config_save();
                video_load_screen(ASSET_SCREEN_0, VIDEO_DIM);
                (void)s_get();
                return 2;
            }
#endif
        } else if (r == C_JOY) {
            g_joystick[c] = (uint8_t)((g_joystick[c] + 1) % 3);
            s_cell(r, c, 0);
        } else if (r == C_HZ) {
            /* unchanged (the machine's own rate) or 60Hz, at once (the song started again);
             * 50Hz only from the file */
            g_force_hz = g_force_hz == 60 ? 0 : 60;
#ifdef __Z88DK_ZXNEXT__
            music_set_hz();
#endif
            s_cell(r, 0, 0);
        } else {
            /* a key: once every key is let go, the next pressed (BREAK: as it was) */
            uint8_t k;
            s_cell(r, c, 1);
            do {
                if (s_frame())
                    return 1;
            } while (keys_any() != KEY_NONE);
            do {
                if (s_frame())
                    return 1;
                k = keys_any();
            } while (k == KEY_NONE && !key_down(KEY_BREAK));
            if (k != KEY_NONE) {
                g_keys[c][r][0] = k;
                g_keys[c][r][1] = KEY_NONE;
                PlayMono(kChime);
            }
            s_cell(r, c, 0);
            last = 0xff; /* (that key, if it is the menu's too, waits to be let go) */
        }
    }
    config_save();
    video_clear(0, 0, TILEMAP_COLS, TILEMAP_ROWS);
    video_l2_palette(LOGO_PAL0, s_dark, LOGO_PENS);
    s_hidden = 0;
    for (uint8_t i = 0; i < MENU_ITEMS; i++)
        s_shown[i] = 0xff; /* (each drawn again) */
    return 0;
}

#define V_COL 1   /* (the version's place: the foot's last row a television shows, lines 220-235) */
#define V_ROW 27
#define V_TICKS 120

uint8_t TitleMenu(void)
{
    uint8_t held, last = 0xff; /* (anything held at the start waits to be let go) */
    /* The title's song loaded first (its loading, seconds, is behind the screen before, not the
     * menu), but started after the screen's (the pack's reads quieten the music: started before,
     * its first two frames played, then a gap) */
    bool keep_song = music_is_playing(13); /* (back from the high scores: not started again) */
    if (!keep_song) {
        ChooseMusic(-1);
        PreloadMusic(13);
    }
    video_sprites_begin();
    video_sprites_end(0);
    /* (the screen loaded, its items' colours then darkened in its palette, and only then shown:
     * the logo and the items dark at once, the chosen one lit from there) */
    video_load_screen(ASSET_SCREEN_MENU, VIDEO_HOLD);
    pack_seek(ASSET_SCREEN_MENU + MENU_PAL0 * 2);
    pack_read(s_pal, sizeof(s_pal));
    s_hidden = 0;
    s_held = 1;
    for (uint8_t i = 0; i < MENU_ITEMS; i++) {
        s_glow[i] = s_shown[i] = s_enabled(i) ? GLOW_OFF : GLOW_DISABLED;
        s_item_palette(i);
    }
    /* (the logo black: from the stack, as the held palette's code is in another bank) */
    uint8_t dark[MENU_PENS * 2];
    memset(dark, 0, sizeof(dark));
    for (uint8_t i = 0; i < LOGO_PENS; i += MENU_PENS)
        video_l2_palette_next(LOGO_PAL0 + i, dark, LOGO_PENS - i < MENU_PENS ? LOGO_PENS - i : MENU_PENS);
    s_held = 0;
    video_clear(0, 0, TILEMAP_COLS, TILEMAP_ROWS);
    /* (the version, the first time: at the foot, on the left, for 2 seconds - V_TICKS) */
    static uint8_t version_shown;
    uint8_t version_ticks = 0;
    if (!version_shown) {
        version_shown = 1;
        version_ticks = V_TICKS;
        s_text(V_COL, V_ROW, "V" CC_VERSION, sizeof("V" CC_VERSION) - 1, sizeof("V" CC_VERSION) - 1, PAL_DIGITS);
    }
    video_show_screen();
    video_sprite_clip(0, 255);
    if (!keep_song)
        ChooseMusic(13);
    for (uint8_t b = 0; b < SPLATS; b++)
        s_state[b] = IDLE_SPLAT;
    s_add = 5;
    s_item = MENU_1P;
    s_bottom = 1;
    s_hidden = 0;
    input_read();
    for (;;) {
        held = input_menu();
        uint8_t pressed = held & ~last;
        last = held;
        if (version_ticks && (!--version_ticks || (pressed & M_SELECT))) {
            version_ticks = 0;
            video_clear(V_COL, V_ROW, sizeof("V" CC_VERSION) - 1, 2);
        }
        if (pressed & M_SELECT) {
            if (s_item != MENU_SETTINGS)
                break;
            PlayMono(kChime);
            uint8_t done = s_settings();
            if (done)
                return done == 1 ? MENU_QUIT : MENU_AGAIN;
            last = 0xff;
            continue;
        }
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
        if (s_frame())
            return MENU_QUIT;
        g_port_seed++; /* (the game's pieces: from how long the menu was up, too) */
    }
    if (s_item < MENU_HISCORES) /* (as the original: the games' items) */
        PlayMono(kChime);
    /* (until the key is let go: the game's own keys can be the menu's) */
    do {
        if (s_frame())
            return MENU_QUIT;
    } while (input_menu() & M_SELECT);
    video_sprites_begin();
    video_sprites_end(0);
    video_sprite_clip(BOARD0_Y, BOARD0_Y + 191);
    return s_item;
}

/* ---- the continue dialog (port.h PortContinue; the original's pause.c DrawContinueContents and
 * ContinueSelected): on the player's board, which is empty by then, in the score's font -
 * "CONTINUE", YES and NO (the chosen in yellow: left, right or rotate - up - move; drop - down -,
 * ENTER, SPACE or fire chooses; BREAK is NO, as in a game it leaves), the countdown, the credits
 * left.  (A key held as it opens - the drop, as the game was lost - chooses nothing.)
 * The countdown is the original's: 9 to 0, a digit each 100 ticks, kContinueSnd at each after
 * the first; past 0, NO.  The game's clock runs on meanwhile, as the original's did (and the
 * pieces' seed, as main.c moves it each tick). ---- */

#define K_COL (g_lay.board_x[0] / 8)               /* (the board's first column: 12 of them) */
#define K_ROW ((BOARD0_Y - TILE_Y0) / 8)           /* (its first row) */

unsigned char PortContinue(unsigned char credits)
{
    char line[10];
    uint8_t yes = 1, last = 0xff, held, pressed, n;
    uint16_t shade = 0;
    s_yellow();
    s_text(K_COL + 2, K_ROW + 4, "CONTINUE", 8, 8, PAL_DIGITS);
    /* (the credits: "n CREDITS", or "1 CREDIT") */
    n = 0;
    if (credits >= 10)
        line[n++] = (char)('0' + credits / 10);
    line[n++] = (char)('0' + credits % 10);
    memcpy(line + n, " CREDITS", 8);
    n += credits == 1 ? 7 : 8;
    s_text(K_COL + (12 - n) / 2, K_ROW + 16, line, n, n, PAL_DIGITS);
    for (;;) {
        s_text(K_COL + 2, K_ROW + 8, "YES", 3, 3, yes ? PAL_CHOSEN : PAL_DIGITS);
        s_text(K_COL + 8, K_ROW + 8, "NO", 2, 2, yes ? PAL_DIGITS : PAL_CHOSEN);
        line[0] = (char)('9' - shade / 100);
        s_text(K_COL + 5, K_ROW + 12, line, 1, 1, PAL_DIGITS);
        if (video_frame()) {
            yes = 0;
            break;
        }
        g_ticks++;
        g_port_seed++; /* (as the game's own ticks: main.c) */
        input_read();
        held = input_menu();
        pressed = held & ~last;
        last = held;
        if (pressed & M_BACK) {
            yes = 0;
            break;
        }
        if (pressed & (M_SELECT | M_DOWN))
            break;
        if (pressed & (M_LEFT | M_RIGHT | M_UP))
            yes = !yes;
        if (++shade % 100 == 0) {
            if (shade == 1000) {
                yes = 0;
                break;
            }
            PlayMono(kContinueSnd);
        }
    }
    video_clear(K_COL, K_ROW + 4, 12, 14);
    return yes;
}

/* ---- the high score's name (port.h PortHiscoreName; the original's pause.c DrawHiScoreContents
 * and HiScoreSelected): on the player's board, as the continue dialog - "HIGH SCORE", "BEST
 * COMBO" or both (the original's "Congratulations! ..."), the points, "YOUR NAME" (or in a game of
 * two "PLAYER 1" or "2", on that player's board), the name typed and a cursor (a blinking dot),
 * "PRESS ENTER".  The letters, the digits, SPACE and '.' (the Next's own key, or SYMB + M) type,
 * as the font has them (capitals), kPlace; DELETE (or CAPS + 0) takes the last back, kClick;
 * ENTER, with a name, ends it, kSquishy (without one, kClick).  At most kNameLength - 1
 * characters. ---- */

#define T_ENTER 1
#define T_DELETE 2

/* the character a key types, T_ENTER, T_DELETE, or 0 */
static uint8_t s_typed(uint8_t code)
{
    char name[8];
    if (code == KEY_ENTER)
        return T_ENTER;
    if (code == KEY_DELETE || (code == 4 * 8 && key_down(KEY_CAPS))) /* (or CAPS + 0) */
        return T_DELETE;
    if (code == 7 * 8 + 2 && key_down(KEY_SYMB)) /* (SYMB + M) */
        return '.';
    if (code == KEY_SPACE)
        return ' ';
    if (key_name(code, name) != 1)
        return 0;
    return (uint8_t)name[0];
}

unsigned char PortHiscoreName(char *name, long score, unsigned char what)
{
    char line[12];
    uint8_t len = 0, last = 0xfe, blink = 0, k, c;
    uint8_t col = g_lay.board_x[what & kPortPlayer2 ? 1 : 0] / 8;
    /* (no sprites while it is up: a round's texts, its bonus at level 12's end, the next
     * windows' - the game's next frame puts its own back) */
    video_sprites_begin();
    video_sprites_end(0);
    s_yellow();
    if (what & kPortHiscore)
        s_text(col + 1, K_ROW + (what & kPortCombo ? 1 : 2), "HIGH SCORE", 10, 10, PAL_CHOSEN);
    if (what & kPortCombo)
        s_text(col + 1, K_ROW + (what & kPortHiscore ? 3 : 2), "BEST COMBO", 10, 10, PAL_CHOSEN);
    k = (uint8_t)(PortFormatInt(line, score) - line);
    s_text(col + (12 - k) / 2, K_ROW + (what == (kPortHiscore | kPortCombo) ? 6 : 5), line, k, k, PAL_DIGITS);
    if (what & (kPortPlayer1 | kPortPlayer2)) {
        memcpy(line, "PLAYER 1", 8);
        if (what & kPortPlayer2)
            line[7] = '2';
        s_text(col + 2, K_ROW + 9, line, 8, 8, PAL_DIGITS);
    } else
        s_text(col + 1, K_ROW + 9, "YOUR NAME", 9, 9, PAL_DIGITS);
    s_text(col, K_ROW + 16, "PRESS ENTER", 11, 11, PAL_DIGITS);
    for (;;) {
        /* (the name, and the cursor after it: on for 16 frames, off for 16) */
        s_text(col + 1, K_ROW + 12, name, len, 10, PAL_DIGITS);
        if (len < kNameLength - 1)
            s_text(col + 1 + len, K_ROW + 12, ".", blink & 16 ? 0 : 1, 1, PAL_CHOSEN);
        blink++;
        if (video_frame())
            return 0;
        g_ticks++;
        g_port_seed++;
        input_read();
        /* (the first key down but the shifts and BREAK: a new one types) */
        for (k = 0; k < KEY_CODES; k++)
            if (k != KEY_CAPS && k != KEY_SYMB && k != KEY_BREAK && key_down(k))
                break;
        if (k == KEY_CODES)
            k = KEY_NONE;
        if (last == 0xfe) /* (a key held as it opens - the last dialog's - types nothing) */
            last = k;
        if (k == last)
            continue;
        last = k;
        c = k == KEY_NONE ? 0 : s_typed(k);
        if (c == T_ENTER) {
            if (len) {
                PlayMono(kSquishy);
                break;
            }
            PlayMono(kClick);
        } else if (c == T_DELETE) {
            if (len) {
                len--;
                PlayMono(kClick);
            }
        } else if (c && len < kNameLength - 1 && ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
                                                 c == ' ' || c == '.')) {
            name[len++] = (char)c;
            PlayMono(kPlace);
        }
    }
    name[len] = 0;
    video_clear(col, K_ROW + 1, 12, 17);
    return 1;
}

/* ---- the game over screen (port.h PortGameOverScreen; the original's level.c ShowGameOverScreen):
 * its picture (build_assets.py picture_asset, PICT_303), for 3 seconds or until a key - one let
 * go first, as the game's own keys may be down as it ends.  Loaded behind the game's last frame
 * (VIDEO_HOLD), then shown, the boards' tiles and sprites gone.  The song stopped already
 * (pause.c, victory.c: ChooseMusic(-1)). ---- */

/* ---- the demo (pack.h): no candy.dat, so the levels after DEMO_LEVELS (and the ending) are not in
 * the pack (g_pack_levels).  level.c InitCharacter gives no character for one that is not: the
 * game's end - PortTotalVictory, which here is PortDemoEnd; and SelectRandomLevel keeps a random
 * level (two players) to the demo's, as the high scores' backdrop is here. ---- */

int PortLevelReady(int lv)
{
    return lv < 1 || lv > kLevels || lv <= g_pack_levels;
}

int PortFoldLevel(int lv)
{
    return PortLevelReady(lv) ? lv : (lv - 1) % g_pack_levels + 1;
}

/* a line of the demo's end and its download (download.c): capitals (the font has no others), at
 * column 2, 36 wide; bright in the yellow */
void PortDownloadText(uint8_t row, const char *text, uint8_t bright)
{
    char up[36];
    uint8_t n;
    for (n = 0; text[n] && n < sizeof(up); n++)
        up[n] = text[n] >= 'a' && text[n] <= 'z' ? (char)(text[n] - ('a' - 'A')) : text[n];
    s_text(2, row, up, n, sizeof(up), bright ? PAL_CHOSEN : PAL_DIGITS);
}

/* a key (ENTER, SPACE or fire: 1) after one let go, or 0 for any other */
static uint8_t s_demo_key(void)
{
    uint8_t any, last = 1;
    for (;;) {
        if (video_frame())
            return 0;
        g_ticks++;
        g_port_seed++;
        input_read();
        any = input_menu() || keys_any() != KEY_NONE;
        if (any && !last)
            return input_menu() & M_SELECT ? 1 : 0;
        last = any;
    }
}

#ifdef __Z88DK_ZXNEXT__
/* the download (download.c) and its screen, to a key: whether the whole game is here now */
static uint8_t s_get(void)
{
    (void)download_candy(); /* (its result is on the screen) */
    PortDownloadText(23, "PRESS ANY KEY", 0);
    s_demo_key();
    return g_pack_full;
}
#else
static uint8_t s_get(void) { return 0; }
#endif

/* where the game needs a level that is not in the pack (port.h PortOfferDownload): the offer on
 * its own screen; if taken and it works, 1, and the game goes on to the level; else (declined,
 * or it failed) the game's screen is back, for the game over and the high score's entry.  The
 * game's clock is as it was (the key waits count ticks). */
unsigned char PortOfferDownload(void)
{
#ifdef __Z88DK_ZXNEXT__
    MTicks ticks = g_ticks;
    uint8_t got = 0;
    if (g_pack_full)
        return 0;
    video_sprites_begin();
    video_sprites_end(0);
    video_clear(0, 0, TILEMAP_COLS, TILEMAP_ROWS);
    video_load_screen(ASSET_SCREEN_0, VIDEO_DIM);
    s_yellow();
    s_text(10, 4, "THE NEXT LEVEL IS NOT HERE", 26, 26, PAL_CHOSEN);
    if (g_pack_stale) {
        PortDownloadText(8, "CANDY.DAT IS NOT THIS VERSION", 0);
        PortDownloadText(10, "THE ONE THAT GOES WITH IT CAN", 0);
        PortDownloadText(12, "BE DOWNLOADED", 0);
    } else {
        PortDownloadText(8, "THE REST OF THE GAME IS IN", 0);
        PortDownloadText(10, "CANDY.DAT, BESIDE THIS FILE.", 0);
        PortDownloadText(12, "IT CAN BE DOWNLOADED NOW", 0);
    }
    PortDownloadText(14, "OVER WIFI: 4 MB, A FEW MINUTES", 0);
    PortDownloadText(19, "ENTER OR SPACE TO DOWNLOAD IT", 1);
    PortDownloadText(21, "ANY OTHER KEY TO GO ON WITHOUT", 0);
    if (s_demo_key())
        got = s_get();
    video_clear(0, 0, TILEMAP_COLS, TILEMAP_ROWS);
    if (!got) /* (level.c's last stage, as it was: PrepareStageGraphics; backgroundID's picture) */
        PrepareStageGraphics(backgroundID / 100);
    g_ticks = ticks;
    return got;
#else
    return 0;
#endif
}

void PortDemoEnd(void)
{
    video_sprites_begin();
    video_sprites_end(0);
    video_clear(0, 0, TILEMAP_COLS, TILEMAP_ROWS);
    video_load_screen(ASSET_SCREEN_0, VIDEO_DIM);
    s_yellow();
    s_text(11, 4, "END OF THE DEMO", 15, 15, PAL_CHOSEN);
    PortDownloadText(8, "THE REST OF THE GAME IS IN", 0);
    PortDownloadText(10, "CANDY.DAT, BESIDE THIS FILE.", 0);
#ifdef __Z88DK_ZXNEXT__
    PortDownloadText(12, "THE SETTINGS PAGE OF THE MENU", 0);
    PortDownloadText(14, "CAN DOWNLOAD IT OVER WIFI", 0);
#endif
    PortDownloadText(21, "PRESS ANY KEY", 0);
    s_demo_key();
    video_clear(0, 0, TILEMAP_COLS, TILEMAP_ROWS);
}

void PortGameOverScreen(void)
{
    uint8_t any, last = 1;
    video_load_screen(ASSET_SCREEN_GAMEOVER, VIDEO_HOLD);
    video_clear(0, 0, TILEMAP_COLS, TILEMAP_ROWS);
    video_sprites_begin();
    video_sprites_end(0);
    video_show_screen();
    for (uint8_t t = 0; t < 180; t++) { /* (the original's 60 * 3 ticks) */
        if (video_frame())
            return;
        g_ticks++;
        g_port_seed++; /* (as the game's own ticks: main.c) */
        input_read();
        any = input_menu() || keys_any() != KEY_NONE;
        if (any && !last)
            break;
        last = any;
    }
}

/* ---- the best combo's replay's texts (port.h PortBestCombo; the original's hiscore.c
 * ShowBestCombo writes them on the backdrop, "BEST COMBO" above the board, the rest below it): in
 * the one-player layout (layout.h), "BEST COMBO" in the gray monitor's panel, not shown in the
 * replay, the name (in capitals, as the font has them) on the stage's line, not shown either, its
 * points in the score's panel, not shown. ---- */

void PortBestCombo(const char *name, long value)
{
    char line[12];
    uint8_t n;
    s_yellow();
    s_text(g_lay.gray_x[0] / 8 + 1, (GRAY0_Y - TILE_Y0) / 8, "BEST COMBO", 10, 10, PAL_CHOSEN);
    for (n = 0; name[n] && n < 12; n++)
        line[n] = name[n] >= 'a' && name[n] <= 'z' ? name[n] - ('a' - 'A') : name[n];
    s_text(g_lay.stage_x / 8 + (12 - n) / 2, (STAGE_Y - TILE_Y0) / 8, line, n, n, PAL_DIGITS);
    n = (uint8_t)(PortFormatInt(line, value) - line);
    memcpy(line + n, " POINTS", 7);
    n += 7;
    s_text(g_lay.score_x[0] / 8 + (12 - n) / 2, (g_lay.score_y[0] - TILE_Y0) / 8, line, n, n, PAL_DIGITS);
}

/* ---- the high scores' page (hiscore.h ShowHiscore; the original's hiscore.c ShowHiscore): a
 * level's backdrop at random (its screen's, its palette dimmed: video.h VIDEO_DIM), "HIGH SCORES" (yellow),
 * then the ten - rank, name, dots, score - in the score's font, until a key: then the best
 * combo's replay (main.c), or with BREAK the menu (showStartMenu).  DELETE (or CAPS + 0) held as
 * it opens clears both tables, as the original's.  The song plays on (the pack's reads do not
 * stop it). ---- */

#define H_RANK 4  /* (columns: the rank's "10.", the name's, the score's last) */
#define H_NAME 8
#define H_END 35

void ShowHiscore(void)
{
    static const uint32_t backdrops[12] = {
        ASSET_SCREEN_0, ASSET_SCREEN_1, ASSET_SCREEN_2, ASSET_SCREEN_3,
        ASSET_SCREEN_4, ASSET_SCREEN_5, ASSET_SCREEN_6, ASSET_SCREEN_7,
        ASSET_SCREEN_8, ASSET_SCREEN_9, ASSET_SCREEN_10, ASSET_SCREEN_11};
    HighScore h;
    char line[H_END + 1], num[12];
    uint8_t i, n, k, row, last = 1, any;
    input_read();
    if (key_down(KEY_DELETE) || (key_down(KEY_CAPS) && key_down(4 * 8))) {
        PortResetHiscores();
        config_save();
    }
    SetLayout(1); /* (the replay's, for its screen loaded at the end) */
    video_clear(0, 0, TILEMAP_COLS, TILEMAP_ROWS);
    video_load_screen(backdrops[PortFoldLevel(RandomBefore(12) + 1) - 1], VIDEO_DIM);
    s_yellow();
    s_text(14, 3, "HIGH SCORES", 11, 11, PAL_CHOSEN);
    for (i = 0; i < 10; i++) {
        PortGetHiscore(i, &h);
        row = 7 + 2 * i;
        line[0] = i == 9 ? '1' : ' ';
        line[1] = (char)('0' + (i + 1) % 10);
        line[2] = '.';
        s_text(H_RANK, row, line, 3, 3, PAL_DIGITS);
        /* the name, the dots to a space before the score, the score */
        for (n = 0; n < kNameLength - 1 && h.name[n]; n++) /* (in capitals: the font's) */
            line[n] = h.name[n] >= 'a' && h.name[n] <= 'z' ? h.name[n] - ('a' - 'A') : h.name[n];
        k = (uint8_t)(PortFormatInt(num, h.score) - num);
        while (n < H_END + 1 - H_NAME - k - 1)
            line[n++] = '.';
        line[n++] = ' ';
        memcpy(line + n, num, k);
        n += k;
        s_text(H_NAME, row, line, n, n, PAL_DIGITS);
    }
    /* (a key held as it opens - DELETE - waits to be let go) */
    for (;;) {
        if (video_frame())
            return;
        g_port_seed++;
        input_read();
        any = input_menu() || keys_any() != KEY_NONE;
        if (any && !last)
            break;
        last = any;
    }
    if (key_down(KEY_BREAK))
        showStartMenu = true;
    else {
        /* the replay's screen loaded now, behind this page (held: shown at the replay's first
         * frame, its board and texts drawn - draw.c LoadStageScreen); the level's picture is
         * level.c InitCharacter's, the level - 1 */
        Combo c;
        PortGetCombo(&c);
        if (c.lv >= 1 && c.lv <= 12 && PortLevelReady(c.lv)) {
            video_load_screen(backdrops[c.lv - 1], VIDEO_FACES | VIDEO_HOLD);
            g_screen_held = c.lv;
        }
    }
    video_clear(0, 0, TILEMAP_COLS, TILEMAP_ROWS);
}

/* ---- the start and each game's (main.c: here, in the front end's bank, out of main memory) ---- */

extern uint8_t g_start_level, g_autoplay, g_start_2p, g_start_solo, g_start_tutorial; /* (main.c) */

uint8_t PortStartup(void)
{
    video_init();
    if (pack_init())
        return 1;
    video_load_tiles();
    config_load();
#ifdef __Z88DK_ZXNEXT__
    music_init();
    g_port_seed = ZXN_READ_REG(0x1f) * 257UL + 1; /* (the raster line, as things have taken) */
#else
    /* ($CC_SEED: the seed the Next took, for tools/screen_check.py) */
    g_port_seed = getenv("CC_SEED") ? (uint32_t)strtoul(getenv("CC_SEED"), NULL, 0) : (uint32_t)time(NULL);
    /* ($CC_LEVEL, $CC_AUTOPLAY...: as a JNext script sets them on the Next; $CC_SEED alone is
     * level 1, without the menu) */
    if (getenv("CC_LEVEL"))
        g_start_level = (uint8_t)atoi(getenv("CC_LEVEL"));
    else if (getenv("CC_SEED"))
        g_start_level = 1;
    g_autoplay = getenv("CC_AUTOPLAY") != NULL;
    g_start_2p = getenv("CC_2P") != NULL;
    g_start_solo = getenv("CC_SOLO") != NULL;
    g_start_tutorial = getenv("CC_TUTORIAL") != NULL;
#endif
    GameInit();
    return 0;
}

uint8_t PortMenu(void)
{
    if (g_start_level == 254 || g_dev_ending) { /* (the test hook, or config.h ending=, once: the
                                                 * end of the game's pictures alone, then the menu) */
        g_dev_ending = 0;
        PortTotalVictory();
        showStartMenu = true;
        return 0;
    }
    uint8_t item = !g_start_level ? TitleMenu() : g_start_level == 255 ? MENU_HISCORES : g_start_2p ? MENU_2P :
                   g_start_solo ? MENU_SOLITAIRE : g_start_tutorial ? MENU_TUTORIAL : MENU_1P;
    if (item == MENU_QUIT)
        return 1;
    if (item == MENU_AGAIN) { /* (the download's screen shown: the menu again) */
        video_clear(0, 0, TILEMAP_COLS, TILEMAP_ROWS);
        showStartMenu = true;
        return 0;
    }
    showStartMenu = false;
    StopBalloon(); /* (the tutorial's, if it was left with one: hiscore.c's in the original) */
    if (item == MENU_HISCORES) {
        if (g_start_level != 255) /* (the test hook: the replay alone) */
            ShowHiscore();        /* (BREAK there: the menu) */
        if (!showStartMenu)
            ShowBestCombo();
    } else if (item == MENU_TUTORIAL) {
        /* (the original's level.c: the computer playing the tutorial's pattern) */
        InitGame(kAutoControl, kNobodyControl);
        level = kTutorialLevel;
        BeginRound(true);
        InitTutorial();
    } else {
        /* (the original's: the second player a player, the computer, or nobody - solitaire) */
        InitGame(g_autoplay ? kAIControl : kPlayerControl,
                 item == MENU_2P ? kPlayerControl : item == MENU_SOLITAIRE ? kNobodyControl : kAIControl);
        level = g_start_level ? g_start_level : g_dev_level ? g_dev_level : 1; /* (config.h: level=) */
        BeginRound(true);
    }
    return 0;
}
