/* The port's display (draw.c): the one drawing function that is in a bank on the Next (main
 * memory is full), Bounce's (src/game/grays.c) */
#include "main.h"
#include "gworld.h"
#include "graphics.h"
#include "blitter.h"

#include "assets.h"
#include "video.h"
#include "draw_local.h"

static const int16_t s_board_x[2] = { BOARD0_X, BOARD1_X };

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
