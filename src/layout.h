/* The screen's layout: two boards, or one in the middle (the original's level.c InitGame: one
 * player when there is nobody on the right).  tools/build_assets.py places each layout's parts
 * (LAYOUTS) and writes the values here (assets.h LAYOUT_2P, LAYOUT_1P); level.c InitGame chooses
 * one (draw.h SetLayout: draw_column.c), before the level's screen is loaded, which draws the
 * parts where the layout has them (video_load_screen).  The y of each is the same in both
 * (assets.h BOARD0_Y, GRAY0_Y, NEXT0_Y, OPPONENT_Y, STAGE_Y), but the score's.  In the one-player
 * layout, player 2's are where the two-player layout's right board is: nothing is drawn there. */
#ifndef LAYOUT_H
#define LAYOUT_H

#include <stdint.h>

typedef struct {
    uint8_t one;                  /* 1: the one-player layout */
    uint8_t board_x[2];           /* each player's board (BOARD_W x BOARD_H, at BOARD0_Y) */
    uint8_t gray_x[2];            /* its gray monitor (12 tiles, at GRAY0_Y) */
    uint8_t score_x[2], score_y[2]; /* its score (12 tiles) */
    uint8_t next_x[2];            /* its next window (at NEXT0_Y) */
    uint8_t opp_x;                /* the opponent (at OPPONENT_Y) */
    uint8_t stage_x;              /* the stage's panel (12 tiles, at STAGE_Y) */
} Layout;

extern Layout g_lay; /* (draw.c) */

#endif
