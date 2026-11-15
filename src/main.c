/* Candy Crisis for the ZX Spectrum Next.
 *
 * For now (notes/progress.md): a one-player game against the computer, from level 1, started
 * again after it ends, with the music (on the Next); the title and the menus come later. */
#include <stdint.h>

#include "main.h"
#include "level.h"
#include "game.h"
#include "gameticks.h"
#include "hiscore.h"
#include "tutorial.h"

#include "assets.h"
#include "pack.h"
#include "video.h"
#include "music_play.h"
#include "config.h"
#include "menu.h"
#include "keys.h"

#ifdef __Z88DK_ZXNEXT__
#include <arch/zxn.h>
#include "next_mem.h"
#endif

void DrawSprites( void );   /* (draw.c) */
void DrawBeginTick( void ); /* (draw.c) */
#ifdef __Z88DK_ZXNEXT__
extern uint8_t far_page;
#endif

/* (the flow outside play, the port's own: src/game/port.h; PortGameOverScreen is menu.c's) */

/* (PortTotalVictory: ending.c, in its bank) */

/* (tests: set by a JNext script before the game starts, as tools/game_load.py does: the level
 * to start at, straight into a game without the menu, and the computer on both sides; or a game
 * of two players, or solitaire (the computer playing it with g_autoplay), or the tutorial; level
 * 255, the best combo's replay; 254, the end of the game's pictures) */
uint8_t g_start_level, g_autoplay, g_start_2p, g_start_solo, g_start_tutorial;

/* (config.h) the refresh rate asked for: 0 as the machine is, 50, 60.  Here, in main memory, as
 * both the front end's bank (config.c, menu.c) and the music's set-up (music_far.c) use it */
uint8_t g_force_hz;

int main( void )
{
#ifdef __Z88DK_ZXNEXT__
	/* (the game's banked code in its place: next_mem.h) */
	ZXN_NEXTREGA( 0x50, CODE_LOW_PAGE );
	ZXN_NEXTREGA( 0x51, CODE_LOW_PAGE + 1 );
	ZXN_NEXTREGA( 0x52, CODE_MID_PAGE );
	ZXN_NEXTREGA( 0x53, CODE_MID_PAGE + 1 );
	ZXN_NEXTREGA( 0x56, CODE_HIGH_PAGE );
	ZXN_NEXTREGA( 0x57, CODE_HIGH_PAGE + 1 );
	far_page = CODE_HIGH_PAGE; /* (the switchable banks' calls: far_call.asm) */
#endif
	/* (the start, and each game's: menu.c, in the front end's bank, out of main memory) */
	if( PortStartup( ) )
		return 1;
	for( ;; )
	{
		if( PortMenu( ) )
		{
#ifdef __Z88DK_ZXNEXT__
			ZXN_NEXTREG( 0x02, 0x01 ); /* (a soft reset: the Next's menu) */
#endif
			return 0;
		}
		while( !showStartMenu )
		{
			DrawBeginTick( );
			GameTick( );
			/* (BREAK: the game left, back to the menu - the original's pause dialog's "End
			 * Game", without the dialog; the keys as GameTick's CheckKeys read them) */
			if( key_down( KEY_BREAK ) )
				showStartMenu = true;
			if( showStartMenu )
				break; /* (the game over: its screen has shown, the sprites gone - not the last tick's again) */
			DrawSprites( );
			if( video_frame( ) )
				return 0;
			g_ticks++;
			g_port_seed += 1; /* (each round's pieces from a seed of its own) */
		}
	}
}
