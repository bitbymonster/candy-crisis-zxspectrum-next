// random.c
#include "far.h" /* (port: first: the Next build's switchable banks) */

#include "main.h"
#include "random.h"

uint32_t randomSeed[2], pieceCount[2], grenadeTimer[2]; /* (port: 32 bits, as the original's unsigned int) */
int pieceMap[kBlobTypes], numPieces;


/* (port: 32 bits; and not static on the Next, where random_asm.asm reads it) */
#ifdef __SDCC
uint32_t internalRandomSeed = 1;
int port_random( void );
int port_random_before( int what ) __z88dk_fastcall;
#else
static uint32_t internalRandomSeed = 1;
#endif

uint32_t TraceRandomSeed( void ) /* (port: for the trace) */
{
	return internalRandomSeed;
}

static int internalRandom() // uses a generic rand() algorithm
{
#ifdef __SDCC
	return port_random( ); /* (port: the same in Z80N code, random_asm.asm: sdcc's is slow) */
#else
	internalRandomSeed = internalRandomSeed * 1103515245 + 12345;
	return ((internalRandomSeed >> 16) & 0x7FFF);
#endif
}


void InitRandom( int inNumPieces )
{
	int count, swap, swapWith;
	
	numPieces = inNumPieces;
	randomSeed[0] = randomSeed[1] = PortSeed(); /* (port: the original's SDL_GetTicks()) */
	pieceCount[0] = pieceCount[1] = 0;
	grenadeTimer[0] = grenadeTimer[1] = 40;
	
	for( count=0; count<kBlobTypes; count++ )
	{
		pieceMap[count] = count+1;
	}

	for( count=0; count<kBlobTypes; count++ )
	{
		swapWith = RandomBefore( kBlobTypes );
		swap = pieceMap[swapWith];
		pieceMap[swapWith] = pieceMap[count];
		pieceMap[count] = swap;
	}
}

void AddExtraPiece( void )
{
	numPieces++;
}

int GetPiece( int player )
{
	int result;
	uint32_t realSeed; /* (port: 32 bits) */
	
	realSeed = internalRandomSeed;
	
	internalRandomSeed = randomSeed[player];
	result = pieceMap[RandomBefore(numPieces)];
	randomSeed[player] = internalRandomSeed;
	
	internalRandomSeed = realSeed;

	return result;
}

int GetMagic( int player )
{
	int result;
	uint32_t realSeed; /* (port: 32 bits) */
	
	realSeed = internalRandomSeed;
	
	internalRandomSeed = randomSeed[player];
	result = (RandomBefore(19) == 0)? true: false;
	randomSeed[player] = internalRandomSeed;
	
	internalRandomSeed = realSeed;

	return result;
}

int GetGrenade( int player )
{
	pieceCount[player]++;
	if( pieceCount[player] == grenadeTimer[player] )
	{
		grenadeTimer[player] += grenadeTimer[player] * 3 / 2;
		return true;
	}
	else
	{
		return false;
	}
}

/* (port: the number RandomBefore scales, for control.c's spread search to draw now and scale
 * later: RandomBefore( n ) is ( RandomRaw() * n ) >> 15) */
int RandomRaw( void )
{
	return internalRandom();
}

int RandomBefore( int what )
{	
	/* (port: the original's RandomRange( 0.0, what-1 ) - internalRandom() / 32768.0 * what,
	 * rounded down - in whole numbers: the same for every what) */
#ifdef __SDCC
	return port_random_before( what ); /* (the same: random_asm.asm) */
#else
	return (int)(((uint32_t)internalRandom() * (uint32_t)what) >> 15);
#endif
}

