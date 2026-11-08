#ifndef PORT_RANDOM_H /* (port: a guard) */
#define PORT_RANDOM_H
// random.h

void InitRandom( int numPieces );
int GetPiece( int player );
int RandomBefore( int what );
int RandomRaw( void ); /* (port: control.c's spread search) */
int GetMagic( int player );
int GetGrenade( int player );
void AddExtraPiece( void );

extern int pieceMap[kBlobTypes];

/* (port) */
uint32_t PortSeed( void );  /* the pieces' seed at a round's start: the original's SDL_GetTicks() */
uint32_t TraceRandomSeed( void );

#endif
