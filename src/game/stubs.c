/* (port: what is not ported yet - the sound, the tutorial's balloon - as
 * functions that do nothing; each to be replaced) */
#include "main.h"
#include "soundfx.h"
#include "music.h"
#include "tutorial.h"
#include "pause.h"
#include "blitter.h"
#include "score.h"
#include "level.h"

#ifndef __Z88DK_ZXNEXT__ /* (port: the Next's are src/sound_next.c, src/music_next.c) */
void InitSound( void ) {}
void UpdateSound( void ) {}
void PlayStereo( int player, short which ) { (void)player; (void)which; }
void PlayStereoFrequency( int player, short which, short freq ) { (void)player; (void)which; (void)freq; }
void PlayMono( int which ) { (void)which; }
void ChooseMusic( short which ) { (void)which; }
void PreloadMusic( short which ) { (void)which; }
void FastMusic( void ) {}
void SlowMusic( void ) {}
#endif

MTicks tutorialTime;
void UpdateBalloon( void ) {}
void StartBalloon( const char *message ) { (void)message; }
void EndTutorial( void ) { showStartMenu = true; } /* (the original fades out too) */

