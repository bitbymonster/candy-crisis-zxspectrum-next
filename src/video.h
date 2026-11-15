/* The Next's video, as the game uses it (notes/design.md, "The screen"):
 *
 *   Layer 2   320x256, 256 colours: the level's screen (the backdrop and the panels), at the back
 *   tilemap   40x32 tiles of 8x8, 4 bits a pixel, 512 tiles: the settled blobs, and the text;
 *             scrolled so that tile row r is at line 8r + TILE_Y0 (assets.h)
 *   sprites   what moves: 16x16, 4 bits a pixel, a palette offset each (the same 16 palettes as
 *             the tilemap's), in front
 *
 * video_next.c drives the hardware; video_sdl.c is a software model of the same for the host
 * build. */
#ifndef VIDEO_H
#define VIDEO_H

#include <stdint.h>

#define TILEMAP_COLS 40
#define TILEMAP_ROWS 32

/* The tiles (build_assets.py, assets.h): 0 is blank; each blob frame f (a suction value,
 * main.h's kNoSuction...) is four tiles from TILE_BLOB + 4f: top left, top right, bottom left,
 * bottom right; the grays the same from TILE_GRAY; the digits (score.c's characterList) two
 * each from TILE_DIGIT, top and bottom.  The palettes (the tile attribute's, a sprite's offset):
 * a blob colour's is the colour - 1, PAL_CHARRED + that when charred, PAL_GRAYS the grays' and
 * bombs', PAL_DIGITS the digits'.  The sprite patterns: SPR_BLOB + a frame, SPR_GRAY + a frame,
 * SPR_BOMB_TOP and SPR_BOMB_BOTTOM + a frame. */
#define TILE_BLANK 0
#define TILE_BLOB 1
#define SPRITES_MAX 128

void video_init(void);

/* A level's screen (assets.h ASSET_SCREEN_n) into Layer 2, with its palette.  With VIDEO_FACES,
 * all of it: the backdrop, then its parts where the layout has them (layout.h: the boards', the
 * gray monitors' and scores' panels, the next windows), and its opponent's faces, kept for
 * video_opponent (the screen shows the first).  With VIDEO_DIM, its backdrop alone, the palette's
 * every colour at half (the high scores' page).  The menu's screen (ASSET_SCREEN_MENU) is
 * neither: a backdrop alone.  With VIDEO_HOLD it is not shown until video_show_screen (meanwhile
 * video_l2_palette_next writes its palette).  (At the start, the loading screen is shown, until
 * the first is.) */
#define VIDEO_FACES 1
#define VIDEO_HOLD 2
#define VIDEO_DIM 4
void video_load_screen(uint32_t asset, uint8_t how);
void video_show_screen(void);
#ifdef __Z88DK_ZXNEXT__
/* A screen loaded with VIDEO_HOLD and not shown yet: the tilemap hidden till it is, and
 * video_frame shows it if nothing else has */
extern uint8_t g_l2_held;
/* Which of Layer 2's two screens is shown (0: L2_PAGE's, 1: L2_PAGE2's): the other is free in a
 * game but for the next screen's load (src/balloon.c keeps a copy of the shown one there) */
extern uint8_t g_l2;
#else
/* (the host's Layer 2, by columns: x * 256 + y) */
uint8_t *video_l2_pixels(void);
/* (the host's model of what src/ending.c sets on the Next directly: Layer 2 scrolled up by y
 * lines (NR 0x17); the tilemap mixed with Layer 2, each 3-bit component Layer 2's + the
 * tilemap's - 5, clamped, where the tilemap is not transparent (NR 0x15's layers 111), or not;
 * n tile patterns (32 bytes each) from tile first) */
void video_l2_scroll(uint8_t y);
void video_mix(uint8_t on);
void video_tile_patterns(uint16_t first, const uint8_t *src, uint16_t n);
#endif
/* As video_l2_palette, into the palette of the screen loaded and held (VIDEO_HOLD) */
void video_l2_palette_next(uint8_t first, const uint8_t *src, uint16_t n);
/* n of the shown Layer 2 palette's entries from first, as the Next's NR 0x44 takes them (2 bytes
 * each) */
