/* Candy Crisis for the ZX Spectrum Next.
 *
 * For now (notes/progress.md): a level's screen, with a made-up arrangement of blobs on both
 * boards, to check the screen layout, the pictures, the blob tiles and their palettes. */
#include <stdint.h>

#include "assets.h"
#include "board.h"
#include "pack.h"
#include "video.h"

/* Two boards' worth of blobs, bottom rows first ('.': empty, 1-7: a colour) */
static const char *const s_demo[2][6] = {
    {"155223", "152233", "412736", "41.7..", "4.....", "......"},
    {"771166", "723166", "223344", "2.5544", "..5...", "..5..."},
};

static uint8_t s_grid[2][GRID_ACROSS][GRID_DOWN];

static uint8_t s_at(uint8_t p, int8_t x, int8_t y)
{
    if (x < 0 || x >= GRID_ACROSS || y < 1 || y >= GRID_DOWN)
        return kEmpty;
    return s_grid[p][x][y];
}

static void s_show_demo(void)
{
    for (uint8_t p = 0; p < 2; p++)
        for (uint8_t r = 0; r < 6; r++)
            for (uint8_t x = 0; x < GRID_ACROSS; x++) {
                char c = s_demo[p][r][x];
                s_grid[p][x][GRID_DOWN - 1 - r] = c == '.' ? kEmpty : (uint8_t)(c - '0');
            }
    /* each blob joined to its neighbours of the same colour, as the original's suction */
    for (uint8_t p = 0; p < 2; p++)
        for (uint8_t x = 0; x < GRID_ACROSS; x++)
            for (uint8_t y = 1; y < GRID_DOWN; y++) {
                uint8_t c = s_grid[p][x][y], s = kNoSuction;
                if (c != kEmpty) {
                    if (s_at(p, x, y - 1) == c) s |= kUp;
                    if (s_at(p, x + 1, y) == c) s |= kRight;
                    if (s_at(p, x, y + 1) == c) s |= kDown;
                    if (s_at(p, x - 1, y) == c) s |= kLeft;
                }
                board_cell(p, x, y, c, s);
            }
}

int main(void)
{
    video_init();
    if (pack_init())
        return 1;
    video_load_screen(ASSET_SCREEN_1);
    video_load_blobs();
    s_show_demo();
    while (!video_frame())
        ;
    return 0;
}
