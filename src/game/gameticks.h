#ifndef PORT_GAMETICKS_H /* (port: a guard) */
#define PORT_GAMETICKS_H
// gameticks.h

#include "MTypes.h"

MTicks MTickCount();
void InitGameTickCount( void );
void FreezeGameTickCount( void );
void UnfreezeGameTickCount( void );
MTicks GameTickCount( void ); /* (port: MTicks, not unsigned int) */

extern MTicks g_ticks; /* (port: MTickCount's count, gameticks.c) */

#endif
