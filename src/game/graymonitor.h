#ifndef PORT_GRAYMONITOR_H /* (port: a guard) */
#define PORT_GRAYMONITOR_H
// graymonitor.h

void InitGrayMonitors( void );
void ShowGrayMonitor( short player );

extern MRect grayMonitorZRect, grayMonitorRect[2];
extern MBoolean grayMonitorVisible[2];

#endif
