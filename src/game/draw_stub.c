/* (port: the display, doing nothing yet: draw.h) */
#include "main.h"
#include "gworld.h"
#include "graphics.h"
#include "blitter.h"

static char s_tokens[8];
SDL_Surface *g_drawSurface;
SDL_Surface *playerSurface[2] = { (SDL_Surface *)&s_tokens[0], (SDL_Surface *)&s_tokens[1] };
SDL_Surface *playerSpriteSurface[2] = { (SDL_Surface *)&s_tokens[2], (SDL_Surface *)&s_tokens[3] };
SDL_Surface *blastSurface = (SDL_Surface *)&s_tokens[4];
SDL_Surface *blastMaskSurface = (SDL_Surface *)&s_tokens[5];

void DrawAcquire( SDL_Surface *s ) { g_drawSurface = s; }
void DrawRelease( void ) {}
void SurfaceDrawBoard( int player, const MRect *myRect ) { (void)player; (void)myRect; }
void SurfaceDrawShadow( const MRect *myRect, int blob, int state ) { (void)myRect; (void)blob; (void)state; }
void SurfaceDrawAlpha( const MRect *myRect, int blob, int mask, int state ) { (void)myRect; (void)blob; (void)mask; (void)state; }
void SurfaceDrawColor( const MRect *myRect, int blob, int state, int r, int g, int b, int w ) { (void)myRect; (void)blob; (void)state; (void)r; (void)g; (void)b; (void)w; }
void SurfaceDrawBlob( int player, const MRect *myRect, int blob, int state, int charred ) { (void)player; (void)myRect; (void)blob; (void)state; (void)charred; }
void SurfaceDrawSprite( const MRect *myRect, int blob, int state ) { (void)myRect; (void)blob; (void)state; }
void SurfaceBlitAlpha( SDL_Surface* back, SDL_Surface* source, SDL_Surface* alpha, SDL_Surface* dest, const MRect* backRect, const MRect* sourceRect, const MRect* alphaRect, const MRect* destRect ) { (void)back; (void)source; (void)alpha; (void)dest; (void)backRect; (void)sourceRect; (void)alphaRect; (void)destRect; }
void SurfaceBlitWeightedCharacter( SkittlesFontPtr font, unsigned char text, MPoint *dPoint, int r, int g, int b, int alpha ) { (void)font; (void)text; (void)dPoint; (void)r; (void)g; (void)b; (void)alpha; }
void SetUpdateRect( int player, MRect *where ) { (void)player; (void)where; }
void UpdatePlayerWindow( int player ) { (void)player; }

void DrawPairSprite( int player, int which, const MRect *myRect, int blob, int state ) { (void)player; (void)which; (void)myRect; (void)blob; (void)state; }
void HidePairSprites( int player ) { (void)player; }
void DrawCleanSprites( int player, const MRect *myRect ) { (void)player; (void)myRect; }
int DrawSpriteCount( int player ) { (void)player; return 0; }
int DrawSpritesIn( int player, const MRect *myRect ) { (void)player; (void)myRect; return 0; }
void DrawGrayChunk( int player, const MRect *myRect, int state ) { (void)player; (void)myRect; (void)state; }
void DrawBlobChunk( int player, const MRect *myRect, int blob, int state ) { (void)player; (void)myRect; (void)blob; (void)state; }
void DrawColumnBlob( int player, int x, int top, int blob, int state, int charred ) { (void)player; (void)x; (void)top; (void)blob; (void)state; (void)charred; }
void DrawScore( int player, long value ) { (void)player; (void)value; }
void DrawNext( int player, int which, int offset, int blobB, int frameB, int blobA, int frameA ) { (void)player; (void)which; (void)offset; (void)blobB; (void)frameB; (void)blobA; (void)frameA; }
void DrawGrayMonitor( int player, int unallocated ) { (void)player; (void)unallocated; }
void LoadOpponent( int which ) { (void)which; }
void DrawOpponent( int frame, int glows ) { (void)frame; (void)glows; }
void SetLayout( int onePlayer ) { (void)onePlayer; }
void LoadStageScreen( int type ) { (void)type; }
void DrawBoardPicture( int player, int pictID ) { (void)player; (void)pictID; }
void DrawBoardDigit( int player, const MRect *myRect, int digit ) { (void)player; (void)myRect; (void)digit; }
void DrawStageNumber( int level ) { (void)level; }
void DrawWinText( int player, int kind, long value ) { (void)player; (void)kind; (void)value; }
int DrawZapScoreWidth( const char *text ) { return 12 * (int)strlen( text ); }
void DrawZapScore( int player, const char *text, int top, int left, int r, int g, int b, int alpha ) { (void)player; (void)text; (void)top; (void)left; (void)r; (void)g; (void)b; (void)alpha; }
void PortGameOverScreen( void ) {}
void PortTotalVictory( void ) {}
unsigned char PortOfferDownload( void ) { return 0; }
int PortLevelReady( int lv ) { (void)lv; return 1; }
int PortFoldLevel( int lv ) { return lv; }
unsigned char PortContinue( unsigned char credits ) { (void)credits; return 1; }
unsigned char PortHiscoreName( char *name, long score, unsigned char what ) { (void)name; (void)score; (void)what; return 0; }
void PortBestCombo( const char *name, long value ) { (void)name; (void)value; }
/* (the original's names, SDL_GetKeyName's for its playerKeys[1]: so the tutorial's messages are
 * as long as the original's, and typed in as many ticks) */
int PortKeyName( int which, char *out )
{
	static const char *const name[4] = { "Left", "Right", "Down", "Up" };
	int n = (int)strlen( name[which] );
	memcpy( out, name[which], n );
	return n;
}
void BalloonInit( void ) {}
void GlowInit( unsigned long screen, unsigned char index ) { (void)screen; (void)index; }
void OpponentGlow( int glows ) { (void)glows; }
int BalloonWidth( unsigned char c ) { (void)c; return 0; }
void BalloonOpen( const char *message ) { (void)message; }
void BalloonChar( unsigned char c, int index ) { (void)c; (void)index; }
void BalloonErase( void ) {}
unsigned char config_save( void ) { return 0; }
