// chunks.c (port: zap.c's DrawChunks, with a table of its offsets)
#include "far.h" /* (port: first: the Next build's switchable banks) */

/* (port: the original's DrawChunks is in zap.c; here, in bank 22 on the Next with the table
 * below (next_cc.sh --bss), as bank 21, with the rest of zap.c, and main memory have no room.
 * Bank 22 is mapped for the call by its stub, also while victory.c (bank 23) calls KillBlobs.) */

#include "SDLU.h"

#include "main.h"
#include "zap.h"
#include "level.h"
#include "gworld.h"

/* (port: DrawChunks's offsets from the blob's cell, for each player's style: for chunk c (0: the
 * original's which -2, 1: 2) at frame level, what GetZapStyle( player, rect, ..., which, level,
 * style ) adds to the cell's rect.  They depend only on the style (and for style 3 the player),
 * not on where the board is: worked out when a round starts (level.c BeginRound), and again if a
 * player's style has changed (players.c: solitaire's next level).  x in 16 bits: style 3's go to
 * 161.) */
static short s_dx[2][2][kZapFrames];
static signed char s_dy[2][2][kZapFrames];
static signed char s_style[2] = { -1, -1 };

void PrepareChunks( int player, int style )
{
	int c, level, color, type;
	MRect r;
	for( c = 0; c < 2; c++ )
		for( level = 0; level < kZapFrames; level++ )
		{
			r.top = r.left = r.bottom = r.right = 0;
			GetZapStyle( player, &r, &color, &type, c ? 2 : -2, level, style );
			s_dx[player][c][level] = r.left;
			s_dy[player][c][level] = (signed char)r.top;
		}
	s_style[player] = (signed char)style;
}

void DrawChunks( int player, int x, int y, int level, int style )
{
	/* (port: two chunks a blob, -2 and 2 of the original's six, -3 to 3: on the Z80 the six
	 * took too long, and more than the sprites can show.  The original's, for each:
	 * CalcBlobRect( x, y, &chunkRect ), GetZapStyle( player, &chunkRect, &color, &type, count,
	 * level, style ), SurfaceDrawSprite( &chunkRect, color, type ) on the sprite surface; here the
	 * offsets from PrepareChunks's table, and the sprite added directly: draw.h DrawBlobChunk) */
	MRect chunkRect;
	int left = x * kBlobHorizSize, top = y * kBlobVertSize, color = grid[player][x][y],
	    type = chunkGraphic[level];
	const short *dx;
	const signed char *dy;
	
	if( s_style[player] != style )
		PrepareChunks( player, style );
	/* (the two chunks' through pointers: sdcc works out each index afresh) */
	dx = &s_dx[player][0][level];
	dy = &s_dy[player][0][level];
	chunkRect.left = left + *dx;
	chunkRect.top = top + *dy;
	chunkRect.right = chunkRect.left + kBlobHorizSize;
	chunkRect.bottom = chunkRect.top + kBlobVertSize;
	DrawBlobChunk( player, &chunkRect, color, type );
	chunkRect.left = left + dx[kZapFrames];
	chunkRect.top = top + dy[kZapFrames];
	chunkRect.right = chunkRect.left + kBlobHorizSize;
	chunkRect.bottom = chunkRect.top + kBlobVertSize;
	DrawBlobChunk( player, &chunkRect, color, type );
}
