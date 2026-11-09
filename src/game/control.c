// control.c
#include "far.h" /* (port: first: the Next build's switchable banks) */

#include "main.h"
#include "control.h"
#include "moving.h"
#include "players.h"
#include "random.h"
#include "grays.h"
#include "zap.h"
#include "gameticks.h"
#include "level.h"
#include "tutorial.h"
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#ifdef __SDCC
/* (port: RandomBefore without its far call's stub: random_asm.asm's, in this bank) */
int port_random_before( int what ) __z88dk_fastcall;
#define RandomBefore( n ) port_random_before( n )
#endif

int destinationX[2], destinationR[2];
signed char tempGrid[kGridAcross][kGridDown];

#define PAD_DOWN (kGridDown + 4)
#define PAD_SIZE ((kGridAcross + 2) * PAD_DOWN)
#define PAD_AT(x, y) (((x) + 1) * PAD_DOWN + (y) + 2)
#define SENTINEL 0x7f /* (equal to no cell: not empty, a gray or a colour) */

/* s_b is at the start of a 256-byte page, followed by two more pages that the Z80 code's chain
 * test uses (control_asm.asm: its "seen" marks, and a cluster's cells), so that a cell's
 * address is the page and its index.  On the Next they are in bank 5 past the tile patterns
 * (src/next_mem.h AI_PAGES), mapped at 0x4000-0x7fff in place of game code for a search
 * (AI_ON, AI_OFF: nothing a search calls is in that code); elsewhere, in s_space, the pages
 * found there when first used. */
#ifdef __Z88DK_ZXNEXT__
#include <arch/zxn.h>
#include "next_mem.h"
static uint8_t s_mmu2, s_mmu3;
#define AI_ON() do { s_mmu2 = ZXN_READ_REG( 0x52 ); s_mmu3 = ZXN_READ_REG( 0x53 ); \
                     ZXN_NEXTREG( 0x52, 10 ); ZXN_NEXTREG( 0x53, 11 ); } while( 0 )
#define AI_OFF() do { ZXN_NEXTREGA( 0x52, s_mmu2 ); ZXN_NEXTREGA( 0x53, s_mmu3 ); } while( 0 )
#define s_space ( (unsigned char *)AI_PAGES )
#else
#define AI_ON() ( (void)0 )
#define AI_OFF() ( (void)0 )
static unsigned char s_space[3 * 256 + 255];
#endif
signed char *g_ai_board; /* (s_b) */
#define s_b g_ai_board

/* (port: the board's clusters, for TestAIDestination: each cell's cluster, numbered from 1, and
 * each cluster's size; worked out by s_clusters for a board, before a decision's placements) */
static uint8_t s_cluster[PAD_SIZE], s_cluster_size[kGridAcross * kGridDown + 1];
static uint8_t s_clusters_ready, s_clusters_pop;
static void s_clusters( signed char board[kGridAcross][kGridDown] );
static uint8_t s_pops( uint8_t p1, signed char c1, uint8_t p2, signed char c2 );

/* (port: the computer player's board search, below ScoreTemporaryGrid) */
static void s_load( void );
static void s_load_board( signed char board[kGridAcross][kGridDown] );
static int s_test( void );
static int32_t s_score( void );
/* (port: the search spread over ticks.  The original tries every placement when a piece comes,
 * which on the Next with the music takes many frames, and the game stops meanwhile.  Here
 * ChooseAIDestination draws its random numbers - the shuffle, and the final pick's, which no
 * test draws before - and AIControl then tries placements a tick until all are done (g_ai_tries
 * a tick; or if that is 0, as on the Next, as many as there is time for: s_think_tries), picks as
 * the original does, and starts moving a tick later.  So the same destination,
 * later by the ticks it took, and the random numbers in the same order (but AIControl's own,
 * which come later too).  The checks against the original (tools/logic_check.sh, z80_check.sh)
 * build with PORT_AI_EXACT: the whole search at once, as the original.) */
#ifndef PORT_AI_EXACT
#define AI_TRIES_A_TICK 3
/* (port) placements tried a tick; 0: as many as fit in the tick's time (the Next's: tests that
 * compare it with the host build, tools/screen_check.py, set AI_TRIES_A_TICK) */
#ifdef __Z88DK_ZXNEXT__
uint8_t g_ai_tries;
#include "music_play.h"
#include "video.h"
#else
uint8_t g_ai_tries = AI_TRIES_A_TICK;
#endif
typedef struct
{
	uint32_t tries;       /* placement i = testX * 4 + testR: to try */
	uint32_t ties;        /* those that scored best */
	int32_t best;         /* (bestValue) */
	uint8_t next;         /* the placement to look at next */
	uint8_t count;        /* in ties (currentBest + 1) */
	uint8_t on;           /* thinking */
	uint16_t pick;        /* the final pick's random number (RandomRaw) */
	signed char a, b;     /* the pair's colours then (a magic pair's change as it falls) */
} Think;
static Think s_think[2];
static void s_clusters_of( int player );
static void s_think_tries( Think *t, int player, uint8_t n );
static void s_think_end( Think *t, int player );
#if !defined( __Z88DK_ZXNEXT__ ) && !defined( __SDCC )
#include <stdio.h>
static signed char s_check_grid[2][kGridAcross][kGridDown], s_check_colors[2][2];
static int s_check_ai = -1, s_expect[2]; /* ($CC_CHECK_AI: each spread decision against the whole;
                                          * "all": each one shown) */
#endif
#endif

MTicks timeAI[2], timeMove[2];
MBoolean moveQuick[2];
AutoPatternPtr autoPattern = NULL;

