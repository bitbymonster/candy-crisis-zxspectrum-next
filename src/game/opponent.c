// opponent.c

#include "SDLU.h"

#include "main.h"
#include "level.h"
#include "opponent.h"
#include "gworld.h"
#include "graphics.h"
#include "random.h"
#include "control.h"
#include "players.h"
#include "gameticks.h"
#include "blitter.h"


MRect opponentWindowZRect, opponentWindowRect;
int opponentMood, opponentFrame;
MTicks opponentTime, glowTime[kGlows], panicTime;
int glowFrame[kGlows], panicFrame;
/* (port: the original's InitOpponent works these out - for each index, value = sin( index * kPi /
 * kGlowArraySize ) squared, times 0.75, 0.5 and 0.375, times 256, truncated - in floating
 * point; here they are its results, printed by the same expressions) */
const int heavyGlowArray[kGlowArraySize] = { 0, 2, 8, 18, 31, 47, 66, 85, 106, 125, 143, 160, 173, 183, 189, 192, 189, 183, 173, 160, 144, 125, 106, 85, 66, 47, 31, 18, 8, 2 };
const int glowArray[kGlowArraySize] = { 0, 1, 5, 12, 21, 31, 44, 57, 70, 83, 95, 106, 115, 122, 126, 128, 126, 122, 115, 106, 96, 83, 70, 57, 44, 31, 21, 12, 5, 1 };
const int lightGlowArray[kGlowArraySize] = { 0, 1, 4, 9, 15, 23, 33, 42, 53, 62, 71, 80, 86, 91, 94, 96, 94, 91, 86, 80, 72, 62, 53, 42, 33, 23, 15, 9, 4, 1 };

void InitOpponent( void )
{
	/* (port: the original makes the opponent's surfaces and places its window here, and works
	 * out the glow tables, above) */
	opponentMood = 0;
}

void BeginOpponent( int which )
{
	int count;

	LoadOpponent( which ); /* (port: the original loads its pictures, PICT 5000 and 5100 + which) */

	opponentTime = panicTime = GameTickCount( );
	for( count=0; count<kGlows; count++ )
	{
		glowTime[count] = panicTime;
		glowFrame[count] = 0;
	}
	
	opponentMood = 0;
	emotions[0] = emotions[1] = kEmotionNeutral;
}

void DrawFrozenOpponent( void )
{
	DrawOpponent( opponentFrame, 0 ); /* (port: the frame, without its glows) */
}

void OpponentPissed( void )
{
	opponentMood = 7;
	opponentTime = GameTickCount();
}

void OpponentChatter( MBoolean on )
{
	switch( on )
	{
		case true:
			opponentMood = 5;
			opponentTime = GameTickCount();
			break;
			
		case false:
			opponentMood = 0;
			opponentTime = GameTickCount();
			break;
	}
}

void UpdateOpponent( void )
{
	int      emotiMap[] = {0, 1, 2, 1}, draw = false, count;
	
	if( GameTickCount( ) > opponentTime )
	{
		switch( opponentMood )
		{
			case 0: 				// Idle
				opponentTime += 60 + RandomBefore(180);
				opponentMood = RandomBefore(2) + 1;
				opponentFrame = (emotiMap[emotions[1]] * kOppFrames);
				break;
			
			case 1:					// Shifty Eyes
				opponentTime += 40 + RandomBefore(60);
				opponentMood = 0;
				opponentFrame = (emotiMap[emotions[1]] * kOppFrames) + RandomBefore(2) + 1;
				break;

			case 2:					// Blinks
				opponentTime += 3;
				opponentMood = 3;
				opponentFrame = (emotiMap[emotions[1]] * kOppFrames) + 3;
				break;
			
			case 3:					// Blinks (more)
				opponentTime += 3;
				opponentMood = 4;
				opponentFrame = (emotiMap[emotions[1]] * kOppFrames) + 4;
				break;
			
			case 4: 				// Blinks (more)
				opponentTime += 3;
				opponentMood = 0;
				opponentFrame = (emotiMap[emotions[1]] * kOppFrames) + 3;
				break;
			
			case 5:                 // Chatter (only good for tutorial)
				opponentTime += 8;
				opponentMood = 6;
				opponentFrame = 5;
				break;

			case 6:					// Chatter 2 (only good for tutorial)
				opponentTime += 8;
				opponentMood = 5;
				opponentFrame = 6;
				break;
			
			case 7:					// Pissed (when hit with punishments)
				opponentTime += 60;
				opponentFrame = 7;
				opponentMood = 0;
				break;
		}
		
		draw = true;
	}
	
	if( GameTickCount( ) > panicTime )
	{
		panicTime += 2;
		
		if( emotions[1] == kEmotionPanic )
		{
			if( ++panicFrame >= kGlowArraySize ) panicFrame = 0;
			draw = true;
		}
		else
		{
			panicFrame = 0;
		}
	}
	
	for( count=0; count<kGlows; count++ )
	{
		if( GameTickCount( ) > glowTime[count] )
		{
			glowTime[count] += character[1].glow[count].time;
			
			if( character[1].glow[count].colorR || character[1].glow[count].colorG || character[1].glow[count].colorB )
			{
				if( ++glowFrame[count] >= kGlowArraySize ) glowFrame[count] = 0;
				draw = true;
			}
			else
			{
				glowFrame[count] = 0;
			}
		}
	}
	
	if( draw )
	{
		/* (port: the original draws the frame, its glows over it in their colours - heavy or
		 * light, by glowFrame - and the panic's yellow, by panicFrame) */
		DrawOpponent( opponentFrame, 1 );
	}
}
