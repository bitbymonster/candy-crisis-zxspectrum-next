// grays.c

#include "SDLU.h"

#include "main.h"
#include "grays.h"
#include "players.h"
#include "graphics.h"
#include "gworld.h"
#include "control.h"
#include "soundfx.h"
#include "score.h"
#include "random.h"
#include "graymonitor.h"
#include "gameticks.h"
#include "blitter.h"
#include "zap.h"
#include "level.h"
#include "opponent.h"

int grays[2][kGridAcross], grayAir[2][kGridAcross];
int unallocatedGrays[2], lockGrays[2], rowBounce[2][kGridAcross], splat[2][kGridAcross];
MTicks blinkTime[2];
int blinkStage[2];
const int blinkList[] = { kGrayNoBlink, kGrayBlink1,  kGrayBlink2, 
  						  kGrayBlink3,  kGrayBlink2,  kGrayBlink1   };

void InitGrays( void )
{
	int player, gridX;
	
	blinkTime[0] = GameTickCount( );
	blinkTime[1] = GameTickCount( ) + 60;
	
	for( player=0; player<=1; player++ )
	{
		blinkStage[player] = 0;
		unallocatedGrays[player] = 0;
		
		for( gridX=0; gridX<kGridAcross; gridX++ )
		{
			grays[player][gridX] = 0;
			rowBounce[player][gridX] = -1;
		}
	}	
}

void BlinkGrays( int player )
{
	int x, y, currentBlinkGraphic;
	MRect myRect;
	
	if( blinkTime[player] > GameTickCount( ) )
		return;
	
	blinkTime[player] += 2;
	blinkStage[player]++;
	
	if( blinkStage[player] > 5 )
	{
		blinkStage[player] = 0;
		blinkTime[player] = GameTickCount( ) + kTimeBetweenBlinks;
	}
	
    currentBlinkGraphic = blinkList[ blinkStage[player] ];

    SDLU_AcquireSurface( playerSurface[player] );
    
    for( x=0; x<kGridAcross; x++ )
    {
        if( rowBounce[player][x] == -1 )
        {
            /* (port: the column's cells by pointers, not indexed each time) */
            const signed char *g = &grid[player][x][kGridDown-1], *s = &suction[player][x][kGridDown-1];
            for( y=kGridDown-1; y>=0; y--, g--, s-- )
            {			
                if( (*g == kGray) &&
                    (*s == kGrayNoBlink) )
                {
                    CalcBlobRect( x, y, &myRect );
#ifdef __Z88DK_ZXNEXT__
                    /* (port: SurfaceDrawBoard then SurfaceDrawAlpha of the cell, as their tiles
                     * directly: draw.h DrawBoardGray) */
                    DrawBoardGray( player, x, y, currentBlinkGraphic );
#else
                    SurfaceDrawBoard( player, &myRect );
                    SurfaceDrawAlpha( &myRect, kGray, kLight, currentBlinkGraphic );
#endif
                    CleanSpriteArea( player, &myRect );
                }					
            }
        }
    }
    
    SDLU_ReleaseSurface( playerSurface[player] );
}

void CalculateGrays( int player, int blobsToDrop )
{
	if( blobsToDrop < unallocatedGrays[1-player] )
	{
		unallocatedGrays[1-player] -= blobsToDrop;
		lockGrays[1-player] -= blobsToDrop;
		if( lockGrays[1-player] < 0 ) lockGrays[1-player] = 0;
		
		blobsToDrop = 0;
		ShowGrayMonitor( 1-player );
	}
	else
	{
		blobsToDrop -= unallocatedGrays[1-player];
		unallocatedGrays[1-player] = 0;
		lockGrays[1-player] = 0;
		ShowGrayMonitor( 1-player );
		
		unallocatedGrays[player] += blobsToDrop;
		ShowGrayMonitor( player );
	}
}

void LockGrays( int player )
{
	lockGrays[player] = unallocatedGrays[player];
}

