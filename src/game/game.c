/* The game as the port runs it: the original's main.c, for what the game needs of it (its
 * globals, the start-up's game state, one pass of its main loop), and the port's helpers
 * (port.h). */
#include "main.h"
#include "players.h"
#include "next.h"
#include "score.h"
#include "graymonitor.h"
#include "level.h"
#include "opponent.h"
#include "gameticks.h"
#include "zap.h"
#include "victory.h"
#include "tweak.h"
#include "soundfx.h"
#include "tutorial.h"
#include "keyselect.h"
#include "random.h"
#include "game.h"

/* ---- the original main.c's globals (its window and resource ones left out) ---- */
signed char  nextA[2], nextB[2], nextM[2], nextG[2], colorA[2], colorB[2],
             blobX[2], blobY[2], blobR[2], blobSpin[2], speed[2], role[2], halfway[2],
             control[2], dropping[2], magic[2], grenade[2], anim[2];
int          chain[2];
MTicks       blobTime[2], startTime, endTime;
MBoolean     finished = false, pauseKey = false, showStartMenu = true;
signed char  grid[2][kGridAcross][kGridDown], suction[2][kGridAcross][kGridDown], charred[2][kGridAcross][kGridDown], glow[2][kGridAcross][kGridDown];
MRect        playerWindowZRect, playerWindowRect[2];
MBoolean     playerWindowVisible[2] = { true, true };
KeyList      hitKey[2];
int          backgroundID = -1;
void         (*DoFullRepaint)() = NoPaint;

void NoPaint( void )
{
}

/* (the original main.c's: everything drawn again - which also restarts the next windows'
 * animations, RefreshNext, with random numbers) */
void RefreshAll( void )
{	
	/* (port: the original draws the backdrop here) */

	ShowGrayMonitor( 0 );
	ShowGrayMonitor( 1 );

	RefreshNext( 0 );
	RefreshNext( 1 );

	RefreshPlayerWindow( 0 );
	RefreshPlayerWindow( 1 );

	DrawFrozenOpponent( );
	DrawStage( );

	ShowScore( 0 );
	ShowScore( 1 );
}

void RefreshPlayerWindow( short player )
{
	/* (port: the original masks an unused board, or draws a board's whole window again; the
	 * Next's layers keep what they show) */
	(void)player;
}

/* The game's state as the original's start-up leaves it (main.c RetrieveResources, in its
 * order; the parts that only load pictures and make surfaces left out) */
void GameInit( void )
{
	InitSound( );
	InitNext( );
	InitScore( );
	InitGrayMonitors( );
	InitOpponent( );
	InitStage( );
	InitGameTickCount( );
	InitPlayers( );
	InitZapStyle( );
	InitVictory( );
	InitTweak( );
}

/* One pass of the original's main loop, one tick (main.c main: the pause left out) */
void GameTick( void )
{
	CheckKeys( );
	HandlePlayers( );
	UpdateOpponent( );
	UpdateBalloon( );
	UpdateSound( );
}

char *PortFormatInt( char *s, long n )
{
	char digits[11];
	int i = 0;
	if( n < 0 )
	{
		*s++ = '-';
		n = -n;
	}
	do
	{
		digits[i++] = (char)( '0' + n % 10 );
		n /= 10;
	}
	while( n );
	while( i )
		*s++ = digits[--i];
	*s = 0;
	return s;
}

uint32_t g_port_seed;

uint32_t PortSeed( void )
{
	return g_port_seed;
}
