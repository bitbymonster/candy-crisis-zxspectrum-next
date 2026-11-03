#ifndef PORT_HISCORE_H /* (port: a guard) */
#define PORT_HISCORE_H
// hiscore.h

#define kNameLength 40

typedef struct
{
	signed char grid[kGridAcross][kGridDown];
	signed char a, b, m, g, lv, x, r, player;
	long value; /* (port: long, not int) */
	char name[kNameLength];
} Combo;

typedef struct 
{
	char name[kNameLength];
	long score; /* (port: long, not int) */
} HighScore;

void ShowHiscore( void );
void ShowBestCombo( void );
void AddHiscore( long score ); /* (port: long) */
void SubmitCombo( Combo *in );
void InitPotentialCombos( void );

extern Combo best, potentialCombo[2];
extern HighScore scores[10];
extern char highScoreName[256];
extern const char *highScoreText, *highScoreRank;

#endif
