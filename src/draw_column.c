/* The port's display (draw.c): Bounce's drawing functions (src/game/grays.c), in a switchable
 * bank on the Next (main memory and banks 20, 21 are full), reached through the far calls'
 * stubs (far.h); the Z80 code they call, draw_column_asm.asm, is in bank 21 */
#include "far.h" /* (first: the switchable banks) */
#include "main.h"
#include "gworld.h"
#include "graphics.h"
#include "blitter.h"

#include "assets.h"
#include "video.h"
#include "draw_local.h"

static const int16_t s_board_x[2] = { BOARD0_X, BOARD1_X };

/* (draw.h) */
int DrawSpritesIn( int player, const MRect *myRect )
{
	const Sprite *s = draw_sprites[player], *end = s + draw_sprite_count[player];
	for( ; s < end; s++ )
		if( s->r.left < myRect->right && s->r.right > myRect->left &&
		    s->r.top < myRect->bottom && s->r.bottom > myRect->top )
			return 1;
	return 0;
}

/* (draw.h) In the column just cleared by SurfaceDrawBoard on the sprite surface, a rect there is
 * within s_redrawn (it reaches from the column's top to the board's bottom, and Bounce's blobs
 * are below their cells' tops): drawn as tiles, at the rect's top snapped to the grid
 * (s_frame_tiles: on a cell the same as s_on_cell's), within the board unless the rect is above
 * its top (row 0) - drawn as they would be then */
void DrawColumnBlob( int player, int x, int top, int blob, int state, int charred )
{
	uint16_t tile;
	uint8_t pal;
	if( blob == kGray )
	{
		tile = TILE_GRAY + state * 4;
		pal = PAL_GRAYS;
	}
	else if( blob >= kFirstBlob && blob <= kLastBlob )
	{
		tile = TILE_BLOB + state * 4;
		pal = draw_blob_pal( blob, charred );
	}
	else
		return;
	if( top < kBlobVertSize )
	{
		MRect r;
		r.top = top;
		r.left = x * kBlobHorizSize;
		r.bottom = top + kBlobVertSize;
		r.right = r.left + kBlobHorizSize;
		if( blob == kGray )
			SurfaceDrawAlpha( &r, kGray, kLight, state );
		else
			SurfaceDrawBlob( player, &r, blob, state, charred );
		return;
	}
	video_tile4( (uint8_t)( s_board_x[player] / 8 + x * 2 ),
	             (uint8_t)( ( BOARD0_Y + two_thirds( top - kBlobVertSize ) - TILE_Y0 + 4 ) >> 3 ), tile, pal );
}

#ifdef __Z88DK_ZXNEXT__
#include "next_mem.h"
/* (draw_column_asm.asm) */
extern const signed char *dc_grid, *dc_suction, *dc_charred;
extern uint16_t dc_gain, dc_entry, dc_tile_blob, dc_tile_gray;
extern int16_t dc_top;
extern uint8_t dc_count, dc_blink, dc_frac, dc_row_add, dc_pal_grays, dc_pal_charred, dc_clear_rows, dc_mode;
extern uint16_t dc_clear;
#define BOARD_ROW0 ( ( BOARD0_Y - TILE_Y0 ) / 8 ) /* (draw.c's) */
int16_t draw_column_tiles( void );

extern MRect fg_rect;
extern int fg_player;
extern uint8_t fg_count, fg_pattern, fg_pal, fg_clean;
void draw_falling_grays( void );

/* (draw.h) in Z80 code */
void DrawFallingGrays( int player, MRect *myRect, int n )
{
	MRect span;
	/* (the grays' cleaning only if a sprite meets the rects they go to: they are a column, one
	 * above the other, which the grays drawn meet only edge to edge) */
	span = *myRect;
	span.top -= kBlobVertSize * n;
	span.bottom = myRect->top;
	fg_clean = (uint8_t)DrawSpritesIn( player, &span );
	fg_rect = *myRect;
	fg_player = player;
	fg_count = (uint8_t)n;
	fg_pattern = SPR_GRAY + kGrayNoBlink;
	fg_pal = PAL_GRAYS;
	draw_falling_grays( );
	*myRect = fg_rect;
}

/* (draw.h) the loop and DrawColumnBlob's tiles, in Z80 code */
int DrawColumnBlobs( int player, int x, const MRect *board, int n, const signed char *grid,
                     const signed char *suction, const signed char *charred, int top, int gain,
                     int blink, int losing )
{
	/* (SurfaceDrawBoard's: the tiles under board cleared - s_clear_tiles' rows, its two columns -
	 * by the Z80 code, first; and the rect noted) */
	int16_t r0 = ( BOARD0_Y + two_thirds( board->top - kBlobVertSize ) - TILE_Y0 ) >> 3;
	int16_t r1 = ( BOARD0_Y + two_thirds( board->bottom - kBlobVertSize ) - TILE_Y0 + 7 ) >> 3;
	if( r0 < BOARD_ROW0 ) r0 = BOARD_ROW0;
	if( r1 > BOARD_ROW0 + 24 ) r1 = BOARD_ROW0 + 24;
	dc_clear_rows = r1 > r0 ? (uint8_t)( r1 - r0 ) : 0;
	dc_clear = TILEMAP_ADDR + ( r0 * TILEMAP_COLS + s_board_x[player] / 8 + x * 2 ) * 2;
	draw_redrawn[player] = *board;
	draw_redrawing[player] = 1;
	dc_grid = grid;
	dc_suction = suction;
	dc_charred = charred;
	dc_count = (uint8_t)n;
	dc_blink = (uint8_t)blink;
	dc_gain = (uint16_t)gain;
	dc_top = (int16_t)top;
	dc_frac = 0;
	dc_entry = TILEMAP_ADDR + ( s_board_x[player] / 8 + x * 2 ) * 2;
	dc_tile_blob = TILE_BLOB;
	dc_tile_gray = TILE_GRAY;
	dc_row_add = BOARD0_Y - TILE_Y0 + 4;
	dc_pal_grays = PAL_GRAYS;
	dc_pal_charred = PAL_CHARRED;
	dc_mode = (uint8_t)losing;
	return draw_column_tiles( );
}
#endif
