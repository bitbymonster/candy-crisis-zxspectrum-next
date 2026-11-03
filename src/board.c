/* A player's board on the screen (board.h). */
#include "board.h"

#include "assets.h"
#include "video.h"

static const uint8_t s_col[2] = {BOARD0_X / 8, BOARD1_X / 8};

void board_cell(uint8_t p, uint8_t x, uint8_t y, uint8_t colour, uint8_t frame)
{
    if (y == 0)
        return; /* (above the board) */
    uint8_t col = s_col[p] + x * 2;
    uint8_t row = (BOARD0_Y - TILE_Y0) / 8 + (y - 1) * 2;
    if (colour == kEmpty) {
        video_tile(col, row, TILE_BLANK, 0);
        video_tile(col + 1, row, TILE_BLANK, 0);
        video_tile(col, row + 1, TILE_BLANK, 0);
        video_tile(col + 1, row + 1, TILE_BLANK, 0);
        return;
    }
    uint16_t t = TILE_BLOB + frame * 4;
    uint8_t pal = colour - kBlob;
    video_tile(col, row, t, pal);
    video_tile(col + 1, row, t + 1, pal);
    video_tile(col, row + 1, t + 2, pal);
    video_tile(col + 1, row + 1, t + 3, pal);
}