void AutoControl( int player )
{
	if( autoPattern ) 
	{				
		switch( autoPattern->command )
		{
			case kMessage:
				StartBalloon( autoPattern->message );
				autoPattern++;
				break;
				
			case kIdleTicks:
				if( !tutorialTime )
				{
					tutorialTime = GameTickCount() + autoPattern->d1;
				}
				else
				{
					if( GameTickCount() >= tutorialTime )
					{
						tutorialTime = 0;
						autoPattern++;
					}
				}
				break;
			
			case kRetrieve:
				if( role[player] == kWaitForRetrieval )
				{
					nextA[player] = abs( autoPattern->d1 );
					nextB[player] = abs( autoPattern->d2 );
					nextM[player] = (autoPattern->d1 < 0);
					nextG[player] = (autoPattern->d1 == kBombBottom) && (autoPattern->d2 == kBombTop);
					
					if( !nextG[player] )
					{
						nextA[player] = pieceMap[ nextA[player] ];
						nextB[player] = pieceMap[ nextB[player] ];
					}
										
					role[player]  = kRetrieveBlobs;
					autoPattern++;
				}
				break;
			
			case kPosition:
				if( (role[player] != kFalling) || (blobX[player] == autoPattern->d1) )
				{
					autoPattern++;
				}
				else if( GameTickCount() >= timeMove[player] )
				{
					timeMove[player] = GameTickCount() + 12;
					
					if( blobX[player] > autoPattern->d1 )
					{
						if( CanGoLeft( player ) )
							GoLeft( player );
					}
					else
					{
						if( CanGoRight( player ) )
							GoRight( player );
					}
				}
				break;
			
			case kSpin:
				if( role[player] != kFalling )
				{
					autoPattern++;
				}
				else if( CanRotate( player ) )
				{
					DoRotate( player );
					autoPattern++;
				}
				break;

			case kBlockUntilLand:
				if( role[player] != kFalling ) 
				{
					autoPattern++;
				}			
				break;
			
			case kBlockUntilDrop:
				if( !dropping[player] ) DoDrop( player );

				if( role[player] != kFalling ) 
				{
					autoPattern++;
				}			
				break;

			case kPunish:
				if( role[player] == kWaitForRetrieval )
				{
					lockGrays[player] = autoPattern->d1;
					SetupGrays( player );
					blobTime[player] = GameTickCount( );
					role[player] = kDropGrays;

					autoPattern++;
				}
				break;
		
			case kComplete:
				EndTutorial( );
				break;
			
			case kBlockUntilComplete:
				if( role[player] == kWaitForRetrieval ) 
				{
					autoPattern++;
				}			
				break;
		}
	}
}

void PlayerControl( int player )
{
	int a = player, b = player;
	MBoolean moved = false;
	
	if( players == 1 )
	{
		a = 0;
		b = 1;
	}

	if( hitKey[a].left || hitKey[b].left )
	{
		if( GameTickCount() >= timeMove[player] )
		{
			timeMove[player] += 12;
			if( CanGoLeft( player ) )
				GoLeft( player );
		}
		
		moved = true;
	}
	
	if( hitKey[a].right || hitKey[b].right )
	{	
		if( GameTickCount() >= timeMove[player] )
		{
			timeMove[player] += 12;
			if( CanGoRight( player ) )
				GoRight( player );
		}
		
		moved = true;
	}
	
	if( !moved ) timeMove[player] = GameTickCount( );
	
	if( hitKey[a].rotate == 1 || hitKey[b].rotate == 1 )
	{
		if( CanRotate( player ) )
			DoRotate( player );
	}
	
	if( hitKey[a].drop == 1 || hitKey[b].drop == 1 )
	{
		DoDrop( player );
	}
	
	if( hitKey[a].drop == 0 && hitKey[b].drop == 0 )
	{
		StopDrop( player );
	}
}

void AIControl( int player )
{
#ifndef PORT_AI_EXACT
	if( s_think[player].on ) /* (port: the search, spread) */
	{
		AI_ON( );
		s_clusters_of( player );
		s_think_tries( &s_think[player], player, g_ai_tries );
		s_clusters_ready = 0;
		AI_OFF( );
		if( s_think[player].next == kGridAcross * 4 )
			s_think_end( &s_think[player], player );
		return;
	}
#endif
	if( timeAI[player] > GameTickCount() )
		return;
	
	timeAI[player] += moveQuick[player]? character[player].speedRush:
									     character[player].speedNormal;
	
	switch( RandomBefore( 2 ) )
	{
		case 0:
			if( destinationR[player] != blobR[player] )
			{
				if( CanRotate(player) )
				{
					DoRotate( player );
				}
			}
			break;
		
		case 1:
			if( destinationX[player] != blobX[player] ) 
			{
				if( destinationX[player] > blobX[player] )
				{
					if( CanGoRight( player ) )
						GoRight( player );
				}
				else
				{
					if( CanGoLeft( player ) )
						GoLeft( player );
				}
			}
			break;		
	}
	
	if( destinationX[player] == blobX[player] &&
		destinationR[player] == blobR[player] &&
		RandomBefore( 100 ) < character[player].intellect )
	{
		DoDrop( player );
	}
}

