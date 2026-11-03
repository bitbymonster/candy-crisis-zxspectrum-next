#ifndef PORT_SCORE_H /* (port: a guard) */
#define PORT_SCORE_H
// score.h

void InitScore( void );
void UpdateScore( int player );
void ShowScore( int player );

#define kNumberHorizSize 16
#define kNumberVertSize 32

extern MRect scoreWindowZRect, scoreWindowRect[2];
extern MBoolean scoreWindowVisible[2];
extern long roundStartScore[2], score[2], displayedScore[2]; /* (port: long, not int) */

extern const char characterList[];

#define kCharacterScore '!'
#define kCharacterStage '#'

#endif
