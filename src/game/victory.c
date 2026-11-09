// victory.c
#include "far.h" /* (port: first: the Next build's switchable banks) */

#include "SDLU.h"

#include "main.h"
#include "victory.h"
#include "players.h"
#include "gworld.h"
#include "grays.h"
#include "graphics.h"
#include "soundfx.h"
#include "score.h"
#include "control.h"
#include "random.h"
#include "tweak.h"
#include "gameticks.h"
#include "level.h"
#include "blitter.h"
#include "music.h"
#include "hiscore.h"
#include "keyselect.h"
#include "zap.h"
#include "pause.h"
#include "font.h"

MTicks winTime, loseTime;
int winStage, loseStage;
/* (port: last[] in 1/256ths of a pixel, not floats - int32_t: a column falls 312 pixels, past
 * 32767/256; drop[] is set but never read) */
int32_t last[kGridAcross];

void InitVictory( void )
{
	/* (port: the original loads the victory font here) */
}

void EndRound( int player )
{
	int count;

	loseTime = GameTickCount( );
	loseStage = 0;

	role[player] = kLosing;
	emotions[player] = kEmotionPanic;

	for( count=0; count<kGridAcross; count++ )
	{
		last[count] = 26; /* (port: 0.1 in 1/256ths) */
		(void)RandomBefore(1000); /* (port: the original's drop[count] = 0.4f + RandomBefore(1000)/20000, never read) */
		rowBounce[player][count] = 99;
	}

	if( player == 0 )
	{
		ChooseMusic( -1 );
		PlayMono( kLoss );
	}
}

void BeginVictory( int player )
{
	int count;
	
	endTime = GameTickCount( );
	winTime = GameTickCount( );
	winStage = 0;
	
	role[player] = kWinning;	
	emotions[player] = kEmotionHappy;
	
	EraseSpriteBlobs( player );
	
	for( count=0; count<kGridAcross; count++ )
	{
		rowBounce[player][count] = 99;
	}

	if( player == 0 )
	{
		ChooseMusic( -1 );
		PlayMono( kVictory );
	}
}

void Lose( int player )
{
	MTicks    gameTime = GameTickCount();
	int       skip = 1;
	MRect     boardRect;
	
	if( gameTime < loseTime )
		return;
	
	if( gameTime > loseTime )
	{
		skip = 2;
	}
		
	loseTime  += skip;
	loseStage += skip;

	if( loseStage < 120 )
	{
		DropLosers( player, skip );
	}
	else if( loseStage == 120 || loseStage == 121 )
	{
		loseStage = 122;

		/* (port: the original sets bottom to the surface's height, then its width, and never
		 * right, so that this rect is never as meant; here the board as meant) */
		boardRect.top    = boardRect.left = 0;
		boardRect.bottom = kGridDown * kBlobVertSize;
		boardRect.right  = kGridAcross * kBlobHorizSize;

		SDLU_AcquireSurface( playerSurface[player] );
		SurfaceDrawBoard( player, &boardRect );
		SDLU_ReleaseSurface( playerSurface[player] );

		CleanSpriteArea( player, &boardRect );
	}
	else if( loseStage == 240 || loseStage == 241 )
	{
		loseStage = 242;
		if( players == 1 && control[player] == kPlayerControl )
		{
			if( --credits > 0 )
			{
				HandleDialog( kContinueDialog );
			}
			else
			{
				AddHiscore( score[player] );
				ShowGameOverScreen( );
				
				showStartMenu = true;
			}
		}
		else if( players == 2 )
		{
			AddHiscore( score[player] );
		}
	}
}

