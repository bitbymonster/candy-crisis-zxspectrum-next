// control.c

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

int destinationX[2], destinationR[2];
signed char tempGrid[kGridAcross][kGridDown];

#define PAD_DOWN (kGridDown + 4)
#define PAD_SIZE ((kGridAcross + 2) * PAD_DOWN)
#define PAD_AT(x, y) (((x) + 1) * PAD_DOWN + (y) + 2)
#define SENTINEL 0x7f /* (equal to no cell: not empty, a gray or a colour) */

/* s_b is at the start of a 256-byte page, followed by two more pages that the Z80 code's chain
 * test uses (control_asm.asm: its "seen" marks, and a cluster's cells), so that a cell's
 * address is the page and its index; the pages are found in s_space when first used */
static unsigned char s_space[3 * 256 + 255];
signed char *g_ai_board; /* (s_b) */
#define s_b g_ai_board

/* (port: the computer player's board search, below ScoreTemporaryGrid) */
static void s_load( void );
static void s_load_board( signed char board[kGridAcross][kGridDown] );
static int s_test( void );
static int32_t s_score( void );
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
	
	currentBest = RandomBefore( currentBest + 1 );
	destinationX[player] = bestX[currentBest];
	destinationR[player] = bestR[currentBest];
}

/* (port: the scores in int32_t: they pass 32767, and rensa, ten times larger for each chain, is
 * multiplied unsigned so that it wraps as the original's 32-bit int does) */
int32_t TestAIDestination( int player, int testX, int testR )
{
	int height, chains;
	int32_t rensa = 50, result = 0;

	/* (port: the original copies the board into tempGrid, puts the pair there, and runs
	 * TestTemporaryGrid then ScoreTemporaryGrid on it; here the same on s_b, the board copied
	 * in once - tempGrid is not read after) */
	s_load_board( grid[player] );
		
	height = GetRowHeight(player, testX);
	switch( testR ) 
	{
		case upRotate:
			s_b[PAD_AT( testX, height-- )] = colorA[player];
			if( height >= 0 ) s_b[PAD_AT( testX, height )]   = colorB[player];
			break;
		
		case downRotate:
			s_b[PAD_AT( testX, height-- )] = colorB[player];
			if( height >= 0 ) s_b[PAD_AT( testX, height )]   = colorA[player];
			break;
		
		case leftRotate:
			s_b[PAD_AT( testX, height )]                         = colorA[player];
			s_b[PAD_AT( testX-1, GetRowHeight(player,testX-1) )] = colorB[player];
			break;
		
		case rightRotate:
			s_b[PAD_AT( testX, height )]                         = colorA[player];
			s_b[PAD_AT( testX+1, GetRowHeight(player,testX+1) )] = colorB[player];
			break;		
	}
	
	chains = s_test( );
	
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
static uint8_t s_stack[kGridAcross * kGridDown], s_members[kGridAcross * kGridDown];
static uint8_t s_seen[PAD_SIZE];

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
	s_load( );
	return s_score( );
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
	s_load( );
	chains = s_test( );
	s_store( );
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