void ChooseAIDestination( int player )
{
	int testX, testR, testX2, testR2;
	int32_t value, bestValue = -9999999; /* (port: int32_t, as TestAIDestination's scores) */
	int x, y;
	int bestX[kGridAcross*4], bestR[kGridAcross*4], currentBest = -1;
	int rowDifference, totalTries, temp;
	MBoolean shouldTry[kGridAcross][4];
	
	timeAI[player] = GameTickCount( ) + 1;
	moveQuick[player] = true;
#ifndef PORT_AI_EXACT
	s_think[player].on = 0; /* (port: the last piece's search, if it landed first, given up) */
#endif
	
	if( grenade[player] )
	{
		bestValue = 0;
		currentBest = 2;
		
		for( testX = 0; testX < kGridAcross; testX++ )
		{
			rowDifference = GetRowHeight( player, testX );
			
			if( (rowDifference < kGridDown - 1) &&
					(grid[player][testX][rowDifference+1] >= kFirstBlob) &&
					(grid[player][testX][rowDifference+1] <= kLastBlob)     )
			{
				value = 0;

				for( x=0; x<kGridAcross; x++ )
				{
					for( y=0; y<kGridDown; y++ )
					{
						if( grid[player][x][y] == grid[player][testX][rowDifference+1] ) value++;
					}
				}
			
				if( value > bestValue )
				{
					bestValue = value;
					currentBest = testX;
				}
			}
		}
		
		destinationR[player] = upRotate;
		destinationX[player] = currentBest;
		return;
	}
	
	if( (GameTickCount() - startTime) <= 3600 )
	{
		for( testX = 0; testX < kGridAcross; testX++ )
		{
			rowDifference =  GetRowHeight( player, testX ) - character[player].autoSetup[testX];
			
			if( rowDifference >= 2 )
			{
				destinationR[player] = downRotate;
				destinationX[player] = testX;
				return;
			}
			
			if( rowDifference == 1 )
			{
				destinationX[player] = testX;
				
				if( testX > 0 )
				{
					if( GetRowHeight( player, testX-1 ) > character[player].autoSetup[testX-1] )
					{
						destinationR[player] = leftRotate;
						return;
					}
				}
				
				if( testX < (kGridAcross-1) )
				{
					if( GetRowHeight( player, testX+1 ) > character[player].autoSetup[testX+1] )
					{
						destinationR[player] = rightRotate;
						return;
					}
				}
				
				destinationR[player] = upRotate;
				return;
			}
		}
	}
	
	moveQuick[player] = (emotions[player] == kEmotionSad) || (emotions[player] == kEmotionPanic);
	
	totalTries = character[player].intellect;
	for( testX = 0; testX < kGridAcross; testX++ )
	{
		for( testR = 0; testR < 4; testR++ )
		{
			shouldTry[testX][testR] = --totalTries >= 0;
		}
	}
	
	for( testX = 0; testX < kGridAcross; testX++ )
	{
		for( testR = 0; testR < 4; testR++ )
		{
			testX2 = RandomBefore( kGridAcross );
			testR2 = RandomBefore( 4 );
		
			temp = shouldTry[testX][testR];
			shouldTry[testX][testR] = shouldTry[testX2][testR2];
			shouldTry[testX2][testR2] = temp;
		}
	}
	
	shouldTry[0][leftRotate]			  = false;
	shouldTry[kGridAcross-1][rightRotate] = false;
	
#ifndef PORT_AI_EXACT
	{
		/* (port: the search spread over ticks, from AIControl) */
		Think *t = &s_think[player];
		/* (placement i's bit set a byte at a time: sdcc shifts 32 bits a place at a time) */
		uint8_t *bits = (uint8_t *)&t->tries, i = 0;
		t->tries = 0;
		for( testX = 0; testX < kGridAcross; testX++ )
			for( testR = 0; testR < 4; testR++, i++ )
				if( shouldTry[testX][testR] )
					bits[i >> 3] |= (uint8_t)( 1 << ( i & 7 ) );
		t->ties = 0;
		t->best = bestValue;
		t->next = 0;
		t->count = 0;
		t->pick = (uint16_t)RandomRaw( );
		t->a = colorA[player];
		t->b = colorB[player];
		t->on = 1;
#if !defined( __Z88DK_ZXNEXT__ ) && !defined( __SDCC )
		if( s_check_ai < 0 )
			s_check_ai = !getenv( "CC_CHECK_AI" ) ? 0 : strcmp( getenv( "CC_CHECK_AI" ), "all" ) ? 1 : 2;
		if( s_check_ai )
		{
			Think whole = *t;
			s_clusters_of( player );
			s_think_tries( &whole, player, 255 );
			s_clusters_ready = 0;
			s_think_end( &whole, player );
			s_expect[player] = destinationX[player] * 4 + destinationR[player];
			memcpy( s_check_grid[player], grid[player], sizeof( grid[player] ) );
			s_check_colors[player][0] = colorA[player];
			s_check_colors[player][1] = colorB[player];
		}
#endif
		return;
	}
#endif
	AI_ON( ); /* (port: the search's pages) */
	s_clusters( grid[player] ); /* (port: for TestAIDestination's s_pops) */
		
	for( testX = 0; testX < kGridAcross; testX++ )
	{
		for( testR = 0; testR<=3; testR++ )
		{
			if( shouldTry[testX][testR] )
			{
				value = TestAIDestination( player, testX, testR );
				
				if( value > bestValue )
				{
					bestValue = value;
					currentBest = -1;
				}
				
				if( value == bestValue )
				{
					currentBest++;
					bestX[currentBest] = testX;
					bestR[currentBest] = testR;
				}
			}
		}
	}
	
	s_clusters_ready = 0; /* (port) */
	AI_OFF( );
	currentBest = RandomBefore( currentBest + 1 );
	destinationX[player] = bestX[currentBest];
	destinationR[player] = bestR[currentBest];
}

#ifndef PORT_AI_EXACT
/* (port: s_clusters for player's board, unless they are of that board already: it does not
 * change while the pair falls, and the search takes some ticks) */
