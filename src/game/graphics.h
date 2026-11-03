#ifndef PORT_GRAPHICS_H /* (port: a guard) */
#define PORT_GRAPHICS_H
// graphics.h


void DrawSpriteBlobs( int player, int type );
void EraseSpriteBlobs( int player );
void CleanSpriteArea( int player, MRect *myRect );
void CalcBlobRect( int x, int y, MRect *myRect );
void DrawBackdrop( void );
void ShowTitle( void );
void InitBackdrop( void );




enum 
{
	blobBlinkAnimation = 0,
	blobJiggleAnimation,
	blobCryAnimation
};

/* (port: draw.c) the falling pair's blobs as sprites: which 0 or 1, at rect (24-pixel board
 * coordinates); and hidden */
void DrawPairSprite( int player, int which, const MRect *myRect, int blob, int state );
void HidePairSprites( int player );

#endif
