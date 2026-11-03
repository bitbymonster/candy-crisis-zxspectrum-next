#ifndef PORT_CONTROL_H /* (port: a guard) */
#define PORT_CONTROL_H
// control.h

void PlayerControl( int player );
void AIControl( int player );
void ChooseAIDestination( int player );
int32_t TestAIDestination( int player, int testX, int testR ); /* (port: int32_t, as the scores below) */
int GetRowHeight( int player, int row );
int DetermineEmotion( int player );
int TestTemporaryGrid( void );
void QuickRemove( signed char myGrid[kGridAcross][kGridDown], int x, int y, int color );
MBoolean CanReach( int player, int testX );
int32_t ScoreTemporaryGrid( void ); /* (port: int32_t: a board's score passes 32767) */
int BestColor( int player, int BlobX, int BlobY );
void LogText( char string[] );
void LogGrid( signed char myGrid[kGridAcross][kGridDown] );
void AutoControl( int player );

extern int destinationX[2], destinationR[2];
extern signed char tempGrid[kGridAcross][kGridDown];
extern MTicks timeAI[2];
extern MBoolean moveQuick[2];
enum
{
	kEmotionNeutral = 0,
	kEmotionSad,
	kEmotionHappy,
	kEmotionPanic
};

#endif
