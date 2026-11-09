#ifndef PORT_MUSIC_H /* (port: a guard) */
#define PORT_MUSIC_H
// music.h


void EnableMusic( MBoolean on );
void PauseMusic( void );
void ResumeMusic( void );
void FastMusic( void );
void SlowMusic( void );
int GetCurrentMusic( void );
void ChooseMusic( short which );
/* (port) the song for ChooseMusic( which ) loaded now, if nothing plays meanwhile (no song: the
 * silence, or a sample), so that ChooseMusic later only starts it; the loading stops the game
 * (the pack's reads), so it is done where the screen stands still */
void PreloadMusic( short which );
void ShutdownMusic();


extern MBoolean musicOn;
extern int      musicSelection;


#endif
