// hiscore.c (port: the best combo, its replay and the high scores' tables; the original's
#include "far.h" /* (port: first: the Next build's switchable banks) */
// high score screen and dialogs are the port's own: src/menu.c)

#include "main.h"
#include "hiscore.h"
#include "soundfx.h"
#include "players.h"
#include "level.h"
#include "graphics.h"
#include "tutorial.h"
#include "gameticks.h"
#include "score.h"
#include "graymonitor.h"

Combo defaultBest = 
{
	/*bestGrid[kGridAcross][kGridDown] = */ 
	{ { kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty },
	  { kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty },
	  { kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty,                          1, 1, 1, 2, 2 },
	  { kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty,           1, 1 },
	  { kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty },
	  { kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty } },

	/*bestA      = */ 2,
	/*bestB      = */ 2,
	/*bestM      = */ false, 
	/*bestG      = */ false, 
	/*bestLv     = */ kTutorialLevel,
	/*bestX      = */ 1,
	/*bestR      = */ upRotate,
	/*bestPlayer = */ 0,
	/*bestValue  = */ (40*1) + (50*9),
	/*bestName   = */ "Tutorial"
};

Combo best = 
{
	/*bestGrid[kGridAcross][kGridDown] = */ 
	{ { kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty },
	  { kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty },
	  { kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty,                          1, 1, 1, 2, 2 },
	  { kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty,           1, 1 },
	  { kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty },
	  { kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty, kEmpty } },

	/*bestA      = */ 2,
	/*bestB      = */ 2,
	/*bestM      = */ false, 
	/*bestG      = */ false, 
	/*bestLv     = */ kTutorialLevel,
	/*bestX      = */ 1,
	/*bestR      = */ upRotate,
	/*bestPlayer = */ 0,
	/*bestValue  = */ (40*1) + (50*9),
	/*bestName   = */ "Tutorial"
};

Combo evenBetter; /* (port: the original's = {0}, which sdcc refuses; a global is zero anyway) */
/* (port: hiScorePattern is in control.c, with AutoControl, which reads it: on the Next this
 * file's data is in its bank, not mapped there) */
/* (port: potentialCombo is in zap.c: the Next build has this file's globals in its bank, with
 * its code, and only potentialCombo is used from outside it) */

HighScore scores[10] = 
{	
	{"Leviathan", 40000},
	{"Dr. Crisis", 36000},
	{"Angel", 32000},
	{"Spike", 28000},
	{"Fox", 24000},
	{"Raguel", 20000},
	{"Kumo", 16000},
	{"Patty", 12000},
	{"Yuurei", 8000},
	{"Glurp", 4000}  
};

HighScore defaultScores[10] = 
{	
	{"Leviathan", 40000},
	{"Dr. Crisis", 36000},
	{"Angel", 32000},
	{"Spike", 28000},
	{"Fox", 24000},
	{"Raguel", 20000},
	{"Kumo", 16000},
	{"Patty", 12000},
	{"Yuurei", 8000},
	{"Glurp", 4000}  
};


void InitPotentialCombos( void )
{
	memset( &potentialCombo[0], 0, sizeof(Combo) );
	memset( &potentialCombo[1], 0, sizeof(Combo) );
	potentialCombo[0].player = 0;
	potentialCombo[1].player = 1;
}

void SubmitCombo( Combo *in )
{
	if( in->value > best.value && in->value > evenBetter.value )
	{
		PlayMono( kContinueSnd );
		memcpy( &evenBetter, in, sizeof( Combo ) );
	}	
}

#ifndef PORT_TRACE_NO_HISCORE /* (port: tools/z80_check.sh's tutorial, which never ends a game:
                              * the rest left out, so that the Z80 simulator's 64K holds it) */
