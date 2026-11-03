/* A player's board on the screen: the grid's settled blobs as tiles. */
#ifndef BOARD_H
#define BOARD_H

#include <stdint.h>

/* The grid (the original's main.h) */
#define GRID_ACROSS 6
#define GRID_DOWN 13 /* (row 0 is above the board, not shown) */

enum { kEmpty = 0, kBlob, kBlob2, kBlob3, kBlob4, kBlob5, kBlob6, kBlob7 };
enum { kNoSuction = 0, kUp = 1, kRight = 2, kDown = 4, kLeft = 8 };

/* Cell (x, y) of player p's board: colour (kEmpty, kBlob...) and frame (a suction value) */
void board_cell(uint8_t p, uint8_t x, uint8_t y, uint8_t colour, uint8_t frame);

#endif
