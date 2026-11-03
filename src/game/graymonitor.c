// graymonitor.c

#include "SDLU.h"

#include "main.h"
#include "graymonitor.h"
#include "grays.h"
#include "score.h"
#include "gworld.h"
#include "graphics.h"
#include "level.h"


MRect grayMonitorZRect, grayMonitorRect[2];
MBoolean grayMonitorVisible[2] = {true, true};

void InitGrayMonitors( void )
{
	/* (port: the original places the monitors and makes their surface here) */
}

void ShowGrayMonitor( short player )
{
	if( !grayMonitorVisible[player] ) return;
	
	if( control[player] != kNobodyControl )
	{
		/* (port: the original draws, from the left, a crying blob for each 24 grays to come, a
		 * gray for each 6, then a small gray of 1-5 (kSmallGray1...) for the rest) */
		DrawGrayMonitor( player, unallocatedGrays[player] );
	}
}
