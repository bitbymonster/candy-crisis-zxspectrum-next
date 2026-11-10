// zap.cpp

#include "SDLU.h"

#include "main.h"
#include "players.h"
#include "zap.h"
#include "grays.h"
#include "soundfx.h"
#include "gworld.h"
#include "graphics.h"
#include "gameticks.h"
#include "level.h"
#include "random.h"
#include "tweak.h"
#include "blitter.h"
#include "font.h"
#include "score.h"
#include "hiscore.h"

#include <stdlib.h>

signed char death[2][kGridAcross][kGridDown];
Combo potentialCombo[2]; /* (port: from hiscore.c, whose globals the Next build keeps in its bank) */
int zapIteration[2];
int grenadeFrame[2] = {kBlastFrames + 1, kBlastFrames + 1}, zapScoreFrame[2];
MPoint zapScorePt[2];
MRect grenadeRect[2];
SkittlesFontPtr zapFont, zapOutline;
char zapScore[2][20] = { "", "" };
int zapScoreWidth[2];
int zapScoreR[2], zapScoreG[2], zapScoreB[2];
/* (port: the original's InitZapStyle works these out - for each frame's distance position[]
 * {0, 10, 20, 28, 35, 42, 48, 54, 60, 64, 68, 70, 72, 73, 73, 74, 74, 75, 75, 75} and each angle
 * offset[] {-30, -50, -70, 0, -110, -130, -150} degrees, floor( 0.5 + position * cos( angle ) )
 * and the same with sin - in floating point; here they are its results, printed by the same
 * expressions) */
/* (port: GetZapStyle's, here for DrawSplat too) */
static const int chunkGraphic[] = { kSquish1, kSquish1, kSquish1, kSquish1, kSquish1, 
							 kSquish2, kSquish2, kSquish2, kSquish2, kSquish2,
							 kSquish3, kSquish3, kSquish3, kSquish3, kSquish3,
							 kSquish4, kSquish4, kSquish4, kSquish4, kSquish4 };

