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
#else
#include <stdlib.h>
#include <time.h>
#endif

void DrawSprites( void );   /* (draw.c) */
void DrawBeginTick( void ); /* (draw.c) */
#ifdef __Z88DK_ZXNEXT__
extern uint8_t far_page;
#endif

/* (the flow outside play, the port's own, later: src/game/port.h) */
void PortGameOverScreen( void )
{
}

void PortTotalVictory( void )
{
}

/* (tests: set by a JNext script before the game starts, as tools/game_load.py does: the level
 * to start at, straight into a game without the menu, and the computer on both sides; or a game
 * of two players, or solitaire (the computer playing it with g_autoplay), or the tutorial; level
 * 255, the best combo's replay) */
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
	video_init( );
	if( pack_init( ) )
		return 1;
	video_load_tiles( );
	config_load( );
#ifdef __Z88DK_ZXNEXT__
	music_init( );
	g_port_seed = ZXN_READ_REG( 0x1f ) * 257UL + 1; /* (the raster line, as things have taken) */
#else
	/* ($CC_SEED: the seed the Next took, for tools/screen_check.py) */
	g_port_seed = getenv( "CC_SEED" ) ? (uint32_t)strtoul( getenv( "CC_SEED" ), NULL, 0 ) : (uint32_t)time( NULL );
	/* ($CC_LEVEL, $CC_AUTOPLAY: as a JNext script sets them on the Next; $CC_SEED alone is
	 * level 1, without the menu) */
	if( getenv( "CC_LEVEL" ) )
		g_start_level = (uint8_t)atoi( getenv( "CC_LEVEL" ) );
	else if( getenv( "CC_SEED" ) )
		g_start_level = 1;
	g_autoplay = getenv( "CC_AUTOPLAY" ) != NULL;
	g_start_2p = getenv( "CC_2P" ) != NULL;
	g_start_solo = getenv( "CC_SOLO" ) != NULL;
	g_start_tutorial = getenv( "CC_TUTORIAL" ) != NULL;
#endif
	GameInit( );
	for( ;; )
	{
		uint8_t item = !g_start_level ? TitleMenu( ) : g_start_level == 255 ? MENU_HISCORES : g_start_2p ? MENU_2P : g_start_solo ? MENU_SOLITAIRE : g_start_tutorial ? MENU_TUTORIAL : MENU_1P;
		if( item == MENU_QUIT )
		{
#ifdef __Z88DK_ZXNEXT__
			ZXN_NEXTREG( 0x02, 0x01 ); /* (a soft reset: the Next's menu) */
#endif
			return 0;
		}
		showStartMenu = false;
		StopBalloon( ); /* (the tutorial's, if it was left with one: hiscore.c's in the original) */
		if( item == MENU_HISCORES )
		{
			if( g_start_level != 255 ) /* (the test hook: the replay alone) */
				ShowHiscore( ); /* (src/menu.c: BREAK there, the menu) */
			if( !showStartMenu )
				ShowBestCombo( );
		}
		else if( item == MENU_TUTORIAL )
		{
			/* (the original's level.c: the computer playing the tutorial's pattern) */
			InitGame( kAutoControl, kNobodyControl );
			level = kTutorialLevel;
			BeginRound( true );
			InitTutorial( );
		}
		else
		{
			/* (the original's: the second player a player, the computer, or nobody - solitaire) */
			InitGame( g_autoplay ? kAIControl : kPlayerControl,
			          item == MENU_2P ? kPlayerControl : item == MENU_SOLITAIRE ? kNobodyControl : kAIControl );
			level = g_start_level ? g_start_level : 1;
			BeginRound( true );
		}
		while( !showStartMenu )
		{
			DrawBeginTick( );
			GameTick( );
			/* (BREAK: the game left, back to the menu - the original's pause dialog's "End
			 * Game", without the dialog; the keys as GameTick's CheckKeys read them) */
			if( key_down( KEY_BREAK ) )
				showStartMenu = true;
			DrawSprites( );
			if( video_frame( ) )
				return 0;
			g_ticks++;
			g_port_seed += 1; /* (each round's pieces from a seed of its own) */
		}
	}
}