static signed char s_clustered[kGridAcross][kGridDown];
static uint8_t s_clustered_for; /* (the player + 1; 0: none) */
static void s_clusters_of( int player )
{
	if( s_clustered_for == player + 1 && !memcmp( s_clustered, grid[player], sizeof( s_clustered ) ) )
	{
		s_clusters_ready = 1;
		return;
	}
	s_clusters( grid[player] );
	memcpy( s_clustered, grid[player], sizeof( s_clustered ) );
	s_clustered_for = (uint8_t)( player + 1 );
}

#ifdef __Z88DK_ZXNEXT__
/* A raster line's distance on from line 240 (where the interrupt counts the frames) */
static int16_t s_from_240( uint16_t line )
{
	return line >= 240 ? (int16_t)( line - 240 ) : (int16_t)( line + g_mus_lines - 240 );
}

/* The raster's lines since the tick began (video.h g_vf_frames0, g_vf_line0): the frames the
 * interrupt has counted since, and the line now.  Read again if either changed meanwhile, and
 * just at line 240, where the frame may not be counted yet */
static int16_t s_lines( void )
{
	uint8_t f, hi, d;
	uint16_t line;
	int16_t v;
	for( ;; )
	{
		f = g_mus_frames;
		hi = ZXN_READ_REG( 0x1e );
		line = (uint16_t)( hi & 1 ) << 8 | ZXN_READ_REG( 0x1f );
		if( f != g_mus_frames || hi != ZXN_READ_REG( 0x1e ) )
			continue;
		v = s_from_240( line );
		if( v >= 4 || !g_mus_running )
			break;
	}
	d = (uint8_t)( f - g_vf_frames0 );
	if( d > 100 )
		d = 100;
	v += (int16_t)d * (int16_t)g_mus_lines - s_from_240( g_vf_line0 );
	if( v < 0 )
		v += g_mus_lines; /* (not running: no frames counted) */
	return v;
}
#endif

/* (port: up to n of t's placements tried, from t->next, as ChooseAIDestination's loop; the
 * board's clusters worked out, and the search's pages mapped.  On the Next, n 0: one, then
 * another while the last one's time would still end it within AI_TIME_PART of a tick from the
 * tick's start - the time the rest of the tick and the music's interrupt are left) */
#define AI_TIME_PART( lines ) ( (lines) / 2 )
static void s_think_tries( Think *t, int player, uint8_t n )
{
	uint8_t i;
	int32_t value;
	signed char a = colorA[player], b = colorB[player];
#ifdef __Z88DK_ZXNEXT__
	uint8_t timed = !n;
	int16_t t0 = 0, t1, last = -1, deadline = 0;
	if( timed )
	{
		n = 1; /* (not counted down) */
		/* (a tick, a 60th of a second, in lines: a frame's at 60Hz, five sixths of one at 50) */
		deadline = AI_TIME_PART( g_mus_hz60 ? (int16_t)g_mus_lines : (int16_t)g_mus_lines * 5 / 6 );
		t0 = s_lines( );
	}
#else
	if( !n )
		n = 1;
#endif
	colorA[player] = t->a; /* (the colours when the search began, for TestAIDestination) */
	colorB[player] = t->b;
	for( i = t->next; i < kGridAcross * 4 && n; i++ )
	{
		if( !( t->tries & ( (uint32_t)1 << i ) ) )
			continue;
#ifdef __Z88DK_ZXNEXT__
		if( timed )
		{
			if( last >= 0 && t0 + last > deadline )
				break;
		}
		else
#endif
		n--;
		value = TestAIDestination( player, i >> 2, i & 3 );
#ifdef __Z88DK_ZXNEXT__
		if( timed )
		{
			t1 = s_lines( );
			last = t1 - t0;
			t0 = t1;
		}
#endif
		if( value > t->best )
		{
			t->best = value;
			t->ties = 0;
			t->count = 0;
		}
		if( value == t->best )
		{
			t->ties |= (uint32_t)1 << i;
			t->count++;
		}
	}
	t->next = i;
	colorA[player] = a;
	colorB[player] = b;
}

/* (port: the search done: ChooseAIDestination's pick, the RandomBefore( currentBest + 1 ) of the
 * number drawn at its start; and the moves from the next tick, as after the original's) */
static void s_think_end( Think *t, int player )
{
	uint8_t i, k = (uint8_t)( ( (uint32_t)t->pick * t->count ) >> 15 );
	t->on = 0;
	timeAI[player] = GameTickCount( ) + 1;
	for( i = 0; i < kGridAcross * 4; i++ )
	{
		if( ( t->ties & ( (uint32_t)1 << i ) ) && k-- == 0 )
		{
			destinationX[player] = i >> 2;
			destinationR[player] = i & 3;
			break;
		}
	}
	/* (none tried, where the original reads its uninitialised bestX[0]: where the piece is) */
	if( i == kGridAcross * 4 )
	{
		destinationX[player] = blobX[player];
		destinationR[player] = blobR[player];
	}
#if !defined( __Z88DK_ZXNEXT__ ) && !defined( __SDCC )
	if( s_check_ai > 0 && t != &s_think[player] )
		return; /* (the whole search, for the check) */
	if( s_check_ai == 2 || ( s_check_ai > 0 && s_expect[player] != destinationX[player] * 4 + destinationR[player] ) )
		fprintf( stderr, "CC_CHECK_AI: tick %ld player %d: spread %d,%d, whole %d,%d%s%s role %d\n",
		         (long)GameTickCount( ), player, destinationX[player], destinationR[player],
		         s_expect[player] >> 2, s_expect[player] & 3,
		         memcmp( s_check_grid[player], grid[player], sizeof( grid[player] ) ) ? " (the board changed)" : "",
		         s_check_colors[player][0] != colorA[player] || s_check_colors[player][1] != colorB[player] ? " (the colours changed)" : "",
		         role[player] );
#endif
}
#endif

