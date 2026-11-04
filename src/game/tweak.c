// tweak.c
#include "far.h" /* (port: first: the Next build's switchable banks) */

#include "main.h"
#include "tweak.h"
#include "gworld.h"
#include "moving.h"
#include "gameticks.h"
#include "graphics.h"
#include "players.h"

MTicks xTweakTime[2], yTweakTime[2], rTweakTime[2];
int yTweak[2], xTweak[2], xDirection[2], rTweak[2], rDirection[2];
static unsigned int lastShadow[2];
/* (port: the original's InitTweak works these out at start-up - for rotate 0 and 1 and each
 * of rTweakValues { 0, 5, 10, 30, 50, 70, 90, 110, 130, 150, 170 }, the angle
 * (90 * rotate) - value in degrees, floor( 0.5 + cos( angle ) * kBlobHorizSize ) and
 * floor( 0.5 + sin( angle ) * kBlobVertSize ), rotate 2 and 3 the same negated - with floating
 * point; here they are its results, printed by the same expressions) */
static const signed char tweakOffsetX[4][11] = {
	{ 24, 24, 24, 21, 15, 8, 0, -8, -15, -21, -24 },
	{ 0, 2, 4, 12, 18, 23, 24, 23, 18, 12, 4 },
	{ -24, -24, -24, -21, -15, -8, 0, 8, 15, 21, 24 },
	{ 0, -2, -4, -12, -18, -23, -24, -23, -18, -12, -4 },
};
static const signed char tweakOffsetY[4][11] = {
	{ 0, -2, -4, -12, -18, -23, -24, -23, -18, -12, -4 },
	{ 24, 24, 24, 21, 15, 8, 0, -8, -15, -21, -24 },
	{ 0, 2, 4, 12, 18, 23, 24, 23, 18, 12, 4 },
	{ -24, -24, -24, -21, -15, -8, 0, 8, 15, 21, 24 },
};

void InitTweak( void )
{
}

void TweakFirstBlob( int player, MRect *first )
{
	int tweakValues[] = {0, -1, -2, -3, -6, -12};
	
	if( xTweak[player] > 0 )
	{
		OffsetMRect( first, xDirection[player] * tweakValues[xTweak[player]], 0 );
	}

	if( yTweak[player] > 0 )
	{
		OffsetMRect( first, 0, tweakValues[yTweak[player]] );
	}
}

void TweakSecondBlob( int player, MRect *second )
{
	int x, y;
	
	CalcSecondBlobOffset( player, &x, &y );
	OffsetMRect( second,
				 tweakOffsetX[blobR[player]][rTweak[player]],
				 tweakOffsetY[blobR[player]][rTweak[player]] );
}

void StartTweak( int player, int direction, int rotate, int fall )
{
	if( fall != 0 )
	{
		yTweak[player] = 3;
		yTweakTime[player] = GameTickCount() + kTweakDelay;
	}

	if( direction != 0 )
	{
		xDirection[player] = direction;
		xTweak[player] = 5;
		xTweakTime[player] = GameTickCount() + kTweakDelay;
	}
	
	if( rotate != 0 )
	{
		rTweak[player] = rotate * 5; 
		rDirection[player] = rotate;
		rTweakTime[player] = GameTickCount() + kTweakDelay;
	}
}

void UpdateTweak( int player, int animation )
{
	MBoolean isXTweaked, isYTweaked, isRTweaked, isAnimTweaked = false;
	
	if( GameTickCount( ) >= animTime[player] )
	{
		isAnimTweaked = true;
		animTime[player] += 2;
		anim[player]++;	
			
		HandleMagic( player );
	}

	isXTweaked = ( (GameTickCount() >= xTweakTime[player]) && (xTweak[player] > 0) );
	isYTweaked = ( (GameTickCount() >= yTweakTime[player]) && (yTweak[player] > 0) );
	isRTweaked = ( (GameTickCount() >= rTweakTime[player]) && (rTweak[player] > 0) );
	
	if( isXTweaked || isRTweaked || isYTweaked || 
	    isAnimTweaked || (shadowDepth[player] != lastShadow[player]) )
	{	
		EraseSpriteBlobs( player );
		
		if( isXTweaked )
		{
			xTweak[player]--;
			xTweakTime[player] += kTweakDelay;
		}
		
		if( isYTweaked )
		{
			yTweak[player]--;
			yTweakTime[player] += kTweakDelay;
		}

		if( isRTweaked )
		{
			rTweak[player]--;
			rTweakTime[player] += kTweakDelay;		
		}
		
		DrawSpriteBlobs( player, animation );
	}
}