const signed char zapOffsetX[7][kZapFrames] = {
	{ 0, 9, 17, 24, 30, 36, 42, 47, 52, 55, 59, 61, 62, 63, 63, 64, 64, 65, 65, 65 },
	{ 0, 6, 13, 18, 22, 27, 31, 35, 39, 41, 44, 45, 46, 47, 47, 48, 48, 48, 48, 48 },
	{ 0, 3, 7, 10, 12, 14, 16, 18, 21, 22, 23, 24, 25, 25, 25, 25, 25, 26, 26, 26 },
	{ 0, 10, 20, 28, 35, 42, 48, 54, 60, 64, 68, 70, 72, 73, 73, 74, 74, 75, 75, 75 },
	{ 0, -3, -7, -10, -12, -14, -16, -18, -21, -22, -23, -24, -25, -25, -25, -25, -25, -26, -26, -26 },
	{ 0, -6, -13, -18, -22, -27, -31, -35, -39, -41, -44, -45, -46, -47, -47, -48, -48, -48, -48, -48 },
	{ 0, -9, -17, -24, -30, -36, -42, -47, -52, -55, -59, -61, -62, -63, -63, -64, -64, -65, -65, -65 },
};
const signed char zapOffsetY[7][kZapFrames] = {
	{ 0, -5, -10, -14, -17, -21, -24, -27, -30, -32, -34, -35, -36, -36, -36, -37, -37, -37, -37, -37 },
	{ 0, -8, -15, -21, -27, -32, -37, -41, -46, -49, -52, -54, -55, -56, -56, -57, -57, -57, -57, -57 },
	{ 0, -9, -19, -26, -33, -39, -45, -51, -56, -60, -64, -66, -68, -69, -69, -70, -70, -70, -70, -70 },
	{ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
	{ 0, -9, -19, -26, -33, -39, -45, -51, -56, -60, -64, -66, -68, -69, -69, -70, -70, -70, -70, -70 },
	{ 0, -8, -15, -21, -27, -32, -37, -41, -46, -49, -52, -54, -55, -56, -56, -57, -57, -57, -57, -57 },
	{ 0, -5, -10, -14, -17, -21, -24, -27, -30, -32, -34, -35, -36, -36, -36, -37, -37, -37, -37, -37 },
};

void ZapScoreDisplay( int player, int amount, int multiplier, int x, int y, int c )
{
	char *scan;

	if( amount     > 0 && 
	    multiplier > 0 && 
	    x >= 0 && x < kGridAcross &&
	    y >= 0 && y < kGridDown   &&
	    c >= kFirstBlob && c <= (kLastBlob+1) )
	{
		zapScorePt[player].v = y * kBlobVertSize  + 6;
		zapScorePt[player].h = x * kBlobHorizSize + 6;

		zapScoreR[player] = glowColors[c][0];
		zapScoreG[player] = glowColors[c][1];
		zapScoreB[player] = glowColors[c][2];

		/* (port: the original's SDL_snprintf( ..., (multiplier == 1)? "%d": "%d*%d", amount,
		 * multiplier ), and its width in the zap font) */
		scan = PortFormatInt( zapScore[player], amount );
		if( multiplier != 1 )
		{
			*scan++ = '*';
			PortFormatInt( scan, multiplier );
		}
		zapScoreWidth[player] = DrawZapScoreWidth( zapScore[player] );
		
		if( (zapScorePt[player].h + zapScoreWidth[player] + 8) > (kGridAcross * kBlobHorizSize) )
		{
			zapScorePt[player].h = (kGridAcross * kBlobHorizSize) - zapScoreWidth[player] - 8;
		}
	}
}

/* (port: the original sizes a group (SizeUp: GetChainSize, then CleanSize to put the grid back)
 * from each of its blobs in turn, recursively, which on the Z80 took most of a tick when the board
 * was full.  A group's size is the same from any of its blobs, and the scan changes only the
 * suction, never the grid, so here each group is sized once: s_group leaves its blobs negated, as
 * GetChainSize does, so that the scan passes over them (they are no longer a colour), and the grid
 * is put back after the scan (s_groups_back) - a group that pops, at once (s_group_back), for
 * RemoveBlobs.  The fill is a loop over a list of cells, not a recursion.) */
static unsigned char s_cells[kGridAcross * kGridDown]; /* (a group's cells: x << 4 | y) */

static int s_group( signed char myGrid[kGridAcross][kGridDown], int x0, int y0 )
{
	signed char color = myGrid[x0][y0];
	unsigned char n = 1, i = 0, c, x, y;
	s_cells[0] = (unsigned char)( x0 << 4 | y0 );
	myGrid[x0][y0] = -color;
	while( i < n )
	{
		c = s_cells[i++];
		x = c >> 4;
		y = c & 15;
		if( x > 0 && myGrid[x-1][y] == color )
		{
			myGrid[x-1][y] = -color;
			s_cells[n++] = c - 16;
		}
		if( x < kGridAcross-1 && myGrid[x+1][y] == color )
		{
			myGrid[x+1][y] = -color;
			s_cells[n++] = c + 16;
		}
		if( y > 0 && myGrid[x][y-1] == color )
		{
			myGrid[x][y-1] = -color;
			s_cells[n++] = c - 1;
		}
		if( y < kGridDown-1 && myGrid[x][y+1] == color )
		{
			myGrid[x][y+1] = -color;
			s_cells[n++] = c + 1;
		}
	}
	return n;
}

static void s_group_back( signed char myGrid[kGridAcross][kGridDown], int n )
{
	while( n-- )
	{
		unsigned char c = s_cells[n];
		myGrid[c >> 4][c & 15] = -myGrid[c >> 4][c & 15];
	}
}

static void s_groups_back( signed char myGrid[kGridAcross][kGridDown] )
{
	signed char *g = &myGrid[0][0];
	unsigned char i;
	for( i=0; i<kGridAcross * kGridDown; i++, g++ )
		if( *g < 0 )
			*g = -*g;
}

void ZapBlobs( int player )
{
	int x, y, cluster, clusterCount = 0, multiplier, amount = 0;
	int zapFocusX = -1, zapFocusY = -1, zapFocusC = 0;
	
	
	zapScorePt[player].v = 0;
	zapScoreFrame[player] = 0;
	
	switch( chain[player] )
	{
		case 1:  multiplier = 1;                  break;
		default: multiplier = 2 << chain[player]; break;
	}

	for( y=kGridDown-1; y>=0; y-- )
	{
		for( x=kGridAcross-1; x>=0; x-- )
		{
			if( grid[player][x][y] >= kFirstBlob &&
				grid[player][x][y] <= kLastBlob &&
				suction[player][x][y] != kInDeath )
			{
				/* (port: s_group, each group sized once: see there) */
				cluster = s_group( grid[player], x, y );
				if( cluster >= kBlobClusterSize )
				{
					s_group_back( grid[player], cluster );
					clusterCount++;
					zapFocusX = x;
					zapFocusY = y;
					zapFocusC = grid[player][x][y];
					
					amount += cluster * 10;
					
					multiplier += cluster - kBlobClusterSize;
					
					RemoveBlobs( player, x, y, grid[player][x][y], 0 );
				}
			}
		}
	}
	s_groups_back( grid[player] );

	if( clusterCount > 0 )
	{
		switch( clusterCount )
		{
			case 1:                     break;
			case 2:   multiplier += 3;  break;
			case 3:   multiplier += 6;  break;
			case 4:   multiplier += 12; break;
			default:  multiplier += 24; break;
		}

		if( multiplier > 999 ) multiplier = 999;
		/* (port: the products as long: they pass 32767) */
		CalculateGrays( 1-player, (int)( (long)amount * multiplier / difficulty[player] ) );
		potentialCombo[player].value += (long)amount * multiplier;
		
		if( players == 1 ) amount *= ((level <= kLevels)? level: 1);
		score[player] += (long)amount * multiplier;
		
		ZapScoreDisplay( player, amount, multiplier, zapFocusX, zapFocusY, zapFocusC );
	}
	
	blobTime[player] = GameTickCount( );
	
	if( clusterCount > 0 )
	{
		chain[player]++;
		role[player] = kKillBlobs;
		PlayStereoFrequency( player, kSquishy, zapIteration[player]++ );
	}
	else
	{
		if( control[player] == kPlayerControl )
		{
			SubmitCombo( &potentialCombo[player] );
		}
		
		SetupGrays( player );
		role[player] = kDropGrays;
		
		if( BusyDroppingGrays( player ) )
		{
			PlayStereoFrequency( player, kWhistle, player );
		}
	}
}

void RemoveBlobs( int player, int x, int y, int color, int generation )
{
	if( (x<0) || (x>=kGridAcross) || (y<0) || (y>=kGridDown) )
		return;
	
	if( grid[player][x][y] == kGray )
	{
		suction[player][x][y] = kGrayBlink1;
		death[player][x][y] = -8 - generation;
		return;
	}
	
	if( grid[player][x][y] != color || suction[player][x][y] == kInDeath )
		return;
	
	suction[player][x][y] = kInDeath;
	death[player][x][y] = -12 - generation;
	
	RemoveBlobs( player, x-1, y,   color, generation+3 );
	RemoveBlobs( player, x+1, y,   color, generation+3 );
	RemoveBlobs( player, x,   y-1, color, generation+3 );
	RemoveBlobs( player, x,   y+1, color, generation+3 );
}

/* (port: KillBlobs's scan for the cells it draws: the next from i (x * kGridDown + y) of the
 * board at g_zap_grid (its suction at g_zap_suction) that is a blob in its death or a gray dying;
 * kGridAcross * kGridDown if none.  On the Next, zap_asm.asm's, the same in Z80 assembly.) */
signed char *g_zap_grid, *g_zap_suction;
#ifdef __SDCC
unsigned char zap_next_dying( unsigned char i ) __z88dk_fastcall;
#else
static unsigned char zap_next_dying( unsigned char i )
{
	for( ; i < kGridAcross * kGridDown; i++ )
	{
		if( ( g_zap_grid[i] >= kFirstBlob && g_zap_grid[i] <= kLastBlob && g_zap_suction[i] == kInDeath ) ||
		    ( g_zap_grid[i] == kGray && g_zap_suction[i] == kGrayBlink1 ) )
			break;
	}
	return i;
}
#endif

/* (port: what KillBlobs last drew on each cell of each board (x * kGridDown + y): the original
 * draws each dying cell every tick, but its picture changes only every 2 to 8 ticks, and nothing
 * else draws on a dying cell while it dies.  So a cell is drawn only when its picture is not the
 * one it shows.  KILL_UNKNOWN for a cell not drawn by the last tick's KillBlobs; all of a board's
 * forgotten when its last call was not the tick before (another pop, a new round...): the
 * tick's low 16 bits.  On the
 * Next, in bank 21 with the code (zap_asm.asm): main memory has no room.) */
#define KILL_UNKNOWN 0xff
#ifdef __SDCC
extern unsigned char g_kill_shown[2][kGridAcross * kGridDown];
extern unsigned short g_kill_tick[2];
#else
static unsigned char g_kill_shown[2][kGridAcross * kGridDown];
static unsigned short g_kill_tick[2];
#endif

void KillBlobs( int player )
{
	int x,y;
	/* (port: only the cells it draws visited, in the same order (zap_next_dying, in asm on the
	 * Next), through pointers into the player's arrays, as sdcc works out grid[player][x][y]
	 * afresh at each use; and the tables static, as sdcc copies a local table onto the stack at
	 * each call: together most of this function's time) */
	signed char *g, *s, *d;
	unsigned char i, base, state, kind, *shown;
	MTicks now;
	static const int   position[] = { 0, 15, 27, 39, 51, 63, 72, 81, 90, 99, 105,111,117,123,126,129,131,132,133,134,135,135,136,136,137,137,138,138,138,139,139,139,139,140,140,140 };
	static const int   shading [] =
    {
        _5TO8(20),
        _5TO8(21),
        _5TO8(22),
        _5TO8(23),
        _5TO8(24),
        _5TO8(25),
        _5TO8(26),
        _5TO8(27),
        _5TO8(28),
        _5TO8(29),
        _5TO8(30),
        _5TO8(31),
        _5TO8(31),
        _5TO8(31),
        _5TO8(31),
        _5TO8(31),
        _5TO8(31),
        _5TO8(31),
        _5TO8(31),
        _5TO8(31),
        _5TO8(31),
        _5TO8(31),
        _5TO8(31),
        _5TO8(30),
        _5TO8(29),
        _5TO8(28),
        _5TO8(26),
        _5TO8(24),
        _5TO8(21),
        _5TO8(18),
        _5TO8(15),
        _5TO8(12),
        _5TO8(9),
        _5TO8(6),
        _5TO8(3),
        _5TO8(0)
    };
	static const int   blobGraphic[kZapFrames] = { kDying,   kDying,   kDying,   kDying,   kSquish1,
								            kSquish1, kSquish1, kSquish1, kSquish2, kSquish2, 
			 					            kSquish2, kSquish2, kSquish3, kSquish3, kSquish3,
								            kSquish3, kSquish4, kSquish4, kSquish4, kSquish4 },
		  		grayGraphic[kZapFrames] = { kGrayBlink1, kGrayBlink1, kGrayBlink1,
		  						            kGrayBlink1, kGrayBlink1, kGrayBlink1, 
		  						            kGrayBlink2, kGrayBlink2, kGrayBlink2,
		  						            kGrayBlink2, kGrayBlink2, kGrayBlink2, 
		  						            kGrayBlink3, kGrayBlink3, kGrayBlink3,
		  					            	kGrayBlink3, kGrayBlink3, kGrayBlink3, 
		  						            kGrayBlink3, kGrayBlink3 };
	MRect myRect;
	MBoolean busy = false; /* (port: no dPoint, oPoint, scan: DrawZapScore, below) */
	
	now = GameTickCount( );
	if( blobTime[player] > now )
		return;

	blobTime[player]++;

	/* (port: g_kill_shown: see there) */
	shown = g_kill_shown[player];
	if( (unsigned short)( g_kill_tick[player] + 1 ) != (unsigned short)now )
		memset( shown, KILL_UNKNOWN, kGridAcross * kGridDown );
	g_kill_tick[player] = (unsigned short)now;

	SDLU_AcquireSurface( playerSurface[player] );
	
	// clear grenade sprite
	if( grenadeFrame[player] <= kBlastFrames )
	{
		CleanSpriteArea( player, &grenadeRect[player] );
		if( grenadeFrame[player] == kBlastFrames ) grenadeFrame[player]++;
	}
		
	g_zap_grid = &grid[player][0][0];
	g_zap_suction = &suction[player][0][0];
	x = 0;
	base = 0;
	for( i = zap_next_dying( 0 ); i < kGridAcross * kGridDown; i = zap_next_dying( i + 1 ) )
	{
		while( i >= base + kGridDown )
		{
			base += kGridDown;
			x++;
		}
		y = i - base;
		g = g_zap_grid + i;
		s = g_zap_suction + i;
		d = &death[player][0][0] + i;
		{
			/* (port: what each cell shows worked out, then drawn only if it changed, both kinds
			 * by the same code: g_kill_shown.  KILL_UNKNOWN: the cell emptied.) */
			kind = 0;
			if( *g >= kFirstBlob &&  // if a blob is dying
				*g <= kLastBlob &&
				*s == kInDeath )
			{
				(*d)++;
				busy = true;
				
				CalcBlobRect( x, y, &myRect );
				
				kind = 1;
				if( *d == kZapFrames )
				{
					*g = kEmpty;
					*s = kNoSuction;
					charred[player][x][y] = kNoCharring;
					state = KILL_UNKNOWN;
				}
				else if( *d >= 0 && *d < kZapFrames ) // draw its death
					state = (unsigned char)blobGraphic[ *d ];
				else
					state = (blobTime[player] & 2)? kFlashDarkBlob: kNoSuction;
			}
			else
			{
				if( *g == kGray &&					// gray dying
					*s == kGrayBlink1 )
				{
					CalcBlobRect( x, y, &myRect );
					
					if( *d >= 0 && *d <= kZapFrames )
					{
						kind = 2;
						if( *d == kZapFrames )
						{
							*g = kEmpty;
							*s = kNoSuction;
							state = KILL_UNKNOWN;
						}
						else
						{
							state = (unsigned char)grayGraphic[ *d ];
							busy = true;
						}
					}
					
					(*d)++;
				}
			}
			if( kind )
			{
				if( state == KILL_UNKNOWN || shown[i] != state )
				{
					shown[i] = state;
					if( kind == 2 && state != KILL_UNKNOWN )
					{
						SurfaceDrawBoard( player, &myRect );
						SurfaceDrawAlpha( &myRect, kGray, kLight, state );
					}
					else
						SurfaceDrawBlob( player, &myRect, *g, state == KILL_UNKNOWN? kNoSuction: state,
						                 kNoCharring );
					CleanSpriteArea( player, &myRect );
				}
				else if( DrawSpriteCount( player ) )
					CleanSpriteArea( player, &myRect );
				if( kind == 1 && *d >= 0 && *d <= kZapFrames )
					CleanChunks( player, x, y, *d, character[player].zapStyle );
			}
		}
	}
	
	// draw score info above blobs but below chunks and explosions
	
	if( zapScoreFrame[player] < arrsize(position) )
	{
		myRect.top    = zapScorePt[player].v - (position[zapScoreFrame[player]    ]);
		myRect.left   = zapScorePt[player].h;
		myRect.bottom = zapScorePt[player].v - (position[zapScoreFrame[player] - 1]) + 15;
		myRect.right  = myRect.left + zapScoreWidth[player];
		CleanSpriteArea( player, &myRect );

		if( zapScoreFrame[player] < arrsize(position)-1 )
		{		
			SDLU_AcquireSurface( playerSpriteSurface[player] );	
			
			/* (port: the original's characters, each in the zap font then its outline, by
			 * SurfaceBlitWeightedCharacter from myRect's top left: here the text at once, as
			 * sprites - draw.h DrawZapScore) */
			DrawZapScore( player, zapScore[player], myRect.top, myRect.left, zapScoreR[player],
			              zapScoreG[player], zapScoreB[player], shading[zapScoreFrame[player]] );
			
			SDLU_ReleaseSurface( playerSpriteSurface[player] );	

			zapScoreFrame[player]++;
			busy = true;
		}	
	}
		
	///////////////////////////////////////////////////////////////

	x = 0;
	base = 0;
	for( i = zap_next_dying( 0 ); i < kGridAcross * kGridDown; i = zap_next_dying( i + 1 ) )
	{
		while( i >= base + kGridDown )
		{
			base += kGridDown;
			x++;
		}
		y = i - base;
		g = g_zap_grid + i;
		s = g_zap_suction + i;
		d = &death[player][0][0] + i;
		{
			if( *g >= kFirstBlob &&  // if a blob is dying
				*g <= kLastBlob &&
				*s == kInDeath &&
				*d >= 0 && *d < kZapFrames ) // draw chunks (after all that stuff)
			{
				DrawChunks( player, x, y, *d, character[player].zapStyle );
			}
		}
	}
	
	SDLU_ReleaseSurface( playerSurface[player] );
	
	if( grenadeFrame[player] < kBlastFrames )
	{
		busy = true;
		
		SDLU_AcquireSurface( playerSpriteSurface[player] );
		
		myRect.top = grenadeFrame[player] * kBlastHeight;
		myRect.left = 0;
		myRect.bottom = myRect.top + kBlastHeight;
		myRect.right = kBlastWidth;
		
		SurfaceBlitAlpha(  playerSpriteSurface[player],  blastSurface,  blastMaskSurface,  playerSpriteSurface[player],
						  &grenadeRect[player],         &myRect,       &myRect,           &grenadeRect[player]          );

		grenadeFrame[player]++;

		SDLU_ReleaseSurface( playerSpriteSurface[player] );
	}
	
	if( !busy && role[player] == kKillBlobs )
	{
		blobTime[player] = GameTickCount( );
		halfway[player] = false;
		role[player] = kDropBlobs;
	}
}

int SizeUp( signed char myGrid[kGridAcross][kGridDown], int x, int y, int color )
{	
	int total;
	
	total = GetChainSize( myGrid, x, y, color );
	CleanSize( myGrid, x, y, color );
	
	return total;
}

int GetChainSize( signed char myGrid[kGridAcross][kGridDown], int x, int y, int color )
{
	int total;
	
	if( (x<0) || (x>=kGridAcross) || (y<0) || (y>=kGridDown) ) return 0;
	if( myGrid[x][y] != color ) return 0;

	myGrid[x][y] = -color;
	
	total = 1 + GetChainSize( myGrid, x-1, y, color )
			  + GetChainSize( myGrid, x+1, y, color )
			  + GetChainSize( myGrid, x, y-1, color )
			  + GetChainSize( myGrid, x, y+1, color );
	
	return total;
}

void CleanWithPolish( signed char myGrid[kGridAcross][kGridDown], signed char polish[kGridAcross][kGridDown], int x, int y, int color )
{
	if( (x<0) || (x>=kGridAcross) || (y<0) || (y>=kGridDown) ) return;
	
	if( myGrid[x][y] == -color )
	{
		myGrid[x][y] = color;
		polish[x][y] = true;
		
		CleanWithPolish( myGrid, polish, x-1, y, color );
		CleanWithPolish( myGrid, polish, x+1, y, color );
		CleanWithPolish( myGrid, polish, x, y-1, color );
		CleanWithPolish( myGrid, polish, x, y+1, color );
	}
}

void CleanSize( signed char myGrid[kGridAcross][kGridDown], int x, int y, int color )
{
	if( (x<0) || (x>=kGridAcross) || (y<0) || (y>=kGridDown) ) return;
	
	if( myGrid[x][y] == -color )
	{
		myGrid[x][y] = color;
		
		CleanSize( myGrid, x-1, y, color );
		CleanSize( myGrid, x+1, y, color );
		CleanSize( myGrid, x, y-1, color );
		CleanSize( myGrid, x, y+1, color );
	}
}

void CleanChunks( int player, int x, int y, int level, int style )
{
	int count, color, type;
	MRect chunkRect;
	
	/* (port: the original erases the chunks drawn the tick before, and where they will be drawn
	 * now; the port's sprite lists are begun again each tick (draw.c), so there is nothing to
	 * erase - and finding the places takes long on the Z80) */
	(void)count; (void)color; (void)type; (void)chunkRect; (void)player; (void)x; (void)y; (void)level; (void)style;
	return;
	
    SDLU_AcquireSurface( playerSpriteSurface[player] );
		
    for( count=-3; count<=3; count++ )
    {
        if( count != 0 )
        {
            if( level > 0 )
            {
                CalcBlobRect( x, y, &chunkRect );
                GetZapStyle( player, &chunkRect, &color, &type, count, level-1, style );
                CleanSpriteArea( player, &chunkRect );
            }
            
            if( level < kZapFrames )
            {
                CalcBlobRect( x, y, &chunkRect );
                GetZapStyle( player, &chunkRect, &color, &type, count, level, style );
                CleanSpriteArea( player, &chunkRect );
            }
        }
    }
    
    SDLU_ReleaseSurface( playerSpriteSurface[player] );
}

void DrawChunks( int player, int x, int y, int level, int style )
{
	int count, color, type;
	MRect chunkRect;
	
    SDLU_AcquireSurface( playerSpriteSurface[player] );
    
    /* (port: two chunks a blob, -2 and 2 of the original's six, -3 to 3: on the Z80 the six
     * took too long, and more than the sprites can show) */
    for( count=-2; count<=2; count+=4 )
    {
        if( count != 0 )
        {
            CalcBlobRect( x, y, &chunkRect );
            color = grid[player][x][y];
            GetZapStyle( player, &chunkRect, &color, &type, count, level, style );
            SurfaceDrawSprite( &chunkRect, color, type );
        }
    }
    
    SDLU_ReleaseSurface( playerSpriteSurface[player] );
}

void CleanSplat( int player, int x, int y, int level )
{
	int count;
	MRect chunkRect, cellRect;

	/* (port: what the chunks' rects would clean is the sprites drawn on the board so far this
	 * tick (draw.c) that meet them: if none meets the box round them all, nothing) */
	if( !DrawSpriteCount( player ) )
		return;
	{
		int l, dx0 = 127, dx1 = -128, dy0 = 127, dy1 = -128, dx, dy;
		for( count=-2; count<=2; count++ )
			for( l=level-1; l<=level; l++ )
				if( count != 0 && l >= 0 && l < kZapFrames )
				{
					dx = zapOffsetX[count+3][l];
					dy = zapOffsetY[count+3][l];
					if( dx < dx0 ) dx0 = dx;
					if( dx > dx1 ) dx1 = dx;
					if( dy < dy0 ) dy0 = dy;
					if( dy > dy1 ) dy1 = dy;
				}
		if( dx0 > dx1 )
			return; /* (no rect) */
		chunkRect.left = x * kBlobHorizSize + dx0;
		chunkRect.right = x * kBlobHorizSize + kBlobHorizSize + dx1;
		chunkRect.top = y * kBlobVertSize + dy0;
		chunkRect.bottom = y * kBlobVertSize + kBlobVertSize + dy1;
		if( !DrawSpritesIn( player, &chunkRect ) )
			return;
	}

    SDLU_AcquireSurface( playerSpriteSurface[player] );
    
    /* (port: the original's CalcBlobRect( x, y, &chunkRect ) and GetZapStyle( player,
     * &chunkRect, &color, &type, count, level or level-1, 4 ) for each chunk; here the cell's
     * rect once, and GetZapStyle's style 4 directly) */
    CalcBlobRect( x, y, &cellRect );
    for( count=-2; count<=2; count++ )
    {
        if( count != 0 )
        {
            if( level > 0 )
            {
                chunkRect = cellRect;
                OffsetMRect( &chunkRect, zapOffsetX[count+3][level-1], zapOffsetY[count+3][level-1] );
                CleanSpriteArea( player, &chunkRect );
            }
            
            if( level < kZapFrames )
            {
                chunkRect = cellRect;
                OffsetMRect( &chunkRect, zapOffsetX[count+3][level], zapOffsetY[count+3][level] );
                CleanSpriteArea( player, &chunkRect );
            }
        }
    }
    
    SDLU_ReleaseSurface( playerSpriteSurface[player] );
}

void DrawSplat( int player, int x, int y, int level )
{
	int count;
	MRect chunkRect;
	
    SDLU_AcquireSurface( playerSpriteSurface[player] );
    
    /* (port: the original's CalcBlobRect( x, y, &chunkRect ) and GetZapStyle( player,
     * &chunkRect, &color, &type, count, level, 4 ) for each chunk; here the cell's rect once, and
     * GetZapStyle's style 4 directly) */
    if( level < kZapFrames )
    {
        /* (and the chunk's rect worked out in place, and drawn as SurfaceDrawAlpha( &chunkRect,
         * kGray, kLight, type ) would draw it there: draw.h DrawGrayChunk) */
        int left = x * kBlobHorizSize, top = y * kBlobVertSize, type = chunkGraphic[level];
        for( count=-2; count<=2; count++ )
        {
            if( count != 0 )
            {
                chunkRect.left = left + zapOffsetX[count+3][level];
                chunkRect.top = top + zapOffsetY[count+3][level];
                chunkRect.right = chunkRect.left + kBlobHorizSize;
                chunkRect.bottom = chunkRect.top + kBlobVertSize;
                DrawGrayChunk( player, &chunkRect, type );
            }
        }
    }
    
    SDLU_ReleaseSurface( playerSpriteSurface[player] );
}

void InitZapStyle( void )
{
	/* (port: the original loads the zap fonts here, and works out the tables above) */
}


void GetZapStyle( int player, MRect *myRect, int *color, int *type, int which, int level, int style )
{
	/* (port: the tables static, here and below: sdcc copies a local table onto the stack at
	 * each call, and this is called for each chunk) */
	(void) color; // later
	*type = chunkGraphic[level];
	
	switch(  style )
	{
		case 0:
		{
			static const int direction[7][2] = { {0, -2}, {-2,-1}, {-2,1}, {0,0}, {2,-1}, {2,1}, {0, 2} };
			static const int position[kZapFrames] = {0, 5, 9, 13, 17, 21, 24, 26, 30, 33, 35, 37, 39, 41, 42, 43, 43, 44, 44, 44 };
			
			OffsetMRect( myRect, direction[which+3][0] * position[level],
								direction[which+3][1] * position[level] );
			break;
		}

				
		case 1:
		{
			const int xVelocity = 3;
			static const int yOffset[3][kZapFrames]   = {  { -4, -8, -12, -17, -22, -26, -30, -33, -36, -39, -41, -42, -43, -44, -44, -44, -43, -42, -41, -39 },
											        { -4, -7, -10, -14, -18, -21, -23, -25, -26, -27, -27, -27, -26, -25, -23, -21, -18, -14, -10, -7 },
											        { -2, -4, -5, -6, -7, -8, -9, -10, -10, -11, -11, -11, -10, -9, -8, -7, -6, -5, -3, -1 } };

			OffsetMRect( myRect, xVelocity * level * which, yOffset[abs(which)-1][level] );
			
			break;
		}
		
		case 2:
		{
			static const int position[kZapFrames] = {0, 5, 9, 13, 17, 21, 24, 27, 30, 33, 35, 37, 39, 41, 42, 43, 43, 44, 44, 44 };
			
			OffsetMRect( myRect, 0, position[level] * which );
			break;
		}
		
		case 3:
		{
			/* (port: the original, in floating point, with fLevel = level / 2.0:
			 * (int)((player? -1.0: 1.0) * abs(which) * fLevel * (fLevel-1)) and
			 * (int)((which-3) * fLevel); the same in whole numbers, which round towards 0 as the
			 * casts do) */
			OffsetMRect( myRect, (player? -1: 1) * ( abs(which) * level * (level-2) / 4 ), (which-3) * level / 2 );
			break;
		}
		
		case 4:
		{
			OffsetMRect( myRect, zapOffsetX[which+3][level],
							 	 zapOffsetY[which+3][level] );
			
			break;
		}
	}
}