/* (port: the scores in int32_t: they pass 32767, and rensa, ten times larger for each chain, is
 * multiplied unsigned so that it wraps as the original's 32-bit int does) */
int32_t TestAIDestination( int player, int testX, int testR )
{
	int height, chains;
	int32_t rensa = 50, result = 0;

	/* (port: the original copies the board into tempGrid, puts the pair there, and runs
	 * TestTemporaryGrid then ScoreTemporaryGrid on it; here the same on s_b, the board copied
	 * in once - tempGrid is not read after) */
	{
		/* (port: where the original puts the pair: cell 1 always, cell 2 unless off the top) */
		uint8_t p1, p2 = 0;
		signed char c1, c2 = kEmpty;
		
		height = GetRowHeight(player, testX);
		switch( testR ) 
		{
			case upRotate:
				p1 = PAD_AT( testX, height ); c1 = colorA[player]; height--;
				if( height >= 0 ) { p2 = PAD_AT( testX, height ); c2 = colorB[player]; }
				break;
			
			case downRotate:
				p1 = PAD_AT( testX, height ); c1 = colorB[player]; height--;
				if( height >= 0 ) { p2 = PAD_AT( testX, height ); c2 = colorA[player]; }
				break;
			
			case leftRotate:
				p1 = PAD_AT( testX, height ); c1 = colorA[player];
				p2 = PAD_AT( testX-1, GetRowHeight(player,testX-1) ); c2 = colorB[player];
				break;
			
			default: /* (rightRotate) */
				p1 = PAD_AT( testX, height ); c1 = colorA[player];
				p2 = PAD_AT( testX+1, GetRowHeight(player,testX+1) ); c2 = colorB[player];
				break;		
		}
		
		s_load_board( grid[player] );
		/* (port: nothing can pop, and the board stays as it is, unless the pair joins a cluster
		 * of 4 or more: then no chains, without the chain test - see s_pops) */
		if( s_pops( p1, c1, p2, c2 ) )
		{
			s_b[p1] = c1;
			if( p2 ) s_b[p2] = c2;
			chains = s_test( );
		}
		else
		{
			s_b[p1] = c1;
			if( p2 ) s_b[p2] = c2;
			chains = 0;
		}
	}
	
	result = s_score( );
		
	if( (chains < 2) && (character[player].intellect > (24 * 2/3)) )
	{
		rensa = 0;
	}
	else
	{
		while( chains-- ) rensa = (int32_t)( (uint32_t)rensa * 10 );
	}
	
	result += rensa;
	
	return result;
}

/* (port: ScoreTemporaryGrid and TestTemporaryGrid rewritten for speed, giving the same results:
 * on the Z80 the original's took about a million cycles a placement, and the computer player
 * tries up to 24.  They work on s_b, tempGrid with a border of SENTINEL cells - two deep above
 * and below, one at the sides - so that no neighbour needs a bounds check, with 8-bit indices.
 * The originals are kept below, in a comment.)
 *
 * s_b's columns are PAD_DOWN long: cell (x, y) is at (x + 1) * PAD_DOWN + y + 2; up is -1, down
 * +1, left -PAD_DOWN, right +PAD_DOWN. */
static uint8_t s_stack[kGridAcross * kGridDown];
#ifndef __SDCC
static uint8_t s_members[kGridAcross * kGridDown], s_seen[PAD_SIZE]; /* (s_test in C's) */
#endif

/* A board into s_b (whose border, sentinels, no search writes) */
static void s_load_board( signed char board[kGridAcross][kGridDown] )
{
	uint8_t x;
	signed char *to;
	if( !s_b )
	{
		s_b = (signed char *)( ( (uintptr_t)s_space + 255 ) & ~(uintptr_t)255 );
		memset( s_b, SENTINEL, PAD_SIZE );
	}
	to = &s_b[PAD_AT( 0, 0 )];
	for( x=0; x<kGridAcross; x++, to += PAD_DOWN )
		memcpy( to, board[x], kGridDown );
}

/* The board's clusters (s_cluster, s_cluster_size), s_b left holding the board */
static void s_clusters( signed char board[kGridAcross][kGridDown] )
{
	uint8_t x, y, p, q, top, n, id = 0;
	signed char c;
	
	s_load_board( board );
	memset( s_cluster, 0, sizeof(s_cluster) );
	s_clusters_pop = 0;
	for( x=0; x<kGridAcross; x++ )
	{
		p = PAD_AT( x, 0 );
		for( y=0; y<kGridDown; y++, p++ )
		{
			c = s_b[p];
			if( c < kFirstBlob || c > kLastBlob || s_cluster[p] )
				continue;
			id++;
			s_cluster[p] = id;
			s_stack[0] = p;
			top = 1;
			n = 0;
			while( top )
			{
				q = s_stack[--top];
				n++;
				if( s_b[q-1] == c && !s_cluster[q-1] ) { s_cluster[q-1] = id; s_stack[top++] = q-1; }
				if( s_b[q+1] == c && !s_cluster[q+1] ) { s_cluster[q+1] = id; s_stack[top++] = q+1; }
				if( s_b[q-PAD_DOWN] == c && !s_cluster[q-PAD_DOWN] ) { s_cluster[q-PAD_DOWN] = id; s_stack[top++] = q-PAD_DOWN; }
				if( s_b[q+PAD_DOWN] == c && !s_cluster[q+PAD_DOWN] ) { s_cluster[q+PAD_DOWN] = id; s_stack[top++] = q+PAD_DOWN; }
			}
			s_cluster_size[id] = n;
			if( n >= kBlobClusterSize )
				s_clusters_pop = 1;
		}
	}
	s_clusters_ready = 1;
}

/* The clusters (by s_cluster) next to cell p of colour c, added to ids[] (n of them so far,
 * each once): the new n */