void video_l2_palette(uint8_t first, const uint8_t *src, uint16_t n);
/* The tilemap's palette pal (0-15), its 16 pens as the Next's NR 0x44 takes them (2 bytes each) */
void video_tile_palette(uint8_t pal, const uint8_t *src);
/* The sprites shown only on lines y0 to y1 (the screen's: video_init's the boards' rows) */
void video_sprite_clip(uint8_t y0, uint8_t y1);
/* One of the opponent's faces (0 to OPP_FRAMES - 1) into Layer 2, at the layout's place */
void video_opponent(uint8_t frame);

/* A board's picture while the players choose their difficulty (level.c InitDifficulty): the
 * level's select board (assets.h ASSET_SELECT_n: build_assets.py select_asset, BOARD_W x BOARD_H,
 * in the screen's palette) over player p's board in Layer 2, the board's own kept in the screen
 * not shown (which only the next video_load_screen writes); or, asset 0, the board's own back */
#define BOARD_W 96
#define BOARD_H 192
void video_board(uint8_t p, uint32_t asset);

/* The tiles, the palettes (the tilemap's and the sprites') and the sprite patterns */
void video_load_tiles(void);

/* One tilemap entry: tile 0-511, palette offset 0-15 */
void video_tile(uint8_t col, uint8_t row, uint16_t tile, uint8_t pal);
/* A 16x16 frame's four tiles at col, row (its top left): first, first + 1 the top, + 2, + 3 the
 * bottom; or all four blank (first TILE_BLANK) */
void video_tile4(uint8_t col, uint8_t row, uint16_t first, uint8_t pal);
/* The tiles of cols x rows from col, row (its top left), blank */
void video_clear(uint8_t col, uint8_t row, uint8_t cols, uint8_t rows);

/* Sprite n of the next frame: at x, y (the screen's pixels: may be off it), a pattern, a palette
 * offset.  The sprites not given are hidden; they appear together, at video_frame. */
void video_sprites_begin(void);    /* (before the first) */
void video_sprite(uint8_t n, int16_t x, int16_t y, uint8_t pattern, uint8_t pal);
/* (with the palette offset: the sprite shown at twice the size, 32x32) */
#define VIDEO_X2 0x10
/* n of the sprites' 4-bit patterns from first (even), 128 bytes each, from src (at once: one
 * shown changes mid-frame) */
void video_sprite_patterns(uint8_t first, const uint8_t *src, uint8_t n);
void video_sprites_end(uint8_t n); /* (n given this frame) */
/* The sprites' palette's entry index (a palette's 16 pens: 16 x the palette + the pen), the
 * colour r, g, b (0-255 each, to the Next's 3 bits a component) */
void video_sprite_colour(uint8_t index, uint8_t r, uint8_t g, uint8_t b);
/* n of the sprites' palette's entries from first, as the Next's NR 0x44 takes them (2 bytes) */
void video_sprite_palette(uint8_t first, const uint8_t *src, uint16_t n);

/* Wait for the next frame (and on the host, show it): 0 to go on, else the window was closed.
 * On the Next with the music playing, until the next game tick is due (a 60th of a second after
 * the last, or at once if the game is behind); the sprites go up at the next line 240 after
 * video_sprites_end (music.h) */
int video_frame(void);
#ifdef __Z88DK_ZXNEXT__
/* When the tick that video_frame let go began: the frames counted then (music.h g_mus_frames),
 * and the raster's line (for the computer player's search: control.c, s_lines) */
extern uint8_t g_vf_frames0;
extern uint16_t g_vf_line0;
/* and how far behind the game was then: the tenths of a tick due already besides it (0-40) */
extern uint8_t g_vf_behind;
#endif

#endif
