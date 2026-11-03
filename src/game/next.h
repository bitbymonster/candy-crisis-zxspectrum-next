#ifndef PORT_NEXT_H /* (port: a guard) */
#define PORT_NEXT_H
// next.h


void InitNext( void );
void ShowNext( int player );
void RefreshNext( int player );
void UpdateNext( int player );
void PullNext( int player );
void ShowPull( int player );


extern MBoolean nextWindowVisible[2];
extern MRect nextWindowZRect, nextWindowRect[2];

#endif