static uint8_t s_next_to( uint8_t p, signed char c, uint8_t *ids, uint8_t n )
{
	static const signed char step[4] = { -1, 1, -PAD_DOWN, PAD_DOWN };
	uint8_t i, j, q, id;
	for( i=0; i<4; i++ )
	{
		q = p + step[i];
		if( s_b[q] != c || !( id = s_cluster[q] ) )
			continue;
		for( j=0; j<n && ids[j]!=id; j++ )
			;
		if( j == n )
			ids[n++] = id;
	}
	return n;
}

/* Whether putting c1 at p1 and c2 at p2 (none if p2 is 0) on the board (s_b, as s_clusters
 * found it) could make anything pop, so that the chain test is needed: yes if the clusters are
 * not known, if the board already has one of 4 or more, if a cell put is not empty (a full
 * column's top), or if a cell put joins clusters to 4 or more (the two cells are one group if
 * they are of a colour and next to each other or to a cluster in common) */
static uint8_t s_pops( uint8_t p1, signed char c1, uint8_t p2, signed char c2 )
{
	uint8_t ids1[8], ids2[4], n1, n2, i, j, size;
	if( !s_clusters_ready || s_clusters_pop )
		return 1;
	if( s_b[p1] != kEmpty || ( p2 && s_b[p2] != kEmpty ) )
		return 1;
	n1 = s_next_to( p1, c1, ids1, 0 );
	if( !p2 )
	{
		size = 1;
		for( i=0; i<n1; i++ ) size += s_cluster_size[ids1[i]];
		return size >= kBlobClusterSize;
	}
	n2 = s_next_to( p2, c2, ids2, 0 );
	if( c1 == c2 )
	{
		uint8_t together = ( p1 - p2 == 1 || p2 - p1 == 1 || p1 - p2 == PAD_DOWN || p2 - p1 == PAD_DOWN );
		for( i=0; i<n2 && !together; i++ )
			for( j=0; j<n1; j++ )
				if( ids2[i] == ids1[j] ) together = 1;
		if( together )
		{
			for( i=0; i<n2; i++ )
			{
				for( j=0; j<n1 && ids1[j]!=ids2[i]; j++ )
					;
				if( j == n1 ) ids1[n1++] = ids2[i];
			}
			size = 2;
			for( i=0; i<n1; i++ ) size += s_cluster_size[ids1[i]];
			return size >= kBlobClusterSize;
		}
	}
	size = 1;
	for( i=0; i<n1; i++ ) size += s_cluster_size[ids1[i]];
	if( size >= kBlobClusterSize ) return 1;
	size = 1;
	for( i=0; i<n2; i++ ) size += s_cluster_size[ids2[i]];
	return size >= kBlobClusterSize;
}

/* tempGrid into s_b */
static void s_load( void )
{
	s_load_board( tempGrid );
}

/* s_b back into tempGrid */
static void s_store( void )
{
	uint8_t x, y, p;
	for( x=0; x<kGridAcross; x++ )
	{
		p = PAD_AT( x, 0 );
		for( y=0; y<kGridDown; y++ )
			tempGrid[x][y] = s_b[p++];
	}
}

/* (port: the original's table, static: it is not built on the stack at each call; its last
 * row, which the original leaves out, is 0) */
const int g_ai_deductions[kGridAcross][kGridDown] = 
	{ { 400, 350, 350, 200, 120, 60, 20, 5, 0, 0, 0, 0 },
	  { 600, 500, 300, 150, 100, 50, 20, 0, 0, 0, 0, 0 },
	  { 9999, 800, 200, 100,  50, 40, 20, 0, 0, 0, 0, 0 },
	  { 9999, 800, 200, 100,  50, 40, 20, 0, 0, 0, 0, 0 },
	  { 9999, 500, 300, 150, 100, 50, 20, 0, 0, 0, 0, 0 },
	  { 400, 350, 350, 200, 120, 60, 20, 5, 0, 0, 0, 0 } };

/* (as the original's, below: an empty cell scores its deduction, a gray loses it, and a blob
 * scores for each neighbour of its colour - 50 above or below, 40 at the sides, 20 diagonally
 * above, 10 diagonally below and two above or below - a quarter of that unless a side or
 * the cell four above is empty, or it is in the top four rows.  The sums kept in 16 bits
 * each - the empties' at most 38267, the grays' as much, the blobs' 78 x 260 - and added in
 * 32 at the end, which comes to what the original's 32-bit sum does.) */
uint16_t g_ai_empties, g_ai_grays, g_ai_blobs; /* (the three sums, as ai_score_cells leaves them) */

#ifdef __SDCC
void ai_score_cells( void ); /* (control_asm.asm: the same, in Z80 assembly) */
#else
static void ai_score_cells( void )
{
	uint8_t x, y, p;
	signed char c;
	uint16_t empties = 0, grays = 0, blobs = 0, change;
	const int *d;
	
	for( x=0; x<kGridAcross; x++ )
	{
		p = PAD_AT( x, 0 );
		d = g_ai_deductions[x];
		for( y=0; y<kGridDown; y++, p++ )
		{
			c = s_b[p];
			if( c == kEmpty )
			{
				empties += d[y];
			}
			else if( c == kGray )
			{
				grays += d[y];
			}
			else
			{
				change = 0;
				if( c == s_b[p+1] ) change += 50;
				if( c == s_b[p-1] ) change += 50;
				if( c == s_b[p+PAD_DOWN] ) change += 40;
				if( c == s_b[p-PAD_DOWN] ) change += 40;
				if( c == s_b[p-PAD_DOWN-1] ) change += 20;
				if( c == s_b[p+PAD_DOWN-1] ) change += 20;
				if( c == s_b[p-PAD_DOWN+1] ) change += 10;
				if( c == s_b[p+PAD_DOWN+1] ) change += 10;
				if( c == s_b[p+2] ) change += 10;
				if( c == s_b[p-2] ) change += 10;
				
				if( s_b[p-PAD_DOWN] == kEmpty || s_b[p+PAD_DOWN] == kEmpty ||
				    y < 4 || s_b[p-4] == kEmpty )
					blobs += change;
				else
					blobs += change / 4;
			}
		}
	}
	
	g_ai_empties = empties;
	g_ai_grays = grays;
	g_ai_blobs = blobs;
}
#endif

