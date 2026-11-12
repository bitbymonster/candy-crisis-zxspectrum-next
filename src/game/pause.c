// pause.c (port: the original's HandleDialog, for the dialogs the port has so far - the continue
// dialog - and what follows each choice.  The dialog itself, its drawing, keys and countdown, is
// the port's own: PortContinue, src/menu.c)
#include "far.h" /* (port: first: the Next build's switchable banks) */

#include "main.h"
#include "pause.h"
#include "random.h"
#include "gworld.h"
#include "soundfx.h"
#include "music.h"
#include "hiscore.h"
#include "level.h"
#include "score.h"

enum
{
	kNothing = -1,
	kEndGame = 3,  /* (port: the original's values, of its dialogs' items) */
	kContinue = 7
};

void HandleDialog( int type )
{
	const MRect boardWorldZRect = {0, 0, kBlobVertSize * (kGridDown-1), kBlobHorizSize * kGridAcross};
	int count;
	int dialogItem = kNothing;

	/* (port: the original's random numbers as the dialog opens - the rate its colours cycle at,
	 * then four points of the board's picture to take them from: none used here, but the same
	 * numbers taken, as the pieces and all after them come from the same generator) */
	(void)RandomBefore( 250 );
	for( count=0; count<4; count++ )
	{
		(void)RandomBefore( boardWorldZRect.right );
		(void)RandomBefore( boardWorldZRect.bottom );
	}

	PlayMono( kWhomp );

	if( type == kContinueDialog ) /* (port: the only one so far) */
		dialogItem = PortContinue( (unsigned char)credits ) ? kContinue : kEndGame;

	switch( dialogItem )
	{
		case kEndGame:
			ChooseMusic( -1 );
			AddHiscore( score[0] );
			if( players == 1 )
			{
				ShowGameOverScreen( );
			}
			/* (port: else the original's QuickFadeOut: the menu's screen comes next) */

			showStartMenu = true;
			break;

		case kContinue:
			displayedScore[0] = score[0] = roundStartScore[0];
			ShowScore( 0 );
			BeginRound( true );
			break;
	}
}