void SetupGrays( int player )
{
	int grayX, change;
	MBoolean onlyOnce[kGridAcross];
	int rowFree[kGridAcross];
	
	if( role[player] == kDropGrays ) return; // next time around
	
	for( grayX=0; grayX < kGridAcross; grayX++ )
	{
		grayAir[player][grayX] = -RandomBefore(kBlobVertSize*3/2);
		rowFree[grayX] = -1;
		
		while( grid[player][grayX][rowFree[grayX]+1] == kEmpty && 
			   rowFree[grayX] < (kGridDown-1) )
			rowFree[grayX]++;
	}
	
	while( lockGrays[player] >= kGridAcross )
	{
		change = 0;
		
		for( grayX=0; grayX < kGridAcross; grayX++ )
		{
			if( rowFree[grayX] >= 0 )
			{
				grays[player][grayX]++;
				//grayAir[player][grayX] -= kBlobVertSize;
				rowFree[grayX]--;
				change++;
			}
		}
		
		lockGrays[player] -= change;
		unallocatedGrays[player] -= change;
		
		if( change == 0 ) break;
	}
	
	if( lockGrays[player] > 0 )
	{
		for( grayX = 0; grayX < kGridAcross; grayX++ )
		{
			onlyOnce[grayX] = rowFree[grayX] > 0;
		}
		
		while( (onlyOnce[0] || onlyOnce[1] || onlyOnce[2] ||
			    onlyOnce[3] || onlyOnce[4] || onlyOnce[5]) &&
			   (lockGrays[player] > 0) )
		{
			grayX = RandomBefore(kGridAcross);
			
			if( onlyOnce[grayX] )
			{
				grays[player][grayX]++;
				//grayAir[player][grayX] -= kBlobVertSize;
				lockGrays[player]--;
				unallocatedGrays[player]--;
				onlyOnce[grayX] = false;
			}
		}
	}
}

void DropGrays( int player )
{
	MRect myRect;
	int count, grayX;
	
	if( blobTime[player] > GameTickCount( ) )
		return;
		
	blobTime[player]++;
	
	for( grayX = 0; grayX < kGridAcross; grayX++ )
	{
		if( grays[player][grayX] > 0 )
		{
			myRect.bottom = grayAir[player][grayX];
			myRect.left = kBlobHorizSize * grayX;
			myRect.top = myRect.bottom - (kBlobVertSize * grays[player][grayX]);
			myRect.right = myRect.left + kBlobHorizSize;
			CleanSpriteArea( player, &myRect );
			
			grayAir[player][grayX] += 4;
			if( grayAir[player][grayX] > 0 ) grayAir[player][grayX] += grayAir[player][grayX] / 12;
			
			if( ( grayAir[player][grayX] / kBlobVertSize ) >= GetRowHeight( player, grayX ) )
			{
				PlaceGrayRow( player, grayX );
				ShowGrayMonitor( player );
			}
			else
			{
				myRect.top = grayAir[player][grayX];
				myRect.bottom = myRect.top + kBlobVertSize;
				
				SDLU_AcquireSurface( playerSpriteSurface[player] );

#ifdef __Z88DK_ZXNEXT__
				/* (port: the loop below at once, in Z80 code: draw.h) */
				DrawFallingGrays( player, &myRect, grays[player][grayX] );
				(void)count;
#else
				for( count=0; count<grays[player][grayX]; count++ )
				{
					OffsetMRect( &myRect, 0, -kBlobVertSize );
					CleanSpriteArea( player, &myRect );
					SurfaceDrawAlpha( &myRect, kGray, kLight, kGrayNoBlink );					
				}
#endif

				SDLU_ReleaseSurface( playerSpriteSurface[player] );
			}
		}
	}
	
	Bounce( player );
		
	if( !BusyDroppingGrays( player ) )
	{
		role[player] = kWaitForRetrieval;
	}
}

MBoolean BusyDroppingGrays( int player )
{
	int grayX;
	
	for( grayX = 0; grayX<kGridAcross; grayX++ )
	{
		if( rowBounce[player][grayX] >= 0 ||
			grays[player][grayX] > 0 ) 
		{
			return true;
		} 
	}

	return false;
}

void PlaceGrayRow( int player, int grayX )
{
	int grayY;
	MRect myRect;

	if( player == 1 ) OpponentPissed( );
	
	rowBounce[player][grayX] = 0;
	splat[player][grayX] = GetRowHeight( player, grayX )+1;
	
	SDLU_AcquireSurface( playerSurface[player] );
	
	while( grays[player][grayX] > 0 )
	{
		grayY = GetRowHeight( player, grayX );
				
		grid[player][grayX][grayY] = kGray;
		suction[player][grayX][grayY] = kGrayNoBlink;
		
		CalcBlobRect( grayX, grayY, &myRect );
		SurfaceDrawAlpha( &myRect, kGray, kLight, kGrayNoBlink );
		CleanSpriteArea( player, &myRect );
		
		grays[player][grayX]--;
	}
	
	SDLU_ReleaseSurface( playerSurface[player] );
	
	PlayStereoFrequency( player, kBounce, player );
}