/* s_b's score (as ScoreTemporaryGrid's) */
static int32_t s_score( void )
{
	ai_score_cells( );
	return (int32_t)g_ai_empties - (int32_t)g_ai_grays + (int32_t)g_ai_blobs;
}

int32_t ScoreTemporaryGrid( void ) /* (port: int32_t) */
{
	int32_t result;
	AI_ON( );
	s_load( );
	result = s_score( );
	AI_OFF( );
	return result;
}

/* (as the original's, below, which pops the clusters of 4 or more one at a time in the order it
 * meets them, with the grays next to them, then lets the columns fall, until none pops: here
 * each pass finds every cluster once and pops all that are big enough.  That comes to the same:
 * popping a cluster changes no other cluster (its cells become empty, and grays are not
 * blobs), and a gray goes if it is next to any blob that pops.) */
/* s_b's chains (as TestTemporaryGrid's), s_b left as they leave it */
#ifdef __SDCC
int ai_test( void ); /* (control_asm.asm: the same, in Z80 assembly) */
static int s_test( void )
{
	return ai_test( );
}
#else
static int s_test( void )
{
	uint8_t x, y, p, q, top, n, i, popped;
	signed char c, *b;
	int chains = 0;
	
	for( ;; )
	{
		memset( s_seen, 0, sizeof(s_seen) );
		popped = 0;
		for( x=0; x<kGridAcross; x++ )
		{
			p = PAD_AT( x, 0 );
			for( y=0; y<kGridDown; y++, p++ )
			{
				c = s_b[p];
				if( c < kFirstBlob || c > kLastBlob || s_seen[p] )
					continue;
				/* the cluster: a flood fill with a stack */
				s_seen[p] = 1;
				s_stack[0] = p;
				top = 1;
				n = 0;
				while( top )
				{
					q = s_stack[--top];
					s_members[n++] = q;
					if( s_b[q-1] == c && !s_seen[q-1] ) { s_seen[q-1] = 1; s_stack[top++] = q-1; }
					if( s_b[q+1] == c && !s_seen[q+1] ) { s_seen[q+1] = 1; s_stack[top++] = q+1; }
					if( s_b[q-PAD_DOWN] == c && !s_seen[q-PAD_DOWN] ) { s_seen[q-PAD_DOWN] = 1; s_stack[top++] = q-PAD_DOWN; }
					if( s_b[q+PAD_DOWN] == c && !s_seen[q+PAD_DOWN] ) { s_seen[q+PAD_DOWN] = 1; s_stack[top++] = q+PAD_DOWN; }
				}
				if( n >= kBlobClusterSize )
				{
					/* (marked 2 in s_seen: popped at the end of the pass) */
					for( i=0; i<n; i++ )
						s_seen[s_members[i]] = 2;
					popped = 1;
				}
			}
		}
		if( !popped )
			break;
		
		/* the clusters popped, and the grays next to them */
		for( p=PAD_AT( 0, 0 ); p<PAD_AT( kGridAcross, 0 ); p++ )
		{
			if( s_seen[p] == 2 )
			{
				s_b[p] = kEmpty;
				if( s_b[p-1] == kGray ) s_b[p-1] = kEmpty;
				if( s_b[p+1] == kGray ) s_b[p+1] = kEmpty;
				if( s_b[p-PAD_DOWN] == kGray ) s_b[p-PAD_DOWN] = kEmpty;
				if( s_b[p+PAD_DOWN] == kGray ) s_b[p+PAD_DOWN] = kEmpty;
			}
		}
		chains++;
		
		/* the columns fall */
		for( x=0; x<kGridAcross; x++ )
		{
			b = &s_b[PAD_AT( x, 0 )];
			q = kGridDown;
			for( y=kGridDown; y-- > 0; )
			{
				if( b[y] != kEmpty )
				{
					c = b[y];
					b[y] = kEmpty;
					b[--q] = c;
				}
			}
		}
	}
	return chains;
}
#endif

int TestTemporaryGrid( void )
{
	int chains;
	AI_ON( );
	s_load( );
	chains = s_test( );
	s_store( );
	AI_OFF( );
	return chains;
}

