/* The port's display, as the game's code (src/game) calls it: the original's own drawing
 * functions (gworld.h, blitter.h: SurfaceDrawBlob...) keep their names and arguments, and the
 * port's draw.c draws them with the Next's layers (video.h); the rest are the port's own, each
 * standing for a part of an original function that drew one window (marked "(port:" there).
 *
 * Coordinates are the original's: 24-pixel blobs, a board 144x312 (6x13, row 0 above the
 * window), a window's rects from its own top left. */
#ifndef DRAW_H
#define DRAW_H

#include "MTypes.h"

/* The surface the original's drawing functions draw into: the one last acquired
 * (SDLU_AcquireSurface).  The surfaces are names only: pointers to draw.c's tokens. */
extern struct SDL_Surface *g_drawSurface; /* (port.h's SDL_Surface: sdcc takes no typedef twice) */
void DrawAcquire( struct SDL_Surface *s ); /* (SDLU_AcquireSurface: s drawn into, until...) */
void DrawRelease( void );                  /* (SDLU_ReleaseSurface: the one before again) */

/* What was drawn into a board's sprite surface (playerSpriteSurface) within rect, gone: the
 * original's CleanSpriteArea, which copies the board's picture over that surface there */
void DrawCleanSprites( int player, const MRect *myRect );
/* (port) the sprites on player's board this tick so far: none, nothing for CleanSpriteArea to do */
int DrawSpriteCount( int player );
/* (port) whether any sprite on player's board this tick so far meets myRect: if not, cleaning
 * it or anything within it (CleanSpriteArea) does nothing */
int DrawSpritesIn( int player, const MRect *myRect );
/* (port) as SurfaceDrawAlpha( myRect, kGray, kLight, state ) on player's sprite surface */
void DrawGrayChunk( int player, const MRect *myRect, int state );
/* (port) as SurfaceDrawSprite( rect, blob, state ) on player's sprite surface (DrawChunks: blob
 * one of kFirstBlob..kLastBlob) */
void DrawBlobChunk( int player, const MRect *myRect, int blob, int state );
/* (port) a blob or gray of player's board column x drawn again at top (Bounce: after
 * SurfaceDrawBoard on the column, on the sprite surface), its rect at 24 * x, top: as
 * SurfaceDrawAlpha( rect, kGray, kLight, state ) for a gray, else SurfaceDrawBlob( player, rect,
 * blob, state, charred ) - without their tests, which there always find the same */
void DrawColumnBlob( int player, int x, int top, int blob, int state, int charred );
#ifdef __Z88DK_ZXNEXT__
/* (port) Bounce's SurfaceDrawBoard( player, board ) of a column on the sprite surface, then n of
 * its blobs, as Bounce's loop draws them, from the cell at grid (suction, charred: the same
 * cell's) upwards: the first at top, each next one kBlobVertSize up less gain hundredths of a
 * pixel; grays drawn with blink, blobs with their suction (kSquish if none, gain over 300) - or,
 * losing (DropLosers), their suction & kUpDown (kDying if none).  Each rect must be within the
 * board (top kBlobVertSize or more, bottom kBlobVertSize * kGridDown at most).  The top for the
 * next cell up */
int DrawColumnBlobs( int player, int x, const MRect *board, int n, const signed char *grid,
                     const signed char *suction, const signed char *charred, int top, int gain,
                     int blink, int losing );
/* (port) DropGrays' n grays falling in column x of player's board, from top upwards: each
 * rect kBlobVertSize up, cleaned (CleanSpriteArea) and the gray drawn on the sprite surface
 * (SurfaceDrawAlpha( rect, kGray, kLight, kGrayNoBlink )); *myRect left at the last's */
void DrawFallingGrays( int player, MRect *myRect, int n );
/* (port) SurfaceDrawBoard then SurfaceDrawAlpha( kGray, kLight, state ) of cell x, y on player's
 * board surface (BlinkGrays): the cell's tiles the gray's; none for row 0, above the board */
void DrawBoardGray( int player, int x, int y, int state );
#endif

/* The score window: the board's top strip, "SCORE" and the score, right aligned */
void DrawScore( int player, long value );

/* The next window: pair which (0, or 1 while the last is pulled away) at offset down the
 * window (24-pixel units; kNextHidden for none), blob B above A, each in its frame */
#define kNextHidden 999
void DrawNext( int player, int which, int offset, int blobB, int frameB, int blobA, int frameA );

/* The gray monitor: what unallocated grays come to (graymonitor.c's ShowGrayMonitor) */
void DrawGrayMonitor( int player, int unallocated );

/* The opponent: its pictures (5000 + which, 5100 + which: frames and glow masks); a frame, with
 * the glows (glowFrame[], panicFrame and character[1]'s colours) if glows */
void LoadOpponent( int which );
void DrawOpponent( int frame, int glows );

/* The screen laid out for one board (true) or two; a level's screen (its backgrounds, as
 * PrepareStageGraphics: type is the character's picture, backgroundID / 100); a picture as a
 * board's background (picBoard..., + backgroundID: picBoardRight where there is none is the
 * left's); a digit of the original's on a board (the difficulty choice); the stage window */
void SetLayout( int onePlayer );
void LoadStageScreen( int type );
/* The level (1-12) whose screen was loaded already, held, in the layout set (menu.c ShowHiscore,
 * for the best combo's replay): LoadStageScreen does not load it again; else 0 */
extern unsigned char g_screen_held;

/* The tutorial's balloon (src/balloon.c; tutorial.c's StartBalloon, UpdateBalloon): its font
 * loaded and the screen kept to erase it with; a character's width in the original's pixels (0:
 * not in the font); the balloon for message (laid out there: the last erased); the message's
 * character at index; the balloon erased */
void BalloonInit( void );
/* The hints' glow's colours and the bomb's blast's frames loaded, the first time (src/glow.c,
 * which has SurfaceDrawColor and SurfaceBlitAlpha); the blast shown this tick on each board, its
 * top left (Layer 2's: draw.c DrawSprites) */
void GlowInit( unsigned long screen, unsigned char index );
/* Player p's blast this tick, if any, as sprites from n (draw.c DrawSprites): the next free */
unsigned char BlastSprites( unsigned char p, unsigned char n );
/* The opponent's face's colours for its glows (if glows) and its panic, as they are now
 * (src/glow.c: draw.c DrawOpponent) */
void OpponentGlow( int glows );

int BalloonWidth( unsigned char c );
void BalloonOpen( const char *message );
void BalloonChar( unsigned char c, int index );
void BalloonErase( void );
void DrawBoardPicture( int player, int pictID );
void DrawBoardDigit( int player, const MRect *myRect, int digit );
void DrawStageNumber( int level );

/* The texts of a round won, on the board: kind 0 the time (value: seconds), 1 the bonus (value:
 * points) */
void DrawWinText( int player, int kind, long value );

/* The chain score floating over a board ("160x4"): its width, in the original's pixels */
int DrawZapScoreWidth( const char *text );
/* (port) the chain score text, its top left at top, left (the board's coordinates) this tick, in
 * r, g, b at alpha (0-255: faded towards black): the original draws it a character at a time
 * (SurfaceBlitWeightedCharacter, its zap font and that font's outline) */
void DrawZapScore( int player, const char *text, int top, int left, int r, int g, int b, int alpha );

#endif