void Bounce( int player )
{
	int x, y, bounce, suck, blob, rows, currentBlinkGraphic;
	MRect blobRect;
	int compress; /* (port: in 1/100ths of a pixel, not doubles) */
	int top, frac, gain; /* (port: the original's blobTop, top * 100 + frac, without its division) */
	signed char *g, *s, *ch; /* (port: the column's cells, walked) */
	/* (port: the original's -kBlobVertSize + 0.83, + 1.58 ... in 1/100ths; static: sdcc copies a
	 * local table onto the stack at each call) */
	static const int compressList[kZapFrames+1] = { 
							 -kBlobVertSize * 100 + 83,
							 -kBlobVertSize * 100 + 158,
							 -kBlobVertSize * 100 + 222,
							 -kBlobVertSize * 100 + 276,
							 -kBlobVertSize * 100 + 320,
							 -kBlobVertSize * 100 + 355,
							 -kBlobVertSize * 100 + 380,
							 -kBlobVertSize * 100 + 395,
							 -kBlobVertSize * 100 + 400,
							 -kBlobVertSize * 100 + 395,
							 -kBlobVertSize * 100 + 380,
							 -kBlobVertSize * 100 + 355,
							 -kBlobVertSize * 100 + 320,
							 -kBlobVertSize * 100 + 276,
							 -kBlobVertSize * 100 + 222,
							 -kBlobVertSize * 100 + 158,
							 -kBlobVertSize * 100 + 83,
							 -kBlobVertSize * 100 + 0,
							 -kBlobVertSize * 100 + 0,
							 -kBlobVertSize * 100 + 0,
							 -kBlobVertSize * 100 + 0
						   };
	
    currentBlinkGraphic = blinkList[ blinkStage[player] ];
    
    SDLU_AcquireSurface( playerSpriteSurface[player] );
    
    for( x=0; x<kGridAcross; x++ )
    {
        if( rowBounce[player][x] >= 0 ) CleanSplat( player, x, splat[player][x], rowBounce[player][x] );
    }
    
    for( x=0; x<kGridAcross; x++ )
    {
        bounce = rowBounce[player][x];
        if( bounce >= 0 )
        {
            compress = compressList[bounce];
            rows = GetRowHeight( player, x );
            
            CalcBlobRect( x, rows, &blobRect );
            blobRect.bottom = kBlobVertSize * kGridDown;
#ifndef __Z88DK_ZXNEXT__
            SurfaceDrawBoard( player, &blobRect ); /* (port: on the Next, in DrawColumnBlobs) */
#endif
            SetUpdateRect( player, &blobRect );
            
            /* (port: the blobs' rects' top, the original's blobTop / 100: blobTop from
             * kBlobVertSize * (kGridDown-1) * 100, + compress a blob, kept as top * 100 + frac -
             * compress is -kBlobVertSize * 100 + gain, gain 0..400; and the column's cells by
             * pointers, not indexed each time) */
            top = kBlobVertSize * (kGridDown-1);
            frac = 0;
            gain = compress + kBlobVertSize * 100;
            g = &grid[player][x][kGridDown-1];
            s = &suction[player][x][kGridDown-1];
            ch = &charred[player][x][kGridDown-1];
            
            y = kGridDown-1;
#ifdef __Z88DK_ZXNEXT__
            /* (port: SurfaceDrawBoard, then the blobs down to row 1, at once, in Z80 code (draw.h
             * DrawColumnBlobs: always, as rows is at most kGridDown-1).  Their rects' tops are at
             * least their rows' (compress only lowers them), so below the board's top; row 0's,
             * if any, by the loop below.  The frac it leaves is not needed: no blob is above row
             * 0) */
            {
                int last = rows > 0 ? rows : 1;
                if( last <= y )
                {
                    top = DrawColumnBlobs( player, x, &blobRect, y - last + 1, g, s, ch, top, gain,
                                           currentBlinkGraphic, 0 );
                    g -= y - last + 1;
                    s -= y - last + 1;
                    ch -= y - last + 1;
                    y = last - 1;
                }
            }
#endif
            for( ; y>=rows; y--, g--, s--, ch-- )
            {
                suck = *s;
                blob = *g;
                if( suck == kNoSuction && blob >= kFirstBlob &&
                    blob <= kLastBlob && compress > (-kBlobVertSize + 3) * 100 )
                {
                    suck = kSquish;
                }
                
                /* (port: the original's SurfaceDrawAlpha( &blobRect, kGray, kLight,
                 * currentBlinkGraphic ) for a gray, else SurfaceDrawBlob( player, &blobRect, blob,
                 * suck, charred ), here directly: draw.h) */
                DrawColumnBlob( player, x, top, blob, blob == kGray ? currentBlinkGraphic : suck, *ch );
                
                top -= kBlobVertSize;
                frac += gain;
                while( frac >= 100 )
                {
                    frac -= 100;
                    top++;
                }
            }
        }
    }

    for( x=0; x<kGridAcross; x++ )
    {
        if( rowBounce[player][x] >= 0 ) DrawSplat( player, x, splat[player][x], rowBounce[player][x] );
    }
    
    SDLU_ReleaseSurface( playerSpriteSurface[player] );
	
	for( x=0; x<kGridAcross; x++ )
	{
		if( rowBounce[player][x] >= 0 && rowBounce[player][x] < (kZapFrames) )
			rowBounce[player][x]++;
		else
			rowBounce[player][x] = -1;
	}
}