#if 0 /* (the originals, for comparison) */
int32_t ScoreTemporaryGrid( void ) /* (port: int32_t) */
{
	int x, y, change;
	int32_t result = 0;
	int deductions[kGridAcross][kGridDown] = 
		{ { 400, 350, 350, 200, 120, 60, 20, 5, 0, 0, 0, 0 },
		  { 600, 500, 300, 150, 100, 50, 20, 0, 0, 0, 0, 0 },
		  { 9999, 800, 200, 100,  50, 40, 20, 0, 0, 0, 0, 0 },
		  { 9999, 800, 200, 100,  50, 40, 20, 0, 0, 0, 0, 0 },
		  { 9999, 500, 300, 150, 100, 50, 20, 0, 0, 0, 0, 0 },
		  { 400, 350, 350, 200, 120, 60, 20, 5, 0, 0, 0, 0 } };

	for( x=0; x<kGridAcross; x++ )
	{
		for( y=0; y<kGridDown; y++ )
		{
			if( tempGrid[x][y] == kEmpty )
			{
				result += deductions[x][y];
			}
			else if( tempGrid[x][y] == kGray )
			{
				result -= deductions[x][y];
			}
			else
			{
				change = 0;

				if( y < (kGridDown-1)   && (tempGrid[x][y] == tempGrid[x][y+1])   ) change += 50;
				if( y > 0               && (tempGrid[x][y] == tempGrid[x][y-1])   ) change += 50;
				if( x < (kGridAcross-1) && (tempGrid[x][y] == tempGrid[x+1][y])   ) change += 40;
				if( x > 0               && (tempGrid[x][y] == tempGrid[x-1][y])   ) change += 40;
				if( x > 0               &&  
				    y > 0               && (tempGrid[x][y] == tempGrid[x-1][y-1]) ) change += 20;
				if( x < (kGridAcross-1) &&  
				    y > 0               && (tempGrid[x][y] == tempGrid[x+1][y-1]) ) change += 20;
				if( x > 0               &&  
				    y < (kGridDown-1)   && (tempGrid[x][y] == tempGrid[x-1][y+1]) ) change += 10;
				if( x < (kGridAcross-1) &&  
				    y < (kGridDown-1)   && (tempGrid[x][y] == tempGrid[x+1][y+1]) ) change += 10;
				if( y < (kGridDown-2)   && (tempGrid[x][y] == tempGrid[x][y+2])   ) change += 10;
				if( y > 1               && (tempGrid[x][y] == tempGrid[x][y-2])   ) change += 10;

				if( (x > 0               && tempGrid[x-1][y] == kEmpty) ||
				    (x < (kGridAcross-1) && tempGrid[x+1][y] == kEmpty) ||
				    (y < 4               || tempGrid[x][y-4] == kEmpty)    ) change *= 4;

				result += change / 4;
			}
		}
	}

	return result;
}

int TestTemporaryGrid( void )
{
	MBoolean busy;
	int x, y, stackSize, chains = 0;

	do
	{
		busy = false;

		for( x=0; x<kGridAcross; x++ )
		{
			for( y=0; y<kGridDown; y++ )
			{
				if( tempGrid[x][y] >= kFirstBlob && tempGrid[x][y] <= kLastBlob )
				{
					if( SizeUp( tempGrid, x, y, tempGrid[x][y] ) >= kBlobClusterSize )
					{
						QuickRemove( tempGrid, x, y, tempGrid[x][y] );
						busy = true;
					}
				}
			}
		}

		if( busy )
		{
			chains++;

			for( x=0; x<kGridAcross; x++ )
			{
				stackSize = kGridDown-1;

				for( y=kGridDown-1; y>=0; y-- )
				{
					if( tempGrid[x][y] != kEmpty )
					{
						tempGrid[x][stackSize] = tempGrid[x][y];
						if( y < stackSize ) tempGrid[x][y] = kEmpty;
						stackSize--;
					}
				}
			}
		}
	}
	while( busy );

	return chains;
}
#endif

void QuickRemove( signed char myGrid[kGridAcross][kGridDown], int x, int y, int color )
{
	if( (x<0) || (x>=kGridAcross) || (y<0) || (y>=kGridDown) )
		return;
	
	if( myGrid[x][y] == kGray ) myGrid[x][y] = kEmpty;	
	if( myGrid[x][y] == color )
	{
		myGrid[x][y] = kEmpty;
		QuickRemove( myGrid, x-1, y,   color );
		QuickRemove( myGrid, x+1, y,   color );
		QuickRemove( myGrid, x,   y-1, color );
		QuickRemove( myGrid, x,   y+1, color );
	}
}

int BestColor( int player, int blobX, int blobY )
{
	int color, bestColor = kFirstBlob, chains;
	int32_t bestResult = -9999999, rensa, result; /* (port: int32_t, as TestAIDestination's) */
//	char C[] = {' ', '*', '@', '.', '=', '+', 'o', 'J'};	


	AI_ON( ); /* (port: the search's pages) */
	for( color = kFirstBlob; color <= kLastBlob; color++ )
	{		
		/* (port: as in TestAIDestination: the original's tempGrid as s_b) */
		s_load_board( grid[player] );
		s_b[PAD_AT( blobX, blobY )] = color;
		
		chains = s_test( );
		result = s_score( );

		rensa = 1000;
		while( chains-- ) rensa = (int32_t)( (uint32_t)rensa * 10 );
		
		result += rensa;
		
		if( result > bestResult )
		{
			bestColor = color;
			bestResult = result;
		}
	}
		
	AI_OFF( );
	return bestColor;
}

// Returns the first empty row.
int GetRowHeight( int player, int row )
{
	int height;
	
	for( height = (kGridDown-1); height > 0; height-- )
	{
		if( grid[player][row][height] == kEmpty ) break;
	}
	
	return height;
}

int DetermineEmotion( int player )
{
	int us = 0, them = 0, aboveWater = 1;
	int x,y;
	
	if( role[player] == kLosing )  return kEmotionPanic;
	if( role[player] == kWinning ) return kEmotionHappy;
	
	for( x=0; x<kGridAcross; x++ )
	{
		for( y=0; y<kGridDown; y++ )
		{
			if( aboveWater && (y<3) && (grid[player][x][y] != kEmpty) ) aboveWater = 0;
			if( grid[player][x][y]   != kEmpty ) us++;
			if( grid[1-player][x][y] != kEmpty ) them++;
		}
	}
	
	if( us > 48 && !aboveWater ) return kEmotionPanic;
	else if( abs(us-them) < 12 ) return kEmotionNeutral;
	else if( us > them ) return kEmotionSad;
	else return kEmotionHappy;
}
