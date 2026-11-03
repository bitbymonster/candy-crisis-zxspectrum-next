// gameticks.c

#include "gameticks.h"

MTicks baseTickCount, freezeTickCount;
int freezeLevel;

/* (port: the 60ths of a second, counted by the main loop: one a game step) */
MTicks g_ticks;

MTicks MTickCount()
{
	return g_ticks;
}

void InitGameTickCount( void )
{
	baseTickCount = freezeTickCount = 0;
	freezeLevel = 0;
}

void FreezeGameTickCount( void )
{
	if( freezeLevel	== 0 ) 
    {
        freezeTickCount = MTickCount( );
    }
	freezeLevel--;
}

void UnfreezeGameTickCount( void )
{
	freezeLevel++;
	if( freezeLevel >= 0 )
	{
		freezeLevel = 0;
		baseTickCount += MTickCount( ) - freezeTickCount;
	}
}

MTicks GameTickCount( void ) /* (port: MTicks, not unsigned int) */
{
	if( freezeLevel < 0 )
		return freezeTickCount - baseTickCount;

	return MTickCount( ) - baseTickCount;
}