void DropLosers( int player, int skip )
{
	int x, y, suck;
	static const int beginDrop[] = { 28, 14, 0, 7, 21, 35 }; /* (port: static) */
#ifdef __Z88DK_ZXNEXT__
	int ya, yb; /* (port: the rows drawn by DrawColumnBlobs) */
#endif
	int32_t thisDrop; /* (port: in 1/256ths, not a float: int32_t, as last[]) */
	MRect myRect;
	
	SDLU_AcquireSurface( playerSpriteSurface[player] );

	for( x=0; x<kGridAcross; x++ )
	{
		if( loseStage >= beginDrop[x] )
		{
			/* (port: last[x] + skip * (0.7 + last[x] / 12), in 1/256ths) */
			thisDrop = last[x] + skip * ( 179 + last[x] / 12 );
			
			CalcBlobRect( x, 0, &myRect );
			myRect.top = last[x] >> 8;
			myRect.bottom = kGridDown * kBlobVertSize;
#ifdef __Z88DK_ZXNEXT__
			/* (port: SurfaceDrawBoard, and the blobs wholly on the board - rows ya to yb - at once
			 * in Z80 code: draw.h DrawColumnBlobs; the others, above the board's top or over its
			 * bottom, by the loop below as the original draws them) */
			ya = 1;
			yb = 0;
			{
				int t0 = (int)( thisDrop >> 8 );
				if( t0 <= kGridDown*kBlobVertSize - kBlobVertSize ) /* (else none wholly on the board) */
				{
					ya = t0 >= kBlobVertSize ? 0 : 1;
					yb = ( kGridDown*kBlobVertSize - kBlobVertSize - t0 ) / kBlobVertSize;
					if( yb > kGridDown-1 ) yb = kGridDown-1;
				}
				if( yb >= ya )
					DrawColumnBlobs( player, x, &myRect, yb - ya + 1, &grid[player][x][yb],
					                 &suction[player][x][yb], &charred[player][x][yb],
					                 t0 + yb * kBlobVertSize, 0, kGrayNoBlink, 1 );
				else
					DrawColumnBlobs( player, x, &myRect, 0, 0, 0, 0, 0, 0, kGrayNoBlink, 1 );
			}
#else
			SurfaceDrawBoard( player, &myRect );
#endif
			SetUpdateRect( player, &myRect );

			if( (thisDrop >> 8) <  (kGridDown*kBlobVertSize) )
			{
				myRect.top = thisDrop >> 8;
				myRect.bottom = myRect.top + kBlobVertSize;
				
				y=0;
				while( myRect.top < (kGridDown*kBlobVertSize) )
				{
#ifdef __Z88DK_ZXNEXT__
					if( y == ya && yb >= ya ) /* (port: rows ya to yb drawn above: passed over) */
					{
						myRect.top += ( yb - ya + 1 ) * kBlobVertSize;
						myRect.bottom += ( yb - ya + 1 ) * kBlobVertSize;
						y = yb + 1;
						continue;
					}
#endif
					if( grid[player][x][y] >= kFirstBlob && 
						grid[player][x][y] <= kLastBlob )
					{
						suck = suction[player][x][y] & (kUpDown);
						if( suck == kNoSuction ) suck = kDying;
						SurfaceDrawBlob( player, &myRect, grid[player][x][y], suck, charred[player][x][y] );
					}
					else if( grid[player][x][y] == kGray )
					{
						SurfaceDrawAlpha( &myRect, kGray, kLight, kGrayNoBlink );
					} 
					
					OffsetMRect( &myRect, 0, kBlobVertSize );
					y++;
				}
				
				last[x] = thisDrop;
			}
		}
	}

	SDLU_ReleaseSurface( playerSpriteSurface[player] );
}

void Win( int player )
{
	int x, y;
	
	if( GameTickCount() >= winTime )
	{			
		if( winStage < (kGridDown * kGridAcross) )
		{
			y = (kGridDown-1) - (winStage / kGridAcross);
			x = (winStage % kGridAcross);
			if( y & 2 ) x = (kGridAcross-1) - x;
						
			if( grid[player][x][y] == kGray )
			{
				suction[player][x][y] = kGrayBlink1;
				death[player][x][y] = 0;
				score[player] += 20;
			}
			else if( grid[player][x][y] >= kFirstBlob && grid[player][x][y] <= kLastBlob )
			{
				suction[player][x][y] = kInDeath;
				death[player][x][y] = 0;
				score[player] += 100;
			}
		}
		else if( winStage == 140 && control[player] == kPlayerControl )
		{
			DrawTimerCount( player );
			/* (port: the next round's song loaded now, while the board stands still and the
			 * victory's sample is over, not when the round begins: BeginRound) */
			if( players < 2 )
				PreloadMusic( PortLevelMusic( level + 1 ) );
		}
		else if( winStage == 200 && control[player] == kPlayerControl )
		{
			DrawTimerBonus( player );
		}
		
		winTime++;
		winStage++;
	}
	
	if( winStage < 140 )
	{	
		KillBlobs( player );
	}

	if( winStage >= 280 )
	{
		if( control[player] == kPlayerControl )
		{
			IncrementLevel( );
			BeginRound( true );
		}
	}
}

void DrawTimerCount( int player )
{
	/* (port: the original draws the victory font's 'A' ("TIME") and the seconds the round took,
	 * then "S", on the board) */
	DrawWinText( player, 0, (long)( (endTime - startTime) / 60 ) );
	PlayStereo( player, kSplop );
}

void DrawTimerBonus( int player )
{
	int timer;
	long bonus; /* (port: long: 30000 times the level) */
	
	timer = (endTime - startTime) / 60;
	     if( timer <= 10 ) bonus = 30000;
	else if( timer <= 20 ) bonus = 10000;
	else if( timer <= 30 ) bonus =  5000;
	else if( timer <= 45 ) bonus =  4000;
	else if( timer <= 60 ) bonus =  3000;
	else if( timer <= 80 ) bonus =  2000;
	else if( timer <=100 ) bonus =  1000;
	else if( timer <=120 ) bonus =   500;
	else                   bonus =     0;
	
	if( players == 1 ) bonus *= level;
	
	score[player] += bonus;
	
	/* (port: the original draws the victory font's 'B' ("BONUS") and the points, then "P", on
	 * the board) */
	DrawWinText( player, 1, bonus );
	PlayStereo( player, kSplop );
}
