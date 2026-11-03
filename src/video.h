/* The Next's video, as the game uses it (notes/design.md, "The screen"):
 *
 *   Layer 2   320x256, 256 colours: the level's screen (the backdrop and the panels), at the back
 *   tilemap   40x32 tiles of 8x8, 4 bits a pixel, 512 tiles: the settled blobs, and the text;
 *             scrolled so that tile row r is at line 8r + TILE_Y0 (assets.h)
 *   sprites   what moves (not yet)
 *
 * video_next.c drives the hardware; video_sdl.c is a software model of the same for the host
 * build. */
#ifndef VIDEO_H
#define VIDEO_H

#include <stdint.h>

#define TILEMAP_COLS 40
#define TILEMAP_ROWS 32

/* The tiles (build_assets.py): 0 is blank; each blob frame f (a suction value, main.h's
 * kNoSuction...) is four tiles from TILE_BLOB + 4f: top left, top right, bottom left, bottom
 * right.  Each blob colour has its own 16-colour palette: the tile attribute's palette offset
 * is the colour - 1. */
#define TILE_BLANK 0
#define TILE_BLOB 1

void video_init(void);

/* A level's screen (assets.h ASSET_SCREEN_n) into Layer 2, with its palette */
void video_load_screen(uint32_t asset);

/* The blobs' tiles and their seven palettes */
void video_load_blobs(void);

/* One tilemap entry: tile 0-511, palette offset 0-15 */
void video_tile(uint8_t col, uint8_t row, uint16_t tile, uint8_t pal);

/* Wait for the next frame (and on the host, show it): 0 to go on, else the window was closed */
int video_frame(void);

#endif
