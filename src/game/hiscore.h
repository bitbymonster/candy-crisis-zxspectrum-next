#ifndef PORT_HISCORE_H /* (port: a guard) */
#define PORT_HISCORE_H
// hiscore.h

#define kNameLength 11 /* (port: 40: here names of 10 characters, as the board shows them) */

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

/* (port) high score i (0-9) into *out: nonzero if the table is not the original's default; and
 * high score i set from *in (the settings file's: src/config.c).  Copies, as the table is in
 * this file's bank on the Next, the settings' code in another */
unsigned char PortGetHiscore( unsigned char i, HighScore *out );
void PortSetHiscore( unsigned char i, const HighScore *in );
/* (port) the best combo into *out: nonzero if it is not the original's; and set from *in */
unsigned char PortGetCombo( Combo *out );
/* (port) both tables the original's again (ShowHiscore: DELETE held) */
void PortResetHiscores( void );
void PortSetCombo( const Combo *in );

#endif
