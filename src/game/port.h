/* What the original's game code takes from SDL, for the port (src/game: the original's files,
 * kept close to it so that they can be compared; notes/progress.md).
 *
 * The original draws into SDL surfaces: a surface "acquired", blobs drawn into it at rects in
 * its 24-pixel board coordinates, then "released".  Here the surfaces are names only - the
 * acquire and release calls do nothing - and the drawing functions (SurfaceDrawBlob...) keep
 * their names and arguments but draw with the Next's layers (draw.c).
 *
 * The integer sizes: the original's int is 32 bits, the Z80's 16, so what can pass 32767 is
 * declared with a type of its own size where the port changed it (each marked "(port: ...)"). */
#ifndef PORT_H
#define PORT_H

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#ifndef SDL_h_ /* (the real ones, in the host build's own SDL code: input_sdl.c) */
typedef struct SDL_Surface SDL_Surface; /* (never defined: names only, draw.h) */
typedef struct SDL_Renderer SDL_Renderer;
typedef struct SDL_Window SDL_Window;
typedef struct SDL_Texture SDL_Texture;
typedef struct SDL_Rect {
    int x, y, w, h;
} SDL_Rect;
#endif

#include "draw.h"

/* (the surface acquired is the one the drawing functions draw into, until released, when the
 * one acquired before is again, as the original's SDLU keeps them: draw.h) */
#define SDLU_AcquireSurface(s) DrawAcquire(s)
#define SDLU_ReleaseSurface(s) DrawRelease()

#define SDL_abs(x) abs(x)
#define SDL_memcpy memcpy
#define SDL_memset memset
#define SDL_strlen strlen

/* (port: the flow outside play, the port's own: game.c) the game over screen, the end of the
 * game (the original's RegisteredVictory) */
void PortGameOverScreen( void );
void PortTotalVictory( void );
/* (port) whether level lv (1-12, kTutorialLevel) is in the pack: all of them with candy.dat, else
 * the demo's (assets.h DEMO_LEVELS); PortFoldLevel: lv if so, else the demo's level it stands
 * for (src/menu.c) */
int PortLevelReady( int lv );
int PortFoldLevel( int lv );
/* (port) where the next level is not in the pack: offers to download candy.dat; nonzero if it
 * was, and the level is there now.  Else the game's screen is as it was, for the game's end (the
 * high score) - src/menu.c */
unsigned char PortOfferDownload( void );
/* (port) the continue dialog's choice (pause.c HandleDialog): nonzero to continue, with credits
 * left (src/menu.c) */
unsigned char PortContinue( unsigned char credits );
/* (port) the high score dialog's name typed into name (10 characters at most, terminated), for
 * what (kPortHiscore: a high score, kPortCombo: the best combo, both: both; kPortPlayer1 or 2: in
 * a game of two, whose combo) and its points: nonzero if one was (src/menu.c) */
enum { kPortHiscore = 1, kPortCombo = 2, kPortPlayer1 = 4, kPortPlayer2 = 8 };
unsigned char PortHiscoreName( char *name, long score, unsigned char what );
/* (port) the best combo's replay's texts: its name and points (hiscore.c ShowBestCombo's) */
void PortBestCombo( const char *name, long value );
/* (port) the settings file written, with the high scores (src/config.h) */
unsigned char config_save( void );

/* (port) the name of the key that does control which of player 1's - the original's order:
 * left, right, drop, rotate - into out (at most 8 characters, no 0 after): its length (the
 * tutorial's messages: the original names SDL's; src/keys.c) */
int PortKeyName( int which, char *out );

/* (port) n in decimal at s, terminated: the end (the original uses SDL_snprintf) */
char *PortFormatInt( char *s, long n );

#endif