// Please note: This function may well be the biggest kludge in Candy Crisis.
// It relies on tons of insider knowledge. But it works.
void ShowBestCombo( void )
{
	char name[kNameLength]; /* (port: the name, for PortBestCombo in another bank on the Next) */
	int levelCap;
	
	/* (port: StopBalloon( ): main.c's, before each game, in this bank's place) */
	InitGame( kAutoControl, kNobodyControl );
	scoreWindowVisible[0] = false;
	grayMonitorVisible[0] = false;

	level = best.lv;
	levelCap = kLevels;
	if( (level < 1 || level > levelCap) && level != kTutorialLevel ) 
	{
		memcpy( &best, &defaultBest, sizeof(best) );
		showStartMenu = true;
		return;
	}

	BeginRound( false );
	character[0].dropSpeed = 12;
	
	/* (port: the original writes "BEST COMBO" at the top and "name (n points)" at the foot of
	 * the backdrop, in its fonts: here on the empty right board, in the score's) */
	strcpy( name, best.name );
	PortBestCombo( name, best.value );
	
	memcpy( grid[0], best.grid, kGridAcross * kGridDown );
	ResolveSuction( 0 );
	RedrawBoardContents( 0 );
	RefreshAll( );

	nextA[0] = best.a;
	nextB[0] = best.b;
	nextG[0] = best.g;
	nextM[0] = best.m;
	RetrieveBlobs( 0 );

	EraseSpriteBlobs( 0 );
	blobX[0] = best.x;
	blobR[0] = best.r;
	DrawSpriteBlobs( 0, kNoSuction );
	
	/* (port: QuickFadeIn( NULL ): the screen is shown at the next frame) */
	blobTime[0] = animTime[0] = GameTickCount( );

	autoPattern = (AutoPatternPtr)hiScorePattern;
	tutorialTime = 0;
}

void AddHiscore( long score )
{
	short count, item;
	char name[kNameLength]; /* (port: the original's highScoreName; on the stack, where the dialog,
	                         * in another bank on the Next, can write it) */
	int highScoreLevel = -1;
	unsigned char what; /* (port: the dialog's: PortHiscoreName) */
	
	// Check for high score
	// (only do high scores if it's player vs CPU)
			
	if( players == 1 &&
	    control[0] == kPlayerControl &&
	    control[1] == kAIControl        )
	{		
		for( count=0; count<=9; count++ )
		{
			if( score >= scores[count].score )
			{
				highScoreLevel = count;
				break;
			}
		}
	}
	
	// Determine player's name for best combo
	// See if both best combo AND high score
	// See if best combo has been won
	// See if high score has been won
	/* (port: the original's three cases, each its own dialog, HandleDialog( kHiScoreDialog ):
	 * "You got a high score and the best combo!" (the score), "Congratulations! %s got best
	 * combo!" (You, or Player n in a game of two; no points), "Congratulations! You got a high
	 * score!" (the score) - here one, the port's own, PortHiscoreName, told which, with the
	 * points; then each table as the original sets it, with the name typed) */
	what = 0;
	if( evenBetter.value > best.value )
		what = kPortCombo | ( players == 2 ? kPortPlayer1 << evenBetter.player : 0 );
	if( highScoreLevel != -1 )
		what |= kPortHiscore;
	
	if( what && PortHiscoreName( name, ( what & kPortHiscore )? score: evenBetter.value, what ) )
	{
		name[kNameLength-1] = '\0';

		if( what & kPortCombo )
		{
			memcpy( &best, &evenBetter, sizeof(Combo) );
			strcpy( best.name, name );
		}

		if( what & kPortHiscore )
		{
			for( item=8; item>=highScoreLevel; item-- )
			{
				memmove( &scores[item+1], &scores[item], sizeof( HighScore ) );
			}
			
			scores[highScoreLevel].score = score;
			strcpy( scores[highScoreLevel].name, name );
		}
		
		config_save( ); /* (port: the original keeps the tables with its preferences, at the end) */
	}
}

unsigned char PortGetHiscore( unsigned char i, HighScore *out )
{
	*out = scores[i];
	return memcmp( scores, defaultScores, sizeof( scores ) ) != 0;
}

void PortSetHiscore( unsigned char i, const HighScore *in )
{
	scores[i] = *in;
}

unsigned char PortGetCombo( Combo *out )
{
	*out = best;
	return memcmp( &best, &defaultBest, sizeof( best ) ) != 0;
}

void PortSetCombo( const Combo *in )
{
	best = *in;
}

void PortResetHiscores( void )
{
	/* (port: the original's ShowHiscore, DELETE held as it opens) */
	memcpy( &scores, &defaultScores, sizeof( scores ) );
	memcpy( &best,   &defaultBest,   sizeof( best   ) );
}
#else
void AddHiscore( long score ) { (void)score; }
#endif
