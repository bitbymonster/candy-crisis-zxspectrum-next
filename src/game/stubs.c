/* (port: what is not ported yet - the sound, the tutorial's balloon, the dialogs - as
 * functions that do nothing; each to be replaced) */
#include "main.h"
#include "soundfx.h"
#include "music.h"
#include "tutorial.h"
#include "pause.h"
#include "blitter.h"

void InitSound( void ) {}
void UpdateSound( void ) {}
void PlayStereo( int player, short which ) { (void)player; (void)which; }
void PlayStereoFrequency( int player, short which, short freq ) { (void)player; (void)which; (void)freq; }
void PlayMono( int which ) { (void)which; }
void ChooseMusic( short which ) { (void)which; }
void FastMusic( void ) {}
void SlowMusic( void ) {}

MTicks tutorialTime;
void UpdateBalloon( void ) {}
void StartBalloon( const char *message ) { (void)message; }
void EndTutorial( void ) {}

void HandleDialog( int type ) { (void)type; }
