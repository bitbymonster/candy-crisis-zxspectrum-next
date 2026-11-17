/* (port: what is not ported yet - the host build's sound - as functions that do nothing) */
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
bool music_is_playing( short which ) { (void)which; return false; }
void PreloadMusic( short which ) { (void)which; }
void FastMusic( void ) {}
void SlowMusic( void ) {}
#endif

MTicks tutorialTime; /* (port: here, in main memory: tutorial.c's code is in a bank, and hiscore.c
                      * sets it) */

